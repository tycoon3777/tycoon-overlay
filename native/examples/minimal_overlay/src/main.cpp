#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <elf.h>
#include <string>
#include <vector>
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


static unsigned long lib_base(int pid, const char *name, std::string &path) {
    char mp[64];
    std::snprintf(mp, sizeof(mp), "/proc/%d/maps", pid);
    FILE *f = fopen(mp, "r");
    if (!f) return 0;
    char line[1024];
    unsigned long best = 0;
    while (fgets(line, sizeof(line), f)) {
        if (!strstr(line, name)) continue;
        unsigned long a = 0, off = 0;
        char perms[8] = {0}, dev[16] = {0}, nm[512] = {0};
        unsigned long ino = 0;
        if (sscanf(line, "%lx-%*lx %7s %lx %15s %lu %511s", &a, perms, &off, dev, &ino, nm) < 5) continue;
        if (off != 0) continue;
        best = a;
        path = nm;
        break;
    }
    fclose(f);
    return best;
}

static unsigned long dynsym(const char *libpath, unsigned long base, const char *name) {
    FILE *f = fopen(libpath, "rb");
    if (!f) return 0;
    Elf64_Ehdr eh{};
    if (fread(&eh, sizeof(eh), 1, f) != 1 || memcmp(eh.e_ident, ELFMAG, 4) != 0) { fclose(f); return 0; }
    std::vector<Elf64_Shdr> sh(eh.e_shnum);
    fseek(f, eh.e_shoff, SEEK_SET);
    if (fread(sh.data(), sizeof(Elf64_Shdr), eh.e_shnum, f) != eh.e_shnum) { fclose(f); return 0; }
    unsigned long out = 0;
    for (auto &sec : sh) {
        if (sec.sh_type != SHT_DYNSYM || sec.sh_link >= sh.size()) continue;
        std::vector<char> str(sh[sec.sh_link].sh_size);
        fseek(f, sh[sec.sh_link].sh_offset, SEEK_SET);
        if (fread(str.data(), 1, str.size(), f) != str.size()) continue;
        size_t n = sec.sh_size / sizeof(Elf64_Sym);
        std::vector<Elf64_Sym> sy(n);
        fseek(f, sec.sh_offset, SEEK_SET);
        if (fread(sy.data(), sizeof(Elf64_Sym), n, f) != n) continue;
        for (auto &s : sy)
            if (s.st_name < str.size() && !std::strcmp(str.data() + s.st_name, name)) { out = base + s.st_value; break; }
        if (out) break;
    }
    fclose(f);
    return out;
}

static bool mem_write(int fd, unsigned long addr, const void *buf, size_t len) {
    return pwrite(fd, buf, len, addr) == (ssize_t)len;
}

static int Inject(const char *sopath) {
    const int pid = game_pid();
    if (pid <= 0) { printf("PID none\n"); return 20; }
    std::string dlpath;
    unsigned long dlbase = lib_base(pid, "libdl.so", dlpath);
    if (!dlbase) { printf("libdl not found\n"); return 21; }
    unsigned long dlopen_addr = dynsym(dlpath.c_str(), dlbase, "dlopen");
    std::string rspath;
    unsigned long lr_target = lib_base(pid, "libRS.so", rspath);
    printf("lr target 0x%lx\n", lr_target);
    printf("dlopen @ 0x%lx\n", dlopen_addr);
    if (!dlopen_addr) return 22;

    {
        FILE *wp = popen("wm size 2>/dev/null", "r");
        int w = 0, h = 0;
        if (wp) {
            char b[200];
            while (fgets(b, sizeof(b), wp))
                if (sscanf(b, "Physical size: %dx%d", &w, &h) == 2) break;
            pclose(wp);
        }
        if (w > 0 && h > 0) {
            FILE *g = fopen("/data/adb/modules/tycoon_streamer/geom.txt", "w");
            if (g) { fprintf(g, "%dx%d", w, h); fclose(g); chmod("/data/adb/modules/tycoon_streamer/geom.txt", 0644); }
            char cmd[96];
            snprintf(cmd, sizeof(cmd), "setprop tyc.geom %dx%d", w, h);
            system(cmd);
            system("setprop tyc.always 1");
            printf("geom %dx%d\n", w, h);
        }
    }

    system("chmod 666 /dev/input/event* 2>/dev/null; chcon u:object_r:apk_data_file:s0 /dev/input/event* 2>/dev/null");

    if (ptrace(PTRACE_ATTACH, pid, nullptr, nullptr)) { printf("attach fail\n"); return 23; }
    int st = 0;
    waitpid(pid, &st, 0);

    struct user_pt_regs regs{};
    iovec iov{&regs, sizeof(regs)};
    if (ptrace(PTRACE_GETREGSET, pid, (void *)NT_PRSTATUS, &iov)) { printf("getregs fail\n"); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return 24; }
    struct user_pt_regs saved = regs;

    char mp[64];
    std::snprintf(mp, sizeof(mp), "/proc/%d/mem", pid);
    int fd = open(mp, O_RDWR);
    if (fd < 0) { printf("mem open fail\n"); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return 25; }

    unsigned long sp = (regs.sp - 0x2000) & ~0xFUL;
    std::string path(sopath);
    if (!mem_write(fd, sp, path.c_str(), path.size() + 1)) { printf("write fail\n"); close(fd); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return 26; }

    regs.regs[0] = sp;
    regs.regs[1] = 2;
    regs.pc = dlopen_addr;
    regs.regs[30] = lr_target;
    iov = {&regs, sizeof(regs)};
    ptrace(PTRACE_SETREGSET, pid, (void *)NT_PRSTATUS, &iov);
    ptrace(PTRACE_CONT, pid, nullptr, nullptr);
    waitpid(pid, &st, 0);

    iov = {&regs, sizeof(regs)};
    ptrace(PTRACE_GETREGSET, pid, (void *)NT_PRSTATUS, &iov);
    unsigned long handle = regs.regs[0];
    printf("dlopen -> 0x%lx (sig %d)\n", handle, WIFSTOPPED(st) ? WSTOPSIG(st) : -1);

    iov = {&saved, sizeof(saved)};
    ptrace(PTRACE_SETREGSET, pid, (void *)NT_PRSTATUS, &iov);
    close(fd);
    ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
    printf(handle ? "INJECT OK\n" : "INJECT FAIL\n");
    return handle ? 0 : 27;
}

int main(int argc, char **argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--probe")) return Probe();
    if (argc > 2 && !std::strcmp(argv[1], "--inject")) return Inject(argv[2]);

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
