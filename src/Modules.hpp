#pragma once

#include "Types.hpp"

#include <map>
#include <string>
#include <vector>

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

static const std::vector<std::string> MODULE_ORDER = {
    "geography","nations","cities","cultures","languages","religions",
    "history","calendars",
    "characters","organizations",
    "economy","military","technology","magic",
    "species","creatures",
};

static const std::string SAVE_FILE = "century_world.dat";
