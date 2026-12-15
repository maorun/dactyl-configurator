// Vorlagen (ohne DOM): Combo- und Leader-Vorlagen, Alt-Repeat-Paare aus der Heatmap und Layout-Vorlagen.

import { actionCodeToNumeric, findDefinitionByCode, isValidIndex, MAX_ALT_REPEATS, MAX_LEADER_SEQS } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS, SIDE_PROFILES, sideHasPhysicalKey } from "./side-profiles.js";
import { comboKeys, isValidComboKey } from "./combo-model.js";
import { MAX_COMBOS } from "./config-limits.js";
import { hasDuplicateLeaderSequence, isStandardKeyOrModifier, isValidAltRepeat, isValidLeaderSequence, normalizeLeaderSequence } from "./key-model.js";
import { transparentLayer } from "./layer-ops.js";
import { lintCellAt } from "./layout-lint.js";

// Combo-Vorlagen: häufige Zwei-Tasten-Combos. Die Tasten stehen als Tap-Aktion der Ebene 0 (nicht als Matrix-Platz),
// weil die Matrix je Hälfte anders belegt ist; applyComboPreset sucht ihren Platz in der bearbeiteten Hälfte.
export const COMBO_PRESETS = {
  esc_jk: { name: "J + K → Escape", keys: ["KEY_J", "KEY_K"], action: "KEY_ESC" },
  backspace_ui: { name: "U + I → Backspace", keys: ["KEY_U", "KEY_I"], action: "KEY_BACKSPACE" },
  delete_io: { name: "I + O → Delete", keys: ["KEY_I", "KEY_O"], action: "KEY_DELETE" },
  tab_df: { name: "D + F → Tab", keys: ["KEY_D", "KEY_F"], action: "KEY_TAB" },
  enter_kl: { name: "K + L → Enter", keys: ["KEY_K", "KEY_L"], action: "KEY_RETURN" },
  space_cv: { name: "C + V → Space", keys: ["KEY_C", "KEY_V"], action: "KEY_SPACE" }
};

// Leader-Vorlagen: Folge von Tasten (nach LEADER) und eine Tasten-Aktion; unabhängig von der Matrix
export const LEADER_PRESETS = {
  escape_e: { name: "E → Escape", keys: ["KEY_E"], action: "KEY_ESC" },
  backspace_b: { name: "B → Backspace", keys: ["KEY_B"], action: "KEY_BACKSPACE" },
  delete_d: { name: "D → Delete", keys: ["KEY_D"], action: "KEY_DELETE" },
  tab_t: { name: "T → Tab", keys: ["KEY_T"], action: "KEY_TAB" },
  enter_r: { name: "R → Enter", keys: ["KEY_R"], action: "KEY_RETURN" },
  page_up_g_u: { name: "G, U → Bild ↑", keys: ["KEY_G", "KEY_U"], action: "KEY_PAGE_UP" },
  page_down_g_d: { name: "G, D → Bild ↓", keys: ["KEY_G", "KEY_D"], action: "KEY_PAGE_DOWN" }
};

function presetByKey(table, presetKey) {
  return typeof presetKey === "string" && Object.prototype.hasOwnProperty.call(table, presetKey) ? table[presetKey] : null;
}

// Erster Platz der Ebene 0 mit genau dieser Tap-Aktion ohne Halte- und Doppel-Tipp-Aktion (Zeilen, dann Spalten)
function findPlainKeyPosition(config, code) {
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      const a = lintCellAt(config, 0, r, c);
      if (a.tap === code && a.hold === "NONE" && a.dtap === "NONE") return { r, c };
    }
  }
  return null;
}

