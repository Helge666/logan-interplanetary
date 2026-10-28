// Plugin page: draws the instrument from the GUI 02 layout (ui/gui/layout.js, state.js), adds the bar of
// extra features and binds both to the plugin parameters.
//
// Bridge (src/plugin/PluginEditor.cpp):
//   JS -> C++  loganHello() -> {params: [{id, name, value, default, text, steps}]}
//              loganSet(id, normalised), loganGesture(id, active), loganNote(keyIndex, on)
//   C++ -> JS  event "loganParams" {params: [{id, value, text}]}, event "loganKeys" {held: [keyIndex]}
// All parameter values travel normalised (0..1), like host automation.
const L = window.LOGAN_LAYOUT;
const M = new LoganState(L);
const C = new Map(L.controls.map(c => [c.id, c]));
const K = new Map(L.keys.map(k => [k.id, k]));
const NS = "http://www.w3.org/2000/svg";
const native = typeof window.__JUCE__ !== "undefined";
const Juce = native ? await import("./juce/index.js") : null; // served by the plugin only

// GUI control -> plugin parameter. The five registers drive the "mode" choice (radio buttons, like the hardware).
const PARAM_OF = {
  percussion: "bass_perc", extraBass: "bass_bass",
  bassCello: "bass_cello", bassViola: "bass_viola", bassViolin: "bass_violin",
  trebleCello: "treble_cello", trebleViola: "treble_viola", trebleViolin: "treble_violin",
  bassAttack: "bass_attack", bassSustain: "bass_sustain", trebleAttack: "treble_attack", trebleSustain: "treble_sustain",
  pitch: "tuning", impedance: "impedance", split: "split_key",
};
const GUI_OF = Object.fromEntries(Object.entries(PARAM_OF).map(([g, p]) => [p, g]));
const NUM_MODES = 5, NUM_KEYS = 49;
const REGISTER_NAMES = ["O", "ACC.", "SOLO", "ORCH.", "ORGAN"];

const BAR = [
  { title: "OUTPUT", items: [
    { id: "master_volume", label: "Volume", kind: "knob" },
    { id: "octave", label: "Octave", kind: "stepper" },
    { id: "stereo", label: "Stereo", kind: "switch" } ] },
  { title: "CHARACTER", items: [
    { id: "noise", label: "Noise", kind: "knob" },
    { id: "hum", label: "Hum", kind: "knob" },
    { id: "mains", label: "Mains", kind: "choice" },
    { id: "drift", label: "Drift", kind: "knob" } ] },
  { title: "UNIT", items: [
    { id: "tolerance", label: "Tolerance", kind: "knob" },
    { id: "unit", label: "Unit", kind: "stepper" } ] },
  { title: "GATE", items: [
    { id: "gate", label: "Gate", kind: "switch" },
    { id: "gate_threshold", label: "Threshold", kind: "knob" },
    { id: "gate_range", label: "Range", kind: "knob" },
    { id: "gate_release", label: "Release", kind: "knob" } ] },
];

// ---------------------------------------------------------------------------------------------------------------
// Plugin parameter state (mirror of the host's values)

const P = new Map(); // id -> {name, value, default, text, steps}
const call = name => (native ? Juce.getNativeFunction(name) : async () => null);
const nativeSet = call("loganSet"), nativeGesture = call("loganGesture"), nativeNote = call("loganNote"), nativeHello = call("loganHello");

function paramText(id) {
  const p = P.get(id);
  if (!p) return "";
  if (id === "octave") return "C" + Math.round(p.value * (p.steps > 1 ? p.steps - 1 : 4)); // lowest key: C(octave + 1)
  if (p.text !== undefined) return p.text;
  return Math.round(p.value * 100) + " %"; // preview without a plugin
}

function setParam(id, value, fromHost = false, text) {
  const p = P.get(id) || { name: id, value: 0, default: 0, steps: 0 };
  value = Math.max(0, Math.min(1, value));
  if (p.steps > 1) value = Math.round(value * (p.steps - 1)) / (p.steps - 1);
  const changed = Math.abs(p.value - value) > 1e-7;
  p.value = value;
  if (fromHost) p.text = text;
  else if (native) p.text = undefined; // until the host echoes the formatted text
  P.set(id, p);
  if (!fromHost && changed) nativeSet(id, value);
  reflect(id);
}

