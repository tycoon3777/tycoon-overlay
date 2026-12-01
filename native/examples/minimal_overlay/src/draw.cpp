#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include "draw.h"
#include "GraphicsManager.h"
#include "zh_Font.h"

std::unique_ptr<AndroidImgui> graphics;
ANativeWindow *window = nullptr;
ANativeWindow *blur_window = nullptr;
ANativeWindow *blur_collapsed_window = nullptr;
android::ANativeWindowCreator::DisplayInfo displayInfo{};
int abs_ScreenX = 0, abs_ScreenY = 0;
int native_window_screen_x = 0, native_window_screen_y = 0;
float surface_screen_x = 0.0f, surface_screen_y = 0.0f;

namespace {
using Clock = std::chrono::steady_clock;
constexpr float kBaseWidth = 900.0f;
constexpr float kSideMargin = 32.0f;
constexpr float kProducerWidth = kSideMargin + kBaseWidth + kSideMargin;
constexpr float kBaseHeight = 540.0f;
constexpr float kTitleHeight = 70.0f;
constexpr float kTopMargin = 64.0f;
constexpr float kBottomMargin = 32.0f;
constexpr float kProducerHeight = kTopMargin + kBaseHeight + kBottomMargin;
constexpr float kMinScale = 0.56f;
constexpr float kRailW = 132.0f;
constexpr float kRowH = 52.0f;

const ImU32 C_RED      = IM_COL32(232, 32, 52, 255);
const ImU32 C_RED_D    = IM_COL32(232, 32, 52, 90);
const ImU32 C_GLASS    = IM_COL32(7, 8, 11, 244);
const ImU32 C_LINE     = IM_COL32(255, 255, 255, 26);
const ImU32 C_TXT      = IM_COL32(238, 240, 246, 255);
const ImU32 C_TXT_DIM  = IM_COL32(126, 132, 146, 255);
const ImU32 C_OFF      = IM_COL32(40, 44, 54, 255);
const ImU32 C_ON       = IM_COL32(72, 112, 190, 255);

Clock::time_point last_display_query{};
Clock::time_point t0 = Clock::now();
unsigned int last_sequence = 0;
bool collapsed = false;
bool dragging = false;
enum class ResizeMode { None, LeftBottom, RightBottom };
ResizeMode resize_mode = ResizeMode::None;
float touch_x = -1.0f, touch_y = -1.0f;
bool touch_down = false;
float layer_scale = 1.0f;
float resize_start_scale = 1.0f;
float resize_touch_start_x = 0.0f, resize_touch_start_y = 0.0f;
float resize_fixed_x = 0.0f, resize_fixed_y = 0.0f;
ImVec2 drag_touch_start{};
ImVec2 drag_surface_start{};

int g_tab = 0;
const char *kTabNames[] = {"VISUAL", "AIMBOT", "SENSI", "MEMORY", "INFO"};
const char *kRailLabels[] = {"esp Visuals", "esp Cooling", "esp Aimbot", "esp Settings", "esp Info"};

struct Feat { const char *name; bool on; };
Feat fVisual[] = {
    {"ESP Box", true}, {"ESP Line", true}, {"Skeleton", true}, {"Name", false},
    {"Health", false}, {"Distance", true}, {"Joint Dots", false},
    {"Head Dot", false}, {"Player Count", true},
};
Feat fAimbot[] = {
    {"Silent Aim", true}, {"Draw FOV", true}, {"Inside Box", false},
    {"Auto Body By HP", true}, {"Fire Check", true},
};
float fov_val = 180.0f, range_val = 120.0f;
int target_bone = 0;
const char *kBones[] = {"HEAD", "NECK", "CHEST", "BODY"};
float sensi_x = 1.0f, sensi_y = 1.0f, smooth = 0.35f, jitter = 0.10f;
float joy_speed = 1.0f;
bool auto_fire = false, fps144 = true;
int menu_btn = 1;
const char *kMenuBtn[] = {"VOL UP", "VOL DOWN", "BAR TAP", "WEB"};

int ActiveCount() {
    int n = 0;
    for (auto &f : fVisual) n += f.on;
    for (auto &f : fAimbot) n += f.on;
    return n;
}

int LogicalLayerHeight() {
    return (int)std::lround(kTopMargin +
        (collapsed ? kTitleHeight : kBaseHeight + kBottomMargin));
}
void ApplyLayerGeometry() {
    const int crop_h = LogicalLayerHeight();
    native_window_screen_x = std::max(1, (int)std::lround(kProducerWidth * layer_scale));
    native_window_screen_y = std::max(1, (int)std::lround(crop_h * layer_scale));
    android::ANativeWindowCreator::SetLayerGeometry(
        window, (int)kProducerWidth, crop_h, layer_scale);
}

void Pill(ImDrawList *dl, ImVec2 p, float w, bool on) {
    const float h = 26.0f;
    dl->AddRectFilled(p, {p.x + w, p.y + h}, on ? C_ON : C_OFF, h * .5f);
    if (on) dl->AddRect(p, {p.x + w, p.y + h}, IM_COL32(255, 110, 120, 150), h * .5f, 0, 1.0f);
    float kx = on ? p.x + w - h * .5f - 4 : p.x + h * .5f + 4;
    dl->AddCircleFilled({kx, p.y + h * .5f}, h * .5f - 6, IM_COL32(255, 255, 255, 255));
}

void FeatureRow(float x, float y, float w, const char *label, bool *v,
                const char *sub = nullptr) {
    const float h = sub ? 68.0f : 46.0f;
    ImGui::SetCursorScreenPos({x, y});
    ImGui::InvisibleButton(label, {w, h - 6});
    if (ImGui::IsItemClicked()) *v = !*v;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImFont *f = ImGui::GetIO().FontDefault;
    if (ImGui::IsItemHovered())
        dl->AddRectFilled({x, y}, {x + w, y + h - 8}, IM_COL32(255, 255, 255, 10), 5.0f);
    dl->AddText({x, y + 5}, *v ? C_TXT : C_TXT_DIM, label);
    if (sub) dl->AddText(f, 16.0f, {x, y + 30}, IM_COL32(118, 124, 138, 255), sub);
    Pill(dl, {x + w - 46, y + 7}, 40, *v);
    dl->AddLine({x, y + h - 8}, {x + w, y + h - 8}, C_LINE, 1.0f);
}

void SliderRow(float x, float y, float w, const char *label, float *v, float lo, float hi,
               const char *unit = nullptr) {
    ImGui::SetCursorScreenPos({x, y + 4});
    ImGui::TextUnformatted(label);
    char buf[24];
    std::snprintf(buf, sizeof(buf), unit ? "%.1f px" : "%.2f", *v);
    ImGui::SameLine();
    ImGui::SetCursorScreenPos({x + w - 66, y + 4});
    ImGui::PushStyleColor(ImGuiCol_Text, C_TXT_DIM);
    ImGui::TextUnformatted(buf);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos({x, y + 34});
    ImGui::SetNextItemWidth(w);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(22, 24, 30, 210));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, C_RED);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, C_RED);
    ImGui::SliderFloat((std::string("##") + label).c_str(), v, lo, hi, "");
    ImGui::PopStyleColor(3);
}

