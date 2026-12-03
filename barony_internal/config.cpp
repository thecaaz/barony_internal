#include "config.h"
#include "cheats.h"
#include "console.h"
#include "esp.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace config {

namespace {

enum class Type { Bool, Float, Int, Color };

struct Var {
    const char* key;
    Type type;
    void* ptr;
};

std::vector<Var> g_vars;
std::vector<Bind> g_binds;
std::string g_path;
bool g_down[256] = {};

void add(const char* key, bool* v) { g_vars.push_back({ key, Type::Bool, v }); }
void add(const char* key, float* v) { g_vars.push_back({ key, Type::Float, v }); }
void add(const char* key, int* v) { g_vars.push_back({ key, Type::Int, v }); }
void addColor(const char* key, float* v) { g_vars.push_back({ key, Type::Color, v }); }

void registerAll() {
    esp::Settings& s = esp::settings;
    add("esp.enabled", &s.enabled);
    add("esp.boxes", &s.boxes);
    add("esp.health", &s.healthBars);
    add("esp.names", &s.names);
    add("esp.distance", &s.distance);
    add("esp.aiState", &s.aiState);
    add("esp.snaplines", &s.snaplines);
    add("esp.offscreen", &s.offscreenArrows);
    add("esp.players", &s.players);
    add("esp.maxDistance", &s.maxDistance);
    add("esp.items", &s.items);
    add("esp.gold", &s.gold);
    add("esp.chests", &s.chests);
    add("esp.traps", &s.traps);
    add("esp.exits", &s.exits);
    add("esp.itemDistance", &s.itemDistance);
    add("esp.minItemValue", &s.minItemValue);
    add("radar.enabled", &s.radar);
    add("radar.range", &s.radarRange);
    add("radar.size", &s.radarSize);
    add("radar.map", &s.radarMap);
    add("radar.items", &s.radarItems);
    addColor("color.monster", s.monsterColor);
    addColor("color.player", s.playerColor);
    addColor("color.item", s.itemColor);
    addColor("color.gold", s.goldColor);
    addColor("color.trap", s.trapColor);
    addColor("color.exit", s.exitColor);

    add("player.god", &cheats::godMode);
    add("player.noHunger", &cheats::noHunger);
    add("player.infiniteMana", &cheats::infiniteMana);
    add("move.speedHack", &cheats::speedHack);
    add("move.speed", &cheats::speedMultiplier);
    add("move.noclip", &cheats::noclip);
    add("world.fullbright", &cheats::fullbright);
    add("world.revealMap", &cheats::revealMap);
    add("combat.oneHitKill", &cheats::oneHitKill);
    add("combat.killAura", &cheats::killAura);
    add("combat.killAuraRange", &cheats::killAuraRange);
    add("combat.spareShopkeepers", &cheats::spareShopkeepers);
    add("combat.freeze", &cheats::freezeMonsters);
    add("aim.enabled", &cheats::aimbot);
    add("aim.key", &cheats::aimKey);
    add("aim.range", &cheats::aimRange);
    add("aim.fov", &cheats::aimFov);
    add("aim.smooth", &cheats::aimSmooth);
    add("aim.visibleOnly", &cheats::aimVisibleOnly);

    int count = 0;
    cheats::Buff* buffs = cheats::buffs(count);
    static std::vector<std::string> buffKeys; // must outlive g_vars
    buffKeys.reserve(count);
    for (int i = 0; i < count; ++i) {
        buffKeys.push_back("buff." + std::to_string(buffs[i].effect));
        add(buffKeys.back().c_str(), &buffs[i].enabled);
    }

    g_binds = {
        { "bind.esp", "Wallhack", &s.enabled, nullptr },
        { "bind.items", "Item ESP", &s.items, nullptr },
        { "bind.traps", "Trap ESP", &s.traps, nullptr },
        { "bind.radar", "Radar", &s.radar, nullptr },
        { "bind.god", "God mode", &cheats::godMode, nullptr },
        { "bind.speed", "Speed hack", &cheats::speedHack, nullptr },
        { "bind.noclip", "Noclip", &cheats::noclip, nullptr },
        { "bind.fullbright", "Fullbright", &cheats::fullbright, nullptr },
        { "bind.reveal", "Reveal map", &cheats::revealMap, nullptr },
        { "bind.onehit", "One-hit kill", &cheats::oneHitKill, nullptr },
        { "bind.aura", "Kill aura", &cheats::killAura, nullptr },
        { "bind.freeze", "Freeze monsters", &cheats::freezeMonsters, nullptr },
        { "bind.aimbot", "Aimbot", &cheats::aimbot, nullptr },
        { "bind.tpCrosshair", "Teleport to crosshair", nullptr, [] { cheats::teleportToCrosshair(); } },
        { "bind.tpExit", "Teleport to exit", nullptr, [] { cheats::teleportToExit(); } },
        { "bind.killAll", "Kill all monsters", nullptr, [] { cheats::killAll(); } },
    };
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    const size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

void applySetting(const std::string& key, const std::string& value) {
    for (Bind& b : g_binds)
        if (key == b.key) { b.vk = std::atoi(value.c_str()) & 0xFF; return; }
    for (const Var& v : g_vars) {
        if (key != v.key) continue;
        switch (v.type) {
        case Type::Bool: *static_cast<bool*>(v.ptr) = value == "1" || value == "true"; break;
        case Type::Float: *static_cast<float*>(v.ptr) = static_cast<float>(std::atof(value.c_str())); break;
        case Type::Int: *static_cast<int*>(v.ptr) = std::atoi(value.c_str()); break;
        case Type::Color: {
            float* c = static_cast<float*>(v.ptr);
            sscanf_s(value.c_str(), "%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3]);
            break;
        }
        }
        return;
    }
}

} // namespace

void init(HMODULE dll) {
    char path[MAX_PATH];
    const DWORD len = GetModuleFileNameA(dll, path, MAX_PATH);
    if (len && len < MAX_PATH) {
        g_path = path;
        g_path = g_path.substr(0, g_path.find_last_of("\\/") + 1) + "barony_internal.ini";
    }
    registerAll();
    if (load()) console::print("settings loaded from %s\n", g_path.c_str());
}

const char* path() { return g_path.c_str(); }

bool load() {
    if (g_path.empty()) return false;
    FILE* f = nullptr;
    if (fopen_s(&f, g_path.c_str(), "r") != 0 || !f) return false;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        const std::string s = line;
        if (s.empty() || s[0] == '#' || s[0] == ';' || s[0] == '[') continue;
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        applySetting(trim(s.substr(0, eq)), trim(s.substr(eq + 1)));
    }
    fclose(f);
    return true;
}

bool save() {
    if (g_path.empty()) return false;
    FILE* f = nullptr;
    if (fopen_s(&f, g_path.c_str(), "w") != 0 || !f) {
        console::print("could not write %s\n", g_path.c_str());
        return false;
    }
    fprintf(f, "# barony_internal settings\n");
    for (const Var& v : g_vars) {
        switch (v.type) {
        case Type::Bool: fprintf(f, "%s=%d\n", v.key, *static_cast<bool*>(v.ptr) ? 1 : 0); break;
        case Type::Float: fprintf(f, "%s=%g\n", v.key, *static_cast<float*>(v.ptr)); break;
        case Type::Int: fprintf(f, "%s=%d\n", v.key, *static_cast<int*>(v.ptr)); break;
        case Type::Color: {
            const float* c = static_cast<const float*>(v.ptr);
            fprintf(f, "%s=%g,%g,%g,%g\n", v.key, c[0], c[1], c[2], c[3]);
            break;
        }
        }
    }
    for (const Bind& b : g_binds) fprintf(f, "%s=%d\n", b.key, b.vk);
    fclose(f);
    console::print("settings saved to %s\n", g_path.c_str());
    return true;
}

std::vector<Bind>& binds() { return g_binds; }

void pollBinds(bool allowed) {
    for (Bind& b : g_binds) {
        if (!b.vk) continue;
        const bool down = (GetAsyncKeyState(b.vk) & 0x8000) != 0;
        const bool pressed = down && !g_down[b.vk];
        g_down[b.vk] = down;
        if (!pressed || !allowed) continue;
        if (b.toggle) *b.toggle = !*b.toggle;
        if (b.action) b.action();
    }
}

const char* keyName(int vk) {
    static char buffer[32];
    switch (vk) {
    case 0: return "None";
    case VK_LBUTTON: return "Mouse 1";
    case VK_RBUTTON: return "Mouse 2";
    case VK_MBUTTON: return "Mouse 3";
    case VK_XBUTTON1: return "Mouse 4";
    case VK_XBUTTON2: return "Mouse 5";
    case VK_SHIFT: case VK_LSHIFT: return "Shift";
    case VK_RSHIFT: return "R Shift";
    case VK_CONTROL: case VK_LCONTROL: return "Ctrl";
    case VK_RCONTROL: return "R Ctrl";
    case VK_MENU: case VK_LMENU: return "Alt";
    case VK_RMENU: return "R Alt";
    case VK_CAPITAL: return "Caps Lock";
    case VK_TAB: return "Tab";
    case VK_SPACE: return "Space";
    default: break;
    }
    const UINT scan = MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    LONG lparam = static_cast<LONG>(scan << 16);
    if ((vk >= VK_PRIOR && vk <= VK_HELP) || vk == VK_DIVIDE || vk == VK_NUMLOCK) lparam |= 1 << 24; // extended keys
    if (scan && GetKeyNameTextA(lparam, buffer, sizeof(buffer)) > 0) return buffer;
    snprintf(buffer, sizeof(buffer), "Key %d", vk);
    return buffer;
}

} // namespace config
