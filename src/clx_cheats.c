/* Cheats list (TS2): hold BACK (Switch: -) for half a second. A quick tap
 * of BACK still reaches the game (it is held back while the press might be a
 * hold, then sent on release). While the list is open the game gets no input:
 * up/down choose, A toggles, B or BACK close it.
 *
 * TS2's data (found 12-09 in the Linux harness, frame-timed memory dumps of
 * the first story level: shots, damage, death):
 *   0x4B2B80 + n * 0x1254   per-player HUD state, n = 0..3; +0x0C = the
 *                           health the HUD shows (a copy)
 *   [[0x4A1388]+0x1BC]      player 1's body: +0x19C = health (float, 40 at
 *                           the start of the first level, 0 = dead); hits go
 *                           through sub_00053330 (recomp_manual.c wraps it)
 *   [0x4BBA20]              player 1's character (also [0x356BC8])
 *     +0x400 + 4 * w        rounds in the clip of weapon w (int)
 *     +0xA00 + 4 * t        rounds in reserve of ammo type t (int)
 * God mode: hits on player 1 do no damage (sub_00053330 wrapper), and once
 * per game frame (clx_cheats_tick, from the view-angle wrapper) the health
 * is put back to the most seen in the level. Infinite ammo: every clip and
 * reserve slot is kept from going down, once per frame.
 * TSFP's list: work/tsfp_clx_cheats.c.orig; TC:NYC's: docs/tcny_clx_cheats.c.orig. */
#include "clx_settings.h"
#include "platform/overlay.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern ptrdiff_t g_xbox_mem_offset;

static volatile uint32_t *g32(uint32_t va)
{
    return (volatile uint32_t *)((uintptr_t)g_xbox_mem_offset + va);
}

/* Guest RAM: the XBE and its heap low, and the contiguous allocations the
 * Xbox hands out at 0x80000000 + physical (TSFP's controls object is there:
 * build 11/12's "NOT IN GAME" was this check missing them). */
static int valid(uint32_t va)
{
    return (va > 0x10000 && va < 0x07F00000u) || (va >= 0x80010000u && va < 0x84000000u);
}

static unsigned now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

/* Player 1's character, when a level is loaded. */
static uint32_t controls(void)
{
    uint32_t c;
    if (!g_xbox_mem_offset)
        return 0;
    c = *g32(0x4BBA20);
    return valid(c) ? c : 0;
}

/* Player 1's body (health +0x19C), or 0. */
static uint32_t body(void)
{
    uint32_t p, b;
    if (!g_xbox_mem_offset)
        return 0;
    p = *g32(0x4A1388);
    if (!valid(p))
        return 0;
    b = *g32(p + 0x1BC);
    return valid(b) ? b : 0;
}

static int in_game(void)
{
    return controls() != 0;
}

/* ── The cheats ───────────────────────────────────────────────────── */

static int s_god, s_ammo;
static float s_hmax;
static uint32_t s_char;
static uint32_t s_slot[2][48];          /* clip and reserve slots seen last frame */

static const char *do_god(void)
{
    s_god = !s_god;
    s_hmax = 0.0f;
    printf("[cheat] god mode %s\n", s_god ? "on" : "off");
    return s_god ? "ON" : "OFF";
}

static const char *do_ammo(void)
{
    s_ammo = !s_ammo;
    s_char = 0;
    printf("[cheat] infinite ammo %s\n", s_ammo ? "on" : "off");
    return s_ammo ? "ON" : "OFF";
}

static const char *do_refill(void)
{
    volatile float *h;
    if (!in_game())
        return "NOT IN A LEVEL";
    if (!body())
        return "NOT IN A LEVEL";
    h = (volatile float *)g32(body() + 0x19C);
    if (*h > 0.0f && *h < 40.0f)
        *h = 40.0f;
    return "DONE";
}

int clx_cheat_god(void) { return s_god; }

