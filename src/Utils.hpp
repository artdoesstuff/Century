#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <random>
#include <sstream>
#include <string>
#include <vector>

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
