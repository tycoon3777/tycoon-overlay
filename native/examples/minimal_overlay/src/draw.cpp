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
constexpr float kTitleHeight = 78.0f;
constexpr float kTopMargin = 64.0f;
constexpr float kBottomMargin = 32.0f;
constexpr float kProducerHeight = kTopMargin + kBaseHeight + kBottomMargin;
constexpr float kMinScale = 0.56f;
constexpr float kRailW = 78.0f;
constexpr float kRowH = 56.0f;

const ImU32 C_ORANGE   = IM_COL32(255, 138, 30, 255);
const ImU32 C_ORANGE_D = IM_COL32(255, 138, 30, 70);
const ImU32 C_GLASS    = IM_COL32(12, 13, 18, 244);
const ImU32 C_PANEL    = IM_COL32(20, 22, 28, 255);
const ImU32 C_CARD     = IM_COL32(25, 27, 34, 255);
const ImU32 C_CARD_H   = IM_COL32(32, 35, 44, 255);
const ImU32 C_RAIL     = IM_COL32(15, 16, 21, 255);
const ImU32 C_TXT      = IM_COL32(240, 242, 248, 255);
const ImU32 C_TXT_DIM  = IM_COL32(138, 144, 158, 255);
const ImU32 C_OFF      = IM_COL32(46, 50, 60, 255);
const ImU32 C_ON       = IM_COL32(255, 138, 30, 255);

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

struct Bfly { float x, y, sp, ph, sz; };
constexpr int kBf = 12;
Bfly g_bf[kBf];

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
    const float h = 28.0f;
    dl->AddRectFilled(p, {p.x + w, p.y + h}, on ? C_ON : C_OFF, h * .5f);
    float kx = on ? p.x + w - h * .5f - 4 : p.x + h * .5f + 4;
    dl->AddCircleFilled({kx, p.y + h * .5f}, h * .5f - 6, IM_COL32(255, 255, 255, 255));
}

void FeatureRow(const char *label, bool *v) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = kBaseWidth - 48;
    ImGui::InvisibleButton(label, {w, kRowH});
    if (ImGui::IsItemClicked()) *v = !*v;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    bool hov = ImGui::IsItemHovered();
    dl->AddRectFilled(p, {p.x + w, p.y + kRowH - 6}, hov ? C_CARD_H : C_CARD, 10.0f);
    dl->AddRectFilled({p.x, p.y + 12}, {p.x + 3, p.y + kRowH - 18},
        *v ? C_ORANGE : IM_COL32(58, 62, 72, 255), 2.0f);
    dl->AddText({p.x + 18, p.y + 14}, *v ? C_TXT : C_TXT_DIM, label);
    Pill(dl, {p.x + w - 96, p.y + 12}, 56, *v);
    ImGui::SetCursorScreenPos({p.x, p.y + kRowH + 6});
}

void SliderRow(const char *label, float *v, float lo, float hi) {
    ImGui::TextUnformatted(label);
    ImGui::SameLine(kBaseWidth - 48 - 74);
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.2f", *v);
    ImGui::PushStyleColor(ImGuiCol_Text, C_ORANGE);
    ImGui::TextUnformatted(buf);
    ImGui::PopStyleColor();
    ImGui::SetNextItemWidth(kBaseWidth - 48);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, C_CARD);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, C_ORANGE);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, C_ORANGE);
    ImGui::SliderFloat((std::string("##") + label).c_str(), v, lo, hi, "");
    ImGui::PopStyleColor(3);
    ImGui::Spacing();
}
void DrawButterflies(ImDrawList *dl, ImVec2 a, ImVec2 b) {
    float t = std::chrono::duration<float>(Clock::now() - t0).count();
    for (int i = 0; i < kBf; ++i) {
        Bfly &f = g_bf[i];
        float y = f.y + std::sin(t * f.sp + f.ph) * 34.0f;
        float x = f.x + std::sin(t * f.sp * .5f + f.ph * 2) * 26.0f;
        x = std::fmod(x - a.x + 4000.0f, std::max(1.0f, b.x - a.x)) + a.x;
        y = std::fmod(y - a.y + 4000.0f, std::max(1.0f, b.y - a.y)) + a.y;
        float flap = 0.35f + 0.65f * std::fabs(std::sin(t * 7.0f + f.ph));
        float s = f.sz;
        ImU32 col = IM_COL32(255, 160, 60, (int)(70 + 60 * flap));
        dl->AddEllipseFilled({x - s * flap, y}, {s * flap, s}, col, 0.0f, 12);
        dl->AddEllipseFilled({x + s * flap, y}, {s * flap, s}, col, 0.0f, 12);
        dl->AddCircleFilled({x, y}, 1.6f, IM_COL32(255, 210, 150, 120));
    }
}

