/* SPDX-License-Identifier: GPL-3.0-only
 * DATAPHYSIX bridge (2026 Nicolas Borne / Claude): receives, on MIDI channel 16 (ch == 15 here, 0-indexed), the
 * step-sequencer feedback already sent by src/DATAPHYSIX_ROTO_CONTROL.js (Logic Scripter) on that same channel —
 * see that script's BRIDGE_CC table. Packet families, exactly mirrored from the script:
 *   - PLAY packet (a step actually sounds): CC108 step, 109 pitch, 110 glide, 111 tie, 112 velocity,
 *     113/114/115 CC A/B/C, 124 gate.
 *   - EDIT packet (a knob/button changed a step, played or not): CC119 editStep, 120 editVelocity,
 *     121/122/123 editCCA/B/C, 125 editGate, 126 editType (0 OFF, 42 NOTE, 85 GLIDE, 127 TIE).
 *   - BEND: CC116 value, 117 style, 118 on/off.
 *   - SONG (2026-12-22, script 20.224, songShortName()/bridgeSongFeedback()): CC80-95, one ASCII character each
 *     (space-padded to DPX_NAME_LEN by the script, so trailing spaces here are real data, not an artefact -- the
 *     UI trims them for display), CC96/97 the current tempo, high/low byte base 128 (hi*128+lo).
 *   - BEND SHAPE (2026-12-30, script 20.247): the whole phrase, sent ahead of being played, so the BEND page can draw
 *     the pattern and not only the present value: CC50 start (length in half beats), 51 anchor (point = value * 8),
 *     52 one point (0-127, 64 = no bend; the next one follows it), 53 end: what came is now the shape shown (1 BEND,
 *     2 LFO PITCH); 54/55 the position in the phrase (14 bits); 56 bend range in semitones; 57 mode (0 nothing,
 *     1 BEND, 2 LFO, 3 freehand; + 8 the next phrase is ready); 62/63 the phrase's height, its largest bend in tenths of a
 *     semitone (the points are scaled to it, so a drift of 1 semitone is as sharp as a dive of 24); 58 amplitude; 59 length (0 auto, 1 2 4 8 bars).
 *     CC116 used to come out as 0, 64 or 127 only (a units bug in the script): fixed there, same version.
 *   - CHORD (script 20.247): CC60 the root (0-11, 127 none), CC61 the quality of the PLAYER's current chord.
 * This file only turns those CC into a small state struct (dpx_bridge_t) that a UI screen can read and draw; it does
 * not draw anything itself except the footer line added for SONG/BPM (ui_draw.c draw_dpx_bridge, see
 * docs/dpx_bridge/PLAN.md) and never touches audio or the sequencer's own state: the FM-1 keeps doing whatever it
 * is doing, this is a passive display-only mirror of what Logic's sequencer is playing. No SetParameter-equivalent,
 * no project data touched.
 * Host-tested only (tests/dpx_bridge_test.c): nothing here has been tried on real hardware yet. */
#include <stdint.h>

#define DPX_STEPS 32u
#define DPX_NAME_LEN 16u
#define DPX_PTS 96u                                /* the BEND phrase as the script sends it: 96 points */

/* the bridge screen's pages (ui_input.c dpx_panel turns ui.dpx_page with SELECT; ui_draw.c draw_dpx_bridge reads it,
 * 2026-12-15, at the author's request for a per-field view like yesterday's iPhone bridge page's tabs) */
enum { DPX_PG_STEPS, DPX_PG_BEND, DPX_PG_NOTES, DPX_PG_GLIDE, DPX_PG_VELO, DPX_PG_GATE, DPX_PG_CCA, DPX_PG_CCB, DPX_PG_CCC,
       DPX_PG_ACCORDS,     /* 2027-01-01 (script 20.253): HARMO / ACCOMPAGNEMENT, canal 8 fixe, voir dpx_acc_t below */
       DPX_PG_GAMME,       /* 2027-01-02 (script 20.254): nom de la gamme/maqam en cours, canal 8 fixe aussi, voir
                            * dpx_gamme_t below -- la racine elle-meme reste lue sur le pont principal (dpx.root_pc) */
       DPX_PG_GEN,         /* 2027-01-02 (script 20.254): les 5 generateurs (DM/NW/ORIENT/JOUEUR/MATH), canal 8 fixe,
                            * voir dpx_gen_t below */
       DPX_PG_COUNT };