void CornerBrackets(ImDrawList *dl, ImVec2 a, ImVec2 b) {
    const float L = 20.0f;
    ImU32 c = IM_COL32(255, 255, 255, 150);
    dl->AddLine(a, {a.x + L, a.y}, c, 1.4f);
    dl->AddLine(a, {a.x, a.y + L}, c, 1.4f);
    dl->AddLine({b.x - L, a.y}, {b.x, a.y}, c, 1.4f);
    dl->AddLine({b.x, a.y}, {b.x, a.y + L}, c, 1.4f);
    dl->AddLine({a.x, b.y - L}, {a.x, b.y}, c, 1.4f);
    dl->AddLine({a.x, b.y}, {a.x + L, b.y}, c, 1.4f);
    dl->AddLine({b.x - L, b.y}, {b.x, b.y}, c, 1.4f);
    dl->AddLine({b.x, b.y - L}, {b.x, b.y}, c, 1.4f);
    ImFont *f = ImGui::GetIO().FontDefault;
    for (int i = 1; i <= 3; ++i)
        dl->AddText(f, 15.0f, {a.x + 4, a.y + 60 + i * 54}, IM_COL32(255, 255, 255, 90), "\xBB");
}

void DrawDragon(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    const float t = std::chrono::duration<float>(Clock::now() - t0).count();
    const float w = max.x - min.x, h = max.y - min.y;
    const float br = 1.0f + std::sin(t * 0.45f) * 0.016f;
    const float drift = std::sin(t * 0.2f) * 10.0f;
    auto X = [&](float px, float py, int i) {
        float wob = std::sin(t * 0.6f + i * 0.33f) * 2.4f;
        return ImVec2(min.x + (0.5f + (px - 0.5f) * br) * w + drift, min.y + py * h + wob);
    };

    const int N = 26;
    ImVec2 spine[27], tipL[27], tipR[27];
    for (int i = 0; i <= N; ++i) {
        const float u = i / (float)N;
        const float sx = 0.615f + 0.085f * std::sin(u * 4.2f) - 0.055f * u;
        const float sy = 0.975f - u * 0.845f;
        spine[i] = X(sx, sy, i);
        const float len = 0.42f * std::pow(std::sin(3.14159f * std::min(1.0f, u * 1.12f)), 0.72f);
        tipL[i] = X(sx - len * (0.62f + 0.38f * u), sy - len * (0.42f + 0.28f * u), i + 40);
        tipR[i] = X(sx + len * (0.98f - 0.26f * u), sy - len * (0.34f + 0.30f * u), i + 80);
    }

    for (int i = 0; i <= N; ++i) {
        ImVec2 cL((spine[i].x + tipL[i].x) * .5f - 10.0f, (spine[i].y + tipL[i].y) * .5f - 22.0f);
        ImVec2 cR((spine[i].x + tipR[i].x) * .5f + 10.0f, (spine[i].y + tipR[i].y) * .5f - 22.0f);
        dl->AddBezierQuadratic(spine[i], cL, tipL[i], IM_COL32(232, 32, 52, 46), 1.0f);
        dl->AddBezierQuadratic(spine[i], cR, tipR[i], IM_COL32(232, 32, 52, 46), 1.0f);
        dl->AddBezierQuadratic(spine[i], cL, tipL[i], IM_COL32(255, 236, 236, 72), 0.9f);
        dl->AddBezierQuadratic(spine[i], cR, tipR[i], IM_COL32(255, 236, 236, 72), 0.9f);
        if (i < N) {
            dl->AddLine(tipL[i], tipL[i + 1], IM_COL32(255, 236, 236, 48), 0.9f);
            dl->AddLine(tipR[i], tipR[i + 1], IM_COL32(255, 236, 236, 48), 0.9f);
        }
    }

    dl->AddPolyline(spine, N + 1, IM_COL32(232, 32, 52, 42), 0, 7.0f);
    dl->AddPolyline(spine, N + 1, IM_COL32(255, 242, 242, 165), 0, 1.6f);

    // tail curl at base
    ImVec2 tl0 = X(0.615f, 0.975f, 120);
    dl->AddBezierCubic(tl0, X(0.560f, 1.010f, 121), X(0.500f, 0.960f, 122),
                       X(0.548f, 0.920f, 123), IM_COL32(255, 242, 242, 120), 1.3f);

    // skull
    ImVec2 hd = spine[N];
    ImVec2 hp[6] = {
        {hd.x - 17, hd.y + 6}, {hd.x - 12, hd.y - 12}, {hd.x, hd.y - 20},
        {hd.x + 12, hd.y - 12}, {hd.x + 17, hd.y + 6}, {hd.x, hd.y + 14},
    };
    dl->AddPolyline(hp, 6, IM_COL32(255, 242, 242, 170), 0, 1.4f);
    dl->AddLine(hd, {hd.x - 6, hd.y + 26}, IM_COL32(255, 242, 242, 150), 1.3f);
    dl->AddLine(hd, {hd.x + 6, hd.y + 26}, IM_COL32(255, 242, 242, 150), 1.3f);
    dl->AddLine({hd.x - 10, hd.y - 10}, {hd.x - 30, hd.y - 34}, IM_COL32(255, 242, 242, 130), 1.3f);
    dl->AddLine({hd.x + 10, hd.y - 10}, {hd.x + 30, hd.y - 34}, IM_COL32(255, 242, 242, 130), 1.3f);
    dl->AddCircleFilled({hd.x - 6, hd.y - 2}, 2.2f, IM_COL32(232, 32, 52, 235));
    dl->AddCircleFilled({hd.x + 6, hd.y - 2}, 2.2f, IM_COL32(232, 32, 52, 235));
}

