"""HTTP-Handler und Routing des lokalen Servers."""

import http.server
import json
import subprocess
import sys
from urllib.parse import parse_qs, urlsplit
from typing import Any
from server_paths import DIRECTORY, PORT, parse_side
from server_config import (
    ProfileConflict,
    load_config_for_app,
    load_profiles,
    save_config_and_firmware,
    save_config_atomic,
    save_profiles_atomic,
)
from server_backups import BackupNotFound, create_backup, load_backups, load_nvs_backups, set_backup_pin
from server_device import (
    compile_ota_firmware,
    find_arduino_cli,
    flash_firmware,
    list_serial_ports,
    restore_nvs,
)


MAX_BODY_BYTES = 2 * 1024 * 1024


REQUEST_SOCKET_TIMEOUT_S = 10
ALLOWED_HOSTS = {f"localhost:{PORT}", f"127.0.0.1:{PORT}"}
ALLOWED_ORIGINS = {f"http://localhost:{PORT}", f"http://127.0.0.1:{PORT}"}
# Nur diese Web-Assets werden statisch ausgeliefert (kein .git, server.py, Firmware-Quelltext)
STATIC_ALLOWLIST = {
    "/": "index.html", "/index.html": "index.html", "/app.js": "app.js", "/style.css": "style.css",
    "/js/side-profiles.js": "js/side-profiles.js", "/js/side-state.js": "js/side-state.js",
    "/js/side-routing.js": "js/side-routing.js",
    "/js/side-right.js": "js/side-right.js", "/js/side-left.js": "js/side-left.js",
}
# Module der Web-App (ES-Module; app.js importiert sie, index.html lädt nur app.js)
APP_MODULES = ("matrix-constants", "dactyl", "state", "actions", "keycodes", "config-limits", "combo-model", "key-model", "macro-model", "config-model", "device-lines", "timing-advisor", "layer-ops", "layout-lint", "typing-stats", "presets", "layout-diff", "layout-profiles", "layer-overview", "cheat-sheet", "practice", "config-io", "editor", "layer-overview-ui", "combos-table-ui", "on-screen-picker-ui", "key-pairs-ui", "key-overrides-ui", "leader-ui", "combos-ui", "alt-repeats-ui", "macros-ui", "layout-profiles-ui", "flash-log", "editor-events", "ble", "serial",
               "live-monitor", "heatmap", "matrix-test", "diagnostics-ui", "layout-lint-ui", "layer-sheet-ui", "practice-ui", "keyboard-hooks", "config-sync")
STATIC_ALLOWLIST.update({f"/js/{name}.js": f"js/{name}.js" for name in APP_MODULES})


# Zweite Verteidigungslinie gegen HTML-Einschleusung. Skripte nur von der eigenen Herkunft (kein inline, kein eval).
# style-src erlaubt 'unsafe-inline': index.html enthält style-Attribute. Web Bluetooth und Web Serial
# unterliegen keiner CSP-Direktive.
CONTENT_SECURITY_POLICY = (
    "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; "
    "connect-src 'self'; object-src 'none'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'"
)
SECURITY_HEADERS = (
    ("Content-Security-Policy", CONTENT_SECURITY_POLICY),
    ("X-Content-Type-Options", "nosniff"),
    ("Referrer-Policy", "no-referrer"),
)