typedef struct {
    uint8_t type;          /* 0 off, 1 note, 2 glide, 3 tie (decoded from the 0/42/85/127 encoding) */
    uint8_t pitch;          /* last PLAY packet's CC109: a MIDI note number (0-127) */
    uint8_t played;         /* this step has had a real PLAY packet since boot (pitch is meaningful): the NOTES page
                              * (ui_draw.c dpx_cell_text) shows nothing for an active step set only by an EDIT
                              * packet (CC126), never actually played, rather than a stale 0 / "C-1" */
    uint8_t velocity;
    uint8_t cc_a, cc_b, cc_c;
    uint8_t gate;
} dpx_step_t;

/* CC64 + n: a position (0..) for the lists and switches, 0..127 for the three densities and SURPRISE */
enum { DM_M_STYLE, DM_M_BASS, DM_M_DENS, NW_M_STYLE, NW_M_BASS, NW_M_DENS, PL_M_PLAYER, PL_M_FOLLOW, PL_M_LEAD, DPX_M_HOLD,
       DPX_M_LIVE, BD_M_SURP, BD_M_AUTO, DPX_NMACH };
typedef struct {
    dpx_step_t steps[DPX_STEPS];
    uint8_t cur_step;          /* last CC108: the playing cursor, advances even on a silent/disabled step */
    uint8_t edit_step;         /* last CC119: which step an edit packet (120-126) refers to */
    uint8_t bend_val, bend_style, bend_on;
    uint8_t shape[DPX_PTS], shape_rx[DPX_PTS];     /* the phrase shown / the one coming in (swapped by CC53) */
    uint8_t shape_i, shape_kind;                    /* where the next point goes; 0 no shape yet, 1 BEND, 2 LFO PITCH */
    uint8_t len2, len2_rx;                          /* the phrase's length in half beats, shown / coming in */
    uint8_t ph_hi;
    uint16_t peak, peak_rx;                         /* the height of the shape, tenths of a semitone */
    uint16_t phase;                                 /* the position in the phrase, 0..16383 (CC54/55) */
    uint32_t phase_n;                               /* counts the positions received: the screen times them itself */
    uint8_t bend_seen;                              /* CC116 has arrived (0 is a real value: all the way down) */
    uint8_t range, mode, amp, lensel;               /* CC56..59 */
    uint8_t chord_r, chord_q;                       /* CC60 + 1 (0 none), CC61 */
    uint8_t name_raw[DPX_NAME_LEN];   /* CC80-95 as received, one byte per position, space (32) until set */
    char name[DPX_NAME_LEN + 1u];    /* name_raw with trailing spaces trimmed and a terminator added, recomputed
                                      * by dpx_name_trim on every CC80-95 (dpx_bridge.c keeps this in sync so
                                      * ui_draw.c never has to trim or null-terminate anything itself) */
    uint8_t bpm_hi;             /* last CC96 (0 until it arrives) */
    uint16_t bpm;               /* bpm_hi * 128 + last CC97 (0 until that pair has both arrived at least once) */
    uint8_t loop_start;         /* 2026-12-25 (script 20.228): last CC98, first step of the loop (0-31) */
    uint8_t loop_len;           /* last CC99, loop length in steps (1-32); 0 = not received yet (older script) */
    uint8_t root_pc;            /* last CC101, current root note 0-11 (C..B); root_ok says whether it has arrived */
    uint8_t root_ok;
    uint32_t rx_count;         /* the steps received (CC108): the UI times them (dpx_remote.c rc_running) */
    uint8_t mach[DPX_NMACH];   /* 2026-12-30 (script 20.249): CC64..76, where the remote's settings really stand (enum below) */
    uint16_t mach_ok;          /* bit n: CC64 + n has arrived */
    uint32_t mach_n;           /* counts them: the UI takes them over (dpx_remote.c rc_take) */
} dpx_bridge_t;

