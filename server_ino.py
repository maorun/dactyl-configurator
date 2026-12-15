"""Generatoren für Combos, Key Pairs, Overrides, Leader, Makros und Einstellungen; rendert die .ino."""

import os
import re
import secrets
from typing import Any
from dactyl_actions import action_combo_deny_text, action_combo_key_press_only_text, action_has_own_combo_key_press_only_text, action_flag
from server_paths import INO_FILE
from server_cpp import (
    ABSENT_KEYS,
    DEFAULT_DEVICE_NAMES,
    KEY_TO_CPP,
    LEADER_MAX_KEYS,
    MACRO_MAX_PAUSE_MS,
    MACRO_REPEAT_MAX_COUNT,
    MACRO_STEP_TYPES,
    MAX_ALT_REPEATS,
    MAX_COMBOS,
    MAX_KEY_OVERRIDES,
    MAX_KEY_PAIRS,
    MAX_LEADER_SEQS,
    MAX_MACROS,
    MAX_MACRO_STEPS,
    NUM_COLS,
    NUM_ROWS,
    SETTINGS_RANGES,
    code_to_cpp,
    generate_dtapmap_cpp,
    generate_holdflavor_cpp,
    generate_holdmap_cpp,
    generate_keymap_cpp,
    generate_layer_names_cpp,
    generate_quicktap_cpp,
    generate_tapterm_cpp,
    generate_ttapmap_cpp,
    sanitize_name,
    validate_combo_key,
    validate_int,
)


COMBO_ALL_LAYERS = 0xFF

def validate_combo_layer_mask(value: Any) -> int:
    """Ebenenmaske einer Combo (Bit i = Ebene i). Fehlt sie (null), gilt die Combo auf allen Ebenen."""
    if value is None:
        return COMBO_ALL_LAYERS
    return validate_int(value, 1, COMBO_ALL_LAYERS, "layerMask")

COMBO_WINDOW_MIN = 10
COMBO_WINDOW_MAX = 500
COMBO_NO_KEY = 0xFF

def validate_combo_window(value: Any) -> int:
    """Eigenes Zeitfenster einer Combo in ms. Fehlt es (null), gilt comboTimeoutMs (Firmware: 0)."""
    if value is None:
        return 0
    return validate_int(value, COMBO_WINDOW_MIN, COMBO_WINDOW_MAX, "windowMs")

# Welche Aktion kein Combo-Ziel ist, nur der Master hat oder nur mit KEY_PRESS geht, steht als Flag in firmware/dactyl_right/actions.json

def combo_sides(cb: dict[str, Any]) -> tuple[str, str] | None:
    """Hälften einer Hälften-Combo (side1, side2) oder None bei einer normalen Combo. Beide Felder oder keines, "L"/"R", verschieden."""
    s1, s2 = cb.get("side1"), cb.get("side2")
    if s1 is None and s2 is None:
        return None
    if s1 not in ("L", "R") or s2 not in ("L", "R") or s1 == s2:
        raise ValueError("Combo: side1 und side2 müssen beide gesetzt sein, \"L\" oder \"R\" lauten und sich unterscheiden.")
    if cb.get("key3") is not None:
        raise ValueError("Combo: Eine Hälften-Combo hat keine dritte Taste.")
    return s1, s2