// Fügt die Combo-Vorlage als neue Combo an config.combos an. Ändert config nicht; liefert { combos, combo } mit der neuen
// Liste oder { error } bei unbekannter Vorlage, voller Liste, fehlender Taste auf Ebene 0 oder vorhandener Combo mit denselben Tasten.
export function applyComboPreset(presetKey, config) {
  const preset = presetByKey(COMBO_PRESETS, presetKey);
  if (!preset) return { error: "Die Combo-Vorlage ist ungültig." };
  const combos = Array.isArray(config && config.combos) ? config.combos : [];
  if (combos.length >= MAX_COMBOS) return { error: `Alle ${MAX_COMBOS} Combo-Plätze sind belegt.` };
  const positions = preset.keys.map(code => findPlainKeyPosition(config || {}, code));
  if (positions.some(p => !p)) return { error: "Die Tasten der Vorlage fehlen auf Ebene 0 oder tragen eine Halte- oder Doppel-Tipp-Aktion." };
  const id = list => list.map(k => `${k.r}_${k.c}`).sort().join("|");
  if (combos.some(cb => cb && typeof cb === "object" && id(comboKeys(cb).filter(isValidComboKey)) === id(positions))) {
    return { error: "Eine Combo mit denselben Tasten gibt es schon." };
  }
  const labelOf = (p, code) => {
    const cell = config.layers[0][p.r][p.c];
    return (cell && cell.label) || findDefinitionByCode(actionCodeToNumeric(code)).label;
  };
  const labels = positions.map((p, i) => labelOf(p, preset.keys[i]));
  const actionLabel = findDefinitionByCode(actionCodeToNumeric(preset.action)).label;
  const combo = {
    id: "combo-" + Date.now(),
    name: `${labels[0]} + ${labels[1]} -> ${actionLabel}`,
    key1: { ...positions[0], label: labels[0] },
    key2: { ...positions[1], label: labels[1] },
    behavior: "KEY_PRESS",
    action: preset.action,
    actionLabel
  };
  return { combos: [...JSON.parse(JSON.stringify(combos)), combo], combo };
}

// Fügt die Leader-Vorlage als neue Sequenz an. Ändert die Liste nicht; liefert { sequences, sequence } oder { error }
// bei unbekannter Vorlage, voller Liste oder vorhandener Sequenz mit denselben Tasten.
export function applyLeaderPreset(presetKey, sequences) {
  const preset = presetByKey(LEADER_PRESETS, presetKey);
  if (!preset) return { error: "Die Leader-Vorlage ist ungültig." };
  if (!Array.isArray(sequences)) return { error: "Die Leader-Liste ist ungültig." };
  const sequence = normalizeLeaderSequence({ keys: preset.keys, action: preset.action });
  if (!isValidLeaderSequence(sequence)) return { error: "Die Leader-Vorlage ist ungültig." };
  if (sequences.length >= MAX_LEADER_SEQS) return { error: `Alle ${MAX_LEADER_SEQS} Leader-Plätze sind belegt.` };
  if (hasDuplicateLeaderSequence([...sequences, sequence])) return { error: "Eine Leader-Sequenz mit denselben Tasten gibt es schon." };
  return { sequences: [...JSON.parse(JSON.stringify(sequences)), sequence], sequence };
}

// Alt-Repeat-Paare aus den häufigsten Folgen eines Fingers: je Folge a|b die Richtungen a → b und b → a, damit die
// Alt-Repeat-Taste (eines anderen Fingers) die zweite Taste der Folge ersetzt. Tasten kommen aus der Tap-Aktion der
// Ebene 0 (normale Taste oder Modifier, 1..255). Vorhandene Auslöser, doppelte und ungültige Richtungen entfallen,
// die Liste bleibt unter MAX_ALT_REPEATS. Ändert cfg nicht; liefert nur die neuen Einträge.
export function altRepeatsFromSameFingerPairs(cfg, pairs) {
  const existing = Array.isArray(cfg && cfg.altRepeats) ? cfg.altRepeats : [];
  const taken = new Set(existing.filter(isValidAltRepeat).map(e => actionCodeToNumeric(e.key)));
  const added = [];
  const tapAt = id => {
    const [r, c] = id.split("_").map(Number);
    return isValidIndex(r, NUM_ROWS) && isValidIndex(c, NUM_COLS) ? lintCellAt(cfg, 0, r, c).tap : "NONE";
  };
  for (const p of pairs || []) {
    const a = tapAt(p.a);
    const b = tapAt(p.b);
    if (!isStandardKeyOrModifier(a) || !isStandardKeyOrModifier(b) || a === b) continue;
    for (const [key, alt] of [[a, b], [b, a]]) {
      const n = actionCodeToNumeric(key);
      if (taken.has(n) || existing.length + added.length >= MAX_ALT_REPEATS) continue;
      taken.add(n);
      added.push({ key, alt });
    }
  }
  return added;
}

