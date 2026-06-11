#pragma once

// Raise file-size limit to 64 MiB so large worlds fit.
#define SIMPLEDAT_MAX_FILE_BYTES (64u * 1024u * 1024u)
#include "SimpleDat.hpp"

#include "Types.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

SIMPLEDAT_SERIALIZER_BEGIN(EntityLink)
    SIMPLEDAT_FIELD_WRITE(id)
    SIMPLEDAT_FIELD_WRITE(label)
SIMPLEDAT_SERIALIZER_END(EntityLink)
    SIMPLEDAT_FIELD_READ(id)
    SIMPLEDAT_FIELD_READ(label)
SIMPLEDAT_READ_END()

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
