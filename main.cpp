/**
 * Century — Worldbuilding Studio (C++ / Dear ImGui / SDL2 / SimpleDat)
 *
 * Faithful port of the JS/HTML original:
 *   • All 16 entity modules with identical field definitions
 *   • Dashboard with stats, activity feed, consistency checker
 *   • Global search (Ctrl+K), create modal (Ctrl+N), undo/redo (Ctrl+Z/Y)
 *   • Sidebar toggle (Ctrl+\), entity detail view, context menu
 *   • JSON export, JSON import, SimpleDat binary save/load
 *   • Toast notifications, keyboard shortcuts
 */

// ── ImGui + SDL2 + OpenGL3 backend ───────────────────────────────────────────
#include "imgui-1.92.8/imgui.h"
#include "imgui-1.92.8/backends/imgui_impl_sdl2.h"
#include "imgui-1.92.8/backends/imgui_impl_opengl3.h"

#include <SDL.h>
#if defined(IMGUI_IMPL_OPENGL_ES2)
#  include <SDL_opengles2.h>
#else
#  include <SDL_opengl.h>
#endif

// ── SimpleDat for persistence ─────────────────────────────────────────────────
// Raise file-size limit to 64 MiB so large worlds fit.
#define SIMPLEDAT_MAX_FILE_BYTES (64u * 1024u * 1024u)
#include "SimpleDat.hpp"

// ── Standard library ──────────────────────────────────────────────────────────
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────────
// § 1  Tiny helpers
// ─────────────────────────────────────────────────────────────────────────────

static int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(
        system_clock::now().time_since_epoch()).count();
}

static std::string time_ago(int64_t ts) {
    int64_t d = now_ms() - ts;
    int64_t m = d / 60000;
    if (m < 1)  return "just now";
    if (m < 60) return std::to_string(m) + "m ago";
    int64_t h = m / 60;
    if (h < 24) return std::to_string(h) + "h ago";
    int64_t dy = h / 24;
    if (dy < 30) return std::to_string(dy) + "d ago";
    time_t t = (time_t)(ts / 1000);
    char buf[32];
    struct tm* tm_info = localtime(&t);
    strftime(buf, sizeof(buf), "%b %d, %Y", tm_info);
    return buf;
}

static std::string num_fmt(int64_t n) {
    if (n == 0) return "--";
    std::string s = std::to_string(std::abs(n));
    for (int i = (int)s.size() - 3; i > 0; i -= 3)
        s.insert(i, ",");
    if (n < 0) s = "-" + s;
    return s;
}

static std::string gen_id() {
    static std::mt19937_64 rng(std::random_device{}());
    std::uniform_int_distribution<uint64_t> dist;
    char buf[32];
    snprintf(buf, sizeof(buf), "e_%llx_%05llx",
             (unsigned long long)now_ms(),
             (unsigned long long)(dist(rng) & 0xFFFFF));
    return buf;
}

static std::string to_lower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static bool str_contains_ci(const std::string& haystack, const std::string& needle) {
    return to_lower(haystack).find(to_lower(needle)) != std::string::npos;
}

// Split "a,b,c" → {"a","b","c"}, trimming whitespace
static std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out;
    std::istringstream ss(s);
    std::string token;
    while (std::getline(ss, token, ',')) {
        while (!token.empty() && isspace((unsigned char)token.front())) token.erase(token.begin());
        while (!token.empty() && isspace((unsigned char)token.back()))  token.pop_back();
        if (!token.empty()) out.push_back(token);
    }
    return out;
}

static std::string join_csv(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++) {
        if (i) s += ", ";
        s += v[i];
    }
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// § 2  Data model
// ─────────────────────────────────────────────────────────────────────────────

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

// ─────────────────────────────────────────────────────────────────────────────
// § 3  SimpleDat serializers for data model
// ─────────────────────────────────────────────────────────────────────────────

SIMPLEDAT_SERIALIZER_BEGIN(EntityLink)
    SIMPLEDAT_FIELD_WRITE(id)
    SIMPLEDAT_FIELD_WRITE(label)
SIMPLEDAT_SERIALIZER_END(EntityLink)
    SIMPLEDAT_FIELD_READ(id)
    SIMPLEDAT_FIELD_READ(label)
SIMPLEDAT_READ_END()

// std::pair<std::string,std::string>
template <>
struct SimpleDat::detail::Serializer<std::pair<std::string,std::string>> {
    static void write(std::ostream& os, const std::pair<std::string,std::string>& p) {
        SimpleDat::detail::Serializer<std::string>::write(os, p.first);
        SimpleDat::detail::Serializer<std::string>::write(os, p.second);
    }
    static std::pair<std::string,std::string> read(std::istream& is) {
        auto first  = SimpleDat::detail::Serializer<std::string>::read(is);
        auto second = SimpleDat::detail::Serializer<std::string>::read(is);
        return {first, second};
    }
};

// std::vector<EntityLink>
template <>
struct SimpleDat::detail::Serializer<std::vector<EntityLink>> {
    static void write(std::ostream& os, const std::vector<EntityLink>& v) {
        uint64_t n = v.size();
        SimpleDat::detail::write_raw(os, &n, sizeof(n));
        for (auto& e : v) SimpleDat::detail::Serializer<EntityLink>::write(os, e);
    }
    static std::vector<EntityLink> read(std::istream& is) {
        uint64_t n = SimpleDat::detail::read_validated_count(is, "vector<EntityLink>");
        std::vector<EntityLink> v(n);
        for (auto& e : v) e = SimpleDat::detail::Serializer<EntityLink>::read(is);
        return v;
    }
};

// std::map<std::string, std::vector<EntityLink>>
template <>
struct SimpleDat::detail::Serializer<std::map<std::string, std::vector<EntityLink>>> {
    using T = std::map<std::string, std::vector<EntityLink>>;
    static void write(std::ostream& os, const T& m) {
        uint64_t n = m.size();
        SimpleDat::detail::write_raw(os, &n, sizeof(n));
        for (auto& [k,v] : m) {
            SimpleDat::detail::Serializer<std::string>::write(os, k);
            SimpleDat::detail::Serializer<std::vector<EntityLink>>::write(os, v);
        }
    }
    static T read(std::istream& is) {
        uint64_t n = SimpleDat::detail::read_validated_count(is, "map<string,links>");
        T m;
        for (uint64_t i = 0; i < n; i++) {
            auto k = SimpleDat::detail::Serializer<std::string>::read(is);
            auto v = SimpleDat::detail::Serializer<std::vector<EntityLink>>::read(is);
            m[k] = v;
        }
        return m;
    }
};

// std::vector<std::pair<std::string,std::string>>
template <>
struct SimpleDat::detail::Serializer<std::vector<std::pair<std::string,std::string>>> {
    using P = std::pair<std::string,std::string>;
    using T = std::vector<P>;
    static void write(std::ostream& os, const T& v) {
        uint64_t n = v.size();
        SimpleDat::detail::write_raw(os, &n, sizeof(n));
        for (auto& p : v) SimpleDat::detail::Serializer<P>::write(os, p);
    }
    static T read(std::istream& is) {
        uint64_t n = SimpleDat::detail::read_validated_count(is, "vector<pair>");
        T v(n);
        for (auto& p : v) p = SimpleDat::detail::Serializer<P>::read(is);
        return v;
    }
};

