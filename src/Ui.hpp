#pragma once

#include "App.hpp"
#include "Theme.hpp"
#include "Utils.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>

static void render_link_field(App& app, const std::string& field_key,
                               const std::string& field_label) {
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
    ImGui::TextUnformatted(field_label.c_str());
    ImGui::PopStyleColor();

    auto& links = app.modal_link_fields[field_key];

    // Show existing linked chips
    for (int i = (int)links.size()-1; i >= 0; i--) {
        auto* ent = app.store.get(links[i].id);
        std::string disp = ent ? ent->name : (links[i].label + " (deleted)");
        std::string btn_label = "[x] " + disp + "##lnk_" + field_key + std::to_string(i);
        if (ImGui::SmallButton(btn_label.c_str())) {
            links.erase(links.begin()+i);
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();

    std::string& q = app.link_picker_query[field_key];
    char qbuf[128] = {};
    strncpy(qbuf, q.c_str(), sizeof(qbuf)-1);
    ImGui::SetNextItemWidth(-1);
    std::string inp_id = "##lpick_" + field_key;
    if (ImGui::InputText(inp_id.c_str(), qbuf, sizeof(qbuf))) {
        q = qbuf;
    }
    if (!q.empty()) {
        auto results = app.store.search(q);
        if (!results.empty() && ImGui::BeginListBox(("##lresult_"+field_key).c_str(),
                                                     {-1.0f, std::min((int)results.size(),5)*22.0f})) {
            for (auto* r : results) {
                bool already = std::any_of(links.begin(), links.end(),
                                           [&](const EntityLink& l){ return l.id == r->id; });
                std::string opt = "[" + r->type + "]  " + r->name;
                if (already) opt = "(+) " + opt;
                if (ImGui::Selectable(opt.c_str(), already) && !already) {
                    links.push_back({r->id, r->name});
                    q.clear();
                }
            }
            ImGui::EndListBox();
        }
    }
}

static void render_modal(App& app) {
    if (!app.modal_open) return;

    ImGuiIO& io = ImGui::GetIO();
    ImVec2 center = {io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f};
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({620, 680}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(1.0f);

    std::string modal_title = (app.modal_is_edit ? "Edit " : "New ")
                            + app.module_configs[app.modal_type].label.substr(0,
                                app.module_configs[app.modal_type].label.size());
    if (!modal_title.empty() && modal_title.back()=='s') modal_title.pop_back();

    if (ImGui::BeginPopupModal(modal_title.c_str(), nullptr,
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::BeginChild("##modal_scroll", {0, -50}, false);

        section_header("NAME & DESCRIPTION");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##modal_name", app.modal_name, sizeof(app.modal_name));

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
        ImGui::TextUnformatted("Description");
        ImGui::PopStyleColor();
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextMultiline("##modal_desc", app.modal_desc, sizeof(app.modal_desc), {-1, 80});

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
        ImGui::TextUnformatted("Tags (comma-separated)");
        ImGui::PopStyleColor();
        char tags_buf[512] = {};
        strncpy(tags_buf, app.modal_tags_str.c_str(), sizeof(tags_buf)-1);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##modal_tags", tags_buf, sizeof(tags_buf)))
            app.modal_tags_str = tags_buf;

        if (app.module_configs.count(app.modal_type)) {
            auto& cfg = app.module_configs.at(app.modal_type);
            section_header("DETAILS");
            for (auto& fd : cfg.fields) {
                ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
                if (fd.type != FieldType::Links)
                    ImGui::TextUnformatted(fd.label.c_str());
                ImGui::PopStyleColor();

                if (!fd.hint.empty()) {
                    ImGui::SameLine(0, 6);
                    ImGui::PushStyleColor(ImGuiCol_Text,
                        ImGui::ColorConvertFloat4ToU32(COL_TEXT_MUT));
                    ImGui::TextUnformatted("(?)");
                    ImGui::PopStyleColor();
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", fd.hint.c_str());
                }

                auto& val = app.modal_fields[fd.key];
                std::string widget_id = "##mf_" + fd.key;

                switch (fd.type) {
                    case FieldType::Text:
                    case FieldType::Subtype: {
                        char buf[256] = {};
                        strncpy(buf, val.c_str(), sizeof(buf)-1);
                        ImGui::SetNextItemWidth(-1);
                        if (ImGui::InputText(widget_id.c_str(), buf, sizeof(buf)))
                            val = buf;
                        break;
                    }
                    case FieldType::Number: {
                        char buf[64] = {};
                        strncpy(buf, val.c_str(), sizeof(buf)-1);
                        ImGui::SetNextItemWidth(-1);
                        if (ImGui::InputText(widget_id.c_str(), buf, sizeof(buf),
                                             ImGuiInputTextFlags_CharsDecimal))
                            val = buf;
                        break;
                    }
                    case FieldType::Textarea: {
                        char buf[2048] = {};
                        strncpy(buf, val.c_str(), sizeof(buf)-1);
                        ImGui::SetNextItemWidth(-1);
                        if (ImGui::InputTextMultiline(widget_id.c_str(), buf, sizeof(buf), {-1, 70}))
                            val = buf;
                        break;
                    }
                    case FieldType::Select: {
                        int cur = 0;
                        for (int i = 0; i < (int)fd.options.size(); i++)
                            if (fd.options[i] == val) { cur = i; break; }
                        std::string combo_preview = val.empty() ? "-- select --" : val;
                        ImGui::SetNextItemWidth(-1);
                        if (ImGui::BeginCombo(widget_id.c_str(), combo_preview.c_str())) {
                            for (auto& opt : fd.options) {
                                bool sel = (opt == val);
                                if (ImGui::Selectable(opt.c_str(), sel)) val = opt;
                                if (sel) ImGui::SetItemDefaultFocus();
                            }
                            ImGui::EndCombo();
                        }
                        break;
                    }
                    case FieldType::Links:
                        render_link_field(app, fd.key, fd.label);
                        break;
                    case FieldType::Tags:
                        break;
                }
                ImGui::Spacing();
            }
        }

        ImGui::EndChild();

        ImGui::Separator();
        ImGui::Spacing();
        ImGui::SetCursorPosX(ImGui::GetContentRegionAvail().x - 180 + ImGui::GetStyle().WindowPadding.x);

        if (ImGui::Button("Cancel", {85, 0})) {
            app.modal_open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        accent_button_colors();
        if (ImGui::Button("Save", {85, 0}) || ImGui::IsKeyChordPressed(ImGuiKey_Enter | ImGuiMod_Ctrl)) {
            Entity e = modal_build_entity(app, app.modal_type);
            if (app.modal_is_edit) {
                auto* orig = app.store.get(app.modal_edit_id);
                if (orig) {
                    e.id = orig->id;
                    e.created = orig->created;
                    app.store.update_entity(app.modal_edit_id, e);
                }
            } else {
                app.store.create_entity(app.modal_type, e);
            }
            app.store.save();
            app.toasts.push(app.modal_is_edit ? "Entity updated" : "Entity created", ToastType::Success);
            app.stats_fresh = false;
            app.warnings_fresh = false;
            app.modal_open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);

        ImGui::EndPopup();
    }
    ImGui::OpenPopup(modal_title.c_str());
}

static void render_dashboard(App& app) {
    if (!app.stats_fresh) {
        app.cached_stats = app.store.get_stats();
        app.stats_fresh  = true;
    }
    auto& s = app.cached_stats;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, COL_BG_ELEV);
    float cell_w = (ImGui::GetContentRegionAvail().x - 24.0f) / 4.0f;

    auto stat_card = [&](const char* label, const std::string& val, ImVec4 col){
        ImGui::BeginChild(label, {cell_w, 80}, true);
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::SetWindowFontScale(1.6f);
        ImGui::TextUnformatted(val.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::EndChild();
        ImGui::SameLine();
    };

    stat_card("Total Entities",   std::to_string(s.total),             COL_ACCENT);
    stat_card("Characters",       std::to_string(s.char_count),        {0.486f,0.416f,0.969f,1});
    stat_card("Total Population", num_fmt(s.total_pop),                COL_GOLD);
    stat_card("Relationships",    std::to_string(s.rel_count),         COL_GREEN);
    ImGui::PopStyleColor();
    ImGui::NewLine();
    ImGui::Spacing();

    ImGui::BeginChild("##db_summary", {-1, 100}, true);
    ImGui::PushStyleColor(ImGuiCol_Text, COL_GOLD);
    ImGui::TextUnformatted("World Summary");
    ImGui::PopStyleColor();
    static char summ[2048] = {};
    static bool summ_loaded = false;
    if (!summ_loaded) {
        strncpy(summ, app.store.data.meta.summary.c_str(), sizeof(summ)-1);
        summ_loaded = true;
    }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextMultiline("##db_summ_inp", summ, sizeof(summ), {-1, 50})) {}
    ImGui::SameLine();
    accent_button_colors();
    if (ImGui::Button("Save##db_summ")) {
        app.store.data.meta.summary = summ;
        app.store.save();
        app.toasts.push("Summary saved", ToastType::Success);
    }
    ImGui::PopStyleColor(3);
    ImGui::EndChild();
    ImGui::Spacing();

    float col_w = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;

    ImGui::BeginChild("##db_chart", {col_w, 240}, true);
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
    ImGui::TextUnformatted("Entity Breakdown");
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();
    // Sort by_type descending
    std::vector<std::pair<std::string,int>> btype(s.by_type.begin(), s.by_type.end());
    std::sort(btype.begin(), btype.end(), [](auto& a, auto& b){ return b.second < a.second; });
    int bar_max = btype.empty() ? 1 : std::max(1, btype.front().second);
    for (auto& [typ, cnt] : btype) {
        float frac = (float)cnt / bar_max;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(COL_TEXT_SEC, "%-14s", typ.c_str());
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, COL_ACCENT);
        ImGui::ProgressBar(frac, {-60.0f, 0.0f}, "");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%d", cnt);
    }
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("##db_activity", {col_w, 240}, true);
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
    ImGui::TextUnformatted("Recent Activity");
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();
    auto& acts = app.store.data.activity;
    if (acts.empty()) {
        ImGui::TextColored(COL_TEXT_MUT, "No activity yet. Create your first entity!");
    } else {
        int shown = 0;
        for (auto& a : acts) {
            if (shown >= 12) break;
            int row_idx = shown++;
            ImVec4 dot_col = a.type=="created" ? COL_GREEN
                           : a.type=="deleted"  ? COL_RED
                                                : COL_ACCENT;
            ImGui::PushStyleColor(ImGuiCol_Text, dot_col);
            ImGui::TextUnformatted("*");
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextColored(COL_TEXT_MUT, "%s", a.type.c_str());
            ImGui::SameLine();
            if (!a.entity_id.empty()) {
                std::string link_label = a.label + "##act_" + std::to_string(row_idx);
                ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
                ImGui::PushStyleColor(ImGuiCol_Button, {0,0,0,0});
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0,0,0,0.1f});
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  {0,0,0,0.2f});
                if (ImGui::SmallButton(link_label.c_str())) {
                    app.current_module   = a.entity_type;
                    app.detail_entity_id = a.entity_id;
                }
                ImGui::PopStyleColor(4);
            } else {
                ImGui::TextUnformatted(a.label.c_str());
            }
            ImGui::SameLine();
            ImGui::TextColored(COL_TEXT_MUT, "(%s) %s", a.entity_type.c_str(), time_ago(a.time).c_str());
        }
    }
    ImGui::EndChild();
    ImGui::Spacing();

    ImGui::BeginChild("##db_warns", {-1, 180}, true);
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
    ImGui::TextUnformatted("Consistency Warnings");
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::SmallButton("Re-check##db")) {
        app.warnings = app.store.check_consistency();
        app.warnings_fresh = true;
    }
    ImGui::Separator();
    ImGui::Spacing();
    if (!app.warnings_fresh) {
        app.warnings = app.store.check_consistency();
        app.warnings_fresh = true;
    }
    if (app.warnings.empty()) {
        ImGui::TextColored(COL_GREEN, "(ok) No issues found");
    } else {
        int shown_w = 0;
        for (auto& w : app.warnings) {
            if (shown_w++ >= 8) break;
            ImGui::TextColored(COL_RED, "(!)");
            ImGui::SameLine();
            ImGui::TextWrapped("%s", w.msg.c_str());
            if (!w.entity_id.empty()) {
                auto* ent = app.store.get(w.entity_id);
                if (ent) {
                    ImGui::SameLine();
                    std::string vbtn = "View##warn_"+w.entity_id;
                    ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
                    if (ImGui::SmallButton(vbtn.c_str())) {
                        app.current_module   = ent->type;
                        app.detail_entity_id = ent->id;
                    }
                    ImGui::PopStyleColor();
                }
            }
        }
        if ((int)app.warnings.size() > 8)
            ImGui::TextColored(COL_TEXT_MUT, "...and %d more", (int)app.warnings.size()-8);
    }
    ImGui::EndChild();
    ImGui::Spacing();

    ImGui::BeginChild("##db_qc", {-1, 60}, true);
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
    ImGui::TextUnformatted("Quick Create");
    ImGui::PopStyleColor();
    for (size_t i = 0; i < MODULE_ORDER.size(); i++) {
        auto& key = MODULE_ORDER[i];
        auto& mc  = app.module_configs[key];
        if (i) ImGui::SameLine();
        std::string btn = mc.icon + " " + mc.label + "##qc";
        if (ImGui::SmallButton(btn.c_str())) {
            modal_clear(app);
            app.modal_type    = key;
            app.modal_is_edit = false;
            app.modal_open    = true;
        }
    }
    ImGui::EndChild();
}

