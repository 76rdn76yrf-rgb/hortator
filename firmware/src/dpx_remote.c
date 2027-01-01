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
 *   ALGORITHM    SCALE (canal 11 CC81, script 20.182: MAJOR/NATMINOR/MELMINOR/DORIAN/PHRYGIAN/LYDIAN/MIXOLYDIEN/
 *                LOCRIAN/PENTAMAJ/PENTAMIN/DIM W-H/DIM H-W/DBLHARM). Not the script's MAQAM (a separate potard);
 *                no FORCE SCALE QUANTIZE toggle here, same as the script's own SCALE knob alone.
 *
 * 2027-01-01: the queue (rc.q) widened from a 16-bit cc<<8|v|flag pair to a 32-bit ch<<16|cc<<8|v, since the old
 * bit-7/bit-15 flag scheme (RC_BENDCH, RC_PLCH) had no spare bit for a 4th channel; both macros keep their names
 * but now hold a plain 0-indexed channel number, and a 3rd one, RC_SCLCH (channel 11), was added for SCALE.
 *
 * 2026-12-30: ARP now turns through three machines, DM, NW and PLAYER (script 20.247: an accompaniment on channel 2
 * that the sequence follows). In PLAYER: KNOB 2 the player (OFF first), KNOB 3 how channel 1 follows (FIXE, PARALLELE,
 * HARMONIE), KNOB 4 the lead's style, FX a new chord grid, SCL a new lead (GEN JOUEUR), ENV LIVE (a variation each loop).
 * On the BEND page the same controls are the bend's: KNOB 1..4 STYLE, AMPLITUDE, LENGTH, SURPRISE, FX a new phrase, SCL
 * AUTO (a new phrase by itself every 1, 2, 4, 8), ENV ON / OFF, LFO RESET BEND. The keys always transpose.
 *
 * The CCs go out on channel 12 with the numbers of the script's own Roto setups "26 DM" (roto/DM_MACHINE.json) and
 * "27 NW" (roto/NW_MACHINE.json, script 20.239): the script needs nothing new. The names below are copies of the
 * script's DM_FAM, DMM_BASS, NW_FAM and NW_BASS: keep them in the same order.
 *
 * Contexts: the audio ISR (keyboard_block, seq.c) sends the notes and empties the CC queue, so everything here goes
 * out from the one context the USB out ring's keys already use; the UI (main loop) only writes the queue and the state
 * the screen shows. 2026-12-30 (script 20.249, CC64..76): the script says where these settings really stand, whoever
 * turned them (the Roto, a project), and the FM-1 takes that over (rc_take). An older script says only the root (CC101).
 *
 * 2026-12-30: this screen is the FM-1's power-on screen (DPX_BOOT, ui.c drum_boot_init; GLO + SEQ goes to the drum machine
 * and back). It asks the script for its state until something answers (rc_tick). The white keys run with the steps
 * (ui_dpx.c rc_leds), and PLAY starts nothing here: the sequence plays in Logic (ui_input.c). */
#define RC_Q 32u                                    /* a power of two */
enum { RC_DM, RC_NW, RC_PL, RC_NMACH };
static const char *const RC_MACH[RC_NMACH] = {"DM", "NW", "PLAYER"};
static const char *const RC_FAM[RC_NMACH][16] = {
    {"LIGNE CLICHE", "DESC CHROMA", "RENVERSEMENT", "TIERCES", "DORIEN", "AUGMENTE", "MINEUR HARMO", "MAJ7 PEDALE",
     "BALANCIER", "PEDALE", "RELATIF", "BVI SUR I", "MAJ SOMBRE", "MINEUR V", "MIXOLYDIEN", "ALEA"},
    {"PEDALE POWER", "I BVI BVII", "BVI BVII", "BALANCIER IV", "POP MAJEUR", "MIXOLYDIEN", "DORIEN", "KRAFTWERK",
     "MORODER", "MINEUR V", "SYNTHPOP", "RELATIF", "NEW ROMANTIC", "COLD WAVE", "TENSION", "ALEA"},
    {"OFF", "POP PIANO", "NEW WAVE", "PAD CORDES", "POP", "DARK", "ITALO", "VAMP", "PEDAL", "SHELLER", "NIN", "NIRVANA",
     "ELO", "MANIAC", "BLEU", "CYCLE"}};            /* the script's PLAYER_KNOB */