class ConfiguratorHandler(http.server.SimpleHTTPRequestHandler):
    # Der Server bleibt bewusst single-threaded (Flash-Vorgänge laufen nie parallel).
    # Ein Client, der nach den Headern stockt, darf ihn daher nicht dauerhaft blockieren.
    timeout = REQUEST_SOCKET_TIMEOUT_S

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        super().__init__(*args, directory=DIRECTORY, **kwargs)

    def end_headers(self) -> None:
        self.send_header('Cache-Control', 'no-cache, no-store, must-revalidate')
        self.send_header('Pragma', 'no-cache')
        self.send_header('Expires', '0')
        for name, value in SECURITY_HEADERS:
            self.send_header(name, value)
        super().end_headers()

    def send_json(self, status: int, payload: Any) -> None:
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def check_host(self) -> bool:
        # Schutz gegen DNS-Rebinding: nur exakte lokale Host-Header akzeptieren (auch bei GET)
        if self.headers.get("Host", "") not in ALLOWED_HOSTS:
            self.send_json(403, {"error": "Forbidden host"})
            return False
        return True

    def check_origin(self) -> bool:
        # Browser senden Origin bei Cross-Origin-POSTs immer; ein fehlender Origin stammt von lokalen Clients
        origin = self.headers.get("Origin")
        if origin is not None and origin not in ALLOWED_ORIGINS:
            self.send_json(403, {"error": "Forbidden origin"})
            return False
        return True

    def stream_flash(self, side: str) -> None:
        """Sendet die arduino-cli-Ausgabe als NDJSON (eine JSON-Zeile pro Ereignis), zuletzt das Ergebnis.
        Ohne Content-Length: die Antwort endet mit dem Schließen der Verbindung (HTTP/1.0)."""
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson")
        self.end_headers()
        client_gone = False

        def write_event(event: Any) -> None:
            nonlocal client_gone
            if client_gone:
                return
            try:
                self.wfile.write((json.dumps(event) + "\n").encode("utf-8"))
                self.wfile.flush()
            except OSError:
                # Geschlossenes App-Fenster bricht den Upload nicht ab: ein halber Flash wäre schlimmer
                client_gone = True

        try:
            result = flash_firmware(side, on_output=lambda stage, line: write_event({"type": "log", "stage": stage, "line": line}))
        except Exception as err:
            # Die Header sind gesendet: der Fehler muss als Ergebnis-Zeile kommen, sonst sieht die App nur einen Abbruch
            result = {"success": False, "error": f"Flashen fehlgeschlagen: {err}"}
        write_event(dict(result, type="result"))
        self.close_connection = True

    def stream_compile_ota(self, side: str) -> None:
        """Sendet die Kompilierungs- und Signaturausgabe als NDJSON (eine JSON-Zeile pro Ereignis), zuletzt das Ergebnis.
        Ohne Content-Length: die Antwort endet mit dem Schließen der Verbindung (HTTP/1.0)."""
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson")
        self.end_headers()
        client_gone = False

        def write_event(event: Any) -> None:
            nonlocal client_gone
            if client_gone:
                return
            try:
                self.wfile.write((json.dumps(event) + "\n").encode("utf-8"))
                self.wfile.flush()
            except OSError:
                client_gone = True

        try:
            result = compile_ota_firmware(side, on_output=lambda stage, line: write_event({"type": "log", "stage": stage, "line": line}))
        except Exception as err:
            result = {"success": False, "error": f"OTA-Kompilierung fehlgeschlagen: {err}"}
        write_event(dict(result, type="result"))
        self.close_connection = True

    def read_json_body(self) -> Any:
        raw_len = self.headers.get("Content-Length")
        try:
            length = int(raw_len or "")
        except (TypeError, ValueError):
            self.send_json(400, {"success": False, "error": "Ungültiger Content-Length-Header."})
            return None
        if length < 0:
            self.send_json(400, {"success": False, "error": "Ungültiger Content-Length-Header."})
            return None
        if length > MAX_BODY_BYTES:
            self.send_json(413, {"success": False, "error": "Anfrage zu groß."})
            return None
        try:
            body = json.loads(self.rfile.read(length).decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as e:
            self.send_json(400, {"success": False, "error": f"Ungültiges JSON: {e}"})
            return None
        # None signalisiert den Aufrufern "Fehlerantwort bereits gesendet": JSON null daher hier ablehnen
        if body is None:
            self.send_json(400, {"success": False, "error": "Ungültige Konfiguration: JSON null ist nicht erlaubt."})
            return None
        return body

    def do_GET(self) -> None:
        if not self.check_host():
            return
        path = self.path.split("?", 1)[0]

        if path == "/api/status":
            ports = list_serial_ports()
            self.send_json(200, {
                "status": "ok",
                "app": "dactyl-configurator",
                "port": ports[0] if ports else None,
                "ports": ports,
                "has_arduino_cli": bool(find_arduino_cli())
            })
            return

        if path == "/api/config":
            side = parse_side(self.path)
            if side is None:
                self.send_json(400, {"success": False, "error": "Ungültiger Parameter 'side' (L oder R)."})
                return
            try:
                config = load_config_for_app(side)
            except ValueError as err:
                # Neuere Schema-Version: nicht still durch die Vorlage ersetzen, die App muss aktualisiert werden
                self.send_json(400, {"success": False, "error": str(err)})
                return
            self.send_json(200, config)
            return

        if path == "/api/profiles":
            side = parse_side(self.path)
            if side is None:
                self.send_json(400, {"success": False, "error": "Ungültiger Parameter 'side' (L oder R)."})
                return
            data = load_profiles(side)
            if data is None:
                # Beschädigte Datei nicht still durch eine leere Liste ersetzen: ein Speichern würde sie überschreiben
                self.send_json(500, {"success": False, "error": "Profildatei ist beschädigt oder unlesbar."})
                return
            self.send_json(200, data)
            return

        if path == "/api/backups":
            side = parse_side(self.path)
            if side is None:
                self.send_json(400, {"success": False, "error": "Ungültiger Parameter 'side' (L oder R)."})
                return
            self.send_json(200, load_backups(side))
            return

        if path == "/api/nvs_backups":
            side = parse_side(self.path)
            if side is None:
                self.send_json(400, {"success": False, "error": "Ungültiger Parameter 'side' (L oder R)."})
                return
            self.send_json(200, load_nvs_backups(side))
            return

        if path in STATIC_ALLOWLIST:
            self.path = "/" + STATIC_ALLOWLIST[path]
            super().do_GET()
            return

        self.send_error(404)

    def do_HEAD(self) -> None:
        if not self.check_host():
            return
        path = self.path.split("?", 1)[0]
        if path in STATIC_ALLOWLIST:
            self.path = "/" + STATIC_ALLOWLIST[path]
            super().do_HEAD()
            return
        self.send_error(404)

    def do_POST(self) -> None:
        if not self.check_host() or not self.check_origin():
            return
        path = urlsplit(self.path).path
        side = "R"

        if path in ("/api/save_and_flash", "/api/compile_ota", "/api/config", "/api/profiles", "/api/backups", "/api/nvs_restore"):
            parsed_side = parse_side(self.path)
            if parsed_side is None:
                self.send_json(400, {"success": False, "error": "Ungültiger Parameter 'side' (L oder R)."})
                return
            side = parsed_side

        if path == "/api/open_bluetooth_settings":
            try:
                subprocess.Popen(["open", "x-apple.systempreferences:com.apple.preference.security?Privacy_Bluetooth"])
                self.send_json(200, {"success": True})
            except Exception as e:
                self.send_json(500, {"success": False, "error": str(e)})
            return

        if path == "/api/save_and_flash":
            config = self.read_json_body()
            if config is None:
                return
            try:
                # 1. Validieren, C++ rendern und erst danach Config & .ino der Hälfte atomar schreiben
                save_config_and_firmware(config, side)
            except ValueError as err:
                self.send_json(400, {"success": False, "error": str(err)})
                return
            except Exception as err:
                self.send_json(500, {"success": False, "error": str(err)})
                return
            # Backup vor dem Flash; ein Fehler dabei hält den Flash nicht auf
            try:
                create_backup(config, side, "flash")
            except (OSError, ValueError) as err:
                print(f"[BACKUP] Backup vor dem Flash fehlgeschlagen: {err}", file=sys.stderr)

            # 2. Flashen (nur auf den Port, der sich als diese Hälfte meldet)
            if parse_qs(urlsplit(self.path).query).get("stream") == ["1"]:
                self.stream_flash(side)
                return
            result = flash_firmware(side)
            self.send_json(200 if result.get("success") else 500, result)
            return

        if path == "/api/compile_ota":
            config = self.read_json_body()
            if config is None:
                return
            try:
                # 1. Validieren, C++ rendern und erst danach Config & .ino der Hälfte atomar schreiben
                save_config_and_firmware(config, side)
            except ValueError as err:
                self.send_json(400, {"success": False, "error": str(err)})
                return
            except Exception as err:
                self.send_json(500, {"success": False, "error": str(err)})
                return
            # Backup vor dem Flash; ein Fehler dabei hält den Flash nicht auf
            try:
                create_backup(config, side, "flash")
            except (OSError, ValueError) as err:
                print(f"[BACKUP] Backup vor dem Flash fehlgeschlagen: {err}", file=sys.stderr)

            # 2. Kompilieren & Signieren
            if parse_qs(urlsplit(self.path).query).get("stream") == ["1"]:
                self.stream_compile_ota(side)
                return
            result = compile_ota_firmware(side)
            self.send_json(200 if result.get("success") else 500, result)
            return

        if path == "/api/config":
            config = self.read_json_body()
            if config is None:
                return
            try:
                save_config_atomic(config, side)
            except ValueError as e:
                self.send_json(400, {"success": False, "error": str(e)})
                return
            except OSError as e:
                self.send_json(500, {"success": False, "error": str(e)})
                return
            self.send_json(200, {"success": True})
            return

        if path == "/api/backups":
            # Ein leerer Wert (pin=) bleibt ein Pin-Aufruf und endet bei 404, nicht im Config-Pfad
            query = parse_qs(urlsplit(self.path).query, keep_blank_values=True)
            pin, unpin = query.get("pin"), query.get("unpin")
            pin_values = pin if pin is not None else unpin
            if pin_values is not None:
                if pin is not None and unpin is not None or len(pin_values) != 1:
                    self.send_json(400, {"success": False, "error": "Genau einen Parameter 'pin' oder 'unpin' angeben."})
                    return
                try:
                    set_backup_pin(side, pin_values[0], pin is not None)
                except BackupNotFound as e:
                    self.send_json(404, {"success": False, "error": str(e)})
                    return
                except ValueError as e:
                    self.send_json(400, {"success": False, "error": str(e)})
                    return
                except OSError as e:
                    self.send_json(500, {"success": False, "error": str(e)})
                    return
                self.send_json(200, {"success": True, "pinned": pin is not None})
                return
            config = self.read_json_body()
            if config is None:
                return
            try:
                name = create_backup(config, side, "sync")
            except ValueError as e:
                self.send_json(400, {"success": False, "error": str(e)})
                return
            except OSError as e:
                self.send_json(500, {"success": False, "error": str(e)})
                return
            self.send_json(200, {"success": True, "created": name is not None})
            return

        if path == "/api/nvs_restore":
            data = self.read_json_body()
            if data is None:
                return
            try:
                result = restore_nvs(side, data.get("id") if isinstance(data, dict) else None)
            except ValueError as e:
                self.send_json(400, {"success": False, "error": str(e)})
                return
            self.send_json(200 if result.get("success") else 500, result)
            return

        if path == "/api/profiles":
            data = self.read_json_body()
            if data is None:
                return
            try:
                revision = save_profiles_atomic(data, side)
            except ValueError as e:
                self.send_json(400, {"success": False, "error": str(e)})
                return
            except ProfileConflict as e:
                self.send_json(409, {"success": False, "error": str(e)})
                return
            except OSError as e:
                self.send_json(500, {"success": False, "error": str(e)})
                return
            self.send_json(200, {"success": True, "revision": revision})
            return

        self.send_json(404, {"error": "Not found"})
