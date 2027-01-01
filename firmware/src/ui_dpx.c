/* SPDX-License-Identifier: GPL-3.0-only
 * DATAPHYSIX bridge (2026 Nicolas Borne / Claude): the bridge screen's header, its BEND page and what decides what is painted
 * again. Included from ui_draw.c; the step pages' cells are dpx_draw_cell there.
 *
 * The BEND page (2026-12-30, the author: "it still looks like an oscilloscope, I want to clearly see the pattern of the bend
 * as it plays, it has to be fun"): a roller coaster. The whole phrase stands on the screen from the start (the script sends
 * its shape ahead, dpx_bridge.c CC50..53): the rail, one pillar per beat down to the ground, thick ones on the bar lines. A
 * little car with a face rides it at the playing position. What has been ridden is solid, what is to come is a pale screen,
 * so the eye reads at once where the phrase is and what is about to happen. The number at the top is the bend now, in
 * semitones, with the note it gives. The height is the phrase's own: a drift of 2 semitones fills the screen as well as a
 * dive of 24, the marks at the right say which. The graph is painted DPX_FPS times a second, the rest only when it changes. */
#define DPX_FPS 30u
#define BG_Y 34                                     /* the graph: rows 34..205 in two strips, the footer below it */
#define BG_H 172
#define BG_X0 6
#define BG_W 228
static int32_t dpx_shape16(uint32_t x16)            /* the shape at 0..DPX_PTS-1 in 1/16 points: value - 64, in 1/16 */
{
    uint32_t i = x16 >> 4, f = x16 & 15u;
    int32_t a, b;
    if (i >= DPX_PTS - 1u)
        return ((int32_t)dpx.shape[DPX_PTS - 1u] - 64) * 16;
    a = (int32_t)dpx.shape[i] - 64;
    b = (int32_t)dpx.shape[i + 1u] - 64;
    if (b - a > 24 || a - b > 24)                   /* a jump, not a slope: the rail steps */
        return (f < 8u ? a : b) * 16;
    return a * 16 + (b - a) * (int32_t)f;
}
static uint32_t dpx_phase_now(void)                 /* the position now, 0..16383: the last one received, carried on at the tempo */
{
    static uint32_t n, t;
    uint32_t dt, add;
    if (dpx.phase_n != n) {
        n = dpx.phase_n;
        t = fm1_ms;
    }
    dt = fm1_ms - t;
    if (dt > 120u)                                  /* stopped, or the messages stopped: it stays where it is */
        dt = 0;
    add = dpx.len2 ? dt * dpx.bpm * 16384u / (30000u * dpx.len2) : 0u;
    return (dpx.phase + add) & 16383u;
}
static int32_t dpx_tenths(int32_t v, int phrase)    /* value - 64 as tenths of a semitone: of the shape, or of the whole range */
{
    int32_t t = v * (phrase ? (int32_t)dpx.peak : (int32_t)(dpx.range ? dpx.range : 24u) * 10);
    return (t + (t >= 0 ? 31 : -31)) / 63;
}
static void dpx_semis(char *b, uint32_t sz, int32_t t)   /* "+7", "-0.5" */
{
    int32_t a;
    a = t < 0 ? -t : t;
    if (a >= 30)                                    /* a tenth only matters for small bends */
        a = (a + 5) / 10 * 10;
    b[0] = 0;
    if (a)
        str_cpy(b, t < 0 ? "-" : "+", sz);
    fmt_int(b + str_len(b), a / 10);
    if (a % 10) {
        str_cpy(b + str_len(b), ".", sz - str_len(b));
        fmt_int(b + str_len(b), a % 10);
    }
}
static void dpx_disc(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c)
{
    int32_t y, x;
    for (y = -ry; y <= ry; y++) {
        for (x = rx; x > 0 && x * x * ry * ry + y * y * rx * rx > rx * rx * ry * ry; x--)
            ;
        cv_rect(cx - x, cy + y, 2 * x + 1, 1, c);
    }
}
static int32_t dpx_div(int32_t n, int32_t d) { return (n + (n >= 0 ? d / 2 : -(d / 2))) / d; }
static int32_t dpx_tri_i32(int32_t ms, int32_t period, int32_t amp)  /* a triangle wave, -amp..+amp, period ms long */
{
    int32_t half = period / 2, ph = ms % period, t;
    if (ph < 0)
        ph += period;
    t = ph - half;                                  /* -half..+half */
    return dpx_div((t < 0 ? -t : t) * 2 * amp, half) - amp;
}
/* ph 0..16383, vnow the bend now (value - 64), speed its change since the last picture; live 0 off, 1 BEND, 2 LFO, 3 freehand */
static void dpx_bend_graph(uint32_t ph, int32_t vnow, int32_t speed, uint32_t live)
{
    static int16_t py[240];
    uint32_t strip, k, beats = dpx.len2 / 2u, div = 1u;
    int32_t x, lo = 0, hi = 0, num, den, y0, cy, top = 36, ground = BG_H - 5;
    int32_t px = BG_X0 + (int32_t)(ph * (uint32_t)BG_W / 16384u);
    int phrase = dpx.shape_kind && live != 3u, ridden = live == 1u || live == 2u;
    char b[12];
    for (k = 0; k < DPX_PTS && phrase; k++) {
        int32_t v = (int32_t)dpx.shape[k] - 64;
        lo = v < lo ? v : lo;
        hi = v > hi ? v : hi;
    }
    if (!phrase) {                                  /* freehand (the PITCH knob, a random LFO): the whole range */
        lo = -63;
        hi = 63;
    }
    if (hi - lo < 4)
        hi = lo + 4;
    num = ground - 16 - top;                        /* the lowest point stays above the ground, the highest under the number */
    den = hi - lo;
    y0 = top + dpx_div(hi * num, den);
    for (x = 0; x < 240; x++) {
        int32_t v16 = !phrase || x < BG_X0 || x > BG_X0 + BG_W ? 0
                          : dpx_shape16((uint32_t)(x - BG_X0) * (DPX_PTS - 1u) * 16u / (uint32_t)BG_W);
        py[x] = (int16_t)(y0 - dpx_div(v16 * num, den * 16));
    }
    while (beats / div > 16u)
        div *= 2u;
    cy = phrase && ridden ? py[px] : y0 - dpx_div(vnow * num, den);
    for (strip = 0; strip < 2u; strip++) {
        cv_begin_at(240, BG_H / 2, strip * (BG_H / 2), C_BG);
        cv_oy = -(int32_t)strip * (BG_H / 2);
        if (phrase)
            for (x = BG_X0; x <= BG_X0 + BG_W; x++) {                 /* the hill: ridden solid, to come pale */
                int32_t y = py[x], q;
                if (ridden && x <= px)
                    cv_rect(x, y, 1, ground - y, C_INK);
                else if (!(x & 1))
                    for (q = (y + 3) & ~3; q < ground; q += 4)
                        cv_rect(x, q + (x & 2), 1, 1, C_INK);
            }
        for (x = BG_X0; x <= BG_X0 + BG_W; x += 6)                    /* no bend: a dashed line across */
            cv_rect(x, y0, 3, 1, ridden && phrase && x <= px ? C_BG : C_INK);
        for (k = 0; k <= beats && phrase; k += div) {                 /* a pillar a beat, thick on the bars */
            int32_t bx = BG_X0 + (int32_t)(k * 2u * (uint32_t)BG_W / (dpx.len2 ? dpx.len2 : 1u)), bar = (k & 3u) == 0u;
            if (bx > BG_X0 + BG_W)
                break;
            cv_rect(bx - bar, py[bx], 1 + bar, ground - py[bx], ridden && bx < px ? C_BG : C_INK);
        }
        cv_rect(0, ground, 240, 2, C_INK);
        for (x = BG_X0 + 1; x <= BG_X0 + BG_W && phrase; x++) {       /* the rail, 3 px; a jump is a wall */
            int32_t a = py[x - 1] < py[x] ? py[x - 1] : py[x], z = py[x - 1] < py[x] ? py[x] : py[x - 1];
            cv_rect(x, a - 1, 1, z - a + 3, C_INK);
        }
        for (k = 0; k < 2u && phrase; k++) {                          /* the marks: its top and bottom, in semitones */
            int32_t v = k ? lo : hi, y = y0 - dpx_div(v * num, den), w;
            if (v < 2 && v > -2)
                continue;
            dpx_semis(b, sizeof b, dpx_tenths(v, 1));
            w = md_text_w(&MD_F3, 1u, b) + 6;
            y = k ? y + 5 : y - 14;
            if (y > ground - 13)
                y = ground - 13;
            cv_rect(238 - w, y, w, 11, C_INK);
            md_text(241 - w, y + 2, &MD_F3, 1u, b, C_BG);
        }
        if (live) {                                                   /* the car */
            int32_t sp = speed < 0 ? -speed : speed, rx = 10, ry = 10, bx = phrase ? px : 120, up, e;
            if (sp > 1) {                                             /* it stretches as it goes up or down */
                ry += sp > 10 ? 5 : sp / 2;
                rx -= sp > 10 ? 3 : sp / 4;
            }
            bx = bx < 13 ? 13 : bx > 226 ? 226 : bx;
            up = cy - ry - 1;
            if (vnow > 0 ? hi > 6 && vnow * 100 > hi * 93 : lo < -6 && vnow * 100 < lo * 93)  /* right at the top, or the bottom */
                for (k = 0; k < 8u; k++) {
                    static const int8_t R[8][2] = {{0, -4}, {3, -3}, {4, 0}, {3, 3}, {0, 4}, {-3, 3}, {-4, 0}, {-3, -3}};
                    int32_t q = 4 + (int32_t)((fm1_ms / 70u) & 1u);
                    cv_line(bx + R[k][0] * q, up + R[k][1] * q, bx + R[k][0] * (q + 2), up + R[k][1] * (q + 2), C_INK);
                }
            dpx_disc(bx, up, rx + 3, ry + 3, C_BG);
            dpx_disc(bx, up, rx + 1, ry + 1, C_INK);
            dpx_disc(bx, up, rx - 1, ry - 1, C_BG);
            e = speed > 0 ? -2 : speed < 0 ? 2 : 0;                   /* it looks where it is going */
            cv_rect(bx - 3, up - 3 + e, 2, 4, C_INK);
            cv_rect(bx + 2, up - 3 + e, 2, 4, C_INK);
            if (sp > 3)                                               /* and shouts when it goes fast */
                dpx_disc(bx, up + 5 + (e > 0 ? 1 : 0), 2, sp > 8 ? 3 : 2, C_INK);
            else
                cv_rect(bx - 2, up + 5, 5, 1, C_INK);
        }
        if ((dpx.mode & 8u) && ((fm1_ms / 180u) & 1u)) {              /* another phrase waits for the next bar */
            cv_rect(194, 4, 42, 15, C_INK);
            md_text(215 - md_text_w(&MD_F3, 1u, "NEXT") / 2, 8, &MD_F3, 1u, "NEXT", C_BG);
        }
        if (!live) {                                                  /* off: how to start it */
            const char *t = "ENV = BEND ON";
            int32_t w = md_text_w(&MD_F3, 2u, t);
            cv_rect(120 - w / 2 - 8, 6, w + 16, 24, C_INK);
            md_text(120 - w / 2, 11, &MD_F3, 2u, t, C_BG);
        } else {                                                      /* the bend now, big, and the note it gives */
            dpx_semis(b, sizeof b, dpx_tenths(vnow, phrase));
            md_text(6, 5, &MD_F3, 3u, b, C_INK);
            if (dpx.root_ok) {
                int32_t t = dpx_tenths(vnow, phrase), n = (int32_t)dpx.root_pc + 120 + (t + (t >= 0 ? 4 : -4)) / 10;
                int32_t w = md_text_w(&MD_F3, 2u, N_NOTE[(uint32_t)n % 12u]);
                cv_rect(92, 5, w + 10, 19, C_INK);
                md_text(97, 8, &MD_F3, 2u, N_NOTE[(uint32_t)n % 12u], C_BG);
            }
        }
        cv_oy = 0;
        cv_blit(0, BG_Y + strip * (BG_H / 2));
    }
}
static uint32_t dpx_mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
/* a value under its name, in the knob's 58 px: twice the size when it fits ("C", "50%"), on one line, or on two when it is
 * long, cut to fit */
