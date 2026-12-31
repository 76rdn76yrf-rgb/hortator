/* SPDX-License-Identifier: GPL-3.0-only
 * Host test for firmware/src/dpx_bridge.c (DATAPHYSIX bridge, channel 16). Feeds the exact CC sequences that
 * src/DATAPHYSIX_ROTO_CONTROL.js's BRIDGE_CC table sends (bridgeStepFeedback / bridgeEditFeedback / bridgeBendFeedback,
 * see that script and its own tests/audit_bridge_210.js, audit_bridge_autosync_213.js) and checks the resulting
 * dpx_bridge_t state. No hardware, no audio, no sequencer: dpx_bridge.c has no dependency beyond stdint.h. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/src/dpx_bridge.c"

static int fails;
static void check(const char *what, int ok)
{
    printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/* mirrors bridgeStepFeedback(step,pitch,velocity,glide,tie) : CC108 pas, 109 pitch, 110 glide, 111 tie, 112 vel,
 * 113/114/115 CC A/B/C, 124 gate */
static void play_packet(uint32_t step, uint32_t vel, uint32_t glide, uint32_t tie, uint32_t ca, uint32_t cb,
                         uint32_t cc, uint32_t gate)
{
    dpx_bridge_cc(108, step);
    dpx_bridge_cc(109, 60);
    dpx_bridge_cc(110, glide ? 127 : 0);
    dpx_bridge_cc(111, tie ? 127 : 0);
    dpx_bridge_cc(112, vel);
    dpx_bridge_cc(113, ca);
    dpx_bridge_cc(114, cb);
    dpx_bridge_cc(115, cc);
    dpx_bridge_cc(124, gate);
}

/* mirrors bridgeEditFeedback(step,'type',value) preceded by its editStep (CC119) */
static void edit_type(uint32_t step, uint32_t typeVal)
{
    dpx_bridge_cc(119, step);
    dpx_bridge_cc(126, typeVal);
}

