#include "hooks.h"
#include "cheats.h"
#include "config.h"
#include "console.h"
#include "esp.h"
#include "game.h"
#include "menu.h"
#include "minhook/include/MinHook.h"
#include <atomic>
#include <gl/GL.h>

#pragma comment(lib, "opengl32.lib")

namespace hooks {

namespace {
std::atomic<int> g_activeCalls{ 0 }; // game threads currently inside a hook
} // namespace

CallGuard::CallGuard() { ++g_activeCalls; }
CallGuard::~CallGuard() { --g_activeCalls; }

namespace {

// --- camera: void SetShaderCamera(Shader*, const float* proj, const float* view, const float* mapSize)

using SetShaderCameraFn = void*(__fastcall*)(void* shader, const float* proj, const float* view, const float* mapSize);
SetShaderCameraFn oSetShaderCamera = nullptr;

void* __fastcall hkSetShaderCamera(void* shader, const float* proj, const float* view, const float* mapSize) {
    CallGuard guard;
    esp::onCameraUpload(proj, view);
    return oSetShaderCamera(shader, proj, view, mapSize);
}

// --- HP changes: void Entity::setHP(Entity*, int newHp)

using SetHPFn = void*(__fastcall*)(void* entity, int newHp);
SetHPFn oSetHP = nullptr;

void* __fastcall hkSetHP(void* entity, int newHp) {
    CallGuard guard;
    return oSetHP(entity, cheats::filterSetHP(entity, newHp));
}

// --- movement: double clipMove(double* x, double* y, double vx, double vy, Entity* my)

using ClipMoveFn = double(__fastcall*)(double* x, double* y, double vx, double vy, void* entity);
ClipMoveFn oClipMove = nullptr;

double __fastcall hkClipMove(double* x, double* y, double vx, double vy, void* entity) {
    CallGuard guard;
    cheats::filterMove(entity, vx, vy);
    return oClipMove(x, y, vx, vy, entity);
}

// --- monster AI: void actMonster(Entity*)

using ActFn = void(__fastcall*)(void* entity);
ActFn oActMonster = nullptr;

void __fastcall hkActMonster(void* entity) {
    CallGuard guard;
    if (cheats::monsterMayThink(entity)) oActMonster(entity);
}

// --- SDL mouse: keep mouselook from grabbing the cursor while the menu is open

using SetRelativeMouseModeFn = int(__cdecl*)(int enabled);
using GetRelativeMouseModeFn = int(__cdecl*)();
using WarpMouseInWindowFn = void(__cdecl*)(void* window, int x, int y);
SetRelativeMouseModeFn oSetRelativeMouseMode = nullptr; // trampoline once hooked
SetRelativeMouseModeFn g_setRelativeExport = nullptr;
GetRelativeMouseModeFn g_getRelativeExport = nullptr;
WarpMouseInWindowFn oWarpMouseInWindow = nullptr;

int __cdecl hkSetRelativeMouseMode(int enabled) {
    CallGuard guard;
    if (menu::active()) {
        menu::rememberRelativeMouseMode(enabled != 0); // applied when the menu closes
        return 0;
    }
    return oSetRelativeMouseMode(enabled);
}

void __cdecl hkWarpMouseInWindow(void* window, int x, int y) {
    CallGuard guard;
    if (menu::active()) return;
    oWarpMouseInWindow(window, x, y);
}

// --- frame end: void SDL_GL_SwapWindow(SDL_Window*)

using SwapWindowFn = void(__cdecl*)(void* window);
SwapWindowFn oSwapWindow = nullptr;

HGLRC g_overlayContext = nullptr; // legacy context so we can use fixed-function GL
HDC g_overlayDc = nullptr;

void drawOverlay() {
    HDC dc = wglGetCurrentDC();
    HGLRC gameContext = wglGetCurrentContext();
    if (!dc || !gameContext) return;

    bool fresh = false;
    if (g_overlayDc != dc) { // first frame, or the window was recreated
        if (g_overlayContext) wglDeleteContext(g_overlayContext);
        g_overlayContext = wglCreateContext(dc);
        g_overlayDc = dc;
        fresh = true;
    }
    if (!g_overlayContext || !wglMakeCurrent(dc, g_overlayContext)) return;

    menu::frame(dc, fresh); // ImGui frame: wallhack + menu

    wglMakeCurrent(dc, gameContext);
}

void __cdecl hkSwapWindow(void* window) {
    CallGuard guard;
    config::pollBinds(menu::bindsAllowed());
    cheats::tick();
    drawOverlay();
    oSwapWindow(window);
}

bool create(void* target, void* detour, void** original, const char* name) {
    const MH_STATUS status = MH_CreateHook(target, detour, original);
    if (status != MH_OK) {
        console::print("hook %s failed: %s\n", name, MH_StatusToString(status));
        return false;
    }
    console::print("hook %s ok\n", name);
    return true;
}

} // namespace

void setHP(void* entity, int hp) {
    // past our own hook, so one-hit-kill filtering does not apply to deliberate changes
    if (SetHPFn fn = oSetHP ? oSetHP : reinterpret_cast<SetHPFn>(game::addr.setHP)) fn(entity, hp);
}

bool sdlGetRelativeMouseMode() { return g_getRelativeExport && g_getRelativeExport() != 0; }

void sdlSetRelativeMouseMode(bool enabled) {
    // call past our hook (trampoline) if it is installed, else the export itself
    if (SetRelativeMouseModeFn fn = oSetRelativeMouseMode ? oSetRelativeMouseMode : g_setRelativeExport)
        fn(enabled ? 1 : 0);
}

bool install() {
    if (MH_Initialize() != MH_OK) {
        console::print("MinHook init failed\n");
        return false;
    }

    HMODULE sdl = GetModuleHandleW(L"SDL2.dll");
    auto sdlExport = [sdl](const char* name) { return sdl ? reinterpret_cast<void*>(GetProcAddress(sdl, name)) : nullptr; };
    void* swap = sdlExport("SDL_GL_SwapWindow");
    g_setRelativeExport = reinterpret_cast<SetRelativeMouseModeFn>(sdlExport("SDL_SetRelativeMouseMode"));
    g_getRelativeExport = reinterpret_cast<GetRelativeMouseModeFn>(sdlExport("SDL_GetRelativeMouseMode"));
    void* warp = sdlExport("SDL_WarpMouseInWindow");

    bool ok = swap != nullptr;
    ok = ok && create(game::addr.setShaderCamera, reinterpret_cast<void*>(&hkSetShaderCamera),
                      reinterpret_cast<void**>(&oSetShaderCamera), "SetShaderCamera");
    ok = ok && create(swap, reinterpret_cast<void*>(&hkSwapWindow), reinterpret_cast<void**>(&oSwapWindow), "SDL_GL_SwapWindow");
    if (ok) {
        // optional: each one only disables its own feature if missing
        if (game::addr.setHP)
            create(game::addr.setHP, reinterpret_cast<void*>(&hkSetHP), reinterpret_cast<void**>(&oSetHP), "setHP");
        if (game::addr.clipMove)
            create(game::addr.clipMove, reinterpret_cast<void*>(&hkClipMove), reinterpret_cast<void**>(&oClipMove), "clipMove");
        create(game::addr.actMonster, reinterpret_cast<void*>(&hkActMonster), reinterpret_cast<void**>(&oActMonster),
               "actMonster");
        if (g_setRelativeExport)
            create(reinterpret_cast<void*>(g_setRelativeExport), reinterpret_cast<void*>(&hkSetRelativeMouseMode),
                   reinterpret_cast<void**>(&oSetRelativeMouseMode), "SDL_SetRelativeMouseMode");
        if (warp)
            create(warp, reinterpret_cast<void*>(&hkWarpMouseInWindow), reinterpret_cast<void**>(&oWarpMouseInWindow),
                   "SDL_WarpMouseInWindow");
    }
    ok = ok && MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
    if (!ok) {
        MH_Uninitialize();
        return false;
    }
    return true;
}

void uninstall() {
    MH_DisableHook(MH_ALL_HOOKS);
    menu::restoreWindowProc();
    // let any frame or message that is inside our code finish before unloading
    while (g_activeCalls.load() > 0) Sleep(1);
    Sleep(100);
    MH_Uninitialize();
    oSetRelativeMouseMode = nullptr;

    // the overlay context is not current on any thread once the hooks are gone
    menu::shutdown(g_overlayDc, g_overlayContext);
    if (g_overlayContext) wglDeleteContext(g_overlayContext);
    g_overlayContext = nullptr;
    g_overlayDc = nullptr;
}

} // namespace hooks
