"""Validierung, Migration und atomares Speichern der Config und der Layout-Profile."""

import contextlib
import fcntl
import json
import os
import shutil
import time
from typing import Any
from dactyl_actions import action_flag, action_master_only_text
from server_paths import (
    MAX_PROFILES,
    side_paths,
    sync_firmware_sources,
    write_file_atomic,
    write_files_atomic,
)
from server_cpp import (
    ABSENT_KEYS,
    NUM_COLS,
    NUM_LAYERS,
    NUM_ROWS,
    cell_all_actions,
    cell_hold_flavor,
    cell_quick_tap,
    cell_tap_term,
    check_cell_ttap,
    code_to_cpp,
    sanitize_name,
)
from server_ino import (
    combo_sides,
    generate_alt_repeats_cpp,
    generate_combos_cpp,
    generate_key_overrides_cpp,
    generate_key_pairs_cpp,
    generate_leader_cpp,
    generate_macros_cpp,
    generate_settings_cpp,
    new_defaults_id,
    render_ino_content,
)


def validate_config(config: Any, side: str = "R") -> None:
    if not isinstance(config, dict) or not isinstance(config.get("layers"), list) or len(config["layers"]) == 0:
        raise ValueError("Ungültige Konfiguration: Muss ein Objekt mit einer nicht-leeren 'layers'-Liste sein.")
    config_schema_version(config)
    if len(config["layers"]) > NUM_LAYERS:
        raise ValueError(f"Ungültige Konfiguration: maximal {NUM_LAYERS} Ebenen erlaubt.")
    # Jede Ebene muss eine Liste mit höchstens 6 Zeilen à höchstens 7 Spalten sein (kürzer ist erlaubt).
    # Sonst würde der Codegen fehlerhafte Ebenen still durch Nullen ersetzen oder Tasten abschneiden.
    for l_idx, layer in enumerate(config["layers"]):
        if not isinstance(layer, list) or len(layer) > NUM_ROWS:
            raise ValueError(f"Ungültige Ebene {l_idx}: Liste mit maximal {NUM_ROWS} Zeilen erwartet.")
        for r_idx, row in enumerate(layer):
            if not isinstance(row, list) or len(row) > NUM_COLS:
                raise ValueError(f"Ungültige Zeile {r_idx} in Ebene {l_idx}: Liste mit maximal {NUM_COLS} Tasten erwartet.")
            for c_idx, cell in enumerate(row):
                if not isinstance(cell, (dict, str)):
                    raise ValueError(f"Ungültige Taste R{r_idx}C{c_idx} in Ebene {l_idx}: Objekt oder Code erwartet.")
                # Linke Hälfte: fehlende Tasten tragen keine Aktion (die rechte Vorlage hat dort historisch Werte)
                cell_tap_term(cell, f"R{r_idx}C{c_idx} in Ebene {l_idx}")
                check_cell_ttap(cell, f"R{r_idx}C{c_idx} in Ebene {l_idx}")
                cell_hold_flavor(cell, f"R{r_idx}C{c_idx} in Ebene {l_idx}")
                cell_quick_tap(cell, f"R{r_idx}C{c_idx} in Ebene {l_idx}")
                if side == "L" and (r_idx, c_idx) in ABSENT_KEYS["L"] and any(a not in ("", "NONE", "0") for a in cell_all_actions(cell)):
                    raise ValueError(f"Taste R{r_idx}C{c_idx} existiert auf der linken Hälfte nicht (Ebene {l_idx}).")
                if side == "L":
                    for a in cell_all_actions(cell):
                        text = action_master_only_text(code_to_cpp(a))
                        if text:
                            raise ValueError(f"{text} nur für die rechte Hälfte (Master), Taste R{r_idx}C{c_idx} in Ebene {l_idx}.")
    # Codegen prüft Combos und Einstellungen vollständig (Bereiche identisch zur Firmware)
    generate_combos_cpp(config.get("combos"))
    generate_key_pairs_cpp(config.get("keyPairs"))
    generate_key_overrides_cpp(config.get("keyOverrides"))
    generate_leader_cpp(config.get("leaderSequences"))
    generate_alt_repeats_cpp(config.get("altRepeats"))
    if side == "L" and config.get("keyOverrides"):
        raise ValueError("Tasten-Überschreibungen gelten nur für die rechte Hälfte (Master).")
    generate_macros_cpp(config.get("macros"))
    generate_settings_cpp(config.get("settings"), side)
    for cb in config.get("combos") or []:
        sides = combo_sides(cb)
        for field in ("key1", "key2", "key3"):
            if cb.get(field) is None:
                continue
            key = (cb[field]["r"], cb[field]["c"])
            # Hälften-Combo: jede Taste muss nur auf ihrer eigenen Hälfte existieren
            key_side = sides[0 if field == "key1" else 1] if sides else side
            if key in ABSENT_KEYS[key_side]:
                raise ValueError(f"Combo-Taste R{key[0]}C{key[1]} existiert auf dieser Hälfte nicht.")

