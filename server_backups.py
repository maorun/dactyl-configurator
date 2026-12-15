"""Automatische Config-Backups und NVS-Abbilder."""

import fcntl
import json
import os
import re
import time
from typing import Any
from server_paths import (
    BACKUP_MIN_INTERVAL_S,
    BACKUP_PINS_FILE,
    BACKUP_REASONS,
    MAX_BACKUPS,
    MAX_NVS_BACKUPS,
    MAX_PINNED_BACKUPS,
    NVS_SIZE,
    remove_quietly,
    side_paths,
    write_file_atomic,
    write_temp_file,
)
from server_config import migrate_config, stamp_config, strip_response_metadata, validate_config


# backup-<laufende Nummer>-<UTC-Zeitstempel>.json. Die Nummer legt die Reihenfolge fest, nicht die Uhr:
# eine zurückgestellte Uhr sortiert ein neues Backup sonst als alt, und das Aufräumen löscht es.
BACKUP_FILE_RE = re.compile(r"^backup-(\d{6,})-\d{8}-\d{6}-\d{3}\.json$")


def backup_file_names(folder: str) -> list[str]:
    """Backup-Dateien eines Ordners, neueste (höchste Nummer) zuerst."""
    try:
        names = os.listdir(folder)
    except FileNotFoundError:
        return []
    matches = [(BACKUP_FILE_RE.match(n), n) for n in names]
    return [n for _, n in sorted(((int(m.group(1)), n) for m, n in matches if m), reverse=True)]

def backup_sequence(name: str) -> int:
    match = BACKUP_FILE_RE.match(name)
    if match is None:
        raise ValueError(f"Ungültiger Backup-Name: {name}")
    return int(match.group(1))

def read_backup_file(path: str) -> dict[str, Any] | None:
    """Inhalt einer Backup-Datei oder None, wenn sie unlesbar ist."""
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError):
        return None
    return data if isinstance(data, dict) else None

def backup_id_of(name: str) -> str:
    """ID eines Backups (Dateiname ohne .json)."""
    return name[:-len(".json")]


class BackupNotFound(LookupError):
    """Das Backup mit dieser ID gibt es in dem Ordner dieser Hälfte nicht."""


def read_backup_pins(folder: str) -> set[str] | None:
    """Menge der angehefteten Backup-Namen (ohne .json) oder None, wenn pins.json existiert, aber unlesbar ist.
    Eine fehlende Datei ergibt eine leere Menge. None hält die Rotation an: sonst zählte jedes Backup als lose."""
    try:
        with open(os.path.join(folder, BACKUP_PINS_FILE), "r", encoding="utf-8") as f:
            data = json.load(f)
    except FileNotFoundError:
        return set()
    except (OSError, ValueError):
        return None
    pinned = data.get("pinned") if isinstance(data, dict) else None
    if not isinstance(pinned, list):
        return None
    return {p for p in pinned if isinstance(p, str)}

def write_backup_pins(folder: str, pins: Any) -> None:
    write_file_atomic(os.path.join(folder, BACKUP_PINS_FILE), json.dumps({"pinned": sorted(pins)}, indent=2))

def set_backup_pin(side: str, backup_id: str, pinned: bool) -> Any:
    """Heftet ein Backup an oder löst es. Ein unbekannter Name ergibt BackupNotFound, das 11. Anheften ValueError.
    Ein schon angeheftetes Backup erneut anzuheften und ein loses zu lösen ist ohne Wirkung."""
    folder = side_paths(side)["backups"]
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, ".lock"), "a", encoding="utf-8") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        existing = {backup_id_of(n) for n in backup_file_names(folder)}
        if not isinstance(backup_id, str) or backup_id not in existing:
            shown = backup_id[:60] if isinstance(backup_id, str) else "?"
            raise BackupNotFound(f"Backup nicht gefunden: {shown}")
        # Pins ohne Datei (von Hand gelöscht) zählen nicht. Eine unlesbare pins.json beginnt neu: die Rotation
        # hat bis dahin nichts gelöscht, der Nutzer heftet die Backups erneut an
        pins = (read_backup_pins(folder) or set()) & existing
        if pinned:
            if backup_id not in pins and len(pins) >= MAX_PINNED_BACKUPS:
                raise ValueError(f"Höchstens {MAX_PINNED_BACKUPS} angeheftete Backups je Hälfte.")
            pins.add(backup_id)
        else:
            pins.discard(backup_id)
        write_backup_pins(folder, pins)

