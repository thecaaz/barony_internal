#include "esp.h"
#include "game.h"
#include "items.h"
#include "names.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace esp {

Settings settings;
Debug debug;

namespace {

using game::field;
namespace off = game::off;
using game::Kind;

float g_viewProj[16];       // column-major, proj * view
float g_view[16];           // column-major view matrix
bool g_haveCamera = false;  // set when the world was rendered this frame
bool g_frameValid = false;  // this frame's draw() had a camera (the radar uses it too)

// Horizontal camera axes in world space (x, y), from the view matrix, so the radar and
// the arrows always agree with what is on screen.
double g_rightX = 1, g_rightY = 0, g_fwdX = 0, g_fwdY = 1;

constexpr double kWorldToGL = 2.0; // GL(x, y, z) = (2 * entity.x, -2 * entity.z, 2 * entity.y)
constexpr double kUnitsPerTile = game::kUnitsPerTile;
constexpr double kPi = 3.14159265358979323846;

// Entity z points down. Measured on a humanoid: origin (head centre) at about -1,
// legs at +4, floor at +7.5.
constexpr double kFloorZ = 7.5;
constexpr double kHeadAbove = 3.5;      // top of the head above the origin
constexpr double kSmallHeadAbove = 2.5; // limbless creatures sitting near the floor

constexpr ImU32 kShadow = IM_COL32(0, 0, 0, 200);
constexpr ImU32 kLabel = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kDistanceLabel = IM_COL32(200, 200, 200, 255);

// Column-major 4x4: out = a * b
void mul(const float* a, const float* b, float* out) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) {
            float sum = 0.f;
            for (int k = 0; k < 4; ++k) sum += a[k * 4 + r] * b[c * 4 + k];
            out[c * 4 + r] = sum;
        }
}

// Game world position -> window pixels.
bool worldToScreen(const game::Camera& cam, double wx, double wy, double wz, float& sx, float& sy) {
    const float p[4] = { static_cast<float>(wx * kWorldToGL), static_cast<float>(-wz * kWorldToGL),
                         static_cast<float>(wy * kWorldToGL), 1.f };
    float clip[4];
    for (int r = 0; r < 4; ++r)
        clip[r] = g_viewProj[r] * p[0] + g_viewProj[4 + r] * p[1] + g_viewProj[8 + r] * p[2] + g_viewProj[12 + r] * p[3];
    if (clip[3] < 0.1f) return false; // behind the camera
    sx = cam.winX + (clip[0] / clip[3] * 0.5f + 0.5f) * cam.winW;
    sy = cam.winY + (0.5f - clip[1] / clip[3] * 0.5f) * cam.winH;
    return true;
}

bool onScreen(const game::Camera& cam, float x, float y) {
    return x >= cam.winX && y >= cam.winY && x <= cam.winX + cam.winW && y <= cam.winY + cam.winH;
}

// World offset from the camera -> (sideways, ahead) in world units.
void toCameraAxes(double dx, double dy, double& side, double& ahead) {
    side = dx * g_rightX + dy * g_rightY;
    ahead = dx * g_fwdX + dy * g_fwdY;
}

ImU32 toColor(const float c[4], float alphaScale = 1.f) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3] * alphaScale));
}

// Health colour: green when full, through yellow, to red when nearly dead.
ImU32 healthColor(float frac) {
    frac = std::clamp(frac, 0.f, 1.f);
    if (frac > 0.5f) {
        const float t = (frac - 0.5f) * 2.f; // yellow -> green
        return ImGui::ColorConvertFloat4ToU32(ImVec4(1.f - t * 0.65f, 0.85f + t * 0.1f, 0.2f, 1.f));
    }
    const float t = frac * 2.f; // red -> yellow
    return ImGui::ColorConvertFloat4ToU32(ImVec4(1.f, 0.2f + t * 0.65f, 0.2f, 1.f));
}