def load_config_for_app(side: str = "R") -> dict[str, Any]:
    """Lokale Nutzer-Config (nicht versioniert) oder, falls nicht vorhanden, die versionierte Vorlage.
    Migriert beim Lesen. Eine Datei mit neuerer Schema-Version ergibt ValueError (HTTP 400): sie wird weder
    ersetzt noch durch die Vorlage verdeckt."""
    paths = side_paths(side)
    for path, source in ((paths["config"], "user"), (paths["default"], "default")):
        try:
            with open(path, "r", encoding="utf-8") as f:
                config = json.load(f)
        except FileNotFoundError:
            continue
        except (OSError, ValueError):
            # Beschädigte/unlesbare Nutzer-Config nicht still durch die Vorlage ersetzen: App zeigt Standard
            return {"exists": False}
        if not isinstance(config, dict):
            return {"exists": False}
        config = migrate_config(config)
        config["source"] = source
        return config
    return {"exists": False}

def strip_response_metadata(config: Any) -> dict[str, Any]:
    """Entfernt das von GET /api/config ergänzte Metadatum "source", damit es nicht in der Nutzer-Config landet."""
    if isinstance(config, dict) and "source" in config:
        config = {k: v for k, v in config.items() if k != "source"}
    return config

def save_config_atomic(config: dict[str, Any], side: str = "R") -> None:
    config = strip_response_metadata(config)
    validate_config(config, side)
    path = side_paths(side)["config"]
    with config_write_lock(path):
        refuse_to_overwrite_newer_config(path)
        write_file_atomic(path, json.dumps(stamp_config(config), indent=2))

def save_config_and_firmware(config: dict[str, Any], side: str = "R") -> Any:
    """Validiert und rendert alles im Speicher, bevor eine Datei geschrieben wird."""
    config = strip_response_metadata(config)
    validate_config(config, side)
    paths = side_paths(side)
    if not os.path.exists(paths["template"]):
        raise FileNotFoundError(f"Firmware Datei nicht gefunden: {paths['template']}")
    with open(paths["template"], "r", encoding="utf-8") as f:
        # Neue Kennung: ein Flash aus der App überschreibt die Belegung auf der Tastatur immer
        new_ino = render_ino_content(f.read(), config, defaults_id=new_defaults_id(), side=side)
    with config_write_lock(paths["config"]):
        refuse_to_overwrite_newer_config(paths["config"])
        sync_firmware_sources()
        write_files_atomic([(paths["ino"], new_ino), (paths["config"], json.dumps(stamp_config(config), indent=2))])

class ProfileConflict(Exception):
    """Die Profildatei hat sich seit dem Lesen geändert (anderes App-Fenster): HTTP 409."""


def _migrate_v0_to_v1(config: dict[str, Any]) -> dict[str, Any]:
    """Version 0 (Datei ohne schemaVersion): Combos mit MODIFIER_HOLD und One-Shot- oder Caps-Word-Aktion sandten nie
    etwas. Sie werden zu KEY_PRESS (One-Shot = tippen), statt die ganze Config oder das Profil ungültig zu machen."""
    if not isinstance(config.get("combos"), list):
        return config
    combos = []
    for cb in config["combos"]:
        if (isinstance(cb, dict) and cb.get("behavior") == "MODIFIER_HOLD" and isinstance(cb.get("action"), str)
                and action_flag(code_to_cpp(cb["action"]), "comboNoModifierHold")):
            cb = {**cb, "behavior": "KEY_PRESS"}
        combos.append(cb)
    return {**config, "combos": combos}


# Eine Funktion je Versionsschritt: CONFIG_MIGRATIONS[n] hebt eine Config von Version n auf n + 1.
# Eine Änderung der Bedeutung eines Feldes hängt hier einen Schritt an; CONFIG_SCHEMA_VERSION folgt daraus.
# js/config-limits.js (CONFIG_SCHEMA_VERSION) muss denselben Wert tragen; ein Test vergleicht beide.
CONFIG_MIGRATIONS = [_migrate_v0_to_v1]
CONFIG_SCHEMA_VERSION = len(CONFIG_MIGRATIONS)


