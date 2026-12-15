// @ts-check
// Timing-Empfehlung (ohne DOM): Halte- und Combo-Zeiten aus Messungen, Messung je Taste, Tastenaufnahme.

import { isValidIndex, keyTapTerm, keyToNumericActions } from "./keycodes.js";
import { NUM_COLS, NUM_ROWS } from "./side-profiles.js";
import { isPhysicalKey, SETTINGS_RANGES, SIDE_PROFILES } from "./config-limits.js";
import { MATRIX_BOUNCE_MS } from "./device-lines.js";
import { clampSetting } from "./key-model.js";

// Tapping-Term-Assistent: wertet MATRIX:-Ereignisse { r, c, pressed, t } einer Hälfte aus (Scan-Zeit t in ms, 32 Bit).
// Gültig ist nur ein vollständiges Paar Druck + Loslassen derselben Taste; ein Loslassen ohne Druck und ein Druck,
// auf den ohne Loslassen ein zweiter Druck folgt, zählen als unvollständig (incomplete) und fließen nirgends ein.
// Ein Druck ohne Loslassen am Ende der Aufnahme zählt ebenfalls als unvollständig. Überlappungen, Wiederholungen und
// Anschlagabstände brauchen je TIMING_MIN_PAIRS Werte, sonst fehlt die Einstellung.
export const TIMING_MIN_HOLDS = 20;

const TIMING_MARGIN_MS = 30;

const TIMING_MIN_PAIRS = 10;          // Mindestzahl je Messgröße außer den Haltezeiten (sonst fehlt der Wert)

const TIMING_MAX_ROLL_MS = 300;       // eine länger gehaltene Taste (Shift) ist keine Überlappung beim Tippen

const TIMING_MAX_HOLD_MS = 500;    // längere Haltezeiten (Shift, Daumentasten, Pause) sind kein Tipp und werden verworfen

const TIMING_MAX_REPEAT_MS = 300;  // größere Abstände derselben Taste sind keine Doppelanschläge

// Perzentil mit linearer Interpolation; p in 0..1, leere Liste ergibt null
function percentile(values, p) {
  if (!Array.isArray(values) || values.length === 0) return null;
  const sorted = values.slice().sort((a, b) => a - b);
  const pos = Math.min(1, Math.max(0, p)) * (sorted.length - 1);
  const lo = Math.floor(pos);
  const hi = Math.ceil(pos);
  return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - lo);
}

// Paart Druck und Loslassen und sammelt die Messgrößen; holdIds[i] ist die Taste ("r_c") der Haltezeit holds[i]
function collectTimingMeasurements(samples) {
  const holds = [];
  const holdIds = [];
  const rolls = [];
  const presses = [];
  const sameKeyGaps = [];
  let incomplete = 0;
  const open = new Map();
  const lastRelease = new Map();
  const lastHold = new Map();   // id -> { press, index } der zuletzt gezählten Haltezeit, für das Zusammenfassen von Prellen
  let prevT = null;
  let base = 0;
  let lastPress = null;
  for (const e of Array.isArray(samples) ? samples : []) {
    if (!e || !isValidIndex(e.r, NUM_ROWS) || !isValidIndex(e.c, NUM_COLS) || !Number.isInteger(e.t) || e.t < 0 || e.t > 0xFFFFFFFF) {
      incomplete++;
      continue;
    }
    // Zeit aufrollen (Überlauf von millis() nach 2^32 ms); ein Rücksprung (Neustart) trennt die Aufnahme
    if (prevT !== null) {
      const step = (e.t - prevT) >>> 0;
      if (step > 0x80000000) { incomplete += open.size; open.clear(); lastRelease.clear(); lastHold.clear(); lastPress = null; base = 0; prevT = null; }
      else base += step;
    }
    if (prevT === null) base = e.t;
    prevT = e.t;
    const t = base;
    const id = `${e.r}_${e.c}`;
    if (e.pressed === true || e.pressed === 1) {
      // Prellen: ein Druck höchstens MATRIX_BOUNCE_MS nach dem Loslassen setzt dieselbe Haltezeit fort
      const held = lastHold.get(id);
      if (held && lastRelease.get(id) !== undefined && t - lastRelease.get(id) <= MATRIX_BOUNCE_MS && holds.length === held.index + 1) {
        holds.pop();
        holdIds.pop();
        open.set(id, held.press);
        lastHold.delete(id);
        lastRelease.delete(id);
        continue;
      }
      if (open.has(id)) { incomplete++; open.delete(id); }
      if (lastPress !== null) presses.push(t - lastPress.t);
      for (const [oid, ot] of open) if (oid !== id && t - ot <= TIMING_MAX_ROLL_MS) rolls.push(t - ot);
      if (lastRelease.has(id) && t - lastRelease.get(id) <= TIMING_MAX_REPEAT_MS) sameKeyGaps.push(t - lastRelease.get(id));
      open.set(id, t);
      lastPress = { t };
    } else if (e.pressed === false || e.pressed === 0) {
      if (!open.has(id)) { incomplete++; continue; }
      const hold = t - open.get(id);
      open.delete(id);
      lastRelease.set(id, t);
      if (hold >= 0 && hold <= TIMING_MAX_HOLD_MS) { lastHold.set(id, { press: t - hold, index: holds.length }); holds.push(hold); holdIds.push(id); } else incomplete++;
    } else {
      incomplete++;
    }
  }
  incomplete += open.size;
  return { holds, holdIds, rolls, presses, sameKeyGaps, incomplete };
}