void DrawScanline(ImDrawList *dl, ImVec2 a, ImVec2 b) {
    float t = std::chrono::duration<float>(Clock::now() - t0).count();
    float x = a.x + std::fmod(t * 130.0f, std::max(1.0f, b.x - a.x));
    dl->AddRectFilledMultiColor({x - 26, a.y}, {x + 26, b.y},
        IM_COL32(255, 138, 30, 0), IM_COL32(255, 138, 30, 55),
        IM_COL32(255, 138, 30, 55), IM_COL32(255, 138, 30, 0));
    dl->AddLine({x, a.y}, {x, b.y}, IM_COL32(255, 180, 90, 90), 1.5f);
}

void DrawTabRail(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    dl->AddRectFilled(min, max, C_RAIL, 14.0f);
    dl->AddRect(min, max, IM_COL32(255, 138, 30, 30), 14.0f, 0, 1.0f);
    const float rh = 96.0f;
    for (int i = 0; i < 5; ++i) {
        ImVec2 p(min.x + 8, min.y + 12 + i * rh);
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton((std::string("##tab") + std::to_string(i)).c_str(), {62, rh - 14});
        bool sel = (g_tab == i);
        ImVec2 q(p.x + 62, p.y + rh - 14);
        if (sel) {
            dl->AddRectFilled(p, q, IM_COL32(255, 138, 30, 38), 12.0f);
            dl->AddRect(p, q, IM_COL32(255, 138, 30, 120), 12.0f, 0, 1.2f);
        }
        ImVec2 c((p.x + q.x) * .5f, p.y + 30.0f);
        ImU32 ic = sel ? C_ORANGE : C_TXT_DIM;
        switch (i) {
            case 0: dl->AddRect({c.x-11,c.y-9},{c.x+11,c.y+9},ic,2,0,2);
                    dl->AddLine({c.x-11,c.y-3},{c.x+11,c.y-3},ic,2); break;
            case 1: dl->AddCircle(c,10,ic,0,2);
                    dl->AddLine({c.x-14,c.y},{c.x+14,c.y},ic,2);
                    dl->AddLine({c.x,c.y-14},{c.x,c.y+14},ic,2); break;
            case 2: dl->AddLine({c.x-10,c.y+8},{c.x-2,c.y-8},ic,2);
                    dl->AddLine({c.x-2,c.y-8},{c.x+8,c.y+8},ic,2); break;
            case 3: dl->AddRect({c.x-9,c.y-9},{c.x+9,c.y+9},ic,3,0,2);
                    dl->AddLine({c.x-5,c.y},{c.x+5,c.y},ic,2); break;
            default: dl->AddCircle(c,10,ic,0,2);
                    dl->AddLine({c.x,c.y-6},{c.x,c.y+3},ic,2);
                    dl->AddCircleFilled({c.x,c.y+7},1.6f,ic); break;
        }
        ImVec2 ts = ImGui::CalcTextSize(kTabNames[i]);
        ImU32 lc = sel ? C_TXT : C_TXT_DIM;
        dl->AddText({c.x - ts.x * .5f, c.y + 18}, lc, kTabNames[i]);
        if (ImGui::IsItemClicked()) g_tab = i;
    }
}

void SectionTitle(ImDrawList *dl, ImVec2 p, const char *t) {
    dl->AddRectFilled({p.x, p.y + 4}, {p.x + 3, p.y + 20}, C_ORANGE, 2.0f);
    dl->AddText({p.x + 12, p.y}, C_TXT_DIM, t);
}