def config_schema_version(config: Any) -> int:
    """Version einer Config (Wörterbuch). Ohne Feld gilt Version 0. Ungültiger oder neuerer Wert: ValueError."""
    version = config.get("schemaVersion", 0)
    # JSON "1.0" ist in JavaScript die Zahl 1: eine ganzzahlige Gleitkommazahl gilt wie dort
    if isinstance(version, float) and version.is_integer():
        version = int(version)
    if not isinstance(version, int) or isinstance(version, bool) or version < 0:
        raise ValueError("Ungültige Konfiguration: 'schemaVersion' muss eine ganze Zahl ab 0 sein.")
    if version > CONFIG_SCHEMA_VERSION:
        raise ValueError(
            f"Die Konfiguration hat Schema-Version {version}, diese App kennt nur bis {CONFIG_SCHEMA_VERSION}. "
            "Bitte die App aktualisieren.")
    return version


def migrate_config(config: dict[str, Any]) -> dict[str, Any]:
    """Hebt eine gelesene Config (Datei, Backup, Profil) Schritt für Schritt auf CONFIG_SCHEMA_VERSION und trägt sie ein.
    Kein Wörterbuch: unverändert zurück. Eine neuere oder ungültige Version ergibt ValueError."""
    if not isinstance(config, dict):
        return config
    for step in CONFIG_MIGRATIONS[config_schema_version(config):]:
        config = step(config)
    return {**config, "schemaVersion": CONFIG_SCHEMA_VERSION}


def refuse_to_overwrite_newer_config(path: str) -> None:
    """Eine gespeicherte Config mit neuerer Schema-Version darf nicht überschrieben werden: die App zeigt nach dem
    Lesefehler (HTTP 400) ihre Standard-Belegung, und ein Speichern würde die neuere Datei zerstören (ValueError).
    Nur eine ganzzahlige Version über CONFIG_SCHEMA_VERSION sperrt; eine ungültige Version lässt sich überschreiben."""
    try:
        with open(path, "r", encoding="utf-8") as f:
            stored = json.load(f)
    except (OSError, ValueError):
        return
    version = stored.get("schemaVersion") if isinstance(stored, dict) else None
    if isinstance(version, float) and version.is_integer():
        version = int(version)
    if isinstance(version, int) and not isinstance(version, bool) and version > CONFIG_SCHEMA_VERSION:
        raise ValueError(
            f"Die gespeicherte Konfiguration hat Schema-Version {version}, diese App kennt nur bis "
            f"{CONFIG_SCHEMA_VERSION}, und bleibt unverändert. Bitte die App aktualisieren.")