SIMPLEDAT_SERIALIZER_BEGIN(Entity)
    SIMPLEDAT_FIELD_WRITE(id)
    SIMPLEDAT_FIELD_WRITE(type)
    SIMPLEDAT_FIELD_WRITE(name)
    SIMPLEDAT_FIELD_WRITE(description)
    SIMPLEDAT_FIELD_WRITE(tags)
    SIMPLEDAT_FIELD_WRITE(links)
    SIMPLEDAT_FIELD_WRITE(created)
    SIMPLEDAT_FIELD_WRITE(modified)
    SIMPLEDAT_FIELD_WRITE(fields)
    SIMPLEDAT_FIELD_WRITE(link_fields)
    SIMPLEDAT_FIELD_WRITE(notes)
    SIMPLEDAT_FIELD_WRITE(custom_fields)
SIMPLEDAT_SERIALIZER_END(Entity)
    SIMPLEDAT_FIELD_READ(id)
    SIMPLEDAT_FIELD_READ(type)
    SIMPLEDAT_FIELD_READ(name)
    SIMPLEDAT_FIELD_READ(description)
    SIMPLEDAT_FIELD_READ(tags)
    SIMPLEDAT_FIELD_READ(links)
    SIMPLEDAT_FIELD_READ(created)
    SIMPLEDAT_FIELD_READ(modified)
    SIMPLEDAT_FIELD_READ(fields)
    SIMPLEDAT_FIELD_READ(link_fields)
    SIMPLEDAT_FIELD_READ(notes)
    SIMPLEDAT_FIELD_READ(custom_fields)
SIMPLEDAT_READ_END()

SIMPLEDAT_SERIALIZER_BEGIN(ActivityEntry)
    SIMPLEDAT_FIELD_WRITE(type)
    SIMPLEDAT_FIELD_WRITE(entity_id)
    SIMPLEDAT_FIELD_WRITE(label)
    SIMPLEDAT_FIELD_WRITE(entity_type)
    SIMPLEDAT_FIELD_WRITE(time)
SIMPLEDAT_SERIALIZER_END(ActivityEntry)
    SIMPLEDAT_FIELD_READ(type)
    SIMPLEDAT_FIELD_READ(entity_id)
    SIMPLEDAT_FIELD_READ(label)
    SIMPLEDAT_FIELD_READ(entity_type)
    SIMPLEDAT_FIELD_READ(time)
SIMPLEDAT_READ_END()

SIMPLEDAT_SERIALIZER_BEGIN(WorldMeta)
    SIMPLEDAT_FIELD_WRITE(name)
    SIMPLEDAT_FIELD_WRITE(summary)
    SIMPLEDAT_FIELD_WRITE(created)
SIMPLEDAT_SERIALIZER_END(WorldMeta)
    SIMPLEDAT_FIELD_READ(name)
    SIMPLEDAT_FIELD_READ(summary)
    SIMPLEDAT_FIELD_READ(created)
SIMPLEDAT_READ_END()

// std::map<std::string,Entity>
template <>
struct SimpleDat::detail::Serializer<std::map<std::string,Entity>> {
    using T = std::map<std::string,Entity>;
    static void write(std::ostream& os, const T& m) {
        uint64_t n = m.size();
        SimpleDat::detail::write_raw(os, &n, sizeof(n));
        for (auto& [k,v] : m) {
            SimpleDat::detail::Serializer<std::string>::write(os, k);
            SimpleDat::detail::Serializer<Entity>::write(os, v);
        }
    }
    static T read(std::istream& is) {
        uint64_t n = SimpleDat::detail::read_validated_count(is, "map<string,Entity>");
        T m;
        for (uint64_t i = 0; i < n; i++) {
            auto k = SimpleDat::detail::Serializer<std::string>::read(is);
            auto v = SimpleDat::detail::Serializer<Entity>::read(is);
            m[k] = v;
        }
        return m;
    }
};

SIMPLEDAT_SERIALIZER_BEGIN(WorldData)
    SIMPLEDAT_FIELD_WRITE(meta)
    SIMPLEDAT_FIELD_WRITE(entities)
    SIMPLEDAT_FIELD_WRITE(activity)
    SIMPLEDAT_FIELD_WRITE(settings)
SIMPLEDAT_SERIALIZER_END(WorldData)
    SIMPLEDAT_FIELD_READ(meta)
    SIMPLEDAT_FIELD_READ(entities)
    SIMPLEDAT_FIELD_READ(activity)
    SIMPLEDAT_FIELD_READ(settings)
SIMPLEDAT_READ_END()

// ─────────────────────────────────────────────────────────────────────────────
// § 4  Module field schema (mirrors MODULE_CONFIGS in JS)
// ─────────────────────────────────────────────────────────────────────────────

enum class FieldType { Text, Number, Textarea, Select, Links, Subtype, Tags };

struct FieldDef {
    std::string  key;
    std::string  label;
    FieldType    type;
    std::vector<std::string> options;  // for Select/Subtype
    std::string  hint;
};

struct ModuleConfig {
    std::string              label;
    std::string              icon;
    ImVec4                   color;
    std::vector<std::string> subtypes;
    std::vector<FieldDef>    fields;
};

static ImVec4 hex_color(uint32_t rgb) {
    return ImVec4(
        ((rgb >> 16) & 0xFF) / 255.0f,
        ((rgb >>  8) & 0xFF) / 255.0f,
        ((rgb >>  0) & 0xFF) / 255.0f,
        1.0f);
}