let gestureId = null;
function beginGesture(id) { if (gestureId) endGesture(); gestureId = id; nativeGesture(id, true); }
function endGesture() { if (gestureId) { nativeGesture(gestureId, false); gestureId = null; } }

// ---------------------------------------------------------------------------------------------------------------
// Readout (left end of the bar): name and value of the control under the mouse or being moved

let readoutId = null;
function label(id) {
  const g = GUI_OF[id];
  if (id === "mode") return "Mode";
  if (g) return C.get(g).label;
  return P.get(id)?.name ?? id;
}
// Idle: the active panel mode.
function showReadout(id) {
  readoutId = id;
  const shown = id ?? "mode";
  document.getElementById("readout-name").textContent = label(shown);
  document.getElementById("readout-value").textContent = shown === "mode" ? REGISTER_NAMES[modeIndex()] : paramText(shown);
}
const modeIndex = () => Math.round((P.get("mode")?.value ?? 0) * (NUM_MODES - 1));

// ---------------------------------------------------------------------------------------------------------------
// Instrument view (adapted from the GUI 02 browser adapter, main view only)

const image = (path, r, cls = "") => `<image class="${cls}" href="gui/${path}" x="${r[0]}" y="${r[1]}" width="${r[2]}" height="${r[3]}" preserveAspectRatio="none"/>`;
const pts = p => p.map(v => v.join(",")).join(" ");
const svg = document.createElementNS(NS, "svg");
svg.setAttribute("viewBox", "0 0 2048 759");
const whiteThenBlack = L.keys.filter(k => !k.black).concat(L.keys.filter(k => k.black));

function definition(c) {
  if (c.type === "slider") return `<g class="moving">${image(c.sprite, [-c.anchor[0], -c.anchor[1], ...c.spriteSize])}</g>`;
  if (c.type === "toggle") return image(c.up, c.rect, "up") + image(c.down, c.rect, "down");
  if (c.type === "rotary") return `<g transform="translate(${c.centre.join(" ")})"><circle r="7.4" fill="#080c0d"/><circle r="5.8" fill="url(#metal)" stroke="#333b3c" stroke-width=".7"/><g class="screw-slot"><path d="M-4.7 0H4.7" stroke="#090d0e" stroke-width="1.7"/><path d="M-4.5 1H4.5" stroke="#d4d0c7" stroke-opacity=".42" stroke-width=".5"/></g></g>`;
  const [x0, x1, y] = c.rail;
  return `<path d="M${x0} ${y} H${x1}" stroke="#999e9e" opacity=".42" stroke-width="1"/><path class="bass-rail" d="" stroke="#efbc65" opacity=".85" stroke-width="1.8"/><g class="moving">${image(c.sprite, [-7, -9, 14, 18])}</g>`;
}
function hit(c) {
  const cls = c.type === "slider" ? "slider-hit" : c.type === "split" ? "split-hit" : "";
  const attrs = `class="control ${cls}" data-control="${c.id}"`;
  if (c.hitPolygon) return `<polygon ${attrs} points="${pts(c.hitPolygon)}"/>`;
  if (c.hitCircle) return `<circle ${attrs} cx="${c.hitCircle[0]}" cy="${c.hitCircle[1]}" r="${c.hitCircle[2]}"/>`;
  return `<rect ${attrs} x="-13" y="-10" width="26" height="22"/>`;
}

