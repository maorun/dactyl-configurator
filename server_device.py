"""Serielle Ports, esptool, arduino-cli, Flash und OTA-Build."""

import base64
import fcntl
import glob
import json
import os
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import termios
import time
from collections.abc import Callable
from typing import Any
from server_paths import (
    DIRECTORY,
    NVS_OFFSET,
    NVS_SIZE,
    NVS_TIMEOUT_S,
    SIDES,
    remove_quietly,
    side_paths,
)
from server_backups import NvsEmptyError, nvs_backup_path, save_nvs_image


COMPILE_TIMEOUT_S = 300
UPLOAD_TIMEOUT_S = 180


def find_esptool() -> str | None:
    """esptool aus dem ESP32-Core von arduino-cli (neueste Version), sonst aus dem PATH."""
    root = os.path.expanduser("~/Library/Arduino15/packages/esp32/tools/esptool_py")

    def version_key(path: str) -> Any:
        parts = os.path.basename(os.path.dirname(path)).split(".")
        return [int(p) if p.isdigit() else -1 for p in parts]

    for c in sorted(glob.glob(os.path.join(root, "*", "esptool")), key=version_key, reverse=True):
        if os.access(c, os.X_OK):
            return c
    for name in ("esptool", "esptool.py"):
        found = shutil.which(name)
        if found:
            return found
    return None

def esptool_cmd(esptool: str, port: str, *args: str) -> list[str]:
    # Wie der Upload: 115200 Baud (CH340), Reset in den Bootloader, danach normaler Start
    return [esptool, "--chip", "esp32", "--port", port, "--baud", "115200",
            "--before", "default-reset", "--after", "hard-reset", *args]

def dump_nvs(port: str, side: str = "R", on_line: Callable[[str], None] | None = None) -> Any:
    """Liest die NVS-Partition am Port und speichert sie als Sicherung der Hälfte. Gibt den Namen zurück.
    Ohne esptool, bei einem Fehler oder einer falschen Größe: RuntimeError (nichts gespeichert)."""
    esptool = find_esptool()
    if not esptool:
        raise RuntimeError("esptool wurde nicht gefunden.")
    fd, tmp = tempfile.mkstemp(prefix="dactyl-nvs-", suffix=".bin")
    os.close(fd)
    try:
        cmd = esptool_cmd(esptool, port, "read-flash", hex(NVS_OFFSET), hex(NVS_SIZE), tmp)
        try:
            code, output = run_cli(cmd, NVS_TIMEOUT_S, on_line)
        except subprocess.TimeoutExpired:
            raise RuntimeError(f"NVS-Lesen abgebrochen (Timeout nach {NVS_TIMEOUT_S}s).") from None
        if code != 0:
            raise RuntimeError(f"esptool read-flash fehlgeschlagen: {output[-FLASH_ERROR_TAIL_CHARS:]}")
        with open(tmp, "rb") as f:
            data = f.read()
        try:
            return save_nvs_image(data, side)
        except ValueError as err:
            raise RuntimeError(str(err)) from None
    finally:
        remove_quietly(tmp)

# Eine Sperre für den USB-Zugriff aller Prozesse eines Nutzers (App-Server und npm run flash): zwei Schreiber
# am selben Port würden sich den Upload zerstören. $TMPDIR ist auf macOS je Nutzer gleich, auch für Finder-Apps.
USB_LOCK_FILE = os.path.join(tempfile.gettempdir(), "dactyl-configurator-usb.lock")