def config_fingerprint(config: Any) -> str:
    # Die Schema-Version zählt nicht: ein Backup ohne Version und eines mit Version sind dieselbe Belegung
    if isinstance(config, dict):
        config = {k: v for k, v in config.items() if k != "schemaVersion"}
    return json.dumps(config, sort_keys=True, separators=(",", ":"))

def create_backup(config: dict[str, Any], side: str = "R", reason: str = "sync", now: float | None = None) -> Any:
    """Speichert die Config einer Hälfte als Backup und behält die letzten MAX_BACKUPS.
    Kein neues Backup, wenn das letzte dieselbe Config enthält oder (nur reason "sync") jünger als
    BACKUP_MIN_INTERVAL_S ist. Gibt den Dateinamen zurück, sonst None. Eine ungültige Config ergibt ValueError."""
    if reason not in BACKUP_REASONS:
        raise ValueError(f"Ungültiger Backup-Grund: {reason}")
    config = strip_response_metadata(config)
    validate_config(config, side)
    config = stamp_config(config)
    now = time.time() if now is None else now
    folder = side_paths(side)["backups"]
    os.makedirs(folder, exist_ok=True)
    # Prüfen, Schreiben und Aufräumen unter einer Sperre: zwei Fenster oder Sync und Flash gleichzeitig
    with open(os.path.join(folder, ".lock"), "a", encoding="utf-8") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        names = backup_file_names(folder)
        latest = read_backup_file(os.path.join(folder, names[0])) if names else None
        if latest is not None:
            if config_fingerprint(latest.get("config")) == config_fingerprint(config):
                return None
            created = latest.get("created")
            # Eine zurückgestellte Uhr (created in der Zukunft) sperrt keine Backups
            if (reason == "sync" and isinstance(created, (int, float)) and not isinstance(created, bool)
                    and 0 <= now - created < BACKUP_MIN_INTERVAL_S):
                return None
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime(now)) + f"-{int(now * 1000) % 1000:03d}"
        # Unter der Sperre ist die nächste Nummer eindeutig
        sequence = backup_sequence(names[0]) + 1 if names else 1
        name = f"backup-{sequence:06d}-{stamp}.json"
        saved_at = time.strftime("%Y-%m-%dT%H:%M:%S%z", time.localtime(now))
        write_file_atomic(os.path.join(folder, name),
                          json.dumps({"created": now, "savedAt": saved_at, "reason": reason, "config": config}, indent=2))
        pins = read_backup_pins(folder)
        # Eine unlesbare pins.json hält die Rotation an: kein angeheftetes Backup darf verloren gehen
        if pins is not None:
            remaining = backup_file_names(folder)
            unpinned = [n for n in remaining if backup_id_of(n) not in pins]
            for old in unpinned[MAX_BACKUPS:]:
                try:
                    os.remove(os.path.join(folder, old))
                except FileNotFoundError:
                    pass
            # Pins ohne Datei entfernen, damit pins.json nicht wächst
            alive = {backup_id_of(n) for n in backup_file_names(folder)}
            if pins - alive:
                try:
                    write_backup_pins(folder, pins & alive)
                except OSError:
                    pass  # Das Aufräumen ist optional: das Backup existiert bereits
    return name

def load_backups(side: str = "R") -> dict[str, Any]:
    """Backups einer Hälfte, neueste zuerst: { backups: [{ id, savedAt, reason, config }], skipped }.
    Ein unlesbares oder ungültiges Backup wird übersprungen und nur gezählt."""
    folder = side_paths(side)["backups"]
    stored_pins = read_backup_pins(folder)
    pins = stored_pins or set()
    backups, skipped = [], 0
    for name in backup_file_names(folder):
        data = read_backup_file(os.path.join(folder, name))
        try:
            if data is None:
                raise ValueError("unlesbar")
            config = migrate_config(strip_response_metadata(data.get("config")))
            validate_config(config, side)
        except ValueError:
            skipped += 1
            continue
        reason = data.get("reason") if data.get("reason") in BACKUP_REASONS else "sync"
        saved_at = data.get("savedAt") if isinstance(data.get("savedAt"), str) else ""
        backups.append({"id": backup_id_of(name), "savedAt": saved_at, "reason": reason,
                        "pinned": backup_id_of(name) in pins, "config": config})
    result = {"backups": backups, "skipped": skipped}
    # Nur bei einer unlesbaren pins.json: die Antwort bleibt sonst unverändert
    if stored_pins is None:
        result["pinsUnreadable"] = True
    return result

