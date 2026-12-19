/* sigscan.h - find the game's functions and tables by byte pattern instead of fixed addresses.
   Used by sitcore.c (inside the game) and by sigtest.c (offline, against the exe file or a memory dump).

   Rules:
   - every pattern must match EXACTLY ONCE in the executable sections of the main module;
   - every address is derived from where a pattern matched (rip-relative operands), never from a constant;
   - where cheap, the same address is derived from two or three independent places and they must agree;
   - patterns deliberately keep the structure offsets the mod relies on (mgr+0x708, +0x2c0, +0x778, +0x788, +0x740,
     registry+0x18/+0x20/+0x28, world+0x14a0, player+0x179/+0x13c, comp+0x248, animation+0x70, handle+0xb) as literal
     bytes, so a game build that moved one of them fails to match and the mod stays off instead of crashing;
   - anything required that fails -> gs_resolve() returns 0 and the caller must not hook or call anything.

   The includer provides before including:
     typedef uint64_t u64;
     static int  ss_region(u64 a, u64 *end);   // 1 if the page range starting at a is readable; *end = end of that range
     static void ss_log(const char *fmt, ...);
*/
#ifndef SIGSCAN_H
#define SIGSCAN_H
#include <stdint.h>
#include <string.h>

#define SS_MAXLEN 160
typedef struct {
    const char *name, *pat; int required;
    unsigned char b[SS_MAXLEN], m[SS_MAXLEN]; int len, count; u64 hit;
} SS_SIG;

enum { S_CALLER, S_CALLER2, S_LOOKUP, S_POSE, S_THUNK, S_POSE2C0, S_DTOR, S_CTOR, S_UPD, S_START, S_STOP, S_STATE,
       S_ANIMDTOR, S_ANIMCTOR, S_ANIMCTOR2, S_SVC1CTOR, S_SVC1STOP, S_GUARD, S_PDATA, S_GETCOMP, S_ANIMKEY, S_COUNT };

