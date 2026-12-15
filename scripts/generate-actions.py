#!/usr/bin/env python3
"""Erzeugt aus firmware/dactyl_right/actions.json die Aktionstabellen aller drei Programmteile.

Ausgabe: firmware/dactyl_right/DactylActions.h, js/actions.js, dactyl_actions.py.
`--check` schreibt nichts und endet mit Code 1, wenn eine erzeugte Datei vom Ergebnis eines neuen Laufs abweicht.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TABLE = os.path.join(ROOT, "firmware", "dactyl_right", "actions.json")
OUT_H = os.path.join(ROOT, "firmware", "dactyl_right", "DactylActions.h")
OUT_JS = os.path.join(ROOT, "js", "actions.js")
OUT_PY = os.path.join(ROOT, "dactyl_actions.py")

# Bit je Flag in DactylActions.h; comboAllowed ist invertiert gespeichert (0 = erlaubt), damit unbekannte Codes erlaubt bleiben
FLAG_BITS = [
    ("comboDenied", 0x01),
    ("masterOnly", 0x02),
    ("leaderAborts", 0x04),
    ("repeatable", 0x08),
    ("numWordKeeps", 0x10),
    ("comboKeyPressOnly", 0x20),
    ("comboNoModifierHold", 0x40),
]
KNOWN_FLAGS = {"comboAllowed", "masterOnly", "leaderAborts", "repeatable", "numWordKeeps", "comboKeyPressOnly", "comboNoModifierHold"}
KNOWN_KEYS = {"name", "prefix", "first", "count", "code", "groups", "flags", "actAlias", "baseDefine", "countDefine",
              "inKeyTable", "masterOnlyText", "comboDenyText", "comboKeyPressOnlyText"}
NAME_RE = re.compile(r"^[A-Z][A-Z0-9_]*$")
GROUP_RE = re.compile(r"^[A-Z][A-Za-z0-9]*$")


def load_table(path=TABLE):
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    if data.get("version") != 1:
        raise ValueError("actions.json: version 1 erwartet")
    entries = []
    for row in data["actions"]:
        unknown = set(row) - KNOWN_KEYS
        if unknown:
            raise ValueError(f"actions.json: unbekannte Felder {sorted(unknown)} in {row}")
        flags = row.get("flags", {})
        bad = set(flags) - KNOWN_FLAGS
        if bad:
            raise ValueError(f"actions.json: unbekannte Flags {sorted(bad)} in {row}")
        code = int(row["code"], 16)
        count = row.get("count")
        if (count is not None) == ("name" in row):
            raise ValueError(f"actions.json: genau eines von name oder count: {row}")
        indexed = bool(row.get("countDefine"))
        if count is None:
            members = [(row["name"], code)]
        else:
            members = [(f"{row['prefix']}{row.get('first', 0) + i}", code + i) for i in range(count)]
        if row.get("masterOnlyText") and not flags.get("masterOnly"):
            raise ValueError(f"actions.json: masterOnlyText ohne masterOnly: {row}")
        if flags.get("masterOnly") and not row.get("masterOnlyText"):
            raise ValueError(f"actions.json: masterOnly braucht masterOnlyText: {row}")
        if flags.get("comboAllowed") is False and not row.get("comboDenyText"):
            raise ValueError(f"actions.json: comboAllowed false braucht comboDenyText: {row}")
        for i, (name, c) in enumerate(members):
            if not NAME_RE.match(name):
                raise ValueError(f"actions.json: ungueltiger Name {name}")
            cpp = f"({row['baseDefine']} + {i})" if indexed else f"ACT_{name}"
            entries.append({"name": name, "code": c, "cpp": cpp, "row": row, "inKeyTable": row.get("inKeyTable", True),
                            "actAlias": bool(row.get("actAlias"))})
        for g in row.get("groups", []):
            if not GROUP_RE.match(g):
                raise ValueError(f"actions.json: ungueltige Gruppe {g}")
    seen_code, seen_name = {}, {}
    for e in entries:
        if e["code"] in seen_code:
            raise ValueError(f"actions.json: Code 0x{e['code']:03X} doppelt ({seen_code[e['code']]}, {e['name']})")
        if e["name"] in seen_name:
            raise ValueError(f"actions.json: Name {e['name']} doppelt")
        seen_code[e["code"]] = e["name"]
        seen_name[e["name"]] = e["code"]
        if e["code"] < 0x100:
            raise ValueError(f"actions.json: {e['name']} liegt unter 0x100 (Tastencodes stehen nicht in der Tabelle)")
    entries.sort(key=lambda e: e["code"])
    return entries


def flag_mask(row):
    f = row.get("flags", {})
    mask = 0
    for name, bit in FLAG_BITS:
        if name == "comboDenied":
            on = f.get("comboAllowed", True) is False
        else:
            on = bool(f.get(name))
        if on:
            mask |= bit
    return mask


def ranges(entries, pred):
    """Zusammenhaengende Codebereiche (first, last) der Eintraege, die pred erfuellen."""
    out = []
    for e in entries:
        if not pred(e):
            continue
        if out and out[-1][1] + 1 == e["code"]:
            out[-1][1] = e["code"]
        else:
            out.append([e["code"], e["code"]])
    return [tuple(r) for r in out]


def all_groups(entries):
    names = []
    for e in entries:
        for g in e["row"].get("groups", []):
            if g not in names:
                names.append(g)
    return names


HEADER = "GENERIERT von scripts/generate-actions.py aus firmware/dactyl_right/actions.json. Nicht von Hand aendern."


def render_h(entries):
    L = ["#pragma once", f"// {HEADER}", "/*",
         " * DactylActions.h: Flags und Gruppen aller Aktionscodes (Combo erlaubt, nur Master, bricht Leader ab,",
         " * wiederholbar, laesst Num Word offen). Die Codewerte stehen in DactylCommon.h; die static_asserts unten",
         " * pruefen sie gegen die Tabelle. Wird am Ende von DactylCommon.h eingebunden.",
         " */", "#include <stdint.h>", ""]
    for name, bit in FLAG_BITS:
        L.append(f"#define ACTION_FLAG_{re.sub(r'(?<!^)(?=[A-Z])', '_', name).upper()} 0x{bit:02X}")
    L += ["", "struct ActionRange {", "  uint16_t first;", "  uint16_t last;", "  uint8_t flags;", "};", "",
          "static const ActionRange ACTION_RANGES[] = {"]
    rows = []
    for e in entries:
        m = flag_mask(e["row"])
        if rows and rows[-1][1] + 1 == e["code"] and rows[-1][2] == m:
            rows[-1][1] = e["code"]
        else:
            rows.append([e["code"], e["code"], m])
    for first, last, m in rows:
        L.append(f"  {{0x{first:03X}, 0x{last:03X}, 0x{m:02X}}},")
    L += ["};", "",
          "// Flags der Aktion; 0 fuer jeden Code, den die Tabelle nicht kennt (Tastencodes, 0)",
          "inline uint8_t actionFlags(uint16_t a) {",
          "  for (const ActionRange &r : ACTION_RANGES) {",
          "    if (a >= r.first && a <= r.last) return r.flags;",
          "  }",
          "  return 0;",
          "}",
          "inline bool actionComboAllowed(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_COMBO_DENIED) == 0; }",
          "inline bool actionMasterOnly(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_MASTER_ONLY) != 0; }",
          "inline bool actionLeaderAborts(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_LEADER_ABORTS) != 0; }",
          "inline bool actionRepeatable(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_REPEATABLE) != 0; }",
          "inline bool actionNumWordKeeps(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_NUM_WORD_KEEPS) != 0; }",
          "// Combo mit einem anderen Verhalten als KEY_PRESS (MODIFIER_HOLD, LAYER_TOGGLE) ist fuer die Aktion nicht erlaubt",
          "inline bool actionComboKeyPressOnly(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_COMBO_KEY_PRESS_ONLY) != 0; }",
          "// Combo mit MODIFIER_HOLD haelt einen Code 1..255; die Aktion sendet dort nichts",
          "inline bool actionComboNoModifierHold(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_COMBO_NO_MODIFIER_HOLD) != 0; }",
          "", "// Gruppen: is<Gruppe>Action(a) ist true fuer jeden Code der Gruppe"]
    for g in all_groups(entries):
        rs = ranges(entries, lambda e, g=g: g in e["row"].get("groups", []))
        cond = " || ".join(f"(a >= 0x{f:03X} && a <= 0x{last:03X})" if f != last else f"a == 0x{f:03X}" for f, last in rs)
        L.append(f"inline bool is{g}Action(uint16_t a) {{ return {cond}; }}")
    L += ["", "// Die Codewerte in DactylCommon.h muessen mit der Tabelle uebereinstimmen"]
    for e in entries:
        row = e["row"]
        if "name" in row:
            L.append(f"static_assert(ACT_{e['name']} == 0x{e['code']:03X}, \"ACT_{e['name']} weicht von actions.json ab\");")
            if row.get("baseDefine"):
                L.append(f"static_assert({row['baseDefine']} == 0x{e['code']:03X}, \"{row['baseDefine']} weicht von actions.json ab\");")
        elif row.get("countDefine") and e["code"] == int(row["code"], 16):
            L.append(f"static_assert({row['baseDefine']} == 0x{e['code']:03X}, \"{row['baseDefine']} weicht von actions.json ab\");")
            L.append(f"static_assert({row['countDefine']} == {row['count']}, \"{row['countDefine']} weicht von actions.json ab\");")
        elif not row.get("countDefine"):
            L.append(f"static_assert(ACT_{e['name']} == 0x{e['code']:03X}, \"ACT_{e['name']} weicht von actions.json ab\");")
    return "\n".join(L) + "\n"


def js_str(s):
    return json.dumps(s, ensure_ascii=False)


def render_js(entries):
    L = [f"// {HEADER}", "// Aktionstabelle der Web-App: Codes, Flags und Gruppen (Quelle: firmware/dactyl_right/actions.json).", ""]
    L.append("// Name -> Code; die Aliase ACT_<Name> gibt es nur fuer die Maus-Aktionen (wie im Server)")
    L.append("export const GENERATED_ACTION_CODES = {")
    items = []
    for e in entries:
        if not e["inKeyTable"]:
            continue
        items.append(f"  {js_str(e['name'])}: 0x{e['code']:03X}")
        if e["actAlias"]:
            items.append(f"  {js_str('ACT_' + e['name'])}: 0x{e['code']:03X}")
    L.append(",\n".join(items))
    L.append("};")
    L += ["", "// Name -> Eintrag (nur Aktionen, die als Name in einer Taste stehen koennen)", "const ACTION_META = {"]
    items = []
    for e in entries:
        if not e["inKeyTable"]:
            continue
        row = e["row"]
        f = row.get("flags", {})
        meta = {
            "code": e["code"],
            "groups": row.get("groups", []),
            "comboAllowed": f.get("comboAllowed", True),
            "masterOnly": bool(f.get("masterOnly")),
            "leaderAborts": bool(f.get("leaderAborts")),
            "repeatable": bool(f.get("repeatable")),
            "numWordKeeps": bool(f.get("numWordKeeps")),
            "comboKeyPressOnly": bool(f.get("comboKeyPressOnly")),
            "comboNoModifierHold": bool(f.get("comboNoModifierHold")),
            "comboDenyText": row.get("comboDenyText", ""),
            "masterOnlyText": row.get("masterOnlyText", ""),
            "comboKeyPressOnlyText": row.get("comboKeyPressOnlyText", ""),
        }
        items.append(f"  {js_str(e['name'])}: {json.dumps(meta, ensure_ascii=False)}")
    L.append(",\n".join(items))
    L.append("};")
    L += ["""