let layers = "", hits = "";
for (const k of whiteThenBlack) layers += `<g data-visual="${k.id}">${image(k.up, k.rect, "up")}${image(k.down, k.rect, "down")}</g>`;
for (const c of L.controls) layers += `<g data-visual="${c.id}" ${c.type === "slider" ? 'filter="url(#shadow)"' : ""}>${definition(c)}</g>`;
for (const k of whiteThenBlack) hits += `<polygon class="control key-hit" data-control="${k.id}" points="${pts(k.polygon)}"/>`;
for (const c of L.controls) hits += hit(c);
svg.innerHTML = `<defs><radialGradient id="metal"><stop stop-color="#a8aaa2"/><stop offset=".6" stop-color="#727774"/><stop offset="1" stop-color="#343b3c"/></radialGradient><filter id="shadow" x="-65%" y="-65%" width="240%" height="250%"><feDropShadow dx="1.9" dy="3" stdDeviation="1.4" flood-color="#000" flood-opacity=".4"/></filter></defs>${image(L.background, [0, 0, 2048, 759])}${layers}${hits}`;
document.getElementById("instrument").append(svg);
const visual = id => svg.querySelector(`[data-visual="${id}"]`);
const hitOf = id => svg.querySelector(`[data-control="${id}"]`);

function drawControl(id) {
  const c = C.get(id), key = K.get(id), v = visual(id);
  if (!v) return;
  if (key || c.type === "toggle") {
    const on = key ? M.isHeld(key.index) : M.values[id];
    v.querySelector(".up").style.display = on ? "none" : "";
    v.querySelector(".down").style.display = on ? "" : "none";
  } else if (c.type === "slider") {
    const value = M.values[id];
    v.querySelector(".moving").setAttribute("transform", `translate(${c.start[0] + value * (c.end[0] - c.start[0])} ${c.start[1] + value * (c.end[1] - c.start[1])})`);
  } else if (c.type === "rotary") {
    v.querySelector(".screw-slot").setAttribute("transform", `rotate(${c.angleRange[0] + M.values[id] * (c.angleRange[1] - c.angleRange[0])})`);
  } else {
    const x = c.boundaries[M.values[id]], y = c.rail[2];
    v.querySelector(".moving").setAttribute("transform", `translate(${x} ${y})`);
    v.querySelector(".bass-rail").setAttribute("d", `M${c.rail[0]} ${y} H${x}`);
    hitOf(id).setAttribute("transform", `translate(${x} ${y})`);
  }
}
const dirty = new Set();
let frame = 0;
M.subscribe(e => { dirty.add(e.id); if (!frame) frame = requestAnimationFrame(() => { for (const id of dirty) drawControl(id); dirty.clear(); frame = 0; }); });

// Parameter -> GUI model (values in the model are the GUI's own units: 0..1, split 0..49, registers bool).
function reflectInstrument(id) {
  const value = P.get(id).value;
  if (id === "mode") {
    const m = modeIndex();
    for (let i = 0; i < NUM_MODES; ++i) M.set("register" + i, i === m, "host");
  } else if (id === "split_key") M.set("split", Math.round(value * NUM_KEYS), "host");
  else if (GUI_OF[id]) M.set(GUI_OF[id], value, "host");
}

// GUI gesture -> parameter
function guiSet(id, guiValue) {
  const c = C.get(id);
  guiValue = Math.max(c.range[0], Math.min(c.range[1], guiValue));
  const norm = c.type === "split" ? Math.round(guiValue) / NUM_KEYS : guiValue;
  setParam(PARAM_OF[id], norm);
  showReadout(PARAM_OF[id]);
}
function pressRegister(i) {
  setParam("mode", i / (NUM_MODES - 1));
  showReadout("mode");
}

// Keys: each source (pointer, computer keyboard, host MIDI) holds a key independently; the plugin is told only
// when the GUI's own sources start or stop holding it.
const guiHolds = i => [...M.notes[i]].some(s => s !== "host");
function play(index, on, source) {
  if (index === null || index < 0 || index >= NUM_KEYS) return;
  const before = guiHolds(index);
  M.note(index, on, source);
  const after = guiHolds(index);
  if (before !== after) nativeNote(index, after);
}