void outlinedText(ImDrawList* list, ImVec2 pos, ImU32 color, const char* text) {
    pos.x = std::floor(pos.x);
    pos.y = std::floor(pos.y);
    list->AddText(ImVec2(pos.x + 1, pos.y + 1), kShadow, text);
    list->AddText(ImVec2(pos.x - 1, pos.y + 1), kShadow, text);
    list->AddText(ImVec2(pos.x + 1, pos.y - 1), kShadow, text);
    list->AddText(ImVec2(pos.x - 1, pos.y - 1), kShadow, text);
    list->AddText(pos, color, text);
}

void centeredText(ImDrawList* list, float cx, float y, ImU32 color, const char* text) {
    const ImVec2 size = ImGui::CalcTextSize(text);
    outlinedText(list, ImVec2(cx - size.x * 0.5f, y), color, text);
}

// Four corner brackets with a dark outline.
void cornerBox(ImDrawList* list, float x, float y, float w, float h, ImU32 color) {
    const float lx = std::max(4.f, w * 0.28f), ly = std::max(4.f, h * 0.22f);
    const ImVec2 corners[4][3] = {
        { { x, y + ly }, { x, y }, { x + lx, y } },
        { { x + w - lx, y }, { x + w, y }, { x + w, y + ly } },
        { { x, y + h - ly }, { x, y + h }, { x + lx, y + h } },
        { { x + w - lx, y + h }, { x + w, y + h }, { x + w, y + h - ly } },
    };
    for (const auto& c : corners) list->AddPolyline(c, 3, kShadow, 3.5f);
    for (const auto& c : corners) list->AddPolyline(c, 3, color, 1.5f);
}

void diamond(ImDrawList* list, float x, float y, float r, ImU32 color) {
    const ImVec2 p[4] = { { x, y - r }, { x + r, y }, { x, y + r }, { x - r, y } };
    list->AddConvexPolyFilled(p, 4, kShadow);
    const ImVec2 q[4] = { { x, y - r + 1.5f }, { x + r - 1.5f, y }, { x, y + r - 1.5f }, { x - r + 1.5f, y } };
    list->AddConvexPolyFilled(q, 4, color);
}

// Triangle at the edge of a circle around the screen centre, pointing at something off screen.
void offscreenArrow(ImDrawList* list, const game::Camera& cam, double dx, double dy, ImU32 color, const char* label) {
    double side, ahead;
    toCameraAxes(dx, dy, side, ahead);
    const double len = std::sqrt(side * side + ahead * ahead);
    if (len < 1e-3) return;
    const float ux = static_cast<float>(side / len), uy = static_cast<float>(-ahead / len); // screen y points down
    const float cx = cam.winX + cam.winW * 0.5f, cy = cam.winY + cam.winH * 0.5f;
    const float radius = std::min(cam.winW, cam.winH) * 0.36f;
    const ImVec2 tip(cx + ux * (radius + 14.f), cy + uy * (radius + 14.f));
    const ImVec2 base(cx + ux * radius, cy + uy * radius);
    const ImVec2 perp(-uy * 8.f, ux * 8.f);
    const ImVec2 a(base.x + perp.x, base.y + perp.y), b(base.x - perp.x, base.y - perp.y);
    list->AddTriangleFilled(tip, a, b, color);
    list->AddTriangle(tip, a, b, kShadow, 1.5f);
    if (label) centeredText(list, base.x - ux * 14.f, base.y - uy * 14.f - ImGui::GetFontSize() * 0.5f, color, label);
}

// --- creatures ---

