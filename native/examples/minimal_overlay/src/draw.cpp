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
constexpr float kBaseHeight = 700.0f;
constexpr float kTitleHeight = 84.0f;
constexpr float kTopMargin = 64.0f;
constexpr float kBottomMargin = 32.0f;
constexpr float kProducerHeight = kTopMargin + kBaseHeight + kBottomMargin;
constexpr float kMinScale = 0.56f;
constexpr float kRailW = 122.0f;
constexpr float kRowH = 52.0f;

const ImU32 C_RED      = IM_COL32(232, 32, 52, 255);
const ImU32 C_RED_D    = IM_COL32(232, 32, 52, 90);
const ImU32 C_GLASS    = IM_COL32(7, 8, 11, 244);
const ImU32 C_LINE     = IM_COL32(255, 255, 255, 26);
const ImU32 C_TXT      = IM_COL32(238, 240, 246, 255);
const ImU32 C_TXT_DIM  = IM_COL32(126, 132, 146, 255);
const ImU32 C_OFF      = IM_COL32(40, 44, 54, 255);
const ImU32 C_ON       = IM_COL32(232, 32, 52, 255);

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

void FeatureRow(const char *label, bool *v) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton(label, {w, kRowH});
    if (ImGui::IsItemClicked()) *v = !*v;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (ImGui::IsItemHovered())
        dl->AddRectFilled(p, {p.x + w, p.y + kRowH - 8}, IM_COL32(255, 255, 255, 10), 6.0f);
    dl->AddText({p.x + 4, p.y + 12}, *v ? C_TXT : C_TXT_DIM, label);
    Pill(dl, {p.x + w - 84, p.y + 11}, 52, *v);
    dl->AddLine({p.x, p.y + kRowH - 4}, {p.x + w, p.y + kRowH - 4}, C_LINE, 1.0f);
    ImGui::SetCursorScreenPos({p.x, p.y + kRowH});
}

void SliderRow(const char *label, float *v, float lo, float hi) {
    ImGui::TextUnformatted(label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 80);
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.2f", *v);
    ImGui::PushStyleColor(ImGuiCol_Text, C_RED);
    ImGui::TextUnformatted(buf);
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(24, 26, 33, 255));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, C_RED);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, C_RED);
    ImGui::SliderFloat((std::string("##") + label).c_str(), v, lo, hi, "");
    ImGui::PopStyleColor(3);
    ImGui::Spacing();
}

void CornerBrackets(ImDrawList *dl, ImVec2 a, ImVec2 b) {
    const float L = 22.0f;
    ImU32 c = IM_COL32(232, 32, 52, 200);
    dl->AddLine(a, {a.x + L, a.y}, c, 2.0f);
    dl->AddLine(a, {a.x, a.y + L}, c, 2.0f);
    dl->AddLine({b.x - L, a.y}, {b.x, a.y}, c, 2.0f);
    dl->AddLine({b.x, a.y}, {b.x, a.y + L}, c, 2.0f);
    dl->AddLine({a.x, b.y - L}, {a.x, b.y}, c, 2.0f);
    dl->AddLine({a.x, b.y}, {a.x + L, b.y}, c, 2.0f);
    dl->AddLine({b.x - L, b.y}, {b.x, b.y}, c, 2.0f);
    dl->AddLine({b.x, b.y - L}, {b.x, b.y}, c, 2.0f);
}
struct Seg { float x1, y1, x2, y2; };
struct Arc { float x1, y1, cx, cy, x2, y2; };

