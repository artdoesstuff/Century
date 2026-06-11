#pragma once

#include "imgui.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct EntityLink {
    std::string id;
    std::string label;
};

struct Entity {
    std::string id;
    std::string type;         // module key e.g. "characters"
    std::string name;
    std::string description;
    std::vector<std::string> tags;
    std::vector<EntityLink>  links;   // general cross-links
    int64_t created  = 0;
    int64_t modified = 0;
    // All module-specific fields stored here.
    // Scalar string fields:  fields["government"] = "Monarchy"
    // Link fields stored as  link_fields["allies"] = [{id,label}, ...]
    std::map<std::string, std::string>              fields;
    std::map<std::string, std::vector<EntityLink>>  link_fields;
    std::string notes;
    // custom fields: key → value
    std::vector<std::pair<std::string,std::string>> custom_fields;
};

struct ActivityEntry {
    std::string type;       // "created" | "edited" | "deleted"
    std::string entity_id;  // empty when deleted
    std::string label;
    std::string entity_type;
    int64_t     time = 0;
};

struct WorldMeta {
    std::string name    = "My World";
    std::string summary;
    int64_t     created = 0;
};

struct WorldData {
    WorldMeta                  meta;
    std::map<std::string, Entity> entities;
    std::vector<ActivityEntry> activity;
    // settings key→value (theme, etc.)
    std::map<std::string, std::string> settings;
};

enum class FieldType { Text, Number, Textarea, Select, Links, Subtype, Tags };

struct FieldDef {
    std::string  key;
    std::string  label;
    FieldType    type;
    std::vector<std::string> options;
    std::string  hint;
};

struct ModuleConfig {
    std::string              label;
    std::string              icon;
    ImVec4                   color;
    std::vector<std::string> subtypes;
    std::vector<FieldDef>    fields;
};
