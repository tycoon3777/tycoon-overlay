#include <pthread.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <sys/system_properties.h>
#include <android/log.h>
#include "draw.h"
#include "GraphicsManager.h"

static volatile bool g_stop = false;

static void *Run(void *) {
    usleep(400000);
    graphics = GraphicsManager::getGraphicsInterface(GraphicsManager::OPENGL);
    __android_log_print(ANDROID_LOG_INFO, "TYC", "thread up");
    if (!graphics) { __android_log_print(ANDROID_LOG_INFO, "TYC", "no graphics"); return nullptr; }
    __android_log_print(ANDROID_LOG_INFO, "TYC", "graphics=%p", (void*)graphics.get());
    displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
    if (displayInfo.width <= 0 || displayInfo.height <= 0) {
        char gp[PROP_VALUE_MAX] = {0};
        if (__system_property_get("tyc.geom", gp) > 0)
            sscanf(gp, "%dx%d", &displayInfo.width, &displayInfo.height);
    }
    if (displayInfo.width <= 0 || displayInfo.height <= 0) {
        FILE *p = popen("wm size 2>/dev/null", "r");
        if (p) {
            char b[160];
            while (fgets(b, sizeof(b), p)) {
                char *x = strstr(b, "size:");
                if (x && sscanf(x + 5, "%dx%d", &displayInfo.width, &displayInfo.height) == 2) break;
            }
            pclose(p);
        }
    }
    if (displayInfo.width <= 0 || displayInfo.height <= 0) { displayInfo.width = 1080; displayInfo.height = 2400; }
    __android_log_print(ANDROID_LOG_INFO, "TYC", "display %dx%d", displayInfo.width, displayInfo.height);
    if (displayInfo.width <= 0 || displayInfo.height <= 0) return nullptr;
    abs_ScreenX = displayInfo.width;
    abs_ScreenY = displayInfo.height;

    constexpr int pw = 964, ph = 796;
    native_window_screen_x = pw;
    native_window_screen_y = ph;
    __android_log_print(ANDROID_LOG_INFO, "TYC", "creating window");
    window = android::ANativeWindowCreator::Create("TycoOn Overlay", pw, ph, true);
    __android_log_print(ANDROID_LOG_INFO, "TYC", "window=%p", (void*)window);
    if (!window) { __android_log_print(ANDROID_LOG_INFO, "TYC", "no window"); return nullptr; }
    if (!graphics->Init_Render(window, pw, ph)) { __android_log_print(ANDROID_LOG_INFO, "TYC", "render init fail"); return nullptr; }
    __android_log_print(ANDROID_LOG_INFO, "TYC", "window ok");
    extern bool g_touch_ok;
    if (!Touch::Init({(float)abs_ScreenX, (float)abs_ScreenY}, true)) {
        g_touch_ok = false;
        __android_log_print(ANDROID_LOG_INFO, "TYC", "touch init fail (continuing)");
    }
    else __android_log_print(ANDROID_LOG_INFO, "TYC", "touch ok");
    init_My_drawdata();

    bool running = true;
    while (running && !g_stop) {
        auto frame_start = std::chrono::steady_clock::now();
        drawBegin();
        graphics->NewFrame(false);
        Layout_tick_UI(&running);
        graphics->EndFrame();
        auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - frame_start).count();
        if (spent < 33) usleep((useconds_t)((33 - spent) * 1000));
    }
    Touch::Close();
    graphics->Shutdown();
    android::ANativeWindowCreator::Destroy(window);
    return nullptr;
}

__attribute__((constructor, visibility("default"))) static void Entry() {
    __android_log_print(ANDROID_LOG_INFO, "TYC", "loaded in pid %d", getpid());
    pthread_t t;
    pthread_create(&t, nullptr, Run, nullptr);
}
