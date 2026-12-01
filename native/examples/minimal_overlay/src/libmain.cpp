#include <pthread.h>
#include <unistd.h>
#include <cstdio>
#include "draw.h"
#include "GraphicsManager.h"

static volatile bool g_stop = false;

static void *Run(void *) {
    usleep(400000);
    graphics = GraphicsManager::getGraphicsInterface(GraphicsManager::OPENGL);
    if (!graphics) return nullptr;
    displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
    if (displayInfo.width <= 0 || displayInfo.height <= 0) return nullptr;
    abs_ScreenX = displayInfo.width;
    abs_ScreenY = displayInfo.height;

    constexpr int pw = 964, ph = 796;
    native_window_screen_x = pw;
    native_window_screen_y = ph;
    window = android::ANativeWindowCreator::Create("TycoOn Overlay", pw, ph, true);
    if (!window) return nullptr;
    if (!graphics->Init_Render(window, pw, ph)) return nullptr;
    if (!Touch::Init({(float)abs_ScreenX, (float)abs_ScreenY}, true)) return nullptr;
    init_My_drawdata();

    bool running = true;
    while (running && !g_stop) {
        drawBegin();
        graphics->NewFrame(false);
        Layout_tick_UI(&running);
        graphics->EndFrame();
    }
    Touch::Close();
    graphics->Shutdown();
    android::ANativeWindowCreator::Destroy(window);
    return nullptr;
}

__attribute__((constructor, visibility("default"))) static void Entry() {
    FILE *f = fopen("/data/local/tmp/tyc_inject.log", "a");
    if (f) { fprintf(f, "loaded in pid %d\n", getpid()); fclose(f); }
    pthread_t t;
    pthread_create(&t, nullptr, Run, nullptr);
}
