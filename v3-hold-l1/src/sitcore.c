/* sitcore (hold-L1 edition, pattern-scan build 2026-12-18): no fixed game addresses. Everything the mod needs from the game is
   found at start-up by byte pattern (sigscan.h). If anything is missing or ambiguous the mod logs "this game version is not
   supported" and stays completely off: no hooks, no calls into the game. Controls and poses are unchanged. */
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
/* ---- game addresses: found by pattern at start-up (sigscan.h), never fixed numbers ---- */
static int ss_region(u64 a, u64 *end) {
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery((void *)a, &m, sizeof m)) { *end = a + 0x1000; return 0; }
    *end = (u64)m.BaseAddress + m.RegionSize;
    return m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
           (m.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}
static int ss_copy(void *dst, u64 a, size_t n) { SIZE_T g = 0; return ReadProcessMemory(GetCurrentProcess(), (void *)a, dst, n, &g) && g == n; }
#define SS_COPY(dst, addr, n) ss_copy((dst), (addr), (n))
#define ss_log L
#include "sigscan.h"
static GS gs; static int supported;   /* supported = 1 only when every required pattern was found once and cross-checked */
#define G_REGISTRY (gs.reg)
#define FN_LOOKUP (gs.lookup)         /* registry lookup(reg, typekey) */
#define KEY_POSESVC (gs.key_posesvc)
#define FN_GETCOMP (gs.getcomp)       /* entity -> component of type (research commands only; 0 when not found) */
#define KEY_ANIMCOMP (gs.key_animcomp)

static u64 mgr, ctrl, world, player, comp;
static void info(void) {
    u64 reg = rq(G_REGISTRY);
    mgr = reg ? ((f2)FN_LOOKUP)(reg, KEY_POSESVC) : 0; ctrl = mgr ? mgr + 0x80 : 0;
    world = deref_handle(rq(reg + 0x18));
    player = world ? rq(world + 0x14a0) : 0;
    comp = (player && FN_GETCOMP && KEY_ANIMCOMP) ? ((f2)FN_GETCOMP)(player, KEY_ANIMCOMP) : 0;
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
#define VT_ANIM (gs.vt_anim)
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
    if (!gs.vt_posedata) { L("poses: not available on this game version (pose-data table not found)"); return; }
    while (VirtualQuery((void *)a, &m, sizeof m) && a < 0x7ff000000000ULL) {
        u64 b = (u64)m.BaseAddress, e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && (m.Protect & PAGE_READWRITE) && !(m.Protect & PAGE_GUARD) && m.RegionSize < (1ULL << 31))
            for (u64 p = b; p + 0x38 <= e; p += 8) if (*(u64 *)p == gs.vt_posedata && (*(u64 *)(p + 8) >> 28) == 4) {
                u64 h = *(u64 *)(p + 0x30), o = deref_handle(h);
                L("pose data %llx id %llx anim handle %llx -> %llx vtbl %llx flags70 %x", p, *(u64 *)(p + 8), h, o, rq(o), o && ok(o + 0x70, 4) ? *(uint32_t *)(o + 0x70) : 0);
                n++;
            }
        a = e;
    }
    L("poses: %d", n);
}
/* ---- run code inside the game's own frame update (pose service vtable slot 23), on a game thread ---- */
#define SVC_VTBL (gs.svc_vtbl)
#define SVC_UPDATE_SLOT 23
typedef u64 (*f6)(u64, u64, u64, u64, u64, u64);
static u64 orig_update; static volatile LONG pending; static u64 pfn, pa[4], presult; static volatile LONG done;
/* sit state machine, advanced only on the game thread (inside the pose service update) */
#define FN_POSE (gs.fn_pose)   /* pose service: set pose (mgr, &posedata+0x30, 0); start/stop go through vtable slots 27/28 */
enum { S_IDLE, S_STARTING, S_SITTING };
/* photo mode tells every registered service "on" (vtable slot 27) and "off" (slot 28, in reverse), then broadcasts it.
   We do the per-service part only - the broadcast is what opens photo mode's menu. */
/* Which registered services get switched: the pose service and its one companion (they were list entries 5 and 1 on the build
   this was made on). They are recognised by their function tables, not by position. "x mask <hex>" (research) overrides the
   companion choice by position, as before (bit i = service i; the pose service is always included). */
