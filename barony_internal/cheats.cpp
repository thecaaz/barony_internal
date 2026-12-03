#include "cheats.h"
#include "console.h"
#include "game.h"
#include "hooks.h"
#include "menu.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace cheats {

bool godMode = true;
bool noHunger = true;
bool infiniteMana = true;

bool speedHack = false;
float speedMultiplier = 2.f;
bool noclip = false;

bool fullbright = false;
bool revealMap = false;

bool oneHitKill = false;
bool killAura = false;
float killAuraRange = 2.5f;
bool spareShopkeepers = true;
bool freezeMonsters = false;
bool aimbot = false;
int aimKey = VK_XBUTTON1;
float aimRange = 12.f;
float aimFov = 60.f;
float aimSmooth = 0.f;
bool aimVisibleOnly = true;

namespace {

using game::field;
namespace off = game::off;
namespace statOff = game::statOff;

constexpr int32_t kFullHunger = 1000;
constexpr int32_t kMaxSkill = 100;
constexpr int32_t kXpForLevel = 100;
constexpr double kPullRadius = 12.0; // world units around the player
constexpr double kPi = 3.14159265358979323846;
constexpr int kBuffTicks = 3000;     // refreshed every frame while a buff is on
constexpr DWORD kKillAuraInterval = 200; // ms

Buff g_buffs[] = {
    { game::eff::invisible, "Invisible", false },
    { game::eff::levitating, "Levitating", false },
    { game::eff::telepath, "Telepathy", false },
    { game::eff::fast, "Speed", false },
    { game::eff::hpRegen, "Health regeneration", false },
    { game::eff::mpRegen, "Mana regeneration", false },
    { game::eff::magicResist, "Magic resistance", false },
    { game::eff::magicReflect, "Reflect magic", false },
    { game::eff::potionStr, "Strength", false },
};
bool g_buffWasOn[sizeof(g_buffs) / sizeof(g_buffs[0])] = {};

constexpr int kBadEffects[] = {
    game::eff::poisoned, game::eff::stunned, game::eff::confused, game::eff::drunk, game::eff::blind,
    game::eff::greasy, game::eff::messy, game::eff::paralyzed, game::eff::vomiting, game::eff::bleeding,
    game::eff::slow, game::eff::withdrawal, game::eff::webbed, game::eff::fear, game::eff::disoriented,
    game::eff::rooted, game::eff::weakness, game::eff::incoherence, game::eff::curseFlesh,
    game::eff::numbingBolt, game::eff::dizzy, game::eff::frost, game::eff::asleep,
};

bool g_weSetGodMode = false; // only clear flags on exit if we were the ones setting them
bool g_weSetNoclip = false;
bool g_gatePatched = false;
uint8_t g_gateOriginal[3] = {};
DWORD g_lastKillAura = 0;
int g_revealCounter = 0;
std::atomic<bool> g_restoreRequested{ false };
std::atomic<bool> g_restored{ false };

double wrapAngle(double a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

bool alive(void* monster, int* type = nullptr) {
    game::CreatureInfo info;
    if (!game::creatureInfo(monster, info) || info.hp <= 0) return false;
    if (type) *type = info.type;
    return true;
}

// Patch "cmovne ebx, eax" to "mov ebx, eax; nop": the renderer then honours the
// fullbright console variable without the game's cheat switch.
bool patchGate(bool on) {
    uint8_t* at = game::addr.fullbrightGate;
    if (!at || on == g_gatePatched) return at != nullptr;
    DWORD old;
    if (!VirtualProtect(at, 3, PAGE_EXECUTE_READWRITE, &old)) return false;
    if (on) {
        if (at[0] != 0x0F || at[1] != 0x45 || at[2] != 0xD8) { // not what we expect: leave it alone
            VirtualProtect(at, 3, old, &old);
            return false;
        }
        memcpy(g_gateOriginal, at, 3);
        at[0] = 0x8B; at[1] = 0xD8; at[2] = 0x90;
    } else {
        memcpy(at, g_gateOriginal, 3);
    }
    VirtualProtect(at, 3, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 3);
    g_gatePatched = on;
    return true;
}

// A floor tile next to (x, y) that is free, preferring the one closest to `from`.
bool freeSpotNear(double x, double y, double fromX, double fromY, double& outX, double& outY) {
    const int tx = static_cast<int>(std::floor(x / game::kUnitsPerTile));
    const int ty = static_cast<int>(std::floor(y / game::kUnitsPerTile));
    double best = 1e18;
    bool found = false;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            const int nx = tx + dx, ny = ty + dy;
            if (game::tileWall(nx, ny) || !game::tileFloor(nx, ny)) continue;
            const double cx = (nx + 0.5) * game::kUnitsPerTile, cy = (ny + 0.5) * game::kUnitsPerTile;
            const double d = (cx - fromX) * (cx - fromX) + (cy - fromY) * (cy - fromY);
            if (d < best) { best = d; outX = cx; outY = cy; found = true; }
        }
    return found;
}

void placePlayer(void* me, double x, double y) {
    field<double>(me, off::x) = x;
    field<double>(me, off::y) = y;
    field<double>(me, off::velX) = 0;
    field<double>(me, off::velY) = 0;
}

void aim(void* me) {
    if (!aimbot || !aimKey || menu::active()) return;
    if (!(GetAsyncKeyState(aimKey) & 0x8000)) return;
    const double px = field<double>(me, off::x), py = field<double>(me, off::y);
    const double yaw = field<double>(me, off::yaw);
    const double fov = aimFov * kPi / 180.0;
    const double range = aimRange * game::kUnitsPerTile;

    double bestScore = 1e18, bestAngle = 0;
    bool found = false;
    game::forEachEntity([&](void* e) {
        if (game::kindOf(e) != game::Kind::Monster || !alive(e)) return;
        const double dx = field<double>(e, off::x) - px, dy = field<double>(e, off::y) - py;
        const double dist = std::sqrt(dx * dx + dy * dy);
        if (dist > range || dist < 1.0) return;
        const double angle = std::atan2(dy, dx);
        const double diff = std::fabs(wrapAngle(angle - yaw));
        if (diff > fov) return;
        if (aimVisibleOnly && !game::lineOfSight(px, py, px + dx, py + dy)) return;
        const double score = diff * 4.0 + dist / game::kUnitsPerTile; // mostly "closest to the crosshair"
        if (score < bestScore) { bestScore = score; bestAngle = angle; found = true; }
    });
    if (!found) return;
    const double delta = wrapAngle(bestAngle - yaw);
    const double t = 1.0 - std::clamp(static_cast<double>(aimSmooth), 0.0, 0.95);
    field<double>(me, off::yaw) = yaw + delta * t;
}

void runKillAura(void* me) {
    if (!killAura || !me || !game::addr.setHP) return;
    const DWORD now = GetTickCount();
    if (now - g_lastKillAura < kKillAuraInterval) return;
    g_lastKillAura = now;
    const double px = field<double>(me, off::x), py = field<double>(me, off::y);
    const double range = killAuraRange * game::kUnitsPerTile;
    game::forEachEntity([&](void* e) {
        int type = -1;
        if (game::kindOf(e) != game::Kind::Monster || !alive(e, &type)) return;
        if (spareShopkeepers && type == game::kShopkeeper) return;
        const double dx = field<double>(e, off::x) - px, dy = field<double>(e, off::y) - py;
        if (dx * dx + dy * dy <= range * range) hooks::setHP(e, 0);
    });
}

void applyBuffs(void* st) {
    for (size_t i = 0; i < sizeof(g_buffs) / sizeof(g_buffs[0]); ++i) {
        const Buff& b = g_buffs[i];
        if (b.enabled) {
            setEffect(b.effect, true, kBuffTicks);
        } else if (g_buffWasOn[i] && st) {
            setEffect(b.effect, false, 0);
        }
        g_buffWasOn[i] = b.enabled;
    }
}

void applyReveal() {
    uint8_t* explored = game::addr.minimap;
    if (!explored || !game::addr.map) return;
    const int w = std::min(game::mapWidth(), game::kMinimapStride);
    const int h = std::min(game::mapHeight(), game::kMinimapStride);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t& cell = explored[y * game::kMinimapStride + x];
            if (cell) continue;
            if (game::tileWall(x, y)) cell = 2;
            else if (game::tileFloor(x, y)) cell = 1;
        }
}