/* Once per game frame (recomp_manual.c, sub_00148EC0). */
void clx_cheats_tick(void)
{
    uint32_t c = controls();
    int k, i;
    static int autoon = -1;
    if (autoon < 0) {
        const char *e = getenv("CLX_CHEAT_AUTO");
        autoon = e && *e == '1';
        if (autoon) {
            s_god = s_ammo = 1;
            printf("[cheat] god mode and infinite ammo on (CLX_CHEAT_AUTO=1)\n");
        }
    }
    if (!c || (!s_god && !s_ammo))
        return;
    if (s_god && body()) {
        volatile float *h = (volatile float *)g32(body() + 0x19C);
        float v = *h;
        if (v > s_hmax && v < 1000.0f)
            s_hmax = v;                  /* full health of this level, as seen */
        if (v > 0.0f && v < s_hmax)
            *h = s_hmax;
    }
    if (s_ammo) {
        if (c != s_char) {               /* new level: take the slots as they are */
            s_char = c;
            for (k = 0; k < 2; k++)
                for (i = 0; i < 48; i++)
                    s_slot[k][i] = *g32(c + (k ? 0xA00u : 0x400u) + 4u * i);
            return;
        }
        for (k = 0; k < 2; k++)
            for (i = 0; i < 48; i++) {
                volatile uint32_t *q = g32(c + (k ? 0xA00u : 0x400u) + 4u * i);
                uint32_t v = *q, was = s_slot[k][i];
                if (v < was && was < 1000u)
                    *q = was;            /* a shot or a reload: put it back */
                else
                    s_slot[k][i] = v;    /* a pickup or a new weapon */
            }
    }
}

/* ── Probe: what changed between two presses ───────────────────────── */

#define PR_MAX 40
static struct { uint32_t va, size; char name[24]; uint32_t *data; } s_pr[PR_MAX];
static int s_npr, s_probe_no;

static void pr_add(uint32_t va, uint32_t size, const char *name)
{
    int i;
    if (!valid(va) || s_npr >= PR_MAX)
        return;
    for (i = 0; i < s_npr; i++)
        if (s_pr[i].va == va)
            return;
    s_pr[s_npr].va = va;
    s_pr[s_npr].size = size;
    snprintf(s_pr[s_npr].name, sizeof s_pr[s_npr].name, "%s", name);
    s_pr[s_npr].data = (uint32_t *)malloc(size);
    if (!s_pr[s_npr].data)
        return;
    memcpy(s_pr[s_npr].data, (const void *)g32(va), size);
    s_npr++;
}

static void pr_free(void)
{
    int i;
    for (i = 0; i < s_npr; i++)
        free(s_pr[i].data);
    s_npr = 0;
}

static const char *do_snapshot(void)
{
    uint32_t c = controls(), pl, ch, o;
    char nm[24];
    if (!c || !valid(pl = *g32(c + 0x14))) {
        /* Build 12: [0x7B0C7C] is empty in play (HW run 12). The game's
         * entity table [0x72F5E8] (0x2E8 bytes each, handle >> 22 = index)
         * and the heap objects its first 256 entries point at (+0x7C,
         * +0x80) instead. */
        uint32_t t = *g32(0x72F5E8), i;
        if (!valid(t))
            return "NO ENTITIES";
        pr_free();
        pr_add(t, 256 * 0x2E8, "entities");
        for (i = 0; i < 256 && s_npr < PR_MAX; i++) {
            uint32_t e = t + i * 0x2E8, k;
            for (k = 0x7C; k <= 0x80; k += 4) {
                uint32_t v = *g32(e + k);
                if (valid(v) && v > 0x89CD60u) {
                    snprintf(nm, sizeof nm, "ent%u+%X", i, k);
                    pr_add(v, 0x800, nm);
                }
            }
        }
        s_probe_no++;
        printf("[probe] snapshot %d: entity table %08X, %d regions\n", s_probe_no, t, s_npr);
        return "TAKEN";
    }
    pr_free();
    pr_add(c, 0x1800, "ctl");
    pr_add(pl, 0x1000, "player");
    ch = *g32(pl + 0x7C);
    pr_add(ch, 0x1000, "char");
    /* What the player points at (inventory, health parts...): heap objects,
     * not the XBE's own code and data. */
    for (o = 0; o < 0x400 && s_npr < PR_MAX; o += 4) {
        uint32_t v = *g32(pl + o);
        if (valid(v) && v != c && v != pl && v != ch && v > 0x89CD60u) {
            snprintf(nm, sizeof nm, "player+%X", o);
            pr_add(v, 0x400, nm);
        }
    }
    s_probe_no++;
    printf("[probe] snapshot %d: ctl %08X player %08X char %08X, %d regions\n",
           s_probe_no, c, pl, ch, s_npr);
    return "TAKEN";
}

