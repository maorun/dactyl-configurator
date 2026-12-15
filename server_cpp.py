"""Tastencodes, Zellen und Matrix-Generatoren (C++-Literale) des Dactyl-Servers."""

import json
import os
import re
from collections.abc import Callable
from typing import Any
from dactyl_actions import ACTION_CPP
from server_paths import DIRECTORY


def _load_matrix_constants() -> dict[str, Any]:
    matrix_file = os.path.join(DIRECTORY, "js", "matrix-constants.js")
    if os.path.exists(matrix_file):
        with open(matrix_file, "r", encoding="utf-8") as f:
            content = f.read()
        m = re.search(r'/\*\s*MATRIX_CONSTANTS_JSON\s*\*/\s*(\{.*?\})\s*/\*\s*END_MATRIX_CONSTANTS_JSON\s*\*/', content, re.DOTALL)
        if m:
            return json.loads(m.group(1))
    return {
        "NUM_LAYERS": 8, "NUM_ROWS": 6, "NUM_COLS": 7,
        "RIGHT": {"missingKeys": ["R4C0", "R5C5"]},
        "LEFT": {"missingKeys": ["R4C5", "R5C0"]}
    }


MATRIX_CONSTANTS = _load_matrix_constants()
NUM_LAYERS = int(MATRIX_CONSTANTS.get("NUM_LAYERS", 8))
NUM_ROWS = int(MATRIX_CONSTANTS.get("NUM_ROWS", 6))
HOLD_FLAVOR_MAX = 3  # eigene Hold-Tap-Variante: 0 = holdTapMode der Hälfte, 1..3 = Modus + 1 (HOLD_FLAVOR_MAX in DactylLogic.h)
NUM_COLS = int(MATRIX_CONSTANTS.get("NUM_COLS", 7))
QUICK_TAP_KEY_MIN_MS = 10  # eigener Quick-Tap-Term je Taste: 10..500 ms (QUICK_TAP_KEY_MIN_MS in DactylLogic.h); 0 = aus
QUICK_TAP_KEY_MAX_MS = 500  # QUICK_TAP_MAX_MS in DactylLogic.h
QUICK_TAP_KEY_OFF = 1  # Firmwarewert für "Quick-Tap aus" (QUICK_TAP_KEY_OFF in DactylLogic.h)


def _parse_coord(k: Any) -> tuple[int, int]:
    m = re.match(r"^R?(\d+)[C_](\d+)$", str(k))
    return (int(m.group(1)), int(m.group(2))) if m else (0, 0)


LEFT_MISSING_KEYS = tuple(MATRIX_CONSTANTS.get("LEFT", {}).get("missingKeys", ["R4C5", "R5C0"]))
# Physisch nicht vorhandene Tasten (rechts R4C0/R5C5, links gespiegelt R4C5/R5C0): dort darf keine Aktion liegen
ABSENT_KEYS = {
    "R": {_parse_coord(k) for k in MATRIX_CONSTANTS.get("RIGHT", {}).get("missingKeys", ["R4C0", "R5C5"])},
    "L": {_parse_coord(k) for k in LEFT_MISSING_KEYS}
}
DEFAULT_DEVICE_NAMES = {"R": "Dactyl Keyboard", "L": "Dactyl Links"}