static void dpx_knob_value(int32_t x, const char *v)
{
    char a[16], b[16];
    uint32_t i, sp = 0;
    int32_t n;
    if (md_text_w(&MD_F3, 2u, v) <= 58) {
        md_text(x + 30 - md_text_w(&MD_F3, 2u, v) / 2, 17, &MD_F3, 2u, v, C_INK);
        return;
    }
    b[0] = 0;
    if (md_text_w(&MD_F3, 1u, v) > 58)
        for (i = 1; v[i]; i++)
            if (v[i] == ' ')
                sp = i;
    str_cpy(a, v, sp ? (sp + 1u < sizeof a ? sp + 1u : sizeof a) : sizeof a);
    if (sp)
        str_cpy(b, v + sp + 1u, sizeof b);
    for (n = (int32_t)str_len(a); n > 0 && md_text_w(&MD_F3, 1u, a) > 58;)
        a[--n] = 0;
    for (n = (int32_t)str_len(b); n > 0 && md_text_w(&MD_F3, 1u, b) > 58;)
        b[--n] = 0;
    md_text(x + 30 - md_text_w(&MD_F3, 1u, a) / 2, b[0] ? 16 : 20, &MD_F3, 1u, a, C_INK);
    if (b[0])
        md_text(x + 30 - md_text_w(&MD_F3, 1u, b) / 2, 25, &MD_F3, 1u, b, C_INK);
}
static uint32_t dpx_bend_style_i(void) { return ((uint32_t)dpx.bend_style * (RC_NBEND - 1u) + 63u) / 127u; }
/* the four knobs under every page, as they stand (2026-12-30: only the BEND page had them): a name on a dark bar, the
 * value below */
