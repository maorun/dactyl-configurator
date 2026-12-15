#!/usr/bin/env python3
"""App-Start-Smoketest: server.py auf freiem Port, index.html in headless Chrome.

Schlägt fehl bei jeder nicht abgefangenen Ausnahme, jedem Console-Error und jeder statischen Datei,
die server.py ablehnt (HTTP 4xx/5xx). Prüft, dass der Editor nach dem Start Layer 0 der rechten Hälfte zeigt.
Chrome kommt vom Runner (kein npm-Paket). Ohne Chrome wird der Test lokal übersprungen, in CI (CI=true) schlägt er fehl.
"""
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# server.py und seine Domänenmodule server_*.py
SERVER_FILES = sorted(name for name in os.listdir(ROOT) if re.fullmatch(r"server(_[a-z0-9_]+)?\.py", name))
CHROME_NAMES = ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "chrome")
CHROME_MAC = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
CHROME_MAC_HOME = os.path.expanduser("~/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")


def find_chrome():
    env = os.environ.get("CHROME_BIN")
    if env and os.access(env, os.X_OK):
        return env
    for name in CHROME_NAMES:
        found = shutil.which(name)
        if found:
            return found
    for path in (CHROME_MAC, CHROME_MAC_HOME):
        if os.access(path, os.X_OK):
            return path
    return None


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class RunningServer:
    """Startet server.py aus `root` mit eigenem Datenverzeichnis auf einem freien Port.
    Scheitert der Start, räumt __enter__ selbst auf (__exit__ läuft dann nicht). Bei früh endendem Server
    (der Port kann zwischen free_port() und dem Bind vergeben worden sein) folgt ein neuer Versuch."""

    START_ATTEMPTS = 3

    def __init__(self, root):
        self.root = root
        self.port = None
        self.proc = None
        self.log = None
        self.data_dir = tempfile.mkdtemp(prefix="dactyl-smoke-data-")
        self.log_path = os.path.join(self.data_dir, "server.log")

    def __enter__(self):
        try:
            last = ""
            for _ in range(self.START_ATTEMPTS):
                if self._start():
                    return self
                last = self.read_log()
                self._stop()
            raise RuntimeError("server.py startet nicht:\n" + last)
        except BaseException:
            self.cleanup()
            raise

    def _start(self):
        self.port = free_port()
        env = dict(os.environ, DACTYL_PORT=str(self.port), DACTYL_DATA_DIR=os.path.join(self.data_dir, "data"))
        self.log = open(self.log_path, "wb")
        self.proc = subprocess.Popen([sys.executable, os.path.join(self.root, "server.py")], env=env,
                                     stdout=self.log, stderr=subprocess.STDOUT, cwd=self.root)
        deadline = time.time() + 15
        while time.time() < deadline:
            if self.proc.poll() is not None:
                return False
            if self._answers_like_server():
                return self.proc.poll() is None
            time.sleep(0.1)
        return False

    def _answers_like_server(self):
        """Probe mit gültigem Host-Header. Nur server.py liefert die App-Seite (Marker `id="layerButtons"`);
        ein fremder Server auf dem Port besteht die Probe nicht. Der Server-Log bekommt so keine 4xx-Zeile."""
        req = urllib.request.Request(f"http://localhost:{self.port}/", headers={"Host": f"localhost:{self.port}"})
        try:
            with urllib.request.urlopen(req, timeout=1) as resp:
                return b'id="layerButtons"' in resp.read()
        except OSError:
            return False

    def _stop(self):
        if self.proc is not None:
            if self.proc.poll() is None:
                self.proc.terminate()
                try:
                    self.proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    self.proc.kill()
                    self.proc.wait()
            self.proc = None
        if self.log is not None:
            self.log.close()
            self.log = None

    def cleanup(self):
        self._stop()
        shutil.rmtree(self.data_dir, ignore_errors=True)

    def __exit__(self, *exc):
        self.cleanup()

    def read_log(self):
        if self.log is not None:
            self.log.flush()
        with open(self.log_path, "r", errors="replace") as f:
            return f.read()


