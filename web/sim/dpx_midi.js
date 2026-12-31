// SPDX-License-Identifier: GPL-3.0-only
// DATAPHYSIX bridge (2026 Nicolas Borne / Claude): feeds the simulator's DATAPHYSIX bridge screen (dpx_bridge.c,
// draw_dpx_bridge in ui_draw.c) from a real MIDI source over the Web MIDI API -- in practice, Logic Pro's
// DATAPHYSIX_ROTO_CONTROL.js sending its channel 16 (BRIDGE_CC) out through a Mac IAC bus, read here by Chrome or
// Edge (Web MIDI needs one of those; Safari and Firefox do not implement it as of this writing). No physical FM-1
// is touched or needed: this is the same dpx_bridge_cc() decoder the real firmware runs, fed a live copy of what
// Logic sends, so the screen drawn here is what the real FM-1 will show once this firmware is installed on it.
//
// 2026-12-15 (the author's own request): with several DATAPHYSIX sequences running in Logic at once, each routed
// to its own IAC bus / virtual port so their channel-16 feedback doesn't merge into one unreadable stream, this
// file now listens to exactly ONE input port at a time -- never all of them -- so the bridge screen always shows
// a single, coherent sequence: whichever one the author picks from the small port menu this file adds to the page.
//
// 2026-12-15 (fix): this used to hardcode channel 16 (`(status & 0x0F) !== 15`) and drop everything else, from
// before DATAPHYSIX instances could pick their own bridge channel (9-16, "Pont Canal" / PRESET on the firmware
// side). That made the PRESET channel selector a no-op in this browser simulator: only channel 16 ever reached
// here, and sim_dpx_cc() on the C side used to ignore channel entirely too (see tests/sim_core.c), so whatever
// got through was shown regardless of which channel PRESET was tuned to. Now every channel 9-16 is let through,
// tagged with its real channel, and the firmware's own dpx_bridge_channel() check (seq.c, exercised here through
// sim_dpx_cc(ch, cc, v)) decides whether it's the one currently being watched -- exactly as on real hardware.
const CC_LO = 50, CC_HI = 126;                          // dpx_bridge.c's per-channel bridge data range: 50-63 the BEND phrase
                                                         // and the PLAYER's chord (script 20.247), 79 edited step
                                                         // type (script 20.237, before: 126), 80-97 song
                                                         // name + BPM (2026-12-22, script 20.224) and 108-126 the
                                                         // step/edit/bend packets (2026-12-22 fix: this file's range
                                                         // was never widened when the name/BPM feature was added on
                                                         // the firmware side, so that data was silently dropped here
                                                         // even though dpx_bridge_cc() already decoded it)
const CC_CHANNEL_SELECT = 127;                          // remote channel-select, from a small separate Logic track
                                                         // forwarding one Roto/S1 knob, independent of whichever
                                                         // channel 9-16 is currently watched -- see dpx_bridge.c's
                                                         // dpx_bridge_cc_any()
const CC_PAGE_SELECT = 100;                             // remote page-select: same idea, a second knob (the
                                                         // author's Roland S1: CC3/LFO) picking which bridge page
                                                         // is shown instead of which channel
const REMOTE_SELECT = [CC_CHANNEL_SELECT, CC_PAGE_SELECT];
const REMOTE_SELECT_CH = 15;                            // 2026-12-16 fix: these two are restricted to channel 16
                                                         // ONLY (not "any channel" as first built) -- CC100 in
                                                         // particular collides with DATAPHYSIX_ROTO_CONTROL.js's
                                                         // own channel-11 LED chase and channel-13 RANDOM CC ABC,
                                                         // which hijacked the page the instant the sequence played
                                                         // (see dpx_bridge.c's dpx_bridge_cc_any() for the story)
const PREF_KEY = 'dpxMidiPortId';

// ---- the way back (2026-12-25, firmware dpx_remote.c): while the bridge screen is open, the FM-1's keys, knobs and
// buttons go to Logic: notes on channel 1, CCs on channel 12. No port is used until one is picked (OUT menu). It must
// not be the input's own bus: what Logic sends to the page would come back into Logic (channel 16's numbers are also
// the Roto's), so a port with the input's name is refused.
const PREF_OUT = 'dpxMidiOutId';
let outPort = null, inName = null;
export function pickOut(port, inputName) { return port && port.name !== inputName ? port : null; }
export function dpxMidiOut(messages) {
  if (!outPort) return;
  for (const m of messages) outPort.send(m);
}

export function onCC(send) {
  return e => {
    const [status, d1, d2] = e.data;
    if ((status & 0xF0) === 0xE0) {                     // 2026-12-26 (l'auteur: "oui je voudrais la vraie
                                                         // courbe"): le vrai Pitch Bend (page DPX BEND), sur
                                                         // N'IMPORTE QUEL canal -- contrairement aux CC du
                                                         // bridge ci-dessous, pas limite a 8-15: le script
                                                         // l'envoie sur bendCh() (DATAPHYSIX_ROTO_CONTROL.js,
                                                         // OUT_CH par defaut, le canal de sortie du synthe),
                                                         // que l'auteur route sur ce meme bus IAC pour que la
                                                         // courbe s'affiche (dpx_bridge_pb n'a pas de filtre de
                                                         // canal, meme raison). d1/d2 = (lsb, msb), ordre du fil.
      send({ t: 'dpxpb', lsb: d1, msb: d2 });
      return;
    }
    const [, cc, value] = e.data;
    if ((status & 0xF0) !== 0xB0) return;
    const ch = status & 0x0F;                           // 0-indexed: 8..15 = MIDI channel 9..16
    if (REMOTE_SELECT.includes(cc)) {
      if (ch === REMOTE_SELECT_CH) {
        send({ t: 'dpxcc', ch, cc, value });
      }
      return;
    }
    if (ch < 8 || ch > 15) return;
    if (cc < CC_LO || cc > CC_HI) return;
    send({ t: 'dpxcc', ch, cc, value });
  };
}

