/* SPDX-License-Identifier: GPL-3.0-only
 * DATAPHYSIX remote (2026 Nicolas Borne / Claude): while the DATAPHYSIX bridge screen is open (GLO + SEQ,
 * dpx_bridge.c), the FM-1 is DATAPHYSIX's keyboard and remote control. Nothing here plays, edits or records the
 * FM-1's own drums, and with the screen closed nothing here sends anything. Included from seq.c.
 *
 *   keys         notes on MIDI channel 1: the script transposes its sequence by them (C4 = no transposition).
 *                OCT- / OCT+ move the keyboard by an octave, -2..+2
 *   KNOB 1..4    ROOT, STYLE, BASS, DENSITY of the current machine
 *   FX           GEN            SCL    GEN BASS      ENV    HOLD (lit while on)
 *   LFO          RESET          EDIT   UNDO          ARP    the machine: DM (dark) / NW (lit)
 *
 * The CCs go out on channel 12 with the numbers of the script's own Roto setups "26 DM" (roto/DM_MACHINE.json) and
 * "27 NW" (roto/NW_MACHINE.json, script 20.239): the script needs nothing new. The names below are copies of the
 * script's DM_FAM, DMM_BASS, NW_FAM and NW_BASS: keep them in the same order.
 *
 * Contexts: the audio ISR (keyboard_block, seq.c) sends the notes and empties the CC queue, so everything here goes
 * out from the one context the USB out ring's keys already use; the UI (main loop) only writes the queue and the state
 * the screen shows. The FM-1 cannot read the script's knobs back (only the root, CC101): it starts from the script's
 * defaults, and a knob also turned on the Roto differs until it is turned here. */
#define RC_Q 32u                                    /* a power of two */
enum { RC_DM, RC_NW };
static const char *const RC_MACH[2] = {"DM", "NW"};
static const char *const RC_FAM[2][16] = {
    {"LIGNE CLICHE", "DESC CHROMA", "RENVERSEMENT", "TIERCES", "DORIEN", "AUGMENTE", "MINEUR HARMO", "MAJ7 PEDALE",
     "BALANCIER", "PEDALE", "RELATIF", "BVI SUR I", "MAJ SOMBRE", "MINEUR V", "MIXOLYDIEN", "ALEA"},
    {"PEDALE POWER", "I BVI BVII", "BVI BVII", "BALANCIER IV", "POP MAJEUR", "MIXOLYDIEN", "DORIEN", "KRAFTWERK",
     "MORODER", "MINEUR V", "SYNTHPOP", "RELATIF", "NEW ROMANTIC", "COLD WAVE", "TENSION", "ALEA"}};
static const char *const RC_BASS[2][8] = {
    {"CROCHES", "PULSE TIERCE", "OCTAVES", "3+3+2", "SYNCOPE", "MARCHE", "NOIRES", "ALEA"},
    {"CROCHES", "OCTAVES", "DISCO", "MORODER", "KRAFTWERK", "THE MODEL", "GALOP", "ALEA"}};
static const char *const RC_ROOT[16] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
                                        "C+", "C#+", "D+", "D#+"};
/* per machine: STYLE, BASS, DENSITY, GEN, GEN BASS; for both: ROOT, HOLD, RESET, UNDO */
static const uint8_t RC_CC[2][5] = {{104, 105, 106, 112, 113}, {33, 34, 35, 28, 29}};
enum { RC_STYLE, RC_BASSE, RC_DENS, RC_GEN, RC_GENB };
#define RC_CC_ROOT 107u
#define RC_CC_HOLD 114u
#define RC_CC_RESET 115u
#define RC_CC_UNDO 116u
#define RC_CH_CTL 11u                               /* 0-indexed: channel 12 */
#define RC_CH_KEYS 0u                               /* channel 1 */
#define RC_KEY0 53                                  /* the lowest key, F3 (C4 = 60, as the FM-1 prints them) */
#define RC_SHOW_MS 1500u                            /* the header shows the last thing done this long */

