// @ts-check
// Zeilen der Firmware (ohne DOM): MATRIX:, CONFIG_LEFT:, MATRIX_RAW:, Matrix-Test und Prell-Zähler.

import * as Dactyl from "./dactyl.js";
import { isValidIndex } from "./keycodes.js";
import { NUM_COLS, NUM_ROWS } from "./side-profiles.js";
import { isWiredSwitch, SIDE_PROFILES } from "./config-limits.js";

// Matrix-Test (Löt-Tester) einer Hälfte; Leitungen laut Profil (AGENTS.md / docs/lolin32_lite_wiring.svg)
// Ein Druck so kurz nach dem Loslassen derselben Taste ist kein Tippen mehr, sondern Prellen des Schalters
export const MATRIX_BOUNCE_MS = 30;

export function createMatrixTest(profile) {
  return { tested: new Set(), profile, bounces: new Map(), lastRelease: new Map(), lastT: null };
}

export function markMatrixKeyTested(test, r, c) {
  if (!isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS) || !isWiredSwitch(r, c, test.profile)) return false;
  const id = `${r}_${c}`;
  if (test.tested.has(id)) return false;
  test.tested.add(id);
  return true;
}

// MATRIX:-Zeile der Firmware: reines Matrix-Ereignis, auch für Tasten ohne Aktion.
// Rückgabe { r, c, pressed } oder null; mit der Scan-Zeit "t" (32 Bit, ms) auch { t }. Eine Zeile älterer Firmware
// hat kein "t", ein ungültiges "t" lässt die Zeile gelten, ohne Zeit (kein Prell-Ergebnis).
export function parseMatrixLine(line) {
  if (typeof line !== "string" || !line.startsWith("MATRIX:")) return null;
  let evt;
  try {
    evt = JSON.parse(line.substring(7));
  } catch (_) {
    return null;
  }
  if (!evt || typeof evt !== "object") return null;
  if (!isValidIndex(evt.r, NUM_ROWS) || !isValidIndex(evt.c, NUM_COLS)) return null;
  if (evt.pressed !== 0 && evt.pressed !== 1) return null;
  const parsed = { r: evt.r, c: evt.c, pressed: evt.pressed === 1 };
  if (Number.isInteger(evt.t) && evt.t >= 0 && evt.t <= 0xFFFFFFFF) parsed.t = evt.t;
  return parsed;
}

// Config-Mode-Countdown: Die Firmware sendet "CONFIG_LEFT:<Sekunden>" alle 15 s und nach jeder OK-Antwort.
// Rückgabe: die Restsekunden (0..180) oder null bei einer ungültigen Zeile.
const CONFIG_MODE_TIMEOUT_S = 180;

const CONFIG_COUNTDOWN_WARN_S = 30;

export function parseConfigLeftLine(line) {
  if (typeof line !== "string") return null;
  const m = /^CONFIG_LEFT:(\d{1,3})$/.exec(line.trim());
  if (!m) return null;
  const sec = Number(m[1]);
  return sec <= CONFIG_MODE_TIMEOUT_S ? sec : null;
}

// Unter 30 s wechselt die Pille die Farbe und die App bietet die Verlängerung an
export function isConfigCountdownLow(seconds) {
  return Number.isInteger(seconds) && seconds >= 0 && seconds < CONFIG_COUNTDOWN_WARN_S;
}

// Kürzeste Restzeit mehrerer Verbindungen ({ seconds, at } je Zeile, at = Empfangszeit in ms); null ohne Eintrag
export function configCountdownLeft(entries, now) {
  let min = null;
  for (const { seconds, at } of entries) {
    const left = Math.max(0, seconds - Math.floor((now - at) / 1000));
    if (min === null || left < min) min = left;
  }
  return min;
}

// Anzeige "m:ss" der Restzeit
export function formatConfigCountdown(seconds) {
  const s = Math.max(0, Math.min(CONFIG_MODE_TIMEOUT_S, Math.floor(seconds)));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

// Matrix-Diagnose (TEST_MATRIX 1|0): MATRIX_RAW:<Seite>,<Zeile>,<Spalte>,<1|0> je Schalteränderung, nur über USB-Serial.
// Rückgabe { side, r, c, down } oder null. Die Seite ist die Kennung eines registrierten Profils (R, L).
export function parseMatrixRawLine(line) {
  if (typeof line !== "string") return null;
  const m = /^MATRIX_RAW:([A-Z]),(\d+),(\d+),([01])$/.exec(line.trim());
  if (!m || !Dactyl.SIDE_IDS.includes(m[1])) return null;
  const r = Number(m[2]);
  const c = Number(m[3]);
  if (!isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS)) return null;
  return { side: m[1], r, c, down: m[4] === "1" };
}