static void render_entity_list(App& app, const std::string& type) {
    auto& cfg  = app.module_configs.at(type);
    auto  ents = app.store.get_by_type(type);

    // Filter + sort
    std::string q = to_lower(app.list_filter);
    std::vector<Entity*> filtered;
    for (auto* e : ents) {
        bool match = q.empty()
            || str_contains_ci(e->name, q)
            || str_contains_ci(e->description, q);
        if (!match) for (auto& t : e->tags) if (str_contains_ci(t, q)) { match=true; break; }
        if (match) filtered.push_back(e);
    }
    if (app.sort_mode == 1)
        std::sort(filtered.begin(), filtered.end(), [](auto* a, auto* b){ return a->name < b->name; });
    else if (app.sort_mode == 2)
        std::sort(filtered.begin(), filtered.end(), [](auto* a, auto* b){ return b->created < a->created; });
    else
        std::sort(filtered.begin(), filtered.end(), [](auto* a, auto* b){ return b->modified < a->modified; });

    ImGui::PushStyleColor(ImGuiCol_Text, cfg.color);
    ImGui::Text("%s  %s", cfg.icon.c_str(), cfg.label.c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextColored(COL_TEXT_MUT, "%d entr%s", (int)filtered.size(), filtered.size()!=1?"ies":"y");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 120);
    accent_button_colors();
    std::string new_btn = "+ New " + cfg.label;
    if (new_btn.back()=='s') new_btn.pop_back();
    if (ImGui::Button((new_btn+"##list_new").c_str())) {
        modal_clear(app);
        app.modal_type    = type;
        app.modal_is_edit = false;
        app.modal_open    = true;
    }
    ImGui::PopStyleColor(3);
    if (type == "technology") {
        ImGui::SameLine();
        if (ImGui::Button("Tech Tree##tt_btn"))
            app.show_tech_tree = !app.show_tech_tree;
    }
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::SetNextItemWidth(300);
    ImGui::InputText(("Search " + cfg.label + "...##lf").c_str(), app.list_filter, sizeof(app.list_filter));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    const char* sort_opts[] = {"Last Modified","Name A-Z","Date Created"};
    ImGui::Combo("Sort##ls", &app.sort_mode, sort_opts, 3);

    if (type == "history") {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160);
        static const char* EVT_TYPES[] = {
            "(All Types)","War","Battle","Discovery","Invention",
            "Birth","Death","Marriage","Treaty","Disaster",
            "Revolution","Founding","Collapse","Migration","Plague","Other"
        };
        int cur_idx = 0;
        for (int i = 1; i < (int)(sizeof(EVT_TYPES)/sizeof(EVT_TYPES[0])); i++) {
            if (app.history_event_type_filter == EVT_TYPES[i]) { cur_idx = i; break; }
        }
        if (ImGui::Combo("Event Type##htf", &cur_idx, EVT_TYPES,
                         (int)(sizeof(EVT_TYPES)/sizeof(EVT_TYPES[0])))) {
            app.history_event_type_filter = (cur_idx == 0) ? "" : EVT_TYPES[cur_idx];
        }
        if (!app.history_event_type_filter.empty()) {
            std::vector<Entity*> tf;
            for (auto* e : filtered) {
                auto it = e->fields.find("event_type");
                if (it != e->fields.end() && it->second == app.history_event_type_filter)
                    tf.push_back(e);
            }
            filtered = tf;
        }
    }
    ImGui::Spacing();

    if (filtered.empty()) {
        ImGui::BeginChild("##list_empty", {-1,-1}, false);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 60.0f);
        {
            float avail_x = ImGui::GetContentRegionAvail().x;
            std::string icon_str = cfg.icon;
            std::string empty_str = std::string("No ") + cfg.label + " yet";
            float icon_w = ImGui::CalcTextSize(icon_str.c_str()).x;
            float text_w = ImGui::CalcTextSize(empty_str.c_str()).x;
            ImGui::SetCursorPosX((avail_x - icon_w) * 0.5f);
            ImGui::TextColored(COL_TEXT_MUT, "%s", icon_str.c_str());
            ImGui::SetCursorPosX((avail_x - text_w) * 0.5f);
            ImGui::TextColored(COL_TEXT_SEC, "%s", empty_str.c_str());
        }
        ImGui::EndChild();
        return;
    }

    ImGui::BeginChild("##list_grid", {-1,-1}, false);
    float avail = ImGui::GetContentRegionAvail().x;
    int cols = std::max(1, (int)(avail / 270.0f));
    if (ImGui::BeginTable("##ent_grid", cols, ImGuiTableFlags_None)) {
        for (auto* e : filtered) {
            ImGui::TableNextColumn();
            ImGui::PushID(e->id.c_str());
            ImGui::PushStyleColor(ImGuiCol_ChildBg, COL_BG_ELEV);
            std::string card_id = "##card_" + e->id;
            ImGui::BeginChild(card_id.c_str(), {-1, 110}, true);

            ImGui::PushStyleColor(ImGuiCol_Text, cfg.color);
            ImGui::Text("%s %s", cfg.icon.c_str(), cfg.label.c_str());
            ImGui::PopStyleColor();

            ImGui::TextUnformatted(e->name.c_str());

            if (!e->description.empty()) {
                std::string desc = e->description.substr(0, 80);
                if (e->description.size() > 80) desc += "...";
                ImGui::TextColored(COL_TEXT_SEC, "%s", desc.c_str());
            }

            for (auto& t : e->tags) {
                ImGui::SameLine();
                ImGui::TextColored(COL_TEXT_MUT, "[%s]", t.c_str());
            }
            ImGui::NewLine();
            ImGui::TextColored(COL_TEXT_MUT, "%s", time_ago(e->modified).c_str());

            ImGui::SetCursorPos({0,0});
            if (ImGui::InvisibleButton("##card_click", ImGui::GetContentRegionMax())) {
                app.detail_entity_id = e->id;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                app.ctx_open        = true;
                app.ctx_entity_id   = e->id;
                app.ctx_entity_type = e->type;
                app.ctx_pos         = ImGui::GetMousePos();
            }

            ImGui::SetCursorPos({ImGui::GetContentRegionMax().x - 68, 4});
            if (ImGui::SmallButton("Edit")) {
                auto* ent = app.store.get(e->id);
                if (ent) {
                    modal_clear(app);
                    modal_load_entity(app, *ent);
                    app.modal_type    = type;
                    app.modal_is_edit = true;
                    app.modal_edit_id = e->id;
                    app.modal_open    = true;
                }
            }
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, COL_RED);
            if (ImGui::SmallButton("Del")) {
                app.confirm_open     = true;
                app.confirm_title    = "Delete Entity";
                app.confirm_msg      = "Delete \"" + e->name + "\"? This cannot be undone.";
                app.confirm_entity_id= e->id;
                app.confirm_danger   = true;
                app.confirm_action   = [&app, eid = e->id](){
                    app.store.delete_entity(eid);
                    app.store.save();
                    app.toasts.push("Entity deleted", ToastType::Warning);
                    app.stats_fresh    = false;
                    app.warnings_fresh = false;
                    if (app.detail_entity_id == eid) app.detail_entity_id.clear();
                };
            }
            ImGui::PopStyleColor();

            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

static void render_entity_detail(App& app, const std::string& type, const std::string& eid) {
    Entity* e = app.store.get(eid);
    if (!e) {
        ImGui::TextColored(COL_RED, "Entity not found.");
        if (ImGui::Button("< Back")) app.detail_entity_id.clear();
        return;
    }

    auto& cfg = app.module_configs.count(type) ? app.module_configs.at(type)
                                                : app.module_configs.at("characters");

    if (ImGui::SmallButton(("< " + cfg.label).c_str())) {
        app.detail_entity_id.clear();
    }
    ImGui::SameLine();
    ImGui::TextColored(COL_TEXT_MUT, " / ");
    ImGui::SameLine();
    ImGui::TextColored(COL_ACCENT, "%s", e->name.c_str());

    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 150 + ImGui::GetCursorPosX() - ImGui::GetCursorStartPos().x);
    accent_button_colors();
    if (ImGui::Button("Edit##det")) {
        modal_clear(app);
        modal_load_entity(app, *e);
        app.modal_type    = type;
        app.modal_is_edit = true;
        app.modal_edit_id = eid;
        app.modal_open    = true;
    }
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    danger_button_colors();
    if (ImGui::Button("Delete##det")) {
        app.confirm_open      = true;
        app.confirm_title     = "Delete Entity";
        app.confirm_msg       = "Delete \"" + e->name + "\"?";
        app.confirm_entity_id = eid;
        app.confirm_danger    = true;
        app.confirm_action    = [&app, eid](){
            app.store.delete_entity(eid);
            app.store.save();
            app.detail_entity_id.clear();
            app.toasts.push("Entity deleted", ToastType::Warning);
            app.stats_fresh = app.warnings_fresh = false;
        };
    }
    ImGui::PopStyleColor(3);

    ImGui::Separator();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, COL_BG_ELEV);
    ImGui::BeginChild("##det_hero", {-1, 100}, true);
    ImGui::PushStyleColor(ImGuiCol_Text, cfg.color);
    ImGui::TextUnformatted((cfg.icon + "  " + cfg.label).c_str());
    ImGui::PopStyleColor();
    ImGui::SetWindowFontScale(1.4f);
    ImGui::TextUnformatted(e->name.c_str());
    ImGui::SetWindowFontScale(1.0f);
    if (!e->description.empty())
        ImGui::TextColored(COL_TEXT_SEC, "%s", e->description.c_str());
    for (auto& t : e->tags) {
        ImGui::TextColored(COL_TEXT_MUT, "[%s]", t.c_str());
        ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    static const char* DET_TABS[] = {"Fields","Notes","Custom Fields","Links"};
    if (ImGui::BeginTabBar("##det_tabs")) {
        if (ImGui::BeginTabItem("Fields")) {
            ImGui::BeginChild("##det_fields", {-1,-1}, false);
            if (app.module_configs.count(type)) {
                for (auto& fd : app.module_configs.at(type).fields) {
                    if (fd.type == FieldType::Links) {
                        auto it = e->link_fields.find(fd.key);
                        if (it != e->link_fields.end() && !it->second.empty()) {
                            ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_MUT);
                            ImGui::TextUnformatted(fd.label.c_str());
                            ImGui::PopStyleColor();
                            for (auto& l : it->second) {
                                auto* linked = app.store.get(l.id);
                                std::string nm = linked ? linked->name : l.label;
                                ImGui::SameLine();
                                ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
                                if (ImGui::SmallButton((nm + "##lnkdet_" + l.id).c_str()) && linked) {
                                    app.current_module   = linked->type;
                                    app.detail_entity_id = linked->id;
                                }
                                ImGui::PopStyleColor();
                            }
                            ImGui::NewLine();
                        }
                    } else {
                        auto it = e->fields.find(fd.key);
                        std::string val = it != e->fields.end() ? it->second : "";
                        if (!val.empty()) {
                            ImGui::TextColored(COL_TEXT_MUT,  "%s:", fd.label.c_str());
                            ImGui::SameLine();
                            ImGui::TextUnformatted(val.c_str());
                        }
                    }
                }
            }
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(COL_TEXT_MUT, "Created:  %s", time_ago(e->created).c_str());
            ImGui::TextColored(COL_TEXT_MUT, "Modified: %s", time_ago(e->modified).c_str());
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Notes")) {
            if (app.notes_entity_id != eid) {
                strncpy(app.notes_buf, e->notes.c_str(), sizeof(app.notes_buf)-1);
                app.notes_entity_id = eid;
            }
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextMultiline("##det_notes", app.notes_buf, sizeof(app.notes_buf), {-1, -32});
            accent_button_colors();
            if (ImGui::Button("Save Notes##det")) {
                e->notes = app.notes_buf;
                app.store.data.entities[eid].notes = app.notes_buf;
                app.store.save();
                app.toasts.push("Notes saved", ToastType::Success);
            }
            ImGui::PopStyleColor(3);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Custom Fields")) {
            auto& cf = app.store.data.entities[eid].custom_fields;
            ImGui::BeginChild("##det_cf", {-1, -40}, false);
            for (int i = 0; i < (int)cf.size(); i++) {
                ImGui::PushID(i);
                char kbuf[128]={}, vbuf[512]={};
                strncpy(kbuf, cf[i].first.c_str(),  sizeof(kbuf)-1);
                strncpy(vbuf, cf[i].second.c_str(), sizeof(vbuf)-1);
                ImGui::SetNextItemWidth(140);
                if (ImGui::InputText("##cfk", kbuf, sizeof(kbuf))) cf[i].first = kbuf;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(-40);
                if (ImGui::InputText("##cfv", vbuf, sizeof(vbuf))) cf[i].second = vbuf;
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Text, COL_RED);
                if (ImGui::SmallButton("×##cfr")) cf.erase(cf.begin()+i);
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (ImGui::Button("+ Add Field")) {
                cf.push_back({"Key","Value"});
                app.store.dirty = true;
            }
            ImGui::SameLine();
            accent_button_colors();
            if (ImGui::Button("Save##cf")) {
                app.store.save();
                app.toasts.push("Custom fields saved", ToastType::Success);
            }
            ImGui::PopStyleColor(3);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Links")) {
            ImGui::BeginChild("##det_lnks", {-1,-1}, false);
            ImGui::TextColored(COL_TEXT_SEC, "Entities linking to this:");
            ImGui::Separator();
            bool any = false;
            for (auto& [oid, oe] : app.store.data.entities) {
                if (oid == eid) continue;
                bool links_here = false;
                for (auto& l : oe.links)    if (l.id == eid) { links_here = true; break; }
                for (auto& [fk,lv] : oe.link_fields)
                    for (auto& l : lv) if (l.id == eid) { links_here = true; break; }
                if (links_here) {
                    any = true;
                    ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
                    if (ImGui::SmallButton((oe.name + "##bklnk_"+oid).c_str())) {
                        app.current_module   = oe.type;
                        app.detail_entity_id = oe.id;
                    }
                    ImGui::PopStyleColor();
                    ImGui::SameLine();
                    ImGui::TextColored(COL_TEXT_MUT, "(%s)", oe.type.c_str());
                }
            }
            if (!any) ImGui::TextColored(COL_TEXT_MUT, "No other entities link here.");
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (type == "languages") {
            if (ImGui::BeginTabItem("Vocabulary")) {
                ImGui::BeginChild("##det_vocab", {-1,-1}, false);

                ImGui::TextColored(COL_TEXT_SEC, "Vocabulary Table");
                ImGui::Separator();
                ImGui::Spacing();

                std::string& vocab_raw = app.store.data.entities[eid].fields["vocabulary"];
                struct VocabRow { std::string word, trans, pos, notes; };
                std::vector<VocabRow> rows;
                if (!vocab_raw.empty()) {
                    std::istringstream ss(vocab_raw);
                    std::string entry;
                    while (std::getline(ss, entry, '\x01')) {
                        std::istringstream rs(entry);
                        VocabRow row;
                        std::getline(rs, row.word,  '\x02');
                        std::getline(rs, row.trans, '\x02');
                        std::getline(rs, row.pos,   '\x02');
                        std::getline(rs, row.notes, '\x02');
                        rows.push_back(row);
                    }
                }
                bool vocab_changed = false;
                if (ImGui::BeginTable("##vocab_tbl", 5,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Word",         ImGuiTableColumnFlags_WidthStretch, 0.22f);
                    ImGui::TableSetupColumn("Translation",  ImGuiTableColumnFlags_WidthStretch, 0.25f);
                    ImGui::TableSetupColumn("Part of Speech",ImGuiTableColumnFlags_WidthStretch, 0.18f);
                    ImGui::TableSetupColumn("Notes",        ImGuiTableColumnFlags_WidthStretch, 0.28f);
                    ImGui::TableSetupColumn("",             ImGuiTableColumnFlags_WidthFixed,    26.0f);
                    ImGui::TableHeadersRow();
                    int del_idx = -1;
                    for (int i = 0; i < (int)rows.size(); i++) {
                        ImGui::PushID(i);
                        ImGui::TableNextRow();
                        auto cell_input = [&](const char* id, std::string& s, float w=-1){
                            char buf[256]={};
                            strncpy(buf, s.c_str(), sizeof(buf)-1);
                            if (w > 0) ImGui::SetNextItemWidth(w);
                            else ImGui::SetNextItemWidth(-1);
                            if (ImGui::InputText(id, buf, sizeof(buf))) {
                                s = buf; vocab_changed = true;
                            }
                        };
                        ImGui::TableNextColumn(); cell_input("##vw", rows[i].word);
                        ImGui::TableNextColumn(); cell_input("##vt", rows[i].trans);
                        ImGui::TableNextColumn(); cell_input("##vp", rows[i].pos);
                        ImGui::TableNextColumn(); cell_input("##vn", rows[i].notes);
                        ImGui::TableNextColumn();
                        ImGui::PushStyleColor(ImGuiCol_Text, COL_RED);
                        if (ImGui::SmallButton("×##vdel")) del_idx = i;
                        ImGui::PopStyleColor();
                        ImGui::PopID();
                    }
                    if (del_idx >= 0) { rows.erase(rows.begin()+del_idx); vocab_changed = true; }
                    ImGui::EndTable();
                }
                if (ImGui::Button("+ Add Word##vadd")) {
                    rows.push_back({"","","",""});
                    vocab_changed = true;
                }
                ImGui::SameLine();
                accent_button_colors();
                if (ImGui::Button("Save Vocabulary##vsave") || vocab_changed) {
                    std::ostringstream os;
                    for (size_t i = 0; i < rows.size(); i++) {
                        if (i) os << '\x01';
                        os << rows[i].word  << '\x02'
                           << rows[i].trans << '\x02'
                           << rows[i].pos   << '\x02'
                           << rows[i].notes;
                    }
                    app.store.data.entities[eid].fields["vocabulary"] = os.str();
                    app.store.dirty = true;
                    if (!vocab_changed)
                        app.toasts.push("Vocabulary saved", ToastType::Success);
                }
                ImGui::PopStyleColor(3);

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::TextColored(COL_TEXT_SEC, "Name Generator");
                ImGui::TextColored(COL_TEXT_MUT, "Uses syllables defined in the language fields.");
                ImGui::Spacing();

                const char* style_opts[] = {"Short (1-2 syl)","Medium (2-3 syl)","Long (3-5 syl)"};
                ImGui::SetNextItemWidth(90);
                ImGui::InputInt("Count##ng", &app.gen_count);
                app.gen_count = std::max(1, std::min(50, app.gen_count));
                ImGui::SameLine();
                ImGui::SetNextItemWidth(160);
                ImGui::Combo("Style##ng", &app.gen_style, style_opts, 3);
                ImGui::SameLine();
                accent_button_colors();
                if (ImGui::Button("Generate##ng")) {
                    std::string syl_raw = (e->fields.count("syllables") && !e->fields.at("syllables").empty())
                                        ? e->fields.at("syllables") : "ka,ra,sol,en,mir,vi,tha,nor";
                    auto syls = split_csv(syl_raw);
                    if (syls.empty()) syls = {"ka","ra","sol","en","mir"};
                    int minS = (app.gen_style==0)?1:(app.gen_style==2)?3:2;
                    int maxS = (app.gen_style==0)?2:(app.gen_style==2)?5:3;
                    static std::mt19937 rng2(std::random_device{}());
                    app.gen_names.clear();
                    for (int ni = 0; ni < app.gen_count; ni++) {
                        int len = minS + rng2() % (maxS - minS + 1);
                        std::string name;
                        for (int si = 0; si < len; si++)
                            name += syls[rng2() % syls.size()];
                        if (!name.empty()) name[0] = (char)toupper((unsigned char)name[0]);
                        app.gen_names.push_back(name);
                    }
                }
                ImGui::PopStyleColor(3);
                if (!app.gen_names.empty()) {
                    ImGui::Spacing();
                    float avail = ImGui::GetContentRegionAvail().x;
                    float chip_w = 110.0f;
                    int per_row = std::max(1, (int)(avail / chip_w));
                    int col = 0;
                    for (auto& nm : app.gen_names) {
                        if (col > 0 && col % per_row != 0) ImGui::SameLine();
                        ImGui::PushStyleColor(ImGuiCol_Button,        {0.24f,0.22f,0.38f,1});
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.34f,0.30f,0.55f,1});
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  {0.44f,0.40f,0.65f,1});
                        if (ImGui::Button((nm + "##ngchip_"+nm).c_str(), {chip_w, 0})) {
                            ImGui::SetClipboardText(nm.c_str());
                            app.toasts.push("Copied: " + nm, ToastType::Info);
                        }
                        ImGui::PopStyleColor(3);
                        col++;
                    }
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
        }

        if (type == "calendars") {
            if (ImGui::BeginTabItem("Calendar Overview")) {
                ImGui::BeginChild("##det_cal", {-1,-1}, false);
                std::string month_str = e->fields.count("months") ? e->fields.at("months") : "";
                // Parse "Name:days, ..." into pairs
                struct Month { std::string name; int days; };
                std::vector<Month> months;
                {
                    std::istringstream ss(month_str);
                    std::string token;
                    while (std::getline(ss, token, ',')) {
                        while (!token.empty() && isspace((unsigned char)token.front())) token.erase(token.begin());
                        while (!token.empty() && isspace((unsigned char)token.back()))  token.pop_back();
                        auto colon = token.find(':');
                        if (colon != std::string::npos) {
                            std::string mname = token.substr(0, colon);
                            int mdays = 30;
                            try { mdays = std::stoi(token.substr(colon+1)); } catch(...) {}
                            months.push_back({mname, mdays});
                        }
                    }
                }
                if (months.empty()) {
                    ImGui::TextColored(COL_TEXT_MUT,
                        "No months defined. Add month data in the Months field (Name:days,…).");
                } else {
                    int total_days = 0;
                    for (auto& m : months) total_days += m.days;
                    ImGui::TextColored(COL_GOLD, "%d days across %d month%s",
                                       total_days, (int)months.size(), months.size()!=1?"s":"");
                    ImGui::Spacing();
                    float avail_w = ImGui::GetContentRegionAvail().x;
                    int mcols = std::max(1, (int)(avail_w / 180.0f));
                    if (ImGui::BeginTable("##cal_months", mcols, ImGuiTableFlags_None)) {
                        for (auto& m : months) {
                            ImGui::TableNextColumn();
                            ImGui::PushStyleColor(ImGuiCol_ChildBg, COL_BG_ELEV);
                            ImGui::BeginChild(("##calcard_"+m.name).c_str(), {-1, 72}, true);
                            ImGui::TextColored(COL_GOLD, "%s", m.name.c_str());
                            ImGui::TextColored(COL_TEXT_SEC, "%d days  (%.0f%%)",
                                               m.days, (float)m.days/total_days*100.0f);

                            float pct = (float)m.days / total_days;
                            float bar_w = ImGui::GetContentRegionAvail().x * pct;
                            ImVec2 p = ImGui::GetCursorScreenPos();
                            ImGui::GetWindowDrawList()->AddRectFilled(
                                p, {p.x + bar_w, p.y + 4},
                                IM_COL32(0xC9,0xA8,0x4C,0xFF), 2.0f);
                            ImGui::Dummy({-1, 6});
                            ImGui::EndChild();
                            ImGui::PopStyleColor();
                        }
                        ImGui::EndTable();
                    }
                    if (e->fields.count("holidays") && !e->fields.at("holidays").empty()) {
                        ImGui::Spacing();
                        ImGui::TextColored(COL_TEXT_MUT, "HOLY DAYS & FESTIVALS");
                        ImGui::Separator();
                        ImGui::TextWrapped("%s", e->fields.at("holidays").c_str());
                    }
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
        }

        ImGui::EndTabBar();
    }
}

static void render_statistics(App& app) {
    if (!app.stats_fresh) {
        app.cached_stats = app.store.get_stats();
        app.stats_fresh  = true;
    }
    auto& s = app.cached_stats;

    ImGui::TextColored(COL_ACCENT, "[%]  Statistics");
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("##stats_sc", {-1,-1}, false);

    ImGui::TextColored(COL_GOLD, "OVERVIEW");
    ImGui::Columns(2, "##stats_cols", false);
    auto row = [](const char* label, const std::string& val){
        ImGui::TextColored(COL_TEXT_MUT, "%s", label);
        ImGui::NextColumn();
        ImGui::TextUnformatted(val.c_str());
        ImGui::NextColumn();
    };
    row("Total entities:",    std::to_string(s.total));
    row("Characters:",        std::to_string(s.char_count));
    row("Historical events:", std::to_string(s.event_count));
    row("Total population:",  num_fmt(s.total_pop));
    row("Total links:",       std::to_string(s.rel_count));
    if (s.largest_city)
        row("Largest city:",  s.largest_city->name + " (" +
            (s.largest_city->fields.count("population") ? s.largest_city->fields.at("population") : "?") + ")");
    if (s.largest_nation)
        row("Largest nation:", s.largest_nation->name + " (" +
            (s.largest_nation->fields.count("population") ? s.largest_nation->fields.at("population") : "?") + ")");
    if (s.top_ref)
        row("Most referenced:", s.top_ref->name + " (" + std::to_string(s.top_ref_count) + " refs)");
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::TextColored(COL_GOLD, "ENTITY BREAKDOWN");
    ImGui::Separator();
    std::vector<std::pair<std::string,int>> btype(s.by_type.begin(), s.by_type.end());
    std::sort(btype.begin(), btype.end(), [](auto& a, auto& b){ return b.second < a.second; });
    int bmax = btype.empty() ? 1 : std::max(1, btype.front().second);
    for (auto& [typ, cnt] : btype) {
        ImGui::TextColored(COL_TEXT_MUT, "%-16s", typ.c_str());
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, COL_ACCENT);
        ImGui::ProgressBar((float)cnt/bmax, {250, 12}, "");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::Text("%d", cnt);
    }

    ImGui::EndChild();
}

static void render_encyclopedia(App& app) {
    static char enc_q[256] = {};
    ImGui::TextColored(COL_ACCENT, "[E]  Encyclopedia");
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::SetNextItemWidth(400);
    ImGui::InputText("Search all entries...##enc", enc_q, sizeof(enc_q));
    ImGui::Spacing();

    auto results = app.store.search(enc_q[0] ? enc_q : "");
    if (!enc_q[0]) {
        results.clear();
        for (auto& [id, e] : app.store.data.entities) results.push_back(&e);
        std::sort(results.begin(), results.end(),
                  [](auto* a, auto* b){ return a->name < b->name; });
    }

    ImGui::BeginChild("##enc_list", {-1,-1}, false);
    if (results.empty()) {
        ImGui::TextColored(COL_TEXT_MUT, "No entries found.");
    }
    for (auto* e : results) {
        auto& mc = app.module_configs.count(e->type)
                 ? app.module_configs.at(e->type)
                 : app.module_configs.at("characters");
        ImGui::PushStyleColor(ImGuiCol_Text, mc.color);
        ImGui::Text("[%s]", mc.label.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
        if (ImGui::SmallButton((e->name + "##enc_" + e->id).c_str())) {
            app.current_module   = e->type;
            app.detail_entity_id = e->id;
        }
        ImGui::PopStyleColor();
        if (!e->description.empty()) {
            std::string d = e->description.substr(0, 100);
            if (e->description.size() > 100) d += "…";
            ImGui::SameLine();
            ImGui::TextColored(COL_TEXT_SEC, " - %s", d.c_str());
        }
    }
    ImGui::EndChild();
}

static void render_relationships(App& app) {
    ImGui::TextColored(COL_ACCENT, "[=]  Relationship Graph");
    ImGui::Separator();
    ImGui::TextColored(COL_TEXT_MUT, "Shows all cross-entity links.");
    ImGui::Spacing();

    static char rg_filter[128] = {};
    ImGui::SetNextItemWidth(300);
    ImGui::InputText("Filter by name...##rg", rg_filter, sizeof(rg_filter));
    ImGui::Spacing();

    ImGui::BeginChild("##rg_list", {-1,-1}, false);
    for (auto& [id, e] : app.store.data.entities) {
        if (rg_filter[0] && !str_contains_ci(e.name, rg_filter)) continue;

        std::vector<std::pair<std::string,std::string>> targets; // id, field_key
        for (auto& l : e.links) targets.push_back({l.id, "link"});
        for (auto& [fk, lv] : e.link_fields)
            for (auto& l : lv) targets.push_back({l.id, fk});

        if (targets.empty()) continue;
        auto& mc = app.module_configs.count(e.type) ? app.module_configs.at(e.type)
                                                     : app.module_configs.at("characters");
        ImGui::PushStyleColor(ImGuiCol_Text, mc.color);
        if (ImGui::SmallButton((e.name + " [" + e.type + "]##rg_src_" + id).c_str())) {
            app.current_module   = e.type;
            app.detail_entity_id = e.id;
        }
        ImGui::PopStyleColor();

        for (auto& [tid, fkey] : targets) {
            auto* tgt = app.store.get(tid);
            ImGui::TextColored(COL_TEXT_MUT, "    -> [%s]  ", fkey.c_str());
            ImGui::SameLine();
            if (tgt) {
                ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
                if (ImGui::SmallButton((tgt->name + "##rg_" + tid).c_str())) {
                    app.current_module   = tgt->type;
                    app.detail_entity_id = tgt->id;
                }
                ImGui::PopStyleColor();
            } else {
                ImGui::TextColored(COL_RED, "(deleted %s)", tid.c_str());
            }
        }
        ImGui::Spacing();
    }
    ImGui::EndChild();
}

static void render_settings(App& app) {
    if (!app.settings_open) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x*0.5f, io.DisplaySize.y*0.5f},
                            ImGuiCond_Always, {0.5f,0.5f});
    ImGui::SetNextWindowSize({560, 460}, ImGuiCond_Always);

    if (ImGui::BeginPopupModal("Settings##sett", nullptr,
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        static int sett_tab = 0;
        const char* tabs[] = {"General","Data","Shortcuts","About"};
        for (int i = 0; i < 4; i++) {
            if (i) ImGui::SameLine();
            bool active = sett_tab == i;
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, COL_ACCENT);
            if (ImGui::Button(tabs[i])) sett_tab = i;
            if (active) ImGui::PopStyleColor();
        }
        ImGui::Separator();
        ImGui::Spacing();

        if (sett_tab == 0) {
            ImGui::TextColored(COL_TEXT_SEC, "World Name");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##sett_wn", app.settings_world_name, sizeof(app.settings_world_name));
            ImGui::Spacing();
            ImGui::TextColored(COL_TEXT_SEC, "World Summary");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextMultiline("##sett_summ", app.settings_summary,
                                      sizeof(app.settings_summary), {-1, 120});
            ImGui::Spacing();
            accent_button_colors();
            if (ImGui::Button("Save Changes##sett")) {
                app.store.data.meta.name    = app.settings_world_name;
                app.store.data.meta.summary = app.settings_summary;
                app.store.save();
                app.toasts.push("Settings saved", ToastType::Success);
                app.settings_open = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor(3);
        } else if (sett_tab == 1) {
            size_t kb = 0;
            try {
                std::error_code ec;
                kb = std::filesystem::file_size(SAVE_FILE, ec) / 1024;
            } catch(...) {}
            ImGui::TextColored(COL_TEXT_SEC, "Storage file: %s", SAVE_FILE.c_str());
            ImGui::TextColored(COL_TEXT_MUT, "Size: ~%zu KB  |  %d entities",
                               kb, (int)app.store.data.entities.size());
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::TextColored(COL_TEXT_SEC, "Export world as JSON:");
            ImGui::SetNextItemWidth(-120);
            ImGui::InputText("##exp_path", app.export_path, sizeof(app.export_path));
            ImGui::SameLine();
            accent_button_colors();
            if (ImGui::Button("Export##sett_exp")) {
                std::ofstream f(app.export_path);
                if (f) {
                    f << app.store.export_json();
                    app.toasts.push("Exported to " + std::string(app.export_path), ToastType::Success);
                } else {
                    app.toasts.push("Export failed: cannot open file", ToastType::Error);
                }
            }
            ImGui::PopStyleColor(3);
            ImGui::Spacing();

            danger_button_colors();
            if (ImGui::Button("Clear All World Data##sett_clr")) {
                app.confirm_open   = true;
                app.confirm_title  = "Clear All Data";
                app.confirm_msg    = "This will permanently erase all "
                    + std::to_string(app.store.data.entities.size())
                    + " entities. There is no undo.";
                app.confirm_danger = true;
                app.confirm_action = [&app](){
                    app.store.data.entities.clear();
                    app.store.data.activity.clear();
                    app.store.save();
                    app.toasts.push("World data cleared", ToastType::Warning);
                    app.stats_fresh    = false;
                    app.warnings_fresh = false;
                    app.detail_entity_id.clear();
                };
            }
            ImGui::PopStyleColor(3);

        } else if (sett_tab == 2) {
            struct ShortcutRow { const char* key; const char* action; };
            static const ShortcutRow rows[] = {
                {"Ctrl+K",           "Focus global search"},
                {"Ctrl+N",           "New entity in current module"},
                {"Ctrl+Z",           "Undo last action"},
                {"Ctrl+Y/Shift+Z",   "Redo"},
                {"Ctrl+\\",          "Toggle sidebar"},
                {"Ctrl+Enter",       "Save modal"},
                {"Esc",              "Close modal / dismiss"},
            };
            if (ImGui::BeginTable("##sckbd", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Shortcut");
                ImGui::TableSetupColumn("Action");
                ImGui::TableHeadersRow();
                for (auto& r : rows) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextColored(COL_GOLD, "%s", r.key);
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextColored(COL_TEXT_SEC, "%s", r.action);
                }
                ImGui::EndTable();
            }
        } else {
            auto centre_text = [](const char* str) {
                float w = ImGui::CalcTextSize(str).x;
                float avail = ImGui::GetContentRegionAvail().x;
                ImGui::SetCursorPosX((avail - w) * 0.5f);
                ImGui::TextUnformatted(str);
            };
            auto centre_textc = [](const char* str, ImVec4 col) {
                float w = ImGui::CalcTextSize(str).x;
                float avail = ImGui::GetContentRegionAvail().x;
                ImGui::SetCursorPosX((avail - w) * 0.5f);
                ImGui::TextColored(col, "%s", str);
            };
            ImGui::Spacing();
            centre_textc("[*]",                                  COL_ACCENT);
            centre_textc("Century",                              COL_GOLD);
            centre_textc("Worldbuilding Studio - C++ Edition",   COL_TEXT_SEC);
            ImGui::Spacing();
            centre_textc("Built with Dear ImGui + SDL2 + SimpleDat.", COL_TEXT_MUT);
            centre_textc("Persistent binary storage via SimpleDat v3.", COL_TEXT_MUT);
            centre_textc("All data stays on your device.",            COL_TEXT_MUT);
        }

        ImGui::Separator();
        if (ImGui::Button("Close##sett_close")) {
            app.settings_open = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
    ImGui::OpenPopup("Settings##sett");
}

static void render_confirm(App& app) {
    if (!app.confirm_open) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x*0.5f, io.DisplaySize.y*0.5f},
                            ImGuiCond_Always, {0.5f,0.5f});
    ImGui::SetNextWindowSize({420, 180}, ImGuiCond_Always);

    if (ImGui::BeginPopupModal(app.confirm_title.c_str(), nullptr,
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::TextWrapped("%s", app.confirm_msg.c_str());
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Cancel##conf", {100,0})) {
            app.confirm_open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (app.confirm_danger) danger_button_colors(); else accent_button_colors();
        if (ImGui::Button("Confirm##conf", {100,0})) {
            app.confirm_action();
            app.confirm_open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);

        ImGui::EndPopup();
    }
    ImGui::OpenPopup(app.confirm_title.c_str());
}

static void render_context_menu(App& app) {
    if (!app.ctx_open) return;

    ImGui::SetNextWindowPos(app.ctx_pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize({160, 0}, ImGuiCond_Always);

    if (ImGui::BeginPopup("##ctx_menu")) {
        if (ImGui::MenuItem("View Details")) {
            app.current_module   = app.ctx_entity_type;
            app.detail_entity_id = app.ctx_entity_id;
        }
        if (ImGui::MenuItem("Edit")) {
            auto* ent = app.store.get(app.ctx_entity_id);
            if (ent) {
                modal_clear(app);
                modal_load_entity(app, *ent);
                app.modal_type    = app.ctx_entity_type;
                app.modal_is_edit = true;
                app.modal_edit_id = app.ctx_entity_id;
                app.modal_open    = true;
            }
        }
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_RED);
        if (ImGui::MenuItem("Delete")) {
            std::string eid = app.ctx_entity_id;
            auto* ent = app.store.get(eid);
            std::string nm = ent ? ent->name : eid;
            app.confirm_open      = true;
            app.confirm_title     = "Delete Entity";
            app.confirm_msg       = "Delete \"" + nm + "\"?";
            app.confirm_danger    = true;
            app.confirm_action    = [&app, eid](){
                app.store.delete_entity(eid);
                app.store.save();
                app.toasts.push("Entity deleted", ToastType::Warning);
                app.stats_fresh = app.warnings_fresh = false;
                if (app.detail_entity_id == eid) app.detail_entity_id.clear();
            };
        }
        ImGui::PopStyleColor();
        ImGui::EndPopup();
    } else {
        app.ctx_open = false;
    }
    ImGui::OpenPopup("##ctx_menu");
}

static void render_topbar(App& app) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({0,0});
    ImGui::SetNextWindowSize({io.DisplaySize.x, 56.0f});
    ImGui::SetNextWindowBgAlpha(1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.075f,0.086f,0.118f,1.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##topbar", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);

    if (ImGui::Button("=##sbtn", {36,36}))
        app.sidebar_visible = !app.sidebar_visible;
    ImGui::SameLine(0, 8);

    ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
    ImGui::TextUnformatted("[*]");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::TextUnformatted("Century");
    ImGui::SameLine(0, 24);

    ImGui::PushStyleColor(ImGuiCol_FrameBg, COL_BG_SURF);
    ImGui::SetNextItemWidth(340);
    bool search_was_empty = (app.search_buf[0] == '\0');
    if (ImGui::InputText("##search", app.search_buf, sizeof(app.search_buf),
                         ImGuiInputTextFlags_AutoSelectAll)) {
        app.search_results = app.store.search(app.search_buf);
    }
    if (ImGui::IsItemFocused() && !app.search_results.empty()) {
        ImGui::SetNextWindowPos({ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 4});
        ImGui::SetNextWindowSize({360, std::min((int)app.search_results.size(),8)*34.0f + 8});
        if (ImGui::BeginPopup("##search_dd",
                              ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
            for (auto* r : app.search_results) {
                auto& mc = app.module_configs.count(r->type)
                         ? app.module_configs.at(r->type) : app.module_configs.at("characters");
                ImGui::PushStyleColor(ImGuiCol_Text, mc.color);
                ImGui::Text("[%s]", mc.label.c_str());
                ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::Selectable(r->name.c_str())) {
                    app.current_module   = r->type;
                    app.detail_entity_id = r->id;
                    memset(app.search_buf, 0, sizeof(app.search_buf));
                    app.search_results.clear();
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndPopup();
        }
        if (!search_was_empty) ImGui::OpenPopup("##search_dd");
    }
    ImGui::PopStyleColor();

    float right = io.DisplaySize.x - 14.0f;

    bool saved = !app.store.dirty;
    ImGui::SameLine(right - 330);
    if (saved)
        ImGui::TextColored(COL_GREEN, "(ok) Saved");
    else
        ImGui::TextColored(COL_ORANGE, "(...) Saving");

    ImGui::SameLine();
    accent_button_colors();
    if (ImGui::Button("+ Create##top")) {
        modal_clear(app);
        if (app.module_configs.count(app.current_module)) {
            app.modal_type = app.current_module;
        } else {
            app.modal_type = "characters";
        }
        app.modal_is_edit = false;
        app.modal_open    = true;
    }
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    if (ImGui::Button("Export##top")) {
        std::ofstream f(app.export_path);
        if (f) { f << app.store.export_json(); app.toasts.push("Exported JSON", ToastType::Success); }
        else app.toasts.push("Export failed", ToastType::Error);
    }
    ImGui::SameLine();
    if (ImGui::Button("Settings##top")) {
        strncpy(app.settings_world_name, app.store.data.meta.name.c_str(),    sizeof(app.settings_world_name)-1);
        strncpy(app.settings_summary,    app.store.data.meta.summary.c_str(), sizeof(app.settings_summary)-1);
        app.settings_open = true;
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

static void render_sidebar(App& app) {
    if (!app.sidebar_visible) return;

    ImGuiIO& io = ImGui::GetIO();
    float topbar_h = 56.0f;
    float sidebar_w = 230.0f;
    ImGui::SetNextWindowPos({0, topbar_h});
    ImGui::SetNextWindowSize({sidebar_w, io.DisplaySize.y - topbar_h});
    ImGui::SetNextWindowBgAlpha(1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.075f, 0.086f, 0.118f, 1.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##sidebar", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings);

    if (app.renaming_world) {
        ImGui::SetNextItemWidth(-30);
        if (ImGui::InputText("##wn_inp", app.rename_buf, sizeof(app.rename_buf),
                             ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
            if (app.rename_buf[0])
                app.store.data.meta.name = app.rename_buf;
            app.store.save();
            app.renaming_world = false;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) app.renaming_world = false;
        ImGui::SameLine();
        if (ImGui::SmallButton("ok##wn_ok")) {
            if (app.rename_buf[0]) app.store.data.meta.name = app.rename_buf;
            app.store.save(); app.renaming_world = false;
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, COL_GOLD);
        ImGui::TextUnformatted(app.store.data.meta.name.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine(sidebar_w - 30);
        if (ImGui::SmallButton("e##wn_edit")) {
            strncpy(app.rename_buf, app.store.data.meta.name.c_str(), sizeof(app.rename_buf)-1);
            app.renaming_world = true;
        }
    }

    ImGui::Separator();

    auto nav_item = [&](const char* label, const char* mod_key) {
        bool active = (app.current_module == mod_key);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Header,       {0.486f,0.416f,0.969f,0.25f});
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered,{0.486f,0.416f,0.969f,0.35f});
            ImGui::PushStyleColor(ImGuiCol_Text,          COL_ACCENT);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
        }
        if (ImGui::Selectable(label, active, 0, {sidebar_w-16, 0})) {
            app.current_module   = mod_key;
            app.detail_entity_id.clear();
            memset(app.list_filter, 0, sizeof(app.list_filter));
        }
        if (active) ImGui::PopStyleColor(3); else ImGui::PopStyleColor();
    };

    nav_item("[*] Dashboard",    "dashboard");
    ImGui::TextColored(COL_TEXT_MUT, "  WORLD");
    nav_item("/^\\ Geography",   "geography");
    nav_item("[N] Nations",      "nations");
    nav_item("[C] Cities",       "cities");
    nav_item("[~] Cultures",     "cultures");
    nav_item("[L] Languages",    "languages");
    nav_item("[R] Religions",    "religions");
    ImGui::TextColored(COL_TEXT_MUT, "  HISTORY");
    nav_item("[H] History",      "history");
    nav_item("[D] Calendars",    "calendars");
    ImGui::TextColored(COL_TEXT_MUT, "  PEOPLE");
    nav_item("[@] Characters",   "characters");
    nav_item("[O] Organizations","organizations");
    nav_item("[G] Genealogy",    "genealogy");
    ImGui::TextColored(COL_TEXT_MUT, "  WORLD SYSTEMS");
    nav_item("[$] Economy",      "economy");
    nav_item("[X] Military",     "military");
    nav_item("[T] Technology",   "technology");
    nav_item("[M] Magic",        "magic");
    ImGui::TextColored(COL_TEXT_MUT, "  FAUNA & FLORA");
    nav_item("[S] Species",      "species");
    nav_item("[!] Creatures",    "creatures");
    ImGui::TextColored(COL_TEXT_MUT, "  TOOLS");
    nav_item("[=] Relationships","relationships");
    nav_item("[E] Encyclopedia", "encyclopedia");
    nav_item("[%] Statistics",   "statistics");

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

static void render_workspace(App& app) {
    ImGuiIO& io   = ImGui::GetIO();
    float top_h   = 56.0f;
    float left_x  = app.sidebar_visible ? 230.0f : 0.0f;
    float width   = io.DisplaySize.x - left_x;
    float height  = io.DisplaySize.y - top_h;

    ImGui::SetNextWindowPos({left_x, top_h});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(1.0f);
    ImGui::Begin("##workspace", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_HorizontalScrollbar);

    if (!app.detail_entity_id.empty()) {
        render_entity_detail(app, app.current_module, app.detail_entity_id);
    } else if (app.current_module == "dashboard") {
        render_dashboard(app);
    } else if (app.current_module == "relationships") {
        render_relationships(app);
    } else if (app.current_module == "encyclopedia") {
        render_encyclopedia(app);
    } else if (app.current_module == "statistics") {
        render_statistics(app);
    } else if (app.module_configs.count(app.current_module)) {
        render_entity_list(app, app.current_module);
    } else {
        ImGui::TextColored(COL_TEXT_MUT, "Select a module from the sidebar.");
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
}

static void handle_shortcuts(App& app) {
    ImGuiIO& io = ImGui::GetIO();
    bool ctrl = io.KeyCtrl;

    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
        app.store.undo();
        app.toasts.push("Undone", ToastType::Info);
        app.stats_fresh = app.warnings_fresh = false;
    }
    if (ctrl && (ImGui::IsKeyPressed(ImGuiKey_Y, false) ||
        (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z, false)))) {
        app.store.redo();
        app.toasts.push("Redone", ToastType::Info);
        app.stats_fresh = app.warnings_fresh = false;
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Backslash, false)) {
        app.sidebar_visible = !app.sidebar_visible;
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_N, false) && !app.modal_open) {
        modal_clear(app);
        app.modal_type    = app.module_configs.count(app.current_module)
                          ? app.current_module : "characters";
        app.modal_is_edit = false;
        app.modal_open    = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        if (app.modal_open)   { app.modal_open = false; }
        if (app.settings_open){ app.settings_open = false; }
        if (app.confirm_open) { app.confirm_open = false; }
        if (!app.detail_entity_id.empty()) { app.detail_entity_id.clear(); }
        app.search_results.clear();
    }
}