static struct {
    volatile uint8_t on;                            /* the UI writes: the bridge screen is open */
    volatile int8_t oct;                            /* the UI writes, the ISR reads at a press */
    uint8_t note[27];                               /* ISR: the note each held key started + 1, 0 none */
    uint16_t q[RC_Q];                               /* cc << 8 | value: the UI writes at w, the ISR reads at r */
    volatile uint32_t w, r;
    uint32_t drops;
    uint8_t mach, hold, root;                       /* the UI's from here on */
    uint8_t style[2], bass[2], dens[2];
    uint8_t ready;
    char title[16], val[16];
    uint32_t t0;                                    /* fm1_ms | 1 of the last thing shown, 0 none */
} rc;

#ifdef SIM_HOST
static uint32_t rc_sim_q[64], rc_sim_w, rc_sim_r;   /* the simulator: its page takes them (tests/sim_core.c) */
#endif
static void rc_send(uint32_t pkt)                   /* the audio ISR only */
{
#ifdef SIM_HOST
    if (rc_sim_w - rc_sim_r < 64u)
        rc_sim_q[rc_sim_w++ % 64u] = pkt;
#else
    midi_out_event(pkt);
#if FELUCCA_BLE
    bt_midi_out_isr(pkt);
#endif
#endif
}

/* the audio ISR, once a half: the keys that changed (ch) with their level now (cur); returns the changes left to the
 * FM-1's own keyboard. A key's note-off always goes with its own note-on: after an octave change, and also once the
 * screen was closed with the key down (no hung note in Logic). A key already down when the screen opened stays the
 * FM-1's until it is let go */
static uint32_t rc_keys(uint32_t cur, uint32_t ch)
{
    uint32_t k, mine = 0;
    while (rc.r != rc.w) {
        uint32_t e = rc.q[rc.r % RC_Q];
        rc.r++;
        rc_send(0x0Bu | (0xB0u | RC_CH_CTL) << 8 | (e >> 8) << 16 | (e & 0x7Fu) << 24);
    }
    if (!ch)
        return ch;
    for (k = 0; k < 27u; k++) {
        uint32_t bit = 1u << k;
        if (!(ch & bit))
            continue;
        if (cur & bit) {
            if (rc.on) {
                uint32_t n = (uint32_t)(RC_KEY0 + (int32_t)k + 12 * rc.oct) & 0x7Fu;
                rc.note[k] = (uint8_t)(n + 1u);
                rc_send(0x09u | (0x90u | RC_CH_KEYS) << 8 | n << 16 | 100u << 24);
                mine |= bit;
            }
        } else if (rc.note[k]) {
            rc_send(0x08u | (0x80u | RC_CH_KEYS) << 8 | (uint32_t)(rc.note[k] - 1u) << 16);
            rc.note[k] = 0;
            mine |= bit;
        }
    }
    return ch & ~mine;
}

