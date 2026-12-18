/* sitcore (pattern-scan build, 2026-12-18): no fixed game addresses. Everything the mod needs from the game is found at
   start-up by byte pattern (sigscan.h). If anything is missing or ambiguous the mod logs "this game version is not supported"
   and stays completely off: no hooks, no calls into the game.
   sitcore - reloadable sit/pose logic for sitmod (loaded by version.dll with "load sitcore.dll", commands via "x ...").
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
                L("pose data %llx id %llx asset %llx flags70 %x", p, *(u64 *)(p + 8), rq(h - 8), o && ok(o + 0x70, 4) ? *(uint32_t *)(o + 0x70) : 0);
                n++;
            }
        a = e;
    }
    L("poses: %d", n);
}
/* list every animation currently loaded in memory (asset id, flags, object address) into loaded-anims.txt */
static void loaded(void) {
    static unsigned char buf[1 << 16]; char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\loaded-anims.txt", DIR);
    FILE *out = fopen(path, "w"); if (!out) { L("loaded: cannot write"); return; }
    MEMORY_BASIC_INFORMATION m; u64 a = 0x10000; HANDLE me = GetCurrentProcess(); int n = 0;
    while (VirtualQuery((void *)a, &m, sizeof m) && a < 0x7ff000000000ULL) {
        u64 b = (u64)m.BaseAddress, e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && (m.Protect & PAGE_READWRITE) && !(m.Protect & PAGE_GUARD) && m.RegionSize < (1ULL << 31))
            for (u64 c = b; c < e; c += sizeof buf - 0x40) {
                SIZE_T want = (SIZE_T)((e - c) < sizeof buf ? (e - c) : sizeof buf), got = 0;
                if (!ReadProcessMemory(me, (void *)c, buf, want, &got) || got < 24) continue;
                for (SIZE_T o = 0; o + 24 <= got; o += 8) {
                    u64 id = *(u64 *)(buf + o), ptr = *(u64 *)(buf + o + 8), fl = *(u64 *)(buf + o + 16);
                    if (id < 0x1000000000ULL || id > 0x40000000000ULL || ptr < 0x10000 || !(fl & 0x80000000ULL)) continue;
                    unsigned char ob[0x80]; SIZE_T g2 = 0;
                    if (!ReadProcessMemory(me, (void *)ptr, ob, sizeof ob, &g2) || g2 != sizeof ob || *(u64 *)ob != VT_ANIM) continue;
                    fprintf(out, "%llx\t%x\t%llx\t%f\t%f\t%f\t%f\n", id, *(uint32_t *)(ob + 0x70), c + o + 8, *(float *)(ob + 0x60), *(float *)(ob + 0x64), *(float *)(ob + 0x68), *(float *)(ob + 0x6c)); n++;
                }
            }
        a = e;
    }
    fclose(out); L("loaded: %d animations written", n);
}
static void adump(u64 id) {
    u64 h = find_handle(id), o = h ? deref_handle(h) : 0; if (!o) { L("adump: %llx not loaded", id); return; }
    for (int i = 0; i < 0x100; i += 16) if (ok(o + i, 16)) L("  +%02x: %016llx %016llx | %g %g %g %g", i, *(u64 *)(o + i), *(u64 *)(o + i + 8), *(float *)(o + i), *(float *)(o + i + 4), *(float *)(o + i + 8), *(float *)(o + i + 12));
}
/* research: find a running clock inside the pose setup (snapshot memory reachable from mgr+0x708, later list floats that advanced) */
#define SN_MAX 600
#define SN_SZ 0x300
static u64 sn_addr[SN_MAX]; static unsigned char (*sn_buf)[SN_SZ]; static int sn_n; static DWORD sn_t;
static void sn_add(u64 a, int depth) {
    if (sn_n >= SN_MAX || a < 0x10000 || (a & 7) || !ok(a, SN_SZ)) return;
    for (int i = 0; i < sn_n; i++) if (a >= sn_addr[i] && a < sn_addr[i] + SN_SZ) return;
    int me = sn_n++; sn_addr[me] = a; memcpy(sn_buf[me], (void *)a, SN_SZ);
    if (depth > 0) for (int o = 0; o < SN_SZ; o += 8) { u64 q = *(u64 *)(sn_buf[me] + o); if (q > 0x1000000 && q < 0x7ff000000000ULL && (q < gs.base || q >= gs.base + gs.size)) sn_add(q, depth - 1); }
}
static void snap(u64 root, int depth) {
    if (!sn_buf) sn_buf = VirtualAlloc(NULL, SN_MAX * SN_SZ, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    sn_n = 0; sn_t = GetTickCount(); sn_add(root, depth); L("snap: %d blocks from %llx", sn_n, root);
}
static void sdiff(void) {
    float dt = (GetTickCount() - sn_t) / 1000.0f; int n = 0;
    for (int i = 0; i < sn_n; i++) { if (!ok(sn_addr[i], SN_SZ)) continue;
        for (int o = 0; o < SN_SZ; o += 4) { float a = *(float *)(sn_buf[i] + o), b = *(float *)(sn_addr[i] + o), d = b - a;
            if (a == a && b == b && a > -1e6f && a < 1e7f && d != 0 && n < 120) { L("  %llx (+%x of block %d %llx): %g -> %g (d %g, dt %g)", sn_addr[i] + o, o, i, sn_addr[i], a, b, d, dt); n++; } } }
    L("sdiff: %d changed floats in %g s", n, dt);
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
static volatile LONG want_sit = -1, want_stand, menu_dirty; static int want_tries;   /* set by the input thread */
static volatile LONG menu_open, menu_open_fwd;
static int state = S_IDLE, start_frames, sit_frames, cooldown, pins;
/* POSE TABLE - one line per menu entry: label, animation asset id, stand-in id used when the first is not in memory where she is.
   The game only keeps nearby animations loaded; an entry whose animation is not loaded is shown dimmed. The last entry is the test slot ("x anim"). */
typedef struct { const char *name; u64 id, alt; int tr; } POSE;   /* tr = 1: she kneels down / gets up with the kneel transition clips */
static POSE pose_tab[] = {
    { "Kneel", 0x231caffa03fULL, 0, 1 },
    { "Kneel, head bowed", 0x1fecf491374ULL, 0, 1 },
    { "Meditate", 0x1fdf4e17e4eULL, 0, 1 },
    { "Pray, kneeling", 0x211afb1bcf8ULL, 0, 1 },
    { "Sit cross-legged", 0x200d163c05dULL, 0, 0 },
    { "Sit cross-legged 2", 0x200d163c05aULL, 0, 0 },
    { "Sit, hands on knees", 0xfcd87ae68dULL, 0, 0 },
    { "Sit, head in hand", 0xfcd87ae694ULL, 0, 0 },
    { "Sit, relaxed", 0xfcd87ae683ULL, 0, 0 },
    { "Sit, leaning back", 0x78b357497cULL, 0, 0 },
    { "Sit, knee up", 0x230004f1cf2ULL, 0, 0 },
    { "Sit, reclined", 0x230004f1cf3ULL, 0, 0 },
    { "Sit to the side", 0x12345bcf5caULL, 0, 0 },
    { "Kneel upright", 0x2199b0ea737ULL, 0, 0 },
    { "Kneel, hand on ground", 0x210a2f0ad64ULL, 0, 0 },
    { "Warm hands", 0x118a69f1fc7ULL, 0, 0 },
    { "Deep bow on the ground", 0x1f0e5717b0eULL, 0, 0 },
    { "Crouch on one knee", 0x230004f1cf4ULL, 0, 0 },
    { "Squat", 0x2119e48ffcdULL, 0, 0 },
    { "Crouch low", 0x164a4a23575ULL, 0, 0 },
    { "Lie on back", 0x2199b0ea84bULL, 0, 0 },
    { "Pray, standing", 0x1f7688737d5ULL, 0, 0 },
    { "Hands together", 0x1c979b54e7eULL, 0, 0 },
    { "Bow deeply", 0x1f0e5717b47ULL, 0, 0 },
    { "Head bowed", 0x149c2a04cb6ULL, 0, 0 },
    { "Hands on hips", 0x1c0d785075fULL, 0, 0 },
    { "Arms crossed", 0x22fce667576ULL, 0, 0 },
    { "Hand sign", 0x22fce667577ULL, 0, 0 },
    { "Stand 3", 0x22fce66757fULL, 0, 0 },
    { "Stand 4", 0x22fce667580ULL, 0, 0 },
    { "Hands behind back", 0x231caff8139ULL, 0, 0 },
    { "Stand relaxed", 0x231caff813aULL, 0, 0 },
    { "Fighting stance 1", 0x230004e5f3eULL, 0, 0 },
    { "Fighting stance 2", 0x230004e5f3fULL, 0, 0 },
    { "Fighting stance 3", 0x230004f1cf0ULL, 0, 0 },
    { "Fighting stance 4", 0x230004f1cf1ULL, 0, 0 },
    { "test", 0, 0, 0 },
};
#define P_COUNT ((int)(sizeof pose_tab / sizeof pose_tab[0]))
#define P_TEST (P_COUNT - 1)
#define P_MAX 96
static u64 pose_h[P_MAX];          /* handle addresses, found by the input thread */
static unsigned char pose_missing[P_MAX];
/* kneel transition clips (boat-passenger kneel down / get up). They play once from the start when set, then would loop,
   so the real pose is set just before the clip ends. Clip length is the float at animation object +0x30. */
static const u64 tr_id[2] = { 0x2026920784fULL /* ..._KNE_Idle_Seiza_Intro */, 0x200d1633e6fULL /* ..._KNE_Idle_Seiza_Outro */ };
static u64 tr_h[2]; static int trans_on = 1, phase; static volatile LONG force_stop; static DWORD phase_end;   /* phase: 0 holding a pose, 1 kneeling down, 2 getting up */
static int handle_ok(u64 h, u64 id);
static DWORD tr_ms(int i) {
    if (!trans_on || !handle_ok(tr_h[i], tr_id[i])) return 0;
    u64 o = deref_handle(tr_h[i]); float d = o && ok(o + 0x30, 4) ? *(float *)(o + 0x30) : 0;
    return d > 0.5f && d < 20.0f ? (DWORD)(d * 1000.0f) : 0;
}
static u64 pose_slot; static int cur; static u64 pose_arg3;   /* pose_slot holds the handle given to the pose function */
static void do_stop(u64 m) {
    participants(0);
    /* the service caches which player link it registered (+0x788) but Stop only clears the registration (+0x778);
       clear the cache too, or the next start skips re-registering and runs with a null link (second stand-up crash) */
    if (ok(m + 0x788, 8)) *(u64 *)(m + 0x788) = 0;
    state = S_IDLE; phase = 0; cooldown = 120; L("stand up after %d frames (pool slots saved: %d)", sit_frames, pins); want_stand = 0;
}
static void sit_step(u64 m) {
    DWORD now = GetTickCount();
    if (state == S_SITTING) sit_frames++;
    if (state == S_IDLE && cooldown > 0) cooldown--;
    /* kneel-down clip finished: set the real pose */
    if (state == S_SITTING && phase == 1 && (LONG)(now - phase_end) >= 0) { phase = 0; pose_slot = pose_h[cur]; ((f6)FN_POSE)(m, (u64)&pose_slot, pose_arg3, 0, 0, 0); L("%s: pose applied after kneeling down", pose_tab[cur].name); }
    /* get-up clip finished: bring the real Naoe back */
    if (state == S_SITTING && phase == 2 && ((LONG)(now - phase_end) >= 0 || force_stop)) do_stop(m);
    /* stand only once she has been sitting a moment (stopping a half-built copy crashed the game) */
    if (want_stand && state == S_SITTING && sit_frames > 45 && phase != 2) {
        DWORD d = (phase == 0 && pose_tab[cur].tr) ? tr_ms(1) : 0;
        if (d > 3400) d = 3400;   /* she is on her feet by then; the rest of the clip is boat-passenger gesturing */
        if (force_stop) d = 0;
        if (d) { pose_slot = tr_h[1]; ((f6)FN_POSE)(m, (u64)&pose_slot, pose_arg3, 0, 0, 0); phase = 2; phase_end = now + d - 200; want_stand = 0; L("%s: getting up (%lu ms)", pose_tab[cur].name, d); }
        else do_stop(m);
    }
    else if (want_stand && (state == S_IDLE || phase == 2)) want_stand = 0;
    LONG w = InterlockedExchange(&want_sit, -1);
    /* start only when the previous copy is fully gone (no copy handle, no pose setup) and the cooldown is over */
    if (w >= 0 && w < P_COUNT && state == S_IDLE && pose_h[w]) {
        if (!mask_set && !svc_list_ok()) { supported = 0; menu_open = 0; menu_open_fwd = 0; L("THIS GAME VERSION IS NOT SUPPORTED: the photo-mode service list is different from the build this mod was made for. Not sitting; the mod is off until the game restarts."); }
        else if (cooldown == 0 && !rq(m + 0x708) && !deref_handle(rq(m + 0x2c0))) { cur = (int)w; pose_slot = pose_h[w]; participants(1); state = S_STARTING; start_frames = 0; L("%s: copy starting", pose_tab[cur].name); }
        else if (want_tries++ < 900) InterlockedCompareExchange(&want_sit, w, -1);   /* asked right after standing up: wait for the cooldown, then sit */
    }
    if (w >= 0 && w < P_COUNT && state == S_SITTING && phase != 2 && pose_h[w]) { cur = (int)w; phase = 0; pose_slot = pose_h[w]; ((f6)FN_POSE)(m, (u64)&pose_slot, pose_arg3, 0, 0, 0); L("switched to %s", pose_tab[cur].name); }
    if (state == S_STARTING) {
        /* wait until the copy exists (handle at +0x2c0 resolves), its pose setup is built (+0x708), and 60 more frames have passed */
        start_frames++;
        if (rq(m + 0x708) && deref_handle(rq(m + 0x2c0)) && start_frames > 60) {
            DWORD d = pose_tab[cur].tr ? tr_ms(0) : 0;
            if (d) { pose_slot = tr_h[0]; phase = 1; phase_end = now + d - 200; } else phase = 0;
            ((f6)FN_POSE)(m, (u64)&pose_slot, pose_arg3, 0, 0, 0); state = S_SITTING; sit_frames = 0;
            L("%s: %s after %d frames", pose_tab[cur].name, d ? "kneeling down" : "pose applied", start_frames); }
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
static void iat_hook(int on); static volatile LONG resolving;
static HANDLE menu_thread; static volatile LONG menu_quit, menu_open, menu_open_fwd; static DWORD WINAPI menu_main(LPVOID u);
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
    if (on && !menu_thread) { menu_quit = 0; menu_thread = CreateThread(NULL, 0, menu_main, NULL, 0, NULL); }
    if (!on) for (int i = 0; i < 1000 && resolving; i++) Sleep(10);
    /* never leave the copy behind when the plugin goes away: stand her up now (skipping the get-up clip) and wait for it */
    if (!on && orig_update && state != S_IDLE) { force_stop = 1; want_stand = 1; for (int i = 0; i < 1500 && state != S_IDLE; i++) Sleep(10); L("unload: %s", state == S_IDLE ? "she is standing" : "copy still up after 15 s"); }
    if (on) force_stop = 0;
    if (!on && menu_thread) { menu_quit = 1; WaitForSingleObject(menu_thread, 2000); CloseHandle(menu_thread); menu_thread = NULL; menu_open = 0; menu_open_fwd = 0; }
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
static volatile LONG menu_open_fwd, release_wait;   /* release_wait: menu just closed, keep the pad away until A/B/X/Y are let go */
static int blocking(void) { return block_on && (state != S_IDLE || menu_open_fwd || release_wait); }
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
/* ---- on-screen pose menu: a small borderless always-on-top window drawn with GDI, never takes focus ---- */
#define M_COUNT P_TEST
#define M_VIS 8                     /* rows visible at once; the list scrolls */
static volatile LONG menu_open, menu_sel, menu_top; static HWND menu_wnd; static HANDLE menu_thread; static volatile LONG menu_quit;
static void menu_move(int d) {
    LONG s2 = (menu_sel + d + M_COUNT) % M_COUNT, t = menu_top;
    if (s2 < t) t = s2; if (s2 >= t + M_VIS) t = s2 - M_VIS + 1;
    if (t > M_COUNT - M_VIS) t = M_COUNT - M_VIS; if (t < 0) t = 0;
    menu_sel = s2; menu_top = t; menu_dirty = 1;
}
static LRESULT CALLBACK menu_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HBRUSH bg = CreateSolidBrush(RGB(16, 16, 20)); FillRect(dc, &r, bg); DeleteObject(bg);
        HFONT f = CreateFontA(30, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Arial"), of = (HFONT)SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(150, 150, 160)); RECT t = { 18, 10, r.right, 46 }; DrawTextA(dc, "POSE", -1, &t, DT_LEFT | DT_SINGLELINE);
        int vis = M_COUNT < M_VIS ? M_COUNT : M_VIS, top = (int)menu_top; char cnt[32];
        HFONT sf = CreateFontA(20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Arial");
        snprintf(cnt, sizeof cnt, "%d / %d", (int)menu_sel + 1, M_COUNT); SelectObject(dc, sf);
        RECT cr = { 18, 16, r.right - 18, 46 }; DrawTextA(dc, cnt, -1, &cr, DT_RIGHT | DT_SINGLELINE); SelectObject(dc, f);
        for (int k = 0; k < vis; k++) {
            int i = top + k; RECT row = { 8, 52 + k * 44, r.right - 8, 52 + k * 44 + 40 };
            if (i == menu_sel) { HBRUSH hb = CreateSolidBrush(pose_missing[i] ? RGB(120, 120, 126) : RGB(235, 235, 235)); FillRect(dc, &row, hb); DeleteObject(hb); SetTextColor(dc, RGB(10, 10, 10)); }
            else SetTextColor(dc, pose_missing[i] ? RGB(95, 95, 102) : RGB(235, 235, 235));
            row.left += 14; DrawTextA(dc, pose_tab[i].name, -1, &row, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (pose_missing[i]) { RECT nr = row; nr.right -= 12; SelectObject(dc, sf); DrawTextA(dc, "not here", -1, &nr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE); SelectObject(dc, f); }
        }
        /* "more" markers: small triangles when the list continues above / below */
        HBRUSH tb = CreateSolidBrush(RGB(150, 150, 160)); HGDIOBJ ob = SelectObject(dc, tb), op = SelectObject(dc, GetStockObject(NULL_PEN));
        int by = 52 + vis * 44 + 6;
        if (top > 0) { POINT u3[3] = { { r.right / 2 - 10, 50 }, { r.right / 2 + 10, 50 }, { r.right / 2, 40 } }; Polygon(dc, u3, 3); }
        if (top + vis < M_COUNT) { POINT d3[3] = { { r.right / 2 - 10, by - 4 }, { r.right / 2 + 10, by - 4 }, { r.right / 2, by + 6 } }; Polygon(dc, d3, 3); }
        SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(tb);
        SetTextColor(dc, RGB(150, 150, 160)); RECT b = { 18, by + 12, r.right, r.bottom }; SelectObject(dc, sf);
        DrawTextA(dc, "D-pad: choose    A: select    B: close", -1, &b, DT_LEFT | DT_SINGLELINE);
        SelectObject(dc, of); DeleteObject(f); DeleteObject(sf); EndPaint(h, &ps); return 0;
    }
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcA(h, msg, w, l);
}
static DWORD WINAPI menu_main(LPVOID u) {
    (void)u; WNDCLASSA wc = {0}; wc.lpfnWndProc = menu_proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "SitModMenu"; RegisterClassA(&wc);
    int W = 440, H = 52 + (M_COUNT < M_VIS ? M_COUNT : M_VIS) * 44 + 56;
    menu_wnd = CreateWindowExA(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "SitModMenu", "sitmod", WS_POPUP, 60, 200, W, H, NULL, NULL, wc.hInstance, NULL);
    L("menu window %p", menu_wnd);
    int shown = 0;
    while (!menu_quit) {
        MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        if (menu_open && !shown) {
            HWND g = GetForegroundWindow(); RECT gr; if (g && GetWindowRect(g, &gr)) SetWindowPos(menu_wnd, HWND_TOPMOST, gr.left + 60, gr.top + (gr.bottom - gr.top - H) / 2, W, H, SWP_NOACTIVATE);
            ShowWindow(menu_wnd, SW_SHOWNOACTIVATE); shown = 1; menu_dirty = 1;
        } else if (!menu_open && shown) { ShowWindow(menu_wnd, SW_HIDE); shown = 0; }
        if (shown && InterlockedExchange(&menu_dirty, 0)) { InvalidateRect(menu_wnd, NULL, TRUE); UpdateWindow(menu_wnd); }
        Sleep(15);
    }
    DestroyWindow(menu_wnd); UnregisterClassA("SitModMenu", wc.hInstance); return 0;
}
static void request(int p, const char *why); static void resolve_all(void);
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
    else if (!strcmp(op, "loaded")) loaded();
    else if (!strcmp(op, "snap")) snap(a ? a : rq(mgr + 0x708), b ? (int)b : 2);
    else if (!strcmp(op, "sdiff")) sdiff();
    else if (!strcmp(op, "adopt")) { state = S_SITTING; sit_frames = 100; phase = 0; L("adopted an existing copy as sitting"); }
    else if (!strcmp(op, "trans")) { trans_on = (int)a; L("kneel transitions = %d", trans_on); }
    else if (!strcmp(op, "arg3")) { pose_arg3 = a; L("pose arg3 = %llx", a); }
    else if (!strcmp(op, "wf")) { if (ok(a, 4)) { *(float *)a = (float)b / 1000.0f; L("wrote %g to %llx", (float)b / 1000.0f, a); } }
    else if (!strcmp(op, "adump")) adump(a);
    else if (!strcmp(op, "plist")) {
        u64 reg = rq(G_REGISTRY), list = rq(reg + 0x20); unsigned n = ((*(uint32_t *)(reg + 0x28)) << 3 & 0x1fff8) / 8;
        for (unsigned i = 0; i < n; i++) { u64 p = rq(list + i * 8); L("service %u: %llx vtbl %llx +68=%02x +69=%02x", i, p, rq(p), (unsigned)(rq(p + 0x68) & 0xff), (unsigned)((rq(p + 0x68) >> 8) & 0xff)); }
    }
    else if (!strcmp(op, "anim")) { pose_tab[P_TEST].id = a; pose_h[P_TEST] = 0; request(P_TEST, "cmd"); }
    else if (!strcmp(op, "setpose")) { if ((int)a < P_COUNT) { pose_tab[a].id = b; pose_h[a] = 0; L("pose %d = animation %llx", (int)a, b); } }
    else if (!strcmp(op, "block")) { block_on = (int)a; L("input blocking = %d", block_on); }
    else if (!strcmp(op, "menu")) { menu_open = (LONG)a; menu_open_fwd = (LONG)a; if ((int)b < M_COUNT) { menu_sel = (LONG)b; menu_move(0); } if (a) resolve_all(); menu_dirty = 1; L("menu %s sel %ld", a ? "open" : "closed", menu_sel); }
    else if (!strcmp(op, "mask")) { part_mask = (unsigned)a; mask_set = 1; L("participant mask = %x (by position; overrides picking the companion service by its table)", part_mask); }
    else if (!strcmp(op, "sigs")) show_sigs();
    else if (!strcmp(op, "sit")) request((int)a < P_COUNT ? (int)a : 0, "cmd");
    else if (!strcmp(op, "stand")) { want_stand = 1; L("cmd: stand"); }
    else if (!strcmp(op, "state")) L("state %d start_frames %d sit_frames %d pose %d handles %llx %llx", state, start_frames, sit_frames, cur, pose_h[0], pose_h[1]);
    else if (!strcmp(op, "unhook")) hook(0);
    else if (!strcmp(op, "gc")) gamecall(a, b, c, d, e);
    else if (!strcmp(op, "scan")) scan(a, b ? (int)b : 40, c ? (int)c : 10);
    else L("unknown: %s", s);
}
/* ---- controller: L1 + triangle = kneel; while sitting, stick or any face button = stand ----
   Keyboard test keys: F6 = kneel, F7 = stand. */
static XGS xget; static WORD prev_buttons; static int prev_f6, prev_f8, prev_ok, primed;
#define B_LB 0x0100
#define B_A 0x1000
#define B_B 0x2000
#define B_X 0x4000
#define B_Y 0x8000
static void request(int p, const char *why) {
    if (state == S_STARTING || !pose_tab[p].id) return;
    u64 reg = rq(G_REGISTRY), w = reg ? deref_handle(rq(reg + 0x18)) : 0;
    if (!w || !rq(w + 0x14a0)) { L("%s (%s): not in the world yet", pose_tab[p].name, why); return; }
    if (!handle_ok(pose_h[p], pose_tab[p].id) && !(pose_tab[p].alt && handle_ok(pose_h[p], pose_tab[p].alt))) {
        pose_h[p] = find_handle(pose_tab[p].id);
        if (!pose_h[p] && pose_tab[p].alt) { pose_h[p] = find_handle(pose_tab[p].alt); if (pose_h[p]) L("%s is not loaded here - using its stand-in", pose_tab[p].name); }
        L("%s animation %s (%llx)", pose_tab[p].name, pose_h[p] ? "found" : "is not loaded here", pose_h[p]);
        pose_missing[p] = !pose_h[p]; menu_dirty = 1;
    }
    if (pose_h[p] && pose_tab[p].tr && trans_on) for (int i = 0; i < 2; i++) if (!handle_ok(tr_h[i], tr_id[i])) tr_h[i] = find_handle(tr_id[i]);
    if (pose_h[p]) { want_sit = p; want_tries = 0; L("input: %s (%s)", pose_tab[p].name, why); }
}
/* look up every menu entry in one pass over memory (run when the menu opens), so entries that cannot be used here are dimmed */
static void resolve_scan(void) {
    static unsigned char buf[1 << 16]; u64 alt_h[P_MAX] = {0}; int need = 0;
    for (int i = 0; i < P_TEST; i++) {
        if (handle_ok(pose_h[i], pose_tab[i].id) || (pose_tab[i].alt && handle_ok(pose_h[i], pose_tab[i].alt))) { pose_missing[i] = 0; continue; }
        pose_h[i] = 0; need++;
    }
    static DWORD last; if (!need && handle_ok(tr_h[0], tr_id[0]) && handle_ok(tr_h[1], tr_id[1])) return;
    if (last && GetTickCount() - last < 20000) return;   /* something is simply not loaded here: do not rescan on every open */
    last = GetTickCount();
    DWORD t0 = GetTickCount(); MEMORY_BASIC_INFORMATION m; u64 a = 0x10000; HANDLE me = GetCurrentProcess();
    while (VirtualQuery((void *)a, &m, sizeof m) && a < 0x7ff000000000ULL) {
        u64 b = (u64)m.BaseAddress, e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && (m.Protect & PAGE_READWRITE) && !(m.Protect & PAGE_GUARD) && m.RegionSize < (1ULL << 31))
            for (u64 c = b; c < e; c += sizeof buf - 0x40) {
                SIZE_T want = (SIZE_T)((e - c) < sizeof buf ? (e - c) : sizeof buf), got = 0;
                if (!ReadProcessMemory(me, (void *)c, buf, want, &got) || got < 24) continue;
                for (SIZE_T o = 0; o + 24 <= got; o += 8) {
                    u64 v = *(u64 *)(buf + o);
                    if (v - 0x1000000000ULL > 0x30000000000ULL || !(*(u64 *)(buf + o + 16) & 0x80000000ULL)) continue;
                    for (int i = 0; i < 2; i++) if (v == tr_id[i] && !handle_ok(tr_h[i], v) && handle_ok(c + o + 8, v)) tr_h[i] = c + o + 8;
                    for (int i = 0; i < P_TEST; i++) {
                        if (pose_h[i]) continue;
                        if (v == pose_tab[i].id && handle_ok(c + o + 8, v)) { pose_h[i] = c + o + 8; need--; }
                        else if (pose_tab[i].alt && v == pose_tab[i].alt && !alt_h[i] && handle_ok(c + o + 8, v)) alt_h[i] = c + o + 8;
                    }
                }
            }
        a = e;
    }
    int miss = 0;
    for (int i = 0; i < P_TEST; i++) { if (!pose_h[i]) pose_h[i] = alt_h[i]; pose_missing[i] = !pose_h[i]; miss += pose_missing[i]; }
    menu_dirty = 1; L("menu: %d of %d poses usable here (lookup took %lu ms)", P_TEST - miss, P_TEST, GetTickCount() - t0);
}
/* the lookup takes a few seconds, so it runs on its own thread: the menu stays responsive and entries dim when it finishes */
static DWORD WINAPI resolve_main(LPVOID u) { (void)u; resolve_scan(); InterlockedExchange(&resolving, 0); return 0; }
static void resolve_all(void) { if (InterlockedCompareExchange(&resolving, 1, 0) == 0) { HANDLE t = CreateThread(NULL, 0, resolve_main, NULL, 0, NULL); if (t) CloseHandle(t); else resolving = 0; } }
__declspec(dllexport) void core_init(const char *dir) {
    strncpy(DIR, dir, MAX_PATH - 1);
    resolve_game();
    if (!supported) return;   /* stay completely off: no hook, no menu thread, no input changes */
    L("sit core ready - L1+Y opens the pose menu (d-pad, A select, B close); move or press a button to stand"); hook(1);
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
    int k_ok = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    /* first tick after loading: take whatever is held right now as already seen, so a key or button that is down (or stuck) does not open the menu or pick a pose */
    if (!primed) { primed = 1; prev_f6 = f6; prev_f8 = f8; prev_ok = k_ok; return; }
    if (release_wait && !(btn & 0xF000)) release_wait = 0;
    /* L1 + Y opens the menu (also while she is already down, to change pose); d-pad up/down moves, A selects, B closes */
    if (!menu_open) {
        if (((btn & B_LB) && (pressed & B_Y)) || (f6 && !prev_f6)) { menu_open = 1; menu_open_fwd = 1; menu_move(0); L("menu opened"); resolve_all(); }
        else if (!release_wait && state != S_IDLE && ((!(btn & B_LB) && (moved || (pressed & (B_A | B_B | B_X | B_Y)))) || (f8 && !prev_f8))) want_stand = 1;
    } else {
        static int hold_up, hold_dn; int k_up = (GetAsyncKeyState(VK_UP) & 0x8000) != 0, k_dn = (GetAsyncKeyState(VK_DOWN) & 0x8000) != 0;
        int up = (btn & 0x0001) || k_up, dn = (btn & 0x0002) || k_dn;
        /* one step per press; held for half a second it keeps scrolling (timed, so it does not depend on the tick rate) */
        static DWORD up_t, dn_t, up_r, dn_r; DWORD nowt = GetTickCount(); (void)hold_up; (void)hold_dn;
        if (!up) up_t = 0; else if (!up_t) { up_t = nowt; up_r = nowt + 500; menu_move(-1); } else if ((LONG)(nowt - up_r) >= 0) { up_r = nowt + 110; menu_move(-1); }
        if (!dn) dn_t = 0; else if (!dn_t) { dn_t = nowt; dn_r = nowt + 500; menu_move(1); } else if ((LONG)(nowt - dn_r) >= 0) { dn_r = nowt + 110; menu_move(1); }
        if ((pressed & B_A) || (k_ok && !prev_ok)) { request((int)menu_sel, "menu"); release_wait = 1; menu_open = 0; menu_open_fwd = 0; }
        else if ((pressed & B_B) || (f8 && !prev_f8)) { release_wait = 1; menu_open = 0; menu_open_fwd = 0; L("menu closed"); }
    }
    prev_f6 = f6; prev_f8 = f8; prev_ok = k_ok;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) { (void)h; (void)r; if (why == DLL_PROCESS_DETACH) { if (orig_update) hook(0); if (lg) { fclose(lg); lg = NULL; } } return TRUE; }