static void dpx_footer(int bend)
{
    static const char *const LB[4] = {"STYLE", "AMPL", "LONG", "SURPR"};
    static const char *const LP[4] = {"ROOT", "PLAYER", "SUIVI", "JOUEUR"};
    uint32_t k, m = rc.mach;
    char b[16], t[10];
    cv_begin(240, 34, C_BG);
    cv_oy = 0;
    for (k = 0; k < 4u; k++) {
        int32_t x = (int32_t)k * 60, pct = -1;
        const char *l = bend ? LB[k] : LP[k], *v = "";
        if (bend) {
            if (k == 0u)
                v = RC_BEND[dpx_bend_style_i()];
            else if (k == 2u)
                v = RC_BLEN[dpx.lensel < 5u ? dpx.lensel : 0u];
            else
                pct = k == 1u ? (int32_t)dpx.amp : (int32_t)rc.bsurp;
        } else if (k == 0u) {
            v = RC_ROOT[rc_root()];
        } else if (m == RC_PL) {
            v = k == 1u ? RC_FAM[m][rc.style[m]] : k == 2u ? RC_FOLLOW[rc.follow] : RC_LEAD[rc.lead];
        } else if (k == 1u) {                       /* "STYLE DM" / "STYLE NW": which machine it is */
            str_cpy(t, "STYLE ", sizeof t);
            str_cpy(t + 6, RC_MACH[m], sizeof t - 6u);
            l = t;
            v = RC_FAM[m][rc.style[m]];
        } else if (k == 2u) {
            l = "BASSE";
            v = RC_BASS[m][rc.bass[m]];
        } else {
            l = "DENSITE";
            pct = rc.dens[m];
        }
        if (pct >= 0) {
            fmt_int(b, (int32_t)(((uint32_t)pct * 100u + 63u) / 127u));
            str_cpy(b + str_len(b), "%", 2);
            v = b;
        }
        cv_rect(x + 1, 3, 58, 11, C_INK);
        md_text(x + 30 - md_text_w(&MD_F3, 1u, l) / 2, 5, &MD_F3, 1u, l, C_BG);
        dpx_knob_value(x, v);
    }
    cv_blit(0, 206);
}
static uint32_t dpx_footer_sig(int bend)
{
    uint32_t m = rc.mach;
    if (bend)
        return dpx_mix(dpx.bend_style | (uint32_t)dpx.amp << 8 | (uint32_t)dpx.lensel << 16, rc.bsurp);
    return dpx_mix(1u << 31 | m << 24 | rc_root() << 16 | (uint32_t)rc.style[m] << 8 | rc.follow,
                   m == RC_PL ? rc.lead : rc.bass[m] | (uint32_t)rc.dens[m] << 8);
}
static void dpx_chord_text(char *b, uint32_t sz)    /* the PLAYER's chord, "AMIN7" (CC60/61); empty when no player plays */
{
    static const char *const Q[6] = {"", "MIN", "DIM", "5", "SUS2", "SUS4"};   /* (the font has capitals only: no "m") */
    b[0] = 0;
    if (!dpx.chord_r)
        return;
    str_cpy(b, N_NOTE[(dpx.chord_r - 1u) % 12u], sz);
    str_cpy(b + str_len(b), Q[(dpx.chord_q & 7u) % 6u], sz - str_len(b));
    if (dpx.chord_q & 24u)
        str_cpy(b + str_len(b), dpx.chord_q & 16u ? "MAJ7" : "7", sz - str_len(b));
}
static void dpx_header(int bend)
{
    char line2[40], ch[12], nm[DPX_NAME_LEN + 1u], chn[8];
    int32_t room, nlen, chn_w = 0;
    cv_begin(240, 34, C_INK);
    cv_oy = 0;
    if (rc_showing()) {                             /* the remote (dpx_remote.c): what a knob or button just did, 1.5 s */
        md_text(4, 3, &MD_F3, 2, rc.val, C_BG);
        md_text(4, 21, &MD_F3, 1u, rc.title, C_BG);
        cv_blit(0, 0);
        return;
    }
    /* 2026-12-31 (the author: wants the bridge channel big, top right, so he can tell at a glance which track he is
     * editing): "CHn", same size as the track name, right-aligned on line 1. Sits left of the PLAYER's chord box
     * when both are up; the track name's room shrinks for either or both. */
    chn[0] = 'C';
    chn[1] = 'H';
    chn[2] = 0;
    fmt_int(chn + 2, (int32_t)dpx_bridge_channel() + 1);
    chn_w = md_text_w(&MD_F3, 2u, chn);
    dpx_chord_text(ch, sizeof ch);
    room = 232 - (chn_w + 10) - (ch[0] ? md_text_w(&MD_F3, 2u, ch) + 14 : 0);
    str_cpy(nm, bend ? (dpx.shape_kind == 2u && !dpx.bend_on ? "LFO PITCH" : RC_BEND[dpx_bend_style_i()])
                     : !dpx_heard ? "ATTENTE LOGIC" : dpx.name[0] ? dpx.name : DPX_PG_NAME[dpx_bridge_page()], sizeof nm);
    nlen = (int32_t)str_len(nm);
    while (nlen > 0 && md_text_w(&MD_F3, 2, nm) > room)
        nm[--nlen] = 0;
    md_text(4, 3, &MD_F3, 2, nm, C_BG);
    if (ch[0]) {                                    /* the PLAYER's chord, in a box at the right */
        int32_t w = md_text_w(&MD_F3, 2u, ch);
        cv_rect(240 - w - 9, 1, w + 8, 18, C_BG);
        md_text(240 - w - 5, 3, &MD_F3, 2u, ch, C_INK);
    }
    md_text(240 - chn_w - 7 - (ch[0] ? md_text_w(&MD_F3, 2u, ch) + 11 : 0), 3, &MD_F3, 2u, chn, C_BG);
    line2[0] = 0;
    if (dpx.root_ok) {                              /* 2026-12-25 (script 20.228, CC101): the key, first on the line */
        str_cpy(line2, N_NOTE[dpx.root_pc % 12u], sizeof line2);
        str_cpy(line2 + str_len(line2), "  ", sizeof line2 - str_len(line2));
    }
    fmt_int(line2 + str_len(line2), (int32_t)dpx.bpm);
    str_cpy(line2 + str_len(line2), " BPM  ", sizeof line2 - str_len(line2));
    str_cpy(line2 + str_len(line2), dpx.bend_on ? "BEND ON  CH" : "BEND OFF  CH", sizeof line2 - str_len(line2));
    fmt_int(line2 + str_len(line2), (int32_t)dpx_bridge_channel() + 1);
    if (!dpx_heard)                                 /* nothing from Logic yet: how to get the drum machine meanwhile */
        str_cpy(line2, "GLO+SEQ : BOITE A RYTHMES", sizeof line2);
    md_text(4, 21, &MD_F3, 1u, line2, C_BG);
    if (dpx_heard && (dpx.name[0] || bend || ch[0]))
        md_text(236 - md_text_w(&MD_F3, 1u, DPX_PG_NAME[dpx_bridge_page()]), 21, &MD_F3, 1u, DPX_PG_NAME[dpx_bridge_page()], C_BG);
    cv_blit(0, 0);
}
static uint32_t dpx_header_sig(void)
{
    uint32_t h = str_hash(7u, dpx.name), sh = (uint32_t)rc_showing();
    h = dpx_mix(h, dpx.bpm | (uint32_t)dpx.root_pc << 14 | (uint32_t)dpx.root_ok << 18 | (uint32_t)dpx.bend_on << 19 | sh << 20);
    h = dpx_mix(h, dpx_bridge_channel() | dpx_bridge_page() << 8 | (uint32_t)dpx.shape_kind << 16 | (uint32_t)(dpx_heard != 0u) << 24);
    h = dpx_mix(h, dpx.chord_r | (uint32_t)dpx.chord_q << 8 | (uint32_t)dpx.bend_style << 16);
    if (sh)
        h = str_hash(str_hash(h, rc.title), rc.val);
    return h;
}
/* ACCORDS (2027-01-01, script 20.253, canal 8 fixe, dpx_acc_t in dpx_bridge.c): a full, text-only page, deliberately
 * not the step grid -- there is no per-step data here, just which engine is running, its bank/style, the chord, and
 * HOLD. The author's one hard rule for this page ("il faut que tout soit super lisible, pas de tout petits
 * caracteres illisible"): every line is drawn at the biggest scale that still fits the width, the same auto-fit
 * technique just proven on the NOTES page (ui_draw.c dpx_draw_cell) -- never a fixed small scale. The chord, the
 * thing the author is actually watching evolve in real time, gets by far the most room. */