static unsigned part_mask = 0x22; static int mask_set;
static void participants(int on) {
    u64 reg = rq(G_REGISTRY), list = rq(reg + 0x20); unsigned n = ok(reg + 0x28, 4) ? ((*(uint32_t *)(reg + 0x28)) << 3 & 0x1fff8) / 8 : 0;
    for (unsigned k = 0; k < n; k++) {
        unsigned i = on ? k : n - 1 - k; u64 p = rq(list + i * 8), v = rq(p);
        if (!v) continue;
        if (v != SVC_VTBL && !(mask_set ? (int)((part_mask >> i) & 1) : v == gs.svc1_vtbl)) continue;
        ((f6)rq(v + (on ? 27 : 28) * 8))(p, 0, 0, 0, 0, 0);
    }
}
/* before the first start: the service list must hold exactly one pose service and exactly one companion, companion first
   (the order the mod was tested with). Anything else = a game build this was not made for -> refuse instead of guessing. */
static int svc_list_ok(void) {
    u64 reg = rq(G_REGISTRY), list = rq(reg + 0x20); unsigned n = ok(reg + 0x28, 4) ? ((*(uint32_t *)(reg + 0x28)) << 3 & 0x1fff8) / 8 : 0;
    int pose_i = -1, comp_i = -1, pose_n = 0, comp_n = 0;
    if (!list || n < 2 || n > 64) { L("service list: %u entries at %llx", n, list); return 0; }
    for (unsigned i = 0; i < n; i++) { u64 v = rq(rq(list + i * 8)); if (v == SVC_VTBL) { pose_n++; pose_i = (int)i; } if (v == gs.svc1_vtbl) { comp_n++; comp_i = (int)i; } }
    if (pose_n == 1 && comp_n == 1 && comp_i < pose_i) return 1;
    L("service list: %u entries, pose service x%d (entry %d), companion x%d (entry %d)", n, pose_n, pose_i, comp_n, comp_i);
    return 0;
}
static volatile LONG want_sit = -1, want_stand;   /* set by the input thread */
static int state = S_IDLE, start_frames, sit_frames, cooldown, pins;
enum { P_KNEEL, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_TEST, P_COUNT };
static u64 pose_id[P_COUNT] = { 0x231caffa03fULL /* Y: photo mode "Knee Down" */, 0x211afb1bcf8ULL /* up: RED_Naoe_1PP_STD_Praying_Loop_01 */,
    0x231caffa03fULL /* down: kneel */, 0x200d163c05dULL /* left: ..._SOG_CrossLegged_Idle_01 */, 0x200d163c05aULL /* right: ..._SOG_CrossLegged_Idle_02 */, 0 };