// Eintrag zu einem Namen (auch mit dem Praefix ACT_); undefined fuer jeden anderen Wert
export function actionMeta(code) {
  const name = String(code || "").replace(/^ACT_/, "");
  return Object.prototype.hasOwnProperty.call(ACTION_META, name) ? ACTION_META[name] : undefined;
}

export function actionInGroup(code, group) {
  const m = actionMeta(code);
  return !!m && m.groups.includes(group);
}

// Combo-Aktion erlaubt? Unbekannte Namen (Tasten, Zeichen) sind erlaubt
export function actionComboAllowed(code) {
  const m = actionMeta(code);
  return !m || m.comboAllowed;
}

// Begruendung, warum eine Aktion kein Combo-Ziel ist ("keine Mausbewegung"), sonst ""
export function actionComboDenyText(code) {
  const m = actionMeta(code);
  return m && !m.comboAllowed ? m.comboDenyText : "";
}

// Text fuer eine Aktion, die nur der Master hat ("BLE-Host-Slots (HOST_1 .. HOST_3) gelten"), sonst ""
export function actionMasterOnlyText(code) {
  const m = actionMeta(code);
  return m && m.masterOnly ? m.masterOnlyText : "";
}

export function actionIsMasterOnly(code) {
  const m = actionMeta(code);
  return !!m && m.masterOnly;
}