template <typename Fn>
void forEachInventoryItem(Fn&& fn) {
    void* st = game::localStats();
    if (!st) return;
    const game::List& inv = field<game::List>(st, statOff::inventory);
    for (game::Node* node = inv.first; node; node = node->next)
        if (node->element) fn(node->element);
}

} // namespace

Buff* buffs(int& count) {
    count = static_cast<int>(sizeof(g_buffs) / sizeof(g_buffs[0]));
    return g_buffs;
}

void setEffect(int effect, bool on, int ticks) {
    void* st = game::localStats();
    if (!st || effect < 0 || effect >= statOff::effectCount) return;
    field<bool>(st, statOff::effects + effect) = on;
    int32_t& timer = field<int32_t>(st, statOff::effectTimers + effect * 4);
    timer = on ? std::max(timer, ticks) : 0;
}

void maxSkills() {
    void* st = game::localStats();
    if (!st) return;
    auto* skills = &field<int32_t>(st, statOff::skills);
    for (int i = 0; i < statOff::skillCount; ++i) skills[i] = kMaxSkill;
    console::print("all skills set to %d\n", kMaxSkill);
}

void levelUp() {
    if (void* st = game::localStats()) {
        field<int32_t>(st, statOff::xp) = kXpForLevel;
        console::print("XP set to %d, level up incoming\n", kXpForLevel);
    }
}