// What a monster is up to, from its AI fields and status effects.
const char* aiState(void* ent, void* st, uint32_t localUid, ImU32& color) {
    color = IM_COL32(170, 170, 180, 255);
    if (game::hasEffect(st, game::eff::asleep)) { color = IM_COL32(120, 170, 255, 255); return "Asleep"; }
    if (game::hasEffect(st, game::eff::paralyzed)) { color = IM_COL32(120, 170, 255, 255); return "Paralyzed"; }
    if (game::hasEffect(st, game::eff::fear)) { color = IM_COL32(230, 210, 90, 255); return "Afraid"; }
    if (game::hasEffect(st, game::eff::pacify)) { color = IM_COL32(150, 230, 150, 255); return "Pacified"; }
    if (game::hasEffect(st, game::eff::confused)) { color = IM_COL32(230, 210, 90, 255); return "Confused"; }
    const int32_t state = game::skill(ent, game::slot::monsterState);
    const uint32_t target = static_cast<uint32_t>(game::skill(ent, game::slot::monsterTarget));
    if (state == 4) { color = IM_COL32(150, 230, 150, 255); return "Trading"; }
    if (target && target == localUid) { color = IM_COL32(255, 110, 70, 255); return "Hunting you"; }
    if (target) { color = IM_COL32(255, 170, 90, 255); return "Fighting"; }
    return "Idle";
}

struct Target {
    void* entity;
    bool isPlayer;
    double distance; // world units from the camera
};

void drawTarget(ImDrawList* list, const game::Camera& cam, const Target& t, uint32_t localUid) {
    void* ent = t.entity;
    const double x = field<double>(ent, off::x);
    const double y = field<double>(ent, off::y);
    const double z = field<double>(ent, off::z);
    const bool small = z > 4.0;
    const float* col = t.isPlayer ? settings.playerColor : settings.monsterColor;

    float topX, topY, botX, botY;
    const bool visible = worldToScreen(cam, x, y, z - (small ? kSmallHeadAbove : kHeadAbove), topX, topY) &&
                         worldToScreen(cam, x, y, kFloorZ > z ? kFloorZ : z + 1.0, botX, botY) &&
                         (onScreen(cam, topX, topY) || onScreen(cam, botX, botY));
    if (!visible) {
        if (settings.offscreenArrows)
            offscreenArrow(list, cam, x - cam.x * kUnitsPerTile, y - cam.y * kUnitsPerTile, toColor(col, 0.85f), nullptr);
        return;
    }

    const float h = botY - topY;
    if (h < 4.f) return;
    const float w = h * (small ? 0.9f : 0.55f);
    const float bx = (topX + botX) * 0.5f - w * 0.5f;
    const float by = topY;
    ++debug.drawn;

    void* st = game::stats(ent);
    game::CreatureInfo info;
    const bool haveInfo = game::creatureInfo(ent, info);

    if (settings.snaplines)
        list->AddLine(ImVec2(cam.winX + cam.winW * 0.5f, static_cast<float>(cam.winY + cam.winH)),
                      ImVec2(bx + w * 0.5f, by + h), toColor(col, 0.55f), 1.2f);

    if (settings.boxes) {
        list->AddRectFilled(ImVec2(bx, by), ImVec2(bx + w, by + h), toColor(col, 0.08f), 2.f);
        cornerBox(list, bx, by, w, h, toColor(col));
    }

    if (settings.healthBars && haveInfo && info.maxHp > 0) {
        const float frac = std::clamp(static_cast<float>(info.hp) / static_cast<float>(info.maxHp), 0.f, 1.f);
        const float barX = bx - 7.f, barW = 3.f;
        list->AddRectFilled(ImVec2(barX - 1, by - 1), ImVec2(barX + barW + 1, by + h + 1), IM_COL32(0, 0, 0, 190), 1.5f);
        list->AddRectFilled(ImVec2(barX, by + h - h * frac), ImVec2(barX + barW, by + h), healthColor(frac), 1.f);
        if (info.hp < info.maxHp) {
            char hpText[16];
            snprintf(hpText, sizeof(hpText), "%d", info.hp);
            centeredText(list, barX + barW * 0.5f, by + h - h * frac - ImGui::GetFontSize() * 0.5f, kLabel, hpText);
        }
    }

    if (settings.names) {
        const char* label = t.isPlayer ? "Player" : (haveInfo ? names::monster(info.type) : "Monster");
        centeredText(list, bx + w * 0.5f, by - ImGui::GetFontSize() - 3.f, kLabel, label);
    }
    float below = by + h + 3.f;
    if (settings.distance) {
        char dist[16];
        snprintf(dist, sizeof(dist), "%.0fm", t.distance / kUnitsPerTile);
        centeredText(list, bx + w * 0.5f, below, kDistanceLabel, dist);
        below += ImGui::GetFontSize();
    }
    if (settings.aiState && !t.isPlayer) {
        ImU32 color;
        const char* state = aiState(ent, st, localUid, color);
        centeredText(list, bx + w * 0.5f, below, color, state);
    }
}