export function actionComboKeyPressOnly(code) {
  const m = actionMeta(code);
  return !!m && m.comboKeyPressOnly;
}

// true, wenn die Aktion eine eigene Meldung fuer "nur KEY_PRESS" hat (Layer Lock)
export function actionHasOwnComboKeyPressOnlyText(code) {
  const m = actionMeta(code);
  return !!m && m.comboKeyPressOnly && !!m.comboKeyPressOnlyText;
}

// Meldung, wenn die Aktion nur mit KEY_PRESS als Combo geht und ein anderes Verhalten gewaehlt ist
export function actionComboKeyPressOnlyText(code) {
  const m = actionMeta(code);
  return m && m.comboKeyPressOnly ? (m.comboKeyPressOnlyText || "Diese Aktion funktioniert nur mit dem Verhalten \\"Einzeltaste senden\\".") : "";
}

export function actionComboNoModifierHold(code) {
  const m = actionMeta(code);
  return !!m && m.comboNoModifierHold;
}
"""]
    for g in all_groups(entries):
        if any(e["inKeyTable"] and g in e["row"].get("groups", []) for e in entries):
            L.append(f"export function is{g}Code(code) {{ return actionInGroup(code, {js_str(g)}); }}")
    return "\n".join(L).rstrip("\n") + "\n"


def render_py(entries):
    L = [f"# {HEADER}", '"""Aktionstabelle des Servers: Codes, C++-Ausdruecke und Flags (Quelle: firmware/dactyl_right/actions.json)."""', "", "from typing import Any", "",
         "# Name -> C++-Ausdruck fuer die Keymap (die Aliase ACT_<Name> gibt es nur fuer die Maus-Aktionen)", "ACTION_CPP: dict[str, str] = {"]
    for e in entries:
        if not e["inKeyTable"]:
            continue
        L.append(f"    {json.dumps(e['name'])}: {json.dumps(e['cpp'])},")
        if e["actAlias"]:
            L.append(f"    {json.dumps('ACT_' + e['name'])}: {json.dumps(e['cpp'])},")
    L += ["}", "", "# C++-Ausdruck -> Eintrag mit Flags", "ACTION_BY_CPP: dict[str, dict[str, Any]] = {"]
    for e in entries:
        if not e["inKeyTable"]:
            continue
        row = e["row"]
        f = row.get("flags", {})
        meta = {
            "name": e["name"],
            "code": e["code"],
            "groups": row.get("groups", []),
            "comboAllowed": f.get("comboAllowed", True),
            "masterOnly": bool(f.get("masterOnly")),
            "leaderAborts": bool(f.get("leaderAborts")),
            "repeatable": bool(f.get("repeatable")),
            "numWordKeeps": bool(f.get("numWordKeeps")),
            "comboKeyPressOnly": bool(f.get("comboKeyPressOnly")),
            "comboNoModifierHold": bool(f.get("comboNoModifierHold")),
            "comboDenyText": row.get("comboDenyText", ""),
            "masterOnlyText": row.get("masterOnlyText", ""),
            "comboKeyPressOnlyText": row.get("comboKeyPressOnlyText", ""),
        }
        L.append(f"    {json.dumps(e['cpp'])}: {repr(meta)},")
    L += ["}", "", "",
          "def action_meta(cpp: str) -> dict[str, Any] | None:", '    """Eintrag zu einem C++-Ausdruck aus code_to_cpp(); None fuer jeden anderen Wert."""',
          "    return ACTION_BY_CPP.get(cpp)", "", "",
          "def action_combo_deny_text(cpp: str) -> str:", '    """Begruendung, warum die Aktion kein Combo-Ziel ist (\\"keine Mausbewegung\\"), sonst \\"\\"."""',
          "    m = ACTION_BY_CPP.get(cpp)", '    return m["comboDenyText"] if m and not m["comboAllowed"] else ""', "", "",
          "def action_master_only_text(cpp: str) -> str:", '    """Text einer Aktion, die nur der Master hat (\\"BLE-Host-Slots (HOST_1 .. HOST_3) gelten\\"), sonst \\"\\"."""',
          "    m = ACTION_BY_CPP.get(cpp)", '    return m["masterOnlyText"] if m and m["masterOnly"] else ""', "", "",
          "def action_combo_key_press_only_text(cpp: str) -> str:",
          '    """Meldung, wenn die Aktion nur mit KEY_PRESS als Combo geht, sonst \\"\\"."""',
          "    m = ACTION_BY_CPP.get(cpp)",
          '    if not m or not m["comboKeyPressOnly"]:', '        return ""',
          '    return m["comboKeyPressOnlyText"] or \'Diese Aktion funktioniert nur mit dem Verhalten "Einzeltaste senden".\'', "", "",
          "def action_has_own_combo_key_press_only_text(cpp: str) -> bool:", '    """true, wenn die Aktion eine eigene Meldung fuer \\"nur KEY_PRESS\\" hat (Layer Lock)."""',
          "    m = ACTION_BY_CPP.get(cpp)", '    return bool(m and m["comboKeyPressOnly"] and m["comboKeyPressOnlyText"])', "", "",
          "def action_flag(cpp: str, flag: str) -> bool:", '    """Wert eines Flags der Aktion; False fuer jeden unbekannten Ausdruck."""',
          "    m = ACTION_BY_CPP.get(cpp)", "    return bool(m and m[flag])"]
    return "\n".join(L) + "\n"


def render_all(table=TABLE):
    entries = load_table(table)
    return {OUT_H: render_h(entries), OUT_JS: render_js(entries), OUT_PY: render_py(entries)}


def main(argv):
    check = "--check" in argv
    out = render_all()
    stale = []
    for path, text in out.items():
        old = None
        if os.path.exists(path):
            with open(path, encoding="utf-8") as f:
                old = f.read()
        if old != text:
            stale.append(path)
            if not check:
                with open(path, "w", encoding="utf-8") as f:
                    f.write(text)
    rel = [os.path.relpath(p, ROOT) for p in stale]
    if check:
        if stale:
            print("Veraltet (npm run generate:actions ausfuehren): " + ", ".join(rel), file=sys.stderr)
            return 1
        print("Aktionstabellen aktuell.")
        return 0
    print("Geschrieben: " + (", ".join(rel) if rel else "nichts (alles aktuell)"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