class NvsEmptyError(RuntimeError):
    """Die gelesene NVS-Partition ist gelöscht (nur 0xFF): es gibt nichts zu sichern."""


NVS_FILE_RE = re.compile(r"^nvs-(\d{6,})-\d{8}-\d{6}-\d{3}\.bin$")


def nvs_backup_names(folder: str) -> list[str]:
    """NVS-Abbilder eines Ordners, neuestes (höchste Nummer) zuerst."""
    try:
        names = os.listdir(folder)
    except FileNotFoundError:
        return []
    matches = [(NVS_FILE_RE.match(n), n) for n in names]
    return [n for _, n in sorted(((int(m.group(1)), n) for m, n in matches if m), reverse=True)]

def save_nvs_image(data: bytes, side: str = "R", now: float | None = None) -> str:
    """Speichert ein NVS-Abbild der Hälfte und behält die letzten MAX_NVS_BACKUPS. Gibt den Dateinamen zurück.
    Ein Abbild mit falscher Größe ergibt ValueError: ein abgebrochenes Lesen darf nie als Sicherung gelten."""
    if len(data) != NVS_SIZE:
        raise ValueError(f"NVS-Abbild hat {len(data)} statt {NVS_SIZE} Bytes.")
    # Eine gelöschte Partition (nur 0xFF) enthält nichts; sie würde sonst gültige Sicherungen verdrängen
    if data.count(0xFF) == len(data):
        raise NvsEmptyError("NVS-Abbild ist leer (gelöschte Partition).")
    now = time.time() if now is None else now
    folder = side_paths(side)["backups"]
    os.makedirs(folder, exist_ok=True)
    # Das Abbild enthält die BLE-Bond-Schlüssel: nur der Nutzer darf den Ordner lesen
    os.chmod(folder, 0o700)
    with open(os.path.join(folder, ".lock"), "a", encoding="utf-8") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        names = nvs_backup_names(folder)
        newest = NVS_FILE_RE.match(names[0]) if names else None
        sequence = int(newest.group(1)) + 1 if newest else 1
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime(now)) + f"-{int(now * 1000) % 1000:03d}"
        name = f"nvs-{sequence:06d}-{stamp}.bin"
        path = os.path.join(folder, name)
        tmp = write_temp_file(path, data)
        os.replace(tmp, path)
        for old in nvs_backup_names(folder)[MAX_NVS_BACKUPS:]:
            remove_quietly(os.path.join(folder, old))
    return name

def load_nvs_backups(side: str = "R") -> dict[str, Any]:
    """NVS-Abbilder einer Hälfte, neuestes zuerst: { backups: [{ id, savedAt }] }. Nur Dateien mit der richtigen Größe."""
    folder = side_paths(side)["backups"]
    backups = []
    for name in nvs_backup_names(folder):
        path = os.path.join(folder, name)
        try:
            if os.path.getsize(path) != NVS_SIZE:
                continue
            saved_at = time.strftime("%Y-%m-%dT%H:%M:%S%z", time.localtime(os.path.getmtime(path)))
        except OSError:
            continue
        backups.append({"id": name[:-len(".bin")], "savedAt": saved_at})
    return {"backups": backups}

def nvs_backup_path(side: str, backup_id: Any) -> str:
    """Pfad eines gespeicherten NVS-Abbilds dieser Hälfte. Nur gültige Namen, nie ein Pfad von außen."""
    if not isinstance(backup_id, str) or not NVS_FILE_RE.match(backup_id + ".bin"):
        raise ValueError("Ungültige NVS-Sicherung.")
    path = os.path.join(side_paths(side)["backups"], backup_id + ".bin")
    try:
        if os.path.getsize(path) != NVS_SIZE:
            raise ValueError("NVS-Sicherung hat die falsche Größe.")
    except FileNotFoundError:
        raise ValueError("NVS-Sicherung nicht gefunden.") from None
    return path
