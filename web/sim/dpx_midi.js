// SPDX-License-Identifier: GPL-3.0-only
// DATAPHYSIX bridge (2026 Nicolas Borne / Claude): feeds the simulator's DATAPHYSIX bridge screen (dpx_bridge.c,
// draw_dpx_bridge in ui_draw.c) from a real MIDI source over the Web MIDI API -- in practice, Logic Pro's
// DATAPHYSIX_ROTO_CONTROL.js sending its channel 16 (BRIDGE_CC) out through a Mac IAC bus, read here by Chrome or
// Edge (Web MIDI needs one of those; Safari and Firefox do not implement it as of this writing). No physical FM-1
// is touched or needed: this is the same dpx_bridge_cc() decoder the real firmware runs, fed a live copy of what
// Logic sends, so the screen drawn here is what the real FM-1 will show once this firmware is installed on it.
// Not tried against Logic yet: nothing here has been run outside this source file.
const CC_LO = 108, CC_HI = 126;                         // dpx_bridge.c's own range; anything else is ignored here

export function initDpxMidi(send, setStatus) {
  if (!navigator.requestMIDIAccess) {
    setStatus?.('no Web MIDI (use Chrome or Edge)');
    return;
  }
  navigator.requestMIDIAccess({ sysex: false }).then(access => {
    const attach = inp => {
      inp.onmidimessage = e => {
        const [status, cc, value] = e.data;
        if ((status & 0xF0) !== 0xB0 || (status & 0x0F) !== 15) return;   // channel 16 CC only (DATAPHYSIX's own)
        if (cc < CC_LO || cc > CC_HI) return;
        send({ t: 'dpxcc', cc, value });
      };
    };
    const list = () => {
      const names = [];
      for (const inp of access.inputs.values()) { attach(inp); names.push(inp.name); }
      setStatus?.(names.length ? `listening: ${names.join(', ')}` : 'no MIDI input found');
    };
    access.onstatechange = list;
    list();
  }, err => setStatus?.(`Web MIDI refused: ${err}`));
}