static int32_t dpx_acc_fit(const md_font_t *f, char *line, uint32_t maxw, uint32_t maxh, int32_t scmax)
{                                                    /* biggest whole scale 1..scmax that fits maxw x maxh; never 0 */
    int32_t sc;
    for (sc = scmax; sc > 1 && (md_text_w(f, (uint32_t)sc, line) > (int32_t)maxw ||
                                (int32_t)f->h * sc > (int32_t)maxh); sc--)
        ;
    return sc;
}
static void dpx_acc_linew(int32_t y, uint32_t h, uint32_t maxw, const char *s, int32_t scmax)
{                                                    /* same fit/centre as dpx_acc_line, but within a narrower maxw --
                                                      * used for line 1 alone, to leave the smiley's corner clear */
    char b[24];
    int32_t sc, tw;
    str_cpy(b, s, sizeof b);
    sc = dpx_acc_fit(&MD_F3, b, maxw, h, scmax);
    tw = md_text_w(&MD_F3, (uint32_t)sc, b);
    md_text(BG_X0 + ((int32_t)maxw - tw) / 2, y + ((int32_t)h - MD_F3.h * sc) / 2, &MD_F3, (uint32_t)sc, b, C_INK);
}
static void dpx_acc_line(int32_t y, uint32_t h, const char *s, int32_t scmax)
{
    dpx_acc_linew(y, h, (uint32_t)BG_W, s, scmax);
}
/* the smiley (2027-01-01, the author: "le smiley de l'acid house, c'est LA ref") : a small fixed icon in the top
 * right corner, clear of every line of text (line 1 is fit into a narrower width for exactly this). Animated three
 * ways, none of them needing a rail to ride like the BEND page's car: an ambient blink every 4s so the page never
 * looks frozen; a quick wink + a wider smile for DPX_ACC_REACT_MS each time the chord name actually changes (the
 * one event worth an at-a-glance cue); and, only while HOLD is on, a slow side-to-side drift to show it's waiting,
 * back to centre the moment HOLD goes off. */
