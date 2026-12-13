// Tipp-Statistik (ohne DOM): Zähler, Verlauf, Finger-Last, WPM, Heatmap-Stufen, CSV-Export und Vorschläge aus den Messwerten.

import { actionCodeToNumeric, isValidIndex } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { comboKeys, isValidComboKey } from "./combo-model.js";
import { isPhysicalKey } from "./config-limits.js";
import { isModifierKeyCode, isStandardKeyOrModifier } from "./key-model.js";
import { lintCellAt } from "./layout-lint.js";

// Tipp-Statistik für Heatmap & WPM (DOM-frei, Zählung nur physischer Tasten der Hälfte aus profile)
const WPM_WINDOW_MS = 60000;

export const CHARS_PER_WORD = 5;

const LIVE_WPM_WINDOW_MS = 10000;

const LIVE_WPM_MIN_SPAN_MS = 2000;

export const HEAT_LEVELS = 5;

// Verlauf je Tag (typingHistory): Fenster aktiven Tippens, Mindestanschläge je Fenster, Tage, Grenze der WPM
const HISTORY_WINDOW_MS = 10000;

const HISTORY_WINDOW_MIN_KEYS = 10;

const HISTORY_MAX_DAYS = 60;

const HISTORY_MAX_WPM = 500;

// Finger der Hände von außen nach innen, danach der Daumen (Reihenfolge der Anzeige)
const FINGER_IDS = ["pinky", "ring", "middle", "index", "thumb"];

export const FINGER_LABELS = { pinky: "Kleiner Finger", ring: "Ringfinger", middle: "Mittelfinger", index: "Zeigefinger", thumb: "Daumen" };

const SAME_FINGER_TOP = 5;

// Größter Abstand zweier Anschläge, der noch eine Folge ergibt; nach einer längeren Pause beginnt eine neue
const SAME_FINGER_MAX_GAP_MS = 1000;

// Ein Backspace korrigiert die Taste davor nur innerhalb dieses Fensters
const CORRECTION_WINDOW_MS = 1500;

// Eine Taste braucht so viele Anschläge, bevor ihr Korrekturanteil zählt (1 von 1 wäre sonst 100 %)
const CORRECTION_MIN_PRESSES = 5;

const CORRECTION_TOP = 5;

// Finger der Taste: Daumenzeile (Zeile 5) und Spalte 6 sind der Daumen, sonst gilt profile.fingerCols
function fingerOfKey(r, c, profile) {
  if (!profile || !isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS) || !isPhysicalKey(r, c, profile)) return null;
  if (r >= NUM_ROWS - 1 || c >= NUM_COLS - 1) return "thumb";
  const finger = Array.isArray(profile.fingerCols) ? profile.fingerCols[c] : null;
  return FINGER_IDS.includes(finger) ? finger : null;
}

// Eine Folge zählt nur für zwei verschiedene Tasten desselben Fingers; der Daumen ist ausgenommen
// (Space und Backspace nacheinander sind normal). Die Folge ist ungerichtet: "a|b" mit a < b.
function sameFingerPairKey(idA, idB, profile) {
  const parse = id => {
    const m = /^(\d+)_(\d+)$/.exec(id);
    return m ? [Number(m[1]), Number(m[2])] : null;
  };
  const a = parse(idA), b = parse(idB);
  if (!a || !b || idA === idB) return null;
  const finger = fingerOfKey(a[0], a[1], profile);
  if (!finger || finger === "thumb" || finger !== fingerOfKey(b[0], b[1], profile)) return null;
  const order = (a[0] - b[0]) || (a[1] - b[1]);
  return order < 0 ? `${idA}|${idB}` : `${idB}|${idA}`;
}

// Folgen aus gespeicherten Daten: nur gültige, ungerichtete Paare verschiedener Tasten eines Fingers
function sanitizeSameFinger(stored, profile) {
  const pairs = {};
  let total = 0;
  const src = stored && typeof stored === "object" && !Array.isArray(stored)
    && Object.prototype.hasOwnProperty.call(stored, "sameFinger") ? stored.sameFinger : null;
  const raw = src && typeof src === "object" && !Array.isArray(src)
    && src.pairs && typeof src.pairs === "object" && !Array.isArray(src.pairs) ? src.pairs : null;
  if (raw) {
    for (const [key, n] of Object.entries(raw)) {
      const m = /^(\d+_\d+)\|(\d+_\d+)$/.exec(key);
      if (!m || !Number.isSafeInteger(n) || n <= 0 || sameFingerPairKey(m[1], m[2], profile) !== key) continue;
      pairs[key] = n;
      total += n;
    }
  }
  return { pairs, total };
}