/* used when the first choice is not in memory where she is (the game only keeps nearby animations loaded) */
static const u64 pose_alt[P_COUNT] = { 0, 0x1fdf4e17e4eULL /* RED_Naoe_Meditate_Loop_01 */, 0, 0x1fdf4e17e4eULL, 0, 0 };
static const char *pose_name[P_COUNT] = { "kneel", "pray", "kneel", "cross-legged", "cross-legged 2", "test" };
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
        state = S_IDLE; cooldown = 120; L("stand up after %d frames (pool slots saved: %d)", sit_frames, pins); want_stand = 0; }
    else if (want_stand && state == S_IDLE) want_stand = 0;
    LONG w = InterlockedExchange(&want_sit, -1);
    /* start only when the previous copy is fully gone (no copy handle, no pose setup) and the cooldown is over */
    if (w >= 0 && w < P_COUNT && state == S_IDLE && pose_h[w] && !mask_set && !svc_list_ok()) { supported = 0; w = -1; L("THIS GAME VERSION IS NOT SUPPORTED: the photo-mode service list is different from the build this mod was made for. Not sitting; the mod is off until the game restarts."); }
    if (w >= 0 && w < P_COUNT && state == S_IDLE && pose_h[w] && cooldown == 0 && !rq(m + 0x708) && !deref_handle(rq(m + 0x2c0))) { cur = (int)w; pose_slot = pose_h[w]; participants(1); state = S_STARTING; start_frames = 0; L("%s: copy starting", pose_name[cur]); }
    if (w >= 0 && w < P_COUNT && state == S_SITTING && pose_h[w]) { cur = (int)w; pose_slot = pose_h[w]; ((f6)FN_POSE)(m, (u64)&pose_slot, 0, 0, 0, 0); L("switched to %s", pose_name[cur]); }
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
    /* The service takes one slot from the player's animation pool (mgr+0x778) and remembers for which player state (mgr+0x788).
       When that state changes it takes a NEW slot without giving the old one back. Photo mode never sees that (the world is
       paused); with the world running the pool slowly drains and the game crashes later. So: keep the remembered state current. */
    if (state != S_IDLE && rq(a + 0x778)) {
        u64 reg = rq(G_REGISTRY), w = reg ? deref_handle(rq(reg + 0x18)) : 0, pl = w ? rq(w + 0x14a0) : 0, cur248 = 0;
        if (pl) { unsigned idx = *(unsigned char *)(pl + 0x179); u64 comp = idx != 0xff ? rq(rq(pl + 0x13c) + idx * 8) : 0; cur248 = comp ? rq(comp + 0x248) : 0; }
        if (cur248 && rq(a + 0x788) != cur248) { *(u64 *)(a + 0x788) = cur248; pins++; }
    }
    return ((f6)orig_update)(a, b, c, d, e, f);
}
/* crash logger: record access violations (first 12) with where they happened */
static void iat_hook(int on);
static PVOID veh; static volatile LONG veh_n;
static volatile LONG guard_n;
static LONG CALLBACK on_exc(EXCEPTION_POINTERS *e) {
    /* One game function (gs.guard_fn; 0x1404a87f0 on the build this was made on) gets called with a null object right after the
       copy goes away (that was the stand-up crash). It faults on its first read (gs.guard_rip) before doing anything, so undo its
       prologue and return 0 to the caller. The pattern for it IS that exact prologue, so this unwind matches whenever it was found. */
    if (gs.guard_ok && e->ExceptionRecord->ExceptionCode == 0xC0000005 && e->ContextRecord->Rip == gs.guard_rip && e->ContextRecord->Rcx == 0) {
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
        for (int i = 0; i < 64 && k < 360; i++) if (ok((u64)(sp + i), 8) && sp[i] >= gs.base + 0x1000 && sp[i] < gs.base + gs.size) k += snprintf(line + k, sizeof line - k, " %llx", sp[i]);
        L("  stack code addrs:%s", line);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void hook(int on) {
    if (on && !supported) { L("hook: this game version is not supported - nothing is hooked"); return; }
    if (on && orig_update) { L("hook: already on"); return; }
    if (!on && !orig_update) { L("hook: already off"); return; }
    iat_hook(on);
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
/* ---- keep the pad away from the game while she is down (the real Naoe is only hidden and would still roll/jump/walk) ----
   The game reads the pad through XInputGetState and SDL_PeepEvents; both are swapped in its import table. */
typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } XS;
typedef DWORD (WINAPI *XGS)(DWORD, XS *);
typedef int (*PEEP)(void *, int, int, unsigned, unsigned);
static XGS game_xget; static PEEP game_peep; static volatile LONG lb_held; static int block_on = 1;
static int blocking(void) { return block_on && state != S_IDLE; }
static DWORD WINAPI my_xget(DWORD i, XS *st) {
    DWORD r = game_xget(i, st);
    if (r == 0 && st) {
        if (blocking()) { st->buttons &= 0x0030;   /* Start and Back still work (pause menu, map) */ st->lt = 0; st->lx = st->ly = 0; /* right stick + right trigger stay: camera */ }
        else if (block_on && (st->buttons & 0x0100)) st->buttons &= ~(0x8000 | 0x000f);   /* L1 held: Y and d-pad belong to the mod */
    }
    return r;
}
static int my_peep(void *ev, int n, int action, unsigned lo, unsigned hi) {
    int got = game_peep(ev, n, action, lo, hi);
    if (got <= 0 || action != 2 || !block_on) return got;
    unsigned char *e = (unsigned char *)ev; int keep = 0;
    for (int i = 0; i < got; i++) {
        unsigned char *p = e + i * 56; unsigned t = *(unsigned *)p; int drop = 0;
        if (t == 0x650 && blocking()) { unsigned char ax = p[16]; if (ax == 0 || ax == 1 || ax == 4) *(short *)(p + 20) = 0; }   /* left stick, left trigger -> centred */
        else if (t == 0x651) { unsigned char bt = p[16];   /* button down: A0 B1 X2 Y3 back4 guide5 start6 L3 7 R3 8 LB9 RB10 up11 down12 left13 right14 */
            if (blocking()) drop = 1;
            else if (lb_held && (bt == 3 || (bt >= 11 && bt <= 14))) drop = 1; }
        if (!drop) { if (keep != i) memcpy(e + keep * 56, p, 56); keep++; }
    }
    return keep;
}
static void iat_hook(int on) {
    unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; d++) {
        const char *dll = (const char *)(base + d->Name);
        if (_strnicmp(dll, "xinput", 6) && _stricmp(dll, "SDL2.dll")) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk), *iat = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, iat++) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            const char *fn = ((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name; u64 *slot = (u64 *)&iat->u1.Function; u64 nv = 0;
            if (!strcmp(fn, "XInputGetState")) { if (on) { game_xget = (XGS)*slot; nv = (u64)my_xget; } else nv = (u64)game_xget; }
            else if (!strcmp(fn, "SDL_PeepEvents")) { if (on) { game_peep = (PEEP)*slot; nv = (u64)my_peep; } else nv = (u64)game_peep; }
            if (!nv) continue;
            DWORD old; VirtualProtect(slot, 8, PAGE_READWRITE, &old); *slot = nv; VirtualProtect(slot, 8, old, &old);
            L("input hook %s: %s!%s", on ? "on" : "off", dll, fn);
        }
    }
}
static void request(int p, const char *why);
/* ---- start-up: find the game's functions and tables by pattern; decide supported / not supported ---- */
static void show_sigs(void) {
    for (int i = 0; i < S_COUNT; i++) L("  %-36s %s  matches %d  at %llx", ss_sigs[i].name, ss_sigs[i].required ? "required" : "optional", ss_sigs[i].count, ss_sigs[i].hit);
    L("  registry %llx  lookup %llx  pose key %llx  pose service table %llx  companion table %llx", gs.reg, gs.lookup, gs.key_posesvc, gs.svc_vtbl, gs.svc1_vtbl);
    L("  set-pose %llx  animation table %llx  guard %llx (fault %llx)  research: pose data %llx getcomp %llx anim key %llx", gs.fn_pose, gs.vt_anim, gs.guard_fn, gs.guard_rip, gs.vt_posedata, gs.getcomp, gs.key_animcomp);
    L("  supported = %d%s%s", supported, gs.why[0] ? "  reason: " : "", gs.why);
}
static void resolve_game(void) {
    char exe[MAX_PATH] = ""; WIN32_FILE_ATTRIBUTE_DATA fa; unsigned long long fsz = 0; DWORD t0 = GetTickCount();
    HMODULE mod = GetModuleHandleA(NULL);
    GetModuleFileNameA(mod, exe, sizeof exe);
    if (GetFileAttributesExA(exe, GetFileExInfoStandard, &fa)) fsz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    supported = gs_resolve(&gs, (u64)mod);
    if (supported) {
        L("game functions found by pattern in %lu ms: %s", GetTickCount() - t0,
          gs_is_reference(&gs) ? "same addresses as the game build this mod was made on" : "addresses differ from the build this mod was made on (a different game version - found by pattern, not tested by the author)");
        if (!gs.research_ok) L("note: some research-only commands (x poses / x info / x comps) are not available on this game version");
        L("game file: %s, %llu bytes, build stamp %08lx, loaded at %llx", exe, fsz, (unsigned long)gs.exe_stamp, gs.base);
    } else {
        L("THIS GAME VERSION IS NOT SUPPORTED - the sit mod stays switched off. Nothing in the game was changed or hooked.");
        L("  reason: %s", gs.why[0] ? gs.why : "unknown");
        L("  game file: %s, %llu bytes, build stamp %08lx, image size %llx, loaded at %llx (scan took %lu ms)", exe, fsz, (unsigned long)gs.exe_stamp, gs.size, gs.base, GetTickCount() - t0);
        L("  (please include these lines when reporting it)");
    }
}
__declspec(dllexport) void core_cmd(const char *s) {
    if (!supported) { if (!strncmp(s, "sigs", 4)) { show_sigs(); return; } L("ignored (%s): this game version is not supported - the mod is off", s); return; }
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
    else if (!strcmp(op, "anim")) { pose_id[P_TEST] = a; pose_h[P_TEST] = 0; request(P_TEST, "cmd"); }
    else if (!strcmp(op, "setpose")) { if (a < P_COUNT) { pose_id[a] = b; pose_h[a] = 0; L("pose %d = animation %llx", (int)a, b); } }
    else if (!strcmp(op, "block")) { block_on = (int)a; L("input blocking = %d", block_on); }
    else if (!strcmp(op, "mask")) { part_mask = (unsigned)a; mask_set = 1; L("participant mask = %x (by position; overrides picking the companion service by its table)", part_mask); }
    else if (!strcmp(op, "sigs")) show_sigs();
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
static XGS xget; static WORD prev_buttons; static int prev_f6, prev_f8;
#define B_LB 0x0100
#define B_A 0x1000
#define B_B 0x2000
#define B_X 0x4000
#define B_Y 0x8000
static void request(int p, const char *why) {
    if (state == S_STARTING || !pose_id[p]) return;
    u64 reg = rq(G_REGISTRY), w = reg ? deref_handle(rq(reg + 0x18)) : 0;
    if (!w || !rq(w + 0x14a0)) { L("%s (%s): not in the world yet", pose_name[p], why); return; }
    if (!handle_ok(pose_h[p], pose_id[p]) && !(pose_alt[p] && handle_ok(pose_h[p], pose_alt[p]))) {
        pose_h[p] = find_handle(pose_id[p]);
        if (!pose_h[p] && pose_alt[p]) { pose_h[p] = find_handle(pose_alt[p]); if (pose_h[p]) L("%s is not loaded here - using its stand-in", pose_name[p]); }
        L("%s animation %s (%llx)", pose_name[p], pose_h[p] ? "found" : "is not loaded here", pose_h[p]);
    }
    if (pose_h[p]) { want_sit = p; L("input: %s (%s)", pose_name[p], why); }
}
__declspec(dllexport) void core_init(const char *dir) {
    strncpy(DIR, dir, MAX_PATH - 1);
    resolve_game();
    if (!supported) return;   /* stay completely off: no hook, no input changes */
    L("sit core ready - hold L1: Y kneels, d-pad = other poses; release L1, then move or press a button to stand"); hook(1);
}
__declspec(dllexport) void core_tick(void) {
    if (!supported) return;
    if (!xget) { HMODULE x = LoadLibraryA("xinput1_4.dll"); if (x) xget = (XGS)GetProcAddress(x, "XInputGetState"); }
    XS st = {0}; WORD btn = 0; int moved = 0;
    if (xget && xget(0, &st) == 0) {
        btn = st.buttons;
        moved = st.lx > 12000 || st.lx < -12000 || st.ly > 12000 || st.ly < -12000;
    }
    WORD pressed = btn & ~prev_buttons; prev_buttons = btn; lb_held = (btn & B_LB) != 0;
    int f6 = (GetAsyncKeyState(VK_F6) & 0x8000) != 0, f8 = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    /* hold L1: Y = kneel, d-pad = the other poses (also switches while she is already down) */
    if (btn & B_LB) {
        if (pressed & B_Y) request(P_KNEEL, "L1+Y");
        else if (pressed & 0x0001) request(P_UP, "L1+up");
        else if (pressed & 0x0002) request(P_DOWN, "L1+down");
        else if (pressed & 0x0004) request(P_LEFT, "L1+left");
        else if (pressed & 0x0008) request(P_RIGHT, "L1+right");
    } else if (f6 && !prev_f6) request(P_KNEEL, "F6");
    /* L1 released: left stick or a face button stands her up */
    if (state != S_IDLE && ((!(btn & B_LB) && (moved || (pressed & (B_A | B_B | B_X | B_Y)))) || (f8 && !prev_f8))) want_stand = 1;
    prev_f6 = f6; prev_f8 = f8;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) { (void)h; (void)r; if (why == DLL_PROCESS_DETACH) { if (orig_update) hook(0); if (lg) { fclose(lg); lg = NULL; } } return TRUE; }