KEY_TO_CPP = {
    "KEY_A": "'a'", "KEY_B": "'b'", "KEY_C": "'c'", "KEY_D": "'d'",
    "KEY_E": "'e'", "KEY_F": "'f'", "KEY_G": "'g'", "KEY_H": "'h'",
    "KEY_I": "'i'", "KEY_J": "'j'", "KEY_K": "'k'", "KEY_L": "'l'",
    "KEY_M": "'m'", "KEY_N": "'n'", "KEY_O": "'o'", "KEY_P": "'p'",
    "KEY_Q": "'q'", "KEY_R": "'r'", "KEY_S": "'s'", "KEY_T": "'t'",
    "KEY_U": "'u'", "KEY_V": "'v'", "KEY_W": "'w'", "KEY_X": "'x'",
    "KEY_Y": "'y'", "KEY_Z": "'z'",
    "KEY_1": "'1'", "KEY_2": "'2'", "KEY_3": "'3'", "KEY_4": "'4'",
    "KEY_5": "'5'", "KEY_6": "'6'", "KEY_7": "'7'", "KEY_8": "'8'",
    "KEY_9": "'9'", "KEY_0": "'0'",
    "KEY_MINUS": "'-'",
    "KEY_EQUAL": "'='",
    "KEY_LEFT_BRACKET": "'['",
    "KEY_RIGHT_BRACKET": "']'",
    "KEY_BACKSLASH": "'\\\\'",
    "KEY_SEMICOLON": "';'",
    "KEY_QUOTE": "'\\''",
    "KEY_GRAVE": "'`'",
    "KEY_COMMA": "','",
    "KEY_PERIOD": "'.'",
    "KEY_SLASH": "'/'",
    "KEY_SPACE": "' '",
    "KEY_RETURN": "KEY_RETURN",
    "KEY_ESC": "KEY_ESC",
    "KEY_BACKSPACE": "KEY_BACKSPACE",
    "KEY_TAB": "KEY_TAB",
    "KEY_DELETE": "KEY_DELETE",
    "KEY_UP_ARROW": "KEY_UP_ARROW",
    "KEY_DOWN_ARROW": "KEY_DOWN_ARROW",
    "KEY_LEFT_ARROW": "KEY_LEFT_ARROW",
    "KEY_RIGHT_ARROW": "KEY_RIGHT_ARROW",
    "KEY_PAGE_UP": "KEY_PAGE_UP",
    "KEY_PAGE_DOWN": "KEY_PAGE_DOWN",
    "KEY_HOME": "KEY_HOME",
    "KEY_END": "KEY_END",
    "KEY_LEFT_CTRL": "KEY_LEFT_CTRL",
    "KEY_LEFT_SHIFT": "KEY_LEFT_SHIFT",
    "KEY_LEFT_ALT": "KEY_LEFT_ALT",
    "KEY_LEFT_GUI": "KEY_LEFT_GUI",
    "KEY_RIGHT_CTRL": "KEY_RIGHT_CTRL",
    "KEY_RIGHT_SHIFT": "KEY_RIGHT_SHIFT",
    "KEY_RIGHT_ALT": "KEY_RIGHT_ALT",
    "KEY_RIGHT_GUI": "KEY_RIGHT_GUI",
    "MOD_LCTRL": "KEY_LEFT_CTRL",
    "MOD_LSHIFT": "KEY_LEFT_SHIFT",
    "MOD_LALT": "KEY_LEFT_ALT",
    "MOD_LGUI": "KEY_LEFT_GUI",
    "MOD_RCTRL": "KEY_RIGHT_CTRL",
    "MOD_RSHIFT": "KEY_RIGHT_SHIFT",
    "MOD_RALT": "KEY_RIGHT_ALT",
    "MOD_RGUI": "KEY_RIGHT_GUI",
    "KEY_F1": "KEY_F1", "KEY_F2": "KEY_F2", "KEY_F3": "KEY_F3", "KEY_F4": "KEY_F4",
    "KEY_F5": "KEY_F5", "KEY_F6": "KEY_F6", "KEY_F7": "KEY_F7", "KEY_F8": "KEY_F8",
    "KEY_F9": "KEY_F9", "KEY_F10": "KEY_F10", "KEY_F11": "KEY_F11", "KEY_F12": "KEY_F12",
    "KEY_F13": "KEY_F13", "KEY_F14": "KEY_F14", "KEY_F15": "KEY_F15", "KEY_F16": "KEY_F16",
    "KEY_F17": "KEY_F17", "KEY_F18": "KEY_F18", "KEY_F19": "KEY_F19", "KEY_F20": "KEY_F20",
    "KEY_F21": "KEY_F21", "KEY_F22": "KEY_F22", "KEY_F23": "KEY_F23", "KEY_F24": "KEY_F24",
    "KEY_CAPS_LOCK": "KEY_CAPS_LOCK",
    "KEY_INSERT": "KEY_INSERT",
    "KEY_PRTSC": "KEY_PRTSC",
    "KEY_NUM_0": "KEY_NUM_0", "KEY_NUM_1": "KEY_NUM_1", "KEY_NUM_2": "KEY_NUM_2", "KEY_NUM_3": "KEY_NUM_3",
    "KEY_NUM_4": "KEY_NUM_4", "KEY_NUM_5": "KEY_NUM_5", "KEY_NUM_6": "KEY_NUM_6", "KEY_NUM_7": "KEY_NUM_7",
    "KEY_NUM_8": "KEY_NUM_8", "KEY_NUM_9": "KEY_NUM_9",
    "KEY_NUM_SLASH": "KEY_NUM_SLASH",
    "KEY_NUM_ASTERISK": "KEY_NUM_ASTERISK",
    "KEY_NUM_MINUS": "KEY_NUM_MINUS",
    "KEY_NUM_PLUS": "KEY_NUM_PLUS",
    "KEY_NUM_ENTER": "KEY_NUM_ENTER",
    "KEY_NUM_PERIOD": "KEY_NUM_PERIOD",
    "KEY_NON_US_BACKSLASH": "KEY_NON_US_BACKSLASH",
    "NONE": "0",
    "": "0",
    "0": "0",
    # Aktionscodes ab 0x100: erzeugt aus firmware/dactyl_right/actions.json (dactyl_actions.py)
    **ACTION_CPP
}

