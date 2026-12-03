#include "menu.h"
#include "cheats.h"
#include "config.h"
#include "console.h"
#include "esp.h"
#include "game.h"
#include "hooks.h"
#include "items.h"
#include "names.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_opengl2.h"
#include "backends/imgui_impl_win32.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace menu {

namespace {

using game::field;

std::atomic<bool> g_wantOpen{ false };
std::atomic<bool> g_unload{ false };
std::atomic<bool> g_active{ false }; // menu open on the game thread
bool g_initialized = false;
bool g_gameRelativeMouse = false;    // what the game wants once the menu closes

HWND g_hwnd = nullptr;
WNDPROC g_originalWndProc = nullptr;

ImFont* g_textFont = nullptr;
ImFont* g_titleFont = nullptr;
ImFont* g_espFont = nullptr;
constexpr float kTextSize = 16.f, kTitleSize = 21.f, kEspSize = 14.f;

enum class Tab { Visuals, Loot, Player, Movement, Combat, Settings, Inspector, Info };
Tab g_tab = Tab::Visuals;

const ImVec4 kAccent(0.87f, 0.25f, 0.32f, 1.f);

// key capture for binds: the key pointer being set, and whether all keys were released since the click
int* g_capture = nullptr;
bool g_captureArmed = false;

// inspector
uint32_t g_inspectUid = 0;
float g_inspectRadius = 12.f;
bool g_inspectKnownOnly = false;

// --- input -------------------------------------------------------------------

// While the menu is open, mouse and key presses go to ImGui only. Releases are
// still passed on, so nothing stays "held" in the game after closing the menu.
LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    hooks::CallGuard guard;
    if (g_active) {
        if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) return TRUE;
        switch (msg) {
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK:
        case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK:
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
        case WM_KEYDOWN: case WM_CHAR: case WM_SYSCHAR:
            return 0;
        case WM_SYSKEYDOWN:
            if (wParam == VK_F4) break; // keep Alt+F4 working
            return 0;
        case WM_INPUT: // raw mouse motion used for mouselook
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        default:
            break;
        }
    }
    return CallWindowProcW(g_originalWndProc, hwnd, msg, wParam, lParam);
}

void updateKeyCapture() {
    if (!g_capture) return;
    if (!g_captureArmed) { // wait until the click that started the capture is released
        bool anyDown = false;
        for (int vk = 1; vk < 255 && !anyDown; ++vk) anyDown = (GetAsyncKeyState(vk) & 0x8000) != 0;
        g_captureArmed = !anyDown;
        return;
    }
    for (int vk = 1; vk < 255; ++vk) {
        if (!(GetAsyncKeyState(vk) & 0x8000)) continue;
        if (vk == VK_LBUTTON) continue; // clicking elsewhere does not bind the left mouse button
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue; // wait for the left/right variant
        *g_capture = (vk == VK_ESCAPE || vk == VK_INSERT || vk == VK_END) ? 0 : vk;
        g_capture = nullptr;
        return;
    }
}

// --- setup -------------------------------------------------------------------

std::string fontPath(const char* file) {
    char dir[MAX_PATH];
    const UINT len = GetWindowsDirectoryA(dir, MAX_PATH);
    if (!len || len >= MAX_PATH) return {};
    std::string path = std::string(dir) + "\\Fonts\\" + file;
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::string();
}

ImFont* loadFont(const char* const* files, float size) {
    for (const char* const* f = files; *f; ++f) {
        const std::string path = fontPath(*f);
        if (!path.empty())
            if (ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path.c_str(), size)) return font;
    }
    return nullptr;
}

void applyStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 10.f;
    s.ChildRounding = 8.f;
    s.FrameRounding = 6.f;
    s.GrabRounding = 6.f;
    s.PopupRounding = 6.f;
    s.ScrollbarRounding = 6.f;
    s.WindowBorderSize = 1.f;
    s.FrameBorderSize = 0.f;
    s.WindowPadding = ImVec2(0, 0);
    s.ItemSpacing = ImVec2(10, 9);
    s.FramePadding = ImVec2(10, 6);
    s.ScrollbarSize = 10.f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.075f, 0.09f, 0.97f);
    c[ImGuiCol_ChildBg] = ImVec4(0.105f, 0.105f, 0.125f, 1.f);
    c[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.09f, 0.11f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(1.f, 1.f, 1.f, 0.07f);
    c[ImGuiCol_Text] = ImVec4(0.92f, 0.92f, 0.95f, 1.f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.5f, 0.5f, 0.56f, 1.f);
    c[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.16f, 0.19f, 1.f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.2f, 0.2f, 0.24f, 1.f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.24f, 0.24f, 0.29f, 1.f);
    c[ImGuiCol_Button] = ImVec4(0.17f, 0.17f, 0.2f, 1.f);
    c[ImGuiCol_ButtonHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.75f);
    c[ImGuiCol_ButtonActive] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.f, 0.4f, 0.45f, 1.f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_Header] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.25f);
    c[ImGuiCol_HeaderHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
    c[ImGuiCol_HeaderActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.5f);
    c[ImGuiCol_Separator] = ImVec4(1.f, 1.f, 1.f, 0.07f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1.f, 1.f, 1.f, 0.12f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.14f, 0.14f, 0.17f, 1.f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.f, 1.f, 1.f, 0.025f);
}