function buildMenu(id, top, title) {
  const sel = document.createElement('select');
  sel.id = id;
  sel.title = title;
  Object.assign(sel.style, {
    position: 'fixed', top, right: '8px', zIndex: 1000, font: '12px monospace',
    background: '#111', color: '#9CFFB0', border: '1px solid #2f6b47', borderRadius: '4px', padding: '2px 4px',
  });
  document.body.appendChild(sel);
  return sel;
}

// what the FM-1's controls do while the DATAPHYSIX screen is open (firmware dpx_remote.c), beside the menus
function buildLegend() {
  const d = document.createElement('details');
  d.id = 'dpxLegend';
  Object.assign(d.style, {
    position: 'fixed', top: '60px', right: '8px', zIndex: 1000, font: '12px monospace', color: '#9CFFB0', background: '#111',
    border: '1px solid #2f6b47', borderRadius: '4px', padding: '4px 6px', maxWidth: '330px', lineHeight: '1.5',
  });
  d.innerHTML = `<summary>DATAPHYSIX : qui fait quoi</summary>
<b>SELECT</b> page (STEPS, BEND, NOTES...)  <b>PRESETS</b> canal du pont<br>
<b>clavier</b> transpose  <b>OCT</b> octave  <b>ARP</b> machine DM / NW / PLAYER<br>
<b>touches blanches</b> le pas joué (à l'arrêt : C4)  <b>PLAY</b> allumé quand Logic joue<br>
<b>GLO + SEQ</b> tenus : boîte à rythmes, et retour<br>
<br><b>page BEND</b><br>KNOB1 style, 2 amplitude, 3 longueur, 4 surprise<br>FX nouvelle phrase, ENV ON/OFF, SEL auto, LFO reset<br>
<br><b>machine PLAYER</b> (autres pages)<br>KNOB1 root, 2 player, 3 suivi, 4 style du joueur<br>FX nouvelle grille, SEL nouveau lead, ENV live, LFO reset<br>
<br><b>machines DM / NW</b><br>KNOB1 root, 2 style, 3 basse, 4 densité<br>FX progression, SEL basse, ENV hold, LFO reset, EDIT undo`;
  document.body.appendChild(d);
}

export function initDpxMidi(send, setStatus) {
  if (!navigator.requestMIDIAccess) {
    setStatus?.('no Web MIDI (use Chrome or Edge)');
    return;
  }
  buildLegend();
  const menu = buildMenu('dpxMidiPort', '8px', 'DATAPHYSIX: from Logic (the screen)');
  const outMenu = buildMenu('dpxMidiOut', '34px', 'DATAPHYSIX: to Logic (keys, knobs, buttons)');
  let current = null;                                   // the MIDIInput currently attached
  const handler = onCC(send);

  const attach = (inp) => {
    if (current) current.onmidimessage = null;
    current = inp || null;
    inName = current?.name ?? null;
    if (outPort && !pickOut(outPort, inName)) setOut(null);
    if (current) {
      current.onmidimessage = handler;
      localStorage.setItem(PREF_KEY, current.id);
      setStatus?.(`listening: ${current.name}`);
    } else {
      setStatus?.('no MIDI input found');
    }
  };

  let setOut = () => {};
  navigator.requestMIDIAccess({ sysex: false }).then(access => {
    setOut = port => {
      const was = outPort;
      outPort = pickOut(port, inName);
      if (outPort && outPort !== was) { outPort.send([0xBB, 119, 127]); outPort.send([0xBB, 119, 0]); }   // the script sends all it has (20.247)
      if (port && !outPort) setStatus?.(`output refused: ${port.name} is the input's bus`);
      outMenu.value = outPort ? outPort.id : '';
      if (port === null || outPort) localStorage.setItem(PREF_OUT, outPort ? outPort.id : '');
    };
    const refreshOut = () => {
      const outs = [...(access.outputs?.values() ?? [])];
      outMenu.innerHTML = '<option value="">OUT: none</option>';
      for (const o of outs) {
        const opt = document.createElement('option');
        opt.value = o.id;
        opt.textContent = `OUT: ${o.name}`;
        outMenu.appendChild(opt);
      }
      const want = outs.find(o => o.id === (outPort?.id ?? localStorage.getItem(PREF_OUT)));
      if (want) setOut(want); else { outPort = null; outMenu.value = ''; }
    };
    outMenu.addEventListener('change', () => setOut(access.outputs?.get(outMenu.value) ?? null));
    const refresh = () => {
      const inputs = [...access.inputs.values()];
      const prevId = current?.id;
      menu.innerHTML = '';
      if (inputs.length === 0) {
        menu.hidden = true;
        attach(null);
        refreshOut();
        return;
      }
      menu.hidden = false;
      for (const inp of inputs) {
        const opt = document.createElement('option');
        opt.value = inp.id;
        opt.textContent = inp.name;
        menu.appendChild(opt);
      }
      const wanted = prevId || localStorage.getItem(PREF_KEY);
      const pick = inputs.find(i => i.id === wanted) || inputs[0];
      menu.value = pick.id;
      if (pick.id !== current?.id) attach(pick);
      refreshOut();
    };
    menu.addEventListener('change', () => {
      const inputs = [...access.inputs.values()];
      attach(inputs.find(i => i.id === menu.value) || null);
    });
    access.onstatechange = refresh;                      // a port plugged in / unplugged (a new IAC bus, etc.)
    refresh();
  }, err => setStatus?.(`Web MIDI refused: ${err}`));
}
