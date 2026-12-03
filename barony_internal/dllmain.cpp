#include "pch.h"
#include "cheats.h"
#include "config.h"
#include "console.h"
#include "game.h"
#include "hooks.h"
#include "items.h"
#include "menu.h"
#include "names.h"

namespace {

bool keyPressed(int vk) { return (GetAsyncKeyState(vk) & 1) != 0; }

DWORD WINAPI mainThread(LPVOID param) {
    const auto module = static_cast<HMODULE>(param);

    console::print("barony_internal (x64)\n");
    names::load();
    items::load();
    config::init(module);
    const bool ready = game::resolve() && hooks::install();
    if (!ready) {
        // nothing is hooked, so there is no menu to show this in: just leave again
        FreeLibraryAndExitThread(module, 0);
    }
    console::print("ready. INSERT opens the menu, END unloads.\n");

    keyPressed(VK_INSERT); // clear stale presses
    keyPressed(VK_END);
    while (!keyPressed(VK_END) && !menu::unloadRequested()) {
        if (keyPressed(VK_INSERT)) menu::toggle();
        Sleep(15);
    }

    config::save();

    // close the menu on the game thread first, so mouselook is handed back properly
    menu::requestClose();
    for (int i = 0; i < 50 && menu::active(); ++i) Sleep(10);

    // undo flags and code patches on the game thread, then unhook
    const bool restored = cheats::restoreOnGameThread(1000);
    hooks::uninstall();
    if (!restored) cheats::restore();
    FreeLibraryAndExitThread(module, 0);
}

} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        if (HANDLE thread = CreateThread(nullptr, 0, mainThread, module, 0, nullptr))
            CloseHandle(thread);
    }
    return TRUE;
}
