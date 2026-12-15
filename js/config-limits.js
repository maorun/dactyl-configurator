// @ts-check
// Grenzen und Hälften-Profile (ohne DOM): Firmware-Grenzen, Wertebereiche der Einstellungen, Matrix-Hilfen und Tastennavigation.

import * as Dactyl from "./dactyl.js";

export const MAX_COMBOS = 16;

// Version des Config-Formats (wie CONFIG_SCHEMA_VERSION in server_config.py; ein Test vergleicht beide).
// Die App lehnt eine Config mit höherer Version ab, statt sie still zu verfälschen.
export const CONFIG_SCHEMA_VERSION = 1;

export const MAX_NAME_LENGTH = 31;

const DEFAULT_HOLD_TAP_MODE = 0;

// Namen der eigenen Hold-Tap-Varianten je Taste (Index = Wert von holdFlavor, 0 = Wert der Hälfte)
const HOLD_FLAVOR_LABELS = ["Wert der Hälfte", "Sofort bei zweiter Taste", "Permissive Hold", "Tap Preferred"];

export const SETTINGS_RANGES = {
  debounceMs: [1, 50, 5],
  debounceMode: [0, 1, 0],
  comboTimeoutMs: [10, 200, 40],
  tappingTermMs: [100, 500, 200],
  holdTapMode: [0, 2, 0],
  quickTapMs: [0, 500, 0],
  leaderTimeoutMs: [100, 5000, 1000],
  oneShotTimeoutMs: [0, 10000, 0],  // 0 = aus, sonst 500..10000 (kleinere Werte werden 500)
  layerLockTimeoutMinutes: [0, 60, 0],  // 0 = aus, sonst 1..60 min
  layerTimeoutMs: [0, 60000, 0],    // 0 = aus, sonst 1000..60000 (kleinere Werte werden 1000)
  autoMouseLayer: [0, 255, 255],    // 0..7 = Ebene, 255 = aus (8..254 werden 255)
  mouseTimeoutMs: [100, 2000, 500],
  mouseMaxStep: [4, 64, 16],
  mouseAccelMs: [20, 300, 80],
  requirePriorIdleMs: [0, 500, 0],
  chordalHold: [0, 1, 0],
  retroTap: [0, 1, 0],
  numWordLayer: [0, 7, 1],
  bootLayer: [0, 7, 0],
  autoShift: [0, 4, 0],
  autoShiftMs: [50, 500, 175],
  capsLed: [0, 1, 0],
  standbyTimeoutMinutes: [0, 120, 5],
  sleepTimeoutMinutes: [0, 240, 60]
};

// Seitenprofile (fehlende Tasten, Daumen, Config-Combo, Leitungen) liegen in js/side-profiles.js
export const SIDE_PROFILES = Dactyl.SIDE_PROFILES;

// Physisch vorhandene Position der Hälfte (rechts fehlen R4C0 und R5C5, links R4C5 und R5C0)
export function isPhysicalKey(r, c, profile) {
  return Dactyl.isPhysicalKey(profile, r, c);
}

// Tatsächlich verlötete Schalter: Finger 5x6 und Daumenzeile, ohne die fehlenden Positionen der Hälfte
export function isWiredSwitch(r, c, profile) {
  return Dactyl.isWiredSwitch(profile, r, c);
}

// Pfeiltasten im Editor: nächste Taste in der Richtung. Finger-Matrix nach Zeile/Spalte (fehlende Tasten
// werden übersprungen), Daumen-Cluster nach seinem Raster (thumbDefs). Am Rand eines Bereichs bleibt die Auswahl.
const KEY_NAV_STEPS = { up: [-1, 0], down: [1, 0], left: [0, -1], right: [0, 1] };

export const FINGER_NAV_ROWS = 5;

export const FINGER_NAV_COLS = 6;

function thumbGridCell(def) {
  const [start, span] = String(def.row).split("/").map(s => s.trim());
  const rowStart = parseInt(start, 10);
  const rowSpan = span ? parseInt(span.replace("span", ""), 10) : 1;
  return { col: parseInt(def.col, 10), rowStart, rowEnd: rowStart + rowSpan - 1 };
}

export function moveKeySelection(r, c, direction, profile) {
  const step = KEY_NAV_STEPS[direction];
  const stay = { r, c, isThumb: r >= FINGER_NAV_ROWS };
  if (!step || !profile) return stay;
  if (r < FINGER_NAV_ROWS) {
    let nr = r + step[0], nc = c + step[1];
    while (nr >= 0 && nr < FINGER_NAV_ROWS && nc >= 0 && nc < FINGER_NAV_COLS) {
      if (isPhysicalKey(nr, nc, profile)) return { r: nr, c: nc, isThumb: false };
      nr += step[0];
      nc += step[1];
    }
    return stay;
  }
  const defs = profile.thumbDefs.map(def => ({ def, cell: thumbGridCell(def) }));
  const current = defs.find(d => d.def.r === r && d.def.c === c);
  if (!current) return stay;
  const cur = current.cell;
  let candidates;
  if (step[1] !== 0) {
    // Nachbarspalte, deren Zeilen sich mit der aktuellen Taste überschneiden; die oberste zuerst
    candidates = defs.filter(d => d.cell.col === cur.col + step[1] &&
      d.cell.rowStart <= cur.rowEnd && d.cell.rowEnd >= cur.rowStart)
      .sort((a, b) => a.cell.rowStart - b.cell.rowStart);
  } else {
    // Gleiche Spalte, nächste Taste darüber oder darunter
    candidates = defs.filter(d => d.cell.col === cur.col &&
      (step[0] < 0 ? d.cell.rowEnd < cur.rowStart : d.cell.rowStart > cur.rowEnd))
      .sort((a, b) => step[0] < 0 ? b.cell.rowEnd - a.cell.rowEnd : a.cell.rowStart - b.cell.rowStart);
  }
  return candidates.length ? { r: candidates[0].def.r, c: candidates[0].def.c, isThumb: true } : stay;
}

export const ARROW_KEY_DIRECTIONS = { ArrowUp: "up", ArrowDown: "down", ArrowLeft: "left", ArrowRight: "right" };