def code_to_cpp(code: str) -> str:
    if not code:
        return "0"
    if code in KEY_TO_CPP:
        return KEY_TO_CPP[code]
    # Tastenpaar PAIR_<n> -> ACT_KEY_PAIR_BASE + n (Index in userKeyPairs)
    m = re.match(r"^PAIR_(\d{1,2})$", code)
    if m and int(m.group(1)) < MAX_KEY_PAIRS:
        return f"(ACT_KEY_PAIR_BASE + {int(m.group(1))})"
    # Makro MACRO_<n> -> ACT_MACRO_BASE + n (Index in userMacros)
    m = re.match(r"^MACRO_(\d{1,2})$", code)
    if m and int(m.group(1)) < MAX_MACROS:
        return f"(ACT_MACRO_BASE + {int(m.group(1))})"
    if code.startswith("KEY_"):
        m = re.match(r"^KEY_(\d+)$", code)
        if m:
            return m.group(1)
        if re.match(r"^[A-Z0-9_]{1,32}$", code):
            return code
        return "0"
    if code.startswith("ACT_"):
        if re.match(r"^[A-Z0-9_]{1,32}$", code):
            return code
        return "0"
    if len(code) == 1:
        ascii_val = ord(code)
        if 32 <= ascii_val <= 126:
            if code == "'":
                return "'\\''"
            if code == "\\":
                return "'\\\\'"
            return f"'{code}'"
        return "0"
    return "0"

MAX_COMBOS = 16
MAX_KEY_PAIRS = 16
MAX_KEY_OVERRIDES = 16
MAX_LEADER_SEQS = 16
MAX_ALT_REPEATS = 16
LEADER_MAX_KEYS = 4
MAX_MACROS = 16
MAX_MACRO_STEPS = 32
MACRO_MAX_PAUSE_MS = 5000
# Schritt-Typen identisch zu MACRO_STEP_* in DactylCommon.h
MACRO_STEP_TYPES = {"tap": 1, "down": 2, "up": 3, "pause": 4, "repeat": 5}
MACRO_REPEAT_MAX_COUNT = 10


