#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

// Minimal JSON reader, enough for the game's data files (items.json and friends).
namespace json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Value> array;
    std::map<std::string, Value> object;

    const Value* get(const std::string& key) const {
        auto it = object.find(key);
        return it != object.end() ? &it->second : nullptr;
    }
    std::string str(const std::string& key, const std::string& fallback = {}) const {
        const Value* v = get(key);
        if (!v) return fallback;
        if (v->type == Type::String) return v->string;
        if (v->type == Type::Array && !v->array.empty() && v->array[0].type == Type::String) return v->array[0].string;
        return fallback;
    }
    double num(const std::string& key, double fallback = 0) const {
        const Value* v = get(key);
        return v && v->type == Type::Number ? v->number : fallback;
    }
};

// Parse text; returns false on malformed input.
bool parse(const std::string& text, Value& out);

// Read and parse a file.
bool parseFile(const std::wstring& path, Value& out);

} // namespace json
