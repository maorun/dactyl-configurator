// =============================================================================
// Kanonische Matrix- und Pin-Konstanten für Dactyl Configurator
// =============================================================================
// Zentrale Quelle für Matrix-Dimensionen, GPIO-Pins, physisch fehlende Tasten
// und Hardware-Combos beider Hälften.
// ES-Modul (Export DACTYL_MATRIX_CONSTANTS) und Python (server.py liest den JSON-Block).
export const DACTYL_MATRIX_CONSTANTS = /* MATRIX_CONSTANTS_JSON */ {
    "NUM_LAYERS": 8,
    "NUM_ROWS": 6,
    "NUM_COLS": 7,
    "FINGER_ROWS": 5,
    "FINGER_COLS": 6,
    "RIGHT": {
      "rowPins": [13, 14, 27, 26, 33, 32],
      "colPins": [23, 19, 18, 17, 16, 4, 25],
      "missingKeys": ["R4C0", "R5C5"],
      "absentKeys": ["4_0", "5_5"],
      "configCombo": [{ "r": 0, "c": 0 }, { "r": 4, "c": 5 }],
      "comboCoords": [[4, 5], [0, 0]],
      "comboLabel": "R4C5 + R0C0"
    },
    "LEFT": {
      "rowPins": [23, 19, 18, 17, 16, 4],
      "colPins": [13, 14, 27, 26, 33, 32, 25],
      "missingKeys": ["R4C5", "R5C0"],
      "absentKeys": ["4_5", "5_0"],
      "configCombo": [{ "r": 0, "c": 5 }, { "r": 4, "c": 0 }],
      "comboCoords": [[4, 0], [0, 5]],
      "comboLabel": "R0C5 + R4C0"
    }
  } /* END_MATRIX_CONSTANTS_JSON */;
