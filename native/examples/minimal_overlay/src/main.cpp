#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include "draw.h"
#include "GraphicsManager.h"

static int game_pid() {
    FILE *p = popen("pidof com.dts.freefiremax 2>/dev/null || pidof com.dts.freefireth 2>/dev/null", "r");
    if (!p) return 0;
    char b[64] = {0};
    int ok = fgets(b, sizeof(b), p) != nullptr;
    pclose(p);
    return ok ? atoi(b) : 0;
}

static int Probe() {
    const int pid = game_pid();
    if (pid <= 0) { printf("PID none\n"); return 10; }
    printf("PID %d\n", pid);

    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE *m = fopen(path, "r");
    if (!m) { printf("maps fail\n"); return 12; }
    unsigned long base = 0;
    char line[512];
    while (fgets(line, sizeof(line), m)) {
        if (!strstr(line, "libil2cpp.so")) continue;
        unsigned long a = 0, b = 0;
        char perms[8] = {0};
        if (sscanf(line, "%lx-%lx %7s", &a, &b, perms) == 3 && strstr(perms, "r"))
            if (!base || a < base) base = a;
    }
    fclose(m);
    printf("libil2cpp base 0x%lx\n", base);
    if (!base) return 13;

    if (ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) != 0) { printf("attach fail\n"); return 14; }
    int st = 0;
    waitpid(pid, &st, 0);

    char mp[64];
    std::snprintf(mp, sizeof(mp), "/proc/%d/mem", pid);
    int fd = open(mp, O_RDONLY);
    unsigned char hdr[4] = {0};
    int rc = 0;
    if (fd < 0) { printf("mem open fail\n"); rc = 15; }
    else {
        if (pread(fd, hdr, 4, base) != 4) { printf("pread fail\n"); rc = 16; }
        else printf("ELF %02x %02x %02x %02x\n", hdr[0], hdr[1], hdr[2], hdr[3]);
        close(fd);
    }
    ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
    if (rc == 0 && !(hdr[0] == 0x7f && hdr[1] == 'E')) rc = 17;
    printf(rc == 0 ? "PROBE OK\n" : "PROBE FAIL\n");
    return rc;
}

int main(int argc, char **argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--probe")) return Probe();

    graphics = GraphicsManager::getGraphicsInterface(GraphicsManager::OPENGL);
    if (!graphics) return 2;
    displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
    if (displayInfo.width <= 0 || displayInfo.height <= 0) return 3;
    abs_ScreenX = displayInfo.width;
    abs_ScreenY = displayInfo.height;

    constexpr int producer_w = 964;
    constexpr int producer_h = 796;
    native_window_screen_x = producer_w;
    native_window_screen_y = producer_h;
    window = android::ANativeWindowCreator::Create(
        "TycoOn Overlay", producer_w, producer_h, true);
    if (!window) return 4;
    if (!graphics->Init_Render(window, producer_w, producer_h)) return 5;
    if (!Touch::Init({(float)abs_ScreenX, (float)abs_ScreenY}, true)) return 6;
    init_My_drawdata();

    bool running = true;
    while (running) {
        drawBegin();
        graphics->NewFrame(false);
        Layout_tick_UI(&running);
        graphics->EndFrame();
    }
    Touch::Close();
    graphics->Shutdown();
    android::ANativeWindowCreator::Destroy(window);
    return 0;
}