/* ACCORDS (2027-01-01, script 20.253, bridgeAccordsFeedback): the FM-1's ACCORDS page. Received on a FIXED
 * channel (9 here, 0-indexed: MIDI channel 8) regardless of dpx_bridge_channel() -- it always follows the FIRST
 * sequencer (the one on the main bridge, channel 16), never whichever of the 8 instances the bridge channel
 * selector currently shows. For that reason it is its own struct, separate from dpx_bridge_t, and dpx_bridge_clear
 * (called on a channel switch) never touches it: switching which sequencer's steps are on screen must not blank
 * the ACCORDS page, which isn't about that sequencer at all. Names arrive as plain ASCII text from the script
 * (CC2-17 the bank/style name, CC18-25 the chord), not a numeric code: no quality table to keep in sync with
 * DATAPHYSIX_ROTO_CONTROL.js here, unlike PLAYER_KNOB/BEND_STYLES/JOUEUR_NAMES (dpx_remote.c). */
#define DPX_ACC_CH 7u                 /* MIDI channel 8, 0-indexed, fixed: never the selectable dpx_bridge_channel() */
#define DPX_ACC_NAME_LEN 16u
#define DPX_ACC_CHORD_LEN 8u
typedef struct {
    uint8_t mode;                      /* last CC0: 0 none, 1 HARMO, 2 ACCOMPAGNEMENT */
    uint8_t hold;                      /* last CC1: 0/127 */
    uint8_t name_raw[DPX_ACC_NAME_LEN];
    char name[DPX_ACC_NAME_LEN + 1u];
    uint8_t chord_raw[DPX_ACC_CHORD_LEN];
    char chord[DPX_ACC_CHORD_LEN + 1u];
    uint32_t rx_count;                  /* anything at all received on this channel yet (0 = Logic hasn't sent) */
} dpx_acc_t;
static dpx_acc_t dpx_acc;

static void dpx_acc_trim(char *dst, const uint8_t *raw, uint32_t len)  /* same cleanup as dpx_name_trim, generalised:
                                                                        * non-printable -> space, trailing spaces cut */
{
    uint32_t i, n = 0u;
    for (i = 0; i < len; i++) {
        uint8_t c = raw[i];
        dst[i] = (char)((c >= 32u && c <= 126u) ? c : 32u);
        if (dst[i] != ' ')
            n = i + 1u;
    }
    dst[n] = 0;
}
static int dpx_acc_cc(uint32_t cc, uint32_t v)   /* channel already checked by the caller (DPX_ACC_CH) */
{
    if (cc == 0u) { dpx_acc.mode = (uint8_t)v; dpx_acc.rx_count++; return 1; }
    if (cc == 1u) { dpx_acc.hold = (uint8_t)v; dpx_acc.rx_count++; return 1; }
    if (cc >= 2u && cc <= 17u) {
        dpx_acc.name_raw[cc - 2u] = (uint8_t)v;
        dpx_acc_trim(dpx_acc.name, dpx_acc.name_raw, DPX_ACC_NAME_LEN);
        dpx_acc.rx_count++;
        return 1;
    }
    if (cc >= 18u && cc <= 25u) {
        dpx_acc.chord_raw[cc - 18u] = (uint8_t)v;
        dpx_acc_trim(dpx_acc.chord, dpx_acc.chord_raw, DPX_ACC_CHORD_LEN);
        dpx_acc.rx_count++;
        return 1;
    }
    return 0;
}

/* GAMME (2027-01-02, script 20.254, bridgeGammeFeedback): the name of the scale actually in force -- already
 * MAQAM-priority-resolved by the script's currentScaleName(), so nothing here has to know about MAQAM vs SCALE at
 * all, just display the string it gets. Same fixed channel 8 as ACCORDS (DPX_ACC_CH), same reasoning for being its
 * own tiny struct outside dpx_bridge_t (never cleared by dpx_bridge_clear(), not tied to which of the 8 sequencer
 * instances the main bridge currently shows). The root note is NOT resent here: it is already on the main bridge
 * (CC101, dpx.root_pc / dpx.root_ok) and is reused as-is for display. */
