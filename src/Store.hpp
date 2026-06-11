#pragma once

#include "Modules.hpp"
#include "Serializers.hpp"
#include "Types.hpp"
#include "Utils.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

struct Store {
    WorldData data;
    std::vector<std::map<std::string,Entity>> undo_buf, redo_buf;
    bool dirty       = false;
    bool save_needed = false;

    Store() { load(); }

    void load() {
        try {
            data = SimpleDat::load<WorldData>(SAVE_FILE);
        } catch (...) {
            data = WorldData{};
            data.meta.created = now_ms();
        }
    }

    void save() {
        try {
            SimpleDat::save(SAVE_FILE, data);
            dirty = false;
        } catch (std::exception& e) {
            fprintf(stderr, "Save failed: %s\n", e.what());
        }
    }

    Entity& create_entity(const std::string& type, Entity draft) {
        snapshot();
        draft.id       = gen_id();
        draft.type     = type;
        draft.created  = now_ms();
        draft.modified = draft.created;
        if (draft.name.empty()) draft.name = "Unnamed";
        data.entities[draft.id] = std::move(draft);
        log_activity("created", data.entities[data.entities.rbegin()->first]);
        dirty = true;
        return data.entities[data.entities.rbegin()->first];
    }

    void update_entity(const std::string& id, Entity updated) {
        auto it = data.entities.find(id);
        if (it == data.entities.end()) return;
        snapshot();
        updated.modified = now_ms();
        data.entities[id] = std::move(updated);
        log_activity("edited", data.entities[id]);
        dirty = true;
    }

    void delete_entity(const std::string& id) {
        auto it = data.entities.find(id);
        if (it == data.entities.end()) return;
        snapshot();
        std::string name = it->second.name, type = it->second.type;
        for (auto& [eid, ent] : data.entities) {
            if (eid == id) continue;
            auto rm = [&](std::vector<EntityLink>& links) {
                links.erase(std::remove_if(links.begin(), links.end(),
                    [&](const EntityLink& l){ return l.id == id; }), links.end());
            };
            rm(ent.links);
            for (auto& [fk, lv] : ent.link_fields) rm(lv);
        }
        data.entities.erase(id);
        ActivityEntry ae;
        ae.type = "deleted"; ae.label = name; ae.entity_type = type; ae.time = now_ms();
        data.activity.insert(data.activity.begin(), ae);
        if (data.activity.size() > 200) data.activity.resize(200);
        dirty = true;
    }

    Entity* get(const std::string& id) {
        auto it = data.entities.find(id);
        return it != data.entities.end() ? &it->second : nullptr;
    }

    std::vector<Entity*> get_by_type(const std::string& type) {
        std::vector<Entity*> out;
        for (auto& [id, e] : data.entities)
            if (e.type == type) out.push_back(&e);
        return out;
    }

    std::vector<Entity*> search(const std::string& q) {
        if (q.empty()) return {};
        std::vector<Entity*> out;
        for (auto& [id, e] : data.entities) {
            bool match = str_contains_ci(e.name, q)
                      || str_contains_ci(e.description, q);
            if (!match) for (auto& t : e.tags) if (str_contains_ci(t, q)) { match=true; break; }
            if (!match) for (auto& [k,v] : e.fields) if (str_contains_ci(v, q)) { match=true; break; }
            if (match) out.push_back(&e);
            if (out.size() >= 50) break;
        }
        return out;
    }

    void snapshot() {
        undo_buf.push_back(data.entities);
        if (undo_buf.size() > 60) undo_buf.erase(undo_buf.begin());
        redo_buf.clear();
    }
    void undo() {
        if (undo_buf.empty()) return;
        redo_buf.push_back(data.entities);
        data.entities = undo_buf.back(); undo_buf.pop_back();
        dirty = true;
    }
    void redo() {
        if (redo_buf.empty()) return;
        undo_buf.push_back(data.entities);
        data.entities = redo_buf.back(); redo_buf.pop_back();
        dirty = true;
    }

    struct Stats {
        int total = 0;
        std::map<std::string,int> by_type;
        int64_t total_pop  = 0;
        int     rel_count  = 0;
        Entity* largest_city   = nullptr;
        Entity* largest_nation = nullptr;
        int char_count = 0, event_count = 0;
        Entity* top_ref = nullptr;
        int     top_ref_count = 0;
    };

    Stats get_stats() {
        Stats s;
        std::map<std::string,int> ref_counts;
        for (auto& [id, e] : data.entities) {
            s.total++;
            s.by_type[e.type]++;
            try { s.total_pop += std::stoll(e.fields.count("population") ? e.fields.at("population") : "0"); } catch(...) {}
            s.rel_count += (int)e.links.size();
            for (auto& [fk, lv] : e.link_fields) {
                s.rel_count += (int)lv.size();
                for (auto& l : lv) ref_counts[l.id]++;
            }
            if (e.type == "characters") s.char_count++;
            if (e.type == "history")   s.event_count++;
        }
        for (auto& [id, e] : data.entities) {
            int64_t pop = 0;
            try { pop = std::stoll(e.fields.count("population") ? e.fields.at("population") : "0"); } catch(...) {}
            if (e.type == "cities") {
                if (!s.largest_city || pop > [&]{
                    int64_t p=0; try{p=std::stoll(s.largest_city->fields.count("population")?s.largest_city->fields.at("population"):"0");}catch(...){}return p;}())
                    s.largest_city = &data.entities.at(id);
            }
            if (e.type == "nations") {
                if (!s.largest_nation || pop > [&]{
                    int64_t p=0; try{p=std::stoll(s.largest_nation->fields.count("population")?s.largest_nation->fields.at("population"):"0");}catch(...){}return p;}())
                    s.largest_nation = &data.entities.at(id);
            }
        }
        for (auto& [rid, cnt] : ref_counts) {
            if (cnt > s.top_ref_count && data.entities.count(rid)) {
                s.top_ref_count = cnt;
                s.top_ref = &data.entities.at(rid);
            }
        }
        return s;
    }

