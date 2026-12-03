#pragma once
#include "pch.h"

// In-game ImGui menu plus the overlay frame (wallhack drawing happens inside it).
namespace menu {

// Flip the menu (INSERT). Safe from any thread; applied on the next frame.
void toggle();
void requestClose();

// True while the menu is open on the game thread (input is being captured).
bool active();

// Keybinds may fire: the game window is in front, the menu is closed and no key is being captured.
bool bindsAllowed();

// Set by the menu's Unload button.
bool unloadRequested();

// Called from the render hook with the overlay context current.
// freshContext: the overlay GL context was (re)created this frame.
void frame(HDC dc, bool freshContext);

// Called from the SDL mouse hooks while the menu is open.
void rememberRelativeMouseMode(bool enabled);

// Give the game window its own window procedure back (first step of unloading).
void restoreWindowProc();

// Tear down ImGui. Call after the hooks are disabled and no game thread is in
// our code, with the overlay context still alive (dc/context as used for drawing).
void shutdown(HDC dc, HGLRC context);

} // namespace menu
