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

    sim_dpx_cc(109, 1);                 /* PLAY packet: cur_step (0 so far) gets a note */
    run_ms(20);
    check("step 0 decoded as a note", dpx.steps[0].type == 1u);
    uint32_t with_step0 = fb_hash();

    sim_dpx_cc(108, 5);                 /* chenillard: cursor to step 5, no note implied */
    run_ms(20);
    check("cursor moved, step 5 still OFF", dpx.cur_step == 5u && dpx.steps[5].type == 0u);
    check("screen redrawn for the new cursor", fb_hash() != with_step0);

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

    printf(fails ? "sim_dpx_test: %d FAILED\n" : "sim_dpx_test: all ok\n", fails);
    return fails ? 1 : 0;
}
