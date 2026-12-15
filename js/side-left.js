// =============================================================================
// Profil der linken Hand (ESP-NOW-Sender, kein HID-Dienst)
// =============================================================================
// Alles, was nur die linke Hälfte betrifft. Pins, Namen, Combo und Standard-Belegung prüft
// tests/test_side_profiles.js gegen firmware/dactyl_left/ und default_config_left.json.

import { DACTYL_MATRIX_CONSTANTS } from "./matrix-constants.js";
import { NUM_ROWS, NUM_COLS, registerSideProfile } from "./side-profiles.js";

const cell = (tap, label) => ({ label, tap, hold: "NONE", dtap: "NONE" });
const none = () => cell("NONE", "---");
const emptyRow = () => Array.from({ length: NUM_COLS }, none);
const emptyLayer = () => Array.from({ length: NUM_ROWS }, emptyRow);

// Standard-Belegung links, identisch zu KEYMAP in firmware/dactyl_left/dactyl_left.ino
// (QWERTZ, Spalten außen C0 -> innen C5, C6 nur Daumen; R4C5 und R5C0 existieren nicht)
function leftDefaultLayers() {
  const base = [
    [cell("KEY_ESC", "Esc"), cell("KEY_1", "1"), cell("KEY_2", "2"), cell("KEY_3", "3"), cell("KEY_4", "4"), cell("KEY_5", "5"), none()],
    [cell("KEY_TAB", "Tab"), cell("KEY_Q", "Q"), cell("KEY_W", "W"), cell("KEY_E", "E"), cell("KEY_R", "R"), cell("KEY_T", "T"), none()],
    [cell("KEY_CAPS_LOCK", "Caps"), cell("KEY_A", "A"), cell("KEY_S", "S"), cell("KEY_D", "D"), cell("KEY_F", "F"), cell("KEY_G", "G"), none()],
    [cell("KEY_LEFT_SHIFT", "Shift"), cell("KEY_Y", "Y"), cell("KEY_X", "X"), cell("KEY_C", "C"), cell("KEY_V", "V"), cell("KEY_B", "B"), none()],
    [cell("KEY_LEFT_CTRL", "Ctrl"), cell("KEY_GRAVE", "`"), cell("KEY_LEFT_ALT", "Alt"), cell("KEY_LEFT_GUI", "Cmd"), cell("MO_1", "Nav"), none(), none()],
    [none(), cell("KEY_BACKSPACE", "Bksp"), cell("KEY_DELETE", "Del"), cell("KEY_LEFT_CTRL", "Ctrl"), cell("KEY_SPACE", "Space"), cell("KEY_LEFT_GUI", "Cmd"), cell("KEY_LEFT_ALT", "Alt")]
  ];
  const nav = emptyLayer();
  nav[0] = [cell("TG_0", "Base"), cell("KEY_F1", "F1"), cell("KEY_F2", "F2"), cell("KEY_F3", "F3"), cell("KEY_F4", "F4"), cell("KEY_F5", "F5"), none()];
  return [base, nav, emptyLayer(), emptyLayer(), emptyLayer(), emptyLayer(), emptyLayer(), emptyLayer()];
}

// Layout-Presets der linken Hand (nur Ebene 0 wird angewendet); Auswahl in index.html: de_qwertz und us_qwerty wie rechts.
// Fehlende Tasten (R4C5, R5C0) bleiben leer. Das US-Layout tauscht nur Y und Z (macOS-Layout "U.S.").
function leftPresets() {
  const deBase = leftDefaultLayers()[0];
  const usBase = JSON.parse(JSON.stringify(deBase));
  usBase[3][1] = cell("KEY_Z", "Z");
  return {
    de_qwertz: { name: "Deutsch QWERTZ (macOS US-Layout)", layers: [deBase] },
    us_qwerty: { name: "US QWERTY", layers: [usBase] }
  };
}

const L_CONST = DACTYL_MATRIX_CONSTANTS ? DACTYL_MATRIX_CONSTANTS.LEFT : {
  rowPins: [23, 19, 18, 17, 16, 4],
  colPins: [13, 14, 27, 26, 33, 32, 25],
  absentKeys: ["4_5", "5_0"],
  configCombo: [{ r: 0, c: 5 }, { r: 4, c: 0 }],
  comboLabel: "R0C5 + R4C0"
};
const leftRowColors = ["Gelb", "Orange", "Grün", "Braun", "Blau", "Lila"];
const leftColColors = ["Lila", "Braun", "Grün", "Orange", "Gelb", "Rot", "Blau"];

registerSideProfile({
  id: "L",
  label: "Linke Hand",
  bleName: "Dactyl Config L",
  deviceName: "Dactyl Links",
  // Gespiegelt: innen oben + außen unten (CONFIG_COMBO_* in dactyl_left.ino)
  configCombo: L_CONST.configCombo,
  comboLabel: L_CONST.comboLabel,
  absentKeys: L_CONST.absentKeys,
  // Fehlende Tasten dürfen keine Aktion tragen (server.py lehnt sie für links mit HTTP 400 ab)
  strictAbsentKeys: true,
  // Layout-Presets: Ebene 0 passend zur linken Matrix (keine Aktion auf R4C5 und R5C0)
  presets: leftPresets(),
  scancodeMap: null,
  handView: "left",
  cssClass: "left-half",
  displayOrder: 0,
  exportPrefix: "left_",
  // Finger je Spalte 0..5 der Zeilen 0..4 (Spalte 0 außen); Zeile 5 und Spalte 6 sind der Daumen
  fingerCols: ["pinky", "pinky", "ring", "middle", "index", "index"],
  // Linke Hand: Finger-Cluster links, Daumen-Cluster rechts (Spiegelbild der rechten Hand)
  thumbsFirst: false,
  thumbDefs: [
    { r: 5, c: 6, col: "3", row: "1", isTall: false, defaultLabel: "Alt" },
    { r: 5, c: 5, col: "2", row: "1", isTall: false, defaultLabel: "Cmd" },
    { r: 5, c: 4, col: "3", row: "2", isTall: false, defaultLabel: "Space" },
    { r: 5, c: 1, col: "3", row: "3", isTall: false, defaultLabel: "Bksp" },
    { r: 5, c: 2, col: "2", row: "2 / span 2", isTall: true, defaultLabel: "Del (2U)" },
    { r: 5, c: 3, col: "1", row: "2 / span 2", isTall: true, defaultLabel: "Ctrl (2U)" }
  ],
  rowWires: L_CONST.rowPins.map((gpio, idx) => ({ gpio, color: leftRowColors[idx] || "" })),
  colWires: L_CONST.colPins.map((gpio, idx) => ({ gpio, color: leftColColors[idx] || "" })),
  diodeHint: "Dioden: Kathode zur Spalte",
  // Links bleibt die CPU im Standby auf 240 MHz: ein Taktwechsel bei laufendem Wi-Fi stört ESP-NOW
  standbyHint: "Verlangsamt nur den Matrix-Scan; die CPU bleibt auf 240 MHz (ein Taktwechsel stört ESP-NOW). Die Ersparnis ist gering; der Funk bleibt an.",
  heatmapStorageKey: "dactyl_key_heatmap_L_v1",
  defaultConfig: {
    settings: { deviceName: "Dactyl Links", debounceMs: 5, comboTimeoutMs: 40, holdTapMode: 0, chordalHoldExclusions: "0000000000000000", standbyTimeoutMinutes: 5, sleepTimeoutMinutes: 60 },
    layers: leftDefaultLayers(),
    combos: [],
    keyPairs: [],
    macros: []
  }
});