bool init(HDC dc) {
    g_hwnd = WindowFromDC(dc);
    if (!g_hwnd) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // no imgui.ini next to the game
    io.LogFilename = nullptr;
    // menu starts closed: leave the game's cursor alone and ignore the mouse
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse;

    static const char* const kText[] = { "segoeui.ttf", "tahoma.ttf", nullptr };
    static const char* const kTitle[] = { "seguisb.ttf", "segoeuib.ttf", "tahomabd.ttf", nullptr };
    static const char* const kEsp[] = { "seguisb.ttf", "tahomabd.ttf", nullptr };
    g_textFont = loadFont(kText, kTextSize);
    if (!g_textFont) g_textFont = io.Fonts->AddFontDefault();
    g_titleFont = loadFont(kTitle, kTitleSize);
    g_espFont = loadFont(kEsp, kEspSize);
    if (!g_titleFont) g_titleFont = g_textFont;
    if (!g_espFont) g_espFont = g_textFont;
    io.FontDefault = g_textFont;

    applyStyle();
    ImGui_ImplWin32_InitForOpenGL(g_hwnd);
    ImGui_ImplOpenGL2_Init();

    g_originalWndProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&wndProc)));
    g_initialized = true;
    return true;
}

// --- widgets -----------------------------------------------------------------

// iOS-style switch with a short slide animation. Returns true when flipped.
bool toggle(const char* label, bool* value) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    const ImGuiID id = window->GetID(label);
    const float height = ImGui::GetFrameHeight() * 0.72f;
    const float width = height * 1.85f;
    const ImVec2 labelSize = ImGui::CalcTextSize(label, nullptr, true);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float rowHeight = ImGui::GetFrameHeight();

    ImGui::InvisibleButton(label, ImVec2(width + 10.f + labelSize.x, rowHeight));
    const bool clicked = ImGui::IsItemClicked();
    if (clicked) *value = !*value;

    ImGuiStorage* storage = ImGui::GetStateStorage();
    float t = storage->GetFloat(id, *value ? 1.f : 0.f);
    const float target = *value ? 1.f : 0.f;
    t = ImLerp(t, target, ImMin(1.f, ImGui::GetIO().DeltaTime * 14.f));
    storage->SetFloat(id, t);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float y = pos.y + (rowHeight - height) * 0.5f;
    const ImVec4 off = ImGui::IsItemHovered() ? ImVec4(0.28f, 0.28f, 0.33f, 1.f) : ImVec4(0.22f, 0.22f, 0.26f, 1.f);
    const ImVec4 track = ImLerp(off, kAccent, t);
    dl->AddRectFilled(ImVec2(pos.x, y), ImVec2(pos.x + width, y + height), ImGui::GetColorU32(track), height * 0.5f);
    const float r = height * 0.5f - 2.5f;
    dl->AddCircleFilled(ImVec2(pos.x + r + 2.5f + t * (width - 2 * r - 5.f), y + height * 0.5f), r, IM_COL32(245, 245, 250, 255));
    const char* labelEnd = ImGui::FindRenderedTextEnd(label);
    dl->AddText(ImVec2(pos.x + width + 10.f, pos.y + (rowHeight - labelSize.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), label, labelEnd);
    return clicked;
}

void sectionTitle(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.55f, 0.62f, 1.f));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

void hint(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.56f, 1.f));
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

bool sidebarTab(const char* label, Tab tab) {
    const bool selected = g_tab == tab;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, 34.f);
    ImGui::PushID(label);
    const bool clicked = ImGui::InvisibleButton("##tab", size);
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (selected || ImGui::IsItemHovered())
        dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                          ImGui::GetColorU32(selected ? ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.16f) : ImVec4(1, 1, 1, 0.04f)), 6.f);
    if (selected)
        dl->AddRectFilled(ImVec2(pos.x, pos.y + 8.f), ImVec2(pos.x + 3.f, pos.y + size.y - 8.f), ImGui::GetColorU32(kAccent), 2.f);
    const ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(pos.x + 16.f, pos.y + (size.y - ts.y) * 0.5f),
                ImGui::GetColorU32(selected ? ImVec4(1, 1, 1, 1) : ImVec4(0.65f, 0.65f, 0.72f, 1.f)), label);
    if (clicked) g_tab = tab;
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4.f);
    return clicked;
}