void DrawButterflies(ImDrawList *dl, ImVec2 a, ImVec2 b) {
    const float t = std::chrono::duration<float>(Clock::now() - t0).count();
    for (int i = 0; i < 8; ++i) {
        float ph = i * 2.1f;
        float x = a.x + std::fmod(120.0f * i + t * (26.0f + i * 3) , std::max(1.0f, b.x - a.x));
        float y = a.y + std::fmod(90.0f * i + std::sin(t * .7f + ph) * 60.0f + 4000.0f,
                                  std::max(1.0f, b.y - a.y));
        float flap = 0.3f + 0.7f * std::fabs(std::sin(t * 8.0f + ph));
        ImU32 col = IM_COL32(232, 32, 52, (int)(60 + 70 * flap));
        dl->AddEllipseFilled({x - 4 * flap, y}, {4 * flap, 6}, col, 0.0f, 10);
        dl->AddEllipseFilled({x + 4 * flap, y}, {4 * flap, 6}, col, 0.0f, 10);
    }
}

void DrawTabRail(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    (void)max;
    const float rh = 56.0f;
    ImFont *f = ImGui::GetIO().FontDefault;
    for (int i = 0; i < 5; ++i) {
        ImVec2 p(min.x, min.y + i * rh);
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton((std::string("##tab") + std::to_string(i)).c_str(), {kRailW - 16, rh - 8});
        bool sel = (g_tab == i);
        ImDrawList *d = ImGui::GetWindowDrawList();
        if (sel) {
            d->AddRectFilled(p, {p.x + kRailW - 16, p.y + rh - 12}, IM_COL32(200, 18, 32, 95), 9.0f);
            d->AddRect(p, {p.x + kRailW - 16, p.y + rh - 12}, IM_COL32(232, 32, 52, 180), 9.0f, 0, 1.0f);
        }
        ImVec2 c(p.x + 16, p.y + 17);
        ImU32 ic = sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(116, 122, 136, 255);
        switch (i) {
            case 0: d->AddRect({c.x-7,c.y-6},{c.x+7,c.y+6},ic,2,0,1.5f); break;
            case 1: d->AddCircle(c,6,ic,0,1.5f); d->AddLine({c.x-9,c.y},{c.x+9,c.y},ic,1.5f); break;
            case 2: d->AddLine({c.x-6,c.y+5},{c.x-1,c.y-5},ic,1.5f); d->AddLine({c.x-1,c.y-5},{c.x+5,c.y+5},ic,1.5f); break;
            case 3: d->AddRect({c.x-6,c.y-6},{c.x+6,c.y+6},ic,2,0,1.5f); break;
            default: d->AddCircle(c,6,ic,0,1.5f); d->AddCircleFilled(c,1.4f,ic); break;
        }
        d->AddText(f, 18.0f, {p.x + 30, p.y + 9}, ic, kRailLabels[i]);
        if (ImGui::IsItemClicked()) g_tab = i;
    }
}