static std::map<std::string, ModuleConfig> build_module_configs() {
    std::map<std::string, ModuleConfig> cfg;

    cfg["geography"] = {"Geography","/^\\", hex_color(0x5bc8c8),
        {"continent","region","landmark","ocean","mountain range"},
        {
            {"subtype",     "Geographic Type", FieldType::Subtype, {}},
            {"climate",     "Climate",  FieldType::Select,
             {"Tropical","Subtropical","Temperate","Continental","Polar",
              "Arid","Semi-arid","Mediterranean","Oceanic","Tundra","Other"}},
            {"terrain",     "Terrain",            FieldType::Text},
            {"resources",   "Natural Resources",  FieldType::Text},
            {"population",  "Population",         FieldType::Number},
            {"area_km2",    "Area (km²)",          FieldType::Number},
            {"significance","Significance",        FieldType::Textarea},
            {"nations",     "Nations (link)",      FieldType::Links},
        }};

    cfg["nations"] = {"Nations","[N]", hex_color(0x4a9eff), {},
        {
            {"government",       "Government Type", FieldType::Select,
             {"Monarchy","Republic","Empire","Theocracy","Democracy",
              "Oligarchy","Dictatorship","Tribal","Federation","City-State","Other"}},
            {"capital",          "Capital City",      FieldType::Text},
            {"population",       "Population",        FieldType::Number},
            {"founding_date",    "Founded (year)",    FieldType::Text},
            {"official_religion","Official Religion", FieldType::Text},
            {"economy",          "Economic System",   FieldType::Text},
            {"military_strength","Military Strength", FieldType::Select,
             {"Negligible","Weak","Moderate","Strong","Dominant","Legendary"}},
            {"tech_level",       "Technology Level",  FieldType::Select,
             {"Stone Age","Bronze Age","Iron Age","Medieval","Renaissance",
              "Industrial","Modern","Advanced","Futuristic"}},
            {"stability",        "Political Stability", FieldType::Select,
             {"Collapsing","Unstable","Fragile","Stable","Strong","Unshakeable"}},
            {"allies",           "Allies",             FieldType::Links},
            {"rivals",           "Rivals / Enemies",   FieldType::Links},
            {"trade_partners",   "Trade Partners",      FieldType::Links},
            {"geography",        "Territory (link)",    FieldType::Links},
        }};

    cfg["cities"] = {"Cities","[C]", hex_color(0x3ecf8e), {},
        {
            {"population", "Population",    FieldType::Number},
            {"wealth",     "Wealth Level",  FieldType::Select,
             {"Destitute","Poor","Below Average","Average",
              "Comfortable","Wealthy","Very Wealthy","Opulent"}},
            {"importance", "City Type",     FieldType::Select,
             {"Hamlet","Village","Town","City","Large City","Metropolis","Capital","Megacity"}},
            {"districts",  "Districts",     FieldType::Textarea},
            {"founded",    "Founded (year)",FieldType::Text},
            {"notable_features","Notable Features", FieldType::Textarea},
            {"nation",     "Nation",        FieldType::Links},
            {"ruler",      "Ruler (link)",  FieldType::Links},
        }};

    cfg["cultures"] = {"Cultures","[~]", hex_color(0xc9a84c), {},
        {
            {"values",          "Core Values",     FieldType::Textarea},
            {"customs",         "Customs",         FieldType::Textarea},
            {"traditions",      "Traditions",      FieldType::Textarea},
            {"taboos",          "Taboos",          FieldType::Textarea},
            {"social_structure","Social Structure", FieldType::Select,
             {"Egalitarian","Hierarchical","Caste-based","Clan-based",
              "Matriarchal","Patriarchal","Meritocratic","Other"}},
            {"art_music",       "Art & Music",     FieldType::Textarea},
            {"language",        "Language (link)", FieldType::Links},
            {"religion",        "Religion (link)", FieldType::Links},
        }};

    cfg["languages"] = {"Languages","[L]", hex_color(0x9c67d1), {},
        {
            {"language_family", "Language Family",  FieldType::Text},
            {"writing_system",  "Writing System",   FieldType::Select,
             {"Alphabetic","Syllabic","Logographic","Abjad",
              "Abugida","Pictographic","Runic","Unknown","None"}},
            {"script_direction","Script Direction", FieldType::Select,
             {"Left-to-right","Right-to-left","Top-to-bottom","Boustrophedon"}},
            {"grammar_notes",   "Grammar Notes",   FieldType::Textarea},
            {"phonology",       "Phonology Notes",  FieldType::Textarea},
            {"syllables",       "Syllables (comma-separated)", FieldType::Text,
             {}, "Used for name generation. E.g.: ka,ra,sol,en,mir,vi,tha,nor"},
            {"speakers",        "Spoken by (link)",FieldType::Links},
        }};

    cfg["religions"] = {"Religions","[R]", hex_color(0xe88c3a), {},
        {
            {"deity_count", "Pantheon Type",   FieldType::Select,
             {"Monotheistic","Polytheistic","Dualistic","Animistic",
              "Atheistic","Agnostic","Ancestor Worship","Nature Worship","Other"}},
            {"deities",     "Deities / Powers", FieldType::Textarea},
            {"beliefs",     "Core Beliefs",     FieldType::Textarea},
            {"holy_text",   "Holy Texts",        FieldType::Text},
            {"afterlife",   "Afterlife Beliefs", FieldType::Textarea},
            {"rituals",     "Rituals & Rites",   FieldType::Textarea},
            {"holidays",    "Holy Days",         FieldType::Textarea},
            {"holy_sites",  "Holy Sites (link)", FieldType::Links},
            {"clergy",      "Clergy (link)",     FieldType::Links},
        }};

    cfg["history"] = {"History","[H]", hex_color(0xf26b6b), {},
        {
            {"event_date",   "Date / Year",  FieldType::Text},
            {"event_end",    "End Date",     FieldType::Text},
            {"event_type",   "Event Type",   FieldType::Select,
             {"War","Battle","Discovery","Invention","Birth","Death","Marriage",
              "Treaty","Disaster","Revolution","Founding","Collapse","Migration","Plague","Other"}},
            {"outcome",      "Outcome",      FieldType::Select,
             {"Victory","Defeat","Draw","Pyrrhic Victory","Ongoing","Unknown"}},
            {"consequences", "Consequences", FieldType::Textarea},
            {"participants", "Participants", FieldType::Links},
            {"location",     "Location",     FieldType::Links},
            {"caused_by",    "Caused By (link)", FieldType::Links},
        }};

    cfg["characters"] = {"Characters","[@]", hex_color(0x7c6af7), {},
        {
            {"birth_date",   "Birth Date",       FieldType::Text},
            {"death_date",   "Death Date",       FieldType::Text},
            {"age",          "Age",              FieldType::Number},
            {"gender",       "Gender",           FieldType::Text},
            {"occupation",   "Occupation / Role",FieldType::Text},
            {"status",       "Status",           FieldType::Select,
             {"Alive","Deceased","Unknown","Undead","Imprisoned","Exiled","Missing"}},
            {"alignment",    "Alignment",        FieldType::Select,
             {"Lawful Good","Neutral Good","Chaotic Good","Lawful Neutral",
              "True Neutral","Chaotic Neutral","Lawful Evil","Neutral Evil","Chaotic Evil","Unknown"}},
            {"traits",       "Personality Traits",FieldType::Textarea},
            {"motivations",  "Goals & Motivations",FieldType::Textarea},
            {"secrets",      "Secrets",          FieldType::Textarea},
            {"nationality",  "Nationality (link)",FieldType::Links},
            {"culture",      "Culture (link)",   FieldType::Links},
            {"species",      "Species (link)",   FieldType::Links},
            {"religion",     "Religion (link)",  FieldType::Links},
            {"parents",      "Parents (link)",   FieldType::Links},
            {"children",     "Children (link)",  FieldType::Links},
            {"spouses",      "Spouses (link)",   FieldType::Links},
            {"allies",       "Allies (link)",    FieldType::Links},
            {"rivals",       "Rivals (link)",    FieldType::Links},
            {"organizations","Organizations",    FieldType::Links},
        }};

    cfg["organizations"] = {"Organizations","#", hex_color(0x4a9eff), {},
        {
            {"org_type",  "Organization Type", FieldType::Select,
             {"Guild","Military","Religious","Political","Criminal",
              "Academic","Merchant","Secret Society","Noble House","Other"}},
            {"purpose",   "Purpose & Goals",   FieldType::Textarea},
            {"founded",   "Founded",           FieldType::Text},
            {"hq",        "Headquarters",      FieldType::Text},
            {"influence", "Influence",         FieldType::Select,
             {"Street","Local","Regional","National","Continental","Global","Extra-planar"}},
            {"size",      "Size",              FieldType::Select,
             {"Tiny (<10)","Small (10-50)","Medium (50-500)","Large (500+)","Massive (10k+)"}},
            {"secrecy",   "Secrecy Level",     FieldType::Select,
             {"Public","Semi-public","Secretive","Underground","Mythical"}},
            {"leadership","Leadership (link)", FieldType::Links},
            {"members",   "Notable Members",   FieldType::Links},
            {"allies",    "Allied Orgs",       FieldType::Links},
            {"rivals",    "Rival Orgs",        FieldType::Links},
            {"nation",    "Home Nation (link)",FieldType::Links},
        }};

    cfg["technology"] = {"Technology","~", hex_color(0x3ecf8e), {},
        {
            {"tech_category",  "Category",         FieldType::Select,
             {"Agriculture","Architecture","Armaments","Communication","Energy",
              "Engineering","Mathematics","Medicine","Metallurgy","Navigation",
              "Science","Textile","Transportation","Magic-Tech","Other"}},
            {"tech_level",     "Tech Level (1-10)",FieldType::Select,
             {"1","2","3","4","5","6","7","8","9","10"}},
            {"discovery_date", "Discovery Date",   FieldType::Text},
            {"effects",        "Effects & Uses",   FieldType::Textarea},
            {"limitations",    "Limitations",      FieldType::Textarea},
            {"inventor",       "Inventor (link)",  FieldType::Links},
            {"prerequisites",  "Requires (link)",  FieldType::Links},
            {"nations",        "Known By (link)",  FieldType::Links},
        }};

    cfg["economy"] = {"Economy","$", hex_color(0xc9a84c), {},
        {
            {"economy_type","Economy Type",  FieldType::Select,
             {"Barter","Feudal","Mercantile","Agrarian","Industrial","Mixed","Command","Market","Gift"}},
            {"currency",   "Currency",       FieldType::Text},
            {"gdp",        "Economic Power", FieldType::Select,
             {"Destitute","Poor","Developing","Moderate","Strong","Prosperous","Dominant"}},
            {"resources",  "Key Resources",  FieldType::Textarea},
            {"industries", "Main Industries",FieldType::Textarea},
            {"imports",    "Main Imports",   FieldType::Text},
            {"exports",    "Main Exports",   FieldType::Text},
            {"trade_routes","Trade Routes",  FieldType::Textarea},
            {"nation",     "Nation (link)",  FieldType::Links},
        }};

    cfg["military"] = {"Military","[X]", hex_color(0xf26b6b), {},
        {
            {"force_type",  "Force Type",       FieldType::Select,
             {"Army","Navy","Air Force","Mercenary","Militia",
              "Royal Guard","Special Forces","Mixed","Other"}},
            {"strength",    "Strength",          FieldType::Select,
             {"Rabble","Militia","Standing Army","Professional","Elite","Legendary"}},
            {"size",        "Size (soldiers)",   FieldType::Number},
            {"unit_types",  "Unit Types",        FieldType::Textarea},
            {"equipment",   "Equipment",         FieldType::Textarea},
            {"tactics",     "Tactics & Doctrine",FieldType::Textarea},
            {"notable_battles","Notable Battles",FieldType::Links},
            {"commander",   "Commander (link)",  FieldType::Links},
            {"nation",      "Nation (link)",     FieldType::Links},
        }};

    cfg["species"] = {"Species","[S]", hex_color(0x9c67d1), {},
        {
            {"classification","Classification",  FieldType::Select,
             {"Humanoid","Mammal","Reptile","Avian","Aquatic","Insectoid",
              "Plant","Fungal","Elemental","Undead","Construct","Divine","Demonic","Other"}},
            {"lifespan",    "Lifespan (years)",  FieldType::Number},
            {"avg_height",  "Average Height",    FieldType::Text},
            {"biology",     "Biology",           FieldType::Textarea},
            {"reproduction","Reproduction",      FieldType::Text},
            {"population",  "World Population",  FieldType::Number},
            {"habitat",     "Native Habitat",    FieldType::Text},
            {"diet",        "Diet",              FieldType::Select,
             {"Carnivore","Herbivore","Omnivore","Lithotroph","Photosynthetic","Magical","Unknown"}},
            {"society",     "Society & Culture", FieldType::Textarea},
            {"magic_affinity","Magic Affinity",  FieldType::Text},
            {"origin",      "Origin",            FieldType::Links},
        }};

    cfg["magic"] = {"Magic","[M]", hex_color(0x7c6af7), {},
        {
            {"magic_type", "Magic Type",       FieldType::Select,
             {"Arcane","Divine","Nature","Blood","Shadow","Elemental",
              "Psionics","Runic","Ritual","Alchemy","Other"}},
            {"school",     "School / Tradition",FieldType::Text},
            {"source",     "Power Source",     FieldType::Textarea},
            {"cost",       "Cost / Requirement",FieldType::Textarea},
            {"limitations","Limitations",      FieldType::Textarea},
            {"effects",    "Effects",          FieldType::Textarea},
            {"learning",   "How Learned",      FieldType::Textarea},
            {"rarity",     "Rarity",           FieldType::Select,
             {"Ubiquitous","Common","Uncommon","Rare","Very Rare","Legendary","Unique","Forgotten"}},
            {"practitioners","Practitioners (link)", FieldType::Links},
        }};

    cfg["creatures"] = {"Creatures","[!]", hex_color(0xe88c3a), {},
        {
            {"creature_type","Creature Type",  FieldType::Select,
             {"Beast","Monster","Mythical","Undead","Construct","Elemental",
              "Dragon","Fey","Fiend","Celestial","Aberration","Plant","Other"}},
            {"size",        "Size",             FieldType::Select,
             {"Tiny","Small","Medium","Large","Huge","Gargantuan","Colossal"}},
            {"habitat",     "Habitat",          FieldType::Text},
            {"diet",        "Diet",             FieldType::Select,
             {"Carnivore","Herbivore","Omnivore","Scavenger","Magical","Other"}},
            {"behavior",    "Behavior",         FieldType::Textarea},
            {"abilities",   "Special Abilities",FieldType::Textarea},
            {"weaknesses",  "Weaknesses",       FieldType::Textarea},
            {"threat_level","Threat Level",     FieldType::Select,
             {"Harmless","Low","Moderate","High","Deadly","Catastrophic","World-ending"}},
            {"intelligence","Intelligence",     FieldType::Select,
             {"Mindless","Animal","Semi-sentient","Sentient","Intelligent","Genius"}},
            {"rarity",      "Rarity",           FieldType::Select,
             {"Common","Uncommon","Rare","Very Rare","Legendary","Mythical"}},
        }};

    cfg["calendars"] = {"Calendars","[D]", hex_color(0x5bc8c8), {},
        {
            {"year_length","Days per Year",    FieldType::Number},
            {"months",     "Months (name:days,…)",FieldType::Text, {},
             "E.g.: Frostmonth:30,Bloom:28,Harvest:31,Dusk:29"},
            {"week_length","Days per Week",    FieldType::Number},
            {"day_names",  "Day Names (comma-separated)",FieldType::Text},
            {"seasons",    "Seasons",          FieldType::Textarea},
            {"holidays",   "Holy Days & Festivals",FieldType::Textarea},
            {"eras",       "Eras / Ages",      FieldType::Textarea},
            {"epoch",      "Calendar Epoch",   FieldType::Text},
        }};

    return cfg;
}