#define DPX_GAMME_NAME_LEN 16u
typedef struct {
    uint8_t name_raw[DPX_GAMME_NAME_LEN];
    char name[DPX_GAMME_NAME_LEN + 1u];
    uint32_t rx_count;
} dpx_gamme_t;
static dpx_gamme_t dpx_gamme;

static int dpx_gamme_cc(uint32_t cc, uint32_t v)   /* channel already checked by the caller (DPX_ACC_CH), CC95-110 */
{
    if (cc >= 95u && cc <= 110u) {
        dpx_gamme.name_raw[cc - 95u] = (uint8_t)v;
        dpx_acc_trim(dpx_gamme.name, dpx_gamme.name_raw, DPX_GAMME_NAME_LEN);
        dpx_gamme.rx_count++;
        return 1;
    }
    return 0;
}

/* GENERATEURS (2027-01-02, script 20.254, bridgeGenFeedback): the five layers the author actually toggles on/off to
 * add a generative part over the sequence (DM, NW, ORIENT, JOUEUR, MATH/MELODIC MATH), each a 12-char ASCII name
 * ("-" when off) plus an on/off byte -- same fixed channel 8, same struct-outside-dpx_bridge_t reasoning as ACCORDS
 * and GAMME above. ORIENT's on/off byte is the one exception: not a plain 0/127 flag but 2 independent bits
 * (bit0 = rhythm, bit1 = basse), since the author can run either half alone. */
#define DPX_GEN_NAME_LEN 12u
#define DPX_GEN_N 5u
enum { DPX_GEN_DM, DPX_GEN_NW, DPX_GEN_ORIENT, DPX_GEN_JOUEUR, DPX_GEN_MATH };
typedef struct {
    uint8_t name_raw[DPX_GEN_N][DPX_GEN_NAME_LEN];
    char name[DPX_GEN_N][DPX_GEN_NAME_LEN + 1u];
    uint8_t on[DPX_GEN_N];       /* plain 0/127 for DM/NW/JOUEUR/MATH; for ORIENT, bit0 rhythm, bit1 basse (0-3) */
    uint32_t rx_count;
} dpx_gen_t;
static dpx_gen_t dpx_gen;

static int dpx_gen_cc(uint32_t cc, uint32_t v)     /* channel already checked by the caller (DPX_ACC_CH), CC30-94 */
{
    static const uint8_t name_lo[DPX_GEN_N] = { 30u, 43u, 56u, 69u, 82u };   /* first name CC of each layer */
    static const uint8_t on_cc[DPX_GEN_N]   = { 42u, 55u, 68u, 81u, 94u };   /* that layer's on/off CC */
    uint32_t i;
    for (i = 0; i < DPX_GEN_N; i++) {
        if (cc >= name_lo[i] && cc < name_lo[i] + DPX_GEN_NAME_LEN) {
            dpx_gen.name_raw[i][cc - name_lo[i]] = (uint8_t)v;
            dpx_acc_trim(dpx_gen.name[i], dpx_gen.name_raw[i], DPX_GEN_NAME_LEN);
            dpx_gen.rx_count++;
            return 1;
        }
        if (cc == on_cc[i]) {
            dpx_gen.on[i] = (uint8_t)(i == DPX_GEN_ORIENT ? v & 3u : (v ? 1u : 0u));
            dpx_gen.rx_count++;
            return 1;
        }
    }
    return 0;
}

static dpx_bridge_t dpx;
static uint32_t dpx_heard;     /* bridge CCs taken since power-on, any channel watched: 0 = Logic has not answered yet */

/* the channel this bridge listens to, 0-indexed (8..15 = MIDI channels 9..16): several DATAPHYSIX instances can run
 * in Logic at once, each on its own dedicated bridge channel over the same wire (2026-12-15, at the author's
 * request); EN_PRESET cycles this while the bridge screen is up (ui_input.c dpx_panel), independently of
 * ui.dpx_page (EN_SELECT). Starts on 15 (channel 16), today's only channel in use, and is not saved with the
 * project: always boots listening to the same channel as before this feature existed. */