#define DPX_FACE_R 12
#define DPX_FACE_CX (BG_W - DPX_FACE_R - 6)
#define DPX_FACE_CY (DPX_FACE_R + 6)
#define DPX_ACC_REACT_MS 550u
/* generalised (2027-01-02) so GAMME and GENERATEURS can use the same icon in the same corner: nothing about this
 * function is ACCORDS-specific (it was only ever kept static for scope, never because of what it draws), so it
 * moves to file scope unchanged but for the name -- same signature, same three behaviours (ambient blink, wink +
 * bigger smile while react is true, no drift logic at all here: the one page with HOLD still does its own drift by
 * just moving cx before calling this, as dpx_acc_draw already does). */
static void dpx_acc_face(int32_t cx, int32_t cy, int32_t r, uint32_t react)
{
    int32_t dxe = r / 2, eye_y = -r / 4, k, mw = react ? r - 3 : r - 6, my = react ? r / 3 : r / 2;
    uint32_t blink = !react && (fm1_ms % 4000u) < 120u, wink = react && ((fm1_ms / 120u) & 1u);
    dpx_disc(cx, cy, r + 1, r + 1, C_INK);                        /* the ring: outline only, like the BEND car's head */
    dpx_disc(cx, cy, r - 1, r - 1, C_BG);
    if (blink) {
        cv_rect(cx - dxe - 2, cy + eye_y, 4, 1, C_INK);
        cv_rect(cx + dxe - 2, cy + eye_y, 4, 1, C_INK);
    } else {
        dpx_disc(cx - dxe, cy + eye_y, 1, 2, C_INK);
        if (wink)
            cv_rect(cx + dxe - 2, cy + eye_y, 4, 1, C_INK);
        else
            dpx_disc(cx + dxe, cy + eye_y, 1, 2, C_INK);
    }
    for (k = -mw; k <= mw; k++) {                                 /* the smile: a U, deepest in the middle, corners up */
        int32_t dy = dpx_div(mw * mw - k * k, 2 * (mw ? mw : 1));
        cv_rect(cx + k, cy + my + dy, 1, 2, C_INK);
    }
}
static void dpx_acc_draw(void)
{
    static const char *const MODE_NAME[3] = {"(ARRETE)", "HARMO", "ACCOMPAGNEMENT"};
    static char last_chord[24];
    static uint32_t react_t;
    char style[24], chord[24];
    uint32_t react;
    int32_t fx = DPX_FACE_CX;
    cv_begin((uint32_t)BG_W, (uint32_t)BG_H, C_BG);
    cv_oy = 0;
    if (!dpx_acc.rx_count) {
        dpx_acc_line(BG_H / 2 - 12, 24, "ATTENTE CANAL 8", 3);
        str_cpy(last_chord, "", sizeof last_chord);
    } else {
        uint32_t mode = dpx_acc.mode > 2u ? 0u : dpx_acc.mode;
        str_cpy(style, dpx_acc.name[0] ? dpx_acc.name : "-", sizeof style);
        str_cpy(chord, dpx_acc.chord[0] ? dpx_acc.chord : "-", sizeof chord);
        if (!str_eq(chord, last_chord)) {                         /* a genuinely new chord: the one thing worth reacting to */
            str_cpy(last_chord, chord, sizeof last_chord);
            react_t = fm1_ms;
        }
        react = fm1_ms - react_t < DPX_ACC_REACT_MS;
        if (dpx_acc.hold)                                         /* waiting: drift a little, back to centre once HOLD lifts */
            fx += dpx_tri_i32((int32_t)fm1_ms, 1600, DPX_FACE_R);
        dpx_acc_linew(2, 22, (uint32_t)(BG_W - 2 * DPX_FACE_R - 10), MODE_NAME[mode], 3);  /* ligne 1 : moteur actif */
        if (mode) {
            dpx_acc_line(26, 26, style, 3);                          /* ligne 2 : banque / style */
            dpx_acc_line(54, (uint32_t)BG_H - 54 - (dpx_acc.hold ? 22u : 0u), chord, 10);  /* accord : le plus grand */
            if (dpx_acc.hold)
                dpx_acc_line(BG_H - 22, 20, "HOLD", 3);
            dpx_acc_face(fx, DPX_FACE_CY, DPX_FACE_R, react);
        }
    }
    cv_blit(0, BG_Y);
}
/* GAMME (2027-01-02, script 20.254, bridgeGammeFeedback, dpx_gamme_t in dpx_bridge.c): just two things worth
 * reading at a glance -- the root (reused from the main bridge's CC101, dpx.root_pc/root_ok: the script does not
 * resend it on this feed) and the scale/maqam name, which is the thing that actually changes and is worth the most
 * room, same priority as the chord on ACCORDS. Reacts (wink + bigger smile) when the name changes; no HOLD concept
 * here, so no drift -- the face just sits still but for blink/react, per the task's own instruction not to invent
 * drift where nothing is waited on. */
