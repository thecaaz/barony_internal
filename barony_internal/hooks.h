#pragma once
#include "pch.h"

namespace hooks {

// Install the render, camera, HP and mouse hooks (game::resolve() must have succeeded).
bool install();

// Disable hooks, wait until no game thread is inside our code, free the overlay.
void uninstall();

// Counts game threads currently inside our code, so uninstall can wait for them.
struct CallGuard {
    CallGuard();
    ~CallGuard();
};

// The game's Entity::setHP, bypassing our filter (game thread only).
void setHP(void* entity, int hp);

// The real SDL relative-mouse functions (bypassing our hook).
bool sdlGetRelativeMouseMode();
void sdlSetRelativeMouseMode(bool enabled);

} // namespace hooks