// Ungerichtetes Paar zweier verschiedener Tasten, kleinere Position zuerst ("r_c|r_c"); null bei gleicher Taste
function bigramPairKey(idA, idB) {
  if (idA === idB) return null;
  const pos = id => id.split("_").map(Number);
  const [a, b] = pos(idA), [c, d] = pos(idB);
  return ((a - c) || (b - d)) < 0 ? `${idA}|${idB}` : `${idB}|${idA}`;
}

// Bigramme aus gespeicherten Daten: nur gültige, geordnete Paare physischer Tasten
function sanitizeBigrams(stored, profile) {
  const pairs = {};
  const src = stored && typeof stored === "object" && !Array.isArray(stored)
    && Object.prototype.hasOwnProperty.call(stored, "bigrams") ? stored.bigrams : null;
  if (src && typeof src === "object" && !Array.isArray(src)) {
    for (const [key, n] of Object.entries(src)) {
      const m = /^(\d+_\d+)\|(\d+_\d+)$/.exec(key);
      if (!m || !Number.isSafeInteger(n) || n <= 0 || bigramPairKey(m[1], m[2]) !== key) continue;
      const ok = id => { const [r, c] = id.split("_").map(Number); return isValidIndex(r, NUM_ROWS) && isValidIndex(c, NUM_COLS) && isPhysicalKey(r, c, profile); };
      if (ok(m[1]) && ok(m[2])) pairs[key] = n;
    }
  }
  return pairs;
}

// Zähler je Taste aus gespeicherten Daten, nur physische Tasten der Hälfte
function sanitizeKeyCounts(counts, profile) {
  const out = {};
  let total = 0;
  if (counts && typeof counts === "object" && !Array.isArray(counts)) {
    for (const [id, n] of Object.entries(counts)) {
      const m = /^(\d+)_(\d+)$/.exec(id);
      if (!m || !Number.isSafeInteger(n) || n <= 0) continue;
      const r = Number(m[1]), c = Number(m[2]);
      if (!isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS) || !isPhysicalKey(r, c, profile)) continue;
      out[`${r}_${c}`] = n;
      total += n;
    }
  }
  return { counts: out, total };
}