// Belegungsvorlagen (Dialog "Belegungsvorlagen"): Basis-Layouts je Hälfte und Ebenen-Vorlagen.
// Eine Vorlage ersetzt die ganze Ebene; die Ebenen-Vorlagen lassen alle anderen Tasten transparent (NONE).
const presetKeyCell = (tap, label) => ({ tap, label: label === undefined ? tap.replace(/^KEY_/, "") : label, hold: "NONE", dtap: "NONE" });

// Daumen-Cluster, Shift und Pfeile wie im Preset "Deutsch QWERTZ"; nur verlötete Positionen (R2C6 und R5C5 gibt es nicht),
// darum liegt Backspace auf R4C5
function layoutPresetBaseLayer(fingerRows) {
  const layer = transparentLayer();
  fingerRows.forEach((row, r) => row.forEach((cell, c) => { layer[r][c] = cell; }));
  layer[3][5] = presetKeyCell("KEY_RIGHT_SHIFT", "Shift");
  layer[4][1] = presetKeyCell("KEY_LEFT_ARROW", "←");
  layer[4][2] = presetKeyCell("KEY_DOWN_ARROW", "↓");
  layer[4][3] = presetKeyCell("KEY_UP_ARROW", "↑");
  layer[4][4] = presetKeyCell("KEY_RIGHT_ARROW", "→");
  layer[4][5] = presetKeyCell("KEY_BACKSPACE", "Bksp");
  layer[5] = [presetKeyCell("KEY_LEFT_GUI", "Cmd"), presetKeyCell("KEY_LEFT_ALT", "Alt"), presetKeyCell("KEY_RETURN", "Enter (2U)"), presetKeyCell("KEY_SPACE", "Space (2U)"),
              presetKeyCell("KEY_TAB", "Tab"), presetKeyCell("NONE", "---"), presetKeyCell("KEY_ESC", "Esc")]; // R5C5 existiert nicht
  return layer;
}

const presetKeyRow = codes => codes.map(c => (Array.isArray(c) ? presetKeyCell(c[0], c[1]) : presetKeyCell(c)));

// Basis-Ebene der linken Hand: Spalte 0 außen. Zeile 0 trägt Esc und 1..5, Zeile 4 Ctrl, `, Alt, Cmd und MO_1 (wie die linke Standard-Belegung; R4C5 gibt es nicht),
// die Daumen wie in default_config_left.json (R5C0 gibt es nicht). letterRows: Zeilen 1..3, je 5 Tasten der Spalten 1..5.
function leftBaseLayer(letterRows) {
  const layer = transparentLayer();
  const fill = (r, cells) => cells.forEach((cell, c) => { layer[r][c] = cell; });
  fill(0, [presetKeyCell("KEY_ESC", "Esc"), ...presetKeyRow(["KEY_1", "KEY_2", "KEY_3", "KEY_4", "KEY_5"])]);
  fill(1, [presetKeyCell("KEY_TAB", "Tab"), ...letterRows[0]]);
  fill(2, [presetKeyCell("KEY_CAPS_LOCK", "Caps"), ...letterRows[1]]);
  fill(3, [presetKeyCell("KEY_LEFT_SHIFT", "Shift"), ...letterRows[2]]);
  fill(4, [presetKeyCell("KEY_LEFT_CTRL", "Ctrl"), presetKeyCell("KEY_GRAVE", "`"), presetKeyCell("KEY_LEFT_ALT", "Alt"), presetKeyCell("KEY_LEFT_GUI", "Cmd"), presetKeyCell("MO_1", "Nav")]);
  layer[5] = [presetKeyCell("NONE", "---"), presetKeyCell("KEY_BACKSPACE", "Bksp"), presetKeyCell("KEY_DELETE", "Del"), presetKeyCell("KEY_LEFT_CTRL", "Ctrl"),
              presetKeyCell("KEY_SPACE", "Space"), presetKeyCell("KEY_LEFT_GUI", "Cmd"), presetKeyCell("KEY_LEFT_ALT", "Alt")];
  return layer;
}