    struct ConsistencyWarning { std::string entity_id, msg; };

    std::vector<ConsistencyWarning> check_consistency() {
        std::vector<ConsistencyWarning> warns;
        for (auto& [id, e] : data.entities) {
            if (e.name.empty() || e.name == "Unnamed")
                warns.push_back({id, "Unnamed " + e.type + " entity."});
            auto bd = e.fields.count("birth_date") ? e.fields.at("birth_date") : "";
            auto dd = e.fields.count("death_date") ? e.fields.at("death_date") : "";
            if (!bd.empty() && !dd.empty() && dd < bd)
                warns.push_back({id, '"'+e.name+"\": death date appears before birth date."});
            for (auto& l : e.links) {
                if (!data.entities.count(l.id))
                    warns.push_back({id, '"'+e.name+"\" has a broken general link (deleted entity)."});
            }
            for (auto& [fk, lv] : e.link_fields) {
                for (auto& l : lv) {
                    if (!data.entities.count(l.id))
                        warns.push_back({id, '"'+e.name+"\": broken link in field \""+fk+"\"."});
                }
            }
            if (e.link_fields.count("parents")) {
                for (auto& l : e.link_fields.at("parents")) {
                    if (l.id == id)
                        warns.push_back({id, '"'+e.name+"\" is listed as their own parent."});
                }
            }
        }
        std::set<std::string> seen;
        std::vector<ConsistencyWarning> deduped;
        for (auto& w : warns) {
            std::string key = w.entity_id + w.msg;
            if (!seen.count(key)) { seen.insert(key); deduped.push_back(w); }
        }
        return deduped;
    }

    std::string export_json() const {
        std::ostringstream o;
        auto esc_str = [](const std::string& s) {
            std::string r; r.reserve(s.size()+2); r+='"';
            for (char c : s) {
                if      (c=='"')  r+="\\\"";
                else if (c=='\\') r+="\\\\";
                else if (c=='\n') r+="\\n";
                else if (c=='\r') r+="\\r";
                else if (c=='\t') r+="\\t";
                else r+=c;
            }
            r+='"'; return r;
        };
        o << "{\n";
        o << "  \"meta\": {\"name\":" << esc_str(data.meta.name)
          << ",\"summary\":" << esc_str(data.meta.summary)
          << ",\"created\":" << data.meta.created << "},\n";
        o << "  \"entities\": {\n";
        bool first_ent = true;
        for (auto& [id, e] : data.entities) {
            if (!first_ent) o << ",\n"; first_ent = false;
            o << "    " << esc_str(id) << ": {";
            o << "\"id\":" << esc_str(e.id);
            o << ",\"type\":" << esc_str(e.type);
            o << ",\"name\":" << esc_str(e.name);
            o << ",\"description\":" << esc_str(e.description);
            o << ",\"tags\":[";
            for (size_t i=0;i<e.tags.size();i++){if(i)o<<","; o<<esc_str(e.tags[i]);}
            o << "],\"created\":" << e.created << ",\"modified\":" << e.modified;
            o << ",\"notes\":" << esc_str(e.notes);
            o << ",\"fields\":{";
            bool ff=true;
            for (auto& [k,v] : e.fields) { if(!ff)o<<","; ff=false; o<<esc_str(k)<<":"<<esc_str(v); }
            o << "},\"link_fields\":{";
            bool lf=true;
            for (auto& [k,lv] : e.link_fields) {
                if(!lf)o<<","; lf=false;
                o<<esc_str(k)<<":[";
                for(size_t i=0;i<lv.size();i++){
                    if(i)o<<",";
                    o<<"{\"id\":"<<esc_str(lv[i].id)<<",\"label\":"<<esc_str(lv[i].label)<<"}";
                }
                o<<"]";
            }
            o << "}}";
        }
        o << "\n  },\n  \"activity\":[\n";
        bool fa=true;
        for (auto& a : data.activity) {
            if(!fa)o<<",\n"; fa=false;
            o << "    {\"type\":" << esc_str(a.type)
              << ",\"entity_id\":" << esc_str(a.entity_id)
              << ",\"label\":" << esc_str(a.label)
              << ",\"entity_type\":" << esc_str(a.entity_type)
              << ",\"time\":" << a.time << "}";
        }
        o << "\n  ]\n}\n";
        return o.str();
    }

private:
    void log_activity(const std::string& type, const Entity& e) {
        ActivityEntry ae;
        ae.type = type; ae.entity_id = e.id;
        ae.label = e.name; ae.entity_type = e.type; ae.time = now_ms();
        data.activity.insert(data.activity.begin(), ae);
        if (data.activity.size() > 200) data.activity.resize(200);
    }
};