const Seg kBones[] = {
    {0.470f,0.250f,0.400f,0.130f},{0.400f,0.130f,0.340f,0.055f},
    {0.462f,0.300f,0.330f,0.180f},{0.330f,0.180f,0.250f,0.090f},
    {0.455f,0.360f,0.290f,0.270f},{0.290f,0.270f,0.200f,0.200f},
    {0.448f,0.420f,0.250f,0.380f},{0.250f,0.380f,0.160f,0.340f},
    {0.440f,0.480f,0.220f,0.500f},{0.220f,0.500f,0.150f,0.490f},
    {0.400f,0.130f,0.300f,0.100f},{0.330f,0.180f,0.235f,0.160f},
    {0.290f,0.270f,0.180f,0.265f},{0.250f,0.380f,0.130f,0.395f},
    {0.220f,0.500f,0.105f,0.545f},
    {0.478f,0.200f,0.470f,0.245f},{0.470f,0.250f,0.400f,0.215f},
    {0.478f,0.118f,0.440f,0.075f},{0.470f,0.132f,0.425f,0.105f},
    {0.472f,0.135f,0.500f,0.105f},{0.500f,0.105f,0.528f,0.135f},
    {0.472f,0.135f,0.455f,0.175f},{0.455f,0.175f,0.500f,0.190f},
};
const Arc kArcs[] = {
    {0.340f,0.055f,0.285f,0.070f,0.250f,0.090f},
    {0.250f,0.090f,0.215f,0.130f,0.200f,0.200f},
    {0.200f,0.200f,0.170f,0.270f,0.160f,0.340f},
    {0.160f,0.340f,0.145f,0.420f,0.150f,0.490f},
    {0.150f,0.490f,0.155f,0.560f,0.190f,0.610f},
};
const Seg kBody[] = {
    {0.500f,0.190f,0.500f,0.240f},{0.500f,0.240f,0.500f,0.360f},
    {0.500f,0.360f,0.487f,0.470f},{0.487f,0.470f,0.462f,0.575f},
    {0.462f,0.575f,0.425f,0.670f},{0.425f,0.670f,0.380f,0.750f},
    {0.380f,0.750f,0.325f,0.815f},{0.325f,0.815f,0.275f,0.870f},
    {0.275f,0.870f,0.230f,0.925f},{0.230f,0.925f,0.255f,0.965f},
    {0.255f,0.965f,0.315f,0.945f},{0.315f,0.945f,0.345f,0.905f},
};