void pullMonsters() {
    void* me = game::localEntity();
    if (!me) return;
    const double px = field<double>(me, off::x), py = field<double>(me, off::y);
    int count = 0;
    game::forEachEntity([&](void* e) { if (game::kindOf(e) == game::Kind::Monster) ++count; });
    int i = 0; // spread them on a small ring so they don't all stand inside each other
    game::forEachEntity([&](void* e) {
        if (game::kindOf(e) != game::Kind::Monster) return;
        const double angle = 2.0 * kPi * i++ / (count ? count : 1);
        field<double>(e, off::x) = px + std::cos(angle) * kPullRadius;
        field<double>(e, off::y) = py + std::sin(angle) * kPullRadius;
    });
    console::print("pulled %d monsters to you\n", count);
}

void killAll() {
    if (!game::addr.setHP) return;
    int killed = 0;
    game::forEachEntity([&](void* e) {
        int type = -1;
        if (game::kindOf(e) != game::Kind::Monster || !alive(e, &type)) return;
        if (spareShopkeepers && type == game::kShopkeeper) return;
        hooks::setHP(e, 0);
        ++killed;
    });
    console::print("killed %d monsters\n", killed);
}

void clearBadEffects() {
    for (int e : kBadEffects) setEffect(e, false, 0);
    console::print("bad status effects cleared\n");
}

void identifyAll() {
    int n = 0;
    forEachInventoryItem([&](void* item) { field<bool>(item, game::itemOff::identified) = true; ++n; });
    console::print("identified %d items\n", n);
}

void uncurseAll() {
    int n = 0;
    forEachInventoryItem([&](void* item) {
        int16_t& b = field<int16_t>(item, game::itemOff::beatitude);
        if (b < 0) { b = 0; ++n; }
    });
    console::print("uncursed %d items\n", n);
}

void blessAll(int level) {
    forEachInventoryItem([&](void* item) {
        int16_t& b = field<int16_t>(item, game::itemOff::beatitude);
        b = static_cast<int16_t>(std::max<int>(b, level));
    });
    console::print("all items blessed to at least +%d\n", level);
}

void repairAll() {
    forEachInventoryItem([&](void* item) { field<int32_t>(item, game::itemOff::status) = 4; });
    console::print("all items repaired\n");
}

bool teleportTo(void* target) {
    void* me = game::localEntity();
    if (!me || !target || target == me) return false;
    const double px = field<double>(me, off::x), py = field<double>(me, off::y);
    double x, y;
    if (!freeSpotNear(field<double>(target, off::x), field<double>(target, off::y), px, py, x, y)) return false;
    placePlayer(me, x, y);
    return true;
}

bool teleportToExit() {
    void* exit = nullptr;
    game::forEachEntity([&](void* e) {
        const game::Kind k = game::kindOf(e);
        if (k == game::Kind::Ladder || (k == game::Kind::Portal && !exit)) exit = e;
    });
    if (!exit) {
        console::print("no exit found on this level\n");
        return false;
    }
    const bool ok = teleportTo(exit);
    console::print(ok ? "teleported to the exit\n" : "no free spot next to the exit\n");
    return ok;
}