const point = e => new DOMPoint(e.clientX, e.clientY).matrixTransform(svg.getScreenCTM().inverse());
const project = (p, c) => { const a = c.start, b = c.end, dx = b[0] - a[0], dy = b[1] - a[1]; return ((p.x - a[0]) * dx + (p.y - a[1]) * dy) / (dx * dx + dy * dy); };
function inside(x, y, poly) {
  let b = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const a = poly[i], z = poly[j];
    if ((a[1] > y) !== (z[1] > y) && x < (z[0] - a[0]) * (y - a[1]) / (z[1] - a[1]) + a[0]) b = !b;
  }
  return b;
}
const keyAt = p => { for (const k of L.keys.filter(k => k.black).concat(L.keys.filter(k => !k.black))) if (inside(p.x, p.y, k.polygon)) return k.index; return null; };
function nearestSplit(x) { let index = 0, d = Infinity; C.get("split").boundaries.forEach((v, i) => { if (Math.abs(x - v) < d) { d = Math.abs(x - v); index = i; } }); return index; }

const pointers = new Map();
svg.addEventListener("pointerdown", e => {
  const id = e.target.dataset.control;
  if (!id || e.button !== 0) return;
  e.preventDefault();
  svg.setPointerCapture(e.pointerId);
  const c = C.get(id), p = point(e), source = "pointer:" + e.pointerId;
  if (!c) { const index = K.get(id).index; pointers.set(e.pointerId, { type: "note", index, source }); play(index, true, source); return; }
  if (c.type === "toggle") { pressRegister(Number(id.replace("register", ""))); return; }
  beginGesture(PARAM_OF[id]);
  if (c.type === "slider") {
    const v = M.values[id], x = c.start[0] + v * (c.end[0] - c.start[0]), y = c.start[1] + v * (c.end[1] - c.start[1]);
    const grabbed = Math.abs(p.x - x) < c.spriteSize[0] / 2 + 4 && Math.abs(p.y - y) < c.spriteSize[1] / 2 + 4;
    const offset = grabbed ? v - project(p, c) : 0;
    pointers.set(e.pointerId, { type: "slider", c, offset });
    guiSet(id, project(p, c) + offset);
  }
  if (c.type === "rotary") pointers.set(e.pointerId, { type: "rotary", c, lastY: e.clientY });
  if (c.type === "split") { pointers.set(e.pointerId, { type: "split", c }); guiSet(id, nearestSplit(p.x)); }
});
svg.addEventListener("pointermove", e => {
  const d = pointers.get(e.pointerId);
  if (!d) {
    const id = e.target.dataset?.control;
    if (C.has(id)) showReadout(C.get(id).type === "toggle" ? "mode" : PARAM_OF[id]);
    return;
  }
  if (d.type === "slider") guiSet(d.c.id, project(point(e), d.c) + d.offset);
  if (d.type === "rotary") { guiSet(d.c.id, M.values[d.c.id] + (d.lastY - e.clientY) / (e.shiftKey ? 1400 : 140)); d.lastY = e.clientY; }
  if (d.type === "split") guiSet("split", nearestSplit(point(e).x));
  if (d.type === "note") {
    const next = keyAt(point(e));
    if (next !== d.index) { if (d.index !== null) play(d.index, false, d.source); d.index = next; if (next !== null) play(next, true, d.source); }
  }
});
function releasePointer(pointerId) {
  const d = pointers.get(pointerId);
  if (!d) return;
  if (d.type === "note" && d.index !== null) play(d.index, false, d.source);
  else if (d.type !== "note") endGesture();
  pointers.delete(pointerId);
}
svg.addEventListener("lostpointercapture", e => releasePointer(e.pointerId));
window.addEventListener("pointerup", e => releasePointer(e.pointerId));
window.addEventListener("pointercancel", e => releasePointer(e.pointerId));
svg.addEventListener("dblclick", e => {
  const c = C.get(e.target.dataset.control);
  if (!c || c.type === "toggle") return;
  const pid = PARAM_OF[c.id];
  beginGesture(pid); setParam(pid, P.get(pid)?.default ?? 0); endGesture(); showReadout(pid);
});
svg.addEventListener("wheel", e => {
  const c = C.get(e.target.dataset.control);
  if (!c || c.type === "toggle") return;
  e.preventDefault();
  const step = c.type === "split" ? 1 : e.shiftKey ? .001 : .01;
  beginGesture(PARAM_OF[c.id]); guiSet(c.id, M.values[c.id] + (e.deltaY < 0 ? step : -step)); endGesture();
}, { passive: false });
svg.addEventListener("pointerleave", () => { if (!pointers.size) showReadout(null); });