def load_page(chrome, port):
    """Lädt die Seite in headless Chrome. Gibt (DOM, stderr) zurück. Bei einem Timeout endet die ganze Prozessgruppe."""
    profile = tempfile.mkdtemp(prefix="dactyl-smoke-chrome-")
    proc = None
    try:
        cmd = [chrome, "--headless=new", "--no-sandbox", "--disable-gpu", "--disable-dev-shm-usage",
               "--no-first-run", "--disable-extensions", f"--user-data-dir={profile}",
               "--enable-logging=stderr", "--v=0", "--virtual-time-budget=8000", "--dump-dom",
               f"http://localhost:{port}/"]
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace",
                                start_new_session=True)
        try:
            out, err = proc.communicate(timeout=90)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.communicate()
            raise
        return out, err
    finally:
        if proc is not None:
            try:
                os.killpg(proc.pid, signal.SIGKILL)  # auch nach normalem Ende: Chrome-Hilfsprozesse
            except ProcessLookupError:
                pass
            proc.wait()
        shutil.rmtree(profile, ignore_errors=True)


def console_problems(stderr):
    """Console-Meldungen der Stufe ERROR. Chrome schreibt sie mit --enable-logging=stderr als `ERROR:CONSOLE`;
    nicht abgefangene Ausnahmen kommen als `Uncaught ...` in derselben Zeile."""
    return [line for line in stderr.splitlines() if "ERROR:CONSOLE" in line or "Uncaught" in line]


def refused_requests(server_log):
    """Anfragen, die server.py mit 4xx/5xx beantwortet hat. Nur der Pfad /favicon.ico fehlt absichtlich:
    den fragt der Browser von selbst an."""
    refused = []
    for line in server_log.splitlines():
        m = re.search(r'"[A-Z]+ (\S+) HTTP/[\d.]+" ([45]\d\d) ', line)
        if m and m.group(1).split("?")[0] != "/favicon.ico":
            refused.append(line)
    return refused