void SectionTitle(const char *t) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled({p.x, p.y + 3}, {p.x + 2, p.y + 19}, C_RED, 1.0f);
    dl->AddText({p.x + 10, p.y}, C_TXT_DIM, t);
    ImGui::Dummy({0, 24});
}

void ColTitle(float x, float y, const char *t) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImFont *f = ImGui::GetIO().FontDefault;
    dl->AddText(f, 20.0f, {x, y}, IM_COL32(232, 32, 52, 240), t);
    dl->AddLine({x, y + 28}, {x + 90, y + 28}, IM_COL32(232, 32, 52, 110), 1.0f);
}

void DrawTabContent(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    dl->AddRectFilled(min, max, IM_COL32(6, 7, 10, 70), 8.0f);
    dl->AddRect(min, max, IM_COL32(255, 255, 255, 22), 8.0f, 0, 1.0f);
    const float gap = 26.0f;
    const float colW = (max.x - min.x - gap) * 0.5f;
    const float top = min.y + 8.0f;
    const float rowTop = top + 38.0f;

    switch (g_tab) {
        case 0:
            ColTitle(min.x, top, "ESP VISUALS");
            ColTitle(min.x + colW + gap, top, "EXTRAS");
            for (int i = 0; i < (int)(sizeof(fVisual)/sizeof(Feat)); ++i) {
                int col = i < 5 ? 0 : 1, row = i < 5 ? i : i - 5;
                FeatureRow(min.x + col * (colW + gap), rowTop + row * 50.0f, colW,
                           fVisual[i].name, &fVisual[i].on);
            }
            break;
        case 1:
            ColTitle(min.x, top, "AIM ASSIST");
            ColTitle(min.x + colW + gap, top, "AIM SETTINGS");
            FeatureRow(min.x, rowTop, colW, "Aimbot", &fAimbot[0].on);
            FeatureRow(min.x, rowTop + 50, colW, "Aim Silent", &fAimbot[1].on,
                       "Targets are ignored unless the target is locked");
            FeatureRow(min.x, rowTop + 118, colW, "Silent Mode", &fAimbot[2].on);
            FeatureRow(min.x, rowTop + 168, colW, "Reset", &fAimbot[3].on);
            FeatureRow(min.x + colW + gap, rowTop, colW, "Ignore Knocked", &fAimbot[4].on);
            FeatureRow(min.x + colW + gap, rowTop + 50, colW, "Aim Line", &auto_fire);
            SliderRow(min.x + colW + gap, rowTop + 100, colW, "Aims FOV Range Size", &fov_val, 40, 600, "px");
            SliderRow(min.x + colW + gap, rowTop + 168, colW, "Circle Size", &range_val, 20, 300, "px");
            SliderRow(min.x + colW + gap, rowTop + 236, colW, "Circle Smoothness", &smooth, 0.0f, 1.0f);
            break;
        case 2:
            ColTitle(min.x, top, "SENSITIVITY");
            ColTitle(min.x + colW + gap, top, "TUNING");
            SliderRow(min.x, rowTop, colW, "Sensi X", &sensi_x, 0.1f, 5.0f);
            SliderRow(min.x, rowTop + 70, colW, "Sensi Y", &sensi_y, 0.1f, 5.0f);
            SliderRow(min.x + colW + gap, rowTop, colW, "Smoothness", &smooth, 0.0f, 1.0f);
            SliderRow(min.x + colW + gap, rowTop + 70, colW, "Jitter", &jitter, 0.0f, 1.0f);
            break;
        case 3:
            ColTitle(min.x, top, "MEMORY");
            ColTitle(min.x + colW + gap, top, "SYSTEM");
            SliderRow(min.x, rowTop, colW, "Joystick Speed", &joy_speed, 0.5f, 4.0f);
            FeatureRow(min.x, rowTop + 70, colW, "Auto Fire", &auto_fire);
            FeatureRow(min.x + colW + gap, rowTop, colW, "Unlock 144 FPS", &fps144);
            ImGui::SetCursorScreenPos({min.x + colW + gap, rowTop + 50});
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(22, 24, 30, 220));
            if (ImGui::Button("RESET GUEST", {colW, 38})) {}
            ImGui::PopStyleColor();
            break;
        default:
            ColTitle(min.x, top, "LICENSE");
            ColTitle(min.x + colW + gap, top, "MENU BUTTON");
            ImGui::SetCursorScreenPos({min.x, rowTop});
            ImGui::PushStyleColor(ImGuiCol_Text, C_TXT_DIM);
            ImGui::TextUnformatted("Seller   @tycoon3777");
            ImGui::TextUnformatted("Key      TYC-XXXX-XXXX-XXXX");
            ImGui::TextUnformatted("Expiry   LIFETIME");
            ImGui::PopStyleColor();
            for (int i = 0; i < 4; ++i) {
                ImGui::SetCursorScreenPos({min.x + colW + gap + (i % 2) * (colW * .5f),
                                           rowTop + (i / 2) * 44.0f});
                ImGui::PushStyleColor(ImGuiCol_Button, menu_btn == i ? C_RED : IM_COL32(22, 24, 30, 220));
                ImGui::PushStyleColor(ImGuiCol_Text, menu_btn == i ? IM_COL32(255,255,255,255) : C_TXT_DIM);
                if (ImGui::Button(kMenuBtn[i], {colW * .5f - 4, 36})) menu_btn = i;
                ImGui::PopStyleColor(2);
            }
            ImGui::SetCursorScreenPos({min.x + colW + gap, rowTop + 96});
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(138, 18, 30, 235));
            if (ImGui::Button("EXIT MENU", {colW, 40})) {
                FILE *f = fopen("/data/local/tmp/tyc_hidden", "w");
                if (f) fclose(f);
                collapsed = true;
                ApplyLayerGeometry();
            }
            ImGui::PopStyleColor();
            break;
    }
}
}

