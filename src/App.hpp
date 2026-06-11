#pragma once

#include "Modules.hpp"
#include "Store.hpp"
#include "Toast.hpp"
#include "Types.hpp"
#include "Utils.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

struct App {
    std::map<std::string, ModuleConfig> module_configs = build_module_configs();

    std::string current_module = "dashboard";
    std::string detail_entity_id;

    bool sidebar_visible = true;

    Store store;

    ToastSystem toasts;

    bool   modal_open    = false;
    bool   modal_is_edit = false;
    std::string modal_type;       // module type
    std::string modal_edit_id;    // entity being edited

    // Scratch buffers for modal fields  (key → value string)
    char  modal_name[256]        = {};
    char  modal_desc[1024]       = {};
    std::string modal_tags_str;  // comma-separated
    std::map<std::string, std::string>              modal_fields;
    std::map<std::string, std::vector<EntityLink>>  modal_link_fields;
    // Link picker per-field query
    std::map<std::string, std::string> link_picker_query;

    bool   search_focused = false;
    char   search_buf[256] = {};
    std::vector<Entity*> search_results;

    bool   ctx_open = false;
    std::string ctx_entity_id, ctx_entity_type;
    ImVec2 ctx_pos;

    bool   settings_open = false;
    char   settings_world_name[256] = {};
    char   settings_summary[2048]   = {};

    std::vector<Store::ConsistencyWarning> warnings;
    bool warnings_fresh = false;

    float save_timer = 0.0f;

    bool   renaming_world = false;
    char   rename_buf[256] = {};

    char   list_filter[256] = {};
    int    sort_mode = 0;  // 0=modified 1=name 2=created

    int    detail_tab = 0;

    std::vector<std::string> gen_names;
    int    gen_count  = 10;   // number of names to generate
    int    gen_style  = 1;    // 0=short 1=medium 2=long

    std::string gen_root_id;          // selected root character id
    std::string gen_root_search;      // search buf for the root picker

    bool show_tech_tree = false;

    std::string history_event_type_filter; // "" = all

    bool stats_fresh = false;
    Store::Stats cached_stats;

    char export_path[512] = "century_export.json";
    bool show_export_dialog = false;
    bool show_import_dialog = false;
    char import_path[512] = {};

    bool   confirm_open = false;
    std::string confirm_title, confirm_msg, confirm_entity_id;
    std::function<void()> confirm_action;
    bool   confirm_danger = true;

    char   notes_buf[4096] = {};
    std::string notes_entity_id;  // which entity the buffer belongs to
};

static void modal_load_entity(App& app, const Entity& e) {
    strncpy(app.modal_name, e.name.c_str(), sizeof(app.modal_name)-1);
    strncpy(app.modal_desc, e.description.c_str(), sizeof(app.modal_desc)-1);
    app.modal_tags_str = join_csv(e.tags);
    app.modal_fields   = e.fields;
    app.modal_link_fields = e.link_fields;
    app.link_picker_query.clear();
}

static void modal_clear(App& app) {
    memset(app.modal_name, 0, sizeof(app.modal_name));
    memset(app.modal_desc, 0, sizeof(app.modal_desc));
    app.modal_tags_str.clear();
    app.modal_fields.clear();
    app.modal_link_fields.clear();
    app.link_picker_query.clear();
}

static Entity modal_build_entity(App& app, const std::string& type) {
    Entity e;
    e.type        = type;
    e.name        = app.modal_name[0] ? app.modal_name : "Unnamed";
    e.description = app.modal_desc;
    e.tags        = split_csv(app.modal_tags_str);
    e.fields      = app.modal_fields;
    e.link_fields = app.modal_link_fields;
    return e;
}