static uint8_t dpx_ch = 15u;

/* which of the bridge's pages is shown (DPX_PG_STEPS/NOTES/.../CCC): kept here, not in ui.dpx_bridge's struct,
 * because dpx_bridge.c is textually included (via seq.c) before ui.c in the unity build and so cannot name the
 * ui struct; ui_input.c (SELECT, relative) and the remote CC100 selector below (absolute, any channel) both go
 * through dpx_bridge_cycle_page() / dpx_bridge_set_page(), and ui_draw.c reads it back with dpx_bridge_page()
 * (2026-12-16, replacing the former ui.dpx_page field, same storage rules as dpx_ch above) */
static uint8_t dpx_page;
static int32_t dpx_page_pend = -1;   /* 2026-12-25 (the author's report): a page picked by remote CC100 (the S1's
                                      * LFO knob, continuous, relayed by DATAPHYSIX_S1_VIEW.js) was flashing to
                                      * DPX_PG_CCC at step 1 and reverting to it at Stop, whatever page was chosen --
                                      * a single one-off CC100 value, not a deliberate knob turn (which sends a
                                      * smooth run of CC messages, several of which quantize to the same page).
                                      * dpx_bridge_cc_any_remote_page below now requires the SAME target page on two
                                      * CC100 messages in a row before it actually switches dpx_page; a lone stray
                                      * value is held pending and dropped the moment anything else arrives (another
                                      * page, or the pending slot being read without confirmation by the next call).
                                      * EN_SELECT (ui_input.c dpx_panel) is untouched -- it still switches at once. */

static uint32_t dpx_bridge_channel(void) { return dpx_ch; }
static uint32_t dpx_bridge_page(void) { return dpx_page; }

static void dpx_bridge_clear(void)                 /* wipe the displayed step/bend state, e.g. right after a
                                                     * channel switch so a stale picture of a different sequence
                                                     * never lingers (2026-12-16); dpx_ch is a separate static, not
                                                     * part of dpx, so it survives this untouched */
{
    dpx = (dpx_bridge_t){0};
    dpx_heard = 0;
}

static void dpx_bridge_set_channel(uint32_t idx)   /* idx 0..7 -> channel 9..16, absolute (not relative like
                                                     * dpx_bridge_cycle_channel below): for a remote selector, e.g.
                                                     * a Roto knob on its own dedicated Logic track, independent of
                                                     * whichever DATAPHYSIX instance is loaded (2026-12-16, the
                                                     * author's request: pick the watched channel from the Roto
                                                     * without being on a particular sequencer track at all) */
{
    if (idx > 7u)
        idx = 7u;
    dpx_ch = (uint8_t)(8u + idx);
    dpx_bridge_clear();
}

static void dpx_bridge_set_page(uint32_t idx)      /* idx 0..DPX_PG_COUNT-1, absolute: the remote selector's twin
                                                     * of dpx_bridge_set_channel above (2026-12-16, same request --
                                                     * a second Roland S1 knob, this one picking the page instead
                                                     * of the channel). Does NOT clear dpx: switching page only
                                                     * changes which field of the SAME steps is shown, nothing is
                                                     * stale the way a channel switch leaves a different sequence's
                                                     * data behind. */
{
    if (idx > DPX_PG_COUNT - 1u)
        idx = DPX_PG_COUNT - 1u;
    dpx_page = (uint8_t)idx;
}

static void dpx_bridge_cycle_page(int32_t dir)     /* SELECT, relative, wraps -- the bridge screen's own former
                                                     * direct ui.dpx_page manipulation, moved here (2026-12-16) */
{
    dpx_page = (uint8_t)((dpx_page + DPX_PG_COUNT + (dir > 0 ? 1 : -1)) % DPX_PG_COUNT);
}