void DrawDragon(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    const float t = std::chrono::duration<float>(Clock::now() - t0).count();
    const float w = max.x - min.x, h = max.y - min.y;
    const float br = 1.0f + std::sin(t * 0.5f) * 0.014f;
    const float drift = std::sin(t * 0.22f) * 10.0f;
    auto X = [&](float px, float py, int i) {
        float wob = std::sin(t * 0.7f + i * 0.45f) * 2.2f;
        return ImVec2(min.x + (0.5f + (px - 0.5f) * br) * w + drift,
                      min.y + py * h + wob);
    };
    auto L = [&](const Seg &s, ImU32 c, float th, int base) {
        dl->AddLine(X(s.x1, s.y1, base), X(s.x2, s.y2, base + 1), c, th);
        dl->AddLine(X(1 - s.x1, s.y1, base + 40), X(1 - s.x2, s.y2, base + 41), c, th);
    };

    for (int i = 0; i < (int)(sizeof(kArcs)/sizeof(Arc)); ++i) {
        const Arc &a = kArcs[i];
        dl->AddBezierQuadratic(X(a.x1, a.y1, 100 + i), X(a.cx, a.cy, 101 + i),
                               X(a.x2, a.y2, 102 + i), IM_COL32(232, 32, 52, 60), 1.0f);
        dl->AddBezierQuadratic(X(1 - a.x1, a.y1, 140 + i), X(1 - a.cx, a.cy, 141 + i),
                               X(1 - a.x2, a.y2, 142 + i), IM_COL32(232, 32, 52, 60), 1.0f);
    }
    for (int i = 0; i < (int)(sizeof(kBones)/sizeof(Seg)); ++i)
        L(kBones[i], IM_COL32(255, 232, 232, 105), 1.15f, 200 + i * 2);

    for (int i = 0; i < (int)(sizeof(kBody)/sizeof(Seg)); ++i) {
        const Seg &s = kBody[i];
        dl->AddLine(X(s.x1, s.y1, i), X(s.x2, s.y2, i + 1), IM_COL32(232, 32, 52, 45), 5.0f);
        dl->AddLine(X(s.x1, s.y1, i), X(s.x2, s.y2, i + 1), IM_COL32(255, 240, 240, 165), 1.6f);
        ImVec2 p = X(s.x1, s.y1, i), q = X(s.x2, s.y2, i + 1);
        ImVec2 d(q.x - p.x, q.y - p.y);
        float len = std::sqrt(d.x * d.x + d.y * d.y) + 0.001f;
        float nx = -d.y / len, ny = d.x / len;
        float sp = 15.0f - i * 0.9f;
        if (sp < 4.0f) sp = 4.0f;
        dl->AddLine(p, {p.x + nx * sp, p.y + ny * sp}, IM_COL32(232, 32, 52, 130), 1.2f);
        dl->AddLine(p, {p.x - nx * sp, p.y - ny * sp}, IM_COL32(232, 32, 52, 130), 1.2f);
    }

    ImVec2 eyeL = X(0.487f, 0.140f, 5), eyeR = X(0.513f, 0.140f, 6);
    dl->AddCircleFilled(eyeL, 2.4f, IM_COL32(232, 32, 52, 240));
    dl->AddCircleFilled(eyeR, 2.4f, IM_COL32(232, 32, 52, 240));
    dl->AddLine(X(0.528f, 0.135f, 7), X(0.545f, 0.175f, 8), IM_COL32(255, 240, 240, 150), 1.4f);
    dl->AddLine(X(0.545f, 0.175f, 8), X(0.500f, 0.190f, 9), IM_COL32(255, 240, 240, 150), 1.4f);
    dl->AddLine(X(0.522f, 0.118f, 10), X(0.560f, 0.075f, 11), IM_COL32(255, 240, 240, 130), 1.2f);
    dl->AddLine(X(0.530f, 0.132f, 12), X(0.575f, 0.105f, 13), IM_COL32(255, 240, 240, 130), 1.2f);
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
    (void)dl;
    const float rh = 62.0f;
    for (int i = 0; i < 5; ++i) {
        ImVec2 p(min.x, min.y + 8 + i * rh);
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton((std::string("##tab") + std::to_string(i)).c_str(), {kRailW - 12, rh - 8});
        bool sel = (g_tab == i);
        ImDrawList *d = ImGui::GetWindowDrawList();
        if (sel) {
            d->AddRectFilled(p, {p.x + kRailW - 12, p.y + rh - 8}, IM_COL32(232, 32, 52, 26), 6.0f);
            d->AddRectFilled({p.x - 6, p.y + 4}, {p.x - 3, p.y + rh - 12}, C_RED, 2.0f);
        }
        ImVec2 c(p.x + 12, p.y + 18);
        ImU32 ic = sel ? C_RED : C_TXT_DIM;
        switch (i) {
            case 0: d->AddRect({c.x-7,c.y-6},{c.x+7,c.y+6},ic,2,0,1.6f); break;
            case 1: d->AddCircle(c,7,ic,0,1.6f); d->AddLine({c.x-10,c.y},{c.x+10,c.y},ic,1.6f); break;
            case 2: d->AddLine({c.x-7,c.y+6},{c.x-1,c.y-6},ic,1.6f); d->AddLine({c.x-1,c.y-6},{c.x+6,c.y+6},ic,1.6f); break;
            case 3: d->AddRect({c.x-6,c.y-6},{c.x+6,c.y+6},ic,2,0,1.6f); break;
            default: d->AddCircle(c,7,ic,0,1.6f); d->AddCircleFilled(c,1.6f,ic); break;
        }
        d->AddText({c.x + 14, c.y - 10}, sel ? C_TXT : C_TXT_DIM, kTabNames[i]);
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

void DrawTabContent(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    dl->AddRectFilled(min, max, IM_COL32(8, 9, 13, 88), 10.0f);
    dl->AddRect(min, max, IM_COL32(232, 32, 52, 60), 10.0f, 0, 1.0f);
    ImGui::SetCursorScreenPos({min.x + 22, min.y + 14});
    ImGui::BeginChild("##tabbody", {max.x - min.x - 44, max.y - min.y - 28},
                      false, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleColor(ImGuiCol_Text, C_TXT);
    ImGui::TextUnformatted(kTabNames[g_tab]);
    ImGui::PopStyleColor();
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 64);
    ImGui::PushStyleColor(ImGuiCol_Text, C_RED);
    ImGui::Text("%d ON", ActiveCount());
    ImGui::PopStyleColor();
    ImGui::Dummy({0, 2});
    ImGui::Separator();

    switch (g_tab) {
        case 0: for (auto &f : fVisual) FeatureRow(f.name, &f.on); break;
        case 1:
            for (auto &f : fAimbot) FeatureRow(f.name, &f.on);
            SectionTitle("TARGET BONE");
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, target_bone == i ? C_RED : IM_COL32(24,26,33,255));
                ImGui::PushStyleColor(ImGuiCol_Text, target_bone == i ? IM_COL32(255,255,255,255) : C_TXT_DIM);
                if (ImGui::Button(kBones[i], {104, 38})) target_bone = i;
                ImGui::PopStyleColor(2);
            }
            ImGui::Spacing();
            SliderRow("FOV Radius", &fov_val, 40, 600);
            SliderRow("Range", &range_val, 20, 300);
            break;
        case 2:
            SliderRow("Sensi X", &sensi_x, 0.1f, 5.0f);
            SliderRow("Sensi Y", &sensi_y, 0.1f, 5.0f);
            SliderRow("Smoothness", &smooth, 0.0f, 1.0f);
            SliderRow("Jitter", &jitter, 0.0f, 1.0f);
            break;
        case 3:
            SliderRow("Joystick Speed", &joy_speed, 0.5f, 4.0f);
            FeatureRow("Auto Fire", &auto_fire);
            FeatureRow("Unlock 144 FPS", &fps144);
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24,26,33,255));
            if (ImGui::Button("RESET GUEST", {ImGui::GetContentRegionAvail().x, 42})) {}
            ImGui::PopStyleColor();
            break;
        default:
            ImGui::PushStyleColor(ImGuiCol_Text, C_RED);
            ImGui::TextUnformatted("TYCOON STREAMER  v1.0");
            ImGui::PopStyleColor();
            ImGui::TextUnformatted("Seller: @tycoon3777");
            ImGui::TextUnformatted("Key: TYC-XXXX-XXXX-XXXX");
            ImGui::TextUnformatted("Expiry: LIFETIME");
            SectionTitle("MENU BUTTON");
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, menu_btn == i ? C_RED : IM_COL32(24,26,33,255));
                ImGui::PushStyleColor(ImGuiCol_Text, menu_btn == i ? IM_COL32(255,255,255,255) : C_TXT_DIM);
                if (ImGui::Button(kMenuBtn[i], {104, 38})) menu_btn = i;
                ImGui::PopStyleColor(2);
            }
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(140, 18, 30, 255));
            if (ImGui::Button("EXIT MENU", {ImGui::GetContentRegionAvail().x, 44})) {
                FILE *f = fopen("/data/local/tmp/tyc_hidden", "w");
                if (f) fclose(f);
                collapsed = true;
                ApplyLayerGeometry();
            }
            ImGui::PopStyleColor();
            break;
    }
    ImGui::EndChild();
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
    dl->AddRect(glass_min, glass_max, C_RED_D, 8.0f, 0, 1.4f);
    CornerBrackets(dl, glass_min, glass_max);
    dl->AddLine({kSideMargin + 14, kTopMargin + kTitleHeight},
                {kSideMargin + kBaseWidth - 14, kTopMargin + kTitleHeight}, C_RED_D, 1.0f);

    DrawDragon(dl, {glass_min.x + 4, glass_min.y + kTitleHeight + 2},
                    {glass_min.x + kBaseWidth * 0.74f, glass_max.y + 30.0f});
    DrawButterflies(dl, {glass_min.x + 10, glass_min.y + kTitleHeight + 10},
                         {glass_max.x - 10, glass_max.y - 10});

    {
        ImFont *bf = ImGui::GetIO().FontDefault;
        const char *big = "ONYX";
        float bs = 104.0f;
        ImVec2 bt = bf->CalcTextSizeA(bs, 10000.0f, 0.0f, big);
        dl->AddText(bf, bs, {glass_min.x + (kBaseWidth - bt.x) * .5f, glass_min.y + 262.0f},
                    IM_COL32(232, 32, 52, 120), big);
        const char *sub = "S T R E A M   S U I T E";
        ImVec2 st = ImGui::CalcTextSize(sub);
        dl->AddText({glass_min.x + (kBaseWidth - st.x) * .5f, glass_min.y + 384.0f},
                    IM_COL32(255, 235, 235, 150), sub);
    }

    dl->AddRectFilled({kSideMargin + 20, kTopMargin + 20}, {kSideMargin + 24, kTopMargin + 50}, C_RED, 1.0f);
    dl->AddText({kSideMargin + 34, kTopMargin + 14}, C_TXT, "ONYX");
    dl->AddText({kSideMargin + 34, kTopMargin + 46}, IM_COL32(232, 32, 52, 255), "S T R E A M   S U I T E");
    if (collapsed) {
        char cnt[48];
        std::snprintf(cnt, sizeof(cnt), "%d ON", ActiveCount());
        dl->AddText({kSideMargin + 260, kTopMargin + 28}, C_TXT_DIM, cnt);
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
        DrawTabRail(dl, {kSideMargin + 22, kTopMargin + kTitleHeight + 12},
                        {kSideMargin + 22 + kRailW, kTopMargin + kBaseHeight - 64});
        DrawTabContent(dl, {kSideMargin + 336, kTopMargin + kTitleHeight + 12},
                           {kSideMargin + kBaseWidth - 22, kTopMargin + kBaseHeight - 64});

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