static int plausible_float(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return isfinite(f) && (u == 0 || (fabsf(f) > 1e-6f && fabsf(f) < 1e6f));
}

static const char *do_compare(void)
{
    int i, lines = 0, changed = 0;
    if (!s_npr)
        return "SNAPSHOT FIRST";
    printf("[probe] compare with snapshot %d (positions and timers change too):\n", s_probe_no);
    for (i = 0; i < s_npr; i++) {
        uint32_t o, n = s_pr[i].size / 4;
        for (o = 0; o < n; o++) {
            uint32_t a = s_pr[i].data[o], b = g32(s_pr[i].va)[o];
            float fa, fb;
            if (a == b)
                continue;
            changed++;
            if (lines >= 250)
                continue;
            memcpy(&fa, &a, 4);
            memcpy(&fb, &b, 4);
            if (plausible_float(a) && plausible_float(b) && (a > 0xFFFF || b > 0xFFFF))
                printf("[probe] %s %08X +%03X  %.4f -> %.4f\n", s_pr[i].name, s_pr[i].va, o * 4,
                       (double)fa, (double)fb);
            else
                printf("[probe] %s %08X +%03X  %d -> %d (%08X -> %08X)\n", s_pr[i].name,
                       s_pr[i].va, o * 4, (int)a, (int)b, a, b);
            lines++;
        }
        memcpy(s_pr[i].data, (const void *)g32(s_pr[i].va), s_pr[i].size);
    }
    printf("[probe] %d dwords changed (%d logged); snapshot renewed\n", changed, lines);
    s_probe_no++;
    return "LOGGED";
}

/* ── Zoom (gyro) ────────────────────────────────────────────────────
 * R3 zooms the weapon in TSFP; the gyro aims only while zoomed
 * (recomp_manual.c). The game's own zoom state is not known yet, so each
 * R3 press (button bit 0x80) toggles it here; CLX_GYRO_ZOOM=0 = always. */
static int s_zoom[CLX_PADS];

int clx_gyro_zoomed(unsigned pad) { return pad < CLX_PADS && s_zoom[pad]; }

/* Build 13: the Switch's L (the Xbox White button, report byte 9) toggles
 * it too, as the user asked. */
static void zoom_track(int dev, const unsigned char *r)
{
    static int was_r3[CLX_PADS], was_l[CLX_PADS];
    int r3 = (r[2] & 0x80) != 0, l = r[9] > 0x80;
    if ((r3 && !was_r3[dev]) || (l && !was_l[dev])) {
        s_zoom[dev] = !s_zoom[dev];
        printf("[gyro] pad %d %s: zoom %s\n", dev + 1, r3 && !was_r3[dev] ? "R3" : "L", s_zoom[dev] ? "on (gyro aims)" : "off");
    }
    was_r3[dev] = r3;
    was_l[dev] = l;
}

/* ── The list ─────────────────────────────────────────────────────── */

typedef struct {
    const char *label;
    const char *(*run)(void);
} Cheat;

static const Cheat k_cheats[] = {
    { "GOD MODE",                          do_god },
    { "INFINITE AMMO",                     do_ammo },
    { "REFILL HEALTH",                     do_refill },
};
#define NCHEATS ((int)(sizeof k_cheats / sizeof k_cheats[0]))

static int s_open, s_sel;
static const char *s_msg;
static int s_msg_row = -1;

int clx_cheats_is_open(void) { return s_open; }