static void dpx_bridge_cycle_channel(int32_t dir)
{
    int32_t ch = (int32_t)dpx_ch + (dir > 0 ? 1 : -1);
    if (ch < 8)
        ch = 15;
    else if (ch > 15)
        ch = 8;
    dpx_ch = (uint8_t)ch;
    /* 2026-12-16 (the author's report): without this, switching channel kept showing whatever the PREVIOUS
     * channel's instance last sent, until that other instance's own next message happened to overwrite every
     * cell -- which can take a while, or forever, if it isn't currently playing or being edited. The screen
     * itself redraws every frame regardless (draw_dpx_bridge has no dirty/change gate), so a browser reload
     * "fixing" it was never really a redraw problem: reloading just reset this same state to zero, and then
     * looked right only because the instance on the (re-)default channel happened to send something soon after.
     * Same cause on real hardware: a blank screen right after turning PRESET, filling in as the new channel's
     * instance plays or is edited, is the honest state -- there is nothing to show yet, rather than a leftover
     * picture of a different sequence. */
    dpx_bridge_clear();
}

static uint8_t dpx_decode_type(uint32_t v)         /* mirrors the script's [0,42,85,127][OFF,NOTE,GLIDE,TIE] */
{
    return v >= 106u ? 3u : v >= 64u ? 2u : v >= 21u ? 1u : 0u;
}

/* rebuilds dpx.name from dpx.name_raw: copies every byte up to DPX_NAME_LEN, clamped to a printable ASCII range
 * (the script only ever sends 32-126, but a garbled or zero byte -- e.g. a single stray CC before the first full
 * burst -- must not break the string or show a control character), then drops trailing spaces and terminates.
 * Called after every CC80-95 (2026-12-22, script 20.224's bridgeSongFeedback): cheap (16 bytes) and keeps
 * dpx.name always valid for ui_draw.c, which never trims or null-terminates anything itself. */
static void dpx_name_trim(void)
{
    uint32_t i, len = 0u;
    for (i = 0; i < DPX_NAME_LEN; i++) {
        uint8_t c = dpx.name_raw[i];
        dpx.name[i] = (char)((c >= 32u && c <= 126u) ? c : 32u);
        if (dpx.name[i] != ' ')
            len = i + 1u;
    }
    dpx.name[len] = 0;
}

/* called from seq.c's midi_block() for every CC on the channel dpx_bridge_channel() picks, before the generic MIDI
 * LEARN path: that channel is DATAPHYSIX's dedicated feedback channel (see the script's CLAUDE.md), never learned.
 * Returns 1 if the CC was one of ours (caller should `continue`, not fall through to learn_cc), 0 otherwise (a CC
 * the script does not send on that channel falls through as normal). */
