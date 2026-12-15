// @ts-check
// Combo-Modell (ohne DOM): Felder, Ebenenmaske, Fenster, dritte Taste und Hälften einer Combo.

import * as Dactyl from "./dactyl.js";
import { isValidIndex } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { SIDE_PROFILES } from "./config-limits.js";

export const COMBO_BEHAVIORS = ["KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"];

// Ebenenmaske einer Combo: Bit i = die Combo gilt auf Ebene i. Fehlt das Feld, gilt sie auf allen Ebenen.
export const COMBO_ALL_LAYERS = 0xFF;

// Eigenes Zeitfenster einer Combo in ms; fehlt das Feld, gilt comboTimeoutMs. Dritte Taste: optionales Feld key3.
export const COMBO_WINDOW_MIN = 10;

export const COMBO_WINDOW_MAX = 500;

export const COMBO_NO_KEY = 0xFF;

export function isValidComboLayerMask(v) {
  return Number.isInteger(v) && v >= 1 && v <= COMBO_ALL_LAYERS;
}

// Maske einer Combo (fehlend oder ungültig = alle Ebenen)
export function comboLayerMask(cb) {
  return cb && isValidComboLayerMask(cb.layerMask) ? cb.layerMask : COMBO_ALL_LAYERS;
}

export function isValidComboWindow(v) {
  return Number.isInteger(v) && v >= COMBO_WINDOW_MIN && v <= COMBO_WINDOW_MAX;
}

// Eigenes Fenster einer Combo in ms (fehlend oder ungültig = 0, also comboTimeoutMs)
export function comboWindowMs(cb) {
  return cb && isValidComboWindow(cb.windowMs) ? cb.windowMs : 0;
}

export function isValidComboKey(key) {
  return !!key && typeof key === "object" && isValidIndex(key.r, NUM_ROWS) && isValidIndex(key.c, NUM_COLS);
}

// Dritte Taste der Combo (fehlend oder ungültig = keine)
export function comboThirdKey(cb) {
  return cb && isValidComboKey(cb.key3) ? cb.key3 : null;
}

// Tasten der Combo als Liste: zwei oder drei
export function comboKeys(cb) {
  const third = comboThirdKey(cb);
  return third ? [cb.key1, cb.key2, third] : [cb.key1, cb.key2];
}

// Hälften-Combo: Taste 1 liegt auf side1, Taste 2 auf side2 (beide gesetzt, bekannt und verschieden), ohne dritte Taste
export function comboIsBilateral(cb) {
  return !!cb && Dactyl.SIDE_IDS.includes(cb.side1) && Dactyl.SIDE_IDS.includes(cb.side2) && cb.side1 !== cb.side2 &&
    !isValidComboKey(cb.key3);
}

// Hälfte der Taste i (0 = Taste 1, 1 = Taste 2, 2 = Taste 3) einer Combo; normale Combos liegen ganz auf fallbackSide
export function comboKeySide(cb, i, fallbackSide) {
  if (!comboIsBilateral(cb)) return fallbackSide;
  return i === 0 ? cb.side1 : cb.side2;
}

// Tasten der Combo, die auf der Hälfte side liegen (bei einer normalen Combo alle)
export function comboKeysOnSide(cb, side) {
  return comboKeys(cb).filter((_, i) => comboKeySide(cb, i, side) === side);
}

// Reihenfolge wie in der Firmware: normale Combos zuerst, Hälften-Combos dahinter, je Gruppe in der alten Reihenfolge
export function orderedCombos(cfg) {
  const list = Array.isArray(cfg && cfg.combos) ? cfg.combos : [];
  return [...list.filter(cb => !comboIsBilateral(cb)), ...list.filter(comboIsBilateral)];
}

// Flag der Firmware für eine Hälfte: 1 = linke Hälfte (ohne HID-Dienst), 0 = Master
export function comboSideFlag(side) {
  return SIDE_PROFILES[side] && !SIDE_PROFILES[side].master ? 1 : 0;
}

// Ebenen der Maske als aufsteigende Liste, z. B. 0b101 -> [0, 2]
export function comboMaskLayers(mask) {
  const out = [];
  for (let l = 0; l < NUM_LAYERS; l++) if ((mask >> l) & 1) out.push(l);
  return out;
}

// true, wenn die Combo auf der Ebene gilt
export function comboAppliesOnLayer(cb, layer) {
  return ((comboLayerMask(cb) >> layer) & 1) === 1;
}

// Combos, die auf der Ebene gelten (Ebenenmaske) und mindestens eine Taste auf der Hälfte side haben.
// Eintrag: { index, action, actionLabel, keys: alle Tasten { side, r, c, label }, ownKeys: nur die Tasten auf side }.
// Bei einer Hälften-Combo trägt keys beide Hälften; ownKeys ist dann die eigene Taste. Rein, ohne DOM.
export function combosForLayer(cfg, layer, side) {
  const list = Array.isArray(cfg && cfg.combos) ? cfg.combos : [];
  const out = [];
  list.forEach((cb, index) => {
    if (!cb || !isValidComboKey(cb.key1) || !isValidComboKey(cb.key2) || !comboAppliesOnLayer(cb, layer)) return;
    const keys = comboKeys(cb).map((k, i) => ({ side: comboKeySide(cb, i, side), r: k.r, c: k.c, label: k.label || `R${k.r}C${k.c}` }));
    const ownKeys = keys.filter(k => k.side === side);
    if (!ownKeys.length) return;
    out.push({ index, action: cb.action || "", actionLabel: cb.actionLabel || cb.action || "", keys, ownKeys });
  });
  return out;
}

// Text eines Eintrags von combosForLayer: "L: K11 + R: K12 → Esc" (ohne Pfeil, wenn die Aktion fehlt)
export function comboSummaryText(entry) {
  const keys = entry.keys.map(k => `${k.side}: ${k.label}`).join(" + ");
  return entry.actionLabel ? `${keys} → ${entry.actionLabel}` : keys;
}