def with_usb_lock(func: Callable[..., Any]) -> Callable[..., Any]:
    """Führt func nur aus, wenn kein anderer Flash oder Restore läuft; sonst ein Fehlerergebnis (Phase "port")."""
    def wrapper(*args: Any, **kwargs: Any) -> Any:
        # O_NOFOLLOW: ein fremder Symlink unter /tmp lenkt die Sperre nicht auf eine andere Datei
        try:
            fd = os.open(USB_LOCK_FILE, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
        except OSError as err:
            return {"success": False, "stage": "port", "error": f"USB-Sperre nicht verfügbar ({USB_LOCK_FILE}): {err}"}
        with os.fdopen(fd, "r+") as lock:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                return {"success": False, "stage": "port",
                        "error": "Ein anderer Flash oder NVS-Restore läuft bereits (App oder npm run flash). Bitte warten."}
            return func(*args, **kwargs)
    wrapper.__name__ = func.__name__
    wrapper.__doc__ = func.__doc__
    return wrapper


def restore_nvs(side: str, backup_id: Any, on_output: Callable[[str, str], None] | None = None) -> Any:
    """Schreibt eine NVS-Sicherung der Hälfte zurück nach NVS_OFFSET. Nur auf den Port, der sich als diese Hälfte
    meldet. Eine ungültige Sicherung ergibt ValueError, bevor ein Port berührt wird."""
    path = nvs_backup_path(side, backup_id)
    return restore_nvs_locked(side, path, backup_id, on_output)


@with_usb_lock
def restore_nvs_locked(side: str, path: str, backup_id: Any, on_output: Callable[[str, str], None] | None = None) -> Any:
    label = "linke" if side == "L" else "rechte"
    esptool = find_esptool()
    if not esptool:
        return {"success": False, "error": "esptool wurde nicht gefunden. Bitte den ESP32-Core über arduino-cli installieren."}
    port = find_serial_port(side)
    if not port:
        return {"success": False, "stage": "port", "error": f"Keine {label} Hälfte am USB gefunden."}
    on_line = (lambda line: on_output("nvs", line)) if on_output else None
    # Das Abbild zuerst kopieren: die Sicherung des aktuellen Stands kann das älteste Abbild aufräumen
    with open(path, "rb") as f:
        image = f.read()
    fd, image_path = tempfile.mkstemp(prefix="dactyl-nvs-restore-", suffix=".bin")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(image)
        # Den aktuellen Stand sichern: ein abgebrochenes Schreiben oder ein falsches Abbild bleibt umkehrbar.
        # Eine leere Partition gibt es nicht zu sichern; jeder andere Fehler bricht ab, bevor etwas geschrieben wird.
        try:
            previous = dump_nvs(port, side, on_line)
        except NvsEmptyError:
            previous = None
        except (RuntimeError, OSError) as err:
            return {"success": False, "stage": "nvs", "error": f"Sicherung vor dem Zurückschreiben fehlgeschlagen: {err}"}
        # Das Lesen startet das Board neu: vor dem Schreiben erneut prüfen, dass der Port noch diese Hälfte ist
        if query_device_side(port) != side:
            return {"success": False, "stage": "port", "error": f"Am Port {port} hängt nicht mehr die {label} Hälfte. Nichts geschrieben."}
        cmd = esptool_cmd(esptool, port, "write-flash", hex(NVS_OFFSET), image_path)
        try:
            code, output = run_cli(cmd, NVS_TIMEOUT_S, on_line)
        except FileNotFoundError:
            return {"success": False, "error": "esptool wurde nicht gefunden."}
        except subprocess.TimeoutExpired:
            return {"success": False, "stage": "nvs", "error": f"NVS-Schreiben abgebrochen (Timeout nach {NVS_TIMEOUT_S}s)."}
    finally:
        remove_quietly(image_path)
    if code != 0:
        return {"success": False, "stage": "nvs", "error": output[-FLASH_ERROR_TAIL_CHARS:]}
    return {"success": True, "port": port, "side": side, "id": backup_id, "previousBackup": previous}

def find_arduino_cli() -> str | None:
    cli = shutil.which("arduino-cli")
    if cli:
        return cli
    candidates = [
        "/opt/homebrew/bin/arduino-cli",
        "/opt/homebrew/sbin/arduino-cli",
        "/usr/local/bin/arduino-cli",
        os.path.expanduser("~/bin/arduino-cli"),
        os.path.expanduser("~/.local/bin/arduino-cli"),
    ]
    for c in candidates:
        if os.path.isfile(c) and os.access(c, os.X_OK):
            return c
    return None

def list_serial_ports() -> list[str]:
    return sorted(glob.glob("/dev/cu.usbserial*") + glob.glob("/dev/cu.wchusbserial*"))


DEVICE_INFO_TIMEOUT_S = 5.0
DEVICE_INFO_RETRY_S = 0.5
BOOT_LOG_TIMEOUT_S = 8.0


def open_raw_port(port: str) -> int:
    """Öffnet den Port im Rohmodus (115200 Baud, 8N1) mit gelöschten DTR und RTS: auf dem LOLIN32 Lite lösen
    sie sonst Reset bzw. Bootloader aus. Wirft OSError oder termios.error; der Aufrufer schließt den Deskriptor."""
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        # Rohmodus wie pyserial: blockierender Deskriptor, VMIN/VTIME 0, gelesen wird nur nach select()
        fcntl.fcntl(fd, fcntl.F_SETFL, 0)
        attrs = termios.tcgetattr(fd)
        attrs[0] &= ~(termios.IGNBRK | termios.BRKINT | termios.PARMRK | termios.ISTRIP | termios.INLCR
                      | termios.IGNCR | termios.ICRNL | termios.IXON | termios.IXOFF | termios.IXANY | termios.INPCK)
        attrs[1] &= ~termios.OPOST
        attrs[2] &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB | termios.CRTSCTS)
        attrs[2] |= termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] &= ~(termios.ECHO | termios.ECHONL | termios.ICANON | termios.ISIG | termios.IEXTEN)
        attrs[4] = attrs[5] = termios.B115200
        attrs[6][termios.VMIN] = 0
        attrs[6][termios.VTIME] = 0
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        fcntl.ioctl(fd, termios.TIOCMBIC, (termios.TIOCM_DTR | termios.TIOCM_RTS).to_bytes(4, "little"))
    except BaseException:
        os.close(fd)
        raise
    return fd


def read_boot_log(port: str, timeout_s: float = BOOT_LOG_TIMEOUT_S, markers: Any = (), reset: bool = False) -> Any:
    """Liest den Port bis zu timeout_s Sekunden und gibt den Text zurück; mit markers (Tupel von Texten) endet das
    Lesen, sobald eine Zeile mit einem Marker vollständig ist. reset=True startet das Board vorher mit einem RTS-Puls neu, damit
    der Start-Log vollständig im Lesefenster liegt. Ein Fehler beim Öffnen gibt "" zurück (best effort)."""
    try:
        fd = open_raw_port(port)
    except (OSError, termios.error):
        return ""
    buf = b""
    try:
        if reset:
            rts = termios.TIOCM_RTS.to_bytes(4, "little")
            fcntl.ioctl(fd, termios.TIOCMBIS, rts)
            time.sleep(0.1)
            fcntl.ioctl(fd, termios.TIOCMBIC, rts)
            termios.tcflush(fd, termios.TCIFLUSH)
        deadline = time.monotonic() + timeout_s
        while time.monotonic() < deadline:
            ready, _, _ = select.select([fd], [], [], 0.1)
            if not ready:
                continue
            chunk = os.read(fd, 512)
            if not chunk:
                break
            buf += chunk
            if buf.endswith(b"\n") and any(m.encode("utf-8") in buf for m in markers):
                break
    except (OSError, termios.error):
        pass
    finally:
        os.close(fd)
    return buf.decode("utf-8", "replace")


def query_device_side(port: str, timeout_s: float = DEVICE_INFO_TIMEOUT_S) -> Any:
    """Sendet GET_INFO und liefert DEVICE_INFO.side ("R" ohne Feld = Firmware vor der Erkennung), sonst None.
    DTR und RTS werden gelöscht: auf dem LOLIN32 Lite lösen sie sonst Reset bzw. Bootloader aus."""
    try:
        fd = open_raw_port(port)
    except (OSError, termios.error):
        return None
    try:
        time.sleep(0.3)
        termios.tcflush(fd, termios.TCIFLUSH)
        # Das Öffnen des Ports kann das Board neu starten (der Master braucht für BLE über 1 s bis loop()):
        # GET_INFO wiederholen, bis DEVICE_INFO kommt
        buf = b""
        next_send = 0.0
        deadline = time.monotonic() + timeout_s
        while time.monotonic() < deadline:
            if time.monotonic() >= next_send:
                os.write(fd, b"GET_INFO\n")
                next_send = time.monotonic() + DEVICE_INFO_RETRY_S
            ready, _, _ = select.select([fd], [], [], 0.05)
            if not ready:
                continue
            buf += os.read(fd, 512)
            side = parse_device_side(buf.decode("utf-8", "replace"))
            if side is not None:
                return side
        return None
    except (OSError, termios.error):
        return None
    finally:
        os.close(fd)


def parse_device_side(text: str) -> Any:
    """Hälfte aus der ersten vollständigen DEVICE_INFO-Zeile, None ohne solche Zeile oder bei unbekanntem Wert."""
    # Nur vollständige Zeilen auswerten: die letzte Zeile ohne Zeilenende kann noch abgeschnitten sein
    complete = text.split("\n")[:-1]
    for line in complete:
        line = line.strip()
        if not line.startswith("DEVICE_INFO:"):
            continue
        try:
            info = json.loads(line[len("DEVICE_INFO:"):])
        except ValueError:
            continue
        if not isinstance(info, dict):
            continue
        side = info.get("side", "R")
        return side if side in SIDES else None
    return None


def find_serial_port(side: str = "R") -> Any:
    """Port, dessen Board sich per DEVICE_INFO als diese Hälfte meldet. Nie raten: kein Treffer ergibt None."""
    for port in list_serial_ports():
        if query_device_side(port) == side:
            return port
    return None

# BLE + ESP-NOW (Split-Empfang) passen nicht in die Standard-App-Partition (1,25 MB).
# min_spiffs: 1,875 MB App, NVS-Offset unverändert (0x9000), damit Keymap und macOS-Bond erhalten bleiben.
FIRMWARE_FQBN = "esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs"


# Höchstlänge des Fehlertexts: die ganze Ausgabe ging bereits zeilenweise an die App
FLASH_ERROR_TAIL_CHARS = 8000
# Terminal-Steuerfolgen von esptool (z. B. ESC[1A ESC[2K für Zeile hoch und Zeile löschen): CSI- und OSC-Folgen
# sowie ein einzelnes ESC (ohne das Folgezeichen), dazu übrige Steuerzeichen außer Tab, auch C1 (U+0080..U+009F)
CLI_CONTROL_RE = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]|\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)|[\x00-\x08\x0b-\x1f\x7f-\x9f]")


def strip_terminal_controls(text: str) -> str:
    """Entfernt Terminal-Steuerfolgen, damit die App nur lesbaren Text zeigt."""
    return CLI_CONTROL_RE.sub("", text)


def run_cli(cmd: list[str], timeout_s: float, on_line: Callable[[str], None] | None = None) -> Any:
    """Startet arduino-cli und meldet jede Ausgabezeile (stdout und stderr) sofort an on_line.
    Liefert (returncode, ausgabe). Nach timeout_s wird die ganze Prozessgruppe beendet und TimeoutExpired ausgelöst."""
    # Eigene Prozessgruppe: arduino-cli startet esptool als Kindprozess, der sonst nach dem Abbruch weiterflasht
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=os.environ, start_new_session=True)
    stdout = proc.stdout
    assert stdout is not None  # stdout=PIPE
    fd = stdout.fileno()
    deadline = time.monotonic() + timeout_s
    output = []
    pending = b""

    def emit(raw: Any) -> None:
        # Leere Zeilen entfallen (auch ein \r\n, das auf zwei Stücke verteilt ankommt, und reine Steuerfolgen)
        line = strip_terminal_controls(raw.decode("utf-8", "replace")).rstrip()
        if not line:
            return
        output.append(line)
        if on_line:
            on_line(line)

    try:
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise subprocess.TimeoutExpired(cmd, timeout_s)
            ready, _, _ = select.select([fd], [], [], min(remaining, 0.5))
            if not ready:
                continue
            chunk = os.read(fd, 4096)
            if not chunk:
                break
            # esptool meldet den Upload-Fortschritt mit \r statt \n
            pending += chunk.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
            *lines, pending = pending.split(b"\n")
            for raw in lines:
                emit(raw)
        if pending:
            emit(pending)
        returncode = proc.wait(timeout=max(deadline - time.monotonic(), 1))
    except BaseException:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            proc.kill()
        proc.wait()
        raise
    finally:
        stdout.close()
    return returncode, "\n".join(output)


@with_usb_lock
def flash_firmware(side: str = "R", on_output: Callable[..., None] | None = None) -> Any:
    """on_output(stage, line) erhält jede Zeile von Kompilieren und Upload, sobald arduino-cli sie ausgibt."""
    arduino_cli = find_arduino_cli()
    if not arduino_cli:
        return {"success": False, "error": "arduino-cli wurde nicht im System-Pfad gefunden! Bitte über 'brew install arduino-cli' installieren."}

    def output_for(stage: str) -> Any:
        if on_output is None:
            return None
        return lambda line: on_output(stage, line)

    def status(stage: str, text: str) -> None:
        if on_output is not None:
            on_output(stage, text)

    label = "linke" if side == "L" else "rechte"
    status("port", f"Suche die {label} Hälfte am USB ...")
    port = find_serial_port(side)
    if not port:
        return {"success": False, "stage": "port", "error": f"Keine {label} Hälfte am USB gefunden. Bitte die {label} Hälfte per USB anschließen (andere Programme mit offenem USB-Monitor schließen)."}
    sketch = side_paths(side)["sketch"]

    # 1. Compile
    generate_git_hash(status)
    compile_cmd = [
        arduino_cli, "compile",
        "--fqbn", FIRMWARE_FQBN,
        sketch
    ]
    status("compile", f"Kompiliere die Firmware der {label}n Hälfte (Port {port}) ...")
    try:
        code, output = run_cli(compile_cmd, COMPILE_TIMEOUT_S, output_for("compile"))
        if code != 0:
            return {
                "success": False,
                "stage": "compile",
                "error": output[-FLASH_ERROR_TAIL_CHARS:]
            }
    except FileNotFoundError:
        return {"success": False, "error": "arduino-cli wurde nicht im System-Pfad gefunden!"}
    except subprocess.TimeoutExpired:
        return {"success": False, "stage": "compile", "error": f"Kompilieren abgebrochen (Timeout nach {COMPILE_TIMEOUT_S}s)."}

    # 2. Upload: Das Kompilieren dauert bis zu 300 s. Wurde in der Zeit umgesteckt, kann der Port jetzt die
    # andere Hälfte sein. Deshalb direkt vor dem Upload erneut prüfen.
    status("port", f"Prüfe den Port {port} vor dem Upload ...")
    if query_device_side(port) != side:
        return {"success": False, "stage": "port", "error": f"Am Port {port} hängt nicht mehr die {label} Hälfte. Nichts geflasht; bitte erneut starten."}
    # NVS (Keymap, BLE-Bond) direkt vor dem Upload sichern. Ein Fehler hält den Flash nicht auf: der Upload
    # schreibt die NVS-Partition nicht, und ohne esptool wäre sonst kein Flash möglich.
    status("nvs", f"Sichere die NVS-Partition ({NVS_SIZE // 1024} KB ab {hex(NVS_OFFSET)}) ...")
    try:
        nvs_backup = dump_nvs(port, side, output_for("nvs"))
        status("nvs", f"NVS gesichert: {nvs_backup}")
    except (RuntimeError, OSError) as err:
        nvs_backup = None
        status("nvs", f"⚠️ NVS-Sicherung fehlgeschlagen, Flash läuft weiter: {err}")
    upload_cmd = [
        arduino_cli, "upload",
        "-p", port,
        "--fqbn", FIRMWARE_FQBN,
        "--upload-property", "upload.speed=115200",
        sketch
    ]
    status("upload", f"Lade die Firmware auf {port} hoch ...")
    try:
        code, output = run_cli(upload_cmd, UPLOAD_TIMEOUT_S, output_for("upload"))
    except FileNotFoundError:
        return {"success": False, "error": "arduino-cli wurde nicht im System-Pfad gefunden!"}
    except subprocess.TimeoutExpired:
        return {"success": False, "stage": "upload", "error": f"Upload abgebrochen (Timeout nach {UPLOAD_TIMEOUT_S}s)."}
    if code != 0:
        return {
            "success": False,
            "stage": "upload",
            "error": output[-FLASH_ERROR_TAIL_CHARS:]
        }

    return {"success": True, "port": port, "side": side, "nvsBackup": nvs_backup,
            "message": "Firmware erfolgreich kompiliert und geflasht!"}


def generate_git_hash(status: Callable[[str, str], None] | None = None) -> None:
    """Schreibt DactylGitHash.h (DACTYL_GIT_HASH) in den Sketch der rechten Hälfte, bevor kompiliert wird.
    Ohne Skript oder Git-Checkout (App-Paket) bleibt eine vorhandene Datei, sonst meldet die Firmware "unknown"."""
    script = os.path.join(DIRECTORY, "scripts", "generate-git-hash.sh")
    if not os.path.isfile(script):
        return
    env = dict(os.environ, DACTYL_GIT_HASH_FILE=os.path.join(side_paths("R")["sketch"], "DactylGitHash.h"))
    try:
        subprocess.run(["bash", script], env=env, check=True, capture_output=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as err:
        if status:
            status("compile", f"⚠️ Git-Hash nicht erzeugt, die Firmware meldet \"unknown\": {err}")


def read_firmware_version() -> int:
    ver_path = os.path.join(DIRECTORY, "firmware", "dactyl_right", "DactylVersion.h")
    try:
        with open(ver_path, "r", encoding="utf-8") as f:
            for line in f:
                m = re.match(r"#define\s+DACTYL_FW_VERSION\s+(\d+)", line.strip())
                if m:
                    return int(m.group(1))
    except Exception:
        pass
    return 9


def sign_firmware(data: bytes, priv_pem_path: str | None = None) -> bytes:
    if priv_pem_path is None:
        priv_pem_path = os.environ.get("DACTYL_OTA_PRIV_KEY_FILE", os.path.join(DIRECTORY, ".ota_signing_key.pem"))
    if not os.path.exists(priv_pem_path):
        subprocess.run([sys.executable, os.path.join(DIRECTORY, "scripts", "generate-ota-key.py"), "--if-missing"], check=True)
    with open(priv_pem_path, "rb") as f:
        pem_data = f.read()
    try:
        from cryptography.hazmat.primitives import serialization
        priv_key = serialization.load_pem_private_key(pem_data, password=None)
        return priv_key.sign(data)
    except Exception:
        lines = [line.strip() for line in pem_data.decode("ascii").splitlines() if not line.startswith("---")]
        der = base64.b64decode("".join(lines))
        seed = der[-32:]
        import hashlib
        h = hashlib.sha512(seed).digest()
        a = bytearray(h[:32])
        a[0] &= 248
        a[31] &= 127
        a[31] |= 64
        s = int.from_bytes(a, "little")
        prefix = h[32:]
        p = 2**255 - 19
        q = 2**252 + 27742317777372353535851937790883648493
        d = -121665 * pow(121666, p - 2, p) % p
        def xrecover(y: int) -> int:
            xx = (y * y - 1) * pow(d * y * y + 1, p - 2, p) % p
            x = pow(xx, (p + 3) // 8, p)
            if (x * x - xx) % p != 0:
                x = (x * pow(2, (p - 1) // 4, p)) % p
            if x % 2 != 0:
                x = p - x
            return x
        By = 4 * pow(5, p - 2, p) % p
        Bx = xrecover(By)
        def edwards_add(P: Any, Q: Any) -> Any:
            x1, y1 = P
            x2, y2 = Q
            x3 = (x1 * y2 + y1 * x2) * pow(1 + d * x1 * x2 * y1 * y2, p - 2, p) % p
            y3 = (y1 * y2 + x1 * x2) * pow(1 - d * x1 * x2 * y1 * y2, p - 2, p) % p
            return (x3, y3)
        def scalarmult(P: Any, e: int) -> Any:
            Q = (0, 1)
            while e > 0:
                if e & 1:
                    Q = edwards_add(Q, P)
                P = edwards_add(P, P)
                e >>= 1
            return Q
        A = scalarmult((Bx, By), s)
        Ax, Ay = A
        A_bytes = bytearray(Ay.to_bytes(32, "little"))
        if Ax & 1:
            A_bytes[31] |= 0x80
        r = int.from_bytes(hashlib.sha512(prefix + data).digest(), "little") % q
        R = scalarmult((Bx, By), r)
        Rx, Ry = R
        R_bytes = bytearray(Ry.to_bytes(32, "little"))
        if Rx & 1:
            R_bytes[31] |= 0x80
        k = int.from_bytes(hashlib.sha512(bytes(R_bytes) + bytes(A_bytes) + data).digest(), "little") % q
        S = (r + k * s) % q
        S_bytes = S.to_bytes(32, "little")
        return bytes(R_bytes) + bytes(S_bytes)


def compile_ota_firmware(side: str = "R", on_output: Callable[..., None] | None = None) -> Any:
    arduino_cli = find_arduino_cli()
    if not arduino_cli:
        return {"success": False, "error": "arduino-cli wurde nicht im System-Pfad gefunden! Bitte über 'brew install arduino-cli' installieren."}

    def output_for(stage: str) -> Any:
        if on_output is None:
            return None
        return lambda line: on_output(stage, line)

    def status(stage: str, text: str) -> None:
        if on_output is not None:
            on_output(stage, text)

    label = "linke" if side == "L" else "rechte"
    sketch = side_paths(side)["sketch"]

    status("compile", f"Kompiliere OTA-Firmware der {label}n Hälfte ...")

    # Stelle sicher, dass die OTA-Schlüsseldatei vorhanden ist
    priv_key_file = os.environ.get("DACTYL_OTA_PRIV_KEY_FILE", os.path.join(DIRECTORY, ".ota_signing_key.pem"))
    if not os.path.exists(priv_key_file):
        status("sign", "Erzeuge lokales Ed25519-OTA-Schlüsselpaar ...")
        cmd_gen = [sys.executable, os.path.join(DIRECTORY, "scripts", "generate-ota-key.py"), "--if-missing"]
        code, out = run_cli(cmd_gen, 30, output_for("sign"))
        if code != 0:
            return {"success": False, "stage": "sign", "error": f"OTA-Schlüsselerzeugung fehlgeschlagen: {out}"}

    generate_git_hash(status)
    tmpdir = tempfile.mkdtemp(prefix=f"dactyl_ota_build_{side}_")
    try:
        compile_cmd = [
            arduino_cli, "compile",
            "--fqbn", FIRMWARE_FQBN,
            "--build-path", tmpdir,
            sketch
        ]
        code, output = run_cli(compile_cmd, COMPILE_TIMEOUT_S, output_for("compile"))
        if code != 0:
            return {
                "success": False,
                "stage": "compile",
                "error": output[-FLASH_ERROR_TAIL_CHARS:]
            }

        sketch_name = os.path.basename(sketch)
        bin_path = os.path.join(tmpdir, f"{sketch_name}.bin")
        if not os.path.exists(bin_path):
            bins = [os.path.join(tmpdir, f) for f in os.listdir(tmpdir) if f.endswith(".ino.bin") or f.endswith(".bin")]
            if not bins:
                return {"success": False, "stage": "compile", "error": f"Keine Firmware-Binärdatei in {tmpdir} gefunden!"}
            bin_path = bins[0]

        with open(bin_path, "rb") as f:
            bin_data = f.read()

        status("sign", f"Signiere Firmware ({len(bin_data)} Bytes) mit Ed25519 ...")
        sig = sign_firmware(bin_data, priv_key_file)
        sig_hex = sig.hex()

        fw_version = read_firmware_version()

        status("done", "OTA-Firmware erfolgreich kompiliert und signiert!")
        return {
            "success": True,
            "side": side,
            "size": len(bin_data),
            "signature": sig_hex,
            "fw_version": fw_version,
            "binary_b64": base64.b64encode(bin_data).decode("ascii"),
            "message": "OTA-Firmware erfolgreich kompiliert und signiert!"
        }
    except Exception as err:
        return {"success": False, "stage": "compile", "error": str(err)}
    finally:
        shutil.rmtree(tmpdir, ignore_errors=True)