static void dpx_gamme_draw(void)
{
    static char last_name[24];
    static uint32_t react_t;
    char name[24];
    uint32_t react;
    cv_begin((uint32_t)BG_W, (uint32_t)BG_H, C_BG);
    cv_oy = 0;
    if (!dpx_gamme.rx_count) {
        dpx_acc_line(BG_H / 2 - 12, 24, "ATTENTE CANAL 8", 3);
        str_cpy(last_name, "", sizeof last_name);
    } else {
        str_cpy(name, dpx_gamme.name[0] ? dpx_gamme.name : "-", sizeof name);
        if (!str_eq(name, last_name)) {
            str_cpy(last_name, name, sizeof last_name);
            react_t = fm1_ms;
        }
        react = fm1_ms - react_t < DPX_ACC_REACT_MS;
        dpx_acc_linew(2, 22, (uint32_t)(BG_W - 2 * DPX_FACE_R - 10),
                      dpx.root_ok ? N_NOTE[dpx.root_pc % 12u] : "?", 3);      /* ligne 1 : la racine (pont principal) */
        dpx_acc_line(30, (uint32_t)BG_H - 30, name, 10);                      /* la gamme / le maqam : le plus grand */
        dpx_acc_face(DPX_FACE_CX, DPX_FACE_CY, DPX_FACE_R, react);
    }
    cv_blit(0, BG_Y);
}
/* GENERATEURS (2027-01-02, script 20.254, bridgeGenFeedback, dpx_gen_t in dpx_bridge.c): the 5 layers the author
 * toggles on/off to add a generative part over the sequence, one compact line each -- the tightest of the three
 * text pages (5 lines + the reserved smiley corner in the same ~228x172 box), so each line picks its own biggest
 * fitting scale independently (dpx_acc_fit per line, not one scale forced across all five: some names are much
 * longer than others and a global scale would waste room on the short ones). Reacts when ANY layer's on/off state
 * or style name changes (the one thing worth a glance here, same spirit as "the chord changed" on ACCORDS). */
