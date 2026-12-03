#pragma once
#include "pch.h"
#include <vector>

// Settings file (barony_internal.ini next to the DLL) and keybinds.
namespace config {

// A key that flips a toggle or runs an action when pressed in game.
struct Bind {
    const char* key;   // name in the ini file
    const char* label; // shown in the menu
    bool* toggle;      // flipped on press, or
    void (*action)();  // run on press
    int vk = 0;        // 0 = unbound
};

// Register every setting and load the file. Call once, before the hooks.
void init(HMODULE dll);
bool save();
bool load();
const char* path();

std::vector<Bind>& binds();

// Game thread, once per frame: fire binds whose key went down. Ignored while the
// game window is in the background or a key is being captured in the menu.
void pollBinds(bool allowed);

// Short display name of a virtual key ("Mouse 4", "F", "None").
const char* keyName(int vk);

} // namespace config