def generate_combos_cpp(combos: Any) -> str:
    if combos is None:
        combos = []
    if not isinstance(combos, list):
        raise ValueError("Ungültige Combos: Liste erwartet.")
    if len(combos) > MAX_COMBOS:
        raise ValueError(f"Zu viele Combos: maximal {MAX_COMBOS} erlaubt.")
    beh_map: dict[Any, int] = {"KEY_PRESS": 0, "MODIFIER_HOLD": 1, "LAYER_TOGGLE": 2}
    cb_entries: list[str] = []
    bilateral_entries: list[str] = []
    for cb in combos:
        if not isinstance(cb, dict):
            raise ValueError("Ungültiger Combo-Eintrag.")
        sides = combo_sides(cb)
        r1, c1 = validate_combo_key(cb.get("key1"), "key1")
        r2, c2 = validate_combo_key(cb.get("key2"), "key2")
        if sides and ((r1, c1) in ABSENT_KEYS[sides[0]] or (r2, c2) in ABSENT_KEYS[sides[1]]):
            raise ValueError("Combo: Eine Taste der Hälften-Combo existiert auf ihrer Hälfte nicht.")
        # Dritte Taste (optional): muss sich von den ersten beiden unterscheiden
        r3, c3 = COMBO_NO_KEY, COMBO_NO_KEY
        if cb.get("key3") is not None:
            r3, c3 = validate_combo_key(cb.get("key3"), "key3")
            if (r3, c3) in ((r1, c1), (r2, c2)):
                raise ValueError("Combo: Die dritte Taste muss sich von den ersten beiden unterscheiden.")
        window = validate_combo_window(cb.get("windowMs"))
        beh = beh_map.get(cb.get("behavior"), 0)
        action = cb.get("action", "0")
        act = code_to_cpp(action if isinstance(action, str) else "0")
        if act.startswith("(ACT_MACRO_BASE"):
            raise ValueError("Combos unterstützen keine Makros.")
        deny = action_combo_deny_text(act)
        if deny:
            raise ValueError(f"Combos unterstützen {deny}.")
        # Layer Lock geht nur mit KEY_PRESS (eigener Text comboKeyPressOnlyText in actions.json); Repeat und Alternate Repeat prüft nur die Firmware
        if beh != 0 and action_has_own_combo_key_press_only_text(act):
            raise ValueError(action_combo_key_press_only_text(act))
        # MODIFIER_HOLD hält einen Code 1..255; One-Shot, Caps Word und Repeat (> 0xFF) senden dort nichts
        if beh == 1 and action_flag(act, "comboNoModifierHold"):
            raise ValueError("Modifier Hold unterstützt keine One-Shot-, Caps-Word-, Repeat- oder Layer-Lock-Aktion.")
        # layerMask: Bit i = die Combo gilt auf Ebene i; fehlend = alle Ebenen
        mask = validate_combo_layer_mask(cb.get("layerMask"))
        # KeyCombo: r1, c1, r2, c2, behavior, action[, layerMask[, r3, c3, windowMs]]; ohne Zusatzwerte bleibt die Zeile wie bisher
        # Hälften-Combo: zusätzlich Flags (Bit 0 = Taste 1 links, Bit 1 = Taste 2 links); sie stehen hinter den normalen Combos
        if sides:
            flags = (1 if sides[0] == "L" else 0) | (2 if sides[1] == "L" else 0)
            extra = f", {mask}, {COMBO_NO_KEY}, {COMBO_NO_KEY}, {window}, {flags}"
        elif r3 != COMBO_NO_KEY or window:
            extra = f", {mask}, {r3}, {c3}, {window}"
        else:
            extra = "" if mask == COMBO_ALL_LAYERS else f", {mask}"
        (bilateral_entries if sides else cb_entries).append(f"  {{ {r1}, {c1}, {r2}, {c2}, {beh}, {act}{extra} }}")
    cb_entries = cb_entries + bilateral_entries
    lines = [
        "// [[[START_COMBOS]]]",
        f"uint8_t numCombos = {len(cb_entries)};",
        "KeyCombo userCombos[MAX_COMBOS] = {",
        ",\n".join(cb_entries) if cb_entries else "  { 0, 0, 0, 0, 0, 0 }",
        "};",
        "// [[[END_COMBOS]]]"
    ]
    return "\n".join(lines)

KEY_PAIR_ALLOWED_ACTIONS = {
    "MAC_GLOBE": "ACT_MAC_GLOBE",
    "MEDIA_BRIGHTNESS_UP": "ACT_MEDIA_BRIGHTNESS_UP",
    "MEDIA_BRIGHTNESS_DOWN": "ACT_MEDIA_BRIGHTNESS_DOWN",
    "MEDIA_MISSION_CONTROL": "ACT_MEDIA_MISSION_CONTROL",
    "MEDIA_LAUNCHPAD": "ACT_MEDIA_LAUNCHPAD",
    "MEDIA_PLAY_PAUSE": "ACT_MEDIA_PLAY_PAUSE",
    "MEDIA_MUTE": "ACT_MEDIA_MUTE",
    "MEDIA_VOLUME_UP": "ACT_MEDIA_VOLUME_UP",
    "MEDIA_VOLUME_DOWN": "ACT_MEDIA_VOLUME_DOWN",
    "MEDIA_NEXT_TRACK": "ACT_MEDIA_NEXT_TRACK",
    "MEDIA_PREVIOUS_TRACK": "ACT_MEDIA_PREVIOUS_TRACK",
    "MEDIA_STOP": "ACT_MEDIA_STOP",
    "MOUSE_LEFT": "ACT_MOUSE_LEFT",
    "MOUSE_RIGHT": "ACT_MOUSE_RIGHT",
    "MOUSE_MIDDLE": "ACT_MOUSE_MIDDLE",
    "MOUSE_WHEEL_UP": "ACT_MOUSE_WHEEL_UP",
    "MOUSE_WHEEL_DOWN": "ACT_MOUSE_WHEEL_DOWN",
    "ACT_MOUSE_LEFT": "ACT_MOUSE_LEFT",
    "ACT_MOUSE_RIGHT": "ACT_MOUSE_RIGHT",
    "ACT_MOUSE_MIDDLE": "ACT_MOUSE_MIDDLE",
    "ACT_MOUSE_WHEEL_UP": "ACT_MOUSE_WHEEL_UP",
    "ACT_MOUSE_WHEEL_DOWN": "ACT_MOUSE_WHEEL_DOWN",
    "MOUSE_WHEEL_LEFT": "ACT_MOUSE_WHEEL_LEFT",
    "MOUSE_WHEEL_RIGHT": "ACT_MOUSE_WHEEL_RIGHT",
    "ACT_MOUSE_WHEEL_LEFT": "ACT_MOUSE_WHEEL_LEFT",
    "ACT_MOUSE_WHEEL_RIGHT": "ACT_MOUSE_WHEEL_RIGHT",
}