static void dpx_gen_draw(void)
{
    static const char *const LBL[DPX_GEN_N] = { "DM", "NW", "ORIENT", "JOUEUR", "MATH" };
    static uint32_t last_sig, react_t;
    uint32_t i, sig = 0, react;
    int32_t lh = (int32_t)BG_H / (int32_t)DPX_GEN_N, y;
    char line[28];
    cv_begin((uint32_t)BG_W, (uint32_t)BG_H, C_BG);
    cv_oy = 0;
    if (!dpx_gen.rx_count) {
        dpx_acc_line(BG_H / 2 - 12, 24, "ATTENTE CANAL 8", 3);
        return;
    }
    for (i = 0; i < DPX_GEN_N; i++)
        sig = dpx_mix(sig, str_hash(i, dpx_gen.name[i]) ^ ((uint32_t)dpx_gen.on[i] << 24));
    if (sig != last_sig) {
        last_sig = sig;
        react_t = fm1_ms;
    }
    react = fm1_ms - react_t < DPX_ACC_REACT_MS;
    for (i = 0, y = 0; i < DPX_GEN_N; i++, y += lh) {
        const char *onoff = i == DPX_GEN_ORIENT
                                 ? (dpx_gen.on[i] == 3u ? "RY+BA" : dpx_gen.on[i] == 2u ? "BA" : dpx_gen.on[i] == 1u ? "RY" : "-")
                                 : (dpx_gen.on[i] ? "ON" : "-");
        uint32_t maxw = (uint32_t)BG_W;
        line[0] = 0;
        str_cpy(line, LBL[i], sizeof line);
        str_cpy(line + str_len(line), " ", sizeof line - str_len(line));
        str_cpy(line + str_len(line), onoff, sizeof line - str_len(line));
        if (dpx_gen.on[i] && dpx_gen.name[i][0] && !str_eq(dpx_gen.name[i], "-")) {
            str_cpy(line + str_len(line), " ", sizeof line - str_len(line));
            str_cpy(line + str_len(line), dpx_gen.name[i], sizeof line - str_len(line));
        }
        if (i == 0u)
            maxw = (uint32_t)(BG_W - 2 * DPX_FACE_R - 10);       /* leave the smiley's corner clear, line 1 only */
        dpx_acc_linew(y, (uint32_t)lh, maxw, line, 3);
    }
    dpx_acc_face(DPX_FACE_CX, DPX_FACE_CY, DPX_FACE_R, react);
    cv_blit(0, BG_Y);
}
/* 2026-12-30: only what changed is painted again. The first version cleared the whole screen every frame: it would have
 * flickered on the real LCD, and painted 32 cells for the one that moved */