bool wideButton(const char* label) {
    return ImGui::Button(label, ImVec2(ImGui::GetContentRegionAvail().x, 32.f));
}

// Buttons sharing a row evenly.
bool rowButton(const char* label, int index, int count) {
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float w = (ImGui::GetContentRegionAvail().x - spacing * (count - 1 - index)) / (count - index);
    if (index > 0) ImGui::SameLine();
    return ImGui::Button(label, ImVec2(w, 32.f));
}

void slider(const char* id, float* v, float min, float max, const char* format) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::SliderFloat(id, v, min, max, format);
}

void sliderInt(const char* id, int* v, int min, int max, const char* format) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::SliderInt(id, v, min, max, format);
}

// Button showing a key; click it, then press a key (Esc clears).
void keyButton(const char* id, int* vk, float width = 120.f) {
    const bool capturing = g_capture == vk;
    std::string label = capturing ? "press a key..." : config::keyName(*vk);
    label += "##";
    label += id;
    if (capturing) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.6f));
    if (ImGui::Button(label.c_str(), ImVec2(width, 0.f)) && !capturing) {
        g_capture = vk;
        g_captureArmed = false;
    }
    if (capturing) ImGui::PopStyleColor();
}

bool twoColumns(const char* id) {
    return ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchSame);
}

// --- tabs --------------------------------------------------------------------

void tabVisuals() {
    esp::Settings& s = esp::settings;
    sectionTitle("WALLHACK");
    toggle("Enabled", &s.enabled);
    ImGui::BeginDisabled(!s.enabled);
    if (twoColumns("creatures")) {
    ImGui::TableNextColumn(); toggle("Boxes", &s.boxes);
    ImGui::TableNextColumn(); toggle("Health bars", &s.healthBars);
    ImGui::TableNextColumn(); toggle("Names", &s.names);
    ImGui::TableNextColumn(); toggle("Distance", &s.distance);
    ImGui::TableNextColumn(); toggle("AI state", &s.aiState);
    ImGui::TableNextColumn(); toggle("Snaplines", &s.snaplines);
    ImGui::TableNextColumn(); toggle("Off-screen arrows", &s.offscreenArrows);
    ImGui::TableNextColumn(); toggle("Other players", &s.players);
    ImGui::EndTable(); }
    slider("##maxdist", &s.maxDistance, 5.f, 100.f, "Max distance: %.0f tiles");
    ImGui::EndDisabled();
    hint("AI state: Asleep, Hunting you, Fighting, Trading, Afraid, Pacified, Confused, Idle.");

    ImGui::Spacing();
    sectionTitle("RADAR");
    toggle("Radar", &s.radar);
    ImGui::BeginDisabled(!s.radar);
    if (twoColumns("radar")) {
    ImGui::TableNextColumn(); toggle("Walls", &s.radarMap);
    ImGui::TableNextColumn(); toggle("Items on radar", &s.radarItems);
    ImGui::EndTable(); }
    slider("##radarrange", &s.radarRange, 8.f, 40.f, "Range: %.0f tiles");
    slider("##radarsize", &s.radarSize, 120.f, 400.f, "Size: %.0f px");
    ImGui::EndDisabled();
    hint("Drag the radar while the menu is open.");

    ImGui::Spacing();
    sectionTitle("COLORS");
    const ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar;
    if (twoColumns("colors")) {
    ImGui::TableNextColumn(); ImGui::ColorEdit4("Monsters", s.monsterColor, flags);
    ImGui::TableNextColumn(); ImGui::ColorEdit4("Players", s.playerColor, flags);
    ImGui::TableNextColumn(); ImGui::ColorEdit4("Items", s.itemColor, flags);
    ImGui::TableNextColumn(); ImGui::ColorEdit4("Gold / chests", s.goldColor, flags);
    ImGui::TableNextColumn(); ImGui::ColorEdit4("Traps", s.trapColor, flags);
    ImGui::TableNextColumn(); ImGui::ColorEdit4("Exits", s.exitColor, flags);
    ImGui::EndTable(); }
}