static void paint(void)
{
    const int sc = 2, lh = 20, w = 580, x0 = (OVL_W - w) / 2;
    const int h = 40 + NCHEATS * lh + 28, y0 = (OVL_H - h) / 2;
    const uint32_t white = OVL_RGBA(235, 235, 235, 255), grey = OVL_RGBA(150, 150, 160, 255);
    const uint32_t gold = OVL_RGBA(255, 210, 60, 255), green = OVL_RGBA(120, 230, 120, 255);
    int i;

    ovl_begin();
    ovl_rect(x0, y0, w, h, OVL_RGBA(14, 16, 24, 225));
    ovl_rect(x0, y0, w, 2, gold);
    ovl_text(x0 + (w - ovl_text_width(3, "CHEATS")) / 2, y0 + 10, 3, gold, "CHEATS");
    for (i = 0; i < NCHEATS; i++) {
        int y = y0 + 40 + i * lh;
        uint32_t c = i == s_sel ? gold : white;
        if (i == s_sel)
            ovl_rect(x0 + 6, y - 3, w - 12, lh, OVL_RGBA(60, 64, 96, 255));
        ovl_text(x0 + 16, y, sc, c, k_cheats[i].label);
        {   /* the toggles always show their state */
            const char *st = k_cheats[i].run == do_god ? (s_god ? "ON" : "OFF")
                           : k_cheats[i].run == do_ammo ? (s_ammo ? "ON" : "OFF")
                           : (i == s_msg_row ? s_msg : NULL);
            if (st)
                ovl_text(x0 + w - 20 - ovl_text_width(sc, st), y, sc,
                         !strcmp(st, "OFF") ? grey : green, st);
        }
    }
    ovl_text(x0 + 16, y0 + h - 20, 1, grey, "UP/DOWN CHOOSE   A APPLY   B CLOSE");
    ovl_publish(1);
}

/* The note, as in Sims3-NX: a small dark rounded card bottom left with
 * "HOLD (-) FOR CHEATS", outside levels only, for 1 minute from when it
 * first shows, or until the list is opened; then never again. */
static int s_hint_shown, s_hint_done;

static void round_rect(int x, int y, int w, int h, int r, uint32_t c)
{
    int i;
    for (i = 0; i < h; i++) {
        int dy = i < r ? r - i : i >= h - r ? i - (h - r - 1) : 0, dx = 0;
        if (dy)
            while ((dx + 1) * (dx + 1) + dy * dy <= r * r)
                dx++;
        else
            dx = r;
        ovl_rect(x + r - dx, y + i, w - 2 * (r - dx), 1, c);
    }
}

static void disc(int cx, int cy, int r, uint32_t c)
{
    int dy;
    for (dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r)
            dx++;
        ovl_rect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}

static void hint_tick(void)
{
    static unsigned first;
    unsigned now = now_ms();
    int want;
    if (!s_hint_done && (s_open || (first && (int)(now - first) >= 60000))) {
        s_hint_done = 1;
        printf("[cheat] hint done\n");
    }
    want = !s_hint_done && g_xbox_mem_offset && !in_game() && !s_open && !clx_menu_is_open()
           && !clx_prompt_is_on();
    if (want && !s_hint_shown) {
        const uint32_t card = OVL_RGBA(18, 26, 40, 230), grey = OVL_RGBA(165, 178, 196, 255);
        const uint32_t white = OVL_RGBA(245, 247, 250, 255), key = OVL_RGBA(90, 104, 128, 255);
        const char *label = "FOR CHEATS";
        int w = 7 + ovl_text_width(1, "HOLD") + 4 + 11 + 4 + ovl_text_width(1, label) + 7;
        int x = 12, y = OVL_H - 28, tx = x + 7;
        ovl_begin();
        round_rect(x, y, w, 15, 4, card);
        ovl_text(tx, y + 4, 1, grey, "HOLD");
        tx += ovl_text_width(1, "HOLD") + 4;
        disc(tx + 5, y + 7, 5, key);
        ovl_text(tx + 5 - ovl_text_width(1, "-") / 2, y + 4, 1, white, "-");
        tx += 11 + 4;
        ovl_text(tx, y + 4, 1, white, label);
        ovl_publish(1);
        s_hint_shown = 1;
        if (!first)
            first = now | 1;
        printf("[cheat] hint shown\n");
    } else if (!want && s_hint_shown) {
        if (!s_open && !clx_menu_is_open() && !clx_prompt_is_on())
            ovl_publish(0);
        s_hint_shown = 0;
    }
}