# Consumer-Aktionen (Media, Globe, Systemtasten): im Makro-Schritt steht die Aktion in ms, code ist 0
MACRO_CONSUMER_CPP = {
    "MAC_GLOBE": "ACT_MAC_GLOBE",
    "MEDIA_PLAY_PAUSE": "ACT_MEDIA_PLAY_PAUSE",
    "MEDIA_MUTE": "ACT_MEDIA_MUTE",
    "MEDIA_VOLUME_UP": "ACT_MEDIA_VOLUME_UP",
    "MEDIA_VOLUME_DOWN": "ACT_MEDIA_VOLUME_DOWN",
    "MEDIA_NEXT_TRACK": "ACT_MEDIA_NEXT_TRACK",
    "MEDIA_PREVIOUS_TRACK": "ACT_MEDIA_PREVIOUS_TRACK",
    "MEDIA_STOP": "ACT_MEDIA_STOP",
    "MEDIA_BRIGHTNESS_UP": "ACT_MEDIA_BRIGHTNESS_UP",
    "MEDIA_BRIGHTNESS_DOWN": "ACT_MEDIA_BRIGHTNESS_DOWN",
    "MEDIA_MISSION_CONTROL": "ACT_MEDIA_MISSION_CONTROL",
    "MEDIA_LAUNCHPAD": "ACT_MEDIA_LAUNCHPAD",
}

def standard_key_member_cpp(code: Any, field: str, err_msg: str | None = None) -> str:
    """Ein Tastatur-Code 1..255 (normale Taste oder Modifier)."""
    if not isinstance(code, str) or code in ("", "NONE", "0"):
        raise ValueError(f"Feld '{field}' fehlt." if err_msg is None else err_msg)
    invalid = ValueError(f"Feld '{field}' muss eine normale Taste oder ein Modifier sein." if err_msg is None else err_msg)
    m = re.match(r"^KEY_(\d+)$", code)
    # KEY_0 .. KEY_9 sind die Zifferntasten (KEY_TO_CPP), keine Zahlenwerte
    if m and code not in KEY_TO_CPP:
        if not 1 <= int(m.group(1)) <= 0xFF:
            raise invalid
        # Dezimal ausgeben: eine führende Null wäre in C++ ein Oktal-Literal (KEY_0200 ergäbe 0x80, einen Modifier)
        return str(int(m.group(1)))
    if code not in KEY_TO_CPP and len(code) != 1:
        raise invalid
    cpp = code_to_cpp(code)
    if cpp == "0" or cpp.startswith("ACT_") or cpp.startswith("(ACT_"):
        raise invalid
    return cpp

def key_pair_member_cpp(code: Any, field: str) -> str:
    """Ein Tastenpaar-Mitglied: Tastatur-Code 1..255 oder HID-Aktion (Media, Globe, Maus)."""
    if not isinstance(code, str) or code in ("", "NONE", "0"):
        raise ValueError(f"Tastenpaar-Feld '{field}' fehlt.")
    if code in KEY_PAIR_ALLOWED_ACTIONS:
        return KEY_PAIR_ALLOWED_ACTIONS[code]
    return standard_key_member_cpp(code, field, f"Tastenpaar-Feld '{field}' muss eine Tastatur- oder HID-Aktion sein.")

# Modifier-Klassen einer Überschreibung (wie KEY_OVERRIDE_MOD_* in DactylKeyOverride.h)
KEY_OVERRIDE_MODS = {"ctrl": 1, "shift": 2, "alt": 4, "gui": 8}
KEY_OVERRIDE_STRICT = 16  # Bit 4 in mods: keine weiteren Modifier dürfen gehalten sein
# Modifier-Codes 0x80..0x87 dürfen weder Taste noch Ersatz sein
MODIFIER_CPP_NAMES = {
    "KEY_LEFT_CTRL", "KEY_LEFT_SHIFT", "KEY_LEFT_ALT", "KEY_LEFT_GUI",
    "KEY_RIGHT_CTRL", "KEY_RIGHT_SHIFT", "KEY_RIGHT_ALT", "KEY_RIGHT_GUI",
}

