/* sitcore - reloadable sit/pose logic for sitmod (loaded by version.dll with "load sitcore.dll", commands via "x ...").
   2026-12-16 step: find the real Naoe, her animation component, the pose service, and the pose data - all from normal play. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
static char DIR[MAX_PATH];
typedef uint64_t u64;
static FILE *lg;
static void L(const char *f, ...) {
    if (!lg) { char p[MAX_PATH]; snprintf(p, sizeof p, "%ssitmod.log", DIR); lg = fopen(p, "a"); }
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(lg, "%02d:%02d:%02d.%03d core: ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, f); vfprintf(lg, f, a); va_end(a); fputc('\n', lg); fflush(lg);
}
static int ok(u64 a, size_t n) {
    MEMORY_BASIC_INFORMATION m;
    if (a < 0x10000 || !VirtualQuery((void *)a, &m, sizeof m)) return 0;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !(m.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY))) return 0;
    return a + n <= (u64)m.BaseAddress + m.RegionSize;
}
static u64 rq(u64 a) { return ok(a, 8) ? *(u64 *)a : 0; }
/* Anvil handle: {u64 ptr; i32 flags}; valid when flags sign bit set */
static u64 deref_handle(u64 h) { if (!ok(h, 12)) return 0; int32_t f = *(int32_t *)(h + 8); return f < 0 ? *(u64 *)h : 0; }

typedef u64 (*f2)(u64, u64);
typedef u64 (*f3)(u64, u64, u64);
#define G_REGISTRY 0x14b71c318ULL
#define FN_LOOKUP 0x146077270ULL      /* registry lookup(reg, typekey) */
#define KEY_POSESVC 0x14ac9fac0ULL
#define FN_GETCOMP 0x145767a40ULL     /* entity -> component of type */
#define KEY_ANIMCOMP 0x14b5024b8ULL

static u64 mgr, ctrl, world, player, comp;
static void info(void) {
    u64 reg = rq(G_REGISTRY);
    mgr = reg ? ((f2)FN_LOOKUP)(reg, KEY_POSESVC) : 0; ctrl = mgr ? mgr + 0x80 : 0;
    world = deref_handle(rq(reg + 0x18));
    player = world ? rq(world + 0x14a0) : 0;
    comp = player ? ((f2)FN_GETCOMP)(player, KEY_ANIMCOMP) : 0;
    L("registry %llx  pose service %llx  ctrl %llx  world %llx  player %llx (vtbl %llx)  anim comp %llx (vtbl %llx)",
      reg, mgr, ctrl, world, player, rq(player), comp, rq(comp));
    if (mgr) L("svc +2c0 %llx +2d0 %llx +598(ctrl+518) %llx +708 %llx +740 %x", rq(mgr + 0x2c0), rq(mgr + 0x2d0), rq(mgr + 0x598), rq(mgr + 0x708), (unsigned)(rq(mgr + 0x740) & 0xff));
}
/* scan committed read/write memory for objects whose first qword == vtbl; print up to max with n qwords each */
static void scan(u64 vtbl, int max, int n) {
    MEMORY_BASIC_INFORMATION m; u64 a = 0x10000; int found = 0;
    while (VirtualQuery((void *)a, &m, sizeof m) && a < 0x7ff000000000ULL) {
        u64 b = (u64)m.BaseAddress, e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && (m.Protect & (PAGE_READWRITE)) && !(m.Protect & PAGE_GUARD) && m.RegionSize < (1ULL << 31)) {
            for (u64 p = b; p + 8 <= e; p += 8) if (*(u64 *)p == vtbl) {
                char line[600]; int k = snprintf(line, sizeof line, "%llx:", p);
                for (int i = 0; i < n && p + i * 8 + 8 <= e; i++) k += snprintf(line + k, sizeof line - k, " %llx", ((u64 *)p)[i]);
                L("%s", line);
                if (++found >= max) { L("scan: stopped at %d", max); return; }
            }
        }
        a = e;
    }
    L("scan %llx: %d found", vtbl, found);
}
typedef u64 (*f1)(u64);
static void comps(u64 ent) {
    if (!ok(ent, 0x150)) { L("comps: bad entity"); return; }
    u64 arr = *(u64 *)(ent + 0x13c); unsigned n = *(uint32_t *)(ent + 0x144) & 0x3fff;
    L("entity %llx: %u components at %llx", ent, n, arr);
    for (unsigned i = 0; i < n && ok(arr + i * 8, 8); i++) {
        u64 c = *(u64 *)(arr + i * 8), v = rq(c), ti = (v && ok(v + 0x30, 8)) ? ((f1)rq(v + 0x30))(c) : 0;
        L("  [%2u] %llx vtbl %llx type %llx id %x-%x", i, c, v, ti, ti ? *(uint16_t *)(ti + 0x4c) : 0, ti ? *(uint16_t *)(ti + 0x4e) : 0);
    }
    u64 want = KEY_ANIMCOMP; L("wanted type key %llx id %x-%x", want, ok(want, 0x50) ? *(uint16_t *)(want + 0x4c) : 0, ok(want, 0x50) ? *(uint16_t *)(want + 0x4e) : 0);
}
/* Animations live in the engine's handle table as {asset id, object pointer, flags}; the asset id is the same on every machine.
   Find the entry for an animation and return the address of its object-pointer field (what the pose function wants).
   Reads with ReadProcessMemory so memory freed mid-search cannot crash the game. */