void tabLoot() {
    esp::Settings& s = esp::settings;
    sectionTitle("WORLD ESP");
    if (twoColumns("world")) {
    ImGui::TableNextColumn(); ImGui::BeginDisabled(!game::addr.actItem); toggle("Items", &s.items); ImGui::EndDisabled();
    ImGui::TableNextColumn(); ImGui::BeginDisabled(!game::addr.actGoldBag); toggle("Gold", &s.gold); ImGui::EndDisabled();
    ImGui::TableNextColumn(); ImGui::BeginDisabled(!game::addr.actChest); toggle("Chests", &s.chests); ImGui::EndDisabled();
    ImGui::TableNextColumn(); ImGui::BeginDisabled(!game::addr.actSpikeTrap); toggle("Traps", &s.traps); ImGui::EndDisabled();
    ImGui::TableNextColumn(); ImGui::BeginDisabled(!game::addr.actLadder); toggle("Exit (ladder / portal)", &s.exits); ImGui::EndDisabled();
    ImGui::EndTable(); }
    slider("##itemdist", &s.itemDistance, 5.f, 100.f, "Max distance: %.0f tiles");
    sliderInt("##minvalue", &s.minItemValue, 0, 500, s.minItemValue ? "Hide items worth less than %d gold" : "Show all items");
    hint("Items show their real name, enchantment (+/-) and count, even when unidentified (?). Cursed items are red, blessed ones blue.");
    ImGui::Text("On this level: %d items, %d traps", esp::debug.items, esp::debug.traps);

    ImGui::Spacing();
    sectionTitle("MAP");
    ImGui::BeginDisabled(!game::addr.fullbrightGate);
    toggle("Fullbright", &cheats::fullbright);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!game::addr.minimap);
    toggle("Reveal map (keeps it filled in)", &cheats::revealMap);
    if (wideButton("Reveal map now")) cheats::revealMapOnce();
    ImGui::EndDisabled();
}

void tabPlayer() {
    void* st = game::localStats();
    const bool haveStats = game::addr.playerStats != nullptr;

    sectionTitle("CHEATS");
    if (twoColumns("cheats")) {
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!game::addr.godMode); toggle("God mode", &cheats::godMode); ImGui::EndDisabled();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!haveStats); toggle("No hunger", &cheats::noHunger); ImGui::EndDisabled();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!haveStats); toggle("Infinite mana", &cheats::infiniteMana); ImGui::EndDisabled();
    ImGui::EndTable(); }

    if (!st) {
        ImGui::Spacing();
        ImGui::TextDisabled("Not in a level.");
        return;
    }
    if (rowButton("Max all skills", 0, 2)) cheats::maxSkills();
    if (rowButton("Level up", 1, 2)) cheats::levelUp();

    ImGui::Spacing();
    sectionTitle("STATS");
    auto i32 = [&](ptrdiff_t off) -> int32_t& { return field<int32_t>(st, off); };
    ImGui::Text("HP %d / %d     MP %d / %d     Level %d     XP %d / 100     Hunger %d", i32(game::statOff::hp),
                i32(game::statOff::maxHp), i32(game::statOff::mp), i32(game::statOff::maxMp), i32(game::statOff::level),
                i32(game::statOff::xp), i32(game::statOff::hunger));

    static const char* const kAttr[game::statOff::attributeCount] = { "STR", "DEX", "CON", "INT", "PER", "CHR" };
    if (ImGui::BeginTable("attributes", 4, ImGuiTableFlags_SizingStretchSame)) {
        for (int i = 0; i < game::statOff::attributeCount; ++i) {
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            ImGui::PushID(i);
            int v = i32(game::statOff::attributes + i * 4);
            std::string fmt = std::string(kAttr[i]) + " %d";
            if (ImGui::DragInt("##attr", &v, 0.2f, -10, 99, fmt.c_str())) i32(game::statOff::attributes + i * 4) = v;
            ImGui::PopID();
        }
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1);
        int gold = i32(game::statOff::gold);
        if (ImGui::DragInt("##gold", &gold, 5.f, 0, 999999, "Gold %d")) i32(game::statOff::gold) = gold;
        ImGui::TableNextColumn();
        if (ImGui::Button("+1000 gold", ImVec2(-1, 0))) i32(game::statOff::gold) += 1000;
        ImGui::EndTable();
    }
    hint("Drag a value or double-click to type. Compare with your character sheet before relying on the order.");

    ImGui::Spacing();
    sectionTitle("STATUS EFFECTS (kept on permanently)");
    int count = 0;
    cheats::Buff* buffs = cheats::buffs(count);
    if (twoColumns("buffs")) {
    for (int i = 0; i < count; ++i) {
        ImGui::TableNextColumn();
        toggle(buffs[i].label, &buffs[i].enabled);
    }
    ImGui::EndTable(); }
    if (wideButton("Clear bad effects (poison, blindness, slow, ...)")) cheats::clearBadEffects();

    ImGui::Spacing();
    sectionTitle("INVENTORY");
    if (rowButton("Identify all", 0, 3)) cheats::identifyAll();
    if (rowButton("Uncurse all", 1, 3)) cheats::uncurseAll();
    if (rowButton("Repair all", 2, 3)) cheats::repairAll();
    static int blessLevel = 3;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
    ImGui::SliderInt("##bless", &blessLevel, 1, 7, "+%d");
    ImGui::SameLine();
    if (ImGui::Button("Bless all", ImVec2(-1, 0))) cheats::blessAll(blessLevel);

    ImGui::Spacing();
    sectionTitle("SKILLS");
    if (ImGui::BeginTable("skills", 4, ImGuiTableFlags_SizingStretchSame)) {
        const auto* skills = &field<int32_t>(st, game::statOff::skills);
        for (int i = 0; i < game::statOff::skillCount; ++i) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", names::skill(i));
            ImGui::SameLine();
            ImGui::Text("%d", skills[i]);
        }
        ImGui::EndTable();
    }
}