// Basis-Layout je Hälfte: right = Zeilen 0..3 der rechten Hand (6 Spalten, Zeile 3 ohne Shift), left = Zeilen 1..3 der linken Hand (5 Tasten)
function baseLayoutBuild(right, left) {
  return side => (side === "L" ? leftBaseLayer(left.map(presetKeyRow)) : layoutPresetBaseLayer(right));
}

export const LAYOUT_PRESETS = {
  qwertz: {
    kind: "base", name: "QWERTZ (macOS US-Layout)",
    build: baseLayoutBuild([
      presetKeyRow(["KEY_6", "KEY_7", "KEY_8", "KEY_9", "KEY_0", ["UMLAUT_SZ", "ß"]]),
      presetKeyRow(["KEY_Z", "KEY_U", "KEY_I", "KEY_O", "KEY_P", ["UMLAUT_UE", "ü"]]),
      presetKeyRow(["KEY_H", "KEY_J", "KEY_K", "KEY_L", ["UMLAUT_OE", "ö"], ["UMLAUT_AE", "ä"]]),
      presetKeyRow(["KEY_N", "KEY_M", ["KEY_COMMA", ","], ["KEY_PERIOD", "."], ["KEY_MINUS", "-"]])
    ], [
      ["KEY_Q", "KEY_W", "KEY_E", "KEY_R", "KEY_T"],
      ["KEY_A", "KEY_S", "KEY_D", "KEY_F", "KEY_G"],
      ["KEY_Y", "KEY_X", "KEY_C", "KEY_V", "KEY_B"]
    ])
  },
  colemak_dh: {
    kind: "base", name: "Colemak-DH",
    build: baseLayoutBuild([
      presetKeyRow(["KEY_6", "KEY_7", "KEY_8", "KEY_9", "KEY_0", ["KEY_MINUS", "-"]]),
      presetKeyRow(["KEY_J", "KEY_L", "KEY_U", "KEY_Y", ["KEY_SEMICOLON", ";"], ["KEY_LEFT_BRACKET", "["]]),
      presetKeyRow(["KEY_M", "KEY_N", "KEY_E", "KEY_I", "KEY_O", ["KEY_QUOTE", "'"]]),
      presetKeyRow(["KEY_K", "KEY_H", ["KEY_COMMA", ","], ["KEY_PERIOD", "."], ["KEY_SLASH", "/"]])
    ], [
      ["KEY_Q", "KEY_W", "KEY_F", "KEY_P", "KEY_B"],
      ["KEY_A", "KEY_R", "KEY_S", "KEY_T", "KEY_G"],
      ["KEY_Z", "KEY_X", "KEY_C", "KEY_D", "KEY_V"]
    ])
  },
  dvorak: {
    kind: "base", name: "Dvorak",
    build: baseLayoutBuild([
      presetKeyRow(["KEY_6", "KEY_7", "KEY_8", "KEY_9", "KEY_0", ["KEY_LEFT_BRACKET", "["]]),
      presetKeyRow(["KEY_F", "KEY_G", "KEY_C", "KEY_R", "KEY_L", ["KEY_SLASH", "/"]]),
      presetKeyRow(["KEY_D", "KEY_H", "KEY_T", "KEY_N", "KEY_S", ["KEY_MINUS", "-"]]),
      presetKeyRow(["KEY_B", "KEY_M", "KEY_W", "KEY_V", "KEY_Z"])
    ], [
      [["KEY_QUOTE", "'"], ["KEY_COMMA", ","], ["KEY_PERIOD", "."], "KEY_P", "KEY_Y"],
      ["KEY_A", "KEY_O", "KEY_E", "KEY_U", "KEY_I"],
      [["KEY_SEMICOLON", ";"], "KEY_Q", "KEY_J", "KEY_K", "KEY_X"]
    ])
  },
  numpad: {
    kind: "layer", name: "Numpad (3x3)",
    build: () => {
      const layer = transparentLayer();
      const put = (r, c, tap, label) => { layer[r][c] = presetKeyCell(tap, label); };
      ["KEY_7", "KEY_8", "KEY_9"].forEach((k, i) => put(1, 1 + i, k));
      ["KEY_4", "KEY_5", "KEY_6"].forEach((k, i) => put(2, 1 + i, k));
      ["KEY_1", "KEY_2", "KEY_3"].forEach((k, i) => put(3, 1 + i, k));
      put(4, 1, "KEY_0"); put(4, 2, "KEY_PERIOD", "."); put(4, 3, "KEY_COMMA", ","); put(4, 4, "KEY_RETURN", "Enter");
      put(1, 4, "KEY_SLASH", "/"); put(2, 4, "KEY_MINUS", "-"); put(3, 4, "+"); put(1, 5, "*"); put(2, 5, "KEY_EQUAL", "=");
      return layer;
    }
  },
  navigation: {
    kind: "layer", name: "Navigation (Pfeile, Pos 1, Ende, Bild)",
    build: () => {
      const layer = transparentLayer();
      const put = (r, c, tap, label) => { layer[r][c] = presetKeyCell(tap, label); };
      put(1, 1, "KEY_HOME", "Pos 1"); put(1, 2, "KEY_UP_ARROW", "↑"); put(1, 3, "KEY_END", "Ende"); put(1, 4, "KEY_PAGE_UP", "Bild ↑");
      put(2, 1, "KEY_LEFT_ARROW", "←"); put(2, 2, "KEY_DOWN_ARROW", "↓"); put(2, 3, "KEY_RIGHT_ARROW", "→"); put(2, 4, "KEY_PAGE_DOWN", "Bild ↓");
      return layer;
    }
  },
  symbols: {
    kind: "layer", name: "Symbole (Klammern, Mathe, Satzzeichen)",
    build: () => {
      const layer = transparentLayer();
      const rows = [["(", ")", "[", "]", "{", "}"], ["+", "-", "*", "/", "=", "%"], ["!", "?", ":", ";", "'", "\""], ["<", ">", "|", "\\", "~", "`"]];
      rows.forEach((row, r) => row.forEach((ch, c) => { layer[r][c] = presetKeyCell(ch, ch); }));
      return layer;
    }
  }
};