@contextlib.contextmanager
def config_write_lock(path: str) -> Any:
    """Sperrt Prüfen und Schreiben der Config einer Hälfte: ein zweiter Prozess ersetzt die Datei nicht dazwischen.
    Die Sperre liegt auf dem Ordner der Datei und legt keine Datei an (Listen des Datenordners bleiben gleich)."""
    folder = os.path.dirname(os.path.abspath(path))
    os.makedirs(folder, exist_ok=True)
    fd = os.open(folder, os.O_RDONLY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def stamp_config(config: dict[str, Any]) -> dict[str, Any]:
    """Config zum Schreiben: trägt die aktuelle Version ein. Schreiben migriert nicht (eine alte Form bleibt ungültig)."""
    return {**config, "schemaVersion": CONFIG_SCHEMA_VERSION}


def validate_profile_entry(entry: Any, idx: int, names: set[str], side: str = "R") -> dict[str, Any]:
    """Prüft ein Profil und gibt es bereinigt zurück. names: bisher vergebene Namen (casefold), wird ergänzt."""
    if not isinstance(entry, dict):
        raise ValueError(f"Ungültiges Profil {idx}: Objekt erwartet.")
    name = sanitize_name(entry.get("name"), "")
    if not name or name != entry.get("name"):
        raise ValueError(f"Ungültiger Profilname in Profil {idx}.")
    if name.casefold() in names:
        raise ValueError(f"Profilname doppelt: {name}")
    saved_at = entry.get("savedAt", "")
    if not isinstance(saved_at, str) or len(saved_at) > 40:
        raise ValueError(f"Ungültiger Zeitstempel in Profil '{name}'.")
    config = strip_response_metadata(entry.get("config"))
    try:
        validate_config(config, side)
    except ValueError as err:
        raise ValueError(f"Profil '{name}': {err}") from err
    names.add(name.casefold())
    return {"name": name, "savedAt": saved_at, "config": stamp_config(config)}

def profile_revision(data: Any) -> int:
    rev = data.get("revision", 0) if isinstance(data, dict) else 0
    return rev if isinstance(rev, int) and not isinstance(rev, bool) and rev >= 0 else 0

def validate_profiles(data: Any, side: str = "R") -> dict[str, Any]:
    """Prüft die Profilliste einer Hälfte: eindeutige Namen, höchstens MAX_PROFILES, jede Config wie /api/config."""
    if not isinstance(data, dict) or not isinstance(data.get("profiles"), list):
        raise ValueError("Ungültige Profile: Objekt mit einer Liste 'profiles' erwartet.")
    profiles = data["profiles"]
    if len(profiles) > MAX_PROFILES:
        raise ValueError(f"Ungültige Profile: maximal {MAX_PROFILES} Profile erlaubt.")
    names: set[str] = set()
    return {"profiles": [validate_profile_entry(entry, idx, names, side) for idx, entry in enumerate(profiles)]}

def load_profiles(side: str = "R") -> dict[str, Any] | None:
    """Profilliste einer Hälfte mit Revision. Fehlt die Datei, ist die Liste leer; eine unlesbare Datei liefert None.
    Ein ungültiges Profil (z. B. nach einer strengeren Regel) macht nicht die ganze Liste unbrauchbar: es wird
    übersprungen und unter "skipped" gemeldet. Das nächste Speichern entfernt es aus der Datei."""
    try:
        with open(side_paths(side)["profiles"], "r", encoding="utf-8") as f:
            data = json.load(f)
    except FileNotFoundError:
        return {"profiles": [], "revision": 0, "skipped": []}
    except (OSError, ValueError):
        return None
    if not isinstance(data, dict) or not isinstance(data.get("profiles"), list):
        return None
    result: list[dict[str, Any]] = []
    names: set[str] = set()
    skipped: list[str] = []
    for idx, entry in enumerate(data["profiles"]):
        if len(result) >= MAX_PROFILES:
            skipped.append(f"Profil {idx}: maximal {MAX_PROFILES} Profile erlaubt.")
            continue
        # Nur beim Laden migrieren; ein POST mit der alten Form wird abgelehnt (wie /api/config)
        try:
            if isinstance(entry, dict):
                try:
                    entry = {**entry, "config": migrate_config(strip_response_metadata(entry.get("config")))}
                except ValueError as err:
                    # Neuere Schema-Version: die Meldung nennt das Profil, wie bei validate_profile_entry
                    raise ValueError(f"Profil '{entry.get('name')}': {err}") from err
            result.append(validate_profile_entry(entry, idx, names, side))
        except ValueError as err:
            skipped.append(str(err))
    return {"profiles": result, "revision": profile_revision(data), "skipped": skipped}

def save_profiles_atomic(data: Any, side: str = "R") -> Any:
    """Speichert die Liste, wenn "revision" dem gespeicherten Stand entspricht; sonst ProfileConflict.
    Gibt die neue Revision zurück."""
    if not isinstance(data, dict):
        raise ValueError("Ungültige Profile: Objekt mit einer Liste 'profiles' erwartet.")
    expected = data.get("revision")
    if not isinstance(expected, int) or isinstance(expected, bool) or expected < 0:
        raise ValueError("Ungültige Profile: Zahl 'revision' (Stand beim Lesen) erwartet.")
    clean = validate_profiles(data, side)
    path = side_paths(side)["profiles"]
    # Prüfen und Schreiben unter einer Dateisperre: zwei gleichzeitige POSTs gewinnen nicht beide
    with open(path + ".lock", "a", encoding="utf-8") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        current = load_profiles(side)
        if current is None:
            raise OSError("Profildatei ist beschädigt oder unlesbar.")
        if current["revision"] != expected:
            raise ProfileConflict("Die Profile wurden inzwischen in einem anderen Fenster geändert. Bitte neu laden.")
        clean["revision"] = expected + 1
        # Ungültige Profile verschwinden mit diesem Speichern: die alte Datei vorher als Backup behalten
        if current["skipped"]:
            backup = f"{path}.{time.strftime('%Y%m%d-%H%M%S')}.bak"
            shutil.copy2(path, backup)
        write_file_atomic(path, json.dumps(clean, indent=2))
    return clean["revision"]