static const char *const RC_FOLLOW[3] = {"FIXE", "PARALLELE", "HARMONIE"};
static const char *const RC_LEAD[6] = {"ORIENT RIFF", "ORIENT CHANT", "TURC RIFF", "TURC CHANT", "POP RIFF", "POP CHANT"};
#define RC_NBEND 15u
static const char *const RC_BEND[RC_NBEND] = {"EXEMPLE", "SIRENE", "HOOK", "CRI", "RISER", "CHUTE", "STUTTER", "ALEA",
                                              "PLONGEON", "BARRISS", "OCTAVE", "DISSO", "ABYSSE", "MODULE", "SQ10"};
static const char *const RC_BLEN[5] = {"AUTO", "1 MES", "2 MES", "4 MES", "8 MES"};
static const char *const RC_BAUTO[5] = {"OFF", "1", "2", "4", "8"};
static const char *const RC_BASS[2][8] = {
    {"CROCHES", "PULSE TIERCE", "OCTAVES", "3+3+2", "SYNCOPE", "MARCHE", "NOIRES", "ALEA"},
    {"CROCHES", "OCTAVES", "DISCO", "MORODER", "KRAFTWERK", "THE MODEL", "GALOP", "ALEA"}};
static const char *const RC_ROOT[16] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
                                        "C+", "C#+", "D+", "D#+"};
/* the script's SCALE potard (canal 11 CC81, 20.182): western/pentatonic/symmetric scales only */
#define RC_NSCALE 13u
static const char *const RC_SCALE[RC_NSCALE] = {"MAJOR", "NATMINOR", "MELMINOR", "DORIAN", "PHRYGIAN", "LYDIAN",
                                                "MIXOLYDIEN", "LOCRIAN", "PENTAMAJ", "PENTAMIN", "DIM W-H",
                                                "DIM H-W", "DBLHARM"};
#define RC_CC_SCALE 81u
/* per machine: STYLE, BASS, DENSITY, GEN, GEN BASS; for both: ROOT, HOLD, RESET, UNDO */
static const uint8_t RC_CC[2][5] = {{104, 105, 106, 112, 113}, {33, 34, 35, 28, 29}};
enum { RC_STYLE, RC_BASSE, RC_DENS, RC_GEN, RC_GENB };
#define RC_CC_ROOT 107u
#define RC_CC_HOLD 114u
#define RC_CC_RESET 115u
#define RC_CC_UNDO 116u
#define RC_CH_CTL 11u                               /* 0-indexed: channel 12 */
/* a queue entry: channel << 16 | cc << 8 | value (2027-01-01: widened from a 16-bit cc<<8|v|flag pair, which had
 * no spare bit left for a 4th channel; RC_BENDCH/RC_PLCH keep their old names as channel numbers instead of flags,
 * so every existing call site that passes them still compiles unchanged) */
#define RC_BENDCH 6u                                 /* channel 7 */
#define RC_PLCH 15u                                  /* channel 16 */
#define RC_SCLCH 10u                                 /* channel 11 (the script's SCALE/MAQAM, 20.182) */
#define RC_CC_SYNC 119u                             /* channel 12: "send me everything", the screen has just opened */
#define RC_CH_KEYS 0u                               /* channel 1 */
#define RC_KEY0 53                                  /* the lowest key, F3 (C4 = 60, as the FM-1 prints them) */
#define RC_SHOW_MS 1500u                            /* the header shows the last thing done this long */