bool teleportToCrosshair() {
    void* me = game::localEntity();
    if (!me) return false;
    const double px = field<double>(me, off::x), py = field<double>(me, off::y);
    const double yaw = field<double>(me, off::yaw);
    const double dx = std::cos(yaw), dy = std::sin(yaw);
    constexpr double kStep = 2.0, kMax = 40 * 16.0, kBackOff = 6.0;
    double last = 0;
    for (double d = kStep; d <= kMax; d += kStep) {
        const int tx = static_cast<int>(std::floor((px + dx * d) / game::kUnitsPerTile));
        const int ty = static_cast<int>(std::floor((py + dy * d) / game::kUnitsPerTile));
        if (game::tileWall(tx, ty) || !game::tileFloor(tx, ty)) break;
        last = d;
    }
    if (last <= kBackOff) return false;
    placePlayer(me, px + dx * (last - kBackOff), py + dy * (last - kBackOff));
    return true;
}

void revealMapOnce() {
    applyReveal();
    console::print("map revealed\n");
}

void tick() {
    if (g_restoreRequested) { // unloading: undo everything here, on the game thread
        if (!g_restored) restore();
        g_restored = true;
        return;
    }
    if (uint8_t* flag = game::addr.godMode) {
        if (godMode) { *flag = 1; g_weSetGodMode = true; }
        else if (g_weSetGodMode) { *flag = 0; g_weSetGodMode = false; }
    }
    if (uint8_t* flag = game::addr.noclip) {
        if (noclip) { *flag = 1; g_weSetNoclip = true; }
        else if (g_weSetNoclip) { *flag = 0; g_weSetNoclip = false; }
    }
    if (game::addr.fullbright) {
        if (fullbright && patchGate(true)) *game::addr.fullbright = 1;
        else if (!fullbright && g_gatePatched) { *game::addr.fullbright = 0; patchGate(false); }
    }
    if (revealMap && ++g_revealCounter >= 30) { // twice a second is plenty
        g_revealCounter = 0;
        applyReveal();
    }

    void* st = game::localStats();
    if (st) {
        if (noHunger) {
            int32_t& hunger = field<int32_t>(st, statOff::hunger);
            if (hunger < kFullHunger) hunger = kFullHunger;
        }
        if (infiniteMana) field<int32_t>(st, statOff::mp) = field<int32_t>(st, statOff::maxMp);
        applyBuffs(st);
    }

    if (void* me = game::localEntity()) {
        aim(me);
        runKillAura(me);
    }
}

int filterSetHP(void* entity, int newHp) {
    if (!oneHitKill || !entity) return newHp;
    if (game::kindOf(entity) != game::Kind::Monster) return newHp;
    void* st = game::stats(entity);
    if (!st) return newHp;
    // only damage turns into a kill; healing and regeneration are left alone
    return newHp < field<int32_t>(st, statOff::hp) ? 0 : newHp;
}

void filterMove(void* entity, double& vx, double& vy) {
    if (!speedHack || !entity || entity != game::localEntity()) return;
    vx *= speedMultiplier;
    vy *= speedMultiplier;
}

bool monsterMayThink(void* entity) {
    if (!freezeMonsters || !entity) return true;
    game::CreatureInfo info;
    // dead monsters still need their think function to die properly
    return !game::creatureInfo(entity, info) || info.hp <= 0;
}

void restore() {
    if (g_weSetGodMode && game::addr.godMode) *game::addr.godMode = 0;
    if (g_weSetNoclip && game::addr.noclip) *game::addr.noclip = 0;
    if (g_gatePatched) {
        if (game::addr.fullbright) *game::addr.fullbright = 0;
        patchGate(false);
    }
    for (size_t i = 0; i < sizeof(g_buffs) / sizeof(g_buffs[0]); ++i)
        if (g_buffs[i].enabled) setEffect(g_buffs[i].effect, false, 0);
    g_weSetGodMode = g_weSetNoclip = false;
}

bool restoreOnGameThread(DWORD timeoutMs) {
    g_restoreRequested = true;
    for (DWORD waited = 0; !g_restored && waited < timeoutMs; waited += 10) Sleep(10);
    return g_restored;
}

} // namespace cheats