// --- world objects ---

struct WorldObject {
    void* entity;
    Kind kind;
    double distance;
};

std::string itemLabel(void* ent, ImU32& color) {
    const int type = game::skill(ent, game::slot::itemType);
    const int beatitude = static_cast<int16_t>(game::skill(ent, game::slot::itemBeatitude));
    const int count = game::skill(ent, game::slot::itemCount);
    const bool identified = game::skill(ent, game::slot::itemIdentified) != 0;
    color = toColor(settings.itemColor);
    std::string label;
    if (beatitude > 0) {
        label = "+" + std::to_string(beatitude) + " ";
        color = IM_COL32(120, 210, 255, 255);
    } else if (beatitude < 0) {
        label = std::to_string(beatitude) + " ";
        color = IM_COL32(255, 90, 90, 255);
    }
    label += items::name(type);
    if (count > 1) label += " x" + std::to_string(count);
    if (!identified) label += " (?)";
    return label;
}

void drawWorldObject(ImDrawList* list, const game::Camera& cam, const WorldObject& o) {
    void* ent = o.entity;
    const double x = field<double>(ent, off::x), y = field<double>(ent, off::y), z = field<double>(ent, off::z);

    std::string label;
    ImU32 color = kLabel;
    float markerSize = 4.f;
    switch (o.kind) {
    case Kind::Item: label = itemLabel(ent, color); break;
    case Kind::Gold:
        label = "Gold " + std::to_string(game::skill(ent, game::slot::goldAmount));
        color = toColor(settings.goldColor);
        break;
    case Kind::Chest:
        label = "Chest";
        color = toColor(settings.goldColor);
        markerSize = 5.f;
        break;
    case Kind::Ladder:
    case Kind::Portal:
        label = o.kind == Kind::Ladder ? "EXIT" : "PORTAL";
        color = toColor(settings.exitColor);
        markerSize = 7.f;
        break;
    default: // traps
        label = game::kindName(o.kind);
        color = toColor(settings.trapColor);
        markerSize = 5.f;
        break;
    }

    float sx, sy;
    const bool exit = o.kind == Kind::Ladder || o.kind == Kind::Portal;
    if (!worldToScreen(cam, x, y, std::min(z, kFloorZ), sx, sy) || !onScreen(cam, sx, sy)) {
        if (exit && settings.offscreenArrows) offscreenArrow(list, cam, x - cam.x * kUnitsPerTile, y - cam.y * kUnitsPerTile, color, "EXIT");
        return;
    }
    diamond(list, sx, sy, markerSize, color);
    centeredText(list, sx, sy - markerSize - ImGui::GetFontSize() - 1.f, color, label.c_str());
    if (exit || settings.distance) {
        char dist[16];
        snprintf(dist, sizeof(dist), "%.0fm", o.distance / kUnitsPerTile);
        centeredText(list, sx, sy + markerSize + 1.f, kDistanceLabel, dist);
    }
}

bool wantWorldObject(Kind kind) {
    switch (kind) {
    case Kind::Item: return settings.items;
    case Kind::Gold: return settings.gold;
    case Kind::Chest: return settings.chests;
    case Kind::Ladder: case Kind::Portal: return settings.exits;
    default: return game::isTrap(kind) && settings.traps;
    }
}

} // namespace

void onCameraUpload(const float* proj, const float* view) {
    if (!proj || !view) return;
    mul(proj, view, g_viewProj);
    for (int i = 0; i < 16; ++i) g_view[i] = view[i];
    g_haveCamera = true;
}