def key_override_mods_value(mods: Any) -> int:
    """Modifier-Klassen als Liste (["shift", "ctrl"]) -> Bitmaske 1..15."""
    if not isinstance(mods, list) or not mods:
        raise ValueError("Tasten-Überschreibung: 'mods' braucht mindestens einen Modifier.")
    value = 0
    for m in mods:
        if not isinstance(m, str) or m not in KEY_OVERRIDE_MODS:
            raise ValueError("Tasten-Überschreibung: Modifier muss ctrl, shift, alt oder gui sein.")
        value |= KEY_OVERRIDE_MODS[m]
    return value

def key_override_member_cpp(code: Any, field: str, feature: str = "Tasten-Überschreibung") -> str:
    """Taste oder Ersatz einer Überschreibung oder Leader-Sequenz: normale Taste 1..255, kein Modifier."""
    cpp = standard_key_member_cpp(code, field, f"{feature}: '{field}' muss eine normale Taste sein.")
    if cpp in MODIFIER_CPP_NAMES or (cpp.isdigit() and 0x80 <= int(cpp) <= 0x87):
        raise ValueError(f"{feature}: '{field}' darf kein Modifier sein.")
    return cpp

def generate_key_overrides_cpp(overrides: Any) -> str:
    if overrides is None:
        overrides = []
    if not isinstance(overrides, list):
        raise ValueError("Ungültige Tasten-Überschreibungen: Liste erwartet.")
    if len(overrides) > MAX_KEY_OVERRIDES:
        raise ValueError(f"Zu viele Tasten-Überschreibungen: maximal {MAX_KEY_OVERRIDES} erlaubt.")
    entries = []
    for o in overrides:
        if not isinstance(o, dict):
            raise ValueError("Ungültiger Eintrag einer Tasten-Überschreibung.")
        # layerMask: Bit i = die Überschreibung gilt auf Ebene i; fehlend = alle Ebenen
        mask = validate_combo_layer_mask(o.get("layerMask"))
        strict = o.get("strict")
        if strict is not None and not isinstance(strict, bool):
            raise ValueError("Tasten-Überschreibung: 'strict' muss true oder false sein.")
        mods_value = key_override_mods_value(o.get('mods')) | (KEY_OVERRIDE_STRICT if strict else 0)
        entries.append(f"  {{ {mods_value}, {key_override_member_cpp(o.get('key'), 'key')}, "
                       f"{key_override_member_cpp(o.get('replacement'), 'replacement')}, {mask} }}")
    lines = [
        "// [[[START_KEY_OVERRIDES]]]",
        f"uint8_t numKeyOverrides = {len(entries)};",
        "KeyOverride userKeyOverrides[MAX_KEY_OVERRIDES] = {",
        ",\n".join(entries) if entries else "  { 0, 0, 0, 0xFF }",
        "};",
        "// [[[END_KEY_OVERRIDES]]]"
    ]
    return "\n".join(lines)

def leader_action_cpp(code: Any) -> str:
    """Aktion einer Leader-Sequenz: normale Taste (kein Modifier), Tastenpaar PAIR_n oder Makro MACRO_n."""
    if isinstance(code, str) and re.match(r"^(PAIR|MACRO)_\d{1,2}$", code):
        cpp = code_to_cpp(code)
        if cpp == "0":
            raise ValueError(f"Leader-Sequenz: ungültige Aktion '{code}'.")
        return cpp
    return key_override_member_cpp(code, "action", "Leader-Sequenz")

_KEYCODE_VALUES = None

def keycode_values() -> dict[str, int]:
    """Namen und Werte aus DactylKeycodes.h (KEY_RETURN = 0xB0, ...); leer, wenn die Datei fehlt."""
    global _KEYCODE_VALUES
    if _KEYCODE_VALUES is None:
        values = {}
        try:
            path = os.path.join(os.path.dirname(INO_FILE), "DactylKeycodes.h")
            with open(path, encoding="utf-8") as f:
                for m in re.finditer(r"const\s+uint8_t\s+(KEY_[A-Z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\s*;", f.read()):
                    values[m.group(1)] = int(m.group(2), 0)
        except OSError:
            pass
        # Nur ein vollständiges Ergebnis merken: eine fehlende Datei beim ersten Aufruf soll nicht dauerhaft wirken
        if values:
            _KEYCODE_VALUES = values
        else:
            return values
    return _KEYCODE_VALUES

def leader_key_identity(cpp: str) -> Any:
    """Zahlenwert einer Taste aus ihrem C++-Ausdruck (Zahl, Name oder Zeichen-Literal)."""
    if cpp.isdigit():
        return int(cpp)
    if cpp in keycode_values():
        return keycode_values()[cpp]
    if cpp.startswith("'") and cpp.endswith("'"):
        body = cpp[1:-1]
        if body in ("\\'", "\\\\"):
            return ord(body[1])
        if len(body) == 1:
            return ord(body)
    # Ein Name ohne Zahlenwert (DactylKeycodes.h fehlt): nicht auf den Text zurückfallen, KEY_RETURN und 176 wären ungleich
    raise ValueError(f"Leader-Sequenz: Taste '{cpp}' hat keinen bekannten Zahlenwert.")