void tabMovement() {
    sectionTitle("SPEED");
    ImGui::BeginDisabled(!game::addr.clipMove);
    toggle("Speed hack", &cheats::speedHack);
    slider("##speed", &cheats::speedMultiplier, 1.f, 5.f, "Speed: %.1fx");
    ImGui::EndDisabled();

    ImGui::Spacing();
    sectionTitle("NOCLIP");
    ImGui::BeginDisabled(!game::addr.noclip);
    toggle("Noclip (walk through walls)", &cheats::noclip);
    ImGui::EndDisabled();
    hint("Uses the game's own noclip switch. The speed hack does not apply while noclip is on.");

    ImGui::Spacing();
    sectionTitle("TELEPORT");
    if (rowButton("To the exit", 0, 2)) cheats::teleportToExit();
    if (rowButton("To the crosshair", 1, 2)) cheats::teleportToCrosshair();
    hint("Crosshair: the farthest free spot straight ahead, up to 40 tiles. To go to a monster or item, use the Inspector tab. "
         "Both teleports can be bound to keys in Settings.");
}

void tabCombat() {
    sectionTitle("DAMAGE");
    ImGui::BeginDisabled(!game::addr.setHP);
    toggle("One-hit kill", &cheats::oneHitKill);
    toggle("Kill aura", &cheats::killAura);
    ImGui::BeginDisabled(!cheats::killAura);
    slider("##aura", &cheats::killAuraRange, 1.f, 10.f, "Kill aura range: %.1f tiles");
    ImGui::EndDisabled();
    toggle("Spare shopkeepers", &cheats::spareShopkeepers);
    ImGui::EndDisabled();

    ImGui::Spacing();
    sectionTitle("MONSTERS");
    toggle("Freeze monsters", &cheats::freezeMonsters);
    ImGui::Text("%d monsters on this level", esp::debug.monsters);
    ImGui::BeginDisabled(!game::addr.setHP);
    if (rowButton("Kill all monsters", 0, 2)) cheats::killAll();
    ImGui::EndDisabled();
    if (rowButton("Pull all monsters to me", 1, 2)) cheats::pullMonsters();
    hint("Kills from the kill aura and Kill all do not count as yours (no XP).");

    ImGui::Spacing();
    sectionTitle("AIMBOT");
    toggle("Aimbot", &cheats::aimbot);
    ImGui::BeginDisabled(!cheats::aimbot);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Hold to aim");
    ImGui::SameLine();
    keyButton("aimkey", &cheats::aimKey);
    toggle("Only visible targets", &cheats::aimVisibleOnly);
    slider("##aimrange", &cheats::aimRange, 2.f, 30.f, "Range: %.0f tiles");
    slider("##aimfov", &cheats::aimFov, 10.f, 180.f, "FOV: %.0f degrees");
    slider("##aimsmooth", &cheats::aimSmooth, 0.f, 0.9f, "Smoothing: %.2f");
    ImGui::EndDisabled();
}

void tabSettings() {
    sectionTitle("KEYBINDS");
    hint("Click a key, then press the key to bind. Esc clears it. Keybinds work while the menu is closed.");
    if (ImGui::BeginTable("binds", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, 140.f);
        for (config::Bind& b : config::binds()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (b.toggle) {
                ImGui::TextUnformatted(b.label);
                ImGui::SameLine();
                ImGui::TextColored(*b.toggle ? ImVec4(0.45f, 0.85f, 0.5f, 1.f) : ImVec4(0.5f, 0.5f, 0.56f, 1.f), *b.toggle ? "on" : "off");
            } else {
                ImGui::TextUnformatted(b.label);
            }
            ImGui::TableNextColumn();
            keyButton(b.key, &b.vk, -1.f);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    sectionTitle("CONFIG");
    if (rowButton("Save", 0, 2)) config::save();
    if (rowButton("Load", 1, 2)) config::load();
    hint("Settings are loaded on inject and saved automatically on unload.");
    ImGui::TextDisabled("%s", config::path());
}

// --- inspector ---------------------------------------------------------------

std::string entityName(void* e, game::Kind kind) {
    switch (kind) {
    case game::Kind::Monster: {
        game::CreatureInfo info;
        return game::creatureInfo(e, info) ? names::monster(info.type) : "Monster";
    }
    case game::Kind::Item: return items::name(game::skill(e, game::slot::itemType));
    case game::Kind::Gold: return "Gold " + std::to_string(game::skill(e, game::slot::goldAmount));
    default: return game::kindName(kind);
    }
}

void hexDump(void* base, size_t size) {
    ImGuiListClipper clipper;
    const int rows = static_cast<int>((size + 15) / 16);
    clipper.Begin(rows);
    const uint8_t* bytes = static_cast<const uint8_t*>(base);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            char line[128];
            int n = snprintf(line, sizeof(line), "%04X ", row * 16);
            for (int i = 0; i < 16; ++i) n += snprintf(line + n, sizeof(line) - n, " %02X", bytes[row * 16 + i]);
            n += snprintf(line + n, sizeof(line) - n, "  ");
            for (int i = 0; i < 16; ++i) {
                const uint8_t c = bytes[row * 16 + i];
                line[n++] = (c >= 32 && c < 127) ? static_cast<char>(c) : '.';
            }
            line[n] = 0;
            ImGui::TextUnformatted(line);
        }
    }
}

