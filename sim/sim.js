// sekwenz's simulator, the page's side: the screen, the keys and knobs, the clock, stand-in sounds, and the
// folder the pack keeps its files in (in this browser's storage). The unit itself is sim/base_emul.cpp.
(function () {
  'use strict';

  const STORE = 'sekwenz-sim/';
  const KNOBS = [
    { name: 'blue', colour: '#5a90c8', keys: ['1', '2', '3'] },
    { name: 'ochre', colour: '#c89258', keys: ['4', '5', '6'] },
    { name: 'grey', colour: '#a2a4a6', keys: ['7', '8', '9'] },
    { name: 'orange', colour: '#e84a27', keys: ['0', '-', '='] },
  ];
  // The keys as base_emul.cpp counts them.
  const K = { help: 0, metro: 1, synth: 2, drum: 3, tape: 4, mixer: 5, t1: 6, t2: 7, t3: 8, t4: 9, lift: 10, drop: 11, left: 36, right: 37,
              shift: 38, rec: 33, play: 34, stop: 35, seq: 44 };
  const SOUND_KEYS = [45, 46, 47, 16, 17, 18, 19, 20];
  const ROW1 = [['help', '?'], ['metro', 'tempo'], ['synth', 'SYNTH', 1], ['drum', 'DRUM'], ['tape', 'TAPE'], ['mixer', 'MIXER'],
                ['t1', 'T1', 1], ['t2', 'T2'], ['t3', 'T3'], ['t4', 'T4'], ['lift', 'LIFT', 1], ['drop', 'DROP']];
  const ROW2 = [['rec', 'REC', 0, 'rec'], ['play', 'PLAY'], ['stop', 'STOP'], ['left', '<', 1], ['right', '>'], ['shift', 'SHIFT'], ['seq', 'SEQ', 1]];
  const NOTE_NAMES = ['F', 'F#', 'G', 'G#', 'A', 'A#', 'B', 'C', 'C#', 'D', 'D#', 'E'];
  const NOTE_KEYS = { z: 0, s: 1, x: 2, d: 3, c: 4, f: 5, v: 6, b: 7, h: 8, n: 9, j: 10, m: 11, q: 12, w: 14, e: 16, r: 18, t: 19, y: 21, u: 23 };
  const KEY_KEYS = { Shift: 'shift', F1: 't1', F2: 't2', F3: 't3', F4: 't4', Backspace: 'lift', Enter: 'drop', ArrowLeft: 'left', ArrowRight: 'right',
                     Tab: 'seq', '`': 'help', ',': 'rec', '.': 'play', '/': 'stop' };
  // With Shift held a computer names these keys differently ('!' for '1'): where they sit says which they are.
  const CODE_KEYS = { Digit1: '1', Digit2: '2', Digit3: '3', Digit4: '4', Digit5: '5', Digit6: '6', Digit7: '7', Digit8: '8', Digit9: '9', Digit0: '0',
                      Minus: '-', Equal: '=', Backquote: '`', Comma: ',', Period: '.', Slash: '/' };

  const $ = (id) => document.getElementById(id);
  let sim = null, memory = null, tempo = 120, nextPulse = 0, audio = null, soundOn = false;
  const logLines = [];

  // ---------------------------------------------------------------- the page's store

  const bytes = () => new Uint8Array(memory.buffer);
  function cstr(at) {
    const m = bytes();
    let end = at;
    while (m[end]) ++end;
    return new TextDecoder().decode(m.subarray(at, end));
  }
  function b64(data) {
    let s = '';
    for (let i = 0; i < data.length; i += 0x8000) s += String.fromCharCode.apply(null, data.subarray(i, i + 0x8000));
    return btoa(s);
  }
  function unb64(text) {
    const s = atob(text), out = new Uint8Array(s.length);
    for (let i = 0; i < s.length; ++i) out[i] = s.charCodeAt(i);
    return out;
  }
  function storeGet(key) {
    const v = localStorage.getItem(STORE + key);
    return v === null ? null : unb64(v);
  }
  function storeSet(key, data) {
    try {
      localStorage.setItem(STORE + key, b64(data));
    } catch (e) {
      log('the browser has no room left for ' + key);
    }
    filesShown = false;
  }
  function storeDel(key) {
    const had = localStorage.getItem(STORE + key) !== null;
    localStorage.removeItem(STORE + key);
    filesShown = false;
    return had;
  }
  function storeNames(prefix) {
    const names = [];
    for (let i = 0; i < localStorage.length; ++i) {
      const k = localStorage.key(i);
      if (k.startsWith(STORE + prefix)) names.push(k.slice(STORE.length + prefix.length));
    }
    return names.sort();
  }

  function log(text) {
    logLines.push(text);
    if (logLines.length > 60) logLines.shift();
    $('log').textContent = logLines.join('\n');
    $('log').scrollTop = 1e6;
  }

  // ---------------------------------------------------------------- stand-in sounds

  const voices = new Map();     // what sounds of the synth: a note played now by its number, a note of the tape's by 't<track>:<note>'
  function ctx() {
    if (!audio) {
      audio = new (window.AudioContext || window.webkitAudioContext)();
      const comp = audio.createDynamicsCompressor();
      comp.connect(audio.destination);
      audio.out = audio.createGain();
      audio.out.gain.value = 0.5;
      audio.out.connect(comp);
      const n = audio.sampleRate, buf = audio.createBuffer(1, n, n), d = buf.getChannelData(0);
      for (let i = 0; i < n; ++i) d[i] = Math.random() * 2 - 1;
      audio.noise = buf;
    }
    return audio;
  }
  function env(gainNode, t, peak, attack, decay, floor) {
    const g = gainNode.gain;
    g.setValueAtTime(0.0001, t);
    g.linearRampToValueAtTime(peak, t + attack);
    g.exponentialRampToValueAtTime(Math.max(floor, 0.0001), t + attack + decay);
  }
  function noise(a, t, dur, type, freq, peak) {
    const src = a.createBufferSource(), f = a.createBiquadFilter(), g = a.createGain();
    src.buffer = a.noise;
    f.type = type;
    f.frequency.value = freq;
    env(g, t, peak, 0.001, dur, 0.0001);
    src.connect(f).connect(g).connect(a.out);
    src.start(t, Math.random() * 0.5);
    src.stop(t + dur + 0.05);
  }
  function tone(a, t, f0, f1, dur, peak, type) {
    const o = a.createOscillator(), g = a.createGain();
    o.type = type || 'sine';
    o.frequency.setValueAtTime(f0, t);
    o.frequency.exponentialRampToValueAtTime(Math.max(f1, 20), t + dur);
    env(g, t, peak, 0.001, dur, 0.0001);
    o.connect(g).connect(a.out);
    o.start(t);
    o.stop(t + dur + 0.05);
  }
  // The drum: a sound a key, laid out as sekwenz's starter grooves take the unit's kits to be.
  function drum(note, velocity) {
    const a = ctx(), t = a.currentTime, v = (velocity / 127) ** 1.5, lane = ((note - 53) % 24 + 24) % 24;
    switch (lane) {
      case 0: tone(a, t, 150, 42, 0.32, 1.0 * v); break;                                    // kick
      case 1: tone(a, t, 110, 36, 0.5, 0.9 * v); break;
      case 2: tone(a, t, 220, 150, 0.12, 0.5 * v, 'triangle'); noise(a, t, 0.18, 'highpass', 1500, 0.6 * v); break;   // snare
      case 3: tone(a, t, 260, 180, 0.09, 0.4 * v, 'triangle'); noise(a, t, 0.12, 'bandpass', 2500, 0.6 * v); break;
      case 4: tone(a, t, 820, 780, 0.04, 0.5 * v, 'square'); break;                         // rim
      case 5: noise(a, t, 0.02, 'bandpass', 1200, 0.7 * v); noise(a, t + 0.012, 0.02, 'bandpass', 1200, 0.7 * v);
              noise(a, t + 0.026, 0.16, 'bandpass', 1200, 0.7 * v); break;                  // clap
      case 6: noise(a, t, 0.09, 'highpass', 6000, 0.35 * v); break;                         // tambourine
      case 7: noise(a, t, 0.05, 'highpass', 4500, 0.25 * v); break;                         // shaker
      case 8: noise(a, t, 0.045, 'highpass', 8000, 0.4 * v); break;                         // closed hat
      case 9: noise(a, t, 0.08, 'highpass', 7000, 0.35 * v); break;
      case 10: noise(a, t, 0.32, 'highpass', 7000, 0.35 * v); break;                        // open hat
      case 11: noise(a, t, 0.9, 'highpass', 5000, 0.25 * v); break;
      default: tone(a, t, 90 + (lane - 12) * 34, 70 + (lane - 12) * 26, 0.22, 0.6 * v, lane & 1 ? 'triangle' : 'sine');   // toms and blips
    }
  }
  function noteOn(host, note, velocity) {
    if (!soundOn) return;
    if (host === 1) drum(note, velocity);
    else synthOn(note, note, velocity);
  }
  function noteOff(host, note) {
    if (host !== 1) synthOff(note);
  }
  function synthOn(id, note, velocity) {
    const a = ctx(), t = a.currentTime, freq = 440 * 2 ** ((note - 69) / 12);
    synthOff(id);
    const o1 = a.createOscillator(), o2 = a.createOscillator(), f = a.createBiquadFilter(), g = a.createGain();
    o1.type = 'sawtooth';
    o2.type = 'square';
    o1.frequency.value = freq;
    o2.frequency.value = freq * 1.004;
    f.type = 'lowpass';
    f.Q.value = 4;
    f.frequency.setValueAtTime(600 + velocity * 30, t);
    f.frequency.exponentialRampToValueAtTime(500 + velocity * 8, t + 0.25);
    g.gain.setValueAtTime(0.0001, t);
    g.gain.linearRampToValueAtTime(0.16 * (velocity / 127), t + 0.005);
    o1.connect(f);
    o2.connect(f);
    f.connect(g).connect(a.out);
    o1.start(t);
    o2.start(t);
    voices.set(id, { o1, o2, g });
  }
  function synthOff(id) {
    const v = voices.get(id);
    if (!v) return;
    voices.delete(id);
    const t = audio.currentTime;
    v.g.gain.cancelScheduledValues(t);
    v.g.gain.setTargetAtTime(0.0001, t, 0.04);
    v.o1.stop(t + 0.4);
    v.o2.stop(t + 0.4);
  }
  function noteBend(host, note, cents) {
    const v = voices.get(note);
    if (host === 1 || !v) return;
    v.o1.detune.setTargetAtTime(cents, audio.currentTime, 0.004);
    v.o2.detune.setTargetAtTime(cents, audio.currentTime, 0.004);
  }
  // The tape's metronome: a click a beat while the tape runs, higher on a bar's first.
  function click(accent) {
    if (!soundOn) return;
    const a = ctx(), f = accent ? 2100 : 1400;
    tone(a, a.currentTime, f, f, 0.035, accent ? 0.45 : 0.3, 'square');
  }
  // What a tape track holds, played back: the notes it recorded, with the same stand-in sounds.
  function tapeNote(track, host, note, velocity) {
    if (host === 1) {
      if (velocity && soundOn) drum(note, velocity);
      return;
    }
    const id = 't' + track + ':' + note;
    if (velocity && soundOn) synthOn(id, note, velocity);
    else synthOff(id);
  }
  function tapeQuiet() {
    for (const id of Array.from(voices.keys())) {
      if (typeof id === 'string') synthOff(id);
    }
  }

  // ---------------------------------------------------------------- what the unit asks of the page

  const env_ = {
    js_note_on: noteOn,
    js_note_off: noteOff,
    js_note_bend: noteBend,
    js_restart() { nextPulse = performance.now() + 60000 / (tempo * 96); },
    js_click: click,
    js_tape_note: tapeNote,
    js_tape_quiet: tapeQuiet,
    js_log(at) { log(cstr(at)); },
    js_store_get(key, out, room) {
      const data = storeGet(cstr(key));
      if (data === null) return -1;
      if (data.length > room) return -2;
      bytes().set(data, out);
      return data.length;
    },
    js_store_set(key, data, n) { storeSet(cstr(key), bytes().slice(data, data + n)); },
    js_store_del(key) { return storeDel(cstr(key)) ? 1 : 0; },
    js_store_list(prefix, names, room) {
      const m = bytes(), enc = new TextEncoder();
      let at = 0, count = 0;
      for (const name of storeNames(cstr(prefix))) {
        const b = enc.encode(name);
        if (b.length > 39) continue;
        if (at + b.length + 1 > room) break;
        m.set(b, names + at);
        m[names + at + b.length] = 0;
        at += b.length + 1;
        ++count;
      }
      return count;
    },
  };

  // ---------------------------------------------------------------- the panel

  const down = new Set();
  function press(el, on, off) {
    let held = false;
    el.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      el.setPointerCapture(e.pointerId);
      held = true;
      el.classList.add('down');
      wake();
      on();
    });
    const up = () => {
      if (!held) return;
      held = false;
      el.classList.remove('down');
      off();
    };
    el.addEventListener('pointerup', up);
    el.addEventListener('pointercancel', up);
  }
  function wake() {
    if (soundOn && audio && audio.state === 'suspended') audio.resume();
  }
  const turned = [0, 0, 0, 0];
  function turn(knob, steps) {
    sim.sim_turn(knob, steps);
    turned[knob] += steps;
    document.querySelectorAll('.knob')[knob].style.setProperty('--turn', turned[knob] * 15 + 'deg');
  }
  function build() {
    KNOBS.forEach((k, i) => {
      const el = document.createElement('div');
      el.className = 'knob';
      el.style.background = k.colour;
      el.title = k.name + ': scroll to turn, click to press; keys ' + k.keys.join(' ');
      el.textContent = k.name;
      let wheel = 0;
      el.addEventListener('wheel', (e) => {
        e.preventDefault();
        wheel += e.deltaY || e.deltaX;               // with Shift held, a browser scrolls sideways
        while (Math.abs(wheel) >= 30) {
          turn(i, wheel > 0 ? -1 : 1);
          wheel -= Math.sign(wheel) * 30;
        }
      }, { passive: false });
      press(el, () => sim.sim_knob(i, 1), () => sim.sim_knob(i, 0));
      $('knobs').appendChild(el);
    });
    const button = (row, id, label, gap, cls) => {
      const el = document.createElement('div');
      el.className = 'btn' + (gap ? ' gap' : '') + (cls ? ' ' + cls : '');
      el.textContent = label;
      el.dataset.key = id;
      press(el, () => sim.sim_key(typeof id === 'number' ? id : K[id], 1), () => sim.sim_key(typeof id === 'number' ? id : K[id], 0));
      row.appendChild(el);
    };
    ROW1.forEach(([id, label, gap]) => button($('row1'), id, label, gap));
    SOUND_KEYS.forEach((key, i) => button($('row2'), key, String(i + 1), 0));
    ROW2.forEach(([id, label, gap, cls], i) => button($('row2'), id, label, gap || i === 0, cls));
    for (let i = 0; i < 24; ++i) {
      const el = document.createElement('div'), name = NOTE_NAMES[i % 12];
      el.className = 'pk' + (name.length > 1 ? ' black' : '');
      el.textContent = name;
      press(el, () => sim.sim_note(i, 1, 100), () => sim.sim_note(i, 0, 0));
      $('piano').appendChild(el);
    }
    window.addEventListener('keydown', (e) => {
      if (e.target instanceof HTMLInputElement && e.target.type === 'number') return;
      if (e.metaKey || e.ctrlKey || e.altKey) return;
      if (act(keyOf(e), true, e.repeat)) e.preventDefault();
    });
    window.addEventListener('keyup', (e) => {
      if (act(keyOf(e), false, false)) e.preventDefault();
    });
    window.addEventListener('blur', () => {
      for (const key of Array.from(down)) act(key, false, false);
    });
  }
  // The name a computer key goes by here: what it types, or, when Shift makes that something else, where it sits.
  function keyOf(e) {
    const key = e.key.length === 1 ? e.key.toLowerCase() : e.key;
    if (key in NOTE_KEYS || key in KEY_KEYS || KNOBS.some((k) => k.keys.includes(key))) return key;
    return CODE_KEYS[e.code] || key;
  }
  // A computer key. Answers whether it was one of ours.
  function act(key, isDown, repeat) {
    wake();
    for (let i = 0; i < 4; ++i) {
      const [left, push, right] = KNOBS[i].keys;
      if (key === left || key === right) {
        if (isDown) turn(i, key === left ? -1 : 1);
        return true;
      }
      if (key === push) {
        if (!repeat) sim.sim_knob(i, isDown ? 1 : 0);
        return true;
      }
    }
    if (repeat) return key in NOTE_KEYS || key in KEY_KEYS;
    if (isDown) down.add(key);
    else down.delete(key);
    if (key in NOTE_KEYS) {
      sim.sim_note(NOTE_KEYS[key], isDown ? 1 : 0, 100);
      return true;
    }
    if (key in KEY_KEYS) {
      sim.sim_key(K[KEY_KEYS[key]], isDown ? 1 : 0);
      return true;
    }
    return false;
  }

  // ---------------------------------------------------------------- the frame and the clock

  let image = null, filesShown = false, lastState = '';
  function frame() {
    const at = sim.sim_frame(Math.floor(performance.now()) >>> 0);
    const px = new Uint16Array(memory.buffer, at, 480 * 224), out = image.data;
    for (let i = 0, o = 0; i < px.length; ++i, o += 4) {
      const p = px[i], r = p >> 11, g = (p >> 5) & 63, b = p & 31;
      out[o] = (r << 3) | (r >> 2);
      out[o + 1] = (g << 2) | (g >> 4);
      out[o + 2] = (b << 3) | (b >> 2);
      out[o + 3] = 255;
    }
    $('screen').getContext('2d').putImageData(image, 0, 0);
    status();
    if (!filesShown) files();
    requestAnimationFrame(frame);
  }
  function pump() {
    const now = performance.now(), period = 60000 / (tempo * 96);
    let n = 0;
    while (nextPulse <= now && n < 96) {
      sim.sim_pulse();
      nextPulse += period;
      ++n;
    }
    if (n === 96) nextPulse = now + period;        // the page was asleep: do not run after it
  }
  function status() {
    const s = (i) => sim.sim_state(i), mode = ['synth', 'drum', 'tape', 'mixer', '', '', '', 'sequencer'][s(0)];
    const text = `screen <b>${mode}</b> · instrument <b>${s(1) ? 'drum' : 'synth'}</b> sound <b>${s(10)}</b> · sequencer <b>${s(2) ? 'on' : 'off'}</b>` +
      `${s(15) ? ' playing' : ''} · tape <b>${s(6) + 1}</b> track <b>${s(5) + 1}</b> ` +
      `${s(4) ? `<b class="bad">REC</b> bar ${s(17)}` : s(3) ? `<b>PLAY</b> bar ${s(17)}` : 'stopped'}` +
      ` · misuse <b class="${s(8) ? 'bad' : ''}">${s(8)}</b> refused notes <b>${s(9)}</b>`;
    if (text !== lastState) {
      lastState = text;
      $('state').innerHTML = text;
    }
    const moved = s(12), bars = $('locks').children;
    for (let k = 0; k < 4; ++k) {
      const i = bars[k].firstChild;
      i.style.width = (sim.sim_wave_knob(k) / 32767 * 100).toFixed(1) + '%';
      i.className = moved & (1 << k) ? 'on' : '';
    }
    document.querySelectorAll('.btn').forEach((el) => {
      const id = el.dataset.key;
      const lit = (id === 'synth' && s(0) === 0) || (id === 'drum' && s(0) === 1) || (id === 'tape' && s(0) === 2) || (id === 'mixer' && s(0) === 3) ||
                  (id === 'seq' && s(0) === 7) || (id === 'rec' && s(4)) || (id === 'play' && s(3));
      el.classList.toggle('lit', !!lit);
    });
  }
  function files() {
    filesShown = true;
    const list = $('files');
    list.textContent = '';
    const names = storeNames('f0/');
    if (!names.length) {
      const li = document.createElement('li');
      li.className = 'none';
      li.textContent = 'empty: a project is saved once it has a note';
      list.appendChild(li);
    }
    for (const name of names) {
      const li = document.createElement('li'), a = document.createElement('a'), del = document.createElement('button');
      const data = storeGet('f0/' + name);
      a.textContent = `${name} (${data.length} bytes)`;
      a.href = URL.createObjectURL(new Blob([data], { type: name.endsWith('.mid') ? 'audio/midi' : 'application/octet-stream' }));
      a.download = name;
      del.textContent = 'remove';
      del.onclick = () => storeDel('f0/' + name);
      li.append(a, del);
      list.appendChild(li);
    }
  }
  async function take(file) {
    if (!file) return;
    const name = file.name.replace(/[^A-Za-z0-9._-]/g, '-').slice(0, 39);
    storeSet('f0/' + name, new Uint8Array(await file.arrayBuffer()));
    log('put ' + name + ' into the folder');
  }

  async function start() {
    const got = await WebAssembly.instantiateStreaming(fetch('sekwenz.wasm'), { env: env_ });
    sim = got.instance.exports;
    memory = sim.memory;
    image = $('screen').getContext('2d').createImageData(480, 224);
    for (let k = 0; k < 4; ++k) $('locks').appendChild(document.createElement('div')).appendChild(document.createElement('i'));
    build();
    sim.sim_start(tempo * 100);
    nextPulse = performance.now();
    setInterval(pump, 3);
    requestAnimationFrame(frame);

    $('tempo').addEventListener('change', (e) => {
      tempo = Math.min(200, Math.max(40, Number(e.target.value) || 120));
      e.target.value = tempo;
      sim.sim_tempo(tempo * 100);
    });
    $('tape-next').onclick = () => sim.sim_tape(0);
    $('tape-new').onclick = () => sim.sim_tape(1);
    $('tape-copy').onclick = () => sim.sim_tape(2);
    $('disk').onchange = (e) => sim.sim_disk(e.target.checked ? 1 : 0);
    $('metro').onchange = (e) => sim.sim_metro(e.target.checked ? 1 : 0);
    sim.sim_metro($('metro').checked ? 1 : 0);
    $('sound').onclick = () => {
      soundOn = !soundOn;
      if (soundOn) ctx().resume();
      $('sound').textContent = 'sound: ' + (soundOn ? 'on' : 'off');
    };
    $('reset').onclick = () => {
      if (!confirm('Forget every project and setting this page keeps?')) return;
      for (const name of storeNames('')) localStorage.removeItem(STORE + name);
      location.reload();
    };
    $('upload').onchange = (e) => take(e.target.files[0]);
    document.addEventListener('dragover', (e) => e.preventDefault());
    document.addEventListener('drop', (e) => {
      e.preventDefault();
      take(e.dataTransfer.files[0]);
    });
    window.sekwenzSim = { sim, K, turn, act, storeNames, log: logLines };       // for trying things from the console
  }

  start().catch((e) => {
    $('state').textContent = 'the simulator did not start: ' + e;
  });
})();
