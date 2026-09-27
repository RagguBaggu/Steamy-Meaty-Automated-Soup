#include "UI/CVar.h"

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <variant>

namespace UI {
namespace {

using Value = std::variant<bool, int32_t, float, std::string>;

struct Store {
    // std::less<> so lookups take a string_view without building a string.
    std::map<std::string, Value, std::less<>> values;
    // Values read from the file before anything asked for them: kept as
    // text until the first typed read says what type the CVar is.
    std::map<std::string, std::string, std::less<>> pending;
    std::string path;
    bool dirty = false;
};

Store& GetStore() {
    static Store store;
    return store;
}

// Converts a value read from the file into the type its first reader asks
// for. A value that does not parse as that type is dropped (the reader's
// default wins), so a hand-edited file cannot wedge a setting.
bool ParseAs(const std::string& text, bool& out) {
    if (text == "1" || text == "true") { out = true; return true; }
    if (text == "0" || text == "false") { out = false; return true; }
    return false;
}
bool ParseAs(const std::string& text, int32_t& out) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
    return result.ec == std::errc() && result.ptr == text.data() + text.size();
}
bool ParseAs(const std::string& text, float& out) {
    char* end = nullptr;
    out = std::strtof(text.c_str(), &end);
    return end && *end == '\0' && !text.empty();
}
bool ParseAs(const std::string& text, std::string& out) {
    out = text;
    return true;
}

template <typename T>
T Get(std::string_view name, const T& defaultValue) {
    Store& store = GetStore();
    if (auto it = store.values.find(name); it != store.values.end()) {
        if (const T* value = std::get_if<T>(&it->second)) {
            return *value;
        }
        return defaultValue; // read as a different type than it was set: keep the default
    }
    if (auto it = store.pending.find(name); it != store.pending.end()) {
        T parsed{};
        const bool ok = ParseAs(it->second, parsed);
        store.pending.erase(it);
        if (ok) {
            store.values.emplace(std::string(name), parsed);
            return parsed;
        }
    }
    return defaultValue;
}

template <typename T>
void Set(std::string_view name, const T& value) {
    Store& store = GetStore();
    store.pending.erase(std::string(name));
    auto it = store.values.find(name);
    if (it == store.values.end()) {
        store.values.emplace(std::string(name), value);
        store.dirty = true;
        return;
    }
    if (const T* current = std::get_if<T>(&it->second); current && *current == value) {
        return;
    }
    it->second = value;
    store.dirty = true;
}

std::string ToText(const Value& value) {
    struct Visitor {
        std::string operator()(bool v) const { return v ? "1" : "0"; }
        std::string operator()(int32_t v) const { return std::to_string(v); }
        std::string operator()(float v) const {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.4g", v);
            return buf;
        }
        std::string operator()(const std::string& v) const { return v; }
    };
    return std::visit(Visitor{}, value);
}

} // namespace

bool CVarGetBool(std::string_view name, bool defaultValue) { return Get<bool>(name, defaultValue); }
int32_t CVarGetInt(std::string_view name, int32_t defaultValue) { return Get<int32_t>(name, defaultValue); }
float CVarGetFloat(std::string_view name, float defaultValue) { return Get<float>(name, defaultValue); }
std::string CVarGetString(std::string_view name, std::string_view defaultValue) {
    return Get<std::string>(name, std::string(defaultValue));
}

void CVarSetBool(std::string_view name, bool value) { Set<bool>(name, value); }
void CVarSetInt(std::string_view name, int32_t value) { Set<int32_t>(name, value); }
void CVarSetFloat(std::string_view name, float value) { Set<float>(name, value); }
void CVarSetString(std::string_view name, std::string_view value) { Set<std::string>(name, std::string(value)); }

void CVarClear(std::string_view name) {
    Store& store = GetStore();
    if (auto it = store.values.find(name); it != store.values.end()) {
        store.values.erase(it);
        store.dirty = true;
    }
    store.pending.erase(std::string(name));
}

void CVarLoad(const std::string& path) {
    Store& store = GetStore();
    store.path = path;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            continue;
        }
        store.pending[line.substr(0, eq)] = line.substr(eq + 1);
    }
    store.dirty = false;
}

bool CVarSaveIfDirty() {
    Store& store = GetStore();
    if (!store.dirty || store.path.empty()) {
        return false;
    }
    std::ofstream out(store.path, std::ios::trunc);
    if (!out) {
        return false;
    }
    out << "# Steamy Meaty Automated Soup settings. Written by the app; safe to edit while it is closed.\n";
    // Everything the file held, whether or not this session read it --
    // a CVar for a page not opened this run must not be lost.
    std::map<std::string, std::string> merged(store.pending.begin(), store.pending.end());
    for (const auto& [name, value] : store.values) {
        merged[name] = ToText(value);
    }
    for (const auto& [name, text] : merged) {
        out << name << '=' << text << '\n';
    }
    store.dirty = false;
    return true;
}

} // namespace UI