/* ── Watch (CLX_PROBE=1): health and ammo while playing ─────────────
 * Four times a second the controls object, the player, its character and
 * the heap objects the character's first 0x400 bytes point at are compared
 * with the last copy. A dword that changes rarely (at most 40 times so far)
 * and goes down is logged: a float drop when the player is hit is health, an
 * integer that falls by 1..20 when firing is ammo. "[watch]" lines, 600 at
 * most. The regions are rebuilt whenever the player object changes. */
#define W_MAX 24
static struct { uint32_t va, size; char name[20]; uint32_t *last; uint8_t *changes; } s_w[W_MAX];
static int s_nw;
static uint32_t s_w_player;

static void w_add(uint32_t va, uint32_t size, const char *name)
{
    int i;
    if (!valid(va) || s_nw >= W_MAX)
        return;
    for (i = 0; i < s_nw; i++)
        if (s_w[i].va == va)
            return;
    s_w[s_nw].last = (uint32_t *)malloc(size);
    s_w[s_nw].changes = (uint8_t *)calloc(size / 4, 1);
    if (!s_w[s_nw].last || !s_w[s_nw].changes) {
        free(s_w[s_nw].last);
        free(s_w[s_nw].changes);
        return;
    }
    s_w[s_nw].va = va;
    s_w[s_nw].size = size;
    snprintf(s_w[s_nw].name, sizeof s_w[s_nw].name, "%s", name);
    memcpy(s_w[s_nw].last, (const void *)g32(va), size);
    s_nw++;
}

static void watch_tick(void)
{
    static unsigned next;
    static int lines;
    unsigned now = now_ms();
    uint32_t c, pl, ch, o;
    int i;
    if ((int)(now - next) < 0 || lines >= 600)
        return;
    next = now + 250;
    c = controls();
    pl = c ? *g32(c + 0x14) : 0;
    if (!valid(pl))
        return;
    if (pl != s_w_player) {
        char nm[20];
        for (i = 0; i < s_nw; i++) {
            free(s_w[i].last);
            free(s_w[i].changes);
        }
        s_nw = 0;
        s_w_player = pl;
        ch = *g32(pl + 0x7C);
        w_add(c, 0x1800, "ctl");
        w_add(pl, 0x1000, "player");
        w_add(ch, 0x1000, "char");
        for (o = 0; valid(ch) && o < 0x400 && s_nw < W_MAX; o += 4) {
            uint32_t v = *g32(ch + o);
            if (valid(v) && v != c && v != pl && v != ch && (v > 0x89CD60u)) {
                snprintf(nm, sizeof nm, "char+%X", o);
                w_add(v, 0x400, nm);
            }
        }
        printf("[watch] ctl %08X player %08X char %08X: %d regions\n", c, pl, ch, s_nw);
        lines++;
        return;
    }
    for (i = 0; i < s_nw; i++) {
        uint32_t n = s_w[i].size / 4;
        for (o = 0; o < n; o++) {
            uint32_t a = s_w[i].last[o], b = g32(s_w[i].va)[o];
            float fa, fb;
            int down;
            if (a == b)
                continue;
            s_w[i].last[o] = b;
            if (s_w[i].changes[o] < 255)
                s_w[i].changes[o]++;
            if (s_w[i].changes[o] > 40 || lines >= 600)
                continue;
            memcpy(&fa, &a, 4);
            memcpy(&fb, &b, 4);
            if (plausible_float(a) && plausible_float(b) && (a > 0xFFFF || b > 0xFFFF))
                down = fb < fa && fa > 0.0f;
            else
                down = (int32_t)b < (int32_t)a && (int32_t)a - (int32_t)b <= 20 && (int32_t)a <= 10000;
            if (!down)
                continue;
            lines++;
            if (plausible_float(a) && plausible_float(b) && (a > 0xFFFF || b > 0xFFFF))
                printf("[watch] %s %08X +%03X  %.4f -> %.4f (change %u)\n", s_w[i].name, s_w[i].va,
                       o * 4, (double)fa, (double)fb, s_w[i].changes[o]);
            else
                printf("[watch] %s %08X +%03X  %d -> %d (change %u)\n", s_w[i].name, s_w[i].va,
                       o * 4, (int)a, (int)b, s_w[i].changes[o]);
        }
    }
}

