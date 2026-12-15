"""Pfade, Datenverzeichnis, Hälften-Profile und atomare Dateihelfer des Dactyl-Servers."""

import os
import re
import shutil
import sys
import tempfile
from urllib.parse import parse_qs, urlsplit
from typing import Any


# Sicherstellen, dass Standard-Binärpfade (Homebrew unter macOS Apple Silicon / Intel) im PATH vorhanden sind
EXTRA_PATHS = [
    "/opt/homebrew/bin",
    "/opt/homebrew/sbin",
    "/usr/local/bin",
    os.path.expanduser("~/.local/bin"),
    os.path.expanduser("~/bin"),
]
_current_paths = os.environ.get("PATH", "").split(os.pathsep)
for _p in EXTRA_PATHS:
    if _p not in _current_paths and os.path.isdir(_p):
        _current_paths.insert(0, _p)
os.environ["PATH"] = os.pathsep.join(_current_paths)

# DACTYL_PORT erlaubt dem UI-Smoke-Test (tests/test_ui_smoke.py) einen freien Port; die App nutzt immer 8088.
def parse_port(value: Any) -> int:
    """Port aus DACTYL_PORT: leer = 8088, sonst ganze Zahl 1..65535. Ein anderer Wert beendet den Start mit einer Meldung."""
    if not value:
        return 8088
    text = str(value).strip()
    if not re.fullmatch(r"[0-9]{1,5}", text) or not 1 <= int(text) <= 65535:
        raise SystemExit(f"DACTYL_PORT muss eine Zahl von 1 bis 65535 sein (gelesen: {value!r}).")
    return int(text)


PORT = parse_port(os.environ.get("DACTYL_PORT"))
DIRECTORY = os.path.dirname(os.path.abspath(__file__))
# Schreibbarer Laufzeitzustand. Die Desktop-App setzt DACTYL_DATA_DIR, weil ihr Paket signiert und schreibgeschützt
# ist; ohne die Variable (python3 server.py im Repository) liegt alles neben server.py.
DATA_DIR = os.path.abspath(os.environ.get("DACTYL_DATA_DIR") or DIRECTORY)
SOURCE_FIRMWARE_DIR = os.path.join(DIRECTORY, "firmware")
FIRMWARE_DIR = os.path.join(DATA_DIR, "firmware")
FIRMWARE_SKETCHES = ("dactyl_right", "dactyl_left")
# current_config*.json ist lokaler Laufzeitzustand der App (in .gitignore); default_config*.json die versionierte Vorlage.
# Jede Tastaturhälfte hat eigene Dateien und einen eigenen Sketch. Die Tests ersetzen diese Pfade.
CONFIG_FILE = os.path.join(DATA_DIR, "current_config.json")
DEFAULT_CONFIG_FILE = os.path.join(DIRECTORY, "default_config.json")
INO_FILE = os.path.join(FIRMWARE_DIR, "dactyl_right", "dactyl_right.ino")
SKETCH_DIR = os.path.join(FIRMWARE_DIR, "dactyl_right")
LEFT_CONFIG_FILE = os.path.join(DATA_DIR, "current_config_left.json")
LEFT_DEFAULT_CONFIG_FILE = os.path.join(DIRECTORY, "default_config_left.json")
LEFT_INO_FILE = os.path.join(FIRMWARE_DIR, "dactyl_left", "dactyl_left.ino")
LEFT_SKETCH_DIR = os.path.join(FIRMWARE_DIR, "dactyl_left")
# Benannte Layout-Profile je Hälfte (lokaler Laufzeitzustand wie current_config*.json)
PROFILES_FILE = os.path.join(DATA_DIR, "layout_profiles.json")
LEFT_PROFILES_FILE = os.path.join(DATA_DIR, "layout_profiles_left.json")
MAX_PROFILES = 32
# Automatische Backups je Hälfte vor jedem Sync und Flash (lokaler Laufzeitzustand, in .gitignore)
BACKUP_DIR = os.path.join(DATA_DIR, "config_backups", "right")
LEFT_BACKUP_DIR = os.path.join(DATA_DIR, "config_backups", "left")
MAX_BACKUPS = 20
# Angeheftete Backups löscht das Aufräumen nie; sie zählen nicht gegen MAX_BACKUPS. Höchstens so viele je Hälfte
MAX_PINNED_BACKUPS = 10
BACKUP_PINS_FILE = "pins.json"
# Ein Sync legt höchstens alle 10 Minuten ein Backup an (der Live-Sync läuft nach jeder Änderung); ein Flash immer
BACKUP_MIN_INTERVAL_S = 600
BACKUP_REASONS = ("sync", "flash")
# NVS-Partition (min_spiffs: 0x9000, 20 KB) mit Keymap und BLE-Bond. Vor jedem Upload gelesen und neben den
# Config-Backups der Hälfte gespeichert (nvs-<laufende Nummer>-<UTC-Zeitstempel>.bin)
NVS_OFFSET = 0x9000
NVS_SIZE = 0x5000
MAX_NVS_BACKUPS = 10
NVS_TIMEOUT_S = 90
# Mit eigenem Datenverzeichnis ist die .ino aus dem Paket die Vorlage; gerendert und kompiliert wird eine Kopie.
# None: die .ino wird an Ort und Stelle gerendert (Repository).
SEPARATE_FIRMWARE = FIRMWARE_DIR != SOURCE_FIRMWARE_DIR
INO_TEMPLATE_FILE = os.path.join(SOURCE_FIRMWARE_DIR, "dactyl_right", "dactyl_right.ino") if SEPARATE_FIRMWARE else None
LEFT_INO_TEMPLATE_FILE = os.path.join(SOURCE_FIRMWARE_DIR, "dactyl_left", "dactyl_left.ino") if SEPARATE_FIRMWARE else None