// Computer keyboard: A W S E D F T G Z H U J K O L P Ö play semitones from the second C of the keyboard.
const typing = ["a", "w", "s", "e", "d", "f", "t", "g", "z", "h", "u", "j", "k", "o", "l", "p", "ö"];
const typed = new Map();
window.addEventListener("keydown", e => {
  if (e.repeat || e.ctrlKey || e.metaKey || e.altKey) return;
  const n = typing.indexOf(e.key.toLowerCase());
  if (n < 0) return;
  e.preventDefault();
  typed.set(e.code, 12 + n);
  play(12 + n, true, "keyboard:" + e.code);
});
window.addEventListener("keyup", e => { if (typed.has(e.code)) { play(typed.get(e.code), false, "keyboard:" + e.code); typed.delete(e.code); } });
function releaseGuiKeys() { for (let i = 0; i < NUM_KEYS; ++i) for (const s of [...M.notes[i]]) if (s !== "host") play(i, false, s); pointers.clear(); typed.clear(); }
window.addEventListener("blur", releaseGuiKeys);

// ---------------------------------------------------------------------------------------------------------------
// Bar of extra features (Arturia-style strip below the instrument)

const barItems = new Map(); // id -> {el, kind}
const arc = (a0, a1, r) => {
  const p = a => [20 + r * Math.sin(a), 20 - r * Math.cos(a)];
  const [x0, y0] = p(a0), [x1, y1] = p(a1);
  return `M${x0.toFixed(2)} ${y0.toFixed(2)} A${r} ${r} 0 ${a1 - a0 > Math.PI ? 1 : 0} 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
};
const KNOB_MIN = -0.75 * Math.PI, KNOB_MAX = 0.75 * Math.PI;

function buildBar() {
  const host = document.getElementById("sections");
  for (const section of BAR) {
    const s = document.createElement("div");
    s.className = "section";
    s.innerHTML = `<div class="section-title">${section.title}</div>`;
    for (const item of section.items) {
      const el = document.createElement("div");
      el.className = "item kind-" + item.kind;
      el.dataset.param = item.id;
      let body = "";
      if (item.kind === "knob") body = `<svg class="knob" viewBox="0 0 40 40"><path class="track" d="${arc(KNOB_MIN, KNOB_MAX, 16)}"/><path class="value" d=""/><circle class="face" cx="20" cy="20" r="11.5"/><line class="pointer" x1="20" y1="20" x2="20" y2="10.5"/></svg>`;
      else if (item.kind === "stepper") body = `<div class="stepper"><span class="value"></span></div>`;
      else if (item.kind === "switch") body = `<div class="toggle"><div class="pill"></div></div>`;
      else body = `<div class="toggle"><span class="choice-text"></span></div>`;
      el.innerHTML = body + `<div class="item-label">${item.label}</div>`;
      s.append(el);
      barItems.set(item.id, { el, kind: item.kind });
      attachBarItem(el, item);
    }
    host.append(s);
  }
}

function attachBarItem(el, item) {
  const id = item.id;
  el.addEventListener("pointerenter", () => showReadout(id));
  el.addEventListener("pointerleave", () => { if (!drag) showReadout(null); });
  if (item.kind === "switch" || item.kind === "choice") {
    el.addEventListener("click", () => { beginGesture(id); setParam(id, (P.get(id)?.value ?? 0) > 0.5 ? 0 : 1); endGesture(); showReadout(id); });
    return;
  }
  el.addEventListener("pointerdown", e => {
    if (e.button !== 0) return;
    e.preventDefault();
    el.setPointerCapture(e.pointerId);
    drag = { id, el, lastY: e.clientY, acc: 0 };
    el.classList.add("active");
    beginGesture(id);
  });
  el.addEventListener("pointermove", e => {
    if (!drag || drag.el !== el) return;
    const p = P.get(id), steps = p?.steps ?? 0;
    const dy = drag.lastY - e.clientY;
    drag.lastY = e.clientY;
    if (steps > 1) {
      // Stepped controls: one step per 8 px (fine with shift: per 24 px).
      drag.acc += dy / (e.shiftKey ? 24 : 8);
      const n = Math.trunc(drag.acc);
      if (n) { drag.acc -= n; setParam(id, p.value + n / (steps - 1)); }
    } else setParam(id, (p?.value ?? 0) + dy / (e.shiftKey ? 1500 : 150));
    showReadout(id);
  });
  const end = () => { if (drag?.el === el) { drag = null; el.classList.remove("active"); endGesture(); } };
  el.addEventListener("pointerup", end);
  el.addEventListener("lostpointercapture", end);
  el.addEventListener("dblclick", () => { beginGesture(id); setParam(id, P.get(id)?.default ?? 0); endGesture(); showReadout(id); });
  el.addEventListener("wheel", e => {
    e.preventDefault();
    const p = P.get(id), steps = p?.steps ?? 0;
    const step = steps > 1 ? 1 / (steps - 1) : e.shiftKey ? .002 : .02;
    beginGesture(id); setParam(id, (p?.value ?? 0) + (e.deltaY < 0 ? step : -step)); endGesture(); showReadout(id);
  }, { passive: false });
}
let drag = null;

function reflectBar(id) {
  const item = barItems.get(id);
  if (!item) return;
  const v = P.get(id).value, el = item.el;
  if (item.kind === "knob") {
    const a = KNOB_MIN + v * (KNOB_MAX - KNOB_MIN);
    el.querySelector(".value").setAttribute("d", v > 0.002 ? arc(KNOB_MIN, a, 16) : "");
    el.querySelector(".pointer").setAttribute("transform", `rotate(${a * 180 / Math.PI} 20 20)`);
  } else if (item.kind === "stepper") el.querySelector(".value").textContent = paramText(id);
  else if (item.kind === "switch") el.classList.toggle("on", v > 0.5);
  else el.querySelector(".choice-text").textContent = paramText(id);
}

function reflect(id) {
  if (!P.has(id)) return;
  reflectInstrument(id);
  reflectBar(id);
  if (readoutId === id || (readoutId === null && id === "mode")) showReadout(readoutId);
}

// ---------------------------------------------------------------------------------------------------------------
// Start-up and host events

buildBar();

function applyHostParams(list) {
  for (const p of list) {
    const known = P.get(p.id);
    P.set(p.id, { name: p.name ?? known?.name ?? p.id, value: p.value, default: p.default ?? known?.default ?? 0, text: p.text, steps: p.steps ?? known?.steps ?? 0 });
    reflect(p.id);
  }
}

function previewParams() {
  // No plugin behind the page: the GUI layout's own starting positions, sensible extras.
  const list = [];
  for (const [g, pid] of Object.entries(PARAM_OF)) {
    const c = C.get(g);
    list.push({ id: pid, name: c.label, value: c.type === "split" ? c.default / NUM_KEYS : c.default, default: c.type === "split" ? c.default / NUM_KEYS : c.default, steps: c.type === "split" ? NUM_KEYS + 1 : 0 });
  }
  list.push({ id: "mode", name: "Mode", value: 0, default: 0, steps: NUM_MODES });
  const extra = { master_volume: [.91, 0], octave: [.5, 5], stereo: [0, 2], noise: [.5, 0], hum: [.5, 0], mains: [0, 2], drift: [.5, 0], tolerance: [0, 0], unit: [0, 999], gate: [0, 2], gate_threshold: [.5, 0], gate_range: [.33, 0], gate_release: [.5, 0] };
  for (const [id, [v, steps]] of Object.entries(extra)) list.push({ id, value: v, default: v, steps });
  return list;
}

if (native) {
  window.__JUCE__.backend.addEventListener("loganParams", e => applyHostParams(e.params));
  window.__JUCE__.backend.addEventListener("loganKeys", e => {
    const held = new Set(e.held);
    for (let i = 0; i < NUM_KEYS; ++i) if (M.notes[i].has("host") !== held.has(i)) M.note(i, held.has(i), "host");
  });
  const hello = await nativeHello();
  applyHostParams(hello.params);
} else applyHostParams(previewParams());

for (const id of [...C.keys(), ...K.keys()]) drawControl(id);