/* ---- the UI ---- */
static void rc_cc(uint32_t cc, uint32_t v)
{
    uint32_t w = rc.w;
    if (w - rc.r >= RC_Q) {
        rc.drops++;
        return;
    }
    rc.q[w % RC_Q] = (uint16_t)(cc << 8 | (v & 0x7Fu));
    RING_PUBLISH();
    rc.w = w + 1u;
}
static void rc_push(uint32_t cc)                    /* a Roto push button: 127, then 0 (the script arms on the edge) */
{
    rc_cc(cc, 127u);
    rc_cc(cc, 0u);
}
static uint32_t rc_step(uint32_t i, uint32_t n) { return (i * 254u + n - 1u) / (2u * (n - 1u)); }   /* round(i*127/(n-1)) */
static void rc_show(const char *title, const char *val)
{
    str_cpy(rc.title, title, sizeof rc.title);
    str_cpy(rc.val, val, sizeof rc.val);
    rc.t0 = fm1_ms | 1u;
}
static int rc_showing(void)
{
    if (rc.t0 && fm1_ms - rc.t0 >= RC_SHOW_MS && fm1_ms - rc.t0 < 0x80000000u)
        rc.t0 = 0;
    return rc.t0 != 0u;
}
static void rc_show_m(const char *what, const char *val)   /* "STYLE DM" */
{
    char t[16];
    str_cpy(t, what, sizeof t);
    str_cpy(t + str_len(t), RC_MACH[rc.mach], sizeof t - str_len(t));
    rc_show(t, val);
}
static void rc_open(int on)                         /* the bridge screen opened / closed */
{
    if (!rc.ready) {
        rc.dens[RC_DM] = rc.dens[RC_NW] = 64;
        rc.hold = 1;                                /* the script starts with HOLD on ("Multi Hold") */
        rc.ready = 1;
    }
    rc.t0 = 0;
    rc.on = on ? 1u : 0u;
}
static uint8_t rc_move(uint32_t v, int32_t d, int32_t top)
{
    int32_t n = (int32_t)v + d;
    return (uint8_t)(n < 0 ? 0 : n > top ? top : n);
}
static void rc_knob(uint32_t k, int32_t d)          /* k 0..3 = KNOB 1..4; d detents */
{
    uint32_t m = rc.mach;
    char b[16];
    if (k == 0u) {
        if (dpx.root_ok && dpx.root_pc != rc.root % 12u)
            rc.root = dpx.root_pc;                  /* the script's own root moved since (Roto, a song): from there */
        rc.root = rc_move(rc.root, d, 15);
        rc_cc(RC_CC_ROOT, rc_step(rc.root, 16));
        rc_show("ROOT", RC_ROOT[rc.root]);
    } else if (k == 1u) {
        rc.style[m] = rc_move(rc.style[m], d, 15);
        rc_cc(RC_CC[m][RC_STYLE], rc_step(rc.style[m], 16));
        rc_show_m("STYLE ", RC_FAM[m][rc.style[m]]);
    } else if (k == 2u) {
        rc.bass[m] = rc_move(rc.bass[m], d, 7);
        rc_cc(RC_CC[m][RC_BASSE], rc_step(rc.bass[m], 8));
        rc_show_m("BASSE ", RC_BASS[m][rc.bass[m]]);
    } else {
        rc.dens[m] = rc_move(rc.dens[m], d * 4, 127);
        rc_cc(RC_CC[m][RC_DENS], rc.dens[m]);
        fmt_int(b, (int32_t)((rc.dens[m] * 100u + 63u) / 127u));
        str_cpy(b + str_len(b), "%", 2);
        rc_show_m("DENSITE ", b);
    }
}
static void rc_octave(int32_t d)
{
    char b[8];
    int32_t o = rc.oct + d;
    rc.oct = (int8_t)(o < -2 ? -2 : o > 2 ? 2 : o);
    b[0] = 0;
    if (rc.oct > 0)
        str_cpy(b, "+", sizeof b);
    fmt_int(b + str_len(b), rc.oct);
    rc_show("OCTAVE", b);
}
static void rc_gen(void) { rc_push(RC_CC[rc.mach][RC_GEN]); rc_show_m("GEN ", RC_FAM[rc.mach][rc.style[rc.mach]]); }
static void rc_gen_bass(void) { rc_push(RC_CC[rc.mach][RC_GENB]); rc_show_m("GEN BASSE ", RC_BASS[rc.mach][rc.bass[rc.mach]]); }
static void rc_hold(void)
{
    rc.hold ^= 1u;
    rc_cc(RC_CC_HOLD, rc.hold ? 127u : 0u);
    rc_show("HOLD", rc.hold ? "ON" : "OFF");
}
static void rc_reset(void)                          /* (the script's RESET ends HOLD too) */
{
    rc_push(RC_CC_RESET);
    rc.hold = 0;
    rc_show("DATAPHYSIX", "RESET");
}
static void rc_undo(void) { rc_push(RC_CC_UNDO); rc_show("DATAPHYSIX", "UNDO"); }
static void rc_machine(void)
{
    rc.mach ^= 1u;
    rc_show("MACHINE", rc.mach == RC_DM ? "DEPECHE" : "NEW WAVE");
}
static uint32_t rc_leds(uint32_t held)              /* the keys to light: those held, and C4 (no transposition) */
{
    int32_t c4 = 60 - RC_KEY0 - 12 * rc.oct;
    return c4 >= 0 && c4 < 27 ? held ^ (1u << c4) : held;
}