SIDES = ("R", "L")


def side_paths(side: str) -> dict[str, str]:
    """Dateien einer Hälfte. Liest die Modulvariablen bei jedem Aufruf (Tests ersetzen sie)."""
    if side == "L":
        return {"config": LEFT_CONFIG_FILE, "default": LEFT_DEFAULT_CONFIG_FILE, "ino": LEFT_INO_FILE,
                "template": LEFT_INO_TEMPLATE_FILE or LEFT_INO_FILE, "sketch": LEFT_SKETCH_DIR,
                "profiles": LEFT_PROFILES_FILE, "backups": LEFT_BACKUP_DIR}
    return {"config": CONFIG_FILE, "default": DEFAULT_CONFIG_FILE, "ino": INO_FILE,
            "template": INO_TEMPLATE_FILE or INO_FILE, "sketch": SKETCH_DIR, "profiles": PROFILES_FILE,
            "backups": BACKUP_DIR}


def remove_tree(path: str) -> None:
    """Löscht ein Verzeichnis auch dann, wenn ältere Kopien die Rechte des Pakets (0555) übernommen haben."""
    if not os.path.isdir(path):
        return
    for dirpath, _, _ in os.walk(path):
        try:
            os.chmod(dirpath, 0o755)
        except OSError:
            pass
    shutil.rmtree(path, ignore_errors=True)


def sync_firmware_sources() -> None:
    """Kopiert die Firmware-Quellen des Pakets in das Datenverzeichnis (beide Sketches: links bindet
    ../dactyl_right/ ein). So kompiliert ein Flash nach einem App-Update immer die Quellen dieser Version.

    Jeder Sketch entsteht vollständig in einem Temp-Verzeichnis und ersetzt erst danach den alten: Dateien, die
    eine neuere App-Version entfernt hat, bleiben nicht liegen, und ein Fehler beim Kopieren hinterlässt keinen
    halb aktualisierten Sketch. Eine gerenderte .ino im Datenverzeichnis bleibt erhalten (ein Flash der Hälfte rendert
    sie aus der Vorlage im Paket neu); fehlt sie, kommt die Vorlage aus dem Paket."""
    if not SEPARATE_FIRMWARE:
        return
    os.makedirs(FIRMWARE_DIR, exist_ok=True)
    # Reste eines hart abgebrochenen Laufs (.<sketch>.*.new / .old) entfernen
    for entry in os.listdir(FIRMWARE_DIR):
        if entry.startswith(".") and entry.endswith((".new", ".old")) and \
                any(entry.startswith(f".{name}.") for name in FIRMWARE_SKETCHES):
            remove_tree(os.path.join(FIRMWARE_DIR, entry))
    staged = []
    try:
        for name in FIRMWARE_SKETCHES:
            target = os.path.join(FIRMWARE_DIR, name)
            stage = tempfile.mkdtemp(prefix=f".{name}.", suffix=".new", dir=FIRMWARE_DIR)
            staged.append((stage, target))
            ino = f"{name}.ino"
            source = os.path.join(SOURCE_FIRMWARE_DIR, name)
            shutil.copytree(source, stage, dirs_exist_ok=True,
                            ignore=lambda directory, names, ino=ino, source=source: [ino] if directory == source and ino in names else [])
            # copytree übernimmt die Rechte des Pakets: Verzeichnisse beschreibbar machen (Ersetzen, Löschen, .ino)
            for dirpath, _, _ in os.walk(stage):
                os.chmod(dirpath, 0o755)
            # Gerenderte .ino behalten; ohne sie (erster Abgleich) die Vorlage, damit jeder Sketch vollständig ist
            rendered = os.path.join(target, ino)
            shutil.copy2(rendered if os.path.isfile(rendered) else os.path.join(source, ino), os.path.join(stage, ino))
        # Erst alle alten Sketches zur Seite legen, dann alle neuen einsetzen. Ein Fehler stellt beide alten
        # wieder her: die Sketches bleiben ein zusammengehöriger Stand (links bindet ../dactyl_right/ ein).
        moved, placed = [], []
        try:
            for stage, target in staged:
                if os.path.exists(target):
                    old = tempfile.mkdtemp(prefix=f".{os.path.basename(target)}.", suffix=".old", dir=FIRMWARE_DIR)
                    os.rmdir(old)
                    os.replace(target, old)
                    moved.append((old, target))
                os.replace(stage, target)
                placed.append(target)
        except BaseException:
            for target in placed:
                remove_tree(target)
            for old, target in moved:
                if os.path.exists(target):
                    remove_tree(target)
                os.replace(old, target)
            raise
        for old, _ in moved:
            remove_tree(old)
    finally:
        for stage, _ in staged:
            if os.path.exists(stage):
                remove_tree(stage)