// Setzt jede Position, die es auf der Hälfte nicht gibt, auf transparent (server.py lehnt links Aktionen auf R4C5 und R5C0 ab)
function clearAbsentKeys(layer, profile) {
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      if (!sideHasPhysicalKey(profile, r, c)) layer[r][c] = presetKeyCell("NONE", "---");
    }
  }
  return layer;
}

// Neue Config mit der Vorlage auf der Ebene targetLayer (config bleibt unverändert, so reicht ein Zurücksetzen auf das
// Original als Undo). side: Hälfte ("R" oder "L", Standard rechts); die Vorlage passt zu ihrer Matrix und lässt fehlende
// Tasten frei. null bei unbekannter Vorlage oder Hälfte oder einer Ebene außerhalb von 0..NUM_LAYERS-1.
export function applyLayoutPreset(config, presetKey, targetLayer = 0, side = "R") {
  if (!config || typeof config !== "object" || !Array.isArray(config.layers)) return null;
  if (typeof presetKey !== "string" || !Object.prototype.hasOwnProperty.call(LAYOUT_PRESETS, presetKey)) return null;
  if (!isValidIndex(targetLayer, NUM_LAYERS)) return null;
  if (typeof side !== "string" || !Object.prototype.hasOwnProperty.call(SIDE_PROFILES, side)) return null;
  const layers = JSON.parse(JSON.stringify(config.layers));
  while (layers.length <= targetLayer) layers.push(transparentLayer());
  layers[targetLayer] = clearAbsentKeys(LAYOUT_PRESETS[presetKey].build(side), SIDE_PROFILES[side]);
  return { ...config, layers };
}
