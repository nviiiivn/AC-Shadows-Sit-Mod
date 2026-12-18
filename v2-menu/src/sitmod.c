/* sitmod - Assassin's Creed Shadows: let Naoe sit / meditate / lie down in normal play (her design: L1 menu, L1+tri/circle/X).
   Loads as version.dll next to ACShadows.exe (Proton: WINEDLLOVERRIDES="version=n,b"); every real version.dll call is passed through.
   Stage 1 (2026-12-16): in-game test harness + loader for sitcore.dll (core_cmd/core_tick, reloadable with "load sitcore.dll") - a worker thread runs commands from sitmod-cmd.txt and logs to sitmod.log,
   so the pose code can be called from inside the game on a normal thread instead of through a debugger. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>

static char DIRBUF[MAX_PATH];
#define DIR DIRBUF
static HMODULE real;
static FILE *lg;
static void L(const char *f, ...) {
    if (!lg) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(lg, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, f); vfprintf(lg, f, a); va_end(a); fputc('\n', lg); fflush(lg);
}

/* ---- pass-through for the real version.dll ---- */
typedef uint64_t (*fwd8)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static FARPROC getreal(const char *n) {
    if (!real) { char p[MAX_PATH]; GetSystemDirectoryA(p, MAX_PATH); strcat(p, "\\version.dll"); real = LoadLibraryA(p); }
    return real ? GetProcAddress(real, n) : NULL;
}
#define FWD(name) uint64_t fwd_##name(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h) { \
    static FARPROC fp; if (!fp) fp = getreal(#name); return fp ? ((fwd8)fp)(a, b, c, d, e, f, g, h) : 0; }
FWD(GetFileVersionInfoA) FWD(GetFileVersionInfoByHandle) FWD(GetFileVersionInfoExA) FWD(GetFileVersionInfoExW)
FWD(GetFileVersionInfoSizeA) FWD(GetFileVersionInfoSizeExA) FWD(GetFileVersionInfoSizeExW) FWD(GetFileVersionInfoSizeW)
FWD(GetFileVersionInfoW) FWD(VerFindFileA) FWD(VerFindFileW) FWD(VerInstallFileA) FWD(VerInstallFileW)
FWD(VerLanguageNameA) FWD(VerLanguageNameW) FWD(VerQueryValueA) FWD(VerQueryValueW)

/* ---- safe memory access ---- */
static int readable(uint64_t a, size_t n) {
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery((void *)a, &m, sizeof m)) return 0;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return a + n <= (uint64_t)m.BaseAddress + m.RegionSize;
}

/* ---- controller ---- */
typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } XS;
typedef DWORD (WINAPI *XGS)(DWORD, XS *);
static XGS xget;

/* ---- test commands: one per line in sitmod-cmd.txt
   r ADDR N          log N qwords at ADDR
   w ADDR VAL        write qword      wb ADDR VAL   write byte
   c FN A B C D      call FN(A,B,C,D) (Windows x64) and log the result
   a N               allocate N bytes (read/write) and log the address
   cp DST SRC N      copy N bytes
   pad               log controller buttons */