# Wertebereiche identisch zur Firmware (handleConfigCommand)
SETTINGS_RANGES = {
    "debounceMs": (1, 50, 5),
    "debounceMode": (0, 1, 0),  # 0 = eager, 1 = defer
    "comboTimeoutMs": (10, 200, 40),
    "tappingTermMs": (100, 500, 200),
    "holdTapMode": (0, 2, 0),
    "quickTapMs": (0, 500, 0),
    "leaderTimeoutMs": (100, 5000, 1000),
    "oneShotTimeoutMs": (0, 10000, 0),  # 0 = aus, sonst 500..10000
    "layerTimeoutMs": (0, 60000, 0),  # 0 = aus, sonst 1000..60000
    "layerLockTimeoutMinutes": (0, 60, 0),  # 0 = aus, sonst 1..60 min
    "autoMouseLayer": (0, 255, 255),  # 0..7 = Ebene, 255 = aus
    "mouseTimeoutMs": (100, 2000, 500),
    "mouseMaxStep": (4, 64, 16),
    "mouseAccelMs": (20, 300, 80),
    "requirePriorIdleMs": (0, 500, 0),
    "chordalHold": (0, 1, 0),
    "retroTap": (0, 1, 0),
    "numWordLayer": (0, 7, 1),
    "bootLayer": (0, 7, 0),
    "autoShift": (0, 4, 0),
    "autoShiftMs": (50, 500, 175),
    "capsLed": (0, 1, 0),
    "standbyTimeoutMinutes": (0, 120, 5),
    "sleepTimeoutMinutes": (0, 240, 60),
}


def sanitize_name(value: Any, default: str) -> str:
    if not isinstance(value, str):
        return default
    # Anführungszeichen, Backslashes und Steuerzeichen entfernen (C++-String-Literal & Serial-Protokoll)
    cleaned = "".join(ch for ch in value if ch not in '"\\' and ch.isprintable()).strip()[:31]
    return cleaned or default


def validate_int(value: Any, lo: int, hi: int, field: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"Ungültiger Wert für '{field}': Ganzzahl erwartet.")
    if not (lo <= value <= hi):
        raise ValueError(f"Wert für '{field}' außerhalb des Bereichs {lo}..{hi}: {value}")
    return value


def cell_actions(cell: Any) -> tuple[str, str, str]:
    """Liefert (tap, hold, dtap) eines Matrix-Eintrags. Hold ohne Tap wirkt wie eine normale Taste,
    Doppel-Tipp ohne Tap bleibt ohne Wirkung (wie in der Firmware)."""
    if isinstance(cell, dict):
        tap = cell.get("tap", "NONE")
        hold = cell.get("hold", "NONE")
        dtap = cell.get("dtap", "NONE")
        tap = tap if isinstance(tap, str) else "NONE"
        hold = hold if isinstance(hold, str) else "NONE"
        dtap = dtap if isinstance(dtap, str) else "NONE"
        if tap in ("", "NONE"):
            return (hold or "NONE"), "NONE", "NONE"
        return tap, hold, dtap
    if isinstance(cell, str):
        return cell, "NONE", "NONE"
    return "NONE", "NONE", "NONE"


def cell_ttap(cell: Any) -> str:
    """Dreifach-Tipp-Aktion einer Taste (TTAPMAP). Sie wirkt nur mit Tap- und Doppel-Tipp-Aktion (wie in der Firmware):
    sonst "NONE"."""
    if not isinstance(cell, dict):
        return "NONE"
    tap, _hold, dtap = cell_actions(cell)
    if tap in ("", "NONE") or dtap in ("", "NONE"):
        return "NONE"
    ttap = cell.get("ttap", "NONE")
    return ttap if isinstance(ttap, str) and ttap != "" else "NONE"


def check_cell_ttap(cell: Any, where: str = "Taste") -> None:
    """Prüft das Feld "ttap": fehlt es oder ist null, gilt keine Aktion; sonst muss es ein Aktionscode (Text) sein.
    Ein ungültiger Code wird wie bei den anderen Aktionen vom Codegen zu 0; ein Nicht-Text wird abgelehnt."""
    if not isinstance(cell, dict) or "ttap" not in cell or cell["ttap"] is None:
        return
    if not isinstance(cell["ttap"], str):
        raise ValueError(f"Ungültige Dreifach-Tipp-Aktion für {where}: Aktionscode (Text) erwartet.")