export function computeTimingRecommendations(samples) {
  const { holds, rolls, presses, sameKeyGaps, incomplete } = collectTimingMeasurements(samples);
  const stats = {
    holds: holds.length, rolls: rolls.length, incomplete,
    holdP95: percentile(holds, 0.95),
    rollP5: rolls.length >= TIMING_MIN_PAIRS ? percentile(rolls, 0.05) : null,
    sameKeyP5: sameKeyGaps.length >= TIMING_MIN_PAIRS ? percentile(sameKeyGaps, 0.05) : null,
    pressGapP10: presses.length >= TIMING_MIN_PAIRS ? percentile(presses, 0.1) : null
  };
  if (holds.length < TIMING_MIN_HOLDS) return { enough: false, stats, settings: {} };
  const settings = { tappingTermMs: clampSetting("tappingTermMs", Math.round(stats.holdP95 + TIMING_MARGIN_MS)) };
  if (stats.rollP5 !== null) settings.comboTimeoutMs = clampSetting("comboTimeoutMs", Math.round(stats.rollP5 / 2));
  if (stats.sameKeyP5 !== null) settings.quickTapMs = clampSetting("quickTapMs", Math.round(stats.sameKeyP5));
  if (stats.pressGapP10 !== null) settings.requirePriorIdleMs = clampSetting("requirePriorIdleMs", Math.round(stats.pressGapP10));
  return { enough: true, stats, settings };
}

// Combo-Stagger-Assistent: misst die Spanne eines Akkords und schlägt comboTimeoutMs vor.
// Eingabe sind die Druck-Zeitstempel (ms). Drücke mit höchstens COMBO_STAGGER_GROUP_GAP_MS Abstand zum vorigen Druck
// gehören zum selben Akkordversuch; der Abstand zweier Gruppen (Pause) zählt nicht. Die Firmware verlangt, dass alle
// Tasten einer Combo paarweise im Fenster liegen: je Gruppe mit mindestens zwei Drücken zählt die Spanne vom ersten
// bis zum letzten Druck. Eine Gruppe mit längerer Spanne als das Maximum von comboTimeoutMs ist eine Tipp-Rolle, kein
// Akkord, und zählt nicht. Vorschlag = p95 dieser Spannen, geklemmt auf SETTINGS_RANGES.comboTimeoutMs.
const COMBO_STAGGER_GROUP_GAP_MS = 120;

export const COMBO_STAGGER_MIN_CHORDS = 10;