typedef uint64_t (*fn6)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*corecmd_t)(const char *);
typedef void (*coretick_t)(void);
typedef void (*coreinit_t)(const char *);
static HMODULE core; static corecmd_t corecmd; static coretick_t coretick; static int coren;
static void run(char *s) {
    char op[8] = {0}; uint64_t x[7] = {0};
    int n = sscanf(s, "%7s %llx %llx %llx %llx %llx %llx %llx", op, (unsigned long long *)&x[0], (unsigned long long *)&x[1],
                   (unsigned long long *)&x[2], (unsigned long long *)&x[3], (unsigned long long *)&x[4], (unsigned long long *)&x[5], (unsigned long long *)&x[6]);
    if (!strcmp(op, "load")) {
        char name[128] = {0}, src[MAX_PATH], dst[MAX_PATH]; sscanf(s, "%*s %127s", name);
        if (core) { corecmd = NULL; coretick = NULL; FreeLibrary(core); core = NULL; }
        snprintf(src, sizeof src, "%s%s", DIR, name); snprintf(dst, sizeof dst, "%sloaded-%d-%s", DIR, ++coren, name);
        CopyFileA(src, dst, FALSE); core = LoadLibraryA(dst);
        if (core) { corecmd = (corecmd_t)GetProcAddress(core, "core_cmd"); coretick = (coretick_t)GetProcAddress(core, "core_tick"); coreinit_t ci = (coreinit_t)GetProcAddress(core, "core_init"); if (ci) ci(DIR); }
        L("load %s -> %p (cmd %p tick %p)", dst, core, corecmd, coretick); return;
    }
    if (!strcmp(op, "x")) { if (corecmd) corecmd(s + 2); else L("x: no core loaded"); return; }
    if (n < 1) return;
    if (!strcmp(op, "r")) {
        uint64_t k = x[1] ? x[1] : 1;
        if (!readable(x[0], k * 8)) { L("r %llx: not readable", x[0]); return; }
        for (uint64_t i = 0; i < k; i += 2) L("%llx: %016llx %016llx", x[0] + i * 8, ((uint64_t *)x[0])[i], i + 1 < k ? ((uint64_t *)x[0])[i + 1] : 0);
    } else if (!strcmp(op, "w")) {
        if (!readable(x[0], 8)) { L("w %llx: not readable", x[0]); return; }
        *(uint64_t *)x[0] = x[1]; L("w %llx = %llx", x[0], x[1]);
    } else if (!strcmp(op, "wb")) {
        if (!readable(x[0], 1)) { L("wb %llx: not readable", x[0]); return; }
        *(uint8_t *)x[0] = (uint8_t)x[1]; L("wb %llx = %llx", x[0], x[1]);
    } else if (!strcmp(op, "c")) {
        L("call %llx(%llx, %llx, %llx, %llx, %llx, %llx) ...", x[0], x[1], x[2], x[3], x[4], x[5], x[6]);
        uint64_t r = ((fn6)x[0])(x[1], x[2], x[3], x[4], x[5], x[6]); L("  -> %llx", r);
    } else if (!strcmp(op, "a")) {
        void *p = VirtualAlloc(NULL, x[0] ? x[0] : 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); L("alloc %llx -> %p", x[0], p);
    } else if (!strcmp(op, "cp")) {
        if (!readable(x[1], x[2]) || !readable(x[0], x[2])) { L("cp: not readable"); return; }
        memcpy((void *)x[0], (void *)x[1], x[2]); L("cp %llx <- %llx (%llx bytes)", x[0], x[1], x[2]);
    } else if (!strcmp(op, "pad")) {
        XS st = {0}; DWORD e = xget ? xget(0, &st) : 9999; L("pad err=%lu buttons=%04x lt=%u rt=%u", e, st.buttons, st.lt, st.rt);
    } else L("unknown command: %s", s);
}

static DWORD WINAPI worker(LPVOID u) {
    (void)u;
    { char p[MAX_PATH]; snprintf(p, sizeof p, "%ssitmod.log", DIR); lg = fopen(p, "a"); }
    L("sitmod 1.0 loaded from %s (pid %lu)", DIR, GetCurrentProcessId());
    HMODULE xi = LoadLibraryA("xinput1_4.dll"); if (!xi) xi = LoadLibraryA("xinput9_1_0.dll");
    if (xi) xget = (XGS)GetProcAddress(xi, "XInputGetState");
    L("xinput %s", xget ? "ready" : "missing");
    Sleep(5000); run("load sitcore.dll");   /* start the sit code automatically */
    char cmdp[MAX_PATH]; snprintf(cmdp, sizeof cmdp, "%ssitmod-cmd.txt", DIR);
    for (;;) {
        Sleep(50);
        if (coretick) coretick();
        FILE *c = fopen(cmdp, "r");
        if (!c) continue;
        char line[512];
        while (fgets(line, sizeof line, c)) run(line);
        fclose(c); DeleteFileA(cmdp);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, DIRBUF, MAX_PATH); char *sl = strrchr(DIRBUF, '\\'); if (sl) sl[1] = 0;
        CreateThread(NULL, 0, worker, NULL, 0, NULL);
    }
    return TRUE;
}
