/* SPDX-License-Identifier: GPL-3.0-only
 * DATAPHYSIX bridge (2026 Nicolas Borne / Claude): receives, on MIDI channel 16 (ch == 15 here, 0-indexed), the
 * step-sequencer feedback already sent by src/DATAPHYSIX_ROTO_CONTROL.js (Logic Scripter) on that same channel —
 * see that script's BRIDGE_CC table. Two packet families, exactly mirrored from the script:
 *   - PLAY packet (a step actually sounds): CC108 step, 109 pitch, 110 glide, 111 tie, 112 velocity,
 *     113/114/115 CC A/B/C, 124 gate.
 *   - EDIT packet (a knob/button changed a step, played or not): CC119 editStep, 120 editVelocity,
 *     121/122/123 editCCA/B/C, 125 editGate, 126 editType (0 OFF, 42 NOTE, 85 GLIDE, 127 TIE).
 *   - BEND: CC116 value, 117 style, 118 on/off.
 * This file only turns those CC into a small state struct (dpx_bridge_t) that a UI screen can read and draw; it does
 * not draw anything itself (see docs/dpx_bridge/PLAN.md for the screen, not yet written) and never touches audio or
 * the sequencer's own state: the FM-1 keeps doing whatever it is doing, this is a passive display-only mirror of
 * what Logic's sequencer is playing. No SetParameter-equivalent, no project data touched.
 * Host-tested only (tests/dpx_bridge_test.c): nothing here has been tried on real hardware yet. */
#include <stdint.h>

#define DPX_STEPS 32u

/* the bridge screen's pages (ui_input.c dpx_panel turns ui.dpx_page with SELECT; ui_draw.c draw_dpx_bridge reads it,
 * 2026-12-15, at the author's request for a per-field view like yesterday's iPhone bridge page's tabs) */
enum { DPX_PG_STEPS, DPX_PG_NOTES, DPX_PG_GLIDE, DPX_PG_VELO, DPX_PG_GATE, DPX_PG_CCA, DPX_PG_CCB, DPX_PG_CCC,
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

typedef struct {
    dpx_step_t steps[DPX_STEPS];
    uint8_t cur_step;          /* last CC108: the playing cursor, advances even on a silent/disabled step */
    uint8_t edit_step;         /* last CC119: which step an edit packet (120-126) refers to */
    uint8_t bend_val, bend_style, bend_on;
    uint32_t rx_count;         /* diagnostics: packets accepted on channel 16 since boot */
} dpx_bridge_t;

static dpx_bridge_t dpx;

/* the channel this bridge listens to, 0-indexed (8..15 = MIDI channels 9..16): several DATAPHYSIX instances can run
 * in Logic at once, each on its own dedicated bridge channel over the same wire (2026-12-15, at the author's
 * request); EN_PRESET cycles this while the bridge screen is up (ui_input.c dpx_panel), independently of
 * ui.dpx_page (EN_SELECT). Starts on 15 (channel 16), today's only channel in use, and is not saved with the
 * project: always boots listening to the same channel as before this feature existed. */
static uint8_t dpx_ch = 15u;

static uint32_t dpx_bridge_channel(void) { return dpx_ch; }

static void dpx_bridge_clear(void)                 /* wipe the displayed step/bend state, e.g. right after a
                                                     * channel switch so a stale picture of a different sequence
                                                     * never lingers (2026-12-16); dpx_ch is a separate static, not
                                                     * part of dpx, so it survives this untouched */
{
    dpx = (dpx_bridge_t){0};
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

/* called from seq.c's midi_block() for every CC on the channel dpx_bridge_channel() picks, before the generic MIDI
 * LEARN path: that channel is DATAPHYSIX's dedicated feedback channel (see the script's CLAUDE.md), never learned.
 * Returns 1 if the CC was one of ours (caller should `continue`, not fall through to learn_cc), 0 otherwise (a CC
 * outside 108-126 on that channel falls through as normal, though the script never sends those). */
static int dpx_bridge_cc(uint32_t cc, uint32_t v)
{
    switch (cc) {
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
    case 116: dpx.bend_val = (uint8_t)v; return 1;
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
    default: return 0;      /* channel 16 but not a DATAPHYSIX CC: let it fall through as before */
    }
}

/* called from seq.c's midi_block() for every CC, on any channel, before the generic MIDI LEARN path, and from
 * the browser simulator's sim_dpx_cc() the same way (2026-12-16): CC127 is a remote view-select command, decoded
 * on ANY channel regardless of dpx_bridge_channel() -- it is what picks that channel, so gating it by the very
 * thing it sets would make it unusable. Meant for a small, separate Logic track (its own tiny script, on its own
 * dedicated Roto knob) that just forwards that knob's value as CC127, so the watched channel can be chosen from
 * the Roto without being on any particular DATAPHYSIX sequencer track. Every other CC is still gated by channel as
 * before. Returns 1 if the CC was ours (caller should `continue`), 0 otherwise. */
static int dpx_bridge_cc_any(uint32_t ch, uint32_t cc, uint32_t v)
{
    if (cc == 127u) {
        dpx_bridge_set_channel(v * 7u / 127u);
        return 1;
    }
    return ch == dpx_bridge_channel() ? dpx_bridge_cc(cc, v) : 0;
}