def parse_side(path: str) -> str | None:
    """Liest ?side=L|R aus dem Pfad. Ohne Parameter gilt R (ältere App-Versionen); ein anderer Wert ergibt None."""
    values = parse_qs(urlsplit(path).query).get("side")
    if not values:
        return "R"
    return values[0] if len(values) == 1 and values[0] in SIDES else None


def write_temp_file(path: str, text: str | bytes) -> str:
    """Schreibt text (str oder bytes) vollständig (fsync) in eine Temp-Datei neben path und gibt deren Namen zurück."""
    dir_name = os.path.dirname(os.path.abspath(path))
    binary = isinstance(text, bytes)
    fd, temp_name = tempfile.mkstemp(dir=dir_name, prefix=".tmp_", text=not binary)
    try:
        if isinstance(text, bytes):
            with os.fdopen(fd, "wb") as bf:
                bf.write(text)
                bf.flush()
                os.fsync(bf.fileno())
        else:
            with os.fdopen(fd, "w", encoding="utf-8") as tf:
                tf.write(text)
                tf.flush()
                os.fsync(tf.fileno())
    except BaseException:
        remove_quietly(temp_name)
        raise
    return temp_name

def remove_quietly(path: str) -> None:
    try:
        os.unlink(path)
    except FileNotFoundError:
        pass

def write_files_atomic(files: list[tuple[str, str | bytes]]) -> None:
    """Schreibt alle Dateien zuerst als Temp-Dateien und ersetzt sie erst danach (kein halbes Update bei Schreibfehlern)."""
    temps: list[tuple[str, str]] = []
    try:
        for path, text in files:
            temps.append((write_temp_file(path, text), path))
        # Originale sichern, damit ein Fehler beim zweiten os.replace das erste zurückrollen kann
        originals: dict[str, str | None] = {}
        for _, path in temps:
            try:
                with open(path, "r", encoding="utf-8") as f:
                    originals[path] = f.read()
            except FileNotFoundError:
                originals[path] = None
        replaced: list[str] = []
        try:
            for temp_name, path in temps:
                os.replace(temp_name, path)
                replaced.append(path)
        except BaseException:
            # Jeden Rollback-Schritt einzeln absichern, damit der ursprüngliche Fehler erhalten bleibt
            for path in replaced:
                rollback_temp: str | None = None
                try:
                    original = originals[path]
                    if original is None:
                        remove_quietly(path)
                    else:
                        rollback_temp = write_temp_file(path, original)
                        os.replace(rollback_temp, path)
                        rollback_temp = None
                except OSError as rollback_err:
                    print(f"WARN: Rollback von {path} fehlgeschlagen: {rollback_err}", file=sys.stderr)
                finally:
                    if rollback_temp and os.path.exists(rollback_temp):
                        remove_quietly(rollback_temp)
            raise
    finally:
        for temp_name, _ in temps:
            if os.path.exists(temp_name):
                remove_quietly(temp_name)

def write_file_atomic(path: str, text: str | bytes) -> None:
    write_files_atomic([(path, text)])