void draw(ImDrawList* list) {
    const bool haveCamera = g_haveCamera;
    g_haveCamera = false; // must be refreshed by next frame's world render
    g_frameValid = haveCamera && game::addr.camera;
    debug.worldVisible = haveCamera;
    debug.monsters = debug.drawn = debug.items = debug.traps = 0;
    if (!g_frameValid) return;

    const game::Camera& cam = *game::addr.camera;
    const double camX = cam.x * kUnitsPerTile, camY = cam.y * kUnitsPerTile;
    debug.cameraX = camX;
    debug.cameraY = camY;
    debug.cameraZ = cam.z;
    for (int i = 0; i < 3; ++i) // eye = -R^T * t
        debug.eye[i] = -(g_view[i * 4 + 0] * g_view[12] + g_view[i * 4 + 1] * g_view[13] + g_view[i * 4 + 2] * g_view[14]);

    // camera axes on the ground plane: view row 0 is "right", row 2 is "backwards" (GL x -> world x, GL z -> world y)
    double rx = g_view[0], ry = g_view[8], fx = -g_view[2], fy = -g_view[10];
    const double rl = std::sqrt(rx * rx + ry * ry), fl = std::sqrt(fx * fx + fy * fy);
    if (rl > 1e-6 && fl > 1e-6) {
        g_rightX = rx / rl; g_rightY = ry / rl;
        g_fwdX = fx / fl; g_fwdY = fy / fl;
    }

    void* me = game::localEntity();
    const uint32_t localUid = me ? field<uint32_t>(me, off::uid) : 0;

    std::vector<Target> targets;
    std::vector<WorldObject> objects;
    game::forEachEntity([&](void* ent) {
        const Kind kind = game::kindOf(ent);
        if (kind == Kind::Other) return;
        const double dx = field<double>(ent, off::x) - camX;
        const double dy = field<double>(ent, off::y) - camY;
        const double distance = std::sqrt(dx * dx + dy * dy);

        if (kind == Kind::Monster || kind == Kind::Player) {
            const bool isPlayer = kind == Kind::Player;
            if (!isPlayer) ++debug.monsters;
            if (isPlayer && (!settings.players || distance < 4.0 || ent == me)) return; // that's us
            if (distance > settings.maxDistance * kUnitsPerTile) return;
            game::CreatureInfo info;
            if (game::creatureInfo(ent, info) && info.hp <= 0) return; // dead, about to despawn
            targets.push_back({ ent, isPlayer, distance });
            return;
        }
        if (kind == Kind::Item) ++debug.items;
        if (game::isTrap(kind)) ++debug.traps;
        if (!wantWorldObject(kind)) return;
        const bool exit = kind == Kind::Ladder || kind == Kind::Portal;
        if (!exit && distance > settings.itemDistance * kUnitsPerTile) return;
        if (kind == Kind::Item && settings.minItemValue > 0 &&
            items::value(game::skill(ent, game::slot::itemType)) < settings.minItemValue)
            return;
        objects.push_back({ ent, kind, distance });
    });

    // far first, so nearer things are drawn on top
    std::sort(objects.begin(), objects.end(), [](const WorldObject& a, const WorldObject& b) { return a.distance > b.distance; });
    for (const WorldObject& o : objects) drawWorldObject(list, cam, o);

    if (!settings.enabled) return;
    std::sort(targets.begin(), targets.end(), [](const Target& a, const Target& b) { return a.distance > b.distance; });
    for (const Target& t : targets) drawTarget(list, cam, t, localUid);
}