static int dpx_bridge_cc(uint32_t cc, uint32_t v)
{
    if (cc >= 80u && cc <= 95u) {           /* 2026-12-22, script 20.224: song name, one ASCII char per CC */
        dpx.name_raw[cc - 80u] = (uint8_t)v;
        dpx_name_trim();
        return 1;
    }
    switch (cc) {
    case 50: dpx.len2_rx = (uint8_t)v; dpx.shape_i = 0; return 1;
    case 51: dpx.shape_i = (uint8_t)(v * 8u < DPX_PTS ? v * 8u : 0u); return 1;
    case 52: if (dpx.shape_i < DPX_PTS) dpx.shape_rx[dpx.shape_i++] = (uint8_t)v; return 1;
    case 53: {                                      /* the phrase begins: its shape is the one shown from now on */
        uint32_t i;
        for (i = 0; i < DPX_PTS; i++)
            dpx.shape[i] = dpx.shape_rx[i];
        dpx.len2 = dpx.len2_rx ? dpx.len2_rx : 8u;
        dpx.shape_kind = (uint8_t)v;
        dpx.peak = dpx.peak_rx;
        return 1;
    }
    case 54: dpx.ph_hi = (uint8_t)v; return 1;
    case 55: dpx.phase = (uint16_t)(dpx.ph_hi * 128u + v); dpx.phase_n++; return 1;
    case 56: dpx.range = (uint8_t)v; return 1;
    case 57: dpx.mode = (uint8_t)v; return 1;
    case 58: dpx.amp = (uint8_t)v; return 1;
    case 59: dpx.lensel = (uint8_t)v; return 1;
    case 62: dpx.peak_rx = (uint16_t)(v * 128u); return 1;
    case 63: dpx.peak_rx = (uint16_t)((dpx.peak_rx & 0x3F80u) | v); return 1;
    case 60: dpx.chord_r = (uint8_t)(v < 12u ? v + 1u : 0u); return 1;
    case 61: dpx.chord_q = (uint8_t)v; return 1;
    case 96: dpx.bpm_hi = (uint8_t)v; return 1;                       /* 2026-12-22: BPM high byte */
    case 97: dpx.bpm = (uint16_t)(dpx.bpm_hi * 128u + v); return 1;   /* 2026-12-22: BPM low byte, completes it */
    case 98: dpx.loop_start = (uint8_t)(v % DPX_STEPS); return 1;      /* 2026-12-25 (script 20.228, never decoded */
    case 99: dpx.loop_len = (uint8_t)(v > DPX_STEPS ? DPX_STEPS : v); return 1; /* until now: they fell through to */
    case 101: dpx.root_pc = (uint8_t)(v % 12u); dpx.root_ok = 1u; return 1;    /* MIDI LEARN, see the audit)    */
    /* 2026-12-25 (script 20.237): the edit/gate CCs moved off 120-126, which are MIDI channel mode messages (All
     * Sound Off, Reset All Controllers, Local Control, All Notes Off, Omni, Mono) that any other device listening on
     * this channel would obey. New numbers below; the old 120-126 cases further down stay, so an older script
     * still works. */
    case 102: dpx.steps[dpx.edit_step].velocity = (uint8_t)v; return 1;
    case 103: dpx.steps[dpx.edit_step].cc_a = (uint8_t)v; return 1;
    case 104: dpx.steps[dpx.edit_step].cc_b = (uint8_t)v; return 1;
    case 105: dpx.steps[dpx.edit_step].cc_c = (uint8_t)v; return 1;
    case 106: dpx.steps[dpx.cur_step].gate = (uint8_t)v; return 1;
    case 107: dpx.steps[dpx.edit_step].gate = (uint8_t)v; return 1;
    case 79:  dpx.steps[dpx.edit_step].type = dpx_decode_type(v); return 1;
    case 108: dpx.cur_step = (uint8_t)(v % DPX_STEPS); dpx.rx_count++; return 1;
    case 109: dpx.steps[dpx.cur_step].type = 1u; /* a PLAY packet always means a real note: NOTE at least */
               dpx.steps[dpx.cur_step].pitch = (uint8_t)v;   /* 2026-12-15: kept for the NOTES page (ui_draw.c) */
               dpx.steps[dpx.cur_step].played = 1u;
               return 1;
    case 110: dpx.steps[dpx.cur_step].type = v ? 2u : dpx.steps[dpx.cur_step].type; return 1;
    case 111: dpx.steps[dpx.cur_step].type = v ? 3u : dpx.steps[dpx.cur_step].type; return 1;
    case 112: dpx.steps[dpx.cur_step].velocity = (uint8_t)v; return 1;
    case 113: dpx.steps[dpx.cur_step].cc_a = (uint8_t)v; return 1;
    case 114: dpx.steps[dpx.cur_step].cc_b = (uint8_t)v; return 1;
    case 115: dpx.steps[dpx.cur_step].cc_c = (uint8_t)v; return 1;
    case 116: dpx.bend_val = (uint8_t)v; dpx.bend_seen = 1u; return 1;
    case 117: dpx.bend_style = (uint8_t)v; return 1;
    case 118: dpx.bend_on = v ? 1u : 0u; return 1;
    case 119: dpx.edit_step = (uint8_t)(v % DPX_STEPS); return 1;
    case 120: dpx.steps[dpx.edit_step].velocity = (uint8_t)v; return 1;
    case 121: dpx.steps[dpx.edit_step].cc_a = (uint8_t)v; return 1;
    case 122: dpx.steps[dpx.edit_step].cc_b = (uint8_t)v; return 1;
    case 123: dpx.steps[dpx.edit_step].cc_c = (uint8_t)v; return 1;
    case 124: dpx.steps[dpx.cur_step].gate = (uint8_t)v; return 1;
    case 125: dpx.steps[dpx.edit_step].gate = (uint8_t)v; return 1;
    case 126: dpx.steps[dpx.edit_step].type = dpx_decode_type(v); return 1;
    default:
        if (cc >= 64u && cc < 64u + DPX_NMACH) {
            dpx.mach[cc - 64u] = (uint8_t)v;
            dpx.mach_ok |= (uint16_t)(1u << (cc - 64u));
            dpx.mach_n++;
            return 1;
        }
        return 0;           /* channel 16 but not a DATAPHYSIX CC: let it fall through as before */
    }
}

/* called from seq.c's midi_block() for every CC, on any channel, before the generic MIDI LEARN path, and from
 * the browser simulator's sim_dpx_cc() the same way: CC127 and CC100 are remote selector commands, independent of
 * dpx_bridge_channel() -- CC127 picks that very channel, so gating it by the thing it sets would make it unusable;
 * CC100 picks the page (DPX_PG_STEPS..CCC) the same way, for a second knob on the same remote (2026-12-16, the
 * author's own idea: a Roland S1, CC3/LFO -> page, CC12/Waveform -> channel, both forwarded as-is by a tiny
 * dedicated Logic script, same spirit as DATAPHYSIX_FM1_VIEW.js). BUT (2026-12-16, same day, a real bug the author
 * hit at once): independent of dpx_bridge_channel() does NOT mean independent of the WIRE channel too -- CC100 in
 * particular is already in heavy use elsewhere in DATAPHYSIX_ROTO_CONTROL.js on OTHER channels for entirely
 * unrelated things (channel 11's own LED chase for the Roto's step buttons, ledChaseStep/ledChaseRestore, sends a
 * real CC100 at every Play and Stop; channel 13's RANDOM CC A/B/C push is CC100 too) -- none of that is remotely
 * related to this bridge, but a channel-agnostic check can't tell the difference, so it was hijacking the page the
 * instant the sequence played a note. CC127 happened to be safe by luck (truly unused anywhere else in that
 * script, on any channel), but nothing else in the 0-126 range can be trusted the same way; this family of
 * commands is dedicated to channel 16, same convention as the DATAPHYSIX_FM1_VIEW.js / DATAPHYSIX_S1_VIEW.js
 * tracks that send them, and gating them there removes the ambiguity instead of hoping for another lucky number.
 * Every other CC is still gated by dpx_bridge_channel() as before. Returns 1 if the CC was ours (caller should
 * `continue`), 0 otherwise. */
static int dpx_bridge_cc_any(uint32_t ch, uint32_t cc, uint32_t v)
{
    if (ch == DPX_ACC_CH) {                             /* channel 8 only, fixed, regardless of dpx_bridge_channel()
                                                         * and of whichever page is shown: the ACCORDS/GAMME/GEN
                                                         * feeds are always decoded, even when their page is not the
                                                         * one on screen, same as the chord box in dpx_header
                                                         * already works for CC60/61 on channel 16 */
        if (dpx_acc_cc(cc, v))
            return 1;
        if (dpx_gamme_cc(cc, v))
            return 1;
        return dpx_gen_cc(cc, v);
    }
    if (ch == 15u) {                                    /* channel 16 only, regardless of dpx_bridge_channel() */
        if (cc == 127u) {
            dpx_bridge_set_channel((v * 7u + 63u) / 127u);   /* 2026-12-25: rounded, not truncated: an 8-step
                                                               * knob sends round(i * 127 / 7), and 18, 36, 54 fell
                                                               * one position short (channels 10, 11, 12) */
            return 1;
        }
        if (cc == 100u) {
            uint32_t target = (v * (DPX_PG_COUNT - 1u) + 63u) / 127u;      /* rounded, same reason */
            if (dpx_page_pend == (int32_t)target)
                dpx_bridge_set_page(target);          /* confirmed by a second message: a real knob turn */
            else
                dpx_page_pend = (int32_t)target;       /* first sighting: held, not applied yet */
            return 1;
        }
    }
    if (ch != dpx_bridge_channel() || !dpx_bridge_cc(cc, v))
        return 0;
    dpx_heard++;
    return 1;
}