def cell_all_actions(cell: Any) -> tuple[str, ...]:
    """Alle Aktionen einer Taste: Tap, Hold, Doppel-Tipp und Dreifach-Tipp (für die Prüfungen der Hälften)."""
    return (*cell_actions(cell), cell_ttap(cell))


def cell_hold_flavor(cell: Any, where: str = "Taste") -> int:
    """Eigene Hold-Tap-Variante einer Taste: 0 (holdTapMode der Hälfte) oder 1..3 (Modus + 1). Fehlt das Feld, gilt 0."""
    if not isinstance(cell, dict) or "holdFlavor" not in cell:
        return 0
    value = cell["holdFlavor"]
    if value is None:
        return 0
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"Ungültige Hold-Tap-Variante für {where}: Ganzzahl erwartet.")
    if not (0 <= value <= HOLD_FLAVOR_MAX):
        raise ValueError(f"Hold-Tap-Variante für {where} außerhalb von 0..{HOLD_FLAVOR_MAX}: {value}")
    return value


def cell_quick_tap(cell: Any, where: str = "Taste") -> int:
    """Eigener Quick-Tap-Term einer Taste als Firmwarewert: 0 (quickTapMs der Hälfte), 1 (aus) oder 10..500 ms.
    Im Konfig-Feld "quickTap" steht 0 für "aus" und 10..500 für ms; fehlt das Feld, gilt der Wert der Hälfte."""
    if not isinstance(cell, dict) or "quickTap" not in cell:
        return 0
    value = cell["quickTap"]
    if value is None:
        return 0
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"Ungültiger Quick-Tap-Term für {where}: Ganzzahl erwartet.")
    if value == 0:
        return QUICK_TAP_KEY_OFF
    if not (QUICK_TAP_KEY_MIN_MS <= value <= QUICK_TAP_KEY_MAX_MS):
        raise ValueError(f"Quick-Tap-Term für {where} außerhalb von 0 (aus) oder {QUICK_TAP_KEY_MIN_MS}..{QUICK_TAP_KEY_MAX_MS}: {value}")
    return value


def cell_tap_term(cell: Any, where: str = "Taste") -> int:
    """Eigener Tapping-Term einer Taste in ms: 0 (Wert der Hälfte) oder 100..500. Fehlt das Feld, gilt 0."""
    if not isinstance(cell, dict) or "tapTerm" not in cell:
        return 0
    value = cell["tapTerm"]
    if value is None:
        return 0
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"Ungültiger Tapping-Term für {where}: Ganzzahl erwartet.")
    lo, hi, _default = SETTINGS_RANGES["tappingTermMs"]
    if value != 0 and not (lo <= value <= hi):
        raise ValueError(f"Tapping-Term für {where} außerhalb von 0 oder {lo}..{hi}: {value}")
    return value


def generate_matrix_cpp(layers: list[Any], marker: str, var_name: str, pick: Callable[[Any], str]) -> str:
    lines = [
        f"// [[[START_{marker}]]]",
        f"uint16_t {var_name}[NUM_LAYERS][6][7] = {{"
    ]
    layer_names = [
        "Layer 0 (Base)",
        "Layer 1 (Nav & Arrows)",
        "Layer 2 (Symbols & Numbers)",
        "Layer 3 (Numpad)",
        "Layer 4 (Function / Media)",
        "Layer 5 (Media & Sound)",
        "Layer 6 (Shortcuts)",
        "Layer 7 (Custom / Gaming)"
    ]

    for l_idx in range(NUM_LAYERS):
        lines.append(f"  // {layer_names[l_idx]}")
        lines.append("  {")
        layer_data = layers[l_idx] if l_idx < len(layers) and isinstance(layers[l_idx], list) else []
        for r in range(NUM_ROWS):
            row_entries = []
            row = layer_data[r] if r < len(layer_data) and isinstance(layer_data[r], list) else []
            for c in range(NUM_COLS):
                val = pick(row[c]) if c < len(row) else "0"
                row_entries.append(val.ljust(16 if len(val) < 16 else len(val) + 1))
            comma = "," if r < NUM_ROWS - 1 else ""
            lines.append(f"    {{ {', '.join(row_entries)} }}{comma}")
        layer_comma = "," if l_idx < NUM_LAYERS - 1 else ""
        lines.append(f"  }}{layer_comma}\n")

    lines.append("};")
    lines.append(f"// [[[END_{marker}]]]")
    return "\n".join(lines)