def generate_leader_cpp(sequences: Any) -> str:
    if sequences is None:
        sequences = []
    if not isinstance(sequences, list):
        raise ValueError("Ungültige Leader-Sequenzen: Liste erwartet.")
    if len(sequences) > MAX_LEADER_SEQS:
        raise ValueError(f"Zu viele Leader-Sequenzen: maximal {MAX_LEADER_SEQS} erlaubt.")
    entries = []
    seen = set()
    for q in sequences:
        if not isinstance(q, dict):
            raise ValueError("Ungültiger Eintrag einer Leader-Sequenz.")
        keys = q.get("keys")
        if not isinstance(keys, list) or not 1 <= len(keys) <= LEADER_MAX_KEYS:
            raise ValueError(f"Leader-Sequenz: 1..{LEADER_MAX_KEYS} Tasten erwartet.")
        key_cpp = [key_override_member_cpp(k, "keys", "Leader-Sequenz") for k in keys]
        # Gleiche Taste, andere Schreibweise (KEY_97 und "a"): nach dem Zahlenwert vergleichen
        ident = tuple(leader_key_identity(k) for k in key_cpp)
        if ident in seen:
            raise ValueError("Zwei Leader-Sequenzen haben dieselben Tasten.")
        seen.add(ident)
        key_cpp += ["0"] * (LEADER_MAX_KEYS - len(key_cpp))
        entries.append(f"  {{ {{{', '.join(key_cpp)}}}, {leader_action_cpp(q.get('action'))} }}")
    lines = [
        "// [[[START_LEADER]]]",
        f"uint8_t numLeaderSeqs = {len(entries)};",
        "LeaderSeq userLeaderSeqs[MAX_LEADER_SEQS] = {",
        ",\n".join(entries) if entries else "  { {0, 0, 0, 0}, 0 }",
        "};",
        "// [[[END_LEADER]]]"
    ]
    return "\n".join(lines)

def generate_alt_repeats_cpp(entries: Any) -> str:
    """Eigene Alternate-Repeat-Paare { key, alt }: Tastaturcodes 1..255; derselbe Auslöser nur einmal."""
    if entries is None:
        entries = []
    if not isinstance(entries, list):
        raise ValueError("Ungültige Alt-Repeat-Paare: Liste erwartet.")
    if len(entries) > MAX_ALT_REPEATS:
        raise ValueError(f"Zu viele Alt-Repeat-Paare: maximal {MAX_ALT_REPEATS} erlaubt.")
    lines_cpp = []
    seen = set()
    for e in entries:
        if not isinstance(e, dict):
            raise ValueError("Ungültiger Eintrag eines Alt-Repeat-Paars.")
        key_cpp = standard_key_member_cpp(e.get("key"), "key", "Alt-Repeat-Paar: 'key' muss eine normale Taste sein.")
        alt_cpp = standard_key_member_cpp(e.get("alt"), "alt", "Alt-Repeat-Paar: 'alt' muss eine normale Taste sein.")
        ident = leader_key_identity(key_cpp)
        if ident == leader_key_identity(alt_cpp):
            raise ValueError("Alt-Repeat-Paar: 'key' und 'alt' müssen verschieden sein.")
        if ident in seen:
            raise ValueError("Zwei Alt-Repeat-Paare haben dieselbe Taste.")
        seen.add(ident)
        lines_cpp.append(f"  {{ {key_cpp}, {alt_cpp} }}")
    lines = [
        "// [[[START_ALT_REPEATS]]]",
        f"uint8_t numAltRepeats = {len(lines_cpp)};",
        "AltRepeatPair userAltRepeats[MAX_ALT_REPEATS] = {",
        ",\n".join(lines_cpp) if lines_cpp else "  { 0, 0 }",
        "};",
        "// [[[END_ALT_REPEATS]]]"
    ]
    return "\n".join(lines)

def generate_key_pairs_cpp(pairs: Any) -> str:
    if pairs is None:
        pairs = []
    if not isinstance(pairs, list):
        raise ValueError("Ungültige Tastenpaare: Liste erwartet.")
    if len(pairs) > MAX_KEY_PAIRS:
        raise ValueError(f"Zu viele Tastenpaare: maximal {MAX_KEY_PAIRS} erlaubt.")
    entries = []
    for p in pairs:
        if not isinstance(p, dict):
            raise ValueError("Ungültiger Tastenpaar-Eintrag.")
        entries.append(f"  {{ {key_pair_member_cpp(p.get('first'), 'first')}, {key_pair_member_cpp(p.get('second'), 'second')} }}")
    lines = [
        "// [[[START_KEY_PAIRS]]]",
        f"uint8_t numKeyPairs = {len(entries)};",
        "KeyPair userKeyPairs[MAX_KEY_PAIRS] = {",
        ",\n".join(entries) if entries else "  { 0, 0 }",
        "};",
        "// [[[END_KEY_PAIRS]]]"
    ]
    return "\n".join(lines)