int main(void)
{
    uint32_t i;

    /* 1) a PLAY packet (a step that really sounds) sets the fields on the step it names, nowhere else */
    memset(&dpx, 0, sizeof dpx);
    play_packet(3, 100, 1, 0, 10, 20, 30, 64);
    check("PLAY: cur_step follows CC108", dpx.cur_step == 3);
    check("PLAY: step marked at least NOTE (type>=1)", dpx.steps[3].type >= 1);
    check("PLAY: glide decoded", dpx.steps[3].type == 2);
    check("PLAY: velocity", dpx.steps[3].velocity == 100);
    check("PLAY: CC A/B/C", dpx.steps[3].cc_a == 10 && dpx.steps[3].cc_b == 20 && dpx.steps[3].cc_c == 30);
    check("PLAY: gate", dpx.steps[3].gate == 64);
    check("PLAY: no other step touched", dpx.steps[2].velocity == 0 && dpx.steps[4].velocity == 0);

    /* 2) the chenillard (20.212/213's CC108 alone, no note) advances the cursor without inventing a note */
    memset(&dpx, 0, sizeof dpx);
    for (i = 0; i < 16; i++) dpx_bridge_cc(108, i);
    check("chenillard: cur_step ends on the last position seen", dpx.cur_step == 15);
    check("chenillard alone never marks a step as playing", dpx.steps[5].type == 0);

    /* 3) an EDIT packet (type) sets OFF/NOTE/GLIDE/TIE exactly as the script's [0,42,85,127] encoding, independent
     * of the playing cursor (CC108) */
    memset(&dpx, 0, sizeof dpx);
    dpx_bridge_cc(108, 0);               /* cursor sits on step 0 */
    edit_type(7, 0);   check("EDIT type OFF (0)", dpx.steps[7].type == 0);
    edit_type(7, 42);  check("EDIT type NOTE (42)", dpx.steps[7].type == 1);
    edit_type(7, 85);  check("EDIT type GLIDE (85)", dpx.steps[7].type == 2);
    edit_type(7, 127); check("EDIT type TIE (127)", dpx.steps[7].type == 3);
    check("EDIT never moved the playing cursor", dpx.cur_step == 0);
    check("EDIT on step 7 left step 0 alone", dpx.steps[0].type == 0);

    /* 4) EDIT velocity/CC A/B/C/gate on a disabled step (20.210's own point) still land, type untouched */
    memset(&dpx, 0, sizeof dpx);
    dpx_bridge_cc(119, 9); dpx_bridge_cc(120, 77);
    dpx_bridge_cc(119, 9); dpx_bridge_cc(121, 11);
    dpx_bridge_cc(119, 9); dpx_bridge_cc(122, 22);
    dpx_bridge_cc(119, 9); dpx_bridge_cc(123, 33);
    dpx_bridge_cc(119, 9); dpx_bridge_cc(125, 50);
    check("EDIT velocity on a step never played", dpx.steps[9].velocity == 77);
    check("EDIT CC A/B/C on a step never played", dpx.steps[9].cc_a == 11 && dpx.steps[9].cc_b == 22 &&
                                                   dpx.steps[9].cc_c == 33);
    check("EDIT gate on a step never played", dpx.steps[9].gate == 50);
    check("type stays OFF: no PLAY/type packet was sent for this step", dpx.steps[9].type == 0);

    /* 5) BEND (CC116/117/118) */
    memset(&dpx, 0, sizeof dpx);
    dpx_bridge_cc(116, 90); dpx_bridge_cc(117, 5); dpx_bridge_cc(118, 127);
    check("BEND value/style/on", dpx.bend_val == 90 && dpx.bend_style == 5 && dpx.bend_on == 1);

    /* 5b) 2026-12-26 (l'auteur : "oui je voudrais la vraie courbe") : la vraie courbe de Pitch Bend (DPX_PG_BEND),
     * decodee par dpx_bridge_pb a partir de vrais messages 0xEn, independante du resume CC116-118 teste ci-dessus.
     * Ordre MIDI (lsb, msb), celui que dpx_bridge_pb attend. */
    memset(&dpx, 0, sizeof dpx);
    check("BEND curve: starts unreceived", dpx.bend_curve_ok == 0u);
    dpx_bridge_pb(0u, 64u);                             /* msb=64,lsb=0 -> (64<<7)|0 - 8192 = 0 : centre */
    check("BEND curve: centre (64<<7 | 0) decodes to 0", dpx.bend_curve[0] == 0);
    check("BEND curve: marked received after the first message", dpx.bend_curve_ok == 1u);
    dpx_bridge_pb(127u, 127u);                          /* msb=127,lsb=127 -> 16383 - 8192 = 8191 : max up */
    check("BEND curve: full up decodes to 8191", dpx.bend_curve[1] == 8191);
    dpx_bridge_pb(0u, 0u);                               /* msb=0,lsb=0 -> 0 - 8192 = -8192 : max down */
    check("BEND curve: full down decodes to -8192", dpx.bend_curve[2] == -8192);
    check("BEND curve: write position advanced by 3", dpx.bend_curve_pos == 3u);
    check("BEND curve: CC116-118 (bend_val/style/on) untouched by Pitch Bend", dpx.bend_on == 0u);
    for (i = 0; i < DPX_BEND_N; i++)
        dpx_bridge_pb(0u, 64u);
    check("BEND curve: write position wraps after DPX_BEND_N messages", dpx.bend_curve_pos == 3u);

    /* 6) a step index wraps modulo DPX_STEPS (the script sends step % MAX_STEPS) */
    memset(&dpx, 0, sizeof dpx);
    dpx_bridge_cc(108, 32);
    check("step index wraps modulo 32", dpx.cur_step == 0);

    /* 7) a CC on channel 16 outside our range (should never happen from the script, but must not crash or be
     * silently accepted as one of ours) falls through */
    memset(&dpx, 0, sizeof dpx);
    check("an unrelated CC number is reported as not ours", dpx_bridge_cc(50, 127) == 0);

    /* 8) SONG (2026-12-22, script 20.224): CC80-95 one ASCII char each, space-padded by the script; trailing
     * spaces are trimmed for display, an embedded space is not */
    memset(&dpx, 0, sizeof dpx);
    {
        const char *padded = "LES CHIENS      "; /* 16 chars, script's own padding for a 10-char name */
        for (i = 0; i < 16; i++) dpx_bridge_cc(80 + i, (uint32_t)padded[i]);
    }
    check("SONG: name trimmed of trailing padding", strcmp(dpx.name, "LES CHIENS") == 0);

    /* 9) SONG: a name that uses the full 16 characters (no trailing space to trim) */
    memset(&dpx, 0, sizeof dpx);
    {
        const char *full = "BRING 1 INTRO...";  /* exactly 16 chars, nothing to trim */
        for (i = 0; i < 16; i++) dpx_bridge_cc(80 + i, (uint32_t)full[i]);
    }
    check("SONG: a full 16-character name needs no trimming", strcmp(dpx.name, "BRING 1 INTRO...") == 0);

    /* 10) SONG: an empty name (every CC80-95 is a space, e.g. SONG_LIB has nothing at this index) gives "" */
    memset(&dpx, 0, sizeof dpx);
    for (i = 0; i < 16; i++) dpx_bridge_cc(80 + i, 32);
    check("SONG: an all-space name decodes to an empty string", dpx.name[0] == 0);

    /* 11) SONG: a single CC80-95 can arrive on its own (e.g. a later partial resend) without disturbing the
     * rest of the name, and dpx.name reflects the combined state right away, not just at the 16th CC */
    memset(&dpx, 0, sizeof dpx);
    {
        const char *padded = "LES CHIENS      ";
        for (i = 0; i < 16; i++) dpx_bridge_cc(80 + i, (uint32_t)padded[i]);
    }
    dpx_bridge_cc(84, 'X'); /* 5th character: "LES CHIENS" -> "LES XHIENS" */
    check("SONG: a single later CC updates just its own character", strcmp(dpx.name, "LES XHIENS") == 0);

    /* 12) BPM (CC96 high byte, CC97 low byte, base 128): a realistic tempo and one that needs the high byte */
    memset(&dpx, 0, sizeof dpx);
    dpx_bridge_cc(96, 0); dpx_bridge_cc(97, 120);
    check("BPM: tempo 120 (hi=0, lo=120)", dpx.bpm == 120);
    dpx_bridge_cc(96, 1); dpx_bridge_cc(97, 54);
    check("BPM: tempo 182 needs the high byte (hi=1, lo=54)", dpx.bpm == 182);

    /* 13) SONG/BPM are wiped by a channel switch exactly like the step grid (20.216's dpx_bridge_clear), so a
     * previous instance's name/tempo never lingers on screen after PRESET picks a different one */
    memset(&dpx, 0, sizeof dpx);
    {
        const char *padded = "LES CHIENS      ";
        for (i = 0; i < 16; i++) dpx_bridge_cc(80 + i, (uint32_t)padded[i]);
    }
    dpx_bridge_cc(96, 0); dpx_bridge_cc(97, 118);
    dpx_bridge_set_channel(2);
    check("SONG/BPM cleared by a channel switch", dpx.name[0] == 0 && dpx.bpm == 0);

    /* 14) 2026-12-25 (script 20.228): loop start/length and root (CC98/99/101) are decoded, not left to MIDI LEARN */
    memset(&dpx, 0, sizeof dpx);
    check("LOOP/ROOT: CC98 is ours", dpx_bridge_cc(98, 4) == 1 && dpx.loop_start == 4);
    check("LOOP/ROOT: CC99 is ours, clamped to 32", dpx_bridge_cc(99, 16) == 1 && dpx.loop_len == 16 && (dpx_bridge_cc(99, 90), dpx.loop_len == 32));
    check("LOOP/ROOT: CC101 is ours (A = 9)", dpx_bridge_cc(101, 9) == 1 && dpx.root_ok == 1 && dpx.root_pc == 9);
    dpx_bridge_set_channel(7);
    check("LOOP/ROOT: cleared by a channel switch", dpx.loop_len == 0 && dpx.root_ok == 0);

    /* 15) 2026-12-25 (script 20.237): the new edit/gate CC numbers (102-107, 79) and the old ones (120-126) both work */
    memset(&dpx, 0, sizeof dpx);
    dpx_bridge_cc(119, 5);
    dpx_bridge_cc(102, 42); dpx_bridge_cc(103, 11); dpx_bridge_cc(104, 22); dpx_bridge_cc(105, 33); dpx_bridge_cc(107, 99); dpx_bridge_cc(79, 85);
    check("EDIT (20.237 numbers): velocity/CC A/B/C/gate/type on the edited step",
          dpx.steps[5].velocity == 42 && dpx.steps[5].cc_a == 11 && dpx.steps[5].cc_b == 22 && dpx.steps[5].cc_c == 33 && dpx.steps[5].gate == 99 && dpx.steps[5].type == 2);
    dpx_bridge_cc(108, 6); dpx_bridge_cc(106, 64);
    check("PLAY gate (20.237 number CC106) on the playing step", dpx.steps[6].gate == 64);
    dpx_bridge_cc(119, 7); dpx_bridge_cc(120, 77); dpx_bridge_cc(126, 127);
    check("EDIT (old numbers 120/126) still decoded", dpx.steps[7].velocity == 77 && dpx.steps[7].type == 3);

    /* 16) 2026-12-25: an 8-step knob sends round(i * 127 / 7): every position reaches its own channel (CC127, which
     * stays an 8-way remote selector independent of the bridge's own page count); the S1 script's channel table
     * (27, 45, 63, 81, 99, 117 -> channels 10..15) still does too. Page count (CC100) is DPX_PG_COUNT-wide instead
     * (DPX_PG_BEND added 2026-12-26: 9 pages now, not 8 -- generalised here so a future page needs no edit here) */
    {
        static const uint8_t s1[6] = { 27, 45, 63, 81, 99, 117 };
        int chan = 1, page = 1, tab = 1;
        for (i = 0; i < 8; i++) {
            uint32_t v = (i * 127u * 2u + 7u) / 14u;
            dpx_bridge_cc_any(15, 127, v);
            chan &= dpx_bridge_channel() == 8u + i;
        }
        for (i = 0; i < DPX_PG_COUNT; i++) {
            uint32_t v = (i * 127u * 2u + (DPX_PG_COUNT - 1u)) / (2u * (DPX_PG_COUNT - 1u));
            dpx_bridge_cc_any(15, 100, v);                 /* 20.242 (hortator) : la premiere valeur est juste */
            dpx_bridge_cc_any(15, 100, v);                 /* retenue, confirmee seulement sur la seconde */
            page &= dpx_bridge_page() == i;
        }
        for (i = 0; i < 6; i++) {
            dpx_bridge_cc_any(15, 127, s1[i]);
            tab &= dpx_bridge_channel() == 9u + i;
        }
        check("SELECT: 8 knob positions -> channels 9..16", chan);
        check("SELECT: DPX_PG_COUNT knob positions -> all the pages (confirmed twice each)", page);
        check("SELECT: the S1 script's table -> channels 10..15", tab);
    }

    /* 17) 2026-12-25 (the author's report): a lone, one-off CC100 (the S1's continuous "LFO" knob firing a single
     * stray value at Play's step 1 and at Stop, always landing on DPX_PG_CCC) must NOT move the displayed page --
     * only a value confirmed by a second, matching CC100 does (case 16 above). A later unrelated knob turn (a
     * different target page) must not retroactively confirm the old stray value either. */
    {
        dpx_bridge_cc_any(15, 100, 0);                      /* settle on STEPS, confirmed */
        dpx_bridge_cc_any(15, 100, 0);
        check("STRAY CC100: starts on STEPS", dpx_bridge_page() == DPX_PG_STEPS);
        dpx_bridge_cc_any(15, 100, 127);                    /* one stray value worth DPX_PG_CCC, alone */
        check("STRAY CC100: a single CCC value does not switch the page", dpx_bridge_page() == DPX_PG_STEPS);
        dpx_bridge_cc_any(15, 100, 42);                     /* a different, unrelated value arrives right after */
        check("STRAY CC100: a different value right after still doesn't switch", dpx_bridge_page() == DPX_PG_STEPS);
        dpx_bridge_cc_any(15, 100, 42);                      /* now that value repeats: a real turn, confirmed */
        check("STRAY CC100: a value that DOES repeat still switches normally",
              dpx_bridge_page() == (42u * (DPX_PG_COUNT - 1u) + 63u) / 127u);
    }

    printf(fails ? "FAILED (%d)\n" : "OK dpx_bridge: PLAY/EDIT/BEND/SONG packets decoded per DATAPHYSIX's BRIDGE_CC table\n",
           fails);
    return fails ? 1 : 0;
}