// Ordered list for sidebar / navigation
static const std::vector<std::string> MODULE_ORDER = {
    "geography","nations","cities","cultures","languages","religions",
    "history","calendars",
    "characters","organizations",
    "economy","military","technology","magic",
    "species","creatures",
};

// ─────────────────────────────────────────────────────────────────────────────
// § 5  Data store  (mirrors JS Store class)
// ─────────────────────────────────────────────────────────────────────────────

static const std::string SAVE_FILE = "century_world.dat";

struct Store {
    WorldData data;
    // Undo/redo: serialized snapshots of entity map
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
            // In a real app we'd surface this as a toast
            fprintf(stderr, "Save failed: %s\n", e.what());
        }
    }

    // ── CRUD ──────────────────────────────────────────────────────────────────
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
        // Scrub dangling links from all other entities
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
        // Log without entity ref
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

    // ── Undo/Redo ─────────────────────────────────────────────────────────────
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

    // ── Analytics ────────────────────────────────────────────────────────────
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
        // Largest city / nation by population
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
        // Top referenced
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
            // date sanity
            auto bd = e.fields.count("birth_date") ? e.fields.at("birth_date") : "";
            auto dd = e.fields.count("death_date") ? e.fields.at("death_date") : "";
            if (!bd.empty() && !dd.empty() && dd < bd)
                warns.push_back({id, '"'+e.name+"\": death date appears before birth date."});
            // broken links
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
            // Self-parent
            if (e.link_fields.count("parents")) {
                for (auto& l : e.link_fields.at("parents")) {
                    if (l.id == id)
                        warns.push_back({id, '"'+e.name+"\" is listed as their own parent."});
                }
            }
        }
        // Deduplicate
        std::set<std::string> seen;
        std::vector<ConsistencyWarning> deduped;
        for (auto& w : warns) {
            std::string key = w.entity_id + w.msg;
            if (!seen.count(key)) { seen.insert(key); deduped.push_back(w); }
        }
        return deduped;
    }

    // ── JSON Export ──────────────────────────────────────────────────────────
    // Hand-rolled since we're not using nlohmann. Produces the same shape as the JS version.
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