// Zustand der Matrix-Diagnose: je Hälfte die gedrückten Schalter und die Zahl der Drücke je Schalter
export function createMatrixRawState(sideIds = Dactyl.SIDE_IDS) {
  const state = { active: false, sides: {} };
  for (const id of sideIds) state.sides[id] = { down: new Set(), presses: new Map(), total: 0 };
  return state;
}

// Wendet ein MATRIX_RAW-Ereignis an. Rückgabe: true, wenn sich die Anzeige ändert. Ein Druck zählt nur beim Übergang
// von losgelassen zu gedrückt; ein doppelt gemeldeter Druck, eine unbekannte Hälfte und ein nicht verlöteter Schalter
// ändern nichts.
export function applyMatrixRaw(state, evt) {
  if (!state || !evt || !state.sides[evt.side]) return false;
  const profile = SIDE_PROFILES[evt.side];
  if (!isWiredSwitch(evt.r, evt.c, profile)) return false;
  const half = state.sides[evt.side];
  const id = `${evt.r}_${evt.c}`;
  if (evt.down) {
    if (half.down.has(id)) return false;
    half.down.add(id);
    half.presses.set(id, (half.presses.get(id) || 0) + 1);
    half.total++;
    return true;
  }
  return half.down.delete(id);
}

// Zähler und gedrückte Schalter leeren (Test stoppt oder neu starten); der Schalter "active" bleibt
export function resetMatrixRawState(state) {
  for (const half of Object.values(state.sides)) {
    half.down.clear();
    half.presses.clear();
    half.total = 0;
  }
}

// Prellen einer Taste: ein Druck höchstens MATRIX_BOUNCE_MS nach dem Loslassen derselben Taste (Scan-Zeit "t").
// Der Abstand wird modulo 2^32 gebildet, weil millis() nach etwa 49 Tagen überläuft. Ohne "t" (ältere Firmware,
// SPLIT_KEY vom Master) gibt es kein Ergebnis. Rückgabe true, wenn dieses Ereignis ein Prellen war.
// Springt die Zeit zurück (Abstand modulo 2^32 größer als 2^31), hat die Tastatur neu gestartet (millis() beginnt
// bei 0): die gemerkten Loslass-Zeiten stammen dann aus dem alten Lauf und werden verworfen. Ein Überlauf nach
// 2^32 ms ist ein kleiner Schritt vorwärts und löscht nichts. Der Rücksprung erkennt einen Neustart erst am
// ersten Ereignis danach; liegt dieses höchstens 30 ms nach der alten Loslass-Zeit derselben Taste, bleibt ein
// falscher Treffer möglich. Deshalb setzt die App den Zustand zusätzlich bei DEVICE_INFO und MODE: zurück
// (resetMatrixBounceState).
export function recordMatrixBounce(test, r, c, pressed, t) {
  if (!isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS) || !isWiredSwitch(r, c, test.profile)) return false;
  if (!Number.isInteger(t)) return false;
  if (test.lastT !== null && ((t - test.lastT) >>> 0) > 0x80000000) test.lastRelease.clear();
  test.lastT = t;
  const id = `${r}_${c}`;
  if (!pressed) {
    test.lastRelease.set(id, t);
    return false;
  }
  if (!test.lastRelease.has(id)) return false;
  const gap = (t - test.lastRelease.get(id)) >>> 0;
  test.lastRelease.delete(id);
  if (gap > MATRIX_BOUNCE_MS) return false;
  test.bounces.set(id, (test.bounces.get(id) || 0) + 1);
  return true;
}

// Vergisst die Loslass-Zeiten (Neustart, neue Verbindung, anderes Board). Die gezählten Treffer bleiben.
export function resetMatrixBounceState(test) {
  test.lastRelease.clear();
  test.lastT = null;
}

// Fortschritt und verdächtige Leitungen: Zeile/Spalte ohne erkannte Taste, obwohl andere Tasten funktionieren
export function summarizeMatrixTest(test) {
  const rowHits = new Array(NUM_ROWS).fill(0);
  const colHits = new Array(NUM_COLS).fill(0);
  let total = 0;
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      if (!isWiredSwitch(r, c, test.profile)) continue;
      total++;
      if (test.tested.has(`${r}_${c}`)) { rowHits[r]++; colHits[c]++; }
    }
  }
  const tested = test.tested.size;
  const suspectRows = tested ? rowHits.map((n, r) => n === 0 ? r : -1).filter(r => r >= 0) : [];
  const suspectCols = tested ? colHits.map((n, c) => n === 0 ? c : -1).filter(c => c >= 0) : [];
  // Prellende Tasten mit Zähler, sortiert nach Zeile und Spalte
  const bouncingKeys = [];
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      const count = test.bounces.get(`${r}_${c}`);
      if (count) bouncingKeys.push({ r, c, count });
    }
  }
  return { tested, total, suspectRows, suspectCols, bouncingKeys };
}
