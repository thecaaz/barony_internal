#include "game.h"
#include "memory.h"
#include "console.h"
#include <cmath>

namespace game {

Addresses addr;

namespace {

struct Signature {
    const char* name;
    const char* pattern;
};

// mov r8, [rip+map.entities] ; mov edx, 1 ; mov ecx, 0A6h ; call ...
constexpr Signature kEntityList = {
    "map.entities", "45 33 C9 4C 8B 05 ?? ?? ?? ?? BA 01 00 00 00 B9 A6 00 00 00 E8" };

// lea r10, [rip+camera] in the world render function's prologue
constexpr Signature kCamera = {
    "camera", "4C 8D 15 ?? ?? ?? ?? 48 89 70 E0 4D 8B E8 4C 89 60 D8 48 8B F9" };

// Binds a shader and uploads uProj / uView
constexpr Signature kSetShaderCamera = {
    "SetShaderCamera",
    "40 53 57 48 83 EC 78 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 30 48 89 6C 24 70 "
    "48 8B F9 48 89 74 24 68 48 8B EA 4C 89 74 24 60 49 8B F0 4D 8B F1 E8" };

// Prologues only differ in stack size; re-check these first after a game update.
constexpr Signature kActMonster = {
    "actMonster",
    "48 85 C9 0F 84 ?? ?? ?? ?? 48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 "
    "41 55 41 56 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC 40 0D 00 00" };

constexpr Signature kActPlayer = {
    "actPlayer",
    "48 85 C9 0F 84 ?? ?? ?? ?? 48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 "
    "41 55 41 56 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC C0 0A 00 00" };

// Frees a Stat: calls its destructor, then operator delete(p, 0xBB0)
constexpr Signature kStatDeconstructor = {
    "statDeconstructor", "48 85 C9 74 ?? 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? BA B0 0B 00 00" };

// In setHP: cmp [rbx+1350h], actPlayer ; jne ; cmp byte ptr [godmode], 0 ; je ; mov ebp, [rax+224h] (maxHP)
constexpr Signature kGodMode = {
    "godMode", "4C 39 B3 50 13 00 00 75 0F 80 3D ?? ?? ?? ?? 00 74 06 8B A8 24 02 00 00" };

// Entity::setHP(int): getStats(), clamp to [0, maxHP], store, death bookkeeping
constexpr Signature kSetHP = {
    "setHP", "48 89 5C 24 18 48 89 6C 24 20 57 48 83 EC 30 8B EA 48 8B D9 E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84" };

// lea rdi, [imagebase] ; mov rax, [rdi+rbx*8+players] ; mov rdx, [rax+18h] ; test ; jz ;
// mov rcx, [rdi+rbx*8+stats]  (both arrays addressed as image-relative offsets)
constexpr Signature kPlayerArrays = {
    "players/stats", "48 8D 3D ?? ?? ?? ?? 48 8B 84 DF ?? ?? ?? ?? 48 8B 50 18 48 85 D2 0F 84 ?? ?? ?? ?? 48 8B 8C DF" };

// Item spawning: lea rax, [actItem] ; mov [rbx+1350h], rax ; mov byte [rbx+386h], 1 ; mov [rbx+2B0h] (item type)
constexpr Signature kActItem = {
    "actItem", "48 8D 05 ?? ?? ?? ?? 48 89 83 50 13 00 00 C6 83 86 03 00 00 01 C7 83 B0 02 00 00" };

constexpr Signature kActGoldBag = { "actGoldBag", "40 57 41 57 48 81 EC 88 00 00 00 48 8B 81 ?? ?? ?? ??" };
constexpr Signature kActLadder = { "actLadder", "40 53 57 41 54 48 81 EC 90 00 00 00 33 FF" };
constexpr Signature kActChest = { "actChest", "48 85 C9 0F 85 ?? ?? ?? ?? C3 CC CC CC CC CC CC 4C 8B DC" };

// Trap names: cmp [rsi+1350h], <behavior> ; mov ecx, <language entry> (4349 boulder, 4351 arrow,
// 4352 magic, 4352 magic, 4350 spike) - every lea is 0x13 bytes after the previous one.
constexpr Signature kTrapNames = {
    "trap names",
    "48 8B 86 50 13 00 00 48 8D 0D ?? ?? ?? ?? 48 3B C1 75 07 B9 FD 10 00 00 EB ?? 48 8D 0D ?? ?? ?? ?? 48 3B C1 75 07 "
    "B9 FF 10 00 00 EB ?? 48 8D 0D ?? ?? ?? ?? 48 3B C1 75 07 B9 00 11 00 00 EB ?? 48 8D 0D ?? ?? ?? ?? 48 3B C1 75 07 "
    "B9 00 11 00 00 EB ?? 48 8D 0D ?? ?? ?? ?? 48 3B C1" };

// Entity naming: the two portal behaviors, then the two teleporter behaviors, then the boulder trap.
constexpr Signature kPortalNames = {
    "portal names",
    "48 8D 0D ?? ?? ?? ?? 48 3B C1 0F 84 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 3B C1 0F 84 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? "
    "48 8D 0D ?? ?? ?? ?? 48 3B C2 0F 84 ?? ?? ?? ?? 48 3B C1 0F 84 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 3B C1 75 ?? 40 84 FF "
    "0F 84 ?? ?? ?? ?? B9 FD 10 00 00" };

// Player movement: movsd xmm2, [r15+vel_x] ; cmp byte [noclip], 0 ; jne <no collision> ; ... call clipMove
constexpr Signature kMovement = {
    "noclip/clipMove",
    "F2 41 0F 10 97 50 01 00 00 80 3D ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? 4C 89 7C 24 20 F2 41 0F 10 9F 58 01 00 00 "
    "49 8D 97 E0 00 00 00 49 8D 8F D8 00 00 00 E8" };

// Lighting: movzx eax, byte [fullbright] ; cmp [cheatsEnabled], ebx ; cmovne ebx, eax
constexpr Signature kFullbright = { "fullbright", "0F B6 05 ?? ?? ?? ?? 39 1D ?? ?? ?? ?? 0F 45 D8" };

// Minimap drawing: lea rbx, [explored tiles]
constexpr Signature kMinimap = { "minimap", "48 89 95 80 00 00 00 48 8D 1D ?? ?? ?? ?? F2 44 0F 10 2D" };

uintptr_t scan(const mem::Module& exe, const Signature& sig, bool& ok) {
    const uintptr_t found = mem::findPattern(exe, sig.pattern);
    if (found)
        console::print("  %-16s barony.exe+%llX\n", sig.name, static_cast<unsigned long long>(found - exe.base));
    else
        console::print("  %-16s NOT FOUND\n", sig.name);
    ok &= found != 0;
    return found;
}

void* lea(uintptr_t at) { return reinterpret_cast<void*>(mem::resolveRip(at, 3, 7)); }

} // namespace

bool resolve() {
    const mem::Module exe = mem::getModule();
    bool ok = true;

    console::print("Resolving signatures:\n");
    const uintptr_t entityRef = scan(exe, kEntityList, ok);
    const uintptr_t cameraRef = scan(exe, kCamera, ok);
    addr.setShaderCamera = reinterpret_cast<void*>(scan(exe, kSetShaderCamera, ok));
    addr.actMonster = reinterpret_cast<void*>(scan(exe, kActMonster, ok));
    addr.actPlayer = reinterpret_cast<void*>(scan(exe, kActPlayer, ok));

    // everything below is optional: a missing one only disables its own feature
    bool optional = true;
    addr.statDeconstructor = reinterpret_cast<void*>(scan(exe, kStatDeconstructor, optional));
    if (const uintptr_t god = scan(exe, kGodMode, optional))
        addr.godMode = reinterpret_cast<uint8_t*>(mem::resolveRip(god + 9, 2, 7)); // 80 3D <disp32> 00
    addr.setHP = reinterpret_cast<void*>(scan(exe, kSetHP, optional));
    if (const uintptr_t arrays = scan(exe, kPlayerArrays, optional)) {
        addr.players = reinterpret_cast<void**>(exe.base + *reinterpret_cast<const int32_t*>(arrays + 11));
        addr.playerStats = reinterpret_cast<void**>(exe.base + *reinterpret_cast<const int32_t*>(arrays + 32));
    }

    if (const uintptr_t a = scan(exe, kActItem, optional)) addr.actItem = lea(a);
    addr.actGoldBag = reinterpret_cast<void*>(scan(exe, kActGoldBag, optional));
    addr.actLadder = reinterpret_cast<void*>(scan(exe, kActLadder, optional));
    addr.actChest = reinterpret_cast<void*>(scan(exe, kActChest, optional));
    if (const uintptr_t a = scan(exe, kTrapNames, optional)) {
        addr.actBoulderTrap = lea(a + 0x07);
        addr.actArrowTrap = lea(a + 0x1A);
        addr.actMagicTrap[0] = lea(a + 0x2D);
        addr.actMagicTrap[1] = lea(a + 0x40);
        addr.actSpikeTrap = lea(a + 0x53);
    }
    if (const uintptr_t a = scan(exe, kPortalNames, optional)) {
        addr.actPortal[0] = lea(a + 0x00);
        addr.actPortal[1] = lea(a + 0x10);
        addr.actTeleporter[0] = lea(a + 0x20);
        addr.actTeleporter[1] = lea(a + 0x27);
    }
    if (const uintptr_t a = scan(exe, kMovement, optional)) {
        addr.noclip = reinterpret_cast<uint8_t*>(mem::resolveRip(a + 9, 2, 7));
        addr.clipMove = reinterpret_cast<void*>(mem::resolveRip(a + 0x32, 1, 5));
    }
    if (const uintptr_t a = scan(exe, kFullbright, optional)) {
        addr.fullbright = reinterpret_cast<uint8_t*>(mem::resolveRip(a, 3, 7));
        addr.fullbrightGate = reinterpret_cast<uint8_t*>(a + 13);
    }
    if (const uintptr_t a = scan(exe, kMinimap, optional))
        addr.minimap = reinterpret_cast<uint8_t*>(mem::resolveRip(a + 7, 3, 7));

    // 4C 8B 05 <disp32> starts 3 bytes into the entity signature
    if (entityRef) {
        addr.entityList = reinterpret_cast<List**>(mem::resolveRip(entityRef + 3, 3, 7));
        addr.map = reinterpret_cast<uint8_t*>(addr.entityList) - mapOff::entities;
    }
    // 4C 8D 15 <disp32> is the first instruction of the camera signature
    if (cameraRef) addr.camera = reinterpret_cast<Camera*>(mem::resolveRip(cameraRef, 3, 7));
    return ok;
}

const char* kindName(Kind kind) {
    switch (kind) {
    case Kind::Monster: return "Monster";
    case Kind::Player: return "Player";
    case Kind::Item: return "Item";
    case Kind::Gold: return "Gold";
    case Kind::Chest: return "Chest";
    case Kind::Ladder: return "Exit ladder";
    case Kind::Portal: return "Portal";
    case Kind::BoulderTrap: return "Boulder trap";
    case Kind::ArrowTrap: return "Arrow trap";
    case Kind::MagicTrap: return "Magic trap";
    case Kind::SpikeTrap: return "Spike trap";
    case Kind::Teleporter: return "Teleporter";
    default: return "Entity";
    }
}

Kind kindOf(void* entity) {
    void* b = field<void*>(entity, off::behavior);
    if (!b) return Kind::Other;
    if (b == addr.actMonster) return Kind::Monster;
    if (b == addr.actPlayer) return Kind::Player;
    if (b == addr.actItem) return Kind::Item;
    if (b == addr.actGoldBag) return Kind::Gold;
    if (b == addr.actChest) return Kind::Chest;
    if (b == addr.actLadder) return Kind::Ladder;
    if (b == addr.actPortal[0] || b == addr.actPortal[1]) return Kind::Portal;
    if (b == addr.actBoulderTrap) return Kind::BoulderTrap;
    if (b == addr.actArrowTrap) return Kind::ArrowTrap;
    if (b == addr.actMagicTrap[0] || b == addr.actMagicTrap[1]) return Kind::MagicTrap;
    if (b == addr.actSpikeTrap) return Kind::SpikeTrap;
    if (b == addr.actTeleporter[0] || b == addr.actTeleporter[1]) return Kind::Teleporter;
    return Kind::Other;
}

void* entityByUid(uint32_t uid) {
    void* found = nullptr;
    forEachEntity([&](void* e) {
        if (!found && field<uint32_t>(e, off::uid) == uid) found = e;
    });
    return found;
}

int mapWidth() { return addr.map ? field<int32_t>(addr.map, mapOff::width) : 0; }
int mapHeight() { return addr.map ? field<int32_t>(addr.map, mapOff::height) : 0; }

namespace {
int32_t tileLayer(int tx, int ty, int layer) {
    const int w = mapWidth(), h = mapHeight();
    if (tx < 0 || ty < 0 || tx >= w || ty >= h) return -1;
    const int32_t* tiles = field<int32_t*>(addr.map, mapOff::tiles);
    if (!tiles) return -1;
    return tiles[(tx * h + ty) * 3 + layer];
}
} // namespace

bool tileWall(int tx, int ty) { return tileLayer(tx, ty, 1) != 0; }
bool tileFloor(int tx, int ty) { return tileLayer(tx, ty, 0) > 0; }

bool lineOfSight(double x0, double y0, double x1, double y1) {
    const double dx = x1 - x0, dy = y1 - y0;
    const double len = std::sqrt(dx * dx + dy * dy);
    const int steps = static_cast<int>(len / 4.0) + 1; // a quarter tile per step
    for (int i = 1; i < steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        const int tx = static_cast<int>(std::floor((x0 + dx * t) / kUnitsPerTile));
        const int ty = static_cast<int>(std::floor((y0 + dy * t) / kUnitsPerTile));
        if (tileWall(tx, ty)) return false;
    }
    return true;
}

} // namespace game