static SS_SIG ss_sigs[S_COUNT] = {
    /* small function: registry global, pose-service type key, registry lookup function, all in a row */
    [S_CALLER]   = { "pose-service lookup (1)", "56 48 83 ec 20 48 89 ce e8 ?? ?? ?? ?? 48 8b 0d ?? ?? ?? ?? 48 8d 15 ?? ?? ?? ?? e8 ?? ?? ?? ?? 48 85 c0 74 31 4c 8b 46 38 48 8d 0d ?? ?? ?? ?? 49 39 48 30 74 20 48 83 c6 f8", 1 },
    /* second place with the same three, followed by registry+0x18 handle read */
    [S_CALLER2]  = { "pose-service lookup (2)", "48 8b 0d ?? ?? ?? ?? 48 8d 15 ?? ?? ?? ?? e8 ?? ?? ?? ?? 48 85 c0 0f 84 ?? ?? ?? ?? 48 8b 05 ?? ?? ?? ?? 48 8b 40 18 48 63 48 08 48 c1 f9 1f 48 23 08", 1 },
    /* registry lookup function itself (witness: list at registry+0x20, count at +0x28, <<3 & 0x1fff8, type ids at +0x4c/+0x4e) */
    [S_LOOKUP]   = { "registry lookup function", "41 57 41 56 56 57 53 48 83 ec 20 48 85 d2 74 75 48 89 ce 48 8b 59 20 44 8b 71 28 41 c1 e6 03 41 81 e6 f8 ff 01 00 74 61 48 89 d7 4e 8d 3c 33 48 8b 0b 48 8b 01 ff 50 30 0f b7 48 4c 66 3b 4f 4c 72 34 0f b7 40 4e 66 3b 47 4e 77 2a", 1 },
    /* set-pose function (witness: handle flag at +0xb, animation flags at +0x70, service +0x368, pose setup at +0x708) */
    [S_POSE]     = { "set-pose function", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 ec 48 48 8b 05 ?? ?? ?? ?? 48 31 e0 48 89 44 24 40 48 8b 02 f6 40 0b 80 0f 84 ?? ?? ?? ?? 48 8b 00 48 85 c0 0f 84 ?? ?? ?? ?? 48 89 ce f6 40 70 10 0f 85 ?? ?? ?? ?? 4c 89 c3 48 8b 8e 68 03 00 00 48 85 c9 74 22 4c 8d 44 24 3f 41 c6 00 01 48 83 c1 40 48 8d 05 ?? ?? ?? ?? 48 89 d7 48 89 c2 e8 ?? ?? ?? ?? 48 89 fa 48 8b 8e 08 07 00 00", 1 },
    /* tiny forwarder that jumps into the set-pose function (second source for its address) */
    [S_THUNK]    = { "set-pose forwarder", "48 89 d1 4c 89 c2 45 31 c0 e9 ?? ?? ?? ??", 1 },
    /* inside set-pose: copy handle at service+0x2c0 */
    [S_POSE2C0]  = { "set-pose copy-handle read", "48 8b 86 c0 02 00 00 f6 40 0b 80 74 30 48 8b 08 48 85 c9 74 28 48 8d 05 ?? ?? ?? ??", 1 },
    /* pose service destructor: loads the service's function table (vtable); table slot 0 must point back at it */
    [S_DTOR]     = { "pose-service destructor", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 ec 38 89 54 24 2c 49 89 ce 48 8d 05 ?? ?? ?? ?? 48 89 01 48 8d 05 ?? ?? ?? ?? 48 89 41 70 8b 81 70 07 00 00 0f ba e0 0e", 1 },
    /* pose service constructor: second source for the vtable */
    [S_CTOR]     = { "pose-service constructor", "48 89 5e 60 31 ff 40 88 7e 68 48 8d 05 ?? ?? ?? ?? 48 89 06 48 8d 05 ?? ?? ?? ?? 48 89 46 70 48 8d 8e 80 00 00 00 e8 ?? ?? ?? ??", 1 },
    /* vtable slot 23 = per-frame update (what the mod hooks) */
    [S_UPD]      = { "pose-service update (slot 23)", "41 57 41 56 41 55 41 54 56 57 55 53 48 81 ec 68 04 00 00 c5 f8 29 b4 24 50 04 00 00 48 8b 05 ?? ?? ?? ?? 48 31 e0 48 89 84 24 48 04 00 00 80 79 68 00 0f 84 ?? ?? ?? ?? 48 89 ce 48 8b 05 ?? ?? ?? ?? 48 8b 40 18 48 63 48 08 48 c1 f9 1f 48 23 08 0f 84 ?? ?? ?? ?? 83 b9 b8 16 00 00 00", 1 },
    /* vtable slot 27 = start (witness: registry+0x18 -> world, world+0x14a0 = player) */
    [S_START]    = { "pose-service start (slot 27)", "41 56 56 57 53 48 81 ec 98 00 00 00 48 89 ce 48 8b 05 ?? ?? ?? ?? 48 31 e0 48 89 84 24 90 00 00 00 c6 41 68 01 48 83 c1 70 e8 ?? ?? ?? ?? 48 8b 46 60 48 8d 0d ?? ?? ?? ?? 48 39 c8 0f 84 ?? ?? ?? ?? 48 8b 0d ?? ?? ?? ?? 48 8b 49 18 48 63 51 08 48 c1 fa 1f 48 23 11 48 8b ba a0 14 00 00", 1 },
    /* vtable slot 28 = stop (witness: hide-player flag at service+0x740) */
    [S_STOP]     = { "pose-service stop (slot 28)", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 ec 28 48 89 ce 80 b9 40 07 00 00 00 74 0f c6 86 40 07 00 00 00 48 89 f1 e8 ?? ?? ?? ??", 1 },
    /* inside update: player state bookkeeping (witness: player+0x179, +0x13c, comp+0x248, service+0x788, +0x778) */
    [S_STATE]    = { "update: player-state bookkeeping", "48 8b 05 ?? ?? ?? ?? 48 8b 40 18 48 63 48 08 48 c1 f9 1f 48 23 08 48 8b 81 a0 14 00 00 48 85 c0 0f 84 ?? ?? ?? ?? 0f b6 88 79 01 00 00 48 81 f9 ff 00 00 00 74 19 48 8b 90 3c 01 00 00 48 8b 0c ca 48 85 c9 74 09 48 8b 99 48 02 00 00 eb 02 31 db 48 39 9e 88 07 00 00 0f 84 ?? ?? ?? ?? 4c 8d b6 88 07 00 00 48 c7 86 78 07 00 00 00 00 00 00 0f b6 88 79 01 00 00", 1 },
    /* Animation class: destructor body and two constructors all load the Animation vtable */
    [S_ANIMDTOR] = { "animation destructor", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 ec 48 48 89 ce 48 8b 05 ?? ?? ?? ?? 48 31 e0 48 89 44 24 40 48 8d 05 ?? ?? ?? ?? 48 89 01 48 8b 49 20 48 85 c9 74 0d e8 ?? ?? ?? ?? 48 c7 46 20 00 00 00 00", 1 },
    [S_ANIMCTOR] = { "animation constructor (1)", "48 89 c8 c7 41 08 00 00 00 00 31 c9 48 89 48 10 48 8d 15 ?? ?? ?? ?? 48 89 10 c5 f8 57 c0 c5 f8 11 40 30 ba 00 00 00 80 44 8b 40 44 41 21 d0 41 81 c8 00 c0 00 00 44 89 40 44", 1 },
    [S_ANIMCTOR2]= { "animation constructor (2)", "c7 41 08 00 00 00 00 31 c0 48 89 41 10 48 8d 15 ?? ?? ?? ?? 48 89 11 c5 f8 57 c0 c5 f8 11 41 30 ba 00 00 00 80 44 8b 41 44 41 21 d0 41 81 c8 00 c0 00 00", 1 },
    /* the one other photo-mode service the mod switches on/off together with the pose service (was "service 1") */
    [S_SVC1CTOR] = { "companion service constructor", "56 48 83 ec 20 48 89 ce e8 ?? ?? ?? ?? 48 8d 05 ?? ?? ?? ?? 48 89 06 c5 f8 57 c0 c5 fc 11 46 70 c5 fc 11 86 90 00 00 00 c5 f8 28 0d ?? ?? ?? ?? c5 f8 29 8e b0 00 00 00 c5 f8 29 8e c0 00 00 00", 1 },
    [S_SVC1STOP] = { "companion service stop (slot 28)", "56 48 83 ec 20 48 89 ce e8 ?? ?? ?? ?? 48 c7 86 ec 00 00 00 00 00 00 00 48 89 f1 48 83 c4 20 5e e9 ?? ?? ?? ??", 1 },
    /* function that gets a null object right after the copy goes away; the crash guard depends on this exact prologue */
    [S_GUARD]    = { "crash-guard function", "41 57 41 56 56 57 53 48 83 ec 40 c5 f8 29 7c 24 30 c5 f8 29 74 24 20 48 89 ce 8a 81 18 01 00 00 24 ce 0c 01 88 81 18 01 00 00 48 8b 82 c0 00 00 00", 1 },
    /* research commands only (x poses / x info / x comps); the mod works without them */
    [S_PDATA]    = { "pose-data constructor (research)", "c5 f8 57 c0 c5 f8 11 41 10 48 8d 05 ?? ?? ?? ?? 48 89 01 48 8d 05 ?? ?? ?? ?? 48 89 41 30 c3", 0 },
    [S_GETCOMP]  = { "get-component function (research)", "41 57 41 56 41 55 41 54 56 57 53 48 83 ec 20 48 89 d7 48 89 ce 48 8b 81 3c 01 00 00 8b 89 44 01 00 00 49 89 cd 49 81 e5 ff 3f 00 00 0f 84 ?? ?? ?? ??", 0 },
    [S_ANIMKEY]  = { "animation-component key (research)", "8a 81 58 01 00 00 f6 d0 a8 03 0f 85 ?? ?? ?? ?? 48 8d 15 ?? ?? ?? ?? e8 ?? ?? ?? ?? 48 85 c0 0f 84 ?? ?? ?? ?? 48 89 c3 8a 47 30 84 c0 75 06 83 7f 2c ff 75 19 84 c0 0f 84 ?? ?? ?? ??", 0 },
};

/* everything the mod needs from the game, filled by gs_resolve() */
typedef struct {
    int ok;                 /* 1 = every required item found and cross-checked */
    int guard_ok, research_ok;
    u64 base, size;         /* main module */
    u64 exe_stamp;          /* PE TimeDateStamp */
    u64 reg;                /* address of the registry global (was G_REGISTRY) */
    u64 lookup, key_posesvc;/* registry lookup(reg, key), pose service key */
    u64 svc_vtbl;           /* pose service vtable */
    u64 svc1_vtbl;          /* companion service vtable */
    u64 fn_pose;            /* set-pose function */
    u64 vt_anim;            /* Animation vtable */
    u64 guard_fn, guard_rip;/* crash guard: function start and the instruction that faults on a null object */
    u64 vt_posedata, getcomp, key_animcomp;   /* research only, 0 when not found */
    char why[200];          /* first reason it is not supported */
} GS;

static int ss_hex(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int ss_parse(SS_SIG *s) {
    const char *p = s->pat; s->len = 0;
    while (*p) {
        if (*p == ' ') { p++; continue; }
        if (s->len >= SS_MAXLEN || !p[1]) return 0;
        if (p[0] == '?' && p[1] == '?') { s->b[s->len] = 0; s->m[s->len] = 0; }
        else { int h = ss_hex(p[0]), l = ss_hex(p[1]); if (h < 0 || l < 0) return 0; s->b[s->len] = (unsigned char)(h * 16 + l); s->m[s->len] = 1; }
        s->len++; p += 2;
    }
    return s->len >= 8 && s->m[0];   /* must start with a real byte (the scan is indexed by first byte) */
}
static int ss_cmp(const SS_SIG *s, const unsigned char *p) {
    for (int i = 1; i < s->len; i++) if (s->m[i] && p[i] != s->b[i]) return 0;
    return 1;
}
/* is [a, a+n) readable? walks page ranges through ss_region() */
static int ss_ok(u64 a, u64 n) {
    u64 e = a + n;
    while (a < e) { u64 re = 0; if (!ss_region(a, &re) || re <= a) return 0; a = re; }
    return 1;
}
/* SS_COPY(dst, addr, n): copy game memory, returning 0 instead of faulting when it cannot be read.
   Inside the game this is ReadProcessMemory on ourselves; the offline test uses memcpy. */
#ifndef SS_COPY
#define SS_COPY(dst, addr, n) (memcpy((dst), (const void *)(uintptr_t)(addr), (n)), 1)
#endif
static u64 ss_q(u64 a) { u64 v = 0; return ss_ok(a, 8) && SS_COPY(&v, a, 8) ? v : 0; }
/* target of a rip-relative operand whose 4 displacement bytes are at 'at' and end the instruction */
static u64 ss_rel(u64 at) { int32_t d = 0; return ss_ok(at, 4) && SS_COPY(&d, at, 4) ? at + 4 + (int64_t)d : 0; }
static int ss_match_at(const char *pat, u64 a) {
    SS_SIG t; unsigned char tmp[SS_MAXLEN]; memset(&t, 0, sizeof t); t.pat = pat;
    if (!ss_parse(&t) || !ss_ok(a, (u64)t.len) || !SS_COPY(tmp, a, (size_t)t.len)) return 0;
    return tmp[0] == t.b[0] && ss_cmp(&t, tmp);
}
/* scan [a, e) through a private copy, 1 MB at a time (plus an overlap so a match can cross the boundary) */
#define SS_CHUNK (1u << 20)
static void ss_scan_run(u64 a, u64 e, SS_SIG *s, int n, const short *first, const short *next) {
    static unsigned char buf[SS_CHUNK + SS_MAXLEN]; (void)n;
    for (u64 c = a; c < e; c += SS_CHUNK) {
        u64 got = e - c; if (got > sizeof buf) got = sizeof buf;
        if (!SS_COPY(buf, c, (size_t)got)) continue;                 /* became unreadable: skip, never fault */
        u64 lim = got < SS_CHUNK ? got : SS_CHUNK;                    /* matches START only in the first 1 MB of the copy */
        for (u64 o = 0; o < lim; o++) {
            int i = first[buf[o]];
            for (; i >= 0; i = next[i]) {
                if (o + (u64)s[i].len > got || !ss_cmp(&s[i], buf + o)) continue;
                if (s[i].count++ == 0) s[i].hit = c + o;
            }
        }
    }
}
/* scan every executable section of the module at 'base'; returns 0 when the headers are not a PE image */
static int ss_scan_module(u64 base, SS_SIG *s, int n, u64 *size_out, u64 *stamp_out) {
    short first[256], next[S_COUNT];
    for (int i = 0; i < 256; i++) first[i] = -1;
    for (int i = 0; i < n; i++) { s[i].count = 0; s[i].hit = 0; if (!ss_parse(&s[i])) return 0; next[i] = first[s[i].b[0]]; first[s[i].b[0]] = (short)i; }
    static unsigned char hd[0x2000];
    if (!ss_ok(base, sizeof hd) || !SS_COPY(hd, base, sizeof hd)) return 0;
    const unsigned char *h = hd;
    if (h[0] != 'M' || h[1] != 'Z') return 0;
    uint32_t pe = *(const uint32_t *)(h + 0x3c);
    if (pe > 0x1000 || memcmp(h + pe, "PE\0\0", 4)) return 0;
    unsigned nsec = *(const uint16_t *)(h + pe + 6), opt = *(const uint16_t *)(h + pe + 20);
    if (stamp_out) *stamp_out = *(const uint32_t *)(h + pe + 8);
    u64 image = *(const uint32_t *)(h + pe + 24 + 56);
    if (size_out) *size_out = image;
    if (nsec > 96 || (u64)pe + 24 + opt + (u64)nsec * 40 > sizeof hd) return 0;
    const unsigned char *sec = h + pe + 24 + opt;
    for (unsigned k = 0; k < nsec; k++, sec += 40) {
        uint32_t vs = *(const uint32_t *)(sec + 8), va = *(const uint32_t *)(sec + 12), ch = *(const uint32_t *)(sec + 36);
        if (!(ch & 0x20000000) || !vs || (u64)va + vs > image) continue;       /* executable sections only, inside the image */
        u64 a = base + va, e = a + vs;
        while (a < e) {
            u64 re = 0;
            if (!ss_region(a, &re) || re <= a) { a = re > a ? re : a + 0x1000; continue; }   /* unreadable pages: skip */
            u64 run_end = re;
            while (run_end < e) { u64 r2 = 0; if (!ss_region(run_end, &r2) || r2 <= run_end) break; run_end = r2; }   /* join readable neighbours */
            if (run_end > e) run_end = e;
            ss_scan_run(a, run_end, s, n, first, next);
            a = run_end;
        }
    }
    return 1;
}

#define GS_FAIL(...) do { if (!g->why[0]) snprintf(g->why, sizeof g->why, __VA_ARGS__); ss_log("  not usable: " __VA_ARGS__); fail = 1; } while (0)
#define GS_SAME(what, a, b) do { if ((a) != (b)) GS_FAIL("%s: two places in the game disagree (%llx vs %llx)", what, (unsigned long long)(a), (unsigned long long)(b)); } while (0)
static int gs_in(const GS *g, u64 a) { return a >= g->base && a < g->base + g->size; }

/* Find everything. Returns 1 and sets g->ok only when every required item was found exactly once and all cross-checks agree. */
static int gs_resolve(GS *g, u64 base) {
    SS_SIG *s = ss_sigs; int fail = 0;
    memset(g, 0, sizeof *g); g->base = base;
    if (!ss_scan_module(base, s, S_COUNT, &g->size, &g->exe_stamp)) { GS_FAIL("could not read the game's program image"); return 0; }
    for (int i = 0; i < S_COUNT; i++) {
        if (s[i].count == 1) continue;
        if (s[i].required) GS_FAIL("%s: %s", s[i].name, s[i].count ? "found more than once" : "not found");
        else ss_log("  optional item missing: %s (%d matches)", s[i].name, s[i].count);
    }
    if (fail) return 0;

    /* registry global, pose service key, lookup function: two call sites + the function itself + three more readers */
    g->reg = ss_rel(s[S_CALLER].hit + 16); g->key_posesvc = ss_rel(s[S_CALLER].hit + 23); g->lookup = ss_rel(s[S_CALLER].hit + 28);
    GS_SAME("registry", g->reg, ss_rel(s[S_CALLER2].hit + 3));
    GS_SAME("registry", g->reg, ss_rel(s[S_CALLER2].hit + 31));
    GS_SAME("registry", g->reg, ss_rel(s[S_UPD].hit + 62));
    GS_SAME("registry", g->reg, ss_rel(s[S_START].hit + 69));
    GS_SAME("registry", g->reg, ss_rel(s[S_STATE].hit + 3));
    GS_SAME("pose service key", g->key_posesvc, ss_rel(s[S_CALLER2].hit + 10));
    GS_SAME("lookup function", g->lookup, ss_rel(s[S_CALLER2].hit + 15));
    GS_SAME("lookup function", g->lookup, s[S_LOOKUP].hit);
    if (!gs_in(g, g->reg) || !ss_ok(g->reg, 8)) GS_FAIL("registry address is outside the game image");
    if (!gs_in(g, g->key_posesvc)) GS_FAIL("pose service key is outside the game image");

    /* set-pose function */
    g->fn_pose = s[S_POSE].hit;
    GS_SAME("set-pose function", g->fn_pose, ss_rel(s[S_THUNK].hit + 10));
    if (s[S_POSE2C0].hit <= g->fn_pose || s[S_POSE2C0].hit > g->fn_pose + 0x400) GS_FAIL("set-pose function has a different shape");

    /* pose service vtable and the three slots the mod uses */
    g->svc_vtbl = ss_rel(s[S_DTOR].hit + 26);
    GS_SAME("pose service table", g->svc_vtbl, ss_rel(s[S_CTOR].hit + 13));
    if (!gs_in(g, g->svc_vtbl) || !ss_ok(g->svc_vtbl, 30 * 8)) GS_FAIL("pose service table is outside the game image");
    else {
        GS_SAME("pose service table slot 0", ss_q(g->svc_vtbl), s[S_DTOR].hit);
        u64 upd = ss_q(g->svc_vtbl + 23 * 8);
        if (upd != s[S_UPD].hit && !gs_in(g, upd)) GS_FAIL("the update slot is already taken by code outside the game (%llx) - another copy of this mod, or another mod, is hooked there", (unsigned long long)upd);
        else GS_SAME("pose service table slot 23 (update)", upd, s[S_UPD].hit);
        GS_SAME("pose service table slot 27 (start)", ss_q(g->svc_vtbl + 27 * 8), s[S_START].hit);
        GS_SAME("pose service table slot 28 (stop)", ss_q(g->svc_vtbl + 28 * 8), s[S_STOP].hit);
    }
    if (s[S_STATE].hit <= s[S_UPD].hit || s[S_STATE].hit > s[S_UPD].hit + 0x400) GS_FAIL("update function has a different shape");

    /* Animation vtable: three places must agree, and its slot 0 must be the small deleting wrapper around the destructor */
    g->vt_anim = ss_rel(s[S_ANIMDTOR].hit + 37);
    GS_SAME("animation table", g->vt_anim, ss_rel(s[S_ANIMCTOR].hit + 19));
    GS_SAME("animation table", g->vt_anim, ss_rel(s[S_ANIMCTOR2].hit + 16));
    if (!gs_in(g, g->vt_anim) || !ss_ok(g->vt_anim, 8)) GS_FAIL("animation table is outside the game image");
    else {
        u64 del = ss_q(g->vt_anim);
        if (!gs_in(g, del) || !ss_match_at("56 57 48 83 ec 28 89 d7 48 89 ce e8 ?? ?? ?? ?? 85 ff", del)) GS_FAIL("animation table slot 0 looks different");
        else GS_SAME("animation table slot 0", ss_rel(del + 12), s[S_ANIMDTOR].hit);
    }

    /* companion service vtable: constructor, its stop function at slot 28, the shape of its start function at slot 27 */
    g->svc1_vtbl = ss_rel(s[S_SVC1CTOR].hit + 16);
    if (!gs_in(g, g->svc1_vtbl) || !ss_ok(g->svc1_vtbl, 30 * 8)) GS_FAIL("companion service table is outside the game image");
    else {
        GS_SAME("companion service table slot 28 (stop)", ss_q(g->svc1_vtbl + 28 * 8), s[S_SVC1STOP].hit);
        u64 st = ss_q(g->svc1_vtbl + 27 * 8);
        if (!gs_in(g, st) || !ss_match_at("56 48 83 ec 20 48 89 ce e8 ?? ?? ?? ?? 48 89 f1 48 83 c4 20 5e e9 ?? ?? ?? ??", st)) GS_FAIL("companion service table slot 27 (start) looks different");
    }
    if (g->svc1_vtbl == g->svc_vtbl) GS_FAIL("companion service table is the pose service table");

    /* crash guard: the pattern is the exact prologue the guard unwinds; the faulting read is 0x1a bytes in */
    g->guard_fn = s[S_GUARD].hit; g->guard_rip = g->guard_fn + 0x1a; g->guard_ok = 1;

    /* research-only items */
    if (s[S_PDATA].count == 1) { u64 v = ss_rel(s[S_PDATA].hit + 12); if (gs_in(g, v)) g->vt_posedata = v; }
    if (s[S_GETCOMP].count == 1) g->getcomp = s[S_GETCOMP].hit;
    if (s[S_ANIMKEY].count == 1) {
        u64 k = ss_rel(s[S_ANIMKEY].hit + 19), f = ss_rel(s[S_ANIMKEY].hit + 24);
        if (g->getcomp && f == g->getcomp && gs_in(g, k)) g->key_animcomp = k; else g->getcomp = 0;
    } else g->getcomp = 0;
    g->research_ok = g->vt_posedata && g->getcomp && g->key_animcomp;

    g->ok = !fail;
    return g->ok;
}

/* the one build this was developed on: used ONLY for a log line saying whether the found addresses equal it (never as a fallback) */
static int gs_is_reference(const GS *g) {
    u64 b = g->base;
    return g->reg - b == 0xb71c318 && g->lookup - b == 0x6077270 && g->key_posesvc - b == 0xac9fac0 && g->svc_vtbl - b == 0x8be7610 &&
           g->svc1_vtbl - b == 0x8d5ade0 && g->fn_pose - b == 0x2a30320 && g->vt_anim - b == 0x8e5f6b8 && g->guard_fn - b == 0x4a87f0;
}
static int gs_research_is_reference(const GS *g) {
    u64 b = g->base;
    return g->vt_posedata - b == 0x8e8b598 && g->getcomp - b == 0x5767a40 && g->key_animcomp - b == 0xb5024b8;
}
#endif