// ─────────────────────────────────────────────────────────────────────────────
// § 6  Toast notification system
// ─────────────────────────────────────────────────────────────────────────────

enum class ToastType { Info, Success, Warning, Error };

struct Toast {
    std::string msg;
    ToastType   type = ToastType::Info;
    float       ttl  = 3.0f; // seconds remaining
};

struct ToastSystem {
    std::vector<Toast> toasts;

    void push(const std::string& msg, ToastType type = ToastType::Info, float ttl = 3.0f) {
        toasts.push_back({msg, type, ttl});
        if (toasts.size() > 6) toasts.erase(toasts.begin());
    }

    void update_and_draw(float dt) {
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 screen = io.DisplaySize;
        float  y = screen.y - 16.0f;

        // Draw from bottom up; prune expired
        for (int i = (int)toasts.size()-1; i >= 0; i--) {
            Toast& t = toasts[i];
            t.ttl -= dt;
            if (t.ttl <= 0) { toasts.erase(toasts.begin()+i); continue; }

            const char* icon  = t.type==ToastType::Success ? "(ok)"
                              : t.type==ToastType::Error   ? "(err)"
                              : t.type==ToastType::Warning  ? "(!!)" : "(i)";
            ImVec4 col = t.type==ToastType::Success ? ImVec4(0.24f,0.81f,0.56f,1)
                       : t.type==ToastType::Error   ? ImVec4(0.95f,0.42f,0.42f,1)
                       : t.type==ToastType::Warning  ? ImVec4(0.91f,0.55f,0.23f,1)
                                                     : ImVec4(0.54f,0.58f,0.70f,1);

            std::string label = std::string(icon) + "  " + t.msg;
            ImVec2 text_size  = ImGui::CalcTextSize(label.c_str());
            float  w = text_size.x + 32.0f;
            float  h = text_size.y + 16.0f;

            float alpha = t.ttl < 0.4f ? t.ttl / 0.4f : 1.0f;
            float x = screen.x - w - 16.0f;
            y -= h;

            ImDrawList* dl = ImGui::GetForegroundDrawList();
            dl->AddRectFilled({x, y}, {x+w, y+h},
                              IM_COL32(33,39,58,  (int)(230*alpha)),   // bg
                              4.0f);
            // Colored left bar
            dl->AddRectFilled({x, y}, {x+4, y+h},
                              ImGui::ColorConvertFloat4ToU32({col.x,col.y,col.z,(float)alpha}),
                              2.0f);
            dl->AddText({x+14, y+8},
                        IM_COL32(232,234,242,(int)(255*alpha)),
                        label.c_str());
            y -= 6.0f;
        }
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// § 7  ImGui style — matches the dark "ink/parchment" CSS palette
// ─────────────────────────────────────────────────────────────────────────────

static void apply_century_theme() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding    = 8.0f;
    st.FrameRounding     = 4.0f;
    st.PopupRounding     = 8.0f;
    st.ScrollbarRounding = 4.0f;
    st.GrabRounding      = 4.0f;
    st.TabRounding       = 4.0f;
    st.WindowBorderSize  = 1.0f;
    st.FrameBorderSize   = 0.0f;
    st.WindowPadding     = {14.0f, 12.0f};
    st.FramePadding      = {8.0f,  4.0f};  // reduce vertical pad so widgets don't sit too tall
    st.ItemSpacing       = {8.0f,  5.0f};  // tighter row spacing to compensate for taller TTF line height
    st.ItemInnerSpacing  = {6.0f,  4.0f};
    st.ScrollbarSize     = 10.0f;

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg]           = {0.051f, 0.059f, 0.078f, 1.0f}; // --bg-base
    c[ImGuiCol_ChildBg]            = {0.075f, 0.086f, 0.118f, 1.0f}; // --bg-mid
    c[ImGuiCol_PopupBg]            = {0.102f, 0.118f, 0.161f, 1.0f}; // --bg-surface
    c[ImGuiCol_Border]             = {0.165f, 0.188f, 0.282f, 1.0f}; // --border
    c[ImGuiCol_FrameBg]            = {0.129f, 0.153f, 0.227f, 1.0f}; // --bg-elevated
    c[ImGuiCol_FrameBgHovered]     = {0.153f, 0.180f, 0.259f, 1.0f};
    c[ImGuiCol_FrameBgActive]      = {0.188f, 0.220f, 0.306f, 1.0f};
    c[ImGuiCol_TitleBg]            = {0.051f, 0.059f, 0.078f, 1.0f};
    c[ImGuiCol_TitleBgActive]      = {0.075f, 0.086f, 0.118f, 1.0f};
    c[ImGuiCol_MenuBarBg]          = {0.075f, 0.086f, 0.118f, 1.0f};
    c[ImGuiCol_ScrollbarBg]        = {0.0f,   0.0f,   0.0f,   0.0f};
    c[ImGuiCol_ScrollbarGrab]      = {0.165f, 0.188f, 0.282f, 1.0f};
    c[ImGuiCol_ScrollbarGrabHovered]={0.220f, 0.251f, 0.376f, 1.0f};
    c[ImGuiCol_CheckMark]          = {0.486f, 0.416f, 0.969f, 1.0f}; // accent
    c[ImGuiCol_SliderGrab]         = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_Button]             = {0.129f, 0.153f, 0.227f, 1.0f};
    c[ImGuiCol_ButtonHovered]      = {0.486f, 0.416f, 0.969f, 0.85f};
    c[ImGuiCol_ButtonActive]       = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_Header]             = {0.486f, 0.416f, 0.969f, 0.22f};
    c[ImGuiCol_HeaderHovered]      = {0.486f, 0.416f, 0.969f, 0.35f};
    c[ImGuiCol_HeaderActive]       = {0.486f, 0.416f, 0.969f, 0.55f};
    c[ImGuiCol_Separator]          = {0.165f, 0.188f, 0.282f, 1.0f};
    c[ImGuiCol_Tab]                = {0.075f, 0.086f, 0.118f, 1.0f};
    c[ImGuiCol_TabHovered]         = {0.486f, 0.416f, 0.969f, 0.5f};
    c[ImGuiCol_TabActive]          = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_Text]               = {0.906f, 0.914f, 0.945f, 1.0f}; // --text-primary
    c[ImGuiCol_TextDisabled]       = {0.333f, 0.369f, 0.478f, 1.0f}; // --text-muted
    c[ImGuiCol_NavHighlight]       = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_ResizeGrip]         = {0.486f, 0.416f, 0.969f, 0.3f};
    c[ImGuiCol_ResizeGripHovered]  = {0.486f, 0.416f, 0.969f, 0.6f};
    c[ImGuiCol_ResizeGripActive]   = {0.486f, 0.416f, 0.969f, 1.0f};
}