void tabInspector() {
    if (!game::addr.camera) return;
    const double camX = game::addr.camera->x * 16.0, camY = game::addr.camera->y * 16.0;
    void* me = game::localEntity();

    struct Row { void* e; game::Kind kind; double dist; };
    std::vector<Row> rows;
    game::forEachEntity([&](void* e) {
        if (e == me) return;
        const game::Kind kind = game::kindOf(e);
        if (g_inspectKnownOnly && kind == game::Kind::Other) return;
        const double dx = field<double>(e, game::off::x) - camX, dy = field<double>(e, game::off::y) - camY;
        const double dist = std::sqrt(dx * dx + dy * dy);
        if (dist > g_inspectRadius * 16.0) return;
        rows.push_back({ e, kind, dist });
    });
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.dist < b.dist; });

    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    ImGui::SliderFloat("##radius", &g_inspectRadius, 1.f, 60.f, "Within %.0f tiles");
    ImGui::SameLine();
    toggle("Known kinds only", &g_inspectKnownOnly);

    const uintptr_t exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (ImGui::BeginTable("entities", 5, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp,
                          ImVec2(0, 170.f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Kind");
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.f);
        ImGui::TableSetupColumn("UID");
        ImGui::TableSetupColumn("Sprite");
        ImGui::TableSetupColumn("Dist");
        ImGui::TableHeadersRow();
        for (const Row& r : rows) {
            const uint32_t uid = field<uint32_t>(r.e, game::off::uid);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(r.e);
            char kindText[48];
            if (r.kind == game::Kind::Other)
                snprintf(kindText, sizeof(kindText), "+%llX",
                         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(field<void*>(r.e, game::off::behavior)) - exeBase));
            else
                snprintf(kindText, sizeof(kindText), "%s", game::kindName(r.kind));
            if (!field<void*>(r.e, game::off::behavior)) snprintf(kindText, sizeof(kindText), "static");
            if (ImGui::Selectable(kindText, g_inspectUid == uid, ImGuiSelectableFlags_SpanAllColumns)) g_inspectUid = uid;
            ImGui::PopID();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(entityName(r.e, r.kind).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%u", uid);
            ImGui::TableNextColumn(); ImGui::Text("%d", field<int32_t>(r.e, game::off::sprite));
            ImGui::TableNextColumn(); ImGui::Text("%.1f", r.dist / 16.0);
        }
        ImGui::EndTable();
    }

    void* e = g_inspectUid ? game::entityByUid(g_inspectUid) : nullptr;
    if (!e) {
        ImGui::TextDisabled(g_inspectUid ? "That entity is gone." : "Select an entity.");
        return;
    }
    const game::Kind kind = game::kindOf(e);
    ImGui::Spacing();
    sectionTitle("DETAILS");
    const uintptr_t behavior = reinterpret_cast<uintptr_t>(field<void*>(e, game::off::behavior));
    ImGui::Text("%s  -  %s  -  entity %p  -  behavior barony.exe+%llX", game::kindName(kind), entityName(e, kind).c_str(), e,
                static_cast<unsigned long long>(behavior ? behavior - exeBase : 0));
    ImGui::Text("pos (%.1f, %.1f, %.1f)  yaw %.2f  vel (%.2f, %.2f)  sprite %d  parent %u", field<double>(e, game::off::x),
                field<double>(e, game::off::y), field<double>(e, game::off::z), field<double>(e, game::off::yaw),
                field<double>(e, game::off::velX), field<double>(e, game::off::velY), field<int32_t>(e, game::off::sprite),
                field<uint32_t>(e, game::off::parentUid));
    if (void* st = game::stats(e)) {
        ImGui::Text("Stats %p: type %d  HP %d/%d  level %d", st, field<int32_t>(st, game::statOff::type),
                    field<int32_t>(st, game::statOff::hp), field<int32_t>(st, game::statOff::maxHp),
                    field<int32_t>(st, game::statOff::level));
        std::string active;
        for (int i = 0; i < game::statOff::effectCount; ++i)
            if (game::hasEffect(st, i)) active += std::to_string(i) + " ";
        ImGui::Text("Active effects: %s", active.empty() ? "none" : active.c_str());
    }
    if (rowButton("Teleport to it", 0, 2)) cheats::teleportTo(e);
    ImGui::BeginDisabled(kind != game::Kind::Monster || !game::addr.setHP);
    if (rowButton("Kill it", 1, 2)) hooks::setHP(e, 0);
    ImGui::EndDisabled();

    if (ImGui::BeginTable("skill", 8, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_RowBg)) {
        for (int i = 0; i < 48; ++i) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%d", i);
            ImGui::SameLine();
            ImGui::Text("%d", game::skill(e, i));
        }
        ImGui::EndTable();
    }
    ImGui::BeginChild("hex", ImVec2(0, 260.f), ImGuiChildFlags_Borders);
    hexDump(e, game::off::size);
    ImGui::EndChild();
}