void DrawTabContent(ImDrawList *dl, ImVec2 min, ImVec2 max) {
    dl->AddRectFilled(min, max, C_PANEL, 14.0f);
    dl->AddRect(min, max, IM_COL32(255, 138, 30, 45), 14.0f, 0, 1.0f);
    ImGui::SetCursorScreenPos({min.x + 24, min.y + 16});
    ImGui::BeginChild("##tabbody", {max.x - min.x - 48, max.y - min.y - 32},
                      false, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleColor(ImGuiCol_Text, C_TXT);
    ImGui::TextUnformatted(kTabNames[g_tab]);
    ImGui::PopStyleColor();
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 4);
    ImGui::PushStyleColor(ImGuiCol_Text, C_ORANGE);
    ImGui::Text("%d ON", ActiveCount());
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    switch (g_tab) {
        case 0: for (auto &f : fVisual) FeatureRow(f.name, &f.on); break;
        case 1:
            for (auto &f : fAimbot) FeatureRow(f.name, &f.on);
            ImGui::Spacing();
            SectionTitle(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), "TARGET BONE");
            ImGui::Dummy({0, 26});
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, target_bone == i ? C_ORANGE : C_CARD);
                ImGui::PushStyleColor(ImGuiCol_Text, target_bone == i ? IM_COL32(20,14,6,255) : C_TXT_DIM);
                if (ImGui::Button(kBones[i], {118, 40})) target_bone = i;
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
            ImGui::PushStyleColor(ImGuiCol_Button, C_CARD);
            if (ImGui::Button("RESET GUEST", {kBaseWidth - 48, 44})) {}
            ImGui::PopStyleColor();
            break;
        default:
            ImGui::PushStyleColor(ImGuiCol_Text, C_ORANGE);
            ImGui::TextUnformatted("TycoOn Streamer  v1.0");
            ImGui::PopStyleColor();
            ImGui::TextUnformatted("Seller: @tycoon3777");
            ImGui::TextUnformatted("Key: TYC-XXXX-XXXX-XXXX");
            ImGui::TextUnformatted("Expiry: LIFETIME");
            ImGui::Spacing();
            SectionTitle(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), "MENU BUTTON");
            ImGui::Dummy({0, 26});
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, menu_btn == i ? C_ORANGE : C_CARD);
                ImGui::PushStyleColor(ImGuiCol_Text, menu_btn == i ? IM_COL32(20,14,6,255) : C_TXT_DIM);
                if (ImGui::Button(kMenuBtn[i], {118, 40})) menu_btn = i;
                ImGui::PopStyleColor(2);
            }
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(132, 26, 26, 255));
            if (ImGui::Button("EXIT MENU", {kBaseWidth - 48, 46})) {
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
        (void *)OPPOSans_H, OPPOSans_H_size, 28.0f);
    if (!io.FontDefault) io.FontDefault = io.Fonts->AddFontDefault();
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = {0, 0};
    style.WindowBorderSize = 0;
    style.FrameRounding = 8;
    style.Colors[ImGuiCol_WindowBg] = {0, 0, 0, 0};

    for (int i = 0; i < kBf; ++i)
        g_bf[i] = { (float)(40 + (i * 137) % 820), (float)(40 + (i * 211) % 620),
                    0.6f + (i % 5) * 0.18f, i * 1.7f, 5.0f + (i % 3) * 2.0f };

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

    dl->AddRectFilled(glass_min, glass_max, C_GLASS, 20.0f);
    dl->AddRect(glass_min, glass_max, C_ORANGE_D, 20.0f, 0, 1.6f);
    dl->AddRectFilledMultiColor(glass_min, {kSideMargin + kBaseWidth, kTopMargin + kTitleHeight},
        IM_COL32(46, 26, 10, 255), IM_COL32(30, 19, 10, 255),
        IM_COL32(20, 15, 10, 255), IM_COL32(22, 16, 10, 255));
    dl->AddRectFilled(glass_min, {kSideMargin + kBaseWidth, kTopMargin + kTitleHeight},
        IM_COL32(255, 138, 30, 14), 20.0f,
        collapsed ? ImDrawFlags_RoundCornersAll : ImDrawFlags_RoundCornersTop);
    dl->AddRectFilled({kSideMargin + 16, kTopMargin + kTitleHeight - 2},
        {kSideMargin + kBaseWidth - 16, kTopMargin + kTitleHeight - 1}, C_ORANGE_D);

    DrawButterflies(dl, {glass_min.x + 6, glass_min.y + kTitleHeight},
                    {glass_max.x - 6, glass_max.y - 6});
    DrawScanline(dl, {glass_min.x + 4, glass_min.y + kTitleHeight},
                 {glass_max.x - 4, glass_max.y - 4});

    dl->AddRectFilled({kSideMargin + 26, kTopMargin + 22}, {kSideMargin + 30, kTopMargin + 54},
        C_ORANGE, 2.0f);
    dl->AddText({kSideMargin + 40, kTopMargin + 16}, C_TXT, "TycoOn");
    dl->AddText({kSideMargin + 40, kTopMargin + 46}, IM_COL32(255, 168, 92, 255), "S T R E A M E R");

    if (collapsed) {
        char cnt[48];
        std::snprintf(cnt, sizeof(cnt), "%d active", ActiveCount());
        dl->AddText({kSideMargin + 250, kTopMargin + 28}, C_TXT_DIM, cnt);
        dl->AddRectFilled({kSideMargin + 360, kTopMargin + 30}, {kSideMargin + 366, kTopMargin + 46},
            C_ORANGE, 2.0f);
    }

    ImGui::SetCursorPos({kSideMargin + 8, kTopMargin + 8});
    ImGui::InvisibleButton("##drag", {kBaseWidth - 210, 60});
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

    ImGui::SetCursorPos({kSideMargin+kBaseWidth-150,kTopMargin+15});
    ImGui::InvisibleButton("##collapse",{58,48});
    ImVec2 cmin=ImGui::GetItemRectMin(),cmax=ImGui::GetItemRectMax();
    dl->AddRectFilled(cmin,cmax,IM_COL32(52,36,22,255),11);
    ImVec2 cc((cmin.x+cmax.x)*.5f,(cmin.y+cmax.y)*.5f);
    if(collapsed) dl->AddTriangleFilled({cc.x-10,cc.y-6},{cc.x+10,cc.y-6},{cc.x,cc.y+7},C_ORANGE);
    else dl->AddTriangleFilled({cc.x,cc.y-7},{cc.x-10,cc.y+6},{cc.x+10,cc.y+6},C_ORANGE);
    if(ImGui::IsItemClicked()) { collapsed=!collapsed; ApplyLayerGeometry(); }

    ImGui::SetCursorPos({kSideMargin+kBaseWidth-86,kTopMargin+15});
    ImGui::InvisibleButton("##close",{58,48});
    ImVec2 xmin=ImGui::GetItemRectMin(),xmax=ImGui::GetItemRectMax();
    dl->AddRectFilled(xmin,xmax,IM_COL32(52,36,22,255),11);
    ImVec2 xc((xmin.x+xmax.x)*.5f,(xmin.y+xmax.y)*.5f);
    dl->AddLine({xc.x-8,xc.y-8},{xc.x+8,xc.y+8},C_ORANGE,3);
    dl->AddLine({xc.x+8,xc.y-8},{xc.x-8,xc.y+8},C_ORANGE,3);
    if(ImGui::IsItemClicked()) { collapsed=true; ApplyLayerGeometry(); }

    if(!collapsed) {
        DrawTabRail(dl, {kSideMargin + 16, kTopMargin + 94},
                        {kSideMargin + 16 + kRailW, kTopMargin + kBaseHeight - 62});
        DrawTabContent(dl, {kSideMargin + 104, kTopMargin + 94},
                           {kSideMargin + kBaseWidth - 16, kTopMargin + kBaseHeight - 62});

        // footer status strip
        const float fy = kTopMargin + kBaseHeight - 50;
        dl->AddRectFilled({kSideMargin + 16, fy}, {kSideMargin + kBaseWidth - 16, fy + 34},
            IM_COL32(16, 17, 22, 255), 10.0f);
        dl->AddCircleFilled({kSideMargin + 32, fy + 17}, 4.0f, IM_COL32(70, 220, 120, 255));
        dl->AddText({kSideMargin + 44, fy + 5}, C_TXT_DIM, "STREAM PROOF");
        dl->AddText({kSideMargin + 240, fy + 5}, C_TXT_DIM, "HWID  4A7F-9C21");
        char fps[32];
        std::snprintf(fps, sizeof(fps), "%d FPS", (int)ImGui::GetIO().Framerate);
        ImVec2 fs = ImGui::CalcTextSize(fps);
        dl->AddText({kSideMargin + kBaseWidth - 32 - fs.x, fy + 5}, C_ORANGE, fps);

        constexpr float hit=60;
        const float corner_y=kTopMargin+kBaseHeight+2;
        const ImVec2 left_center(kSideMargin-2,corner_y);
        const ImVec2 right_center(kSideMargin+kBaseWidth+2,corner_y);
        ImGui::SetCursorPos({left_center.x-hit*.5f,left_center.y-hit*.5f});
        ImGui::InvisibleButton("##resize_left",{hit,hit});
        bool left=ImGui::IsItemActivated();
        dl->AddTriangleFilled({left_center.x-12,left_center.y+12},
                              {left_center.x-12,left_center.y-12},
                              {left_center.x+12,left_center.y+12},IM_COL32(255,150,60,210));
        ImGui::SetCursorPos({right_center.x-hit*.5f,right_center.y-hit*.5f});
        ImGui::InvisibleButton("##resize_right",{hit,hit});
        bool right=ImGui::IsItemActivated();
        dl->AddTriangleFilled({right_center.x+12,right_center.y+12},
                              {right_center.x-12,right_center.y+12},
                              {right_center.x+12,right_center.y-12},IM_COL32(255,150,60,210));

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