void drawRadar(bool interactive) {
    if (!settings.radar || !g_frameValid || !game::addr.camera) return;
    const game::Camera& cam = *game::addr.camera;
    const double camX = cam.x * kUnitsPerTile, camY = cam.y * kUnitsPerTile;
    const float size = std::clamp(settings.radarSize, 100.f, 500.f);

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(display.x - size - 24.f, 24.f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(size, size), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoFocusOnAppearing;
    if (!interactive) flags |= ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove;
    ImGui::Begin("##radar", nullptr, flags);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 center(pos.x + size * 0.5f, pos.y + size * 0.5f);
    const float radius = size * 0.5f;
    const float scale = radius / static_cast<float>(settings.radarRange * kUnitsPerTile); // pixels per world unit

    dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size), IM_COL32(12, 12, 16, 200), 10.f);
    dl->PushClipRect(ImVec2(pos.x + 2, pos.y + 2), ImVec2(pos.x + size - 2, pos.y + size - 2), true);

    auto project = [&](double wx, double wy) {
        double side, ahead;
        toCameraAxes(wx - camX, wy - camY, side, ahead);
        return ImVec2(center.x + static_cast<float>(side) * scale, center.y - static_cast<float>(ahead) * scale);
    };

    if (settings.radarMap && game::addr.map) {
        const int range = static_cast<int>(settings.radarRange) + 2;
        const int ctx = static_cast<int>(camX / kUnitsPerTile), cty = static_cast<int>(camY / kUnitsPerTile);
        for (int ty = cty - range; ty <= cty + range; ++ty)
            for (int tx = ctx - range; tx <= ctx + range; ++tx) {
                if (tx < 0 || ty < 0 || tx >= game::mapWidth() || ty >= game::mapHeight()) continue;
                const bool wall = game::tileWall(tx, ty);
                if (!wall && game::tileFloor(tx, ty)) continue;
                const double x0 = tx * kUnitsPerTile, y0 = ty * kUnitsPerTile, x1 = x0 + kUnitsPerTile, y1 = y0 + kUnitsPerTile;
                dl->AddQuadFilled(project(x0, y0), project(x1, y0), project(x1, y1), project(x0, y1),
                                  wall ? IM_COL32(120, 120, 135, 150) : IM_COL32(0, 0, 0, 160));
            }
    }

    // cross hairs
    dl->AddLine(ImVec2(center.x, pos.y), ImVec2(center.x, pos.y + size), IM_COL32(255, 255, 255, 25));
    dl->AddLine(ImVec2(pos.x, center.y), ImVec2(pos.x + size, center.y), IM_COL32(255, 255, 255, 25));

    void* me = game::localEntity();
    game::forEachEntity([&](void* ent) {
        const Kind kind = game::kindOf(ent);
        if (kind == Kind::Other || ent == me) return;
        const ImVec2 p = project(field<double>(ent, off::x), field<double>(ent, off::y));
        switch (kind) {
        case Kind::Monster: {
            game::CreatureInfo info;
            if (game::creatureInfo(ent, info) && info.hp <= 0) return;
            dl->AddCircleFilled(p, 4.f, toColor(settings.monsterColor));
            dl->AddCircle(p, 4.f, kShadow);
            break;
        }
        case Kind::Player:
            if (!settings.players) return;
            dl->AddCircleFilled(p, 4.f, toColor(settings.playerColor));
            break;
        case Kind::Ladder:
        case Kind::Portal:
            dl->AddRectFilled(ImVec2(p.x - 4, p.y - 4), ImVec2(p.x + 4, p.y + 4), toColor(settings.exitColor));
            break;
        case Kind::Item:
            if (settings.radarItems) dl->AddCircleFilled(p, 2.f, toColor(settings.itemColor));
            break;
        case Kind::Gold:
        case Kind::Chest:
            if (settings.radarItems) dl->AddCircleFilled(p, 2.5f, toColor(settings.goldColor));
            break;
        default:
            if (game::isTrap(kind) && settings.traps) diamond(dl, p.x, p.y, 3.5f, toColor(settings.trapColor));
            break;
        }
    });

    // you: a small arrow pointing up (forward)
    dl->AddTriangleFilled(ImVec2(center.x, center.y - 7.f), ImVec2(center.x - 5.f, center.y + 5.f),
                          ImVec2(center.x + 5.f, center.y + 5.f), IM_COL32(255, 255, 255, 240));
    dl->PopClipRect();
    dl->AddRect(pos, ImVec2(pos.x + size, pos.y + size), IM_COL32(255, 255, 255, 30), 10.f, 0, 1.5f);
    ImGui::End();
}

} // namespace esp