static void draw_dpx_bridge(void)
{
    static uint32_t hsig, fsig, csig[DPX_STEPS], loopsig, page = 99u, t_graph;
    static int32_t vlast;
    uint32_t i, sig, tall, p = dpx_bridge_page();
    int all = ui.force || page != p;
    ui.force = 0;
    page = p;
    if (all)
        lcd_fill(0, 34, 240, 206, C_BG);
    sig = dpx_header_sig();
    if (all || sig != hsig) {
        hsig = sig;
        dpx_header(p == DPX_PG_BEND);
    }
    sig = dpx_footer_sig(p == DPX_PG_BEND);
    if (all || sig != fsig) {
        fsig = sig;
        dpx_footer(p == DPX_PG_BEND);
    }
    if (p == DPX_PG_BEND) {
        uint32_t live = dpx.mode & 7u, ph = 0;
        int32_t v = 0, speed;
        if (!live && dpx.bend_on)                   /* an older script: ON / OFF and the value only */
            live = 3u;
        if (live && live != 3u && !dpx.shape_kind)  /* its shape has not come yet */
            live = 3u;
        if (!all && fm1_ms - t_graph < 1000u / DPX_FPS)
            return;
        t_graph = fm1_ms;
        if (live == 3u) {
            v = dpx.bend_seen ? (int32_t)dpx.bend_val - 64 : 0;
        } else if (live) {                          /* the car runs on its rail: the shape at its place */
            ph = dpx_phase_now();
            v = dpx_div(dpx_shape16(ph * (DPX_PTS - 1u) / 1024u), 16);
        }
        speed = v - vlast;
        vlast = v;
        dpx_bend_graph(ph, v, speed, live);
        return;
    }
    if (p == DPX_PG_ACCORDS) {
        static uint32_t t_acc;                      /* the smiley animates on its own (blink, HOLD drift): painted
                                                      * at DPX_FPS like the BEND page, not only when the data changes */
        if (!all && fm1_ms - t_acc < 1000u / DPX_FPS)
            return;
        t_acc = fm1_ms;
        dpx_acc_draw();
        return;
    }
    if (p == DPX_PG_GAMME || p == DPX_PG_GEN) {
        static uint32_t t_gg;                       /* same reason as ACCORDS above: the smiley animates on its own */
        if (!all && fm1_ms - t_gg < 1000u / DPX_FPS)
            return;
        t_gg = fm1_ms;
        if (p == DPX_PG_GAMME)
            dpx_gamme_draw();
        else
            dpx_gen_draw();
        return;
    }
    sig = dpx.loop_len | (uint32_t)dpx.loop_start << 8;
    if (!all && sig != loopsig) {
        lcd_fill(0, 34, 240, 172, C_BG);
        all = 1;
    }
    loopsig = sig;
    tall = dpx_rows() == 2u;
    for (i = 0; i < (tall ? dpx.loop_len : DPX_STEPS); i++) {   /* i: the place on the screen, st: the step shown there */
        uint32_t st = tall ? (dpx.loop_start + i) % DPX_STEPS : i, cur = st == dpx.cur_step;
        const dpx_step_t *s = &dpx.steps[st];
        if (all && !tall && dpx.loop_len && (i + DPX_STEPS - dpx.loop_start) % DPX_STEPS < dpx.loop_len)
            lcd_fill((i & 7u) * 30u + 1u, 77u + (i >> 3) * 42u, 28u, 2u, C_INK);  /* 2026-12-25 (script 20.228, CC98/99): a bar under
                                                                                  * the steps inside the loop */
        sig = dpx_mix(s->type | (uint32_t)s->pitch << 2 | (uint32_t)s->played << 9 | (uint32_t)s->velocity << 10 |
                          (uint32_t)s->gate << 17 | cur << 24, s->cc_a | (uint32_t)s->cc_b << 8 | (uint32_t)s->cc_c << 16);
        if (all || sig != csig[i]) {
            csig[i] = sig;
            dpx_draw_cell(i, st, cur);
        }
    }
}
/* the keys to light: those held, and the step playing, running over the 16 white keys as the cells do on the screen (2026-12-30;
 * past step 16, the second half starts again on the first key). Stopped: C4, no transposition. A key held on the lit one
 * turns it off: both stay readable */
static uint32_t rc_leds(uint32_t held)
{
    int32_t c4 = 60 - RC_KEY0 - 12 * rc.oct;
    if (rc_running()) {
        uint32_t p = dpx_rows() == 2u ? dpx.cur_step + DPX_STEPS - dpx.loop_start : dpx.cur_step;
        return held ^ (1u << STEP_KEY[p & 15u]);
    }
    return c4 >= 0 && c4 < 27 ? held ^ (1u << c4) : held;
}