def macro_step_cpp(step: Any, label: str, steps: list[Any] | None = None, pos: int = 0) -> str:
    """Ein Makro-Schritt: tap/down/up mit Tastatur-Code 1..255 oder einer Consumer-Taste (code 0, Aktion in ms),
    pause mit ms 1..MACRO_MAX_PAUSE_MS, repeat mit stepsBack 1..MAX_MACRO_STEPS-1 und count 1..MACRO_REPEAT_MAX_COUNT.
    repeat spielt die letzten stepsBack Schritte count weitere Male: der Ausschnitt liegt im Makro (stepsBack <= pos)
    und enthält keinen weiteren repeat (keine Schachtelung)."""
    if not isinstance(step, dict) or step.get("type") not in MACRO_STEP_TYPES:
        raise ValueError(f"{label}: Typ tap, down, up, pause oder repeat erwartet.")
    step_type = step["type"]
    if step_type == "pause":
        ms = validate_int(step.get("ms"), 1, MACRO_MAX_PAUSE_MS, f"{label} ms")
        return f"{{ {MACRO_STEP_TYPES[step_type]}, 0, {ms} }}"
    if step_type == "repeat":
        count = validate_int(step.get("count"), 1, MACRO_REPEAT_MAX_COUNT, f"{label} count")
        back = validate_int(step.get("stepsBack"), 1, MAX_MACRO_STEPS - 1, f"{label} stepsBack")
        if back > pos:
            raise ValueError(f"{label}: stepsBack {back} reicht über den Anfang des Makros hinaus.")
        if any(isinstance(prev, dict) and prev.get("type") == "repeat" for prev in (steps or [])[pos - back:pos]):
            raise ValueError(f"{label}: Der wiederholte Ausschnitt darf keinen repeat-Schritt enthalten.")
        return f"{{ {MACRO_STEP_TYPES[step_type]}, {back}, {count} }}"
    code = step.get("code")
    if isinstance(code, str) and code in MACRO_CONSUMER_CPP:
        return f"{{ {MACRO_STEP_TYPES[step_type]}, 0, {MACRO_CONSUMER_CPP[code]} }}"
    return f"{{ {MACRO_STEP_TYPES[step_type]}, {standard_key_member_cpp(code, f'{label} code')}, 0 }}"

def generate_macros_cpp(macros: Any) -> str:
    if macros is None:
        macros = []
    if not isinstance(macros, list):
        raise ValueError("Ungültige Makros: Liste erwartet.")
    if len(macros) > MAX_MACROS:
        raise ValueError(f"Zu viele Makros: maximal {MAX_MACROS} erlaubt.")
    lengths = []
    repeats = []
    rows = []
    for m_idx, macro in enumerate(macros):
        if not isinstance(macro, dict) or not isinstance(macro.get("steps"), list):
            raise ValueError(f"Ungültiges Makro {m_idx}: Objekt mit 'steps'-Liste erwartet.")
        steps = macro["steps"]
        if len(steps) > MAX_MACRO_STEPS:
            raise ValueError(f"Makro {m_idx}: maximal {MAX_MACRO_STEPS} Schritte erlaubt.")
        if macro.get("repeat") is not None and not isinstance(macro["repeat"], bool):
            raise ValueError(f"Makro {m_idx}: 'repeat' muss true oder false sein.")
        repeats.append("true" if macro.get("repeat") else "false")
        lengths.append(str(len(steps)))
        cells = [macro_step_cpp(st, f"Makro {m_idx} Schritt {s_idx}", steps, s_idx) for s_idx, st in enumerate(steps)]
        rows.append("  { " + (", ".join(cells) if cells else "{ 0, 0, 0 }") + " }")
    lines = [
        "// [[[START_MACROS]]]",
        f"uint8_t numMacros = {len(macros)};",
        "uint8_t macroLengths[MAX_MACROS] = { " + (", ".join(lengths) if lengths else "0") + " };",
        "bool userMacroRepeat[MAX_MACROS] = { " + (", ".join(repeats) if repeats else "false") + " };",
        "MacroStep userMacros[MAX_MACROS][MAX_MACRO_STEPS] = {",
        ",\n".join(rows) if rows else "  { { 0, 0, 0 } }",
        "};",
        "// [[[END_MACROS]]]"
    ]
    return "\n".join(lines)

TRI_LAYER_MAX_RULES = 2


