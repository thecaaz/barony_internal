#pragma once
#include "pch.h"

struct ImDrawList;

namespace esp {

struct Settings {
    // creatures
    bool enabled = true;
    bool boxes = true;
    bool healthBars = true;
    bool names = true;
    bool distance = true;
    bool aiState = true;        // "Asleep", "Hunting you", ...
    bool snaplines = false;
    bool offscreenArrows = true;
    bool players = true;        // other players (multiplayer)
    float maxDistance = 60.f;   // tiles

    // world
    bool items = true;
    bool gold = true;
    bool chests = true;
    bool traps = true;
    bool exits = true;
    float itemDistance = 25.f;  // tiles, items / gold / chests / traps
    int minItemValue = 0;       // hide items worth less than this (gold value)

    // radar
    bool radar = true;
    float radarRange = 20.f;    // tiles from the centre to the edge
    float radarSize = 200.f;    // pixels
    bool radarMap = true;       // draw the walls around you
    bool radarItems = true;

    float monsterColor[4] = { 1.f, 0.32f, 0.32f, 1.f };
    float playerColor[4] = { 0.35f, 0.9f, 0.45f, 1.f };
    float itemColor[4] = { 0.95f, 0.85f, 0.45f, 1.f };
    float goldColor[4] = { 1.f, 0.78f, 0.15f, 1.f };
    float trapColor[4] = { 1.f, 0.55f, 0.1f, 1.f };
    float exitColor[4] = { 0.3f, 0.95f, 0.85f, 1.f };
};
extern Settings settings;

// Live numbers for the Info tab, refreshed every frame the world is rendered.
struct Debug {
    bool worldVisible = false;
    double cameraX = 0, cameraY = 0, cameraZ = 0; // world units
    float eye[3] = {};                            // from the view matrix (GL space)
    int monsters = 0;
    int drawn = 0;
    int items = 0;
    int traps = 0;
};
extern Debug debug;

// Called from the SetShaderCamera hook with the matrices the world is rendered with.
void onCameraUpload(const float* proj, const float* view);

// Draw this frame's wallhack into the given draw list (ImGui background list).
void draw(ImDrawList* list);

// The radar window. interactive: the menu is open, so it can be dragged.
void drawRadar(bool interactive);

} // namespace esp
