#include "names.h"
#include "console.h"
#include <cctype>
#include <fstream>
#include <string>
#include <unordered_map>

namespace names {

namespace {

std::unordered_map<int, std::string> g_lang; // language index -> text
std::unordered_map<int, std::string> g_monster; // monster type -> display name

// Language indices of monster names:
//   types 0..20 (nothing, human, rat, ... shopkeeper) -> 90 + type
//   types 21..36 (kobold ... dummybot, the DLC block) -> 2000 + (type - 21)
//   type 37 (bugbear)                                  -> 6256
// The 0..20 block is confirmed in memory (human=1, rat=2, skeleton=9);
// the later blocks assume the types continue in file order.
int languageIndex(int type) {
    if (type >= 0 && type <= 20) return 90 + type;
    if (type >= 21 && type <= 36) return 2000 + (type - 21);
    if (type == 37) return 6256;
    return -1;
}

std::string capitalize(std::string s) {
    bool start = true;
    for (char& c : s) {
        if (start && std::isalpha(static_cast<unsigned char>(c))) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        start = c == ' ';
    }
    return s;
}

} // namespace

bool load() {
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH) return false;
    std::wstring file(path);
    file = file.substr(0, file.find_last_of(L"\\/") + 1) + L"lang\\en.txt";

    std::ifstream in(file);
    if (!in) {
        console::print("  language file not found, monster names unavailable\n");
        return false;
    }
    // Lines look like: "99 skeleton#"
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || !std::isdigit(static_cast<unsigned char>(line[0]))) continue;
        const size_t space = line.find(' ');
        const size_t end = line.find('#');
        if (space == std::string::npos || end == std::string::npos || end < space) continue;
        g_lang[std::atoi(line.c_str())] = line.substr(space + 1, end - space - 1);
    }
    console::print("  language file: %zu entries\n", g_lang.size());
    return true;
}

const char* skill(int index) {
    // language entries of the 16 proficiencies, in stat-array order
    static const int kSkillEntries[16] = { 236, 237, 238, 239, 240, 241, 242, 243,
                                           244, 245, 246, 247, 248, 249, 3204, 3340 };
    if (index < 0 || index >= 16) return "?";
    const auto text = g_lang.find(kSkillEntries[index]);
    return text != g_lang.end() ? text->second.c_str() : "?";
}

const char* monster(int type) {
    auto cached = g_monster.find(type);
    if (cached != g_monster.end()) return cached->second.c_str();

    std::string name;
    const auto text = g_lang.find(languageIndex(type));
    if (text != g_lang.end() && !text->second.empty())
        name = capitalize(text->second);
    else
        name = "Monster #" + std::to_string(type);
    return g_monster.emplace(type, std::move(name)).first->second.c_str();
}

} // namespace names
