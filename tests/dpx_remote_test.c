/* SPDX-License-Identifier: GPL-3.0-only
 * DATAPHYSIX remote (firmware/src/dpx_remote.c, 2026 Nicolas Borne / Claude): the bridge screen's keys, knobs and
 * buttons as MIDI, run in the whole firmware (tests/sim_core.c). Host only, nothing here was tried on an FM-1.
 * Build: cc -O1 -w -I build/sim/gen -I firmware/src -I tests -o build/host/dpx_remote_test tests/dpx_remote_test.c -lm */
#include "sim_core.c"
#include <stdio.h>

static int fails;
static void check(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static void run_ms(uint32_t ms)
{
    uint32_t left = ms * 44100u / 1000u;
    while (left) {
        uint32_t c = left > 1024u ? 1024u : left;
        sim_render(c);
        left -= c;
    }
}
static uint32_t m[256], mn;
static void take(void) { for (mn = 0; mn < 256u && (m[mn] = sim_midi_out()) != 0u; mn++) {} }
static int got(uint32_t i, uint32_t st, uint32_t a, uint32_t b) { return i < mn && m[i] == (st << 16 | a << 8 | b); }
static void tap(uint32_t b) { sim_btn(b, 1); run_ms(40); sim_btn(b, 0); run_ms(40); }
static void chord(void)
{
    sim_btn(B_GLO, 1); sim_btn(B_SEQ, 1); run_ms(400);
    sim_btn(B_GLO, 0); sim_btn(B_SEQ, 0); run_ms(60);
}
static void push_test(const char *what, uint32_t b, uint32_t cc)
{
    take(); tap(b); take();
    check(what, mn == 2u && got(0, 0xBB, cc, 127) && got(1, 0xBB, cc, 0));
}

int main(void)
{
    uint32_t i, k, ok, page, seqm;
    static uint8_t before[sizeof trk];
    sim_init(1);
    run_ms(60);
    sim_key(7, 1); run_ms(40); sim_key(7, 0); run_ms(40); sim_enc(EN_K1, 1); run_ms(40); tap(B_FX);
    take();
    check("screen closed: nothing sent", mn == 0u);
    tap(B_HOME); run_ms(60);

    sim_key(3, 1); run_ms(40);                              /* held while the screen opens: the FM-1's own */
    chord(); take();
    check("opened: it asks the script for everything (CC119)", mn == 2u && got(0, 0xBB, 119, 127) && got(1, 0xBB, 119, 0));
    sim_dpx_cc(15u, 61, 0);                                 /* the script answers: the question is not asked again */
    check("the screen is open; HOLD on, as the script starts", ui.dpx_bridge && rc.on && rc.hold);
    sim_key(3, 0); run_ms(40); take();
    check("a key down before it opened sends no note-off", mn == 0u);
    memcpy(before, trk, sizeof trk); page = ui.page; seqm = song.seq_mode;

    sim_key(7, 1); run_ms(20); sim_key(7, 0); run_ms(20); take();
    check("the C4 key: note 60 on channel 1, on and off", mn == 2u && got(0, 0x90, 60, 100) && got(1, 0x80, 60, 0));
    for (k = 0, ok = 1; k < 27u; k++) {
        sim_key(k, 1); run_ms(12); sim_key(k, 0); run_ms(12); take();
        ok &= mn == 2u && got(0, 0x90, 53u + k, 100) && got(1, 0x80, 53u + k, 0);
    }
    check("all 27 keys: F3 (53) to G5 (79)", ok);
    sim_key(7, 1); run_ms(20); tap(B_OCTUP); sim_key(7, 0); run_ms(20); take();
    check("OCT+ with a key down: its note-off is its own note", mn == 2u && got(0, 0x90, 60, 100) && got(1, 0x80, 60, 0));
    sim_key(7, 1); run_ms(20); sim_key(7, 0); run_ms(20); take();
    check("then an octave higher", got(0, 0x90, 72, 100) && got(1, 0x80, 72, 0));
    for (i = 0; i < 6u; i++) tap(B_OCTDN);
    sim_key(0, 1); run_ms(20); sim_key(0, 0); run_ms(20); take();
    check("OCT-: down to -2", rc.oct == -2 && got(0, 0x90, 29, 100));
    tap(B_OCTUP); tap(B_OCTUP);
    check("... and back to 0", rc.oct == 0);

    push_test("FX: GEN DM (CC112)", B_FX, 112);
    push_test("SCL: GEN BASS DM (CC113)", B_SCL, 113);
    push_test("LFO: RESET (CC115)", B_LFO, 115);
    push_test("EDIT: UNDO (CC116)", B_EDIT, 116);
    check("after RESET, HOLD is off", !rc.hold);
    tap(B_ENV); take(); check("ENV: HOLD on (CC114 127)", mn == 1u && got(0, 0xBB, 114, 127));
    tap(B_ENV); take(); check("ENV: HOLD off (CC114 0)", mn == 1u && got(0, 0xBB, 114, 0));
    tap(B_ENV); tap(B_LFO); check("RESET ends HOLD, as the script's", !rc.hold);
    take();

    sim_enc(EN_K2, 1); run_ms(30); take();
    check("KNOB 2: STYLE DM, position 1 (CC104 8)", mn == 1u && got(0, 0xBB, 104, 8));
    for (i = 0; i < 20u; i++) { sim_enc(EN_K2, 1); run_ms(20); }
    take(); check("... stops at the 16th (127)", rc.style[0] == 15u && m[mn - 1u] == (0xBBu << 16 | 104u << 8 | 127u));
    sim_enc(EN_K3, 3); run_ms(30); take();
    check("KNOB 3: BASS DM, position 3 (CC105 54)", got(0, 0xBB, 105, 54));
    sim_enc(EN_K4, -2); run_ms(30); take();
    check("KNOB 4: DENSITY DM, 64 to 56 (CC106)", got(0, 0xBB, 106, 56));
    sim_enc(EN_K1, 2); run_ms(30); take();
    check("KNOB 1: ROOT D (CC107 17)", got(0, 0xBB, 107, 17));
    sim_dpx_cc(15u, 101, 9); sim_enc(EN_K1, 1); run_ms(30); take();
    check("... follows the script's root: from A to A# (CC107 85)", got(0, 0xBB, 107, 85));
    for (i = 0, ok = 1; i < 16u; i++) ok &= (rc_step(i, 16) * 15u + 63u) / 127u == i;
    for (i = 0; i < 8u; i++) ok &= (rc_step(i, 8) * 7u + 63u) / 127u == i;
    check("every position reads back as itself, rounded as the script does", ok);

    sim_enc(EN_ALGO, 1); run_ms(30); take();
    check("ALGORITHM: SCALE, position 1 (channel 11 CC81)", mn == 1u && got(0, 0xBA, 81, 11));
    for (i = 0; i < 20u; i++) { sim_enc(EN_ALGO, 1); run_ms(20); }
    take();
    check("... stops at the 13th (127)", rc.scale == 12u && m[mn - 1u] == (0xBAu << 16 | 81u << 8 | 127u));
    for (i = 0; i < 20u; i++) { sim_enc(EN_ALGO, -1); run_ms(20); }
    take();
    check("... and back down to the 1st (0, MAJOR)", rc.scale == 0u && m[mn - 1u] == (0xBAu << 16 | 81u << 8 | 0u));

    tap(B_ARP); take();
    check("ARP: the NW machine, nothing sent", rc.mach == 1u && mn == 0u);
    push_test("FX: GEN NW (CC28)", B_FX, 28);
    push_test("SCL: GEN BASS NW (CC29)", B_SCL, 29);
    sim_enc(EN_K2, 8); run_ms(30); sim_enc(EN_K3, 1); run_ms(30); sim_enc(EN_K4, 1); run_ms(30); take();
    check("STYLE, BASS, DENSITY NW (CC33, 34, 35), apart from DM's",
          got(0, 0xBB, 33, 68) && got(1, 0xBB, 34, 18) && got(2, 0xBB, 35, 68) && rc.style[0] == 15u);

    tap(B_ARP); take();                                     /* 2026-12-30: the PLAYER (script 20.247), channel 16 */
    check("ARP: the PLAYER machine, nothing sent", rc.mach == RC_PL && mn == 0u);
    sim_enc(EN_K2, 1); run_ms(30); sim_enc(EN_K3, -1); run_ms(30); sim_enc(EN_K4, 4); run_ms(30); take();
    check("PLAYER, SUIVI (channel 16 CC113, 114), JOUEUR (channel 12 CC47)", mn == 3u && got(0, 0xBF, 113, 8) && got(1, 0xBF, 114, 64) && got(2, 0xBB, 47, 102));
    take(); tap(B_FX); take(); check("FX: NOUV GRILLE (channel 16 CC111)", mn == 2u && got(0, 0xBF, 111, 127) && got(1, 0xBF, 111, 0));
    push_test("SCL: GEN JOUEUR (CC54)", B_SCL, 54);
    tap(B_ENV); take(); check("ENV: LIVE on (CC55 127)", mn == 1u && got(0, 0xBB, 55, 127));
    sim_enc(EN_SELECT, 1); run_ms(40); take();              /* the BEND page: channel 7 */
    sim_enc(EN_K1, 1); run_ms(30); sim_enc(EN_K2, -1); run_ms(30); sim_enc(EN_K3, 2); run_ms(30); sim_enc(EN_K4, 1); run_ms(30); take();
    check("BEND page: STYLE, AMPLITUDE, LENGTH, SURPRISE (channel 7 CC1, 7, 8, 6)", mn == 4u && got(0, 0xB6, 1, 9) && got(1, 0xB6, 7, 123) && got(2, 0xB6, 8, 64) && got(3, 0xB6, 6, 42));
    tap(B_FX); take(); check("FX: a new phrase (channel 7 CC2)", mn == 2u && got(0, 0xB6, 2, 127) && got(1, 0xB6, 2, 0));
    tap(B_ENV); take(); check("ENV: BEND on (channel 7 CC3)", mn == 1u && got(0, 0xB6, 3, 127));
    tap(B_SCL); take(); check("SCL: AUTO 1 (channel 7 CC4)", mn == 1u && got(0, 0xB6, 4, 32));
    tap(B_LFO); take(); check("LFO: RESET BEND (channel 7 CC18)", mn == 2u && got(0, 0xB6, 18, 127) && !dpx.bend_on);
    sim_enc(EN_SELECT, -1); run_ms(40); tap(B_LFO);
    check("RESET stops the PLAYER and LIVE", rc.style[RC_PL] == 0u && !rc.live); take();

    {   /* a long hold of a button that has a job of its own elsewhere: no layer, no map, no menu under the screen */
        static const uint8_t hb[] = {B_FX, B_SAVE, B_ENV, B_EDIT, B_REC, B_HOME, B_SCL, B_OCTUP};
        for (i = 0, ok = 1; i < sizeof hb; i++) {
            sim_btn(hb[i], 1); run_ms(900);
            ok &= !ui.layer && !ui.cue_map && !ui.menu && !ui.mute && !ui.tools && !fill_on && ui.dpx_bridge;
            sim_btn(hb[i], 0); run_ms(60);
        }
        check("held buttons open nothing under the screen", ok);
    }
    check("the FM-1's own tracks, page and mode untouched",
          !memcmp(before, trk, sizeof trk) && page == ui.page && seqm == song.seq_mode && !song.rec);

    tap(B_OCTDN);
    sim_key(5, 1); run_ms(20); take(); chord();
    check("closed with a key down", !ui.dpx_bridge && !rc.on);
    sim_key(5, 0); run_ms(30); take();
    check("its note-off still goes out (no hung note)", mn == 1u && got(0, 0x80, 58, 0));
    sim_key(5, 1); run_ms(20); sim_key(5, 0); run_ms(20); sim_enc(EN_K1, 1); run_ms(20); take();
    check("closed again: nothing sent", mn == 0u && rc.drops == 0u);
    /* ---- 2026-12-30: power on on the screen, the question asked until it is answered, the script's own positions, the step on
     * the white keys, PLAY */
#define LEDK(k) ({ uint32_t q_ = led_pos[14u + (k)]; (fm1_led[q_ >> 3] >> (q_ & 7u)) & 1u; })
#define LEDB(b) ({ uint32_t q_ = led_pos[panel.btn[b]]; (fm1_led[q_ >> 3] >> (q_ & 7u)) & 1u; })
    sim_init(1); memset(&rc, 0, sizeof rc); dpx_bridge_clear(); dpx_bridge_set_page(0); take();
    check("the host tests start on TRACKS (DPX_BOOT 0)", !ui.dpx_bridge);
    sim_dpx_open(); run_ms(60); take();
    check("power on: the screen is open and asks", ui.dpx_bridge && rc.on && mn == 2u && got(0, 0xBB, 119, 127));
    run_ms(4300); take();
    check("nobody answers: asked again every 2 s", mn == 4u && got(0, 0xBB, 119, 127) && got(2, 0xBB, 119, 127));
    run_ms(30000); take(); run_ms(5000); take();
    check("... then it gives up (10 times)", mn == 0u && rc.tries == 10u);
    rc.host = 0; run_ms(500); take();
    check("the cable plugged in: it asks again", mn == 2u && got(0, 0xBB, 119, 127));
    sim_dpx_cc(15u, 101, 9); run_ms(5000); take();
    check("an answer: no more questions", mn == 0u);
    {   /* CC64..76, the script's own positions */
        static const uint8_t V[13] = {4, 3, 127, 7, 5, 0, 1, 1, 5, 0, 1, 64, 2};
        for (i = 0; i < 13u; i++) sim_dpx_cc(15u, 64u + i, V[i]);
        run_ms(40);
        check("CC64..76: every setting taken over",
              rc.style[0] == 4u && rc.bass[0] == 3u && rc.dens[0] == 127u && rc.style[1] == 7u && rc.bass[1] == 5u && rc.dens[1] == 0u &&
              rc.style[2] == 1u && rc.follow == 1u && rc.lead == 5u && !rc.hold && rc.live && rc.bsurp == 64u && rc.bauto == 2u);
        take(); check("... and nothing sent back", mn == 0u);
        sim_enc(EN_K2, 1); run_ms(30); sim_dpx_cc(15u, 64, 4); run_ms(100);
        check("a knob being turned is not pulled back by a late answer", rc.style[0] == 5u);
        sim_dpx_cc(15u, 64, 5); run_ms(900); check("... the last answer is taken once the hand has left", rc.style[0] == 5u);
        for (i = 0; i < 13u; i++) sim_dpx_cc(15u, 64u + i, 127);
        run_ms(40);
        check("out of range values are held to the lists", rc.style[2] == 15u && rc.follow == 2u && rc.lead == 5u && rc.bass[1] == 7u && rc.bauto == 4u);
        for (i = 0; i < 128u; i++) { for (k = 0; k < 13u; k++) sim_dpx_cc(15u, 64u + k, (i * 31u + k) & 127u); tap(i % 3u ? B_ARP : B_FX); }
        check("... any value on any machine: still standing", 1);
    }
    take();
    tap(B_PLAY); take();
    check("PLAY: nothing starts, nothing is sent, the screen says where", !song.playing && mn == 0u && !strcmp(rc.val, "DANS LOGIC"));
    check("stopped: C4 lit, PLAY dark", LEDK(7) && !LEDB(B_PLAY));
    sim_dpx_cc(15u, 98, 4); sim_dpx_cc(15u, 99, 16);         /* a loop of 16 from step 5 */
    for (i = 0, ok = 1; i < 40u; i++) {
        sim_dpx_cc(15u, 108, (4u + i % 16u) % 32u); run_ms(60);
        for (k = 0; k < 16u; k++) ok &= LEDK(STEP_KEY[k]) == (k == i % 16u);
        run_ms(60);
    }
    check("playing: one white key lit, the step's place in the loop", ok);
    check("... PLAY lit", LEDB(B_PLAY));
    sim_key(7, 1); run_ms(40); take();
    check("... the keys still transpose", mn == 1u && got(0, 0x90, 60, 100));
    sim_key(7, 0); run_ms(1200);
    check("stopped: back to C4, PLAY dark", LEDK(7) && !LEDK(4) && !LEDB(B_PLAY));
    sim_dpx_cc(15u, 98, 0); sim_dpx_cc(15u, 99, 32);
    for (i = 0, ok = 1; i < 64u; i++) { sim_dpx_cc(15u, 108, i % 32u); run_ms(50); ok &= LEDK(STEP_KEY[i % 16u]); }
    check("32 steps: the 16 keys twice", ok);
    for (i = 0, ok = 1; i < 6u; i++) { sim_dpx_cc(15u, 108, i); run_ms(1900); if (i) ok &= LEDK(STEP_KEY[i]); }
    check("slow steps (2 s): it does not go out between two", ok);
    song.playing = 1; tap(B_PLAY); run_ms(60);
    check("PLAY still stops the FM-1's own drums", !song.playing);
    take(); run_ms(3000); chord(); check("GLO + SEQ: the drum machine", !ui.dpx_bridge && !rc.on);
    chord(); check("... and back", ui.dpx_bridge && rc.on);
    {   /* every value under a knob: in its 58 px, whatever the list */
        uint32_t wide = 0;
        for (i = 0; i < 3u; i++) for (k = 0; k < 16u; k++) { const char *v = RC_FAM[i][k]; if (md_text_w(&MD_F3, 1u, v) > 58) { wide++; if (!strchr(v, ' ')) printf("      cut: %s (%d px)\n", v, (int)md_text_w(&MD_F3, 1u, v)); } }
        for (i = 0; i < 2u; i++) for (k = 0; k < 8u; k++) if (md_text_w(&MD_F3, 1u, RC_BASS[i][k]) > 58 && !strchr(RC_BASS[i][k], ' ')) printf("      cut: %s\n", RC_BASS[i][k]);
        for (i = 0; i < RC_NBEND; i++) if (md_text_w(&MD_F3, 1u, RC_BEND[i]) > 58) printf("      cut: %s\n", RC_BEND[i]);
        for (i = 0; i < 6u; i++) if (md_text_w(&MD_F3, 1u, RC_LEAD[i]) > 58) printf("      cut: %s\n", RC_LEAD[i]);
        for (i = 0; i < 3u; i++) if (md_text_w(&MD_F3, 1u, RC_FOLLOW[i]) > 58) printf("      cut: %s\n", RC_FOLLOW[i]);
        printf("      (%u styles on two lines)\n", (unsigned)wide);
    }
    printf(fails ? "dpx_remote_test: %d FAILED\n" : "dpx_remote_test: all ok\n", fails);
    return fails != 0;
}