/* Called for every pad report before the settings menu sees it. Returns 1
 * when it used the report (the list is open). Any pad opens and drives the
 * list: with the Joy-Cons on the console, a Pro Controller is player 2 (HW
 * 12-10). Button state is per pad, and so is the gyro toggle. */
int clx_cheats_hook(int dev, unsigned char *r, unsigned host)
{
    static int holding[CLX_PADS], pulse[CLX_PADS];
    static unsigned prev[CLX_PADS], down_at[CLX_PADS], rep_at[CLX_PADS];
    unsigned b = host | r[2] | (unsigned)r[3] << 8, now = now_ms(), edge;
    int16_t ly = (int16_t)(r[14] | r[15] << 8), ry = (int16_t)(r[18] | r[19] << 8);

    static int cheats = -1, probe = -1;

    (void)do_snapshot; (void)do_compare;
    if (!s_open && !clx_menu_is_open())
        zoom_track(dev, r);
    if (probe < 0) {
        const char *e = getenv("CLX_PROBE");
        probe = e && *e == '1';
        if (probe)
            printf("[watch] on: falling values in the player's objects are logged\n");
    }
    if (probe && dev == 0)
        watch_tick();
    /* TS2 build 09: the list and its "HOLD (-) FOR CHEATS" note are on;
     * CLX_CHEATS=0 in clx_env.txt turns them off. */
    if (cheats < 0) {
        const char *e = getenv("CLX_CHEATS");
        cheats = !(e && *e == '0');      /* TS2 build 09: on by default */
        printf("[cheat] list %s\n", cheats ? "on (hold -)" : "off (CLX_CHEATS=0)");
    }
    if (!cheats)
        return 0;
    if (dev == 0)
        hint_tick();

    if (ly > 16000 || ry > 16000) b |= 0x01;
    if (ly < -16000 || ry < -16000) b |= 0x02;
    if (r[4] > 0x80) b |= 0x10000;
    if (r[5] > 0x80) b |= 0x20000;
    edge = b & ~prev[dev];
    prev[dev] = b;

    if (!s_open) {
        if (clx_menu_is_open())
            return 0;
        /* A finished tap: send BACK on to the game for a few polls. */
        if (pulse[dev] > 0) {
            pulse[dev]--;
            r[2] |= 0x20;
            return 0;
        }
        if ((edge & 0x20) && !(b & 0x10)) {        /* BACK alone: maybe a hold */
            holding[dev] = 1;
            down_at[dev] = now;
        }
        if (holding[dev]) {
            if (b & 0x10) {                        /* + too: the settings combo */
                holding[dev] = 0;
                return 0;
            }
            if (!(b & 0x20)) {                     /* released early: a tap */
                holding[dev] = 0;
                pulse[dev] = 6;
                r[2] |= 0x20;
                return 0;
            }
            r[2] &= (unsigned char)~0x20;          /* still deciding */
            if ((int)(now - down_at[dev]) < 500)
                return 0;
            memset(holding, 0, sizeof holding);
            s_open = 1;
            s_msg = NULL;
            s_msg_row = -1;
            rep_at[dev] = now + 350;
            paint();
            printf("[cheat] list open (pad %d)\n", dev + 1);
            return 1;
        }
        return 0;
    }

    /* Open: the game sees nothing. BACK's own release must not close it. */
    if ((edge & 0x20) || (edge & 0x20000)) {
        s_open = 0;
        ovl_publish(0);
        printf("[cheat] list closed\n");
    } else {
        int dir = 0;
        if (edge & 0x03)
            rep_at[dev] = now + 350;
        else if ((b & 0x03) && (int)(now - rep_at[dev]) >= 0) {
            edge |= b & 0x03;
            rep_at[dev] = now + 120;
        }
        if (edge & 0x01) dir = -1;
        if (edge & 0x02) dir = 1;
        if (dir) {
            s_sel = (s_sel + dir + NCHEATS) % NCHEATS;
            paint();
        }
        if (edge & 0x10000) {
            s_msg = k_cheats[s_sel].run();
            s_msg_row = s_sel;
            paint();
        }
    }
    memset(r + 2, 0, 18);
    return 1;
}