void tabInfo() {
    sectionTitle("SIGNATURES");
    auto row = [](const char* name, const void* ptr) {
        ImGui::TextColored(ptr ? ImVec4(0.45f, 0.85f, 0.5f, 1.f) : ImVec4(0.9f, 0.35f, 0.35f, 1.f), ptr ? "OK" : "MISSING");
        ImGui::SameLine(80.f);
        ImGui::TextUnformatted(name);
    };
    if (ImGui::BeginTable("sigs", 3, ImGuiTableFlags_SizingStretchSame)) {
        const std::pair<const char*, const void*> sigs[] = {
            { "Entity list", game::addr.entityList }, { "Camera", game::addr.camera },
            { "SetShaderCamera", game::addr.setShaderCamera }, { "actMonster", game::addr.actMonster },
            { "actPlayer", game::addr.actPlayer }, { "Stats", game::addr.statDeconstructor },
            { "God mode flag", game::addr.godMode }, { "Player arrays", game::addr.playerStats },
            { "setHP", game::addr.setHP }, { "actItem", game::addr.actItem },
            { "actGoldBag", game::addr.actGoldBag }, { "actChest", game::addr.actChest },
            { "actLadder", game::addr.actLadder }, { "Portals", game::addr.actPortal[0] },
            { "Traps", game::addr.actSpikeTrap }, { "clipMove", game::addr.clipMove },
            { "Noclip flag", game::addr.noclip }, { "Fullbright", game::addr.fullbrightGate },
            { "Minimap", game::addr.minimap },
        };
        for (const auto& s : sigs) {
            ImGui::TableNextColumn();
            row(s.first, s.second);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    sectionTitle("DEBUG");
    const esp::Debug& d = esp::debug;
    ImGui::Text("World rendered: %s   local player: %d   map %dx%d", d.worldVisible ? "yes" : "no", game::localPlayer(),
                game::mapWidth(), game::mapHeight());
    ImGui::Text("Camera (%.1f, %.1f, %.1f)   eye/2 (%.1f, %.1f)", d.cameraX, d.cameraY, d.cameraZ, d.eye[0] * 0.5f, d.eye[2] * 0.5f);
    ImGui::Text("Monsters %d, drawn %d, items %d, traps %d", d.monsters, d.drawn, d.items, d.traps);

    ImGui::Spacing();
    sectionTitle("LOG");
    ImGui::BeginChild("log", ImVec2(0, 200.f), ImGuiChildFlags_Borders);
    for (const std::string& line : console::lines()) ImGui::TextUnformatted(line.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.f);
    ImGui::EndChild();
}

void drawMenu() {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(780, 580), ImGuiCond_Once);
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), ImGuiCond_Once, ImVec2(0.5f, 0.5f));
    ImGui::Begin("##barony_internal", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse);

    const ImVec2 wp = ImGui::GetWindowPos();
    const ImVec2 ws = ImGui::GetWindowSize();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    constexpr float kHeader = 54.f, kSidebar = 160.f;

    // header: title, accent line, hint
    dl->AddRectFilled(wp, ImVec2(wp.x + ws.x, wp.y + kHeader), ImGui::GetColorU32(ImVec4(0.095f, 0.095f, 0.115f, 1.f)),
                      ImGui::GetStyle().WindowRounding, ImDrawFlags_RoundCornersTop);
    dl->AddRectFilled(ImVec2(wp.x, wp.y + kHeader - 2.f), ImVec2(wp.x + ws.x, wp.y + kHeader), ImGui::GetColorU32(kAccent));
    ImGui::PushFont(g_titleFont, kTitleSize);
    const float titleY = wp.y + (kHeader - kTitleSize) * 0.5f - 1.f;
    dl->AddText(ImVec2(wp.x + 20.f, titleY), IM_COL32(245, 245, 250, 255), "BARONY");
    const float w1 = ImGui::CalcTextSize("BARONY ").x;
    dl->AddText(ImVec2(wp.x + 20.f + w1, titleY), ImGui::GetColorU32(kAccent), "INTERNAL");
    ImGui::PopFont();
    const char* headerHint = "INSERT  menu     END  unload";
    const ImVec2 hs = ImGui::CalcTextSize(headerHint);
    dl->AddText(ImVec2(wp.x + ws.x - hs.x - 20.f, wp.y + (kHeader - hs.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), headerHint);

    // sidebar
    ImGui::SetCursorPos(ImVec2(12.f, kHeader + 12.f));
    ImGui::BeginChild("sidebar", ImVec2(kSidebar - 18.f, ws.y - kHeader - 24.f), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground);
    sidebarTab("Visuals", Tab::Visuals);
    sidebarTab("Loot & map", Tab::Loot);
    sidebarTab("Player", Tab::Player);
    sidebarTab("Movement", Tab::Movement);
    sidebarTab("Combat", Tab::Combat);
    sidebarTab("Settings", Tab::Settings);
    sidebarTab("Inspector", Tab::Inspector);
    sidebarTab("Info", Tab::Info);
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 34.f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.12f, 0.14f, 1.f));
    if (ImGui::Button("Unload", ImVec2(ImGui::GetContentRegionAvail().x, 32.f))) g_unload = true;
    ImGui::PopStyleColor();
    ImGui::EndChild();

    // content
    ImGui::SetCursorPos(ImVec2(kSidebar, kHeader + 12.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    ImGui::BeginChild("content", ImVec2(ws.x - kSidebar - 12.f, ws.y - kHeader - 24.f), ImGuiChildFlags_AlwaysUseWindowPadding);
    switch (g_tab) {
    case Tab::Visuals: tabVisuals(); break;
    case Tab::Loot: tabLoot(); break;
    case Tab::Player: tabPlayer(); break;
    case Tab::Movement: tabMovement(); break;
    case Tab::Combat: tabCombat(); break;
    case Tab::Settings: tabSettings(); break;
    case Tab::Inspector: tabInspector(); break;
    case Tab::Info: tabInfo(); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::End();
}

} // namespace

void toggle() { g_wantOpen = !g_wantOpen; }
void requestClose() { g_wantOpen = false; }
bool active() { return g_active; }
bool unloadRequested() { return g_unload; }

bool bindsAllowed() {
    return g_initialized && !g_active && !g_capture && GetForegroundWindow() == g_hwnd;
}

void rememberRelativeMouseMode(bool enabled) { g_gameRelativeMouse = enabled; }

void frame(HDC dc, bool freshContext) {
    if (!g_initialized) {
        if (!init(dc)) return;
    } else if (freshContext) {
        ImGui_ImplOpenGL2_DestroyDeviceObjects(); // textures are re-uploaded to the new context
    }

    // open / close: free the mouse from mouselook while the menu is up
    const bool want = g_wantOpen;
    if (want != g_active) {
        ImGuiIO& io = ImGui::GetIO();
        if (want) {
            g_gameRelativeMouse = hooks::sdlGetRelativeMouseMode();
            g_active = true;
            hooks::sdlSetRelativeMouseMode(false);
        } else {
            g_active = false;
            g_capture = nullptr;
            hooks::sdlSetRelativeMouseMode(g_gameRelativeMouse);
            io.ClearInputKeys();
            io.ClearInputMouse();
        }
        io.MouseDrawCursor = want; // ImGui draws its own cursor while the menu is open
        if (want)
            io.ConfigFlags &= ~(ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse);
        else
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse;
    }
    updateKeyCapture();

    ImGui_ImplOpenGL2_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    ImGui::PushFont(g_espFont, kEspSize);
    esp::draw(ImGui::GetBackgroundDrawList());
    ImGui::PopFont();
    esp::drawRadar(g_active);

    if (g_active) drawMenu();

    ImGui::Render();
    ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
}

void restoreWindowProc() {
    if (g_hwnd && g_originalWndProc &&
        GetWindowLongPtrW(g_hwnd, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&wndProc))
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_originalWndProc));
    g_active = false; // nothing is captured any more
}

void shutdown(HDC dc, HGLRC context) {
    if (!g_initialized) return;
    const bool current = dc && context && wglMakeCurrent(dc, context);
    if (current) ImGui_ImplOpenGL2_Shutdown(); // frees the font texture in the overlay context
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (current) wglMakeCurrent(nullptr, nullptr);
    g_initialized = false;
}

} // namespace menu