// Kalendertag (lokale Zeit) eines Zeitstempels als "JJJJ-MM-TT"; null bei ungültiger Zeit
function historyDayKey(ms) {
  const d = new Date(ms);
  if (!Number.isFinite(d.getTime())) return null;
  const p = n => String(n).padStart(2, "0");
  return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())}`;
}

// Gültiger Kalendertag: echtes Datum, höchstens ein Tag nach heute (Zeitzonen, falsche Uhr)
function validHistoryDay(day, nowMs) {
  const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(day);
  if (!m) return false;
  const d = new Date(Number(m[1]), Number(m[2]) - 1, Number(m[3]));
  return historyDayKey(d.getTime()) === day && d.getTime() <= nowMs + 2 * 86400000;
}

// Gespeicherten Verlauf prüfen: je Tag { keys, backspaces, wpm: { "<WPM>": Fenster } }. Ein ungültiger Wert
// gibt einen leeren Verlauf (kein Fehler); gültige Tage bleiben, höchstens die letzten HISTORY_MAX_DAYS.
function sanitizeTypingHistory(stored, nowMs = Date.now()) {
  const out = {};
  const src = stored && typeof stored === "object" && !Array.isArray(stored)
    && Object.prototype.hasOwnProperty.call(stored, "history") ? stored.history : null;
  if (!src || typeof src !== "object" || Array.isArray(src)) return out;
  const count = n => Number.isSafeInteger(n) && n >= 0;
  for (const [day, e] of Object.entries(src)) {
    if (!validHistoryDay(day, nowMs) || !e || typeof e !== "object" || Array.isArray(e)) continue;
    if (!count(e.keys) || !count(e.backspaces)) continue;
    const wpm = {};
    if (e.wpm && typeof e.wpm === "object" && !Array.isArray(e.wpm)) {
      for (const [w, n] of Object.entries(e.wpm)) {
        if (/^(0|[1-9]\d*)$/.test(w) && Number(w) <= HISTORY_MAX_WPM && Number.isSafeInteger(n) && n > 0) wpm[w] = n;
      }
    }
    out[day] = { keys: e.keys, backspaces: e.backspaces, wpm };
  }
  trimTypingHistory(out);
  return out;
}

// Behält nur die letzten HISTORY_MAX_DAYS Tage (die Schlüssel sortieren als Text wie als Datum)
function trimTypingHistory(history) {
  const days = Object.keys(history).sort();
  for (const day of days.slice(0, Math.max(0, days.length - HISTORY_MAX_DAYS))) delete history[day];
}

// Tageseintrag des Verlaufs (wird angelegt); null, wenn der Tag älter ist als die behaltenen HISTORY_MAX_DAYS Tage
function historyEntryFor(stats, day) {
  if (!stats.history[day]) {
    stats.history[day] = { keys: 0, backspaces: 0, wpm: {} };
    trimTypingHistory(stats.history);
  }
  return stats.history[day] || null;
}

// Median aus einem WPM-Histogramm { "<WPM>": Anzahl }; null ohne Fenster
function medianFromHistogram(hist) {
  const entries = Object.entries(hist || {}).map(([w, n]) => [Number(w), n]).sort((a, b) => a[0] - b[0]);
  const total = entries.reduce((sum, e) => sum + e[1], 0);
  if (!total) return null;
  const at = k => { // k-ter Wert (ab 0) der sortierten Fenster
    let seen = 0;
    for (const [w, n] of entries) { seen += n; if (k < seen) return w; }
    return entries[entries.length - 1][0];
  };
  return total % 2 ? at((total - 1) / 2) : Math.round((at(total / 2 - 1) + at(total / 2)) / 2);
}

// Schließt das offene 10-s-Fenster: ab HISTORY_WINDOW_MIN_KEYS Anschlägen zählt es als aktives Fenster
// seines Starttags mit seiner WPM (5 Anschläge = 1 Wort)
function closeHistoryWindow(stats) {
  const n = stats.windowCount;
  const day = historyDayKey(stats.windowStartMs);
  stats.windowCount = 0;
  if (n < HISTORY_WINDOW_MIN_KEYS || !day) return false;
  const entry = historyEntryFor(stats, day);
  if (!entry) return false;
  const wpm = String(Math.min(HISTORY_MAX_WPM, Math.round(n / CHARS_PER_WORD / (HISTORY_WINDOW_MS / 60000))));
  entry.wpm[wpm] = (entry.wpm[wpm] || 0) + 1;
  return true;
}

// Schließt ein abgelaufenes offenes Fenster ohne neuen Anschlag (Pause, Speichern); true, wenn der Verlauf wuchs
export function flushHistoryWindow(stats, nowMs) {
  if (!stats.windowCount || !(nowMs - stats.windowStartMs >= HISTORY_WINDOW_MS)) return false;
  return closeHistoryWindow(stats);
}

// Verlauf einer Hälfte, ältester Tag zuerst: [{ day, keys, backspaces, medianWpm }] (medianWpm null ohne Fenster)
export function typingHistoryDays(stats) {
  const history = stats && stats.history && typeof stats.history === "object" ? stats.history : {};
  return Object.keys(history).sort().map(day => ({
    day, keys: history[day].keys, backspaces: history[day].backspaces, medianWpm: medianFromHistogram(history[day].wpm)
  }));
}

// stored: { "r_c": n, layers: { "<ebene>": { "r_c": n } }, sameFinger: { pairs: { "r_c|r_c": n } } }. Die
// Gesamtzähler bleiben oben, so liest eine ältere App-Version sie weiter (sie verwirft die Schlüssel "layers"
// und "sameFinger"); die alte Form hat nur "r_c"-Schlüssel, dann sind die Folgen leer.
export function createTypingStats(stored, profile, nowMs = Date.now()) {
  const base = sanitizeKeyCounts(stored, profile);
  const same = sanitizeSameFinger(stored, profile);
  const hasCorrections = stored && typeof stored === "object" && !Array.isArray(stored)
    && Object.prototype.hasOwnProperty.call(stored, "corrections");
  const corrections = sanitizeKeyCounts(hasCorrections ? stored.corrections : null, profile);
  const stats = {
    counts: base.counts, total: base.total, layerCounts: [], recent: [], profile,
    sameFingerPairs: same.pairs, sameFingerTotal: same.total, lastKeyId: null, lastKeyMs: 0,
    corrections: corrections.counts, lastTypedId: null, lastTypedMs: 0,
    bigrams: sanitizeBigrams(stored, profile), lastBigramId: null, lastBigramMs: 0,
    history: sanitizeTypingHistory(stored, nowMs), windowStartMs: 0, windowCount: 0
  };
  for (let l = 0; l < NUM_LAYERS; l++) stats.layerCounts.push({});
  const layers = stored && typeof stored === "object" && !Array.isArray(stored)
    && Object.prototype.hasOwnProperty.call(stored, "layers") ? stored.layers : null;
  if (layers && typeof layers === "object" && !Array.isArray(layers)) {
    for (const [key, counts] of Object.entries(layers)) {
      if (!/^\d+$/.test(key) || !isValidIndex(Number(key), NUM_LAYERS)) continue;
      stats.layerCounts[Number(key)] = sanitizeKeyCounts(counts, profile).counts;
    }
  }
  return stats;
}

// Speicherform für localStorage (createTypingStats liest sie wieder)
export function serializeTypingStats(stats) {
  const layers = {};
  stats.layerCounts.forEach((counts, l) => {
    if (Object.keys(counts).length) layers[l] = counts;
  });
  const out = { ...stats.counts, layers };
  if (stats.sameFingerTotal > 0) out.sameFinger = { pairs: { ...stats.sameFingerPairs } };
  if (Object.keys(stats.corrections).length) out.corrections = { ...stats.corrections };
  if (Object.keys(stats.bigrams).length) out.bigrams = { ...stats.bigrams };
  if (stats.history && Object.keys(stats.history).length) out.history = JSON.parse(JSON.stringify(stats.history));
  return out;
}

// layer: Ebene beim Drücken (KEY_PRESS / SPLIT_KEY); ohne gültige Ebene zählt die Taste nur gesamt
// role (keyPressRole): "backspace" zählt als Korrektur der Taste davor (gleiche Hälfte, höchstens
// CORRECTION_WINDOW_MS früher); danach gibt es keine Taste davor mehr, ein gehaltener Backspace korrigiert einmal.
// "silent" (Modifier, Ebenen-Taste, keine Belegung) ändert die Taste davor nicht; sonst gilt die Taste als getippt.
export function recordKeyPress(stats, r, c, nowMs, layer, role = "typed") {
  if (!isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS) || !isPhysicalKey(r, c, stats.profile)) return false;
  const id = `${r}_${c}`;
  stats.counts[id] = (stats.counts[id] || 0) + 1;
  stats.total++;
  const withinGap = !(nowMs - stats.lastKeyMs > SAME_FINGER_MAX_GAP_MS); // ohne Zeitstempel zählt die Folge
  const pairKey = stats.lastKeyId && withinGap ? sameFingerPairKey(stats.lastKeyId, id, stats.profile) : null;
  if (pairKey) {
    stats.sameFingerPairs[pairKey] = (stats.sameFingerPairs[pairKey] || 0) + 1;
    stats.sameFingerTotal++;
  }
  // Bigramm: zwei getippte Tasten der Hälfte nacheinander auf Ebene 0 (jede Folge, auch über Finger hinweg).
  // Modifier, Ebenen-Tasten, Backspace und Tasten anderer Ebenen bilden kein Bigramm und beenden die Folge.
  const onBase = role === "typed" && (!isValidIndex(layer, NUM_LAYERS) || layer === 0);
  const bigramKey = onBase && stats.lastBigramId && !(nowMs - stats.lastBigramMs > SAME_FINGER_MAX_GAP_MS)
    ? bigramPairKey(stats.lastBigramId, id) : null;
  if (bigramKey) stats.bigrams[bigramKey] = (stats.bigrams[bigramKey] || 0) + 1;
  if (role !== "silent") { stats.lastBigramId = onBase ? id : null; stats.lastBigramMs = nowMs; }
  stats.lastKeyId = id;
  stats.lastKeyMs = nowMs;
  if (role === "backspace") {
    if (stats.lastTypedId && !(nowMs - stats.lastTypedMs > CORRECTION_WINDOW_MS)) {
      stats.corrections[stats.lastTypedId] = (stats.corrections[stats.lastTypedId] || 0) + 1;
    }
    stats.lastTypedId = null;
  } else if (role !== "silent") {
    stats.lastTypedId = id;
    stats.lastTypedMs = nowMs;
  }
  if (isValidIndex(layer, NUM_LAYERS)) {
    const layerCounts = stats.layerCounts[layer];
    layerCounts[id] = (layerCounts[id] || 0) + 1;
  }
  // Verlauf je Tag: Anschläge und Backspace sofort, WPM über 10-s-Fenster
  // (ohne Zeitstempel, nowMs <= 0, gibt es keinen Tag)
  const day = nowMs > 0 ? historyDayKey(nowMs) : null;
  if (day) {
    const entry = historyEntryFor(stats, day);
    if (entry) {
      entry.keys++;
      if (role === "backspace") entry.backspaces++;
    }
    if (stats.windowCount && (nowMs < stats.windowStartMs || nowMs - stats.windowStartMs >= HISTORY_WINDOW_MS)) closeHistoryWindow(stats);
    if (!stats.windowCount) stats.windowStartMs = nowMs;
    stats.windowCount++;
  }
  stats.recent.push(nowMs);
  pruneRecentPresses(stats, nowMs);
  return true;
}

// Anschläge und Anteil je Finger der Hälfte (Reihenfolge FINGER_IDS); der Anteil bezieht sich auf die Hälfte
export function fingerLoad(stats) {
  const counts = Object.fromEntries(FINGER_IDS.map(f => [f, 0]));
  for (const [id, n] of Object.entries(stats.counts)) {
    const [r, c] = id.split("_").map(Number);
    const finger = fingerOfKey(r, c, stats.profile);
    if (finger) counts[finger] += n;
  }
  return FINGER_IDS.map(finger => ({
    finger, count: counts[finger], share: stats.total ? counts[finger] / stats.total : 0
  }));
}

// Anteil jeder Hälfte an allen Anschlägen; entries: [{ side, stats }]
export function halfLoad(entries) {
  const sum = entries.reduce((acc, e) => acc + e.stats.total, 0);
  return entries.map(e => ({ side: e.side, count: e.stats.total, share: sum ? e.stats.total / sum : 0 }));
}

// Die häufigsten Folgen zweier Tasten eines Fingers: [{ a, b, count }], absteigend, bei Gleichstand nach Schlüssel
export function topSameFingerPairs(stats, limit = SAME_FINGER_TOP) {
  return Object.entries(stats.sameFingerPairs)
    .sort((x, y) => (y[1] - x[1]) || (x[0] < y[0] ? -1 : 1))
    .slice(0, limit)
    .map(([key, count]) => {
      const [a, b] = key.split("|");
      return { a, b, count };
    });
}

const ERGONOMIC_SWAP_LIMIT = 5;

const ERGONOMIC_HOME_ROW = 2;

const ERGONOMIC_EASY_FINGERS = ["index", "middle", "ring"];

// Tausch-Vorschläge für Ebene 0 aus der Heatmap: häufige Tasten auf anstrengenden Plätzen (kleiner Finger außen,
// obere Reihe, Taste einer häufigen Folge desselben Fingers) tauschen mit seltenen Tasten der Grundreihe unter
// Zeige-, Mittel- oder Ringfinger. Nur einfache Tasten ohne Halte- und Doppel-Tipp-Aktion zählen; Modifier,
// Layer-Tasten, Makros, Paare und fehlende Tasten bleiben unberührt. Jede Position kommt höchstens einmal vor.
// exclude (Set von "r_c"): Positionen, die schon getauscht wurden; ihre Zähler gehören noch zur alten Taste.
// Liefert höchstens min(limit, ERGONOMIC_SWAP_LIMIT) Einträge { from, to, fromCount, toCount, reason }, größter Gewinn zuerst.
export function suggestErgonomicSwaps(stats, config, profile, limit = ERGONOMIC_SWAP_LIMIT, exclude = null) {
  if (!stats || !stats.counts || !config || !profile) return [];
  // Zähler der Ebene 0, sobald es welche gibt (ältere Daten kennen nur die Gesamtzähler)
  const layer0 = Array.isArray(stats.layerCounts) ? stats.layerCounts[0] : null;
  const counts = layer0 && Object.keys(layer0).length ? layer0 : stats.counts;
  const cells = [];
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      const finger = fingerOfKey(r, c, profile);
      if (!finger || (exclude && exclude.has(`${r}_${c}`))) continue;
      const a = lintCellAt(config, 0, r, c);
      if (!isStandardKeyOrModifier(a.tap) || isModifierKeyCode(a.tap) || a.hold !== "NONE" || a.dtap !== "NONE") continue;
      cells.push({ r, c, finger, count: counts[`${r}_${c}`] || 0 });
    }
  }
  const pairKeys = new Set();
  for (const p of topSameFingerPairs(stats)) { pairKeys.add(p.a); pairKeys.add(p.b); }
  const reasonOf = k => {
    if (k.r === ERGONOMIC_HOME_ROW && ERGONOMIC_EASY_FINGERS.includes(k.finger)) return null; // schon gut platziert
    if (k.finger === "pinky") return "Kleiner Finger";
    if (k.r === 0) return "Obere Reihe";
    return pairKeys.has(`${k.r}_${k.c}`) ? "Häufige Folge desselben Fingers" : null;
  };
  const high = cells.map(k => ({ ...k, reason: reasonOf(k) })).filter(k => k.reason && k.count > 0)
    .sort((x, y) => (y.count - x.count) || (x.r - y.r) || (x.c - y.c));
  const low = cells.filter(k => k.r === ERGONOMIC_HOME_ROW && ERGONOMIC_EASY_FINGERS.includes(k.finger))
    .sort((x, y) => (x.count - y.count) || (x.c - y.c));
  const used = new Set();
  const swaps = [];
  for (const h of high) {
    if (swaps.length >= Math.min(limit, ERGONOMIC_SWAP_LIMIT)) break;
    if (used.has(`${h.r}_${h.c}`)) continue;
    const t = low.find(l => !used.has(`${l.r}_${l.c}`) && l.count < h.count);
    if (!t) continue;
    used.add(`${h.r}_${h.c}`);
    used.add(`${t.r}_${t.c}`);
    swaps.push({ from: { r: h.r, c: h.c }, to: { r: t.r, c: t.c }, fromCount: h.count, toCount: t.count, reason: h.reason });
  }
  return swaps;
}

const COMBO_SUGGESTION_LIMIT = 5;

// Zwei Tasten der Finger-Matrix liegen nebeneinander (auch diagonal); die Daumenzeile zählt nicht
function areAdjacentFingerKeys(a, b) {
  return a.r < 5 && b.r < 5 && Math.max(Math.abs(a.r - b.r), Math.abs(a.c - b.c)) === 1;
}

// Combo-Vorschläge aus den häufigsten Bigrammen: Paare benachbarter Tasten, die noch keine Combo nutzt (egal
// welche Ebene, egal ob als Paar einer Drei-Tasten-Combo) und deren Tasten auf Ebene 0 eine Aktion tragen.
// Liefert höchstens min(limit, COMBO_SUGGESTION_LIMIT) Einträge { a, b, count } mit a, b = { r, c }, häufigste zuerst.
export function suggestCombos(stats, config, profile, limit = COMBO_SUGGESTION_LIMIT) {
  if (!stats || !stats.bigrams || !config || !profile) return [];
  const used = new Set();
  for (const cb of Array.isArray(config.combos) ? config.combos : []) {
    const keys = comboKeys(cb).filter(isValidComboKey).map(k => `${k.r}_${k.c}`);
    for (const x of keys) for (const y of keys) if (x !== y) used.add(`${x}|${y}`);
  }
  const posOf = id => { const [r, c] = id.split("_").map(Number); return { r, c }; };
  return Object.entries(stats.bigrams)
    .sort((x, y) => (y[1] - x[1]) || (x[0] < y[0] ? -1 : 1))
    .map(([key, count]) => { const [ia, ib] = key.split("|"); return { ia, ib, a: posOf(ia), b: posOf(ib), count }; })
    .filter(p => areAdjacentFingerKeys(p.a, p.b)
      && !used.has(`${p.ia}|${p.ib}`)
      && lintCellAt(config, 0, p.a.r, p.a.c).tap !== "NONE" && lintCellAt(config, 0, p.b.r, p.b.c).tap !== "NONE")
    .slice(0, Math.min(limit, COMBO_SUGGESTION_LIMIT))
    .map(p => ({ a: p.a, b: p.b, count: p.count }));
}

// Zähler für die Heatmap: alle Ebenen (layer null) oder nur eine Ebene
export function heatmapCounts(stats, layer) {
  return isValidIndex(layer, NUM_LAYERS) ? stats.layerCounts[layer] : stats.counts;
}

function pruneRecentPresses(stats, nowMs) {
  let drop = 0;
  while (drop < stats.recent.length && nowMs - stats.recent[drop] >= WPM_WINDOW_MS) drop++;
  if (drop) stats.recent.splice(0, drop);
}

// Wörter pro Minute über das gleitende Fenster der letzten 60 s (5 Anschläge = 1 Wort)
export function computeWpm(stats, nowMs) {
  pruneRecentPresses(stats, nowMs);
  return Math.round(stats.recent.length / CHARS_PER_WORD * (60000 / WPM_WINDOW_MS));
}

// Live-WPM für die Kopfzeile: gleitendes Fenster der letzten 10 s über die Anschläge aller übergebenen Hälften.
// Zeitbasis ist die gelaufene Zeit seit dem ersten Anschlag im Fenster (höchstens das Fenster, mindestens
// LIVE_WPM_MIN_SPAN_MS, damit ein einzelner Anschlag keinen Ausreißer erzeugt). Ändert die Statistik nicht.
export function computeLiveWpm(statsList, nowMs) {
  let count = 0;
  let first = nowMs;
  for (const stats of statsList) {
    for (const t of stats.recent) {
      if (nowMs - t >= LIVE_WPM_WINDOW_MS || t > nowMs) continue;
      count++;
      if (t < first) first = t;
    }
  }
  if (!count) return 0;
  const spanMs = Math.max(LIVE_WPM_MIN_SPAN_MS, Math.min(LIVE_WPM_WINDOW_MS, nowMs - first));
  return Math.round(count / CHARS_PER_WORD / (spanMs / 60000));
}

// Heat-Stufe 0 (nie gedrückt) bis HEAT_LEVELS (häufigste Taste)
export function heatLevel(count, maxCount) {
  if (!count || !maxCount) return 0;
  return Math.max(1, Math.ceil(count / maxCount * HEAT_LEVELS));
}

export function maxKeyCount(stats, layer = null) {
  let max = 0;
  for (const n of Object.values(heatmapCounts(stats, layer))) if (n > max) max = n;
  return max;
}

// CSV-Feld: Anführungszeichen bei Trennzeichen; ein Text von mehr als einem Zeichen mit Anfang = + - @ oder Tab
// bekommt ein ', damit eine Tabellenkalkulation das Feld nicht als Formel liest (ein einzelnes Zeichen bleibt)
function heatmapCsvField(value) {
  let text = String(value === undefined || value === null ? "" : value).replace(/[\r\n]+/g, " ");
  if (text.length > 1 && /^[=+\-@\t]/.test(text)) text = `'${text}`;
  return /[",;]/.test(text) ? `"${text.replace(/"/g, '""')}"` : text;
}

// CSV der Tipp-Statistik: eine Zeile je gezählter Taste. heatmapData: [{ side, stats }], config: { <Hälfte>: Config }
// (nur für das Label der Ebene 0). Spalten: half,row,column,label,total,layer_0..layer_7,corrections. Die Datei hat
// nur Zähler: keinen Text, keine Zeit eines Anschlags und keine Folge von Tasten (kein Bigramm, keine
// Same-Finger-Paare). Ungültige oder leere Eingabe gibt null zurück; Zeilenende ist CRLF (RFC 4180).
export function buildHeatmapCsv(heatmapData, config) {
  if (!Array.isArray(heatmapData) || !heatmapData.length) return null;
  const header = ["half", "row", "column", "layer_0_label", "total"];
  for (let l = 0; l < NUM_LAYERS; l++) header.push(`layer_${l}`);
  header.push("corrections");
  const rows = [];
  for (const entry of heatmapData) {
    const stats = entry && entry.stats;
    if (!entry || typeof entry.side !== "string" || !stats || typeof stats.counts !== "object" || stats.counts === null
      || !Array.isArray(stats.layerCounts)) return null;
    const layer0 = config && config[entry.side] && Array.isArray(config[entry.side].layers) ? config[entry.side].layers[0] : null;
    const corrections = stats.corrections && typeof stats.corrections === "object" ? stats.corrections : {};
    const ids = new Set([...Object.keys(stats.counts), ...Object.keys(corrections)]);
    const positions = [];
    for (const id of ids) {
      const m = /^(\d+)_(\d+)$/.exec(id);
      if (!m) continue;
      const r = Number(m[1]), c = Number(m[2]);
      if (!isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS)) continue;
      positions.push({ id, r, c });
    }
    positions.sort((a, b) => (a.r - b.r) || (a.c - b.c));
    for (const { id, r, c } of positions) {
      const cell = layer0 && layer0[r] ? layer0[r][c] : null;
      const label = cell && typeof cell.label === "string" ? cell.label : "";
      const num = n => (Number.isSafeInteger(n) && n > 0 ? n : 0);
      const fields = [entry.side, r, c, label, num(stats.counts[id])];
      for (let l = 0; l < NUM_LAYERS; l++) fields.push(num(stats.layerCounts[l] && stats.layerCounts[l][id]));
      fields.push(num(corrections[id]));
      rows.push(fields.map(heatmapCsvField).join(","));
    }
  }
  return [header.join(","), ...rows].join("\r\n") + "\r\n";
}

// Leere Statistik einer Hälfte (gleiches Profil): alle Zähler, Folgen und Korrekturen sind null
export function resetKeyPressStats(stats) {
  return createTypingStats(null, stats && stats.profile);
}

// JSON der Anschlagzähler. heatmapData: [{ side, stats }]. "counts": ein Eintrag je Hälfte, Ebene, Zeile und Spalte
// mit Zähler > 0; "totals": die Gesamtzähler je Taste (auch Anschläge ohne gültige Ebene). Nur Zähler, kein Text,
// keine Zeit und keine Tastenfolge; "history": je Hälfte und Tag { side, day, keys, backspaces, medianWpm }
// (typingHistory, höchstens 60 Tage). Ungültige oder leere Eingabe gibt null zurück.
export function exportKeyPressStatsJson(heatmapData) {
  if (!Array.isArray(heatmapData) || !heatmapData.length) return null;
  const counts = [], totals = [], history = [];
  const positive = n => Number.isSafeInteger(n) && n > 0;
  const position = id => {
    const m = /^(\d+)_(\d+)$/.exec(id);
    if (!m) return null;
    const r = Number(m[1]), c = Number(m[2]);
    return isValidIndex(r, NUM_ROWS) && isValidIndex(c, NUM_COLS) ? { r, c } : null;
  };
  const sorted = map => Object.keys(map || {}).map(id => ({ id, pos: position(id) })).filter(e => e.pos)
    .sort((a, b) => (a.pos.r - b.pos.r) || (a.pos.c - b.pos.c));
  for (const entry of heatmapData) {
    const stats = entry && entry.stats;
    if (!entry || typeof entry.side !== "string" || !stats || typeof stats.counts !== "object" || stats.counts === null
      || !Array.isArray(stats.layerCounts)) return null;
    for (let l = 0; l < NUM_LAYERS; l++) {
      for (const { id, pos } of sorted(stats.layerCounts[l])) {
        if (positive(stats.layerCounts[l][id])) counts.push({ side: entry.side, layer: l, row: pos.r, col: pos.c, count: stats.layerCounts[l][id] });
      }
    }
    for (const { id, pos } of sorted(stats.counts)) {
      if (positive(stats.counts[id])) totals.push({ side: entry.side, row: pos.r, col: pos.c, count: stats.counts[id] });
    }
  }
  for (const entry of heatmapData) {
    for (const d of typingHistoryDays(entry.stats)) history.push({ side: entry.side, ...d });
  }
  return JSON.stringify({ format: "dactyl-keypress-stats", version: 1, counts, totals, history }, null, 2) + "\n";
}

// Rolle einer Aktion für recordKeyPress: Backspace, ohne Zeichen (keine Belegung, Modifier, Ebenen- und
// One-Shot-Tasten) oder getippt
export function keyPressRole(tap) {
  if (tap === "KEY_BACKSPACE") return "backspace";
  const n = actionCodeToNumeric(tap);
  const silent = n === 0 || (n >= 0x80 && n <= 0x87) || (n >= 0x100 && n <= 0x119) || (n >= 0x160 && n <= 0x167)
    || (n >= 0x180 && n <= 0x19B);
  return silent ? "silent" : "typed";
}

// Korrekturanteil je Taste: Korrekturen / Anschläge (alle Ebenen); Tasten unter CORRECTION_MIN_PRESSES
// Anschlägen fehlen. Liefert { shares: { "r_c": anteil }, max }.
export function correctionShares(stats) {
  const shares = {};
  let max = 0;
  for (const [id, n] of Object.entries(stats.corrections)) {
    const presses = stats.counts[id] || 0;
    if (presses < CORRECTION_MIN_PRESSES) continue;
    const share = Math.min(1, n / presses);
    shares[id] = share;
    if (share > max) max = share;
  }
  return { shares, max };
}

// Die Tasten mit dem höchsten Korrekturanteil: [{ id, corrections, presses, share }], absteigend, bei Gleichstand nach Schlüssel
export function topCorrectedKeys(stats, limit = CORRECTION_TOP) {
  return Object.entries(correctionShares(stats).shares)
    .sort((x, y) => (y[1] - x[1]) || (x[0] < y[0] ? -1 : 1))
    .slice(0, limit)
    .map(([id, share]) => ({ id, corrections: stats.corrections[id], presses: stats.counts[id], share }));
}

// GET_CONFIG liefert Ebenen-Namen, Tasten (Tap, Halten, Doppel-Tipp), Combos, Tastenpaare und Makros.
// Firmware vor Stand 5 sendet die drei Listen nicht (Zustand "absent"); fehlt oder bricht eine Zeile (Zustand
// "incomplete"), vergleicht der Diff sie ebenfalls nicht. Die Listen kommen in kurzen Blöcken mit Offset.