export function computeComboStaggerSuggestion(timestamps) {
  const times = (Array.isArray(timestamps) ? timestamps : []).filter(t => Number.isFinite(t)).sort((a, b) => a - b);
  const spans = [];
  let first = null;
  let chordSize = 0;
  for (let i = 1; i <= times.length; i++) {
    const prev = times[i - 1];
    if (first === null) { first = prev; chordSize = 0; }
    chordSize++;
    if (i === times.length || times[i] - prev > COMBO_STAGGER_GROUP_GAP_MS) {
      // Zwei Drücke im selben Scan haben Spanne 0 und sind ein Akkord; ein einzelner Druck ist keiner
      if (chordSize >= 2 && prev - first <= SETTINGS_RANGES.comboTimeoutMs[1]) spans.push(prev - first);
      first = null;
    }
  }
  const p95 = percentile(spans, 0.95);
  const enough = spans.length >= COMBO_STAGGER_MIN_CHORDS;
  return {
    enough, chords: spans.length, p95,
    comboTimeoutMs: enough ? clampSetting("comboTimeoutMs", Math.round(p95)) : null
  };
}

// Eigener Tapping-Term je Mod-Tap- und Layer-Tap-Taste: p95 der Haltezeiten der Taste + TIMING_MARGIN_MS (geklemmt).
// Aufgenommen wird die physische Taste ohne Ebene; der Vorschlag gilt für jede Ebene, in der die Taste eine Halte-
// oder Doppel-Tipp-Aktion hat. Nur Tasten mit mindestens TIMING_MIN_KEY_HOLDS Tipps und einem Unterschied von
// mindestens TIMING_PER_KEY_DIFF_MS zum tappingTermMs der Hälfte; ohne Änderung gegenüber den vorhandenen Werten entfällt der Eintrag.
const TIMING_MIN_KEY_HOLDS = 10;

const TIMING_PER_KEY_DIFF_MS = 25;

/** @param {any} samples @param {import("../types/config").Config | null | undefined} config @param {any} profile */
export function computePerKeyTimingSuggestions(samples, config, profile) {
  const layers = config && Array.isArray(config.layers) ? config.layers : [];
  const global = clampSetting("tappingTermMs", config && config.settings && config.settings.tappingTermMs !== undefined ? config.settings.tappingTermMs : 200);
  const byKey = new Map();
  const { holds, holdIds } = collectTimingMeasurements(samples);
  holds.forEach((h, i) => {
    if (!byKey.has(holdIds[i])) byKey.set(holdIds[i], []);
    byKey.get(holdIds[i]).push(h);
  });
  const result = [];
  for (const [id, values] of byKey) {
    if (values.length < TIMING_MIN_KEY_HOLDS) continue;
    const [r, c] = id.split("_").map(Number);
    if (profile && !isPhysicalKey(r, c, profile)) continue;
    const recommended = clampSetting("tappingTermMs", Math.round(percentile(values, 0.95) + TIMING_MARGIN_MS));
    if (Math.abs(recommended - global) < TIMING_PER_KEY_DIFF_MS) continue;
    const cells = [];
    layers.forEach((layer, l) => {
      const cell = layer && layer[r] && layer[r][c];
      if (cell && typeof cell === "object" && (keyToNumericActions(cell).holdCode || keyToNumericActions(cell).dtapCode) && keyTapTerm(cell) !== recommended) cells.push(l);
    });
    if (cells.length === 0) continue;
    result.push({ r, c, holds: values.length, p95: percentile(values, 0.95), current: global, recommended, layers: cells });
  }
  return result.sort((a, b) => a.r - b.r || a.c - b.c);
}