def generate_holdmap_cpp(layers: Any) -> str:
    return generate_matrix_cpp(layers, "HOLDMAP", "HOLDMAP", lambda cell: code_to_cpp(cell_actions(cell)[1]))


def generate_dtapmap_cpp(layers: Any) -> str:
    return generate_matrix_cpp(layers, "DTAPMAP", "DTAPMAP", lambda cell: code_to_cpp(cell_actions(cell)[2]))


def generate_ttapmap_cpp(layers: Any) -> str:
    return generate_matrix_cpp(layers, "TTAPMAP", "TTAPMAP", lambda cell: code_to_cpp(cell_ttap(cell)))


def generate_holdflavor_cpp(layers: Any) -> str:
    return generate_matrix_cpp(layers, "HOLDFLAVORMAP", "HOLDFLAVORMAP", lambda cell: str(cell_hold_flavor(cell) if any(x != "NONE" for x in cell_actions(cell)[1:]) else 0))


def generate_quicktap_cpp(layers: Any) -> str:
    # Wirkt nur mit Halte-Aktion ohne Doppel-Tipp-Aktion (wie in der Firmware); sonst 0
    def value(cell: Any) -> str:
        _tap, hold, dtap = cell_actions(cell)
        return str(cell_quick_tap(cell) if hold != "NONE" and dtap == "NONE" else 0)
    return generate_matrix_cpp(layers, "QUICKTAPMAP", "QUICKTAPMAP", value)


def generate_tapterm_cpp(layers: Any) -> str:
    return generate_matrix_cpp(layers, "TAPTERMMAP", "TAPTERMMAP", lambda cell: str(cell_tap_term(cell) if any(x != "NONE" for x in cell_actions(cell)[1:]) else 0))


def generate_keymap_cpp(layers: Any) -> str:
    return generate_matrix_cpp(layers, "KEYMAP", "KEYMAP", lambda cell: code_to_cpp(cell_actions(cell)[0]))


def generate_layer_names_cpp(layer_names: Any) -> str:
    names = list(layer_names)[:NUM_LAYERS] if isinstance(layer_names, list) else []
    default_names = ["Base", "Nav & Pfeile", "Symbole", "Numpad", "Function", "Media", "Shortcuts", "Custom"]
    while len(names) < NUM_LAYERS:
        names.append(default_names[len(names)])
    escaped = [sanitize_name(n, default_names[i]) for i, n in enumerate(names)]
    lines = [
        "// [[[START_LAYER_NAMES]]]",
        "String layerNames[NUM_LAYERS] = {",
        f'  "{escaped[0]}", "{escaped[1]}", "{escaped[2]}", "{escaped[3]}",',
        f'  "{escaped[4]}", "{escaped[5]}", "{escaped[6]}", "{escaped[7]}"',
        "};",
        "// [[[END_LAYER_NAMES]]]"
    ]
    return "\n".join(lines)

def validate_combo_key(key: Any, field: str) -> tuple[int, int]:
    if not isinstance(key, dict):
        raise ValueError(f"Combo-Feld '{field}' fehlt oder ist ungültig.")
    r = validate_int(key.get("r"), 0, NUM_ROWS - 1, f"{field}.r")
    c = validate_int(key.get("c"), 0, NUM_COLS - 1, f"{field}.c")
    return r, c
