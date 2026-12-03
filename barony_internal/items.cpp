#include "items.h"
#include "console.h"
#include "json.h"
#include <string>
#include <unordered_map>

namespace items {

namespace {

struct Info {
    std::string name;
    Category category = Category::Unknown;
    int value = 0;
};

std::unordered_map<int, Info> g_items;
std::unordered_map<int, std::string> g_fallback; // "item #N" for unknown ids

Category parseCategory(const std::string& c) {
    if (c == "WEAPON") return Category::Weapon;
    if (c == "ARMOR") return Category::Armor;
    if (c == "AMULET") return Category::Amulet;
    if (c == "RING") return Category::Ring;
    if (c == "POTION") return Category::Potion;
    if (c == "SCROLL") return Category::Scroll;
    if (c == "SPELLBOOK" || c == "TOME_SPELL") return Category::Spellbook;
    if (c == "MAGICSTAFF") return Category::MagicStaff;
    if (c == "GEM") return Category::Gem;
    if (c == "TOOL") return Category::Tool;
    if (c == "FOOD") return Category::Food;
    if (c == "BOOK") return Category::Book;
    if (c == "THROWN") return Category::Thrown;
    return Category::Other;
}

std::wstring gameDir() {
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH) return {};
    std::wstring file(path);
    return file.substr(0, file.find_last_of(L"\\/") + 1);
}

} // namespace

bool load() {
    const std::wstring dir = gameDir();
    json::Value data, names;
    if (!json::parseFile(dir + L"items\\items.json", data)) {
        console::print("  items.json not readable, item names unavailable\n");
        return false;
    }
    json::parseFile(dir + L"lang\\item_names.json", names); // optional: falls back to the internal names

    const json::Value* list = data.get("items");
    const json::Value* nameList = names.get("items");
    if (!list) return false;
    for (const auto& [key, item] : list->object) {
        const json::Value* id = item.get("item_id");
        if (!id || id->type != json::Value::Type::Number) continue;
        Info info;
        info.category = parseCategory(item.str("item_category"));
        info.value = static_cast<int>(item.num("gold_value"));
        const json::Value* n = nameList ? nameList->get(key) : nullptr;
        info.name = n ? n->str("name_identified", key) : key;
        for (char& c : info.name)
            if (c == '_') c = ' ';
        g_items[static_cast<int>(id->number)] = std::move(info);
    }
    console::print("  item data: %zu items\n", g_items.size());
    return true;
}

const char* name(int type) {
    auto it = g_items.find(type);
    if (it != g_items.end()) return it->second.name.c_str();
    auto fb = g_fallback.find(type);
    if (fb == g_fallback.end()) fb = g_fallback.emplace(type, "item #" + std::to_string(type)).first;
    return fb->second.c_str();
}

Category category(int type) {
    auto it = g_items.find(type);
    return it != g_items.end() ? it->second.category : Category::Unknown;
}

int value(int type) {
    auto it = g_items.find(type);
    return it != g_items.end() ? it->second.value : 0;
}

} // namespace items
