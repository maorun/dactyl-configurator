#!/usr/bin/env python3
"""
Prüft den freien App-Platz der Firmware aus der Ausgabe von `arduino-cli compile`.

Aufruf: python3 scripts/check-firmware-size.py [--min-free BYTES] NAME=DATEI [NAME=DATEI ...]
Jede Datei enthält die Ausgabe eines Compile-Laufs, zum Beispiel die Zeile
"Sketch uses 1234567 bytes (62%) of program storage space. Maximum is 1966080 bytes."

Exit-Code 0: jede Hälfte hat mindestens --min-free Byte frei (Standard 65536 = 64 KB).
Exit-Code 1: eine Hälfte hat weniger frei, oder die Größe fehlt in der Ausgabe.
Exit-Code 2: falscher Aufruf.
Ist GITHUB_STEP_SUMMARY gesetzt, hängt das Skript eine Tabelle an die Job-Zusammenfassung an.
"""

import os
import re
import sys

MIN_FREE_BYTES = 64 * 1024
SIZE_RE = re.compile(
    r"Sketch uses (\d+) bytes[^\n]*?of program storage space\. Maximum is (\d+) bytes",
    re.IGNORECASE,
)


def parse_program_size(text):
    """Gibt (benutzt, maximal) in Byte zurück oder None, wenn die Zeile fehlt."""
    match = SIZE_RE.search(text)
    if not match:
        return None
    used, maximum = int(match.group(1)), int(match.group(2))
    return used, maximum


def evaluate(outputs, min_free=MIN_FREE_BYTES):
    """outputs: Liste von (Name, Text). Gibt (Zeilen, ok) zurück."""
    rows = []
    ok = True
    for name, text in outputs:
        size = parse_program_size(text)
        if size is None:
            rows.append((name, None, None, None, "FEHLER: keine Programmgröße in der Ausgabe"))
            ok = False
            continue
        used, maximum = size
        if maximum <= 0 or used > maximum:
            rows.append((name, None, None, None, "FEHLER: ungültige Programmgröße in der Ausgabe"))
            ok = False
            continue
        free = maximum - used
        passed = free >= min_free
        ok = ok and passed
        rows.append((name, used, maximum, free, "OK" if passed else "ZU WENIG PLATZ"))
    return rows, ok


def format_summary(rows, min_free):
    lines = [
        "### Firmware: freier App-Platz",
        "",
        f"Grenze: mindestens {min_free} Byte ({min_free // 1024} KB) frei.",
        "",
        "| Hälfte | Benutzt | Maximum | Frei | Status |",
        "|---|---|---|---|---|",
    ]
    for name, used, maximum, free, status in rows:
        if used is None:
            lines.append(f"| {name} | - | - | - | {status} |")
        else:
            lines.append(f"| {name} | {used} | {maximum} | {free} ({free / 1024:.1f} KB) | {status} |")
    return "\n".join(lines) + "\n"


def main(argv):
    args = list(argv)
    min_free = MIN_FREE_BYTES
    if args and args[0] == "--min-free":
        if len(args) < 2 or not args[1].isdigit():
            sys.stderr.write("--min-free braucht eine Zahl in Byte\n")
            return 2
        min_free = int(args[1])
        args = args[2:]
    if not args or any("=" not in a for a in args):
        sys.stderr.write("Aufruf: check-firmware-size.py [--min-free BYTES] NAME=DATEI [NAME=DATEI ...]\n")
        return 2
    outputs = []
    for arg in args:
        name, path = arg.split("=", 1)
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                outputs.append((name, f.read()))
        except OSError as exc:
            sys.stderr.write(f"Datei nicht lesbar: {path}: {exc}\n")
            return 1
    rows, ok = evaluate(outputs, min_free)
    summary = format_summary(rows, min_free)
    sys.stdout.write(summary)
    target = os.environ.get("GITHUB_STEP_SUMMARY")
    if target:
        with open(target, "a", encoding="utf-8") as f:
            f.write(summary)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
