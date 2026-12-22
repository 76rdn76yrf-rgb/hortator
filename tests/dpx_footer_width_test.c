/* SPDX-License-Identifier: GPL-3.0-only */
/* Checks dpx_bridge_footer_text() (ui_draw.c, 2026-12-22, script DATAPHYSIX 20.224: song name + BPM in the
 * DATAPHYSIX bridge footer) never builds a line wider than the 240px screen, for every length of song name
 * (0 to DPX_NAME_LEN), several BPM values (including ones that change the suffix's own width: 0, 1, 2 and 3
 * digits), both BEND states, and every bridge channel (9 to 16). A first version of the clipping undershot the
 * join between the (possibly truncated) name and the rest of the line by 2*sc and still let a real case,
 * "LES CHIENS 0 BPM  BEND OFF  CH1", reach 246px -- this test is there so that mistake can't come back unseen. */
#include "sim_core.c"
#include <stdio.h>
#include <string.h>

static int fails;
static int check(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        fails++;
    return ok;
}

int main(void)
{
    const char *names[] = { "", "A", "LES CHIENS", "BRING 2 THEME", "RIGHT PLACE", "XXXXXXXXXXXXXXXX" /* 16 chars */ };
    int bpms[] = { 0, 1, 9, 99, 118, 120, 999 };
    int chans[] = { 9, 10, 15, 16 };
    int worst = 0;
    char worst_foot[64] = "";
    size_t ni, bi, ci;
    int bend;

    sim_init(1);

    for (ni = 0; ni < sizeof names / sizeof *names; ni++)
    for (bi = 0; bi < sizeof bpms / sizeof *bpms; bi++)
    for (bend = 0; bend < 2; bend++)
    for (ci = 0; ci < sizeof chans / sizeof *chans; ci++) {
        char foot[48];
        uint32_t i, len = str_len(names[ni]);
        int32_t w;

        dpx_bridge_clear();
        dpx_bridge_set_channel((uint32_t)(chans[ci] - 9)); /* first: this itself clears name/BPM (dpx_bridge_clear) */
        for (i = 0; i < DPX_NAME_LEN; i++)
            dpx_bridge_cc(80u + i, i < len ? (uint32_t)names[ni][i] : 32u);
        dpx_bridge_cc(96u, (uint32_t)(bpms[bi] / 128));
        dpx_bridge_cc(97u, (uint32_t)(bpms[bi] % 128));
        dpx.bend_on = bend;

        dpx_bridge_footer_text(foot, sizeof foot);
        w = md_text_w(&MD_F3, 2, foot);
        if (w > worst) {
            worst = w;
            str_cpy(worst_foot, foot, sizeof worst_foot);
        }
        if (w > 240) {
            char what[96];
            str_cpy(what, "footer within 240px: \"", sizeof what);
            str_cpy(what + str_len(what), foot, sizeof what - str_len(what));
            str_cpy(what + str_len(what), "\"", sizeof what - str_len(what));
            check(what, 0);
        }
    }
    {
        char what[96];
        str_cpy(what, "worst case stays within 240px: ", sizeof what);
        /* the number is printed by the harness, not fmt_int, to keep this file's dependencies to sim_core.c alone */
        printf("info  worst footer: %dpx \"%s\"\n", worst, worst_foot);
        check(what, worst <= 240);
    }

    printf(fails ? "%d check(s) FAILED\n" : "OK dpx_footer_width: every song name / BPM / channel combination fits 240px\n", fails);
    return fails ? 1 : 0;
}