void init_My_drawdata() {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->Clear();
    io.FontDefault = io.Fonts->AddFontFromMemoryTTF(
        (void *)OPPOSans_H, OPPOSans_H_size, 26.0f);
    if (!io.FontDefault) io.FontDefault = io.Fonts->AddFontDefault();
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = {0, 0};
    style.WindowBorderSize = 0;
    style.FrameRounding = 6;
    style.Colors[ImGuiCol_WindowBg] = {0, 0, 0, 0};

    layer_scale = std::min({1.0f,
        (abs_ScreenX - 16.0f) / kProducerWidth,
        (abs_ScreenY - 32.0f) / kProducerHeight});
    layer_scale = std::max(kMinScale, layer_scale);
    ApplyLayerGeometry();
    surface_screen_x = (abs_ScreenX - native_window_screen_x) * .5f;
    surface_screen_y = (abs_ScreenY - native_window_screen_y) * .5f;
    android::ANativeWindowCreator::SetPosition(window, surface_screen_x, surface_screen_y);
}

void screen_config() {
    const auto now = Clock::now();
    if (last_display_query != Clock::time_point{} &&
        now - last_display_query < std::chrono::milliseconds(250)) return;
    displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
    last_display_query = now;
}

void drawBegin() {
    screen_config();
    Touch::setOrientation(displayInfo.orientation);
    ImGuiIO &io = ImGui::GetIO();
    Touch::TouchSnapshot snapshot{};
    while (Touch::GetSnapshot(&snapshot)) {
        if (!snapshot.valid || snapshot.sequence == last_sequence) continue;
        last_sequence = snapshot.sequence;
        touch_x = snapshot.x;
        touch_y = snapshot.y;
        touch_down = snapshot.down;
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMousePosEvent((snapshot.x - surface_screen_x) / layer_scale,
                            (snapshot.y - surface_screen_y) / layer_scale);
        io.AddMouseButtonEvent(0, snapshot.down);
    }
}

