#pragma once
#include "pch.h"

// Cheats on the local player and the level. tick() runs once per frame on the game
// thread (inside the SwapWindow hook), and so does the menu, so the menu may call the
// one-shot actions directly.
namespace cheats {

// --- player ---
extern bool godMode;      // the game's own god-mode flag: setHP keeps players at max HP
extern bool noHunger;     // keeps hunger topped up
extern bool infiniteMana; // keeps MP at max

// --- movement ---
extern bool speedHack;
extern float speedMultiplier; // applied to the player's movement in clipMove
extern bool noclip;           // the game's own noclip flag

// --- world ---
extern bool fullbright;
extern bool revealMap;   // keeps the whole level filled in on the minimap / map

// --- combat ---
extern bool oneHitKill;  // any damage to a monster kills it (via the setHP hook)
extern bool killAura;    // monsters within killAuraRange die
extern float killAuraRange; // tiles
extern bool spareShopkeepers; // kill aura / kill all leave shopkeepers alone
extern bool freezeMonsters;   // monsters skip their think function
extern bool aimbot;           // turn towards the best target while aimKey is held
extern int aimKey;            // virtual key
extern float aimRange;        // tiles
extern float aimFov;          // degrees either side of the crosshair
extern float aimSmooth;       // 0 = snap, 0.9 = slow
extern bool aimVisibleOnly;

// --- status effects that can be kept on permanently ---
struct Buff {
    int effect;
    const char* label;
    bool enabled;
};
Buff* buffs(int& count);

// --- one-shot actions (game thread) ---
void maxSkills();          // every skill to 100
void levelUp();            // XP to 100, the game levels you up
void pullMonsters();       // move every monster next to you
void killAll();
void clearBadEffects();
void identifyAll();
void uncurseAll();
void blessAll(int level);  // beatitude of every item at least `level`
void repairAll();
bool teleportToExit();
bool teleportToCrosshair();
bool teleportTo(void* entity);
void revealMapOnce();

// The real (game) action for a status effect.
void setEffect(int effect, bool on, int ticks);

void tick();

// --- called from hooks ---
int filterSetHP(void* entity, int newHp);                 // returns the HP the game should set
void filterMove(void* entity, double& vx, double& vy);    // clipMove: speed hack
bool monsterMayThink(void* entity);                       // actMonster: false = frozen

// Undo anything we changed in the game. restoreOnGameThread asks the next tick to do
// it (so code patches never race the renderer) and waits; restore() is the fallback.
bool restoreOnGameThread(DWORD timeoutMs);
void restore();

} // namespace cheats