def validate_tri_layers(value: Any) -> Any:
    """Prüft die Tri-Layer-Regeln {a, b, target}: höchstens 2, Ebenen 1..7, a != b, target weder a noch b."""
    if value is None:
        return []
    if not isinstance(value, list):
        raise ValueError("Ungültiger Wert für 'triLayers': Liste erwartet.")
    if len(value) > TRI_LAYER_MAX_RULES:
        raise ValueError(f"Zu viele Tri-Layer-Regeln: höchstens {TRI_LAYER_MAX_RULES}.")
    rules = []
    for i, rule in enumerate(value):
        if not isinstance(rule, dict):
            raise ValueError(f"Tri-Layer-Regel {i + 1}: Objekt erwartet.")
        a = validate_int(rule.get("a"), 1, 7, f"triLayers[{i}].a")
        b = validate_int(rule.get("b"), 1, 7, f"triLayers[{i}].b")
        t = validate_int(rule.get("target"), 1, 7, f"triLayers[{i}].target")
        if a == b:
            raise ValueError(f"Tri-Layer-Regel {i + 1}: a und b müssen verschiedene Ebenen sein.")
        if t in (a, b):
            raise ValueError(f"Tri-Layer-Regel {i + 1}: Das Ziel darf weder a noch b sein.")
        rules.append((a, b, t))
    return rules


def validate_chordal_ex(value: Any) -> Any:
    """Chordal-Hold-Ausnahmen: Hex-String (1..16 Ziffern, Bit r * 7 + c) oder fehlend/None (= 0). Bits außerhalb der Matrix sind ungültig."""
    if value is None or value == "":
        return 0
    if not isinstance(value, str) or not re.fullmatch(r"[0-9a-fA-F]{1,16}", value):
        raise ValueError("chordalHoldExclusions must be a hex string up to 16 characters")
    mask = int(value, 16)
    if mask >> (NUM_ROWS * NUM_COLS):
        raise ValueError("Ungültige Chordal-Hold-Ausnahmen: Bits außerhalb der Matrix.")
    return mask


def generate_settings_cpp(settings: Any, side: str = "R") -> str:
    if settings is None:
        settings = {}
    if not isinstance(settings, dict):
        raise ValueError("Ungültige Einstellungen: Objekt erwartet.")
    default_name = DEFAULT_DEVICE_NAMES[side]
    dev_name = sanitize_name(settings.get("deviceName", default_name), default_name)
    values = {}
    for field, (lo, hi, default) in SETTINGS_RANGES.items():
        values[field] = validate_int(settings.get(field, default), lo, hi, field)
    if 0 < values["oneShotTimeoutMs"] < 500:
        raise ValueError("Ungültiger Wert für oneShotTimeoutMs: 0 oder 500 bis 10000 erwartet.")
    if 7 < values["autoMouseLayer"] < 255:
        raise ValueError("Ungültiger Wert für autoMouseLayer: 0 bis 7 oder 255 (aus) erwartet.")
    if 0 < values["layerTimeoutMs"] < 1000:
        raise ValueError("Ungültiger Wert für layerTimeoutMs: 0 oder 1000 bis 60000 erwartet.")
    chordal_ex = validate_chordal_ex(settings.get("chordalHoldExclusions"))
    tri_rules = validate_tri_layers(settings.get("triLayers"))
    tri_flat = [str(v) for rule in tri_rules for v in rule]
    tri_flat += ["0"] * (TRI_LAYER_MAX_RULES * 3 - len(tri_flat))
    lines = [
        "// [[[START_SETTINGS]]]",
        f'String deviceName = "{dev_name}";',
        f'uint8_t debounceMs = {values["debounceMs"]};',
        f'uint8_t debounceMode = {values["debounceMode"]};',
        f'uint16_t comboTimeoutMs = {values["comboTimeoutMs"]};',
        f'uint16_t tappingTermMs = {values["tappingTermMs"]};',
        f'uint16_t quickTapMs = {values["quickTapMs"]};',
        f'uint16_t requirePriorIdleMs = {values["requirePriorIdleMs"]};',
        f'uint8_t chordalHold = {values["chordalHold"]};',
        f'uint64_t chordalHoldExclusions = 0x{chordal_ex:016X}ULL; // Bit (r * NUM_COLS + c): Taste von chordalHold ausgenommen (NVS "chordal_ex")',
        f'uint8_t retroTap = {values["retroTap"]};',
        f'uint8_t numWordLayer = {values["numWordLayer"]};',
        f'uint8_t bootLayer = {values["bootLayer"]};',
        f'uint8_t autoShift = {values["autoShift"]};',
        f'uint16_t autoShiftMs = {values["autoShiftMs"]};',
        f'uint16_t leaderTimeoutMs = {values["leaderTimeoutMs"]};',
        f'uint16_t oneShotTimeoutMs = {values["oneShotTimeoutMs"]};',
        f'uint16_t layerTimeoutMs = {values["layerTimeoutMs"]};',
        f'uint8_t layerLockTimeoutMinutes = {values["layerLockTimeoutMinutes"]};',
        f'uint8_t autoMouseLayer = {values["autoMouseLayer"]};',
        f'uint16_t mouseTimeoutMs = {values["mouseTimeoutMs"]};',
        f'uint8_t mouseMaxStep = {values["mouseMaxStep"]};',
        f'uint16_t mouseAccelMs = {values["mouseAccelMs"]};',
        f'uint8_t holdTapMode = {values["holdTapMode"]};',
        f'uint8_t triLayerRules[{TRI_LAYER_MAX_RULES * 3}] = {{ {", ".join(tri_flat)} }};',
        f"uint8_t numTriLayers = {len(tri_rules)};",
        f'uint8_t capsLedEnabled = {values["capsLed"]};',
        f'uint32_t standbyTimeoutMinutes = {values["standbyTimeoutMinutes"]};',
        f'uint32_t deepSleepTimeoutMinutes = {values["sleepTimeoutMinutes"]};',
        "// [[[END_SETTINGS]]]"
    ]
    return "\n".join(lines)