#define VT_ANIM 0x148e5f6b8ULL
static int handle_ok(u64 h, u64 id) {
    u64 e[3]; SIZE_T g = 0, g2 = 0; u64 vt = 0;
    if (h < 0x10008 || !ReadProcessMemory(GetCurrentProcess(), (void *)(h - 8), e, 24, &g) || g != 24) return 0;
    if (e[0] != id || !(e[2] & 0x80000000ULL) || e[1] < 0x10000) return 0;
    return ReadProcessMemory(GetCurrentProcess(), (void *)e[1], &vt, 8, &g2) && g2 == 8 && vt == VT_ANIM;
}
static u64 find_handle(u64 id) {
    static unsigned char buf[1 << 16];
    MEMORY_BASIC_INFORMATION m; u64 a = 0x10000; HANDLE me = GetCurrentProcess();
    while (VirtualQuery((void *)a, &m, sizeof m) && a < 0x7ff000000000ULL) {
        u64 b = (u64)m.BaseAddress, e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && (m.Protect & PAGE_READWRITE) && !(m.Protect & PAGE_GUARD) && m.RegionSize < (1ULL << 31))
            for (u64 c = b; c < e; c += sizeof buf - 0x40) {
                SIZE_T want = (SIZE_T)((e - c) < sizeof buf ? (e - c) : sizeof buf), got = 0;
                if (!ReadProcessMemory(me, (void *)c, buf, want, &got) || got < 24) continue;
                for (SIZE_T o = 0; o + 24 <= got; o += 8)
                    if (*(u64 *)(buf + o) == id && handle_ok(c + o + 8, id)) return c + o + 8;
            }
        a = e;
    }
    return 0;
}
static void poses(void) {
    MEMORY_BASIC_INFORMATION m; u64 a = 0x10000; int n = 0;
    while (VirtualQuery((void *)a, &m, sizeof m) && a < 0x7ff000000000ULL) {
        u64 b = (u64)m.BaseAddress, e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && (m.Protect & PAGE_READWRITE) && !(m.Protect & PAGE_GUARD) && m.RegionSize < (1ULL << 31))
            for (u64 p = b; p + 0x38 <= e; p += 8) if (*(u64 *)p == 0x148e8b598ULL && (*(u64 *)(p + 8) >> 28) == 4) {
                u64 h = *(u64 *)(p + 0x30), o = deref_handle(h);
                L("pose data %llx id %llx anim handle %llx -> %llx vtbl %llx flags70 %x", p, *(u64 *)(p + 8), h, o, rq(o), o && ok(o + 0x70, 4) ? *(uint32_t *)(o + 0x70) : 0);
                n++;
            }
        a = e;
    }
    L("poses: %d", n);
}
/* ---- run code inside the game's own frame update (pose service vtable slot 23), on a game thread ---- */
#define SVC_VTBL 0x148be7610ULL
#define SVC_UPDATE_SLOT 23
typedef u64 (*f6)(u64, u64, u64, u64, u64, u64);
static u64 orig_update; static volatile LONG pending; static u64 pfn, pa[4], presult; static volatile LONG done;
/* sit state machine, advanced only on the game thread (inside the pose service update) */
#define FN_START 0x142a31950ULL   /* pose service: start the posable copy at the player's position */
#define FN_POSE  0x142a30320ULL   /* pose service: set pose (mgr, &posedata+0x30, 0) */
#define FN_STOP  0x142a31c10ULL   /* pose service: stop, bring the real player back */
enum { S_IDLE, S_STARTING, S_SITTING };
/* photo mode tells every registered service "on" (vtable slot 27) and "off" (slot 28, in reverse), then broadcasts it.
   We do the per-service part only - the broadcast is what opens photo mode's menu. */