static struct {
    volatile uint8_t on;                            /* the UI writes: the bridge screen is open */
    volatile int8_t oct;                            /* the UI writes, the ISR reads at a press */
    uint8_t note[27];                               /* ISR: the note each held key started + 1, 0 none */
    uint32_t q[RC_Q];                               /* ch << 16 | cc << 8 | value: the UI writes at w, the ISR reads at r */
    volatile uint32_t w, r;
    uint32_t drops;
    uint8_t mach, hold, root, scale;                /* the UI's from here on */
    uint8_t style[RC_NMACH], bass[2], dens[2];
    uint8_t follow, lead, live;                     /* PLAYER */
    uint8_t bstyle, bamp, blen, bsurp, bauto;       /* BEND page */
    uint8_t ready;
    uint32_t tloc, mach_n;                          /* the last thing sent (fm1_ms | 1) / the settings taken over */
    uint32_t t_sync, tries;                         /* CC119 again while nothing has answered */
    uint32_t run_n, run_t, run_gap;                 /* rc_running */
    uint8_t run, host;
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
        rc_send(0x0Bu | (0xB0u | ((e >> 16) & 0x1Fu)) << 8 | ((e >> 8) & 0x7Fu) << 16 | (e & 0x7Fu) << 24);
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
static void rc_ccx(uint32_t cc, uint32_t v, uint32_t ch)    /* ch: a 0-indexed MIDI channel */
{
    uint32_t w = rc.w;
    if (w - rc.r >= RC_Q) {
        rc.drops++;
        return;
    }
    if (cc != RC_CC_SYNC)
        rc.tloc = fm1_ms | 1u;
    rc.q[w % RC_Q] = (ch & 0x1Fu) << 16 | (cc & 0x7Fu) << 8 | (v & 0x7Fu);
    RING_PUBLISH();
    rc.w = w + 1u;
}
static void rc_cc(uint32_t cc, uint32_t v) { rc_ccx(cc, v, RC_CH_CTL); }
static void rc_pushx(uint32_t cc, uint32_t ch) { rc_ccx(cc, 127u, ch); rc_ccx(cc, 0u, ch); }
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
static int rc_host(void)                            /* a computer has opened our USB port */
{
#ifdef SIM_HOST
    return 1;
#else
    return *(volatile uint8_t *)&usb.config != 0u;
#endif
}
static void rc_open(int on)                         /* the bridge screen opened / closed */
{
    if (!rc.ready) {
        rc.dens[RC_DM] = rc.dens[RC_NW] = 64;
        rc.hold = 1;                                /* the script starts with HOLD on ("Multi Hold") */
        rc.follow = 2;                              /* the script's own defaults (SUIVI = HARMONIE, the bend's) */
        rc.bamp = 127;
        rc.bsurp = 38;
        rc.ready = 1;
    }
    rc.t0 = 0;
    rc.on = on ? 1u : 0u;
    rc.tries = 0;
    rc.t_sync = fm1_ms;
    rc.host = (uint8_t)rc_host();
    if (on)
        rc_push(RC_CC_SYNC);
}
#define RC_SYNC_MS 2000u
#define RC_TRIES 10u
#define RC_ECHO_MS 700u
/* every UI frame while the screen is open. At power-on the computer has not opened the port yet, or the script is not
 * loaded: the question is asked again every 2 s until something answers, 10 times for each time the cable is plugged
 * in (no endless CCs to a Logic without the script; the script tells everything by itself when it loads) */
static void rc_tick(void)
{
    int h = rc_host();
    if (h && !rc.host) {
        rc.tries = 0;
        rc.t_sync = fm1_ms - RC_SYNC_MS + 300u;
        dpx_heard = 0;
    }
    rc.host = (uint8_t)h;
    if (h && !dpx_heard && rc.tries < RC_TRIES && fm1_ms - rc.t_sync >= RC_SYNC_MS) {
        rc.t_sync = fm1_ms;
        rc.tries++;
        rc_push(RC_CC_SYNC);
    }
    /* the script's own positions, once the hand has left the knobs (its answers to a turn come a moment late: taken at
     * once they would pull the knob back) */
    if (dpx.mach_n != rc.mach_n && (!rc.tloc || fm1_ms - rc.tloc >= RC_ECHO_MS)) {
        uint32_t ok = dpx.mach_ok, i;
        static const uint8_t TOP[DPX_NMACH] = {15, 7, 127, 15, 7, 127, 15, 2, 5, 1, 1, 127, 4};
        uint8_t *const to[DPX_NMACH] = {&rc.style[RC_DM], &rc.bass[RC_DM], &rc.dens[RC_DM], &rc.style[RC_NW], &rc.bass[RC_NW],
                                        &rc.dens[RC_NW], &rc.style[RC_PL], &rc.follow, &rc.lead, &rc.hold, &rc.live, &rc.bsurp,
                                        &rc.bauto};
        rc.mach_n = dpx.mach_n;
        rc.tloc = 0;
        for (i = 0; i < DPX_NMACH; i++)
            if ((ok >> i) & 1u)
                *to[i] = dpx.mach[i] > TOP[i] ? TOP[i] : dpx.mach[i];
    }
}
/* the sequence is running in Logic: its steps keep coming (CC108, one per step of the grid, silent ones too). Off once the
 * next one is well overdue */
static int rc_running(void)
{
    uint32_t dt = fm1_ms - rc.run_t;
    if (dpx.rx_count != rc.run_n) {
        rc.run_n = dpx.rx_count;
        rc.run_gap = dt < 5000u ? dt : 1000u;
        rc.run_t = fm1_ms;
        rc.run = rc.run_n != 0u;
    } else if (rc.run && dt > rc.run_gap * 2u + 250u) {
        rc.run = 0;
    }
    return rc.run;
}
static uint32_t rc_root(void)                       /* 0..15, the script's own when it moved since (Roto, a song) */
{
    return dpx.root_ok && dpx.root_pc != rc.root % 12u ? dpx.root_pc : rc.root;
}
static uint8_t rc_move(uint32_t v, int32_t d, int32_t top)
{
    int32_t n = (int32_t)v + d;
    return (uint8_t)(n < 0 ? 0 : n > top ? top : n);
}
static int rc_bend_page(void) { return dpx_bridge_page() == DPX_PG_BEND; }
static void rc_pct(const char *title, uint32_t v)
{
    char b[8];
    fmt_int(b, (int32_t)((v * 100u + 63u) / 127u));
    str_cpy(b + str_len(b), "%", 2);
    rc_show(title, b);
}
static void rc_knob_bend(uint32_t k, int32_t d)     /* the BEND page's KNOB 1..4; the script says where they really are */
{
    if (k == 0u) {
        rc.bstyle = rc_move((dpx.bend_style * (RC_NBEND - 1u) + 63u) / 127u, d, RC_NBEND - 1);
        dpx.bend_style = (uint8_t)rc_step(rc.bstyle, RC_NBEND);          /* (the script's own answer follows) */
        rc_ccx(1u, dpx.bend_style, RC_BENDCH);
        rc_show("BEND STYLE", RC_BEND[rc.bstyle]);
    } else if (k == 1u) {
        rc.bamp = rc_move(dpx.amp ? dpx.amp : rc.bamp, d * 4, 127);
        dpx.amp = rc.bamp;
        rc_ccx(7u, rc.bamp, RC_BENDCH);
        rc_pct("BEND AMPLITUDE", rc.bamp);
    } else if (k == 2u) {
        rc.blen = rc_move(dpx.lensel < 5u ? dpx.lensel : 0u, d, 4);
        dpx.lensel = rc.blen;
        rc_ccx(8u, rc_step(rc.blen, 5), RC_BENDCH);
        rc_show("BEND LONGUEUR", RC_BLEN[rc.blen]);
    } else {
        rc.bsurp = rc_move(rc.bsurp, d * 4, 127);
        rc_ccx(6u, rc.bsurp, RC_BENDCH);
        rc_pct("BEND SURPRISE", rc.bsurp);
    }
}
static void rc_knob(uint32_t k, int32_t d)          /* k 0..3 = KNOB 1..4; d detents */
{
    uint32_t m = rc.mach;
    char b[16];
    if (rc_bend_page()) {
        rc_knob_bend(k, d);
        return;
    }
    if (m == RC_PL && k) {
        if (k == 1u) {
            rc.style[m] = rc_move(rc.style[m], d, 15);
            rc_ccx(113u, rc_step(rc.style[m], 16), RC_PLCH);
            rc_show("PLAYER", RC_FAM[m][rc.style[m]]);
        } else if (k == 2u) {
            rc.follow = rc_move(rc.follow, d, 2);
            rc_ccx(114u, rc_step(rc.follow, 3), RC_PLCH);
            rc_show("SUIVI", RC_FOLLOW[rc.follow]);
        } else {
            rc.lead = rc_move(rc.lead, d, 5);
            rc_cc(47u, rc_step(rc.lead, 6));
            rc_show("JOUEUR", RC_LEAD[rc.lead]);
        }
        return;
    }
    if (k == 0u) {
        rc.root = rc_move(rc_root(), d, 15);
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
static void rc_scale(int32_t d)                     /* ALGORITHM: the scale (script's SCALE potard, canal 11 CC81) */
{
    rc.scale = rc_move(rc.scale, d, RC_NSCALE - 1);
    rc_ccx(RC_CC_SCALE, rc_step(rc.scale, RC_NSCALE), RC_SCLCH);
    rc_show("SCALE", RC_SCALE[rc.scale]);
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
static void rc_gen(void)
{
    if (rc_bend_page()) {
        rc_pushx(2u, RC_BENDCH);
        rc_show("BEND", "NOUVEAU");
    } else if (rc.mach == RC_PL) {
        rc_pushx(111u, RC_PLCH);
        rc_show("PLAYER", "NOUV GRILLE");
    } else {
        rc_push(RC_CC[rc.mach][RC_GEN]);
        rc_show_m("GEN ", RC_FAM[rc.mach][rc.style[rc.mach]]);
    }
}
static void rc_gen_bass(void)
{
    if (rc_bend_page()) {
        rc.bauto = (uint8_t)((rc.bauto + 1u) % 5u);
        rc_ccx(4u, rc_step(rc.bauto, 5), RC_BENDCH);
        rc_show("BEND AUTO", RC_BAUTO[rc.bauto]);
    } else if (rc.mach == RC_PL) {
        rc_push(54u);
        rc_show("GEN JOUEUR", RC_LEAD[rc.lead]);
    } else {
        rc_push(RC_CC[rc.mach][RC_GENB]);
        rc_show_m("GEN BASSE ", RC_BASS[rc.mach][rc.bass[rc.mach]]);
    }
}
static void rc_hold(void)
{
    if (rc_bend_page()) {
        dpx.bend_on ^= 1u;                          /* (the script's own answer follows) */
        rc_ccx(3u, dpx.bend_on ? 127u : 0u, RC_BENDCH);
        rc_show("BEND", dpx.bend_on ? "ON" : "OFF");
        return;
    }
    if (rc.mach == RC_PL) {
        rc.live ^= 1u;
        rc_cc(55u, rc.live ? 127u : 0u);
        rc_show("LIVE", rc.live ? "ON" : "OFF");
        return;
    }
    rc.hold ^= 1u;
    rc_cc(RC_CC_HOLD, rc.hold ? 127u : 0u);
    rc_show("HOLD", rc.hold ? "ON" : "OFF");
}
static void rc_reset(void)                          /* (the script's RESET ends HOLD too) */
{
    if (rc_bend_page()) {
        rc_pushx(18u, RC_BENDCH);
        dpx.bend_on = 0;
        rc_show("BEND", "RESET");
        return;
    }
    rc_push(RC_CC_RESET);
    rc.hold = 0;
    rc.live = 0;
    rc.style[RC_PL] = 0;                            /* it stops the PLAYER and LIVE too */
    rc_show("DATAPHYSIX", "RESET");
}
static void rc_undo(void) { rc_push(RC_CC_UNDO); rc_show("DATAPHYSIX", "UNDO"); }
static void rc_machine(void)
{
    static const char *const NM[RC_NMACH] = {"DEPECHE", "NEW WAVE", "PLAYER"};
    rc.mach = (uint8_t)((rc.mach + 1u) % RC_NMACH);
    rc_show("MACHINE", NM[rc.mach]);
}