def replace_marked_block(content: str, marker: str, replacement: str, required: bool = False) -> str:
    pattern = rf"// \[\[\[START_{marker}\]\]\].*?// \[\[\[END_{marker}\]\]\]"
    if not re.search(pattern, content, re.DOTALL):
        if required:
            raise ValueError(f"Markierungen // [[[START_{marker}]]] ... // [[[END_{marker}]]] fehlen in der Firmware-Datei!")
        return content
    # Lambda statt Ersatz-String: re.sub würde sonst Backslash-Sequenzen ('\\\\' -> '\\') interpretieren
    return re.sub(pattern, lambda _m: replacement, content, count=1, flags=re.DOTALL)

def generate_defaults_id_cpp(defaults_id: int) -> str:
    return "\n".join([
        "// [[[START_DEFAULTS_ID]]]",
        f"#define KEYMAP_DEFAULTS_ID {int(defaults_id)}UL",
        "// [[[END_DEFAULTS_ID]]]",
    ])

def new_defaults_id() -> int:
    """Neue, nie 0 werdende Kennung pro Flash aus der App (0 ist für den Repository-Stand reserviert)."""
    return secrets.randbelow(0xFFFFFFFF) + 1

def render_ino_content(content: str, config: dict[str, Any], defaults_id: int | None = None, side: str = "R") -> str:
    """Erzeugt den neuen .ino-Inhalt vollständig im Speicher (wirft ValueError bei ungültiger Konfiguration)."""
    layers = config.get("layers")
    content = replace_marked_block(content, "KEYMAP", generate_keymap_cpp(layers), required=True)
    content = replace_marked_block(content, "HOLDMAP", generate_holdmap_cpp(layers), required=True)
    content = replace_marked_block(content, "DTAPMAP", generate_dtapmap_cpp(layers), required=True)
    # Ältere Vorlagen ohne Block bleiben gültig (keine Dreifach-Tipp-Aktion, kein eigener Term)
    content = replace_marked_block(content, "TTAPMAP", generate_ttapmap_cpp(layers))
    content = replace_marked_block(content, "TAPTERMMAP", generate_tapterm_cpp(layers))
    content = replace_marked_block(content, "HOLDFLAVORMAP", generate_holdflavor_cpp(layers))
    content = replace_marked_block(content, "QUICKTAPMAP", generate_quicktap_cpp(layers))
    if defaults_id is not None:
        content = replace_marked_block(content, "DEFAULTS_ID", generate_defaults_id_cpp(defaults_id), required=True)
    if config.get("layerNames"):
        content = replace_marked_block(content, "LAYER_NAMES", generate_layer_names_cpp(config.get("layerNames")))
    if "combos" in config:
        content = replace_marked_block(content, "COMBOS", generate_combos_cpp(config.get("combos")))
    if "keyPairs" in config:
        content = replace_marked_block(content, "KEY_PAIRS", generate_key_pairs_cpp(config.get("keyPairs")))
    # Nur der Master trägt Überschreibungen; der linken Vorlage fehlt der Block
    if "altRepeats" in config:
        content = replace_marked_block(content, "ALT_REPEATS", generate_alt_repeats_cpp(config.get("altRepeats")))
    if "leaderSequences" in config:
        content = replace_marked_block(content, "LEADER", generate_leader_cpp(config.get("leaderSequences")))
    if "keyOverrides" in config and side == "R":
        content = replace_marked_block(content, "KEY_OVERRIDES", generate_key_overrides_cpp(config.get("keyOverrides")))
    if "macros" in config:
        content = replace_marked_block(content, "MACROS", generate_macros_cpp(config.get("macros")))
    if "settings" in config:
        content = replace_marked_block(content, "SETTINGS", generate_settings_cpp(config.get("settings"), side))
    return content