static unsigned part_mask = 0x22;   /* which of the registered services to switch (bit i = service i); the pose service is always included */
static void participants(int on) {
    u64 reg = rq(G_REGISTRY), list = rq(reg + 0x20); unsigned n = ((*(uint32_t *)(reg + 0x28)) << 3 & 0x1fff8) / 8;
    for (unsigned k = 0; k < n; k++) {
        unsigned i = on ? k : n - 1 - k; u64 p = rq(list + i * 8), v = rq(p);
        if (!v) continue;
        if (v != SVC_VTBL && !((part_mask >> i) & 1)) continue;
        ((f6)rq(v + (on ? 27 : 28) * 8))(p, 0, 0, 0, 0, 0);
    }
}
static volatile LONG want_sit = -1, want_stand;   /* set by the input thread */
static int state = S_IDLE, start_frames, sit_frames, cooldown;
enum { P_KNEEL, P_MEDITATE, P_COUNT };
static const u64 pose_id[P_COUNT] = { 0x231caffa03fULL /* photo mode "Knee Down" */, 0x1fdf4e17e4eULL /* Meditate_Loop_01 */ };
static const char *pose_name[P_COUNT] = { "kneel", "meditate" };
static u64 pose_h[P_COUNT];        /* handle addresses, found by the input thread */
static u64 pose_slot; static int cur;   /* pose_slot holds the handle given to the pose function */
static void sit_step(u64 m) {
    if (state == S_SITTING) sit_frames++;
    if (state == S_IDLE && cooldown > 0) cooldown--;
    /* stand only once she has been sitting a moment (stopping a half-built copy crashed the game) */
    if (want_stand && state == S_SITTING && sit_frames > 45) { participants(0);
        /* the service caches which player link it registered (+0x788) but Stop only clears the registration (+0x778);
           clear the cache too, or the next start skips re-registering and runs with a null link (second stand-up crash) */
        if (ok(m + 0x788, 8)) *(u64 *)(m + 0x788) = 0;
        state = S_IDLE; cooldown = 120; L("stand up after %d frames", sit_frames); want_stand = 0; }
    else if (want_stand && state == S_IDLE) want_stand = 0;
    LONG w = InterlockedExchange(&want_sit, -1);
    /* start only when the previous copy is fully gone (no copy handle, no pose setup) and the cooldown is over */
    if (w >= 0 && w < P_COUNT && state == S_IDLE && pose_h[w] && cooldown == 0 && !rq(m + 0x708) && !deref_handle(rq(m + 0x2c0))) { cur = (int)w; pose_slot = pose_h[w]; participants(1); state = S_STARTING; start_frames = 0; L("%s: copy starting", pose_name[cur]); }
    if (state == S_STARTING) {
        /* wait until the copy exists (handle at +0x2c0 resolves), its pose setup is built (+0x708), and 60 more frames have passed */
        start_frames++;
        if (rq(m + 0x708) && deref_handle(rq(m + 0x2c0)) && start_frames > 60) { ((f6)FN_POSE)(m, (u64)&pose_slot, 0, 0, 0, 0); state = S_SITTING; sit_frames = 0; L("%s: pose applied after %d frames", pose_name[cur], start_frames); }
        /* never shut down a half-built copy (that crashed the game on the Deck); keep waiting - it finishes, then she can stand */
        else if (start_frames == 600) L("sit: copy is slow to build (10 s) - still waiting");
    }
}
static u64 upd_hook(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    if (InterlockedCompareExchange(&pending, 0, 1) == 1) {
        presult = ((f6)pfn)(pa[0], pa[1], pa[2], pa[3], 0, 0);
        InterlockedExchange(&done, 1);
    }
    sit_step(a);
    return ((f6)orig_update)(a, b, c, d, e, f);
}
/* crash logger: record access violations (first 12) with where they happened */
static PVOID veh; static volatile LONG veh_n;
static volatile LONG guard_n;
static LONG CALLBACK on_exc(EXCEPTION_POINTERS *e) {
    /* The game function at 0x1404a87f0 gets called with a null object right after the copy goes away (that was the stand-up crash).
       It faults on its first read (0x1404a880a) before doing anything, so undo its prologue and return 0 to the caller. */
    if (e->ExceptionRecord->ExceptionCode == 0xC0000005 && e->ContextRecord->Rip == 0x1404a880aULL && e->ContextRecord->Rcx == 0) {
        CONTEXT *c = e->ContextRecord; u64 *sp = (u64 *)c->Rsp;
        memcpy(&c->Xmm6, (void *)(c->Rsp + 0x20), 16); memcpy(&c->Xmm7, (void *)(c->Rsp + 0x30), 16);
        sp = (u64 *)(c->Rsp + 0x40);
        c->Rbx = sp[0]; c->Rdi = sp[1]; c->Rsi = sp[2]; c->R14 = sp[3]; c->R15 = sp[4]; c->Rip = sp[5];
        c->Rsp = (u64)(sp + 6); c->Rax = 0;
        if (InterlockedIncrement(&guard_n) <= 5) L("guard: skipped null-object call (#%ld), back to %llx", guard_n, c->Rip);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (e->ExceptionRecord->ExceptionCode == 0xC0000005 && InterlockedIncrement(&veh_n) <= 12) {
        CONTEXT *c = e->ContextRecord;
        L("CRASH? access violation at rip %llx (%s addr %llx) rcx %llx rdx %llx r8 %llx rax %llx rsp %llx state %d",
          c->Rip, e->ExceptionRecord->ExceptionInformation[0] ? "write" : "read", e->ExceptionRecord->ExceptionInformation[1], c->Rcx, c->Rdx, c->R8, c->Rax, c->Rsp, state);
        u64 *sp = (u64 *)c->Rsp; char line[400]; int k = 0;
        for (int i = 0; i < 64 && k < 360; i++) if (ok((u64)(sp + i), 8) && sp[i] >= 0x140001000ULL && sp[i] < 0x14c000000ULL) k += snprintf(line + k, sizeof line - k, " %llx", sp[i]);
        L("  stack code addrs:%s", line);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void hook(int on) {
    if (on && !veh) veh = AddVectoredExceptionHandler(1, on_exc);
    if (!on && veh) { RemoveVectoredExceptionHandler(veh); veh = NULL; }
    u64 *slot = (u64 *)(SVC_VTBL + SVC_UPDATE_SLOT * 8); DWORD old;
    if (on && orig_update) { L("hook: already on"); return; }
    if (!on && !orig_update) { L("hook: already off"); return; }
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) { L("hook: VirtualProtect failed %lu", GetLastError()); return; }
    if (on) { orig_update = *slot; *slot = (u64)upd_hook; } else { *slot = orig_update; orig_update = 0; }
    VirtualProtect(slot, 8, old, &old);
    L("hook %s: slot %p now %llx (orig %llx)", on ? "on" : "off", slot, *slot, orig_update);
}
static void gamecall(u64 fn, u64 a, u64 b, u64 c, u64 d) {
    if (!orig_update) { L("gc: hook is off"); return; }
    pfn = fn; pa[0] = a; pa[1] = b; pa[2] = c; pa[3] = d; done = 0; InterlockedExchange(&pending, 1);
    for (int i = 0; i < 200 && !done; i++) Sleep(10);
    if (done) L("gc %llx(%llx,%llx,%llx,%llx) on game thread -> %llx", fn, a, b, c, d, presult); else L("gc: not run within 2 s (is the update ticking?)");
}
static void request(int p, const char *why);
__declspec(dllexport) void core_cmd(const char *s) {
    char op[16] = {0}; unsigned long long a = 0, b = 0, c = 0, d = 0, e = 0;
    sscanf(s, "%15s %llx %llx %llx %llx %llx", op, &a, &b, &c, &d, &e);
    if (!strcmp(op, "info")) info();
    else if (!strcmp(op, "comps")) comps(a ? a : player);
    else if (!strcmp(op, "poses")) poses();
    else if (!strcmp(op, "hook")) hook(1);
    else if (!strcmp(op, "plist")) {
        u64 reg = rq(G_REGISTRY), list = rq(reg + 0x20); unsigned n = ((*(uint32_t *)(reg + 0x28)) << 3 & 0x1fff8) / 8;
        for (unsigned i = 0; i < n; i++) { u64 p = rq(list + i * 8); L("service %u: %llx vtbl %llx +68=%02x +69=%02x", i, p, rq(p), (unsigned)(rq(p + 0x68) & 0xff), (unsigned)((rq(p + 0x68) >> 8) & 0xff)); }
    }
    else if (!strcmp(op, "mask")) { part_mask = (unsigned)a; L("participant mask = %x", part_mask); }
    else if (!strcmp(op, "sit")) request(a < P_COUNT ? (int)a : 0, "cmd");
    else if (!strcmp(op, "stand")) { want_stand = 1; L("cmd: stand"); }
    else if (!strcmp(op, "state")) L("state %d start_frames %d sit_frames %d pose %d handles %llx %llx", state, start_frames, sit_frames, cur, pose_h[0], pose_h[1]);
    else if (!strcmp(op, "unhook")) hook(0);
    else if (!strcmp(op, "gc")) gamecall(a, b, c, d, e);
    else if (!strcmp(op, "scan")) scan(a, b ? (int)b : 40, c ? (int)c : 10);
    else L("unknown: %s", s);
}
/* ---- controller: L1 + triangle = kneel; while sitting, stick or any face button = stand ----
   Keyboard test keys: F6 = kneel, F7 = stand. */
typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } XS;
typedef DWORD (WINAPI *XGS)(DWORD, XS *);
static XGS xget; static WORD prev_buttons; static int prev_f6, prev_f8, ticks;
#define B_LB 0x0100
#define B_A 0x1000
#define B_B 0x2000
#define B_X 0x4000
#define B_Y 0x8000
static void request(int p, const char *why) {
    if (state != S_IDLE) return;
    u64 reg = rq(G_REGISTRY), w = reg ? deref_handle(rq(reg + 0x18)) : 0;
    if (!w || !rq(w + 0x14a0)) { L("%s (%s): not in the world yet", pose_name[p], why); return; }
    if (!handle_ok(pose_h[p], pose_id[p])) { pose_h[p] = find_handle(pose_id[p]); L("%s animation %s (%llx)", pose_name[p], pose_h[p] ? "found" : "is not loaded here", pose_h[p]); }
    if (pose_h[p]) { want_sit = p; L("input: %s (%s)", pose_name[p], why); }
}
__declspec(dllexport) void core_init(const char *dir) { strncpy(DIR, dir, MAX_PATH - 1); L("sit core ready - v1: L1+Y kneels, move or press a button to stand"); hook(1); }
__declspec(dllexport) void core_tick(void) {
    if (!xget) { HMODULE x = LoadLibraryA("xinput1_4.dll"); if (x) xget = (XGS)GetProcAddress(x, "XInputGetState"); }
    XS st = {0}; WORD btn = 0; int moved = 0;
    if (xget && xget(0, &st) == 0) {
        btn = st.buttons;
        moved = st.lx > 12000 || st.lx < -12000 || st.ly > 12000 || st.ly < -12000;
    }
    WORD pressed = btn & ~prev_buttons; prev_buttons = btn;
    int f6 = (GetAsyncKeyState(VK_F6) & 0x8000) != 0, f8 = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    if ((btn & B_LB) && (pressed & B_Y)) request(P_KNEEL, "L1+Y");
    else if (f6 && !prev_f6) request(P_KNEEL, "F6");
    if (state != S_IDLE && (moved || (!(btn & B_LB) && (pressed & (B_A | B_B | B_X | B_Y))) || (f8 && !prev_f8))) want_stand = 1;
    prev_f6 = f6; prev_f8 = f8;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) { (void)h; (void)r; if (why == DLL_PROCESS_DETACH) { if (orig_update) hook(0); if (lg) { fclose(lg); lg = NULL; } } return TRUE; }