// Trägt die Vorschläge als tapTerm in die Tasten ein; Rückgabe: die geänderten Zellen { l, r, c, old } für das Rückgängigmachen
/** @param {import("../types/config").Config} config @param {any} suggestions */
export function applyPerKeyTimingSuggestions(config, suggestions) {
  const changed = [];
  for (const sug of Array.isArray(suggestions) ? suggestions : []) {
    for (const l of sug.layers || []) {
      const cell = config.layers[l] && config.layers[l][sug.r] && config.layers[l][sug.r][sug.c];
      if (!cell || typeof cell !== "object") continue;
      changed.push({ l, r: sug.r, c: sug.c, old: Number.isInteger(cell.tapTerm) ? cell.tapTerm : undefined });
      cell.tapTerm = sug.recommended;
    }
  }
  return changed;
}

/** @param {import("../types/config").Config} config @param {{ l: number, r: number, c: number, old: number | undefined }[]} changed */
export function revertPerKeyTimingSuggestions(config, changed) {
  for (const ch of changed) {
    const cell = config.layers[ch.l] && config.layers[ch.l][ch.r] && config.layers[ch.l][ch.r][ch.c];
    if (!cell) continue;
    if (ch.old === undefined) delete cell.tapTerm; else cell.tapTerm = ch.old;
  }
}

// Tastenaufnahme: ein Druck auf der Tastatur füllt den nächsten freien Platz eines Editors (Combo, Leader).
// Zustandsautomat ohne DOM. Dieselbe Taste meldet MATRIX:, KEY_PRESS und SPLIT_KEY; eine gehaltene Taste zählt darum
// nur einmal, bis ihr Loslassen kommt. Ein Druck der anderen Hälfte ändert nichts.
// Ein verlorenes Loslassen (Verbindungsabbruch) sperrt die Taste höchstens KEY_CAPTURE_HELD_MS.
const KEY_CAPTURE_HELD_MS = 1000;

export function createKeyCapture() {
  return { active: false, side: null, max: 0, allowRepeat: false, resolve: null, slots: [], held: new Map() };
}

// side: bearbeitete Hälfte; max: Zahl der Plätze; allowRepeat: dieselbe Taste darf nach dem Loslassen nochmal
// (Leader-Folge); resolve(r, c): Wert für den Platz oder null, wenn die Taste hier nicht verwendbar ist
export function keyCaptureStart(cap, { side, max, allowRepeat = false, resolve }) {
  cap.active = true;
  cap.side = side;
  cap.max = max;
  cap.allowRepeat = allowRepeat;
  cap.resolve = resolve;
  cap.slots = [];
  cap.held = new Map();
  return cap;
}

export function keyCaptureStop(cap) {
  cap.active = false;
  cap.held = new Map();
  return cap;
}

// evt: { side, r, c, pressed, at }; at (ms) ist optional. Rückgabe { accepted, reason, index, value }; reason nennt den Grund einer Ablehnung.
export function keyCaptureFeed(cap, evt) {
  if (!cap.active) return { accepted: false, reason: "inactive" };
  if (evt.side !== cap.side) return { accepted: false, reason: "wrong-side" };
  if (!isValidIndex(evt.r, NUM_ROWS) || !isValidIndex(evt.c, NUM_COLS)) return { accepted: false, reason: "invalid" };
  const id = `${evt.r},${evt.c}`;
  if (!evt.pressed) {
    cap.held.delete(id);
    return { accepted: false, reason: "release" };
  }
  const now = Number.isFinite(evt.at) ? evt.at : Date.now();
  if (cap.held.has(id) && now - cap.held.get(id) < KEY_CAPTURE_HELD_MS) return { accepted: false, reason: "held" };
  cap.held.set(id, now);
  if (!isPhysicalKey(evt.r, evt.c, SIDE_PROFILES[cap.side])) return { accepted: false, reason: "not-physical" };
  if (cap.slots.length >= cap.max) return { accepted: false, reason: "full" };
  if (!cap.allowRepeat && cap.slots.some(slot => slot.id === id)) return { accepted: false, reason: "duplicate" };
  const value = cap.resolve ? cap.resolve(evt.r, evt.c) : id;
  if (value === null || value === undefined) return { accepted: false, reason: "unusable" };
  cap.slots.push({ id, value });
  return { accepted: true, index: cap.slots.length - 1, value };
}