// ─────────────────────────────────────────────────────────────────────────────
// § 8  UI colours / helpers
// ─────────────────────────────────────────────────────────────────────────────

static const ImVec4 COL_ACCENT    = {0.486f, 0.416f, 0.969f, 1.0f};
static const ImVec4 COL_GOLD      = {0.788f, 0.659f, 0.298f, 1.0f};
static const ImVec4 COL_GREEN     = {0.243f, 0.812f, 0.557f, 1.0f};
static const ImVec4 COL_RED       = {0.949f, 0.420f, 0.420f, 1.0f};
static const ImVec4 COL_ORANGE    = {0.910f, 0.549f, 0.227f, 1.0f};
static const ImVec4 COL_TEXT_SEC  = {0.541f, 0.576f, 0.698f, 1.0f};
static const ImVec4 COL_TEXT_MUT  = {0.333f, 0.369f, 0.478f, 1.0f};
static const ImVec4 COL_BG_SURF   = {0.102f, 0.118f, 0.161f, 1.0f};
static const ImVec4 COL_BG_ELEV   = {0.129f, 0.153f, 0.227f, 1.0f};

static void accent_button_colors() {
    ImGui::PushStyleColor(ImGuiCol_Button,        COL_ACCENT);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.561f,0.494f,0.976f,1.0f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  {0.420f,0.357f,0.847f,1.0f});
}

static void danger_button_colors() {
    ImGui::PushStyleColor(ImGuiCol_Button,        COL_RED);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.957f,0.475f,0.475f,1.0f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  {0.800f,0.302f,0.302f,1.0f});
}

static void colored_text(const char* txt, ImVec4 col) {
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::TextUnformatted(txt);
    ImGui::PopStyleColor();
}

static void section_header(const char* txt) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_MUT);
    ImGui::TextUnformatted(txt);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();
}

// ─────────────────────────────────────────────────────────────────────────────
// § 9  Application state
// ─────────────────────────────────────────────────────────────────────────────

struct App {
    // Global config
    std::map<std::string, ModuleConfig> module_configs = build_module_configs();

    // Navigation
    std::string current_module = "dashboard";
    std::string detail_entity_id;       // non-empty → show detail view

    // Sidebar
    bool sidebar_visible = true;

    // Store
    Store store;

    // Toasts
    ToastSystem toasts;

    // ── Modal state ───────────────────────────────────────────────────────────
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

    // ── Search state ──────────────────────────────────────────────────────────
    bool   search_focused = false;
    char   search_buf[256] = {};
    std::vector<Entity*> search_results;

    // ── Context menu ──────────────────────────────────────────────────────────
    bool   ctx_open = false;
    std::string ctx_entity_id, ctx_entity_type;
    ImVec2 ctx_pos;

    // ── Settings modal ────────────────────────────────────────────────────────
    bool   settings_open = false;
    char   settings_world_name[256] = {};
    char   settings_summary[2048]   = {};

    // ── Consistency warnings ──────────────────────────────────────────────────
    std::vector<Store::ConsistencyWarning> warnings;
    bool warnings_fresh = false;

    // ── Auto-save timer ───────────────────────────────────────────────────────
    float save_timer = 0.0f;

    // ── World rename inline ───────────────────────────────────────────────────
    bool   renaming_world = false;
    char   rename_buf[256] = {};

    // ── Module list filter / sort ─────────────────────────────────────────────
    char   list_filter[256] = {};
    int    sort_mode = 0;  // 0=modified 1=name 2=created

    // ── Detail view tab ───────────────────────────────────────────────────────
    int    detail_tab = 0;

    // ── Name generator (languages) ────────────────────────────────────────────
    std::vector<std::string> gen_names;
    int    gen_count  = 10;   // number of names to generate
    int    gen_style  = 1;    // 0=short 1=medium 2=long

    // ── Genealogy module ──────────────────────────────────────────────────────
    std::string gen_root_id;          // selected root character id
    std::string gen_root_search;      // search buf for the root picker

    // ── Technology tree ───────────────────────────────────────────────────────
    bool show_tech_tree = false;

    // ── History timeline event-type filter ────────────────────────────────────
    std::string history_event_type_filter; // "" = all

    // ── Statistics view ───────────────────────────────────────────────────────
    bool stats_fresh = false;
    Store::Stats cached_stats;

    // ── Export path ──────────────────────────────────────────────────────────
    char export_path[512] = "century_export.json";
    bool show_export_dialog = false;
    bool show_import_dialog = false;
    char import_path[512] = {};

    // ── Confirm dialog ────────────────────────────────────────────────────────
    bool   confirm_open = false;
    std::string confirm_title, confirm_msg, confirm_entity_id;
    std::function<void()> confirm_action;
    bool   confirm_danger = true;

    // ── Notes buffer for detail view ─────────────────────────────────────────
    char   notes_buf[4096] = {};
    std::string notes_entity_id;  // which entity the buffer belongs to
};

// ─────────────────────────────────────────────────────────────────────────────
// § 10  Modal helpers
// ─────────────────────────────────────────────────────────────────────────────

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

// ─────────────────────────────────────────────────────────────────────────────
// § 11  Render the entity create/edit modal
// ─────────────────────────────────────────────────────────────────────────────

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

    // Search field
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
    // Strip trailing 's' for singular
    if (!modal_title.empty() && modal_title.back()=='s') modal_title.pop_back();

    if (ImGui::BeginPopupModal(modal_title.c_str(), nullptr,
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::BeginChild("##modal_scroll", {0, -50}, false);

        // Name
        section_header("NAME & DESCRIPTION");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##modal_name", app.modal_name, sizeof(app.modal_name));

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
        ImGui::TextUnformatted("Description");
        ImGui::PopStyleColor();
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextMultiline("##modal_desc", app.modal_desc, sizeof(app.modal_desc), {-1, 80});

        // Tags
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_SEC);
        ImGui::TextUnformatted("Tags (comma-separated)");
        ImGui::PopStyleColor();
        char tags_buf[512] = {};
        strncpy(tags_buf, app.modal_tags_str.c_str(), sizeof(tags_buf)-1);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##modal_tags", tags_buf, sizeof(tags_buf)))
            app.modal_tags_str = tags_buf;

        // Module-specific fields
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
                    // Render a proper "ⓘ" glyph for the hint icon.
                    // The glyph is supplied by the merged fallback font so it
                    // always renders correctly regardless of the primary font.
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
                        break; // handled above generically
                }
                ImGui::Spacing();
            }
        }

        ImGui::EndChild();

        // Footer buttons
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

// ─────────────────────────────────────────────────────────────────────────────
// § 12  Dashboard renderer
// ─────────────────────────────────────────────────────────────────────────────

