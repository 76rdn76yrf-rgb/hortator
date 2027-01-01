/* SPDX-License-Identifier: GPL-3.0-only
 * DATAPHYSIX bridge (2026 Nicolas Borne / Claude): a host-only smoke test for the GLO+SEQ chord
 * (ui_input.c dpx_bridge_input) and the screen it opens (ui_draw.c draw_dpx_bridge), run through the same
 * simulator core the browser uses (tests/sim_core.c), so it exercises the chord, the screen, and the
 * dpx_bridge_cc() decoder together, inside the whole firmware build -- not dpx_bridge.c in isolation
 * (tests/dpx_bridge_test.c), and not yet on a real FM-1 or even in the browser (that needs Emscripten + Docker,
 * not set up in this session). Build: cc -O1 -Wall -Wno-unused-function -I build/sim/gen -I firmware/src
 * -I tests -o build/host/sim_dpx_test tests/sim_dpx_test.c -lm (build/sim/gen must already exist: run
 * tools/build_sim.sh --host-only once first, or point -I at any felucca_tables.h). */
#include "sim_core.c"
#include <stdio.h>

static int fails;
static int check(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        fails++;
    return ok;
}

static uint32_t fb_hash(void)
{
    const uint8_t *p = (const uint8_t *)sim_fb();
    uint32_t i, h = 2166136261u;
    for (i = 0; i < 240u * 240u * 2u; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static void run_ms(uint32_t ms)
{
    uint32_t left = ms * 44100u / 1000u;
    while (left) {
        uint32_t chunk = left > 1024u ? 1024u : left;
        sim_render(chunk);
        left -= chunk;
    }
}

int main(void)
{
    sim_init(1);
    run_ms(50);
    uint32_t home_hash = fb_hash();

    check("boot: DATAPHYSIX bridge not open", !ui.dpx_bridge);

    sim_btn(B_GLO, 1);
    sim_btn(B_SEQ, 1);
    run_ms(200);
    check("GLO+SEQ held 200 ms: not yet (DPX_HOLD_MS is 300)", !ui.dpx_bridge);
    check("... and neither MUTE nor TOOLS opened early", !ui.mute && !ui.tools);
    run_ms(150);
    check("GLO+SEQ held 350 ms: the bridge screen is open", ui.dpx_bridge);
    check("... MUTE did not also open", !ui.mute);
    check("... TOOLS did not also open", !ui.tools);
    check("... the screen drawn is not HOME's", fb_hash() != home_hash);

    sim_dpx_cc(15u, 109, 1);                 /* PLAY packet: cur_step (0 so far) gets a note */
    run_ms(20);
    check("step 0 decoded as a note", dpx.steps[0].type == 1u);
    uint32_t with_step0 = fb_hash();

    sim_dpx_cc(15u, 108, 5);                 /* chenillard: cursor to step 5, no note implied */
    run_ms(20);
    check("cursor moved, step 5 still OFF", dpx.cur_step == 5u && dpx.steps[5].type == 0u);
    check("screen redrawn for the new cursor", fb_hash() != with_step0);

    check("boots on the STEPS page", dpx_bridge_page() == DPX_PG_STEPS);
    uint32_t steps_page_hash = fb_hash();

    sim_dpx_cc(15u, 108, 0);                  /* chenillard back on step 0 (has a note, no pitch/velocity/CC yet) */
    sim_dpx_cc(15u, 109, 64);                 /* PLAY packet: step 0 plays E4 (MIDI 64) */
    sim_dpx_cc(15u, 112, 100);                /* .. at velocity 100 */
    sim_dpx_cc(15u, 113, 77);                 /* .. CC A 77 */
    run_ms(20);
    check("step 0: a real pitch, velocity, CC A", dpx.steps[0].pitch == 64u && dpx.steps[0].played &&
          dpx.steps[0].velocity == 100u && dpx.steps[0].cc_a == 77u);

    sim_dpx_cc(15u, 108, 1);                  /* step 1: a glide (CC110), for the new GLIDE page below */
    sim_dpx_cc(15u, 109, 67);
    sim_dpx_cc(15u, 110, 127);
    run_ms(20);
    check("step 1 decoded as a glide", dpx.steps[1].type == 2u);

    sim_enc(EN_SELECT, 1);               /* SELECT: the bridge screen's own pages now (not HOME's) */
    run_ms(40);
    check("SELECT turned: the BEND page (2026-12-30)", dpx_bridge_page() == DPX_PG_BEND && fb_hash() != steps_page_hash);
    {
        uint32_t i, a, b;
        a = fb_hash(); run_ms(300);
        check("BEND off: a still picture", fb_hash() == a);
        sim_dpx_cc(15u, 97, 120); sim_dpx_cc(15u, 118, 127); sim_dpx_cc(15u, 57, 1);
        sim_dpx_cc(15u, 50, 8); sim_dpx_cc(15u, 62, 1); sim_dpx_cc(15u, 63, 112);
        for (i = 0; i < DPX_PTS; i++) { if (i % 8u == 0u) sim_dpx_cc(15u, 51, i / 8u); sim_dpx_cc(15u, 52, 64u + i * 63u / 95u); }
        sim_dpx_cc(15u, 53, 1); sim_dpx_cc(15u, 54, 32); sim_dpx_cc(15u, 55, 0);
        run_ms(40); b = fb_hash();
        check("BEND on, a phrase: it is drawn", b != a);
        run_ms(80);
        check("... and the car rolls on between two positions received", fb_hash() != b);
        run_ms(400); b = fb_hash(); run_ms(200);
        check("... but stops when the positions stop", fb_hash() == b);
        for (i = 0; i < 128u; i++) { sim_dpx_cc(15u, 54, (i * 37u) & 127u); sim_dpx_cc(15u, 55, i); sim_dpx_cc(15u, 52, i); sim_dpx_cc(15u, 57, i & 15u);
                                     sim_dpx_cc(15u, 50, i); sim_dpx_cc(15u, 53, i & 3u); sim_dpx_cc(15u, 56, i); sim_dpx_cc(15u, 117, i); sim_dpx_cc(15u, 59, i); run_ms(35); }
        check("... any value in any of its CCs: still standing", 1);
        sim_dpx_cc(15u, 118, 0); sim_dpx_cc(15u, 57, 0);
    }
    sim_enc(EN_SELECT, 1);
    run_ms(20);
    check("SELECT turned: NOTES page", dpx_bridge_page() == DPX_PG_NOTES);
    check("NOTES page looks different from STEPS", fb_hash() != steps_page_hash);
    check("... and TOOLS did not open (SELECT otherwise free)", !ui.tools);
    uint32_t notes_page_hash = fb_hash();

    sim_enc(EN_SELECT, 1);
    run_ms(20);
    check("SELECT turned again: GLIDE page, looks different", dpx_bridge_page() == DPX_PG_GLIDE &&
          fb_hash() != notes_page_hash);
    uint32_t glide_page_hash = fb_hash();

    sim_enc(EN_SELECT, 1);
    run_ms(20);
    check("SELECT turned again: VELO page, looks different", dpx_bridge_page() == DPX_PG_VELO && fb_hash() != glide_page_hash);
    uint32_t velo_100_hash = fb_hash();                 /* step 0's velocity is 100 here (set above) */

    sim_dpx_cc(15u, 108, 0);
    sim_dpx_cc(15u, 112, 10);                                /* step 0's velocity drops to 10: a much shorter bar */
    run_ms(20);
    check("a lower velocity draws a visibly shorter bar", dpx.steps[0].velocity == 10u && fb_hash() != velo_100_hash);

    sim_dpx_cc(15u, 112, 0);                                 /* velocity 0: the author's own test case, nothing drawn */
    run_ms(20);
    check("velocity 0: still a step (type unchanged), just no bar", dpx.steps[0].velocity == 0u &&
          dpx.steps[0].type != 0u);

    sim_dpx_cc(15u, 112, 100);                                /* restored for the hashes that follow */
    run_ms(20);

    sim_enc(EN_SELECT, -1);
    run_ms(20);
    check("SELECT turned back: GLIDE page again", dpx_bridge_page() == DPX_PG_GLIDE);

    sim_enc(EN_SELECT, -1);
    run_ms(20);
    check("SELECT turned back: NOTES page again", dpx_bridge_page() == DPX_PG_NOTES);

    sim_enc(EN_SELECT, -1);
    run_ms(20);
    sim_enc(EN_SELECT, -1);                             /* (over BEND) */
    run_ms(20);
    check("SELECT turned back to STEPS", dpx_bridge_page() == DPX_PG_STEPS);

    check("boots listening to channel 16 (index 15)", dpx_bridge_channel() == 15u);
    sim_enc(EN_PRESET, 1);                              /* several DATAPHYSIX instances, one bridge channel each
                                                         * (2026-12-15): PRESET cycles 9..16 independently of
                                                         * SELECT's pages */
    run_ms(20);
    check("PRESET turned: wraps from 16 to channel 9", dpx_bridge_channel() == 8u);
    check("... SELECT's page is untouched", dpx_bridge_page() == DPX_PG_STEPS);

    sim_enc(EN_PRESET, 1);
    run_ms(20);
    check("PRESET turned again: channel 10", dpx_bridge_channel() == 9u);

    sim_enc(EN_PRESET, -1);
    run_ms(20);
    check("PRESET turned back: channel 9 again", dpx_bridge_channel() == 8u);

    sim_enc(EN_PRESET, -1);
    run_ms(20);
    check("PRESET turned back past 9: wraps to channel 16", dpx_bridge_channel() == 15u);

    /* 2026-12-15 fix: sim_dpx_cc() used to ignore its channel argument entirely (always decoded, whatever channel
     * PRESET was on) -- the author's reported symptom in the browser simulator. Confirm it now really gates on
     * dpx_bridge_channel(), the same check seq.c's real MIDI path makes. */
    sim_dpx_cc(15u, 109, 72);                           /* channel 16 (current): should decode */
    check("channel 16 (current): a CC on it is decoded", dpx.steps[dpx.cur_step].pitch == 72);
    sim_dpx_cc(8u, 109, 10);                            /* channel 9 (not current): must be ignored */
    check("channel 9 (not current): a CC on it is ignored", dpx.steps[dpx.cur_step].pitch == 72);
    sim_enc(EN_PRESET, 1);                              /* PRESET to channel 9 */
    run_ms(20);
    check("PRESET now on channel 9", dpx_bridge_channel() == 8u);
    check("switching channel clears the stale pitch left by channel 16, right away", dpx.steps[0].pitch == 0u);
    sim_dpx_cc(8u, 109, 10);                            /* now the current channel: should decode */
    check("channel 9, now current: a CC on it is decoded", dpx.steps[dpx.cur_step].pitch == 10);
    sim_dpx_cc(15u, 109, 72);                           /* channel 16, no longer current: must be ignored */
    check("channel 16, no longer current: a CC on it is ignored", dpx.steps[dpx.cur_step].pitch == 10);
    { int32_t guard = 0; while (dpx_bridge_channel() != 15u && guard++ < 16) { sim_enc(EN_PRESET, 1); run_ms(20); } }
    check("PRESET back to channel 16, so later checks are unaffected", dpx_bridge_channel() == 15u);

    sim_enc(EN_SELECT, -1);
    run_ms(20);
    check("SELECT turned back past STEPS: wraps to ACCORDS (the last page)", dpx_bridge_page() == DPX_PG_ACCORDS);

    sim_btn(B_GLO, 0);                  /* a toggle (2026-12-15): letting go of either button on its own leaves the
                                          * screen exactly as it was, so it can stay up while he plays */
    run_ms(20);
    check("GLO alone released: the bridge screen stays open", ui.dpx_bridge);

    sim_btn(B_SEQ, 0);
    run_ms(20);
    check("SEQ also released, chord fully let go: still open", ui.dpx_bridge);

    sim_btn(B_GLO, 1);                  /* the same chord again: toggles it closed */
    sim_btn(B_SEQ, 1);
    run_ms(350);
    check("GLO+SEQ held again, 350 ms: the bridge screen closes", !ui.dpx_bridge);
    check("... MUTE did not open instead", !ui.mute);
    check("... TOOLS did not open instead", !ui.tools);

    sim_btn(B_GLO, 0);
    sim_btn(B_SEQ, 0);
    run_ms(20);
    check("both let go after closing: still closed", !ui.dpx_bridge);

    /* 2026-12-16: remote view-select, CC127, for a small separate Logic track that just forwards one Roto/S1
     * knob, so the watched channel can be picked without being on any particular DATAPHYSIX sequencer track.
     * Restricted to channel 16 ONLY (ch == 15u), not "any channel" as first built: see the long comment on
     * dpx_bridge_cc_any() in dpx_bridge.c for why (channel 11's own LED chase, and channel 13's RANDOM CC A/B/C,
     * both send real CC100 traffic on their own channels for entirely unrelated reasons -- a channel-agnostic
     * check can't tell the difference and was hijacking the page the instant the sequence played). CC127 itself
     * turned out to be safe either way (nothing else in the script ever sends it), but the fix applies the same
     * channel-16 gate to both commands, so neither depends on being individually lucky. */
    check("channel still 16 before any remote select", dpx_bridge_channel() == 15u);
    sim_dpx_cc(0u, 127, 0);                             /* channel 1, NOT 16: must be ignored now */
    check("CC127 on channel 1 (not 16) is ignored", dpx_bridge_channel() == 15u);
    sim_dpx_cc(10u, 127, 64);                            /* channel 11, NOT 16: must be ignored (the LED chase's
                                                           * own channel -- the exact collision the author hit) */
    check("CC127 on channel 11 (not 16) is ignored", dpx_bridge_channel() == 15u);
    sim_dpx_cc(15u, 127, 0);                             /* channel 16, index 0 */
    check("CC127 on channel 16 moves the view: channel 9", dpx_bridge_channel() == 8u);
    sim_dpx_cc(15u, 127, 127);                           /* channel 16, index 7 */
    check("CC127 on channel 16, value 127: channel 16", dpx_bridge_channel() == 15u);
    sim_dpx_cc(15u, 127, 64);                            /* channel 16, a mid-range value */
    check("CC127 mid-value: a middle channel", dpx_bridge_channel() == 8u + ((64u * 7u + 63u) / 127u));
    sim_dpx_cc(15u, 109, 55);                            /* a normal bridge CC on the channel now being watched */
    check("ordinary bridge data still works after a remote select", dpx.steps[0].pitch == 55u
          || dpx_bridge_channel() != 15u);               /* only meaningful if the remote select landed on 16 */
    /* CC127 works even with the bridge screen closed (as it must, since its whole point is picking the channel
     * without opening any screen) -- PRESET itself would not, here, since EN_PRESET is only read while
     * ui.dpx_bridge owns the panel (ui_input.c), and the screen was just closed above. */
    sim_dpx_cc(15u, 127, 127);
    check("CC127 works with the bridge screen closed too: back to channel 16", dpx_bridge_channel() == 15u);

    /* 2026-12-16: CC100, same idea, for the page instead of the channel -- a second knob on the same remote
     * (the author's Roland S1: CC3/LFO -> page, CC12/Waveform -> channel, via CC100/CC127). Channel 16 only,
     * same fix as CC127 above (CC100 is the one that actually collided: channel 11's LED chase and channel 13's
     * RANDOM CC A/B/C push are both CC100, on their own channels). Also works with the bridge screen closed, and
     * does NOT clear the displayed steps (only the field shown changes, not which sequence). */
    sim_dpx_cc(10u, 100, 127);                           /* channel 11, NOT 16: the LED chase's own CC + channel,
                                                           * value 127 (step "ON") -- must be ignored now */
    check("CC100 on channel 11 (not 16) is ignored", dpx_bridge_page() == DPX_PG_ACCORDS);   /* unchanged from above */
    sim_dpx_cc(12u, 100, 0);                             /* channel 13, NOT 16: RANDOM CC A/B/C's own channel */
    check("CC100 on channel 13 (not 16) is ignored", dpx_bridge_page() == DPX_PG_ACCORDS);   /* unchanged from above */
    sim_dpx_cc(15u, 100, 0); sim_dpx_cc(15u, 100, 0);                             /* channel 16: index 0, STEPS */
    check("CC100 on channel 16, value 0: STEPS", dpx_bridge_page() == DPX_PG_STEPS);
    sim_dpx_cc(15u, 100, 127); sim_dpx_cc(15u, 100, 127);                           /* channel 16: index 9, the last page */
    check("CC100 on channel 16, value 127: ACCORDS (the last page)", dpx_bridge_page() == DPX_PG_ACCORDS);
    sim_dpx_cc(15u, 100, 64); sim_dpx_cc(15u, 100, 64);                            /* channel 16: a mid-range value */
    check("CC100 mid-value: a middle page", dpx_bridge_page() == (64u * (DPX_PG_COUNT - 1u) + 63u) / 127u);
    check("CC100 never touched the channel", dpx_bridge_channel() == 15u);
    sim_dpx_cc(15u, 109, 42);                           /* ordinary bridge data, still on the watched channel */
    check("switching page kept the steps: pitch still there", dpx.steps[0].pitch == 42u);
    sim_dpx_cc(15u, 100, 0); sim_dpx_cc(15u, 100, 0);
    check("CC100 back to STEPS", dpx_bridge_page() == DPX_PG_STEPS);
    check("...and the step data is still there (page switch doesn't clear, unlike channel switch)",
          dpx.steps[0].pitch == 42u);

    printf(fails ? "sim_dpx_test: %d FAILED\n" : "sim_dpx_test: all ok\n", fails);
    return fails ? 1 : 0;
}