def read_text(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write_text(path, text):
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def smoke(root):
    chrome = find_chrome()
    with RunningServer(root) as srv:
        dom, stderr = load_page(chrome, srv.port)
        return dom, console_problems(stderr), refused_requests(srv.read_log()), stderr


ACTIVE_BUTTON = re.compile(r'<button\b[^>]*\bclass="layer-btn active"[^>]*>')


def active_layers(dom):
    """data-layer jedes aktiven Layer-Buttons im gerenderten DOM."""
    layers = []
    for tag in ACTIVE_BUTTON.findall(dom):
        m = re.search(r'data-layer="(\d+)"', tag)
        layers.append(m.group(1) if m else None)
    return layers


def copy_app(dest):
    """Kopiert die Dateien, die server.py ausliefert und braucht, in `dest`."""
    for name in ("index.html", "app.js", *SERVER_FILES, "dactyl_actions.py", "style.css", "default_config.json", "default_config_left.json"):
        src = os.path.join(ROOT, name)
        if os.path.exists(src):
            shutil.copy(src, dest)
    shutil.copytree(os.path.join(ROOT, "js"), os.path.join(dest, "js"))
    shutil.copytree(os.path.join(ROOT, "firmware"), os.path.join(dest, "firmware"),
                    ignore=shutil.ignore_patterns("tests", "DactylSplitKey.h"))


@unittest.skipUnless(find_chrome() or os.environ.get("CI"), "Chrome nicht gefunden (CHROME_BIN setzen)")
class UiSmokeTest(unittest.TestCase):
    def setUp(self):
        if not find_chrome():
            self.fail("Chrome fehlt auf dem CI-Runner")

    def assert_clean_start(self, result):
        dom, problems, refused, stderr = result
        self.assertEqual(refused, [], "server.py lehnt Dateien ab: %s" % refused)
        self.assertEqual(problems, [], "Console-Fehler oder Ausnahmen: %s" % problems)
        self.assertEqual(active_layers(dom), ["0"], "Genau Layer 0 muss aktiv sein")
        self.assertRegex(dom, r'<div class="key-cap[^"]*"[^>]*data-side="R"', "Keine Taste der rechten Hälfte gerendert")
        self.assertNotRegex(dom, r'<div class="key-cap[^"]*"[^>]*data-side="L"', "Die linke Hälfte ist beim Start sichtbar")

    def test_app_starts_cleanly_and_shows_layer0_right(self):
        self.assert_clean_start(smoke(ROOT))

    def _broken_copy(self, mutate):
        """Kontrolllauf mit unveränderter Kopie (muss bestehen), dann Lauf mit der Mutation. Gibt das Ergebnis der Mutation zurück."""
        tmp = tempfile.mkdtemp(prefix="dactyl-smoke-src-")
        try:
            copy_app(tmp)
            self.assert_clean_start(smoke(tmp))
            mutate(tmp)
            return smoke(tmp)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_missing_module_file_fails(self):
        """Fehlt ein importiertes Modul, startet die Seite nicht (die Abhängigkeit steht im Import, nicht im Script-Tag)."""
        def mutate(tmp):
            os.remove(os.path.join(tmp, "js", "editor.js"))
        dom, problems, refused, _ = self._broken_copy(mutate)
        self.assertTrue(any("/js/editor.js" in line and " 404 " in line for line in refused), refused)
        self.assertNotRegex(dom, r'<div class="key-cap[^"]*"[^>]*data-side="R"', "Die Seite darf ohne js/editor.js nicht starten")

    def test_page_sends_csp_and_starts_without_violation(self):
        """Jede Antwort trägt die CSP; die Seite startet unter ihr ohne Console-Fehler (eine Verletzung meldet Chrome als ERROR:CONSOLE)."""
        import http.client
        with RunningServer(ROOT) as srv:
            conn = http.client.HTTPConnection("127.0.0.1", srv.port, timeout=5)
            conn.request("GET", "/index.html", headers={"Host": "localhost:%d" % srv.port})
            resp = conn.getresponse()
            resp.read()
            self.assertIn("default-src 'self'", resp.getheader("Content-Security-Policy", ""))
            conn.close()
            dom, stderr = load_page(find_chrome(), srv.port)
        self.assertEqual(console_problems(stderr), [])
        self.assertNotIn("Content Security Policy", stderr)
        self.assertEqual(active_layers(dom), ["0"])

    def test_csp_blocks_an_inline_script(self):
        """Kontrolle: ein eingeschleustes Inline-Skript läuft nicht und erzeugt eine CSP-Meldung in der Console."""
        def mutate(tmp):
            path = os.path.join(tmp, "index.html")
            write_text(path, read_text(path).replace("</body>", "<script>document.title='pwned'</script></body>"))
        dom, problems, _, stderr = self._broken_copy(mutate)
        # Hauptprüfung: das Skript lief nicht. Die Console-Meldung nennt Chrome je nach Version anders.
        self.assertNotIn("<title>pwned", dom)
        self.assertRegex(stderr, r"Content Security Policy|Refused to execute", stderr[-2000:])

    def test_page_loads_only_app_js_as_module(self):
        """index.html bindet genau ein Skript ein: app.js als Modul; alle anderen laden über import."""
        html = read_text(os.path.join(ROOT, "index.html"))
        self.assertEqual(re.findall(r'<script\b[^>]*>', html), ['<script type="module" src="app.js">'])

    def test_app_js_loads_exactly_once(self):
        """Der Browser kennt ein Modul an seiner URL. Lädt der Einstieg app.js mit Query, die Module importieren app.js ohne:
        app.js läuft zweimal (zwei sideStore, doppelter Start). Der Server-Log zeigt jede Anfrage nach app.js."""
        with RunningServer(ROOT) as srv:
            load_page(find_chrome(), srv.port)
            hits = [line for line in srv.read_log().splitlines() if re.search(r'"GET /app\.js[ ?]', line)]
        self.assertEqual(len(hits), 1, hits)

    def test_entry_url_with_query_loads_app_js_twice(self):
        """Gegenprobe: mit ?v= am Einstieg sieht der Test zwei Anfragen."""
        def mutate(tmp):
            path = os.path.join(tmp, "index.html")
            html, n = re.subn(r'src="app\.js"', 'src="app.js?v=1"', read_text(path), count=1)
            self.assertEqual(n, 1)
            write_text(path, html)
        tmp = tempfile.mkdtemp(prefix="dactyl-smoke-src-")
        try:
            copy_app(tmp)
            mutate(tmp)
            with RunningServer(tmp) as srv:
                load_page(find_chrome(), srv.port)
                hits = [line for line in srv.read_log().splitlines() if re.search(r'"GET /app\.js[ ?]', line)]
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        self.assertEqual(len(hits), 2, hits)

    def test_missing_app_module_entry_fails(self):
        def mutate(tmp):
            path = os.path.join(tmp, "server_http.py")  # APP_MODULES liegt in server_http.py
            src = read_text(path)
            self.assertEqual(src.count('"serial",'), 1)
            write_text(path, src.replace('"serial",', "", 1))
        dom, problems, refused, _ = self._broken_copy(mutate)
        self.assertTrue(any("/js/serial.js" in line and " 404 " in line for line in refused), refused)


if __name__ == "__main__":
    unittest.main(verbosity=2)