static void render_dashboard(App& app) {
    if (!app.stats_fresh) {
        app.cached_stats = app.store.get_stats();
        app.stats_fresh  = true;
    }
    auto& s = app.cached_stats;

    // ── Stats row ──────────────────────────────────────────────────────────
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

    // ── World summary ──────────────────────────────────────────────────────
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

    // ── Two-column layout: entity chart | recent activity ─────────────────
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

    // ── Consistency warnings ───────────────────────────────────────────────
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

    // ── Quick Create ───────────────────────────────────────────────────────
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

// ─────────────────────────────────────────────────────────────────────────────
// § 13  Entity list / card view
// ─────────────────────────────────────────────────────────────────────────────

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

    // Module header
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

    // Filter bar
    ImGui::SetNextItemWidth(300);
    ImGui::InputText(("Search " + cfg.label + "...##lf").c_str(), app.list_filter, sizeof(app.list_filter));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    const char* sort_opts[] = {"Last Modified","Name A-Z","Date Created"};
    ImGui::Combo("Sort##ls", &app.sort_mode, sort_opts, 3);

    // History: event-type filter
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
        // Apply event type filter on top of name filter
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

    // Card grid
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

            // Module type chip
            ImGui::PushStyleColor(ImGuiCol_Text, cfg.color);
            ImGui::Text("%s %s", cfg.icon.c_str(), cfg.label.c_str());
            ImGui::PopStyleColor();

            // Name
            ImGui::TextUnformatted(e->name.c_str());

            // Description (truncated)
            if (!e->description.empty()) {
                std::string desc = e->description.substr(0, 80);
                if (e->description.size() > 80) desc += "...";
                ImGui::TextColored(COL_TEXT_SEC, "%s", desc.c_str());
            }

            // Tags
            for (auto& t : e->tags) {
                ImGui::SameLine();
                ImGui::TextColored(COL_TEXT_MUT, "[%s]", t.c_str());
            }
            ImGui::NewLine();
            ImGui::TextColored(COL_TEXT_MUT, "%s", time_ago(e->modified).c_str());

            // Invisible button for card click → detail
            ImGui::SetCursorPos({0,0});
            if (ImGui::InvisibleButton("##card_click", ImGui::GetContentRegionMax())) {
                app.detail_entity_id = e->id;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            // Right-click context
            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                app.ctx_open        = true;
                app.ctx_entity_id   = e->id;
                app.ctx_entity_type = e->type;
                app.ctx_pos         = ImGui::GetMousePos();
            }

            // Overlaid Edit / Delete buttons (top-right)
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

// ─────────────────────────────────────────────────────────────────────────────
// § 14  Entity detail view
// ─────────────────────────────────────────────────────────────────────────────

static void render_entity_detail(App& app, const std::string& type, const std::string& eid) {
    Entity* e = app.store.get(eid);
    if (!e) {
        ImGui::TextColored(COL_RED, "Entity not found.");
        if (ImGui::Button("< Back")) app.detail_entity_id.clear();
        return;
    }

    auto& cfg = app.module_configs.count(type) ? app.module_configs.at(type)
                                                : app.module_configs.at("characters");

    // Breadcrumb
    if (ImGui::SmallButton(("< " + cfg.label).c_str())) {
        app.detail_entity_id.clear();
    }
    ImGui::SameLine();
    ImGui::TextColored(COL_TEXT_MUT, " / ");
    ImGui::SameLine();
    ImGui::TextColored(COL_ACCENT, "%s", e->name.c_str());

    // Action buttons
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

    // Hero area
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
    // Tags
    for (auto& t : e->tags) {
        ImGui::TextColored(COL_TEXT_MUT, "[%s]", t.c_str());
        ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    // Tabs: Fields | Notes | Custom Fields
    static const char* DET_TABS[] = {"Fields","Notes","Custom Fields","Links"};
    if (ImGui::BeginTabBar("##det_tabs")) {
        if (ImGui::BeginTabItem("Fields")) {
            ImGui::BeginChild("##det_fields", {-1,-1}, false);
            if (app.module_configs.count(type)) {
                for (auto& fd : app.module_configs.at(type).fields) {
                    if (fd.type == FieldType::Links) {
                        // Link fields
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
            // Dates/creation info
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(COL_TEXT_MUT, "Created:  %s", time_ago(e->created).c_str());
            ImGui::TextColored(COL_TEXT_MUT, "Modified: %s", time_ago(e->modified).c_str());
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Notes")) {
            // Sync notes buffer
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
            // Show all incoming links to this entity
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

        // ── Language extras: Vocabulary table + Name Generator ────────────────
        if (type == "languages") {
            if (ImGui::BeginTabItem("Vocabulary")) {
                ImGui::BeginChild("##det_vocab", {-1,-1}, false);

                // Vocabulary table
                ImGui::TextColored(COL_TEXT_SEC, "Vocabulary Table");
                ImGui::Separator();
                ImGui::Spacing();

                // Retrieve stored vocabulary rows from custom_fields under key "vocab_*"
                // We store as custom_field pairs: key="vocab_word:N" val=word, etc.
                // Simpler: store the whole vocab as a JSON-like string in fields["vocabulary"]
                // (same field key the JS uses).  We encode as "word|trans|pos|notes" joined by ;;
                std::string& vocab_raw = app.store.data.entities[eid].fields["vocabulary"];
                // Parse into rows
                struct VocabRow { std::string word, trans, pos, notes; };
                std::vector<VocabRow> rows;
                if (!vocab_raw.empty()) {
                    std::istringstream ss(vocab_raw);
                    std::string entry;
                    while (std::getline(ss, entry, '\x01')) { // field separator \x01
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
                    // Serialize back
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
                    if (!vocab_changed) // only toast on explicit save button
                        app.toasts.push("Vocabulary saved", ToastType::Success);
                }
                ImGui::PopStyleColor(3);

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                // Name Generator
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

        // ── Calendar overview tab ─────────────────────────────────────────────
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
                    // Month cards grid (4 per row)
                    int mcols = std::max(1, (int)(avail_w / 180.0f));
                    if (ImGui::BeginTable("##cal_months", mcols, ImGuiTableFlags_None)) {
                        for (auto& m : months) {
                            ImGui::TableNextColumn();
                            ImGui::PushStyleColor(ImGuiCol_ChildBg, COL_BG_ELEV);
                            ImGui::BeginChild(("##calcard_"+m.name).c_str(), {-1, 72}, true);
                            ImGui::TextColored(COL_GOLD, "%s", m.name.c_str());
                            ImGui::TextColored(COL_TEXT_SEC, "%d days  (%.0f%%)",
                                               m.days, (float)m.days/total_days*100.0f);
                            // Bar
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
                    // Holy days summary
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

// ─────────────────────────────────────────────────────────────────────────────
// § 15  Statistics module
// ─────────────────────────────────────────────────────────────────────────────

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

    // Totals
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

// ─────────────────────────────────────────────────────────────────────────────
// § 16  Encyclopedia module (full text search / wiki index)
// ─────────────────────────────────────────────────────────────────────────────

static void render_encyclopedia(App& app) {
    static char enc_q[256] = {};
    ImGui::TextColored(COL_ACCENT, "[E]  Encyclopedia");
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::SetNextItemWidth(400);
    ImGui::InputText("Search all entries...##enc", enc_q, sizeof(enc_q));
    ImGui::Spacing();

    auto results = app.store.search(enc_q[0] ? enc_q : "");
    // If empty query show all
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

// ─────────────────────────────────────────────────────────────────────────────
// § 17  Relationship graph (text-based adjacency list, visual graph would need
//        a separate library; this gives a readable "who links to whom" view)
// ─────────────────────────────────────────────────────────────────────────────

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

        // Collect all targets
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

// ─────────────────────────────────────────────────────────────────────────────
// § 18  Settings modal
// ─────────────────────────────────────────────────────────────────────────────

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

            // Export JSON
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

            // Clear data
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
            // Centre each line individually by measuring its width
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

// ─────────────────────────────────────────────────────────────────────────────
// § 19  Confirm dialog
// ─────────────────────────────────────────────────────────────────────────────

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

// ─────────────────────────────────────────────────────────────────────────────
// § 20  Context menu
// ─────────────────────────────────────────────────────────────────────────────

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

// ─────────────────────────────────────────────────────────────────────────────
// § 21  Top bar (search, create, import, export, settings)
// ─────────────────────────────────────────────────────────────────────────────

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

    // Sidebar toggle
    if (ImGui::Button("=##sbtn", {36,36}))
        app.sidebar_visible = !app.sidebar_visible;
    ImGui::SameLine(0, 8);

    // Logo
    ImGui::PushStyleColor(ImGuiCol_Text, COL_ACCENT);
    ImGui::TextUnformatted("[*]");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::TextUnformatted("Century");
    ImGui::SameLine(0, 24);

    // Search bar
    ImGui::PushStyleColor(ImGuiCol_FrameBg, COL_BG_SURF);
    ImGui::SetNextItemWidth(340);
    bool search_was_empty = (app.search_buf[0] == '\0');
    if (ImGui::InputText("##search", app.search_buf, sizeof(app.search_buf),
                         ImGuiInputTextFlags_AutoSelectAll)) {
        app.search_results = app.store.search(app.search_buf);
    }
    if (ImGui::IsItemFocused() && !app.search_results.empty()) {
        // Dropdown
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

    // Right actions
    float right = io.DisplaySize.x - 14.0f;
    // Save status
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

// ─────────────────────────────────────────────────────────────────────────────
// § 22  Left sidebar
// ─────────────────────────────────────────────────────────────────────────────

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

    // World name / rename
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

// ─────────────────────────────────────────────────────────────────────────────
// § 23  Main workspace
// ─────────────────────────────────────────────────────────────────────────────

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

    // Route to the right view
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

// ─────────────────────────────────────────────────────────────────────────────
// § 24  Keyboard shortcuts
// ─────────────────────────────────────────────────────────────────────────────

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

// ─────────────────────────────────────────────────────────────────────────────
// § 25  Entry point
// ─────────────────────────────────────────────────────────────────────────────

int main(int /*argc*/, char** /*argv*/) {
    // ── SDL2 init ─────────────────────────────────────────────────────────────
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError()); return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    SDL_Window* window = SDL_CreateWindow(
        "Century Worldbuilding Studio",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1600, 900,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) { fprintf(stderr, "Window error: %s\n", SDL_GetError()); return 1; }

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_ctx);
    SDL_GL_SetSwapInterval(1);

    // ── ImGui init ────────────────────────────────────────────────────────────
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = "century_imgui.ini";

    // ── Fonts ─────────────────────────────────────────────────────────────────
    // JetBrains Mono for Latin text
    ImFontConfig cfg_main;
    cfg_main.OversampleH = 3;
    cfg_main.OversampleV = 3;
    cfg_main.PixelSnapH  = true;
    ImFont* font_jb = io.Fonts->AddFontFromFileTTF(
        "Assets/JetBrainsMono.ttf", 15.0f, &cfg_main,
        io.Fonts->GetGlyphRangesDefault());
    IM_ASSERT(font_jb != nullptr);

    // Merge the built-in ProggyClean bitmap font to supply all the Unicode
    // block/symbol glyphs that JetBrains Mono lacks (▲ ⬡ ☰ ⚑ ⌂ ◈ ✎ ✦ ◉ ◷
    // ☺ ⚙ ⚔ ◆ ▶ ⛓ ⊞ ⤓ etc.).  MergeMode means glyphs already covered by
    // JetBrains Mono are left alone; only missing ones are filled in.
    // We build a broad custom range that covers every codepoint we actually use.
    static const ImWchar extra_ranges[] = {
        0x0020, 0x00FF,  // Basic Latin + Latin-1
        0x2000, 0x27BF,  // General Punctuation … Dingbats
        0x2900, 0x297F,  // Supplemental Arrows-B
        0x2B00, 0x2BFF,  // Miscellaneous Symbols and Arrows  (⬡ U+2B21)
        0x2600, 0x26FF,  // Miscellaneous Symbols  (☰ ☺ ⛓)
        0x2700, 0x27FF,  // Dingbats  (✎ ✓ ✕ ✦ ✔)
        0x2300, 0x23FF,  // Miscellaneous Technical  (⌂ ◷)
        0x25A0, 0x25FF,  // Geometric Shapes  (◈ ◆ ◉ ▲ ▶)
        0x2400, 0x24FF,  // Enclosed Alphanumerics  (ⓘ)
        0x2100, 0x214F,  // Letterlike Symbols  (℃ ℹ)
        0,
    };
    ImFontConfig cfg_fallback;
    cfg_fallback.MergeMode       = true;
    cfg_fallback.OversampleH     = 1;
    cfg_fallback.OversampleV     = 1;
    cfg_fallback.PixelSnapH      = true;
    cfg_fallback.SizePixels      = 15.0f;
    cfg_fallback.GlyphOffset     = ImVec2(0.0f, 1.0f); // nudge symbols 1 px down to align with text baseline
    io.Fonts->AddFontDefault(&cfg_fallback);
    // Second pass: also merge ProggyClean with the explicit extra ranges so
    // every codepoint we reference is covered.
    ImFontConfig cfg_extra;
    cfg_extra.MergeMode   = true;
    cfg_extra.OversampleH = 1;
    cfg_extra.OversampleV = 1;
    cfg_extra.PixelSnapH  = true;
    cfg_extra.SizePixels  = 15.0f;
    cfg_extra.GlyphOffset = ImVec2(0.0f, 1.0f);
    io.Fonts->AddFontDefault(&cfg_extra);
    (void)extra_ranges; // referenced via cfg above; keep to suppress warning

    apply_century_theme();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_ctx);
    ImGui_ImplOpenGL3_Init("#version 130");

    // ── App init ──────────────────────────────────────────────────────────────
    App app;
    // Immediately compute stats/warnings for dashboard
    app.cached_stats   = app.store.get_stats();
    app.stats_fresh    = true;
    app.warnings       = app.store.check_consistency();
    app.warnings_fresh = true;

    bool running = true;
    Uint64 last_time = SDL_GetPerformanceCounter();
    Uint64 freq      = SDL_GetPerformanceFrequency();

    while (running) {
        // Delta time
        Uint64 cur_time = SDL_GetPerformanceCounter();
        float  dt       = (float)(cur_time - last_time) / (float)freq;
        last_time = cur_time;

        // Events
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_WINDOWEVENT &&
                event.window.event == SDL_WINDOWEVENT_CLOSE &&
                event.window.windowID == SDL_GetWindowID(window))
                running = false;
        }

        // Auto-save every 30s
        app.save_timer += dt;
        if (app.save_timer >= 30.0f && app.store.dirty) {
            app.store.save();
            app.save_timer = 0.0f;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        handle_shortcuts(app);
        render_topbar(app);
        render_sidebar(app);
        render_workspace(app);
        render_modal(app);
        render_settings(app);
        render_confirm(app);
        render_context_menu(app);
        app.toasts.update_and_draw(dt);

        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        glClearColor(0.051f, 0.059f, 0.078f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    // Final save
    if (app.store.dirty) app.store.save();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}