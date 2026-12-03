#pragma once
#include "pch.h"

// Everything we know about Barony's memory layout (x64 build, April 2026).
// Found by reversing the running game; see the signatures in game.cpp.
namespace game {

// Entity field offsets.
namespace off {
constexpr ptrdiff_t uid       = 0x68;   // uint32
constexpr ptrdiff_t x         = 0xD8;   // double, world units (16 per tile)
constexpr ptrdiff_t y         = 0xE0;   // double
constexpr ptrdiff_t z         = 0xE8;   // double, positive is DOWN (floor is about +7.5)
constexpr ptrdiff_t yaw       = 0xF0;   // double, radians; facing (cos yaw, sin yaw)
constexpr ptrdiff_t sprite    = 0x140;  // int32, model index (models/models.txt line - 1)
constexpr ptrdiff_t velX      = 0x150;  // double, consumed by clipMove
constexpr ptrdiff_t velY      = 0x158;  // double
constexpr ptrdiff_t skill     = 0x288;  // int32[], meaning depends on the behavior
constexpr ptrdiff_t children  = 0x3A0;  // List: [empty], Stat*, then body-part entities
constexpr ptrdiff_t parentUid = 0x3B0;  // uint32, owner of a body part
constexpr ptrdiff_t behavior  = 0x1350; // void(*)(Entity*), the entity's think function
constexpr ptrdiff_t size      = 0x1360; // bytes shown by the inspector
} // namespace off

// skill[] slots (int32 index) per kind of entity.
namespace slot {
constexpr int monsterState  = 0;  // 0 idle, 4 trading with a player, other values: busy
constexpr int monsterTarget = 1;  // uid of the entity it is after, 0 = none
constexpr int goldAmount    = 0;
constexpr int itemType      = 10; // the fields of a floor item (see newItemFromEntity)
constexpr int itemStatus    = 11;
constexpr int itemBeatitude = 12;
constexpr int itemCount     = 13;
constexpr int itemAppearance = 14;
constexpr int itemIdentified = 15;
} // namespace slot

// Stat (creature stats, 0xBB0 bytes) field offsets.
namespace statOff {
// int32[16] proficiencies, in the order of language entries 236-249, 3204, 3340
constexpr ptrdiff_t skills = 0x00;
constexpr int skillCount = 16;
constexpr ptrdiff_t effects = 0x40;       // bool[160]
constexpr int effectCount = 160;
constexpr ptrdiff_t type  = 0xE0;  // int32 monster type (1 human, 2 rat, 9 skeleton, 20 shopkeeper)
constexpr ptrdiff_t hp    = 0x220; // int32
constexpr ptrdiff_t maxHp = 0x224; // int32
constexpr ptrdiff_t mp     = 0x22C; // int32
constexpr ptrdiff_t maxMp  = 0x230; // int32
constexpr ptrdiff_t attributes = 0x234; // int32[6]: STR DEX CON INT PER CHR
constexpr int attributeCount = 6;
constexpr ptrdiff_t xp     = 0x24C; // int32
constexpr ptrdiff_t level  = 0x250; // int32
constexpr ptrdiff_t gold   = 0x254; // int32
constexpr ptrdiff_t hunger = 0x258; // int32, 1000 = full, counts down
constexpr ptrdiff_t effectTimers = 0x354; // int32[160], ticks left
constexpr ptrdiff_t inventory = 0x918;    // List of Item
} // namespace statOff

// Item (0x38 bytes), the inventory element. Layout from newItem().
namespace itemOff {
constexpr ptrdiff_t type       = 0x00; // int32, items.json "item_id"
constexpr ptrdiff_t status     = 0x04; // int32 0 broken .. 4 excellent
constexpr ptrdiff_t beatitude  = 0x08; // int16, negative = cursed
constexpr ptrdiff_t count      = 0x0A; // int16
constexpr ptrdiff_t appearance = 0x0C; // uint32
constexpr ptrdiff_t identified = 0x10; // bool
} // namespace itemOff

// Status effect ids (data/status_effects.json).
namespace eff {
constexpr int asleep = 0, poisoned = 1, stunned = 2, confused = 3, drunk = 4, invisible = 5, blind = 6,
              greasy = 7, messy = 8, fast = 9, paralyzed = 10, levitating = 11, telepath = 12, vomiting = 13,
              bleeding = 14, slow = 15, magicResist = 16, magicReflect = 17, hpRegen = 22, mpRegen = 23,
              pacify = 24, withdrawal = 27, potionStr = 28, webbed = 30, fear = 31, disoriented = 33,
              rooted = 40, weakness = 70, incoherence = 71, curseFlesh = 77, numbingBolt = 78, dizzy = 95,
              frost = 123;
} // namespace eff

constexpr int kMaxPlayers = 4;
constexpr ptrdiff_t kPlayerEntity = 0x18; // Player -> Entity*
constexpr int kShopkeeper = 20;           // monster type
constexpr double kUnitsPerTile = 16.0;

// Barony's intrusive linked list.
struct Node {
    Node* next;
    Node* prev;
    void* list;
    void* element;       // Entity* for the entity list
    void* deconstructor; // frees element; identifies what kind of element it is
};

struct List {
    Node* first;
    Node* last;
};

// The view the world is rendered from (one per local player).
struct Camera {
    double x, y;        // tile units (world units / 16)
    double z;           // world units, positive is down
    double yaw, pitch;  // radians
    int32_t winX, winY, winW, winH; // viewport inside the window, pixels
};

// The level ("map" global). entities lives at +0xD8, which is how we find it.
namespace mapOff {
constexpr ptrdiff_t name     = 0x00; // char[32]
constexpr ptrdiff_t width    = 0x40; // uint32, tiles
constexpr ptrdiff_t height   = 0x44;
constexpr ptrdiff_t tiles    = 0x90; // int32*, [(x * height + y) * 3 + layer], layer 0 floor, 1 wall
constexpr ptrdiff_t entities = 0xD8; // List*
} // namespace mapOff

constexpr int kMinimapStride = 512; // explored[y * 512 + x]: 0 unknown, 1 floor seen, 2 wall seen

template <typename T>
inline T& field(void* entity, ptrdiff_t offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(entity) + offset);
}

inline int32_t& skill(void* entity, int index) { return field<int32_t>(entity, off::skill + index * 4); }

// What an entity is, from its behavior function.
enum class Kind {
    Other, Monster, Player, Item, Gold, Chest, Ladder, Portal,
    BoulderTrap, ArrowTrap, MagicTrap, SpikeTrap, Teleporter,
};
const char* kindName(Kind kind);
inline bool isTrap(Kind k) { return k >= Kind::BoulderTrap && k <= Kind::Teleporter; }

struct Addresses {
    List** entityList = nullptr;     // map.entities (map global + 0xD8)
    uint8_t* map = nullptr;          // the map global
    Camera* camera = nullptr;        // main camera
    void* setShaderCamera = nullptr; // void(Shader*, const float* proj, const float* view, const float* mapSize)
    void* statDeconstructor = nullptr; // deconstructor of the Stat node in an entity's children
    void** players = nullptr;          // Player* players[kMaxPlayers]
    void** playerStats = nullptr;      // Stat* stats[kMaxPlayers]
    uint8_t* godMode = nullptr;        // the game's own god-mode flag, checked in setHP
    void* setHP = nullptr;             // void Entity::setHP(Entity*, int newHp)
    void* clipMove = nullptr;          // double clipMove(double* x, double* y, double vx, double vy, Entity*)
    uint8_t* noclip = nullptr;         // the game's own noclip flag (skips clipMove for players)
    uint8_t* fullbright = nullptr;     // value of the "/fullbright" console variable
    uint8_t* fullbrightGate = nullptr; // "cmovne ebx, eax": only honours fullbright when cheats are on
    uint8_t* minimap = nullptr;        // explored tiles, see kMinimapStride

    // behaviors
    void* actMonster = nullptr;
    void* actPlayer = nullptr;
    void* actItem = nullptr;
    void* actGoldBag = nullptr;
    void* actChest = nullptr;
    void* actLadder = nullptr;
    void* actPortal[2] = {};
    void* actBoulderTrap = nullptr;
    void* actArrowTrap = nullptr;
    void* actMagicTrap[2] = {};
    void* actSpikeTrap = nullptr;
    void* actTeleporter[2] = {};
};

struct CreatureInfo {
    int type = -1;
    int hp = 0;
    int maxHp = 0;
};

extern Addresses addr;

// Resolve all signatures; prints what was found. Returns false if anything required is missing.
bool resolve();

Kind kindOf(void* entity);

inline List* entities() { return addr.entityList ? *addr.entityList : nullptr; }

// The creature's Stat object (monsters keep it in their children list), or nullptr.
inline void* stats(void* entity) {
    if (!addr.statDeconstructor) return nullptr;
    const List& kids = field<List>(entity, off::children);
    for (Node* node = kids.first; node; node = node->next)
        if (node->deconstructor == addr.statDeconstructor && node->element) return node->element;
    return nullptr;
}

inline bool creatureInfo(void* entity, CreatureInfo& out) {
    void* st = stats(entity);
    if (!st) return false;
    out.type = field<int32_t>(st, statOff::type);
    out.hp = field<int32_t>(st, statOff::hp);
    out.maxHp = field<int32_t>(st, statOff::maxHp);
    return true;
}

inline bool hasEffect(void* st, int effect) {
    return st && effect >= 0 && effect < statOff::effectCount && field<bool>(st, statOff::effects + effect);
}

// Index of the player this client controls (the one the camera sits on), or -1.
inline int localPlayer() {
    if (!addr.players || !addr.camera) return -1;
    const double camX = addr.camera->x * 16.0, camY = addr.camera->y * 16.0;
    for (int i = 0; i < kMaxPlayers; ++i) {
        void* player = addr.players[i];
        void* ent = player ? field<void*>(player, kPlayerEntity) : nullptr;
        if (!ent) continue;
        const double dx = field<double>(ent, off::x) - camX, dy = field<double>(ent, off::y) - camY;
        if (dx * dx + dy * dy < 4.0 * 4.0) return i;
    }
    return -1;
}

inline void* localEntity() {
    const int i = localPlayer();
    if (i < 0 || !addr.players[i]) return nullptr;
    return field<void*>(addr.players[i], kPlayerEntity);
}

inline void* localStats() {
    const int i = localPlayer();
    return (i >= 0 && addr.playerStats) ? addr.playerStats[i] : nullptr;
}

// Calls fn(entity) for every entity on the current level.
template <typename Fn>
void forEachEntity(Fn&& fn) {
    List* list = entities();
    if (!list) return;
    for (Node* node = list->first; node; node = node->next)
        if (node->element) fn(node->element);
}

// Find an entity by uid (nullptr if it is gone).
void* entityByUid(uint32_t uid);

// --- level tiles ---
int mapWidth();
int mapHeight();
bool tileWall(int tx, int ty);  // outside the map counts as wall
bool tileFloor(int tx, int ty);
// Is the straight line between two world positions free of walls?
bool lineOfSight(double x0, double y0, double x1, double y1);

} // namespace game