void Layout_tick_UI(bool *running) {
    ImGui::SetNextWindowPos({0, 0}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({kProducerWidth, (float)LogicalLayerHeight()}, ImGuiCond_Always);
    ImGui::Begin("##overlay_host", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);

    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float glass_h = collapsed ? kTitleHeight : kBaseHeight;
    const ImVec2 glass_min(kSideMargin, kTopMargin);
    const ImVec2 glass_max(kSideMargin + kBaseWidth, kTopMargin + glass_h);

    dl->AddRectFilled(glass_min, glass_max, C_GLASS, 8.0f);
    dl->AddRect(glass_min, glass_max, IM_COL32(255, 255, 255, 70), 9.0f, 0, 1.3f);
    CornerBrackets(dl, glass_min, glass_max);
    dl->AddLine({kSideMargin + 14, kTopMargin + kTitleHeight},
                {kSideMargin + kBaseWidth - 14, kTopMargin + kTitleHeight}, C_RED_D, 1.0f);

    DrawDragon(dl, {glass_min.x + 6, glass_min.y + kTitleHeight + 6},
                    {glass_max.x - 6, glass_max.y + 34.0f});
    DrawButterflies(dl, {glass_min.x + 10, glass_min.y + kTitleHeight + 10},
                         {glass_max.x - 10, glass_max.y - 10});

    {
        ImFont *bf = ImGui::GetIO().FontDefault;
        const char *big = "TYCOON THE DRAGON";
        float bs = 100.0f;
        ImVec2 bt = bf->CalcTextSizeA(bs, 10000.0f, 0.0f, big);
        bs *= (kBaseWidth + 140.0f) / std::max(1.0f, bt.x);
        bt = bf->CalcTextSizeA(bs, 10000.0f, 0.0f, big);
        float ty = glass_min.y + kBaseHeight * 0.58f;
        float tx = glass_min.x + (kBaseWidth - bt.x) * .5f - 18.0f;
        dl->AddText(bf, bs, {tx + 3, ty + 3}, IM_COL32(120, 6, 14, 170), big);
        dl->AddText(bf, bs, {tx, ty}, IM_COL32(224, 22, 34, 245), big);
        dl->AddText(bf, bs, {tx + 1.5f, ty}, IM_COL32(255, 70, 80, 130), big);
    }

    ImGui::SetCursorPos({kSideMargin + 6, kTopMargin + 6});
    ImGui::InvisibleButton("##drag", {kBaseWidth - 200, 64});
    if (ImGui::IsItemActivated()) {
        dragging = true;
        drag_touch_start = {touch_x, touch_y};
        drag_surface_start = {surface_screen_x, surface_screen_y};
    }
    if (dragging && touch_down) {
        surface_screen_x = std::clamp(
            drag_surface_start.x + touch_x - drag_touch_start.x,
            0.0f, (float)std::max(0, abs_ScreenX-native_window_screen_x));
        surface_screen_y = std::clamp(
            drag_surface_start.y + touch_y - drag_touch_start.y,
            0.0f, (float)std::max(0, abs_ScreenY-native_window_screen_y));
        android::ANativeWindowCreator::SetPosition(window,surface_screen_x,surface_screen_y);
    }
    if (dragging && !touch_down) dragging = false;

    ImGui::SetCursorPos({kSideMargin+kBaseWidth-146,kTopMargin+16});
    ImGui::InvisibleButton("##collapse",{56,44});
    ImVec2 cmin=ImGui::GetItemRectMin(),cmax=ImGui::GetItemRectMax();
    dl->AddRect(cmin,cmax,IM_COL32(232,32,52,120),7,0,1.2f);
    ImVec2 cc((cmin.x+cmax.x)*.5f,(cmin.y+cmax.y)*.5f);
    if(collapsed) dl->AddTriangleFilled({cc.x-9,cc.y-5},{cc.x+9,cc.y-5},{cc.x,cc.y+6},C_RED);
    else dl->AddTriangleFilled({cc.x,cc.y-6},{cc.x-9,cc.y+5},{cc.x+9,cc.y+5},C_RED);
    if(ImGui::IsItemClicked()) { collapsed=!collapsed; ApplyLayerGeometry(); }

    ImGui::SetCursorPos({kSideMargin+kBaseWidth-84,kTopMargin+16});
    ImGui::InvisibleButton("##close",{56,44});
    ImVec2 xmin=ImGui::GetItemRectMin(),xmax=ImGui::GetItemRectMax();
    dl->AddRect(xmin,xmax,IM_COL32(232,32,52,120),7,0,1.2f);
    ImVec2 xc((xmin.x+xmax.x)*.5f,(xmin.y+xmax.y)*.5f);
    dl->AddLine({xc.x-7,xc.y-7},{xc.x+7,xc.y+7},C_RED,2);
    dl->AddLine({xc.x+7,xc.y-7},{xc.x-7,xc.y+7},C_RED,2);
    if(ImGui::IsItemClicked()) { collapsed=true; ApplyLayerGeometry(); }

    if(!collapsed) {
        DrawTabRail(dl, {kSideMargin + 14, kTopMargin + kTitleHeight + 10},
                        {kSideMargin + 14 + kRailW, kTopMargin + kBaseHeight - 54});
        DrawTabContent(dl, {kSideMargin + 148, kTopMargin + kTitleHeight + 10},
                           {kSideMargin + kBaseWidth - 18, kTopMargin + kBaseHeight - 54});

        const float fy = kTopMargin + kBaseHeight - 50;
        dl->AddLine({kSideMargin + 22, fy}, {kSideMargin + kBaseWidth - 22, fy}, C_LINE, 1.0f);
        dl->AddCircleFilled({kSideMargin + 30, fy + 22}, 3.6f, IM_COL32(70, 220, 120, 255));
        dl->AddText({kSideMargin + 42, fy + 10}, C_TXT_DIM, "STREAM PROOF");
        dl->AddText({kSideMargin + 230, fy + 10}, C_TXT_DIM, "HWID  4A7F-9C21");
        char fps[32];
        std::snprintf(fps, sizeof(fps), "%d FPS", (int)ImGui::GetIO().Framerate);
        ImVec2 fs = ImGui::CalcTextSize(fps);
        dl->AddText({kSideMargin + kBaseWidth - 22 - fs.x, fy + 10}, C_RED, fps);

        constexpr float hit=60;
        const float corner_y=kTopMargin+kBaseHeight+2;
        const ImVec2 left_center(kSideMargin-2,corner_y);
        const ImVec2 right_center(kSideMargin+kBaseWidth+2,corner_y);
        ImGui::SetCursorPos({left_center.x-hit*.5f,left_center.y-hit*.5f});
        ImGui::InvisibleButton("##resize_left",{hit,hit});
        bool left=ImGui::IsItemActivated();
        dl->AddTriangleFilled({left_center.x-12,left_center.y+12},
                              {left_center.x-12,left_center.y-12},
                              {left_center.x+12,left_center.y+12},IM_COL32(232,32,52,200));
        ImGui::SetCursorPos({right_center.x-hit*.5f,right_center.y-hit*.5f});
        ImGui::InvisibleButton("##resize_right",{hit,hit});
        bool right=ImGui::IsItemActivated();
        dl->AddTriangleFilled({right_center.x+12,right_center.y+12},
                              {right_center.x-12,right_center.y+12},
                              {right_center.x+12,right_center.y-12},IM_COL32(232,32,52,200));

        if(left||right){
            resize_mode=left?ResizeMode::LeftBottom:ResizeMode::RightBottom;
            resize_start_scale=layer_scale;
            resize_touch_start_x=touch_x; resize_touch_start_y=touch_y;
            resize_fixed_x=resize_mode==ResizeMode::LeftBottom
                ?surface_screen_x+(kSideMargin+kBaseWidth)*layer_scale
                :surface_screen_x+kSideMargin*layer_scale;
            resize_fixed_y=surface_screen_y;
        }
        if(resize_mode!=ResizeMode::None&&touch_down){
            float dx=touch_x-resize_touch_start_x,dy=touch_y-resize_touch_start_y;
            float sign=resize_mode==ResizeMode::LeftBottom?-1.0f:1.0f;
            float projected=((sign*dx)*kBaseWidth+dy*kBaseHeight)/
                (kBaseWidth*kBaseWidth+kBaseHeight*kBaseHeight);
            float maxx=abs_ScreenX/kProducerWidth;
            float maxy=(abs_ScreenY-resize_fixed_y)/kProducerHeight;
            layer_scale=std::clamp(resize_start_scale+projected,kMinScale,
                std::max(kMinScale,std::min(maxx,maxy)));
            if(resize_mode==ResizeMode::LeftBottom)
                surface_screen_x=resize_fixed_x-(kSideMargin+kBaseWidth)*layer_scale;
            else surface_screen_x=resize_fixed_x-kSideMargin*layer_scale;
            surface_screen_x=std::clamp(surface_screen_x,0.0f,
                (float)abs_ScreenX-kProducerWidth*layer_scale);
            surface_screen_y=resize_fixed_y;
            ApplyLayerGeometry();
            android::ANativeWindowCreator::SetPosition(window,surface_screen_x,surface_screen_y);
        }
        if(resize_mode!=ResizeMode::None&&!touch_down) resize_mode=ResizeMode::None;
    }

    if(resize_mode!=ResizeMode::None){
        char label[32];
        std::snprintf(label,sizeof(label),"%d x %d",
            (int)std::lround(kBaseWidth*layer_scale),(int)std::lround(kBaseHeight*layer_scale));
        ImVec2 ts=ImGui::CalcTextSize(label);
        ImVec2 p(kSideMargin+(kBaseWidth-ts.x)*.5f,18);
        dl->AddRectFilled({p.x-16,p.y-8},{p.x+ts.x+16,p.y+ts.y+8},IM_COL32(18,21,29,220),16);
        dl->AddText(p,IM_COL32_WHITE,label);
    }

    ImGui::End();

    float sc=layer_scale;
    float glass_y=surface_screen_y+kTopMargin*sc;
    float glass_h_px=(collapsed?kTitleHeight:kBaseHeight)*sc;
    float glass_x=surface_screen_x+kSideMargin*sc;
    My_Vector2 glass_pos(glass_x,glass_y);
    My_Vector2 glass_size(kBaseWidth*sc,glass_h_px);
    Touch::SetTouchObstacle(&glass_pos,&glass_size,1);
    My_Vector2 circle_center[2]={{glass_x-2*sc,glass_y+glass_h_px+2*sc},
        {glass_x+(kBaseWidth+2)*sc,glass_y+glass_h_px+2*sc}};
    float circle_radius[2]={30*sc,30*sc};
    Touch::SetTouchCircles(circle_center,circle_radius,collapsed?0:2);
}
