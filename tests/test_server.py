import ast
import configparser
import unittest
import base64
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import http.client
import socketserver
import threading
import time
from unittest import mock

# Add parent directory to sys.path
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
import server
import server_device
import server_ino
import server_paths

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
# server.py und seine Domänenmodule server_*.py: jede Datei gehört in Paket und Testkopien
SERVER_FILES = sorted(name for name in os.listdir(ROOT_DIR) if re.fullmatch(r"server(_[a-z0-9_]+)?\.py", name))
MAX_PYTHON_FILE_LINES = 1000

# Eigene USB-Sperre für die Tests: eine laufende App oder ein npm run flash hält sonst die echte Sperre
TEST_USB_LOCK_DIR = tempfile.mkdtemp(prefix="dactyl-test-usb-lock-")
server.USB_LOCK_FILE = os.path.join(TEST_USB_LOCK_DIR, "usb.lock")


def tearDownModule():
    shutil.rmtree(TEST_USB_LOCK_DIR, ignore_errors=True)

def python_files_over_limit(root, limit=MAX_PYTHON_FILE_LINES):
    """Name und Zeilenzahl jeder Datei server*.py in `root` mit mehr als `limit` Zeilen."""
    over = []
    for name in sorted(os.listdir(root)):
        if re.fullmatch(r"server(_[a-z0-9_]+)?\.py", name):
            with open(os.path.join(root, name), encoding="utf-8") as f:
                count = sum(1 for _ in f)
            if count > limit:
                over.append((name, count))
    return over


class ServerModuleLayoutTests(unittest.TestCase):
    def test_server_and_domain_modules_stay_under_line_limit(self):
        self.assertIn("server.py", SERVER_FILES)
        self.assertGreater(len(SERVER_FILES), 1)
        self.assertEqual(python_files_over_limit(ROOT_DIR), [])

    def test_line_limit_check_detects_an_oversized_module(self):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "server_big.py"), "w", encoding="utf-8") as f:
                f.write("x = 1\n" * (MAX_PYTHON_FILE_LINES + 1))
            with open(os.path.join(tmp, "server_ok.py"), "w", encoding="utf-8") as f:
                f.write("x = 1\n" * MAX_PYTHON_FILE_LINES)
            self.assertEqual(python_files_over_limit(tmp), [("server_big.py", MAX_PYTHON_FILE_LINES + 1)])

    def test_setting_a_name_on_server_reaches_the_domain_module(self):
        original = server.run_cli
        try:
            marker = object()
            server.run_cli = marker
            self.assertIs(server_device.run_cli, marker)
        finally:
            server.run_cli = original
        self.assertIs(server_device.run_cli, original)

    def test_deleting_a_name_on_server_reaches_the_domain_module(self):
        server.TEST_ONLY_NAME = 1
        server_device.TEST_ONLY_NAME = 1
        del server.TEST_ONLY_NAME
        self.assertFalse(hasattr(server, "TEST_ONLY_NAME"))
        self.assertFalse(hasattr(server_device, "TEST_ONLY_NAME"))

    def test_main_reads_the_port_from_server_paths_at_call_time(self):
        import server_main
        seen = {}

        class StopServer(Exception):
            pass

        def fake_tcp_server(address, handler):
            seen["address"] = address
            raise StopServer

        original_port, original_dir = server_paths.PORT, server_paths.DATA_DIR
        original_tcp, original_chdir = server_main.socketserver.TCPServer, server_main.os.chdir
        with tempfile.TemporaryDirectory() as tmp:
            try:
                server.PORT = 45678
                server.DATA_DIR = os.path.join(tmp, "data")
                server_main.socketserver.TCPServer = fake_tcp_server
                server_main.os.chdir = lambda path: None
                with self.assertRaises(StopServer):
                    server_main.main()
                self.assertEqual(seen["address"], ("127.0.0.1", 45678))
                self.assertTrue(os.path.isdir(os.path.join(tmp, "data")))
            finally:
                server_main.socketserver.TCPServer = original_tcp
                server_main.os.chdir = original_chdir
                server.PORT = original_port
                server.DATA_DIR = original_dir

    def test_server_reexports_every_domain_name(self):
        for module in server.DOMAIN_MODULES:
            with open(module.__file__, encoding="utf-8") as f:
                tree = ast.parse(f.read())
            for node in tree.body:
                if isinstance(node, (ast.FunctionDef, ast.ClassDef)):
                    names = [node.name]
                elif isinstance(node, ast.Assign):
                    names = [t.id for t in node.targets if isinstance(t, ast.Name)]
                elif isinstance(node, ast.AnnAssign) and isinstance(node.target, ast.Name):
                    names = [node.target.id]
                else:
                    names = []
                for name in names:
                    if not name.startswith("_"):
                        self.assertTrue(hasattr(server, name), f"{module.__name__}.{name} fehlt in server.py")


class TestServerAndCodegen(unittest.TestCase):

    def test_mouse_move_codes_and_combo_rejection(self):
        for code in ("MOUSE_UP", "MOUSE_DOWN", "MOUSE_LEFT_MOVE", "MOUSE_RIGHT_MOVE"):
            with self.subTest(code=code):
                self.assertEqual(server.code_to_cpp(code), f"ACT_{code}")
                self.assertEqual(server.code_to_cpp(f"ACT_{code}"), f"ACT_{code}")
                self.assertIn(f"ACT_{code}", server.generate_keymap_cpp([[[{"tap": code}]]]))
                combo = {"key1": {"r": 0, "c": 0}, "key2": {"r": 0, "c": 1}, "behavior": "KEY_PRESS", "action": code}
                with self.assertRaises(ValueError):
                    server.generate_combos_cpp([combo])
        common = open(os.path.join(os.path.dirname(__file__), "..", "firmware", "dactyl_right", "DactylCommon.h"), encoding="utf-8").read()
        self.assertRegex(common, r"#define ACT_MOUSE_UP\s+0x135")
        self.assertRegex(common, r"#define ACT_MOUSE_RIGHT_MOVE\s+0x138")

    def test_mouse_speed_codes_and_combo_rejection(self):
        common = open(os.path.join(os.path.dirname(__file__), "..", "firmware", "dactyl_right", "DactylCommon.h"), encoding="utf-8").read()
        self.assertRegex(common, r"#define ACT_MOUSE_SLOW\s+0x13B")
        self.assertRegex(common, r"#define ACT_MOUSE_FAST\s+0x13C")
        for code in ("MOUSE_SLOW", "MOUSE_FAST"):
            with self.subTest(code=code):
                self.assertEqual(server.code_to_cpp(code), f"ACT_{code}")
                self.assertEqual(server.code_to_cpp(f"ACT_{code}"), f"ACT_{code}")
                self.assertIn(f"ACT_{code}", server.generate_keymap_cpp([[[{"tap": code}]]]))
                combo = {"key1": {"r": 0, "c": 0}, "key2": {"r": 0, "c": 1}, "behavior": "KEY_PRESS", "action": code}
                with self.assertRaises(ValueError):
                    server.generate_combos_cpp([combo])

    def test_code_to_cpp(self):
        self.assertEqual(server.code_to_cpp("KEY_A"), "'a'")
        self.assertEqual(server.code_to_cpp("KEY_Z"), "'z'")
        self.assertEqual(server.code_to_cpp("KEY_ESC"), "KEY_ESC")
        self.assertEqual(server.code_to_cpp("KEY_RETURN"), "KEY_RETURN")
        self.assertEqual(server.code_to_cpp("KEY_UP_ARROW"), "KEY_UP_ARROW")
        self.assertEqual(server.code_to_cpp("ACT_LAYER_UP"), "ACT_LAYER_UP")
        self.assertEqual(server.code_to_cpp("ACT_LAYER_DOWN"), "ACT_LAYER_DOWN")
        self.assertEqual(server.code_to_cpp("LAYER_LOCK"), "ACT_LAYER_LOCK")
        self.assertEqual(server.code_to_cpp("OSL_0"), "(ACT_OSL_BASE + 0)")
        self.assertEqual(server.code_to_cpp("OSL_7"), "(ACT_OSL_BASE + 7)")
        self.assertEqual(server.code_to_cpp("MOUSE_LEFT"), "ACT_MOUSE_LEFT")
        self.assertEqual(server.code_to_cpp("MOUSE_RIGHT"), "ACT_MOUSE_RIGHT")
        self.assertEqual(server.code_to_cpp("MOUSE_MIDDLE"), "ACT_MOUSE_MIDDLE")
        self.assertEqual(server.code_to_cpp("MOUSE_WHEEL_UP"), "ACT_MOUSE_WHEEL_UP")
        self.assertEqual(server.code_to_cpp("MOUSE_WHEEL_DOWN"), "ACT_MOUSE_WHEEL_DOWN")
        self.assertEqual(server.code_to_cpp("KEY_126"), "126") # Numeric literal (Finding #15)
        self.assertEqual(server.code_to_cpp("~"), "'~'")
        self.assertEqual(server.code_to_cpp("'"), "'\\''")
        self.assertEqual(server.code_to_cpp("\\"), "'\\\\'")
        self.assertEqual(server.code_to_cpp("KEY_NON_US_BACKSLASH"), "KEY_NON_US_BACKSLASH")
        self.assertEqual(server.code_to_cpp("UMLAUT_OE"), "ACT_UMLAUT_OE")
        self.assertEqual(server.code_to_cpp("UMLAUT_SZ"), "ACT_UMLAUT_SZ")
        self.assertEqual(server.code_to_cpp("OSM_LSHIFT"), "ACT_OSM_LSHIFT")
        self.assertEqual(server.code_to_cpp("OSM_RGUI"), "ACT_OSM_RGUI")
        self.assertEqual(server.code_to_cpp("CAPS_WORD"), "ACT_CAPS_WORD")
        self.assertEqual(server.code_to_cpp("REPEAT"), "ACT_REPEAT")
        self.assertEqual(server.code_to_cpp("ALT_REPEAT"), "ACT_ALT_REPEAT")
        self.assertEqual(server.code_to_cpp("DM_REC"), "ACT_DM_REC")
        self.assertEqual(server.code_to_cpp("DM_PLAY"), "ACT_DM_PLAY")
        self.assertEqual(server.code_to_cpp("NONE"), "0")
        self.assertEqual(server.code_to_cpp(""), "0")

    def test_generate_combos_cpp(self):
        combos = [
            {
                "id": "c1",
                "key1": {"r": 2, "c": 1},
                "key2": {"r": 2, "c": 2},
                "behavior": "KEY_PRESS",
                "action": "KEY_ESC"
            },
            {
                "id": "c2",
                "key1": {"r": 2, "c": 1},
                "key2": {"r": 2, "c": 3},
                "behavior": "MODIFIER_HOLD",
                "action": "KEY_LEFT_CTRL"
            }
        ]
        cpp = server.generate_combos_cpp(combos)
        self.assertIn("uint8_t numCombos = 2;", cpp)
        # Ohne Ebenenmaske (alle Ebenen) bleibt die Zeile bei 6 Feldern
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC }", cpp)
        self.assertIn("{ 2, 1, 2, 3, 1, KEY_LEFT_CTRL }", cpp)
        self.assertNotIn("false", cpp)

    def test_generate_settings_cpp(self):
        settings = {
            "deviceName": "Test Dactyl",
            "debounceMs": 8,
            "comboTimeoutMs": 65,
            "tappingTermMs": 250,
            "standbyTimeoutMinutes": 15,
            "sleepTimeoutMinutes": 90
        }
        cpp = server.generate_settings_cpp(settings)
        self.assertIn('String deviceName = "Test Dactyl";', cpp)
        self.assertIn("uint8_t debounceMs = 8;", cpp)
        self.assertIn("uint16_t comboTimeoutMs = 65;", cpp)
        self.assertIn("uint16_t tappingTermMs = 250;", cpp)
        self.assertIn("uint16_t tappingTermMs = 200;", server.generate_settings_cpp({}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"tappingTermMs": 99})
        self.assertIn("uint16_t quickTapMs = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint16_t quickTapMs = 120;", server.generate_settings_cpp({"quickTapMs": 120}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"quickTapMs": 501})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"quickTapMs": -1})
        self.assertIn("uint16_t requirePriorIdleMs = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint16_t requirePriorIdleMs = 120;", server.generate_settings_cpp({"requirePriorIdleMs": 120}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"requirePriorIdleMs": 501})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"requirePriorIdleMs": -1})
        self.assertIn("uint8_t debounceMode = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t debounceMode = 1;", server.generate_settings_cpp({"debounceMode": 1}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"debounceMode": 2})
        self.assertIn("uint8_t retroTap = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t retroTap = 1;", server.generate_settings_cpp({"retroTap": 1}))
        with self.assertRaises(Exception):
            server.generate_settings_cpp({"retroTap": 2})
        self.assertIn("uint8_t chordalHold = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t chordalHold = 1;", server.generate_settings_cpp({"chordalHold": 1}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"chordalHold": 2})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"chordalHold": -1})
        self.assertIn("uint64_t chordalHoldExclusions = 0x0000000000000000ULL;", server.generate_settings_cpp({}))
        self.assertIn("uint64_t chordalHoldExclusions = 0x0000000000000006ULL;", server.generate_settings_cpp({"chordalHoldExclusions": "6"}))
        self.assertIn("0x000003FFFFFFFFFFULL", server.generate_settings_cpp({"chordalHoldExclusions": "3FFFFFFFFFF"}))
        self.assertEqual(server.validate_chordal_ex(None), 0)
        self.assertEqual(server.validate_chordal_ex(""), 0)
        for bad in ("40000000000", "xyz", 5, "00000000000000001", " 6", "6\n", ["6"], True):
            with self.assertRaises(ValueError, msg=repr(bad)) as ctx:
                server.generate_settings_cpp({"chordalHoldExclusions": bad})
            if bad != "40000000000":
                self.assertEqual(str(ctx.exception), "chordalHoldExclusions must be a hex string up to 16 characters")
        self.assertIn("uint8_t autoShift = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint16_t autoShiftMs = 175;", server.generate_settings_cpp({}))
        out = server.generate_settings_cpp({"autoShift": 1, "autoShiftMs": 220})
        self.assertIn("uint8_t autoShift = 1;", out)
        self.assertIn("uint16_t autoShiftMs = 220;", out)
        self.assertIn("uint16_t autoShiftMs = 50;", server.generate_settings_cpp({"autoShiftMs": 50}))
        self.assertIn("uint16_t autoShiftMs = 500;", server.generate_settings_cpp({"autoShiftMs": 500}))
        for mode in (2, 3, 4):
            self.assertIn(f"uint8_t autoShift = {mode};", server.generate_settings_cpp({"autoShift": mode}))
        for bad in ({"autoShift": 5}, {"autoShift": -1}, {"autoShiftMs": 49}, {"autoShiftMs": 501}):
            with self.assertRaises(ValueError):
                server.generate_settings_cpp(bad)
        self.assertIn("uint8_t holdTapMode = 1;", server.generate_settings_cpp({"holdTapMode": 1}))
        self.assertIn("uint8_t holdTapMode = 2;", server.generate_settings_cpp({"holdTapMode": 2}))
        self.assertIn("uint8_t holdTapMode = 0;", server.generate_settings_cpp({}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"holdTapMode": -1})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"holdTapMode": 3})
        self.assertIn("uint32_t standbyTimeoutMinutes = 15;", cpp)
        self.assertIn("uint32_t deepSleepTimeoutMinutes = 90;", cpp)

    def test_caps_led_setting(self):
        self.assertIn("uint8_t capsLedEnabled = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t capsLedEnabled = 1;", server.generate_settings_cpp({"capsLed": 1}))
        for value in (2, -1, "x"):
            with self.assertRaises(ValueError):
                server.generate_settings_cpp({"capsLed": value})

    def test_tri_layer_settings(self):
        cpp = server.generate_settings_cpp({})
        self.assertIn("uint8_t triLayerRules[6] = { 0, 0, 0, 0, 0, 0 };", cpp)
        self.assertIn("uint8_t numTriLayers = 0;", cpp)
        cpp = server.generate_settings_cpp({"triLayers": [{"a": 1, "b": 2, "target": 3}, {"a": 4, "b": 5, "target": 6}]})
        self.assertIn("uint8_t triLayerRules[6] = { 1, 2, 3, 4, 5, 6 };", cpp)
        self.assertIn("uint8_t numTriLayers = 2;", cpp)
        cpp = server.generate_settings_cpp({"triLayers": [{"a": 1, "b": 2, "target": 7}]})
        self.assertIn("uint8_t triLayerRules[6] = { 1, 2, 7, 0, 0, 0 };", cpp)
        self.assertIn("uint8_t numTriLayers = 1;", cpp)
        bad = [
            "x", {"a": 1}, [1], [{"a": 1, "b": 2}], [{"a": 0, "b": 2, "target": 3}], [{"a": 1, "b": 2, "target": 8}],
            [{"a": 1, "b": 1, "target": 3}], [{"a": 1, "b": 2, "target": 2}], [{"a": 1, "b": 2, "target": 1}],
            [{"a": "1", "b": 2, "target": 3}], [{"a": True, "b": 2, "target": 3}],
            [{"a": 1, "b": 2, "target": 3}] * 3,
        ]
        for value in bad:
            with self.assertRaises(ValueError, msg=repr(value)):
                server.generate_settings_cpp({"triLayers": value})
        # Der Marker-Block bleibt in der gerenderten .ino erhalten
        content = "x\n// [[[START_SETTINGS]]]\nold\n// [[[END_SETTINGS]]]\ny"
        out = server.replace_marked_block(content, "SETTINGS", server.generate_settings_cpp({"triLayers": [{"a": 1, "b": 2, "target": 3}]}))
        self.assertIn("numTriLayers = 1;", out)

    def test_code_to_cpp_backslash_survives_ino_substitution(self):
        # Regression: re.sub-Ersatztext darf '\\\\' nicht zu '\\' (ungültiges C++ '\') machen
        layers = [[[{"tap": "KEY_BACKSLASH", "hold": "NONE"}]]]
        content = "a\n// [[[START_KEYMAP]]]\nold\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\nb"
        out = server.render_ino_content(content, {"layers": layers})
        self.assertIn("'\\\\'", out)
        self.assertNotIn("'\\'", out.replace("'\\\\'", ""))

    def test_render_ino_requires_holdmap_marker(self):
        content = "// [[[START_KEYMAP]]]\n// [[[END_KEYMAP]]]"
        with self.assertRaises(ValueError):
            server.render_ino_content(content, {"layers": [[]]})

    def test_holdmap_codegen(self):
        layers = [[[{"tap": "KEY_SPACE", "hold": "MOD_LCTRL"}, {"tap": "NONE", "hold": "MO_1"}]]]
        keymap = server.generate_keymap_cpp(layers)
        holdmap = server.generate_holdmap_cpp(layers)
        self.assertIn("uint16_t HOLDMAP[NUM_LAYERS][6][7]", holdmap)
        self.assertIn("KEY_LEFT_CTRL", holdmap)
        # Hold ohne Tap wirkt wie eine normale Taste und landet in KEYMAP
        self.assertIn("ACT_MO_1", keymap)
        self.assertNotIn("ACT_MO_1", holdmap)

    def test_settings_ranges_match_shared_case_file(self):
        with open(os.path.join(ROOT_DIR, "tests", "settings_ranges.json"), encoding="utf-8") as fh:
            file_data = json.load(fh)
        shared = file_data["settings"]
        commands = [row["command"] for row in shared.values()]
        self.assertEqual(len(commands), len(set(commands)), "Befehl doppelt")
        for name in commands + file_data["commandsWithoutRange"]:
            self.assertRegex(name, r"^SET_[A-Z_]+$")
        self.assertFalse(set(commands) & set(file_data["commandsWithoutRange"]))
        for field, row in shared.items():
            for value in row.get("rejectedInside", []):
                self.assertTrue(row["min"] < value < row["max"], f"{field}: rejectedInside {value}")
        self.assertEqual(sorted(server.SETTINGS_RANGES), sorted(shared), "Einstellung fehlt in der Tabelle oder in der Datei")
        for field, row in shared.items():
            self.assertEqual(tuple(server.SETTINGS_RANGES[field]), (row["min"], row["max"], row["default"]), field)

    def test_tapterm_codegen_and_range(self):
        layers = [[[{"tap": "KEY_J", "hold": "MOD_LCTRL", "tapTerm": 300},
                    {"tap": "KEY_K", "dtap": "KEY_ESC", "tapTerm": 100},
                    {"tap": "KEY_L", "hold": "NONE", "tapTerm": 250},   # ohne Halten/Doppel-Tipp ohne Wirkung
                    {"tap": "KEY_M", "hold": "MOD_LSHIFT"},
                    {"tap": "NONE", "hold": "MO_1", "tapTerm": 400},    # Hold ohne Tap wird zur Taste
                    "KEY_N"]]]
        block = server.generate_tapterm_cpp(layers)
        self.assertIn("uint16_t TAPTERMMAP[NUM_LAYERS][6][7]", block)
        self.assertIn("// [[[START_TAPTERMMAP]]]", block)
        first_row = block.split("{ ", 2)[1].split(" }")[0]
        values = [v.strip() for v in first_row.split(",")]
        self.assertEqual(values[:6], ["300", "100", "0", "0", "0", "0"])
        # Rendering in die Vorlage; eine Vorlage ohne Block bleibt gültig
        content = ("// [[[START_KEYMAP]]]\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n"
                   "// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\n// [[[START_TAPTERMMAP]]]\nold\n// [[[END_TAPTERMMAP]]]\n")
        out = server.render_ino_content(content, {"layers": layers})
        self.assertIn("300", out.split("START_TAPTERMMAP")[1])
        self.assertNotIn("old", out)
        out = server.render_ino_content(content.split("// [[[START_TAPTERMMAP]]]")[0], {"layers": layers})
        self.assertNotIn("TAPTERMMAP", out)
        # Wertebereich: 0 oder 100..500, nur ganze Zahlen
        for bad in (99, 501, -1, 1000, "300", 300.5, True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.validate_config({"layers": [[[{"tap": "KEY_J", "hold": "KEY_B", "tapTerm": bad}]]]})
        for good in (0, 100, 500, None):
            server.validate_config({"layers": [[[{"tap": "KEY_J", "hold": "KEY_B", "tapTerm": good}]]]})
        # Dateien der Firmware tragen den Block (rechts und links)
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(os.path.dirname(os.path.abspath(server.__file__)), ino), encoding="utf-8") as f:
                self.assertIn("// [[[START_TAPTERMMAP]]]", f.read())

    def test_holdflavor_codegen_and_range(self):
        layers = [[[{"tap": "KEY_J", "hold": "MOD_LCTRL", "holdFlavor": 2},
                    {"tap": "KEY_K", "dtap": "KEY_ESC", "holdFlavor": 3},
                    {"tap": "KEY_L", "hold": "NONE", "holdFlavor": 1},   # ohne Halten/Doppel-Tipp ohne Wirkung
                    {"tap": "KEY_M", "hold": "MOD_LSHIFT"},
                    {"tap": "NONE", "hold": "MO_1", "holdFlavor": 1},    # Hold ohne Tap wird zur Taste
                    "KEY_N"]]]
        block = server.generate_holdflavor_cpp(layers)
        self.assertIn("uint16_t HOLDFLAVORMAP[NUM_LAYERS][6][7]", block)
        self.assertIn("// [[[START_HOLDFLAVORMAP]]]", block)
        first_row = block.split("{ ", 2)[1].split(" }")[0]
        values = [v.strip() for v in first_row.split(",")]
        self.assertEqual(values[:6], ["2", "3", "0", "0", "0", "0"])
        # Rendering in die Vorlage; eine Vorlage ohne Block bleibt gültig
        content = ("// [[[START_KEYMAP]]]\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n"
                   "// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\n// [[[START_HOLDFLAVORMAP]]]\nold\n// [[[END_HOLDFLAVORMAP]]]\n")
        out = server.render_ino_content(content, {"layers": layers})
        self.assertIn("2", out.split("START_HOLDFLAVORMAP")[1])
        self.assertNotIn("old", out)
        out = server.render_ino_content(content.split("// [[[START_HOLDFLAVORMAP]]]")[0], {"layers": layers})
        self.assertNotIn("HOLDFLAVORMAP", out)
        # Wertebereich: 0..3, nur ganze Zahlen
        for bad in (4, -1, 100, "2", 1.5, True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.validate_config({"layers": [[[{"tap": "KEY_J", "hold": "KEY_B", "holdFlavor": bad}]]]})
        for good in (0, 1, 2, 3, None):
            server.validate_config({"layers": [[[{"tap": "KEY_J", "hold": "KEY_B", "holdFlavor": good}]]]})
        # Die Obergrenze folgt der Firmware (HOLD_FLAVOR_MAX in DactylLogic.h)
        root = os.path.dirname(os.path.abspath(server.__file__))
        with open(os.path.join(root, "firmware/dactyl_right/DactylLogic.h"), encoding="utf-8") as f:
            self.assertIn("#define HOLD_FLAVOR_MAX (HOLD_MODE_TAP_PREFERRED + 1)", f.read())
        self.assertEqual(server.HOLD_FLAVOR_MAX, 3)
        # Dateien der Firmware tragen den Block (rechts und links)
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(root, ino), encoding="utf-8") as f:
                self.assertIn("// [[[START_HOLDFLAVORMAP]]]", f.read())

    def test_quicktap_codegen_and_range(self):
        layers = [[[{"tap": "KEY_J", "hold": "MOD_LCTRL", "quickTap": 0},      # aus -> Firmwarewert 1
                    {"tap": "KEY_K", "hold": "MOD_LSHIFT", "quickTap": 150},
                    {"tap": "KEY_L", "hold": "NONE", "quickTap": 150},          # ohne Halten ohne Wirkung
                    {"tap": "KEY_M", "hold": "MOD_LSHIFT", "dtap": "KEY_ESC", "quickTap": 150},   # mit Doppel-Tipp ohne Wirkung
                    {"tap": "KEY_N", "hold": "MOD_LSHIFT"},
                    {"tap": "NONE", "hold": "MO_1", "quickTap": 150}]]]   # Hold ohne Tap wird zur Taste: ohne Wirkung
        block = server.generate_quicktap_cpp(layers)
        self.assertIn("uint16_t QUICKTAPMAP[NUM_LAYERS][6][7]", block)
        self.assertIn("// [[[START_QUICKTAPMAP]]]", block)
        first_row = block.split("{ ", 2)[1].split(" }")[0]
        values = [v.strip() for v in first_row.split(",")]
        self.assertEqual(values[:6], ["1", "150", "0", "0", "0", "0"])
        content = ("// [[[START_KEYMAP]]]\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n"
                   "// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\n// [[[START_QUICKTAPMAP]]]\nold\n// [[[END_QUICKTAPMAP]]]\n")
        out = server.render_ino_content(content, {"layers": layers})
        self.assertIn("150", out.split("START_QUICKTAPMAP")[1])
        self.assertNotIn("old", out)
        out = server.render_ino_content(content.split("// [[[START_QUICKTAPMAP]]]")[0], {"layers": layers})
        self.assertNotIn("QUICKTAPMAP", out)
        for bad in (1, 9, 501, -1, "100", 1.5, True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.validate_config({"layers": [[[{"tap": "KEY_J", "hold": "KEY_B", "quickTap": bad}]]]})
        for good in (0, 10, 150, 500, None):
            server.validate_config({"layers": [[[{"tap": "KEY_J", "hold": "KEY_B", "quickTap": good}]]]})
        # Die Grenzen folgen der Firmware
        root = os.path.dirname(os.path.abspath(server.__file__))
        with open(os.path.join(root, "firmware/dactyl_right/DactylLogic.h"), encoding="utf-8") as f:
            src = f.read()
        self.assertIn(f"#define QUICK_TAP_KEY_OFF {server.QUICK_TAP_KEY_OFF}", src)
        self.assertIn(f"#define QUICK_TAP_KEY_MIN_MS {server.QUICK_TAP_KEY_MIN_MS}", src)
        self.assertIn(f"#define QUICK_TAP_MAX_MS {server.QUICK_TAP_KEY_MAX_MS}", src)
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(root, ino), encoding="utf-8") as f:
                self.assertIn("// [[[START_QUICKTAPMAP]]]", f.read())

    def test_dtapmap_codegen(self):
        layers = [[[{"tap": "KEY_J", "hold": "MOD_LCTRL", "dtap": "KEY_ESC"},
                    {"tap": "NONE", "hold": "NONE", "dtap": "KEY_TAB"},
                    {"tap": "KEY_K", "dtap": 5},
                    "KEY_L"]]]
        dtapmap = server.generate_dtapmap_cpp(layers)
        self.assertIn("uint16_t DTAPMAP[NUM_LAYERS][6][7]", dtapmap)
        self.assertIn("KEY_ESC", dtapmap)
        # Doppel-Tipp ohne Tap-Aktion bleibt ohne Wirkung, ungültige Typen werden 0
        self.assertNotIn("KEY_TAB", dtapmap)
        self.assertEqual(server.cell_actions({"tap": "KEY_K", "dtap": 5}), ("KEY_K", "NONE", "NONE"))
        self.assertEqual(server.cell_actions("KEY_L"), ("KEY_L", "NONE", "NONE"))
        self.assertNotIn("KEY_ESC", server.generate_keymap_cpp(layers))
        self.assertNotIn("KEY_ESC", server.generate_holdmap_cpp(layers))

    def test_ttapmap_codegen(self):
        layers = [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "KEY_TAB"},
                    {"tap": "KEY_K", "ttap": "KEY_TAB"},                       # ohne Doppel-Tipp ohne Wirkung
                    {"tap": "NONE", "dtap": "KEY_B", "ttap": "KEY_TAB"},       # ohne Tap ohne Wirkung
                    {"tap": "KEY_L", "dtap": "KEY_ESC", "ttap": "DEEP_SLEEP"},
                    {"tap": "KEY_M", "dtap": "KEY_ESC", "ttap": "MACRO_5"},
                    {"tap": "KEY_N", "dtap": "KEY_ESC", "ttap": 5},            # ungültiger Typ: keine Aktion
                    "KEY_O"]]]
        block = server.generate_ttapmap_cpp(layers)
        self.assertIn("// [[[START_TTAPMAP]]]", block)
        self.assertIn("// [[[END_TTAPMAP]]]", block)
        self.assertIn("uint16_t TTAPMAP[NUM_LAYERS][6][7]", block)
        row0 = [ln for ln in block.splitlines() if ln.strip().startswith("{ KEY_TAB")][0]
        cells = [c.strip() for c in row0.strip().strip("{},").split(",")]
        self.assertEqual(cells[:7], ["KEY_TAB", "0", "0", "ACT_DEEP_SLEEP", "(ACT_MACRO_BASE + 5)", "0", "0"])
        self.assertEqual(server.cell_ttap({"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "KEY_TAB"}), "KEY_TAB")
        self.assertEqual(server.cell_ttap({"tap": "KEY_J", "dtap": "NONE", "ttap": "KEY_TAB"}), "NONE")
        self.assertEqual(server.cell_ttap("KEY_J"), "NONE")
        # Leere Doppel-Tipp-Aktion zählt wie "NONE" (die App liefert dann ebenfalls keine Dreifach-Tipp-Aktion)
        self.assertEqual(server.cell_ttap({"tap": "KEY_J", "dtap": "", "ttap": "KEY_TAB"}), "NONE")
        # Die anderen Maps tragen die Dreifach-Tipp-Aktion nicht
        self.assertNotIn("KEY_TAB", server.generate_dtapmap_cpp(layers))
        self.assertNotIn("KEY_TAB", server.generate_keymap_cpp(layers))
        self.assertNotIn("KEY_TAB", server.generate_holdmap_cpp(layers))

    def test_ttapmap_render_and_validation(self):
        content = ("// [[[START_KEYMAP]]]\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n"
                   "// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\n// [[[START_TTAPMAP]]]\nold\n// [[[END_TTAPMAP]]]\n")
        layers = [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "KEY_TAB"}]]]
        out = server.render_ino_content(content, {"layers": layers})
        self.assertIn("KEY_TAB", out.split("START_TTAPMAP")[1])
        self.assertNotIn("old", out)
        # Ältere Vorlage ohne Block bleibt gültig
        out = server.render_ino_content(content.split("// [[[START_TTAPMAP]]]")[0], {"layers": layers})
        self.assertNotIn("TTAPMAP", out)
        # Bereichsprüfung: ein Aktionscode muss Text sein; Zahlen, Listen und Objekte werden abgelehnt
        for bad in (5, 1.5, True, ["KEY_TAB"], {"a": 1}):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    server.validate_config({"layers": [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": bad}]]]})
        for good in ("KEY_TAB", "NONE", "", None, "DEEP_SLEEP", "MACRO_3"):
            with self.subTest(good=good):
                server.validate_config({"layers": [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": good}]]]})
        # Die Prüfungen der Hälften gelten auch für die Dreifach-Tipp-Aktion
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "HOST_2"}]]]}, "L")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "KEEP_AWAKE"}]]]}, "L")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "DM_REC"}]]]}, "L")
        server.validate_config({"layers": [[[{"tap": "KEY_J", "dtap": "KEY_ESC", "ttap": "HOST_2"}]]]}, "R")

    def test_ttapmap_marker_in_both_sketches_and_fw_version(self):
        root = os.path.join(os.path.dirname(__file__), "..")
        for sketch in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with self.subTest(sketch=sketch):
                with open(os.path.join(root, sketch), encoding="utf-8") as f:
                    src = f.read()
                self.assertIn("// [[[START_TTAPMAP]]]\nuint16_t TTAPMAP[NUM_LAYERS][6][7] = {};\n// [[[END_TTAPMAP]]]", src)
        self.assertGreaterEqual(server.read_firmware_version(), 65)

    def test_render_ino_requires_dtapmap_marker(self):
        content = "// [[[START_KEYMAP]]]\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]"
        with self.assertRaises(ValueError):
            server.render_ino_content(content, {"layers": [[]]})

    def test_combo_injection_rejected(self):
        bad = [{"key1": {"r": "0}; system(\"x\"); //", "c": 1}, "key2": {"r": 2, "c": 2}, "action": "KEY_ESC"}]
        with self.assertRaises(ValueError):
            server.generate_combos_cpp(bad)
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([{"key1": {"r": 6, "c": 0}, "key2": {"r": 2, "c": 2}}])
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([{"key1": {"r": True, "c": 0}, "key2": {"r": 2, "c": 2}}])
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([{"key1": {"r": 1, "c": 0}, "key2": {"r": 2, "c": 2}}] * 17)

    def test_combo_layer_mask_rendering_and_range(self):
        base = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "KEY_PRESS", "action": "KEY_ESC"}
        # Standard: alle Ebenen, die Zeile bleibt unverändert
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC }", server.generate_combos_cpp([base]))
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC }", server.generate_combos_cpp([dict(base, layerMask=255)]))
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC, 5 }", server.generate_combos_cpp([dict(base, layerMask=5)]))
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC, 1 }", server.generate_combos_cpp([dict(base, layerMask=1)]))
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC }", server.generate_combos_cpp([dict(base, layerMask=None)]))
        for bad in (0, 256, -1, "1", 1.5, True, [1]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_combos_cpp([dict(base, layerMask=bad)])
        # Die Prüfung gilt auch für den Speicherpfad
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [dict(base, layerMask=0)]}, "R")
        server.validate_config({"layers": [[]], "combos": [dict(base, layerMask=3)]}, "R")

    def test_combo_third_key_and_window_rendering_and_range(self):
        base = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "KEY_PRESS", "action": "KEY_ESC"}
        # Zwei Tasten ohne Fenster bleiben unverändert
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC }", server.generate_combos_cpp([dict(base, key3=None, windowMs=None)]))
        # Drei Tasten: Maske, r3, c3 und Fenster stehen als Zusatzwerte
        three = server.generate_combos_cpp([dict(base, key3={"r": 2, "c": 3})])
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC, 255, 2, 3, 0 }", three)
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC, 5, 2, 3, 90 }",
                      server.generate_combos_cpp([dict(base, key3={"r": 2, "c": 3}, windowMs=90, layerMask=5)]))
        # Zwei Tasten mit eigenem Fenster: keine dritte Taste (255, 255)
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC, 255, 255, 255, 120 }", server.generate_combos_cpp([dict(base, windowMs=120)]))
        self.assertIn("255, 255, 255, 500 }", server.generate_combos_cpp([dict(base, windowMs=500)]))
        for bad in (0, 9, 501, -1, "40", 40.5, True, [40]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_combos_cpp([dict(base, windowMs=bad)])
        for bad in ({"r": 2, "c": 1}, {"r": 2, "c": 2}, {"r": 6, "c": 0}, {"r": 2, "c": 7}, {"r": True, "c": 0}, "x", 5):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_combos_cpp([dict(base, key3=bad)])
        # Die Prüfung gilt auch für den Speicherpfad
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [dict(base, windowMs=5)]}, "R")
        server.validate_config({"layers": [[]], "combos": [dict(base, key3={"r": 2, "c": 3}, windowMs=60)]}, "R")
        # Eine fehlende Taste der linken Hälfte ist auch als dritte Taste ungültig
        absent_r, absent_c = sorted(server.ABSENT_KEYS["L"])[0]
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [dict(base, key3={"r": absent_r, "c": absent_c})]}, "L")

    def test_settings_validation_and_name_sanitizing(self):
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"debounceMs": 0})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"comboTimeoutMs": "40"})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"sleepTimeoutMinutes": 999})
        cpp = server.generate_settings_cpp({"deviceName": 'Evil"\\\nName'})
        self.assertIn('String deviceName = "EvilName";', cpp)
        names = server.generate_layer_names_cpp(['A"B\\C', 42])
        self.assertIn('"ABC"', names)
        self.assertIn('"Nav & Pfeile"', names)

    def test_save_and_flash_validates_before_writing(self):
        with tempfile.TemporaryDirectory() as d:
            cfg_path = os.path.join(d, "current_config.json")
            ino_path = os.path.join(d, "dactyl_right.ino")
            original_ino = "// [[[START_KEYMAP]]]\nx\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\n// [[[START_DEFAULTS_ID]]]\n// [[[END_DEFAULTS_ID]]]\n"
            with open(ino_path, "w") as f:
                f.write(original_ino)
            with open(cfg_path, "w") as f:
                f.write('{"layers": [[]]}')
            old_cfg, old_ino = server.CONFIG_FILE, server.INO_FILE
            server.CONFIG_FILE, server.INO_FILE = cfg_path, ino_path
            try:
                with self.assertRaises(ValueError):
                    server.save_config_and_firmware({"layers": [[]], "settings": {"debounceMs": 500}})
                with open(ino_path) as f:
                    self.assertEqual(f.read(), original_ino)
                with open(cfg_path) as f:
                    self.assertEqual(f.read(), '{"layers": [[]]}')
                server.save_config_and_firmware({"layers": [[[{"tap": "KEY_A"}]]]})
                with open(ino_path) as f:
                    self.assertIn("'a'", f.read())
                self.assertEqual(sorted(os.listdir(d)), ["current_config.json", "dactyl_right.ino"])
            finally:
                server.CONFIG_FILE, server.INO_FILE = old_cfg, old_ino

    def test_save_and_flash_keeps_both_files_on_second_write_failure(self):
        with tempfile.TemporaryDirectory() as d:
            cfg_path = os.path.join(d, "current_config.json")
            ino_path = os.path.join(d, "dactyl_right.ino")
            original_ino = "// [[[START_KEYMAP]]]\nx\n// [[[END_KEYMAP]]]\n// [[[START_HOLDMAP]]]\n// [[[END_HOLDMAP]]]\n// [[[START_DTAPMAP]]]\n// [[[END_DTAPMAP]]]\n// [[[START_DEFAULTS_ID]]]\n// [[[END_DEFAULTS_ID]]]\n"
            with open(ino_path, "w") as f:
                f.write(original_ino)
            with open(cfg_path, "w") as f:
                f.write('{"layers": [[]]}')
            old_cfg, old_ino, old_write = server.CONFIG_FILE, server.INO_FILE, server.write_temp_file
            server.CONFIG_FILE, server.INO_FILE = cfg_path, ino_path
            calls = []

            def failing_second_write(path, text):
                calls.append(path)
                if len(calls) == 2:
                    raise OSError("disk full")
                return old_write(path, text)

            server.write_temp_file = failing_second_write
            try:
                with self.assertRaises(OSError):
                    server.save_config_and_firmware({"layers": [[[{"tap": "KEY_A"}]]]})
                with open(ino_path) as f:
                    self.assertEqual(f.read(), original_ino)
                with open(cfg_path) as f:
                    self.assertEqual(f.read(), '{"layers": [[]]}')
                self.assertEqual(sorted(os.listdir(d)), ["current_config.json", "dactyl_right.ino"])
            finally:
                server.CONFIG_FILE, server.INO_FILE, server.write_temp_file = old_cfg, old_ino, old_write

    def test_write_files_atomic_rolls_back_on_second_replace_failure(self):
        with tempfile.TemporaryDirectory() as d:
            a, b = os.path.join(d, "a.txt"), os.path.join(d, "b.txt")
            for p, t in ((a, "old-a"), (b, "old-b")):
                with open(p, "w") as f:
                    f.write(t)
            real_replace = server.os.replace
            state = {"n": 0}

            def failing_replace(src, dst):
                state["n"] += 1
                if state["n"] == 2:
                    raise OSError("replace failed")
                return real_replace(src, dst)

            server.os.replace = failing_replace
            try:
                with self.assertRaises(OSError):
                    server.write_files_atomic([(a, "new-a"), (b, "new-b")])
            finally:
                server.os.replace = real_replace
            with open(a) as f:
                self.assertEqual(f.read(), "old-a")
            with open(b) as f:
                self.assertEqual(f.read(), "old-b")
            self.assertEqual(sorted(os.listdir(d)), ["a.txt", "b.txt"])

    def test_write_files_atomic_keeps_original_error_when_rollback_fails(self):
        with tempfile.TemporaryDirectory() as d:
            a, b = os.path.join(d, "a.txt"), os.path.join(d, "b.txt")
            for p, t in ((a, "old-a"), (b, "old-b")):
                with open(p, "w") as f:
                    f.write(t)
            real_replace = server.os.replace
            state = {"n": 0}

            def failing_replace(src, dst):
                state["n"] += 1
                if state["n"] >= 2:  # zweites Ersetzen UND Rollback schlagen fehl
                    raise OSError(f"replace failed #{state['n']}")
                return real_replace(src, dst)

            server.os.replace = failing_replace
            try:
                with self.assertRaises(OSError) as ctx:
                    server.write_files_atomic([(a, "new-a"), (b, "new-b")])
            finally:
                server.os.replace = real_replace
            self.assertEqual(str(ctx.exception), "replace failed #2")
            self.assertEqual(sorted(os.listdir(d)), ["a.txt", "b.txt"])

    def test_validate_config_rejects_malformed_matrix(self):
        bad_configs = [
            {"layers": [None]},
            {"layers": [[[]] * 7]},                       # 7 Zeilen
            {"layers": [[[{"tap": "KEY_A"}] * 8]]},       # 8 Spalten
            {"layers": [["not-a-row"]]},
            {"layers": [[[42]]]},                         # Taste weder Objekt noch Code
        ]
        for cfg in bad_configs:
            with self.assertRaises(ValueError, msg=str(cfg)[:60]):
                server.validate_config(cfg)
        # Kürzere Matrizen bleiben erlaubt
        server.validate_config({"layers": [[], [[{"tap": "KEY_A"}]], [["KEY_B"] * 7] * 6]})

    def test_handler_has_socket_timeout(self):
        self.assertGreater(server.ConfiguratorHandler.timeout or 0, 0)

    def test_key_pairs_codegen_and_validation(self):
        cpp = server.generate_key_pairs_cpp([
            {"first": "KEY_LEFT_SHIFT", "second": "KEY_PERIOD"},
            {"first": "KEY_A", "second": "KEY_S"}
        ])
        self.assertIn("uint8_t numKeyPairs = 2;", cpp)
        self.assertIn("{ KEY_LEFT_SHIFT, '.' }", cpp)
        self.assertIn("{ 'a', 's' }", cpp)
        self.assertIn("{ 0, 0 }", server.generate_key_pairs_cpp([]))
        self.assertIn("{ 0, 0 }", server.generate_key_pairs_cpp(None))
        # Beliebige Tastenpaare: Standardtasten, Modifier, Globe, Media und Maus
        self.assertIn("{ 'a', 200 }", server.generate_key_pairs_cpp([{"first": "KEY_A", "second": "KEY_200"}]))
        self.assertIn("{ ':', 'a' }", server.generate_key_pairs_cpp([{"first": ":", "second": "KEY_A"}]))
        self.assertIn("{ KEY_LEFT_SHIFT, KEY_NON_US_BACKSLASH }",
                      server.generate_key_pairs_cpp([{"first": "KEY_LEFT_SHIFT", "second": "KEY_NON_US_BACKSLASH"}]))
        self.assertIn("{ ACT_MAC_GLOBE, KEY_LEFT_SHIFT }",
                      server.generate_key_pairs_cpp([{"first": "MAC_GLOBE", "second": "KEY_LEFT_SHIFT"}]))
        self.assertIn("{ ACT_MEDIA_MUTE, 'a' }",
                      server.generate_key_pairs_cpp([{"first": "MEDIA_MUTE", "second": "KEY_A"}]))
        self.assertIn("{ ACT_MOUSE_LEFT, KEY_LEFT_SHIFT }",
                      server.generate_key_pairs_cpp([{"first": "MOUSE_LEFT", "second": "KEY_LEFT_SHIFT"}]))
        for bad in ("MO_1", "UMLAUT_AE", "OSM_LSHIFT", "CAPS_WORD", "REPEAT", "ALT_REPEAT", "MOUSE_UP", "PAIR_0", "MACRO_0", "NONE", "", None, 5, "KEY_A; evil",
                    "KEY_0256", "KEY_256", "KEY_300", "KEY_FOO", "\x01"):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_key_pairs_cpp([{"first": "KEY_A", "second": bad}])
        with self.assertRaises(ValueError):
            server.generate_key_pairs_cpp([{"first": "KEY_A", "second": "KEY_B"}] * 17)
        with self.assertRaises(ValueError):
            server.generate_key_pairs_cpp("kaputt")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "keyPairs": [{"first": "MO_1", "second": "KEY_A"}]})

    def test_key_overrides_codegen_and_validation(self):
        cpp = server.generate_key_overrides_cpp([
            {"mods": ["shift"], "key": "KEY_BACKSPACE", "replacement": "KEY_DELETE"},
            {"mods": ["shift", "ctrl"], "key": "KEY_A", "replacement": "KEY_B"},
        ])
        self.assertIn("uint8_t numKeyOverrides = 2;", cpp)
        self.assertIn("{ 2, KEY_BACKSPACE, KEY_DELETE, 255 }", cpp)
        self.assertIn("{ 3, 'a', 'b', 255 }", cpp)
        self.assertIn("{ 0, 0, 0, 0xFF }", server.generate_key_overrides_cpp([]))
        self.assertIn("{ 0, 0, 0, 0xFF }", server.generate_key_overrides_cpp(None))
        bad_entries = (
            {"mods": [], "key": "KEY_A", "replacement": "KEY_B"},                    # kein Modifier
            {"mods": ["foo"], "key": "KEY_A", "replacement": "KEY_B"},               # unbekannter Modifier
            {"mods": "shift", "key": "KEY_A", "replacement": "KEY_B"},               # keine Liste
            {"mods": ["shift"], "key": "KEY_LEFT_SHIFT", "replacement": "KEY_B"},    # Modifier als Taste
            {"mods": ["shift"], "key": "KEY_A", "replacement": "KEY_RIGHT_GUI"},     # Modifier als Ersatz
            {"mods": ["shift"], "key": "KEY_129", "replacement": "KEY_B"},           # Modifier-Code als Zahl
            {"mods": ["shift"], "key": "MO_1", "replacement": "KEY_B"},              # Layer-Code
            {"mods": ["shift"], "key": "PAIR_0", "replacement": "KEY_B"},            # Paar-Code
            {"mods": ["shift"], "key": "KEY_A", "replacement": "NONE"},              # leer
            {"mods": ["shift"], "key": "KEY_A"},                                     # Ersatz fehlt
            "kaputt",
        )
        for bad in bad_entries:
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_key_overrides_cpp([bad])
        with self.assertRaises(ValueError):
            server.generate_key_overrides_cpp([{"mods": ["shift"], "key": "KEY_A", "replacement": "KEY_B"}] * 17)
        with self.assertRaises(ValueError):
            server.generate_key_overrides_cpp("kaputt")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "keyOverrides": [{"mods": [], "key": "KEY_A", "replacement": "KEY_B"}]})

    def test_key_overrides_strict_flag_sets_bit_4(self):
        base = {"mods": ["shift"], "key": "KEY_BACKSPACE", "replacement": "KEY_DELETE"}
        self.assertIn("{ 18, KEY_BACKSPACE, KEY_DELETE, 255 }", server.generate_key_overrides_cpp([dict(base, strict=True)]))
        self.assertIn("{ 2, KEY_BACKSPACE, KEY_DELETE, 255 }", server.generate_key_overrides_cpp([dict(base, strict=False)]))
        with self.assertRaises(ValueError):
            server.generate_key_overrides_cpp([dict(base, strict="ja")])

    def test_key_overrides_render_only_on_the_master(self):
        with open(server.INO_FILE, encoding="utf-8") as f:
            content = f.read()
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        override = [{"mods": ["shift"], "key": "KEY_BACKSPACE", "replacement": "KEY_DELETE"}]
        self.assertEqual(content.count("// [[[START_KEY_OVERRIDES]]]"), 1)
        out = server.render_ino_content(content, dict(cfg, keyOverrides=override))
        self.assertIn("uint8_t numKeyOverrides = 1;", out)
        self.assertIn("{ 2, KEY_BACKSPACE, KEY_DELETE, 255 }", out)
        # Ebenenmaske: Bit i = Ebene i; ungültige Werte werden abgelehnt
        masked = [dict(override[0], layerMask=1)]
        self.assertIn("{ 2, KEY_BACKSPACE, KEY_DELETE, 1 }", server.render_ino_content(content, dict(cfg, keyOverrides=masked)))
        for bad in (0, 256, "x"):
            with self.assertRaises(ValueError):
                server.render_ino_content(content, dict(cfg, keyOverrides=[dict(override[0], layerMask=bad)]))
        # Ohne Schlüssel bleibt die Liste der Vorlage unverändert
        self.assertEqual(server.render_ino_content(content, cfg).count("// [[[START_KEY_OVERRIDES]]]"), 1)
        # Die linke Hälfte hat keine Überschreibungen: die Config wird abgelehnt
        with open(server.LEFT_DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            left_cfg = json.load(f)
        with self.assertRaises(ValueError):
            server.validate_config(dict(left_cfg, keyOverrides=override), "L")
        server.validate_config(dict(left_cfg, keyOverrides=[]), "L")

    def test_alt_repeat_constants_match_firmware(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, rf"#define MAX_ALT_REPEATS\s+{server.MAX_ALT_REPEATS}\b")

    def test_alt_repeat_codegen(self):
        cpp = server.generate_alt_repeats_cpp([
            {"key": "KEY_E", "alt": "KEY_U"},
            {"key": "KEY_LEFT_ARROW", "alt": "KEY_RETURN"},
            {"key": "KEY_129", "alt": "KEY_A"},
        ])
        self.assertIn("// [[[START_ALT_REPEATS]]]", cpp)
        self.assertIn("uint8_t numAltRepeats = 3;", cpp)
        self.assertIn("AltRepeatPair userAltRepeats[MAX_ALT_REPEATS] = {", cpp)
        self.assertIn("{ 'e', 'u' }", cpp)
        self.assertIn("{ 129, 'a' }", cpp)
        self.assertIn("{ 0, 0 }", server.generate_alt_repeats_cpp([]))
        self.assertIn("numAltRepeats = 0;", server.generate_alt_repeats_cpp(None))

    def test_alt_repeat_validation(self):
        ok = {"key": "KEY_E", "alt": "KEY_U"}
        bad_entries = (
            {"key": "KEY_E"},                                  # alt fehlt
            {"key": "KEY_E", "alt": "e"},                      # key gleich alt
            {"key": "NONE", "alt": "KEY_U"},                   # leere Taste
            {"key": "PAIR_0", "alt": "KEY_U"},                 # Paar als Taste
            {"key": "KEY_E", "alt": "MACRO_0"},                # Makro als Alt
            {"key": "KEY_E", "alt": "LEADER"},                 # Aktion statt Taste
            {"key": "KEY_256", "alt": "KEY_U"},                # außerhalb 1..255
            "KEY_E",                                           # kein Objekt
        )
        for entry in bad_entries:
            with self.assertRaises(ValueError, msg=str(entry)):
                server.generate_alt_repeats_cpp([entry])
        with self.assertRaises(ValueError):
            server.generate_alt_repeats_cpp([ok, {"key": "KEY_E", "alt": "KEY_I"}])        # derselbe Auslöser
        with self.assertRaises(ValueError):
            server.generate_alt_repeats_cpp([dict(ok, key=f"KEY_{33 + i}") for i in range(server.MAX_ALT_REPEATS + 1)])
        with self.assertRaises(ValueError):
            server.generate_alt_repeats_cpp("KEY_E")

    def test_alt_repeat_renders_in_both_sketches_and_validates(self):
        entries = [{"key": "KEY_E", "alt": "KEY_U"}]
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino, side, cfg_file in (("firmware/dactyl_right/dactyl_right.ino", "R", server.DEFAULT_CONFIG_FILE),
                                    ("firmware/dactyl_left/dactyl_left.ino", "L", server.LEFT_DEFAULT_CONFIG_FILE)):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                content = f.read()
            with open(cfg_file, encoding="utf-8") as f:
                cfg = json.load(f)
            self.assertEqual(content.count("// [[[START_ALT_REPEATS]]]"), 1, ino)
            self.assertEqual(content.count("// [[[END_ALT_REPEATS]]]"), 1, ino)
            out = server.render_ino_content(content, dict(cfg, altRepeats=entries), side=side)
            self.assertIn("uint8_t numAltRepeats = 1;", out)
            self.assertIn("{ 'e', 'u' }", out)
            self.assertEqual(server.render_ino_content(content, cfg, side=side).count("// [[[START_ALT_REPEATS]]]"), 1)
            server.validate_config(dict(cfg, altRepeats=entries), side)
            with self.assertRaises(ValueError):
                server.validate_config(dict(cfg, altRepeats=[{"key": "NONE", "alt": "KEY_U"}]), side)
        self.assertIn("/js/alt-repeats-ui.js", server.STATIC_ALLOWLIST)

    def test_leader_constants_match_firmware(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_LEADER\s+0x16E")
        self.assertRegex(common, rf"#define MAX_LEADER_SEQS\s+{server.MAX_LEADER_SEQS}\b")
        self.assertRegex(common, rf"#define LEADER_MAX_KEYS\s+{server.LEADER_MAX_KEYS}\b")
        self.assertEqual(server.code_to_cpp("LEADER"), "ACT_LEADER")

    def test_key_lock_code_matches_firmware_and_roundtrips(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_KEY_LOCK\s+0x16F")
        self.assertEqual(server.code_to_cpp("KEY_LOCK"), "ACT_KEY_LOCK")
        self.assertEqual(server.code_to_cpp("ACT_KEY_LOCK"), "ACT_KEY_LOCK")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "KEY_LOCK"}
        server.validate_config(cfg, "R")
        ino = server.render_ino(cfg, "R") if hasattr(server, "render_ino") else None
        if ino is not None:
            self.assertIn("ACT_KEY_LOCK", ino)

    def test_key_lock_is_no_combo_action(self):
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "KEY_LOCK"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_swap_hands_code_matches_firmware_and_is_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_SWAP_HANDS\s+0x18B")
        self.assertEqual(server.code_to_cpp("SWAP_HANDS"), "ACT_SWAP_HANDS")
        self.assertEqual(server.code_to_cpp("ACT_SWAP_HANDS"), "ACT_SWAP_HANDS")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "SWAP_HANDS"}
        server.validate_config(cfg, "R")
        self.assertIn("ACT_SWAP_HANDS", server.generate_keymap_cpp(cfg["layers"]))
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "SWAP_HANDS"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_num_word_code_matches_firmware_and_is_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_NUM_WORD\s+0x18D")
        self.assertEqual(server.code_to_cpp("NUM_WORD"), "ACT_NUM_WORD")
        self.assertEqual(server.code_to_cpp("ACT_NUM_WORD"), "ACT_NUM_WORD")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "NUM_WORD"}
        server.validate_config(cfg, "R")
        self.assertIn("ACT_NUM_WORD", server.generate_keymap_cpp(cfg["layers"]))
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "NUM_WORD"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_tap_toggle_layers_match_firmware_and_are_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_TT_BASE\s+0x193")
        self.assertRegex(common, r"#define NUM_TT_ACTIONS\s+8")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        for n in range(8):
            self.assertEqual(server.code_to_cpp(f"TT_{n}"), f"(ACT_TT_BASE + {n})")
            cfg["layers"][0][2][1] = {"tap": f"TT_{n}"}
            server.validate_config(cfg, "R")
            self.assertIn(f"(ACT_TT_BASE + {n})", server.generate_keymap_cpp(cfg["layers"]))
        combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": 0, "action": "TT_1"}
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([combo])

    def test_tt_keys_match_firmware_and_are_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_TT_UP\s+0x18E")
        self.assertRegex(common, r"#define ACT_TT_DOWN\s+0x18F")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        for name in ("TT_UP", "TT_DOWN"):
            self.assertEqual(server.code_to_cpp(name), "ACT_" + name)
            self.assertEqual(server.code_to_cpp("ACT_" + name), "ACT_" + name)
            cfg["layers"][0][2][1] = {"tap": name}
            server.validate_config(cfg, "R")
            self.assertIn("ACT_" + name, server.generate_keymap_cpp(cfg["layers"]))
            for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
                combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": name}
                with self.assertRaises(ValueError):
                    server.generate_combos_cpp([combo])

    def test_keep_awake_matches_firmware_is_master_only_and_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_KEEP_AWAKE\s+0x190")
        self.assertEqual(server.code_to_cpp("KEEP_AWAKE"), "ACT_KEEP_AWAKE")
        self.assertEqual(server.code_to_cpp("ACT_KEEP_AWAKE"), "ACT_KEEP_AWAKE")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "KEEP_AWAKE"}
        server.validate_config(cfg, "R")
        self.assertIn("ACT_KEEP_AWAKE", server.generate_keymap_cpp(cfg["layers"]))
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "KEEP_AWAKE"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])
        with open(server.LEFT_DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            left = json.load(f)
        left["layers"][0][2][1] = {"tap": "KEEP_AWAKE"}
        with self.assertRaises(ValueError):
            server.validate_config(left, "L")

    def test_deep_sleep_matches_firmware_on_both_halves_and_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_DEEP_SLEEP\s+0x191")
        self.assertEqual(server.code_to_cpp("DEEP_SLEEP"), "ACT_DEEP_SLEEP")
        self.assertEqual(server.code_to_cpp("ACT_DEEP_SLEEP"), "ACT_DEEP_SLEEP")
        for path, side in ((server.DEFAULT_CONFIG_FILE, "R"), (server.LEFT_DEFAULT_CONFIG_FILE, "L")):
            with open(path, encoding="utf-8") as f:
                cfg = json.load(f)
            cfg["layers"][0][2][1] = {"tap": "DEEP_SLEEP"}
            server.validate_config(cfg, side)
            self.assertIn("ACT_DEEP_SLEEP", server.generate_keymap_cpp(cfg["layers"]))
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "DEEP_SLEEP"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_clear_state_matches_firmware_on_both_halves_and_no_combo_action(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_CLEAR_STATE\s+0x192")
        self.assertEqual(server.code_to_cpp("CLEAR_STATE"), "ACT_CLEAR_STATE")
        self.assertEqual(server.code_to_cpp("ACT_CLEAR_STATE"), "ACT_CLEAR_STATE")
        for path, side in ((server.DEFAULT_CONFIG_FILE, "R"), (server.LEFT_DEFAULT_CONFIG_FILE, "L")):
            with open(path, encoding="utf-8") as f:
                cfg = json.load(f)
            cfg["layers"][0][2][1] = {"tap": "CLEAR_STATE"}
            server.validate_config(cfg, side)
            self.assertIn("ACT_CLEAR_STATE", server.generate_keymap_cpp(cfg["layers"]))
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "CLEAR_STATE"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_num_word_layer_setting_renders_and_validates(self):
        self.assertIn("uint8_t numWordLayer = 1;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t numWordLayer = 0;", server.generate_settings_cpp({"numWordLayer": 0}))
        self.assertIn("uint8_t numWordLayer = 7;", server.generate_settings_cpp({"numWordLayer": 7}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"numWordLayer": 8})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"numWordLayer": -1})

    def test_boot_layer_setting_renders_and_validates(self):
        self.assertIn("uint8_t bootLayer = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t bootLayer = 3;", server.generate_settings_cpp({"bootLayer": 3}))
        self.assertIn("uint8_t bootLayer = 7;", server.generate_settings_cpp({"bootLayer": 7}))
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"bootLayer": 8})
        with self.assertRaises(ValueError):
            server.generate_settings_cpp({"bootLayer": -1})

    def test_sentence_case_code_matches_firmware_and_needs_key_press_combo(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_SENTENCE_CASE\s+0x18C")
        self.assertEqual(server.code_to_cpp("SENTENCE_CASE"), "ACT_SENTENCE_CASE")
        self.assertEqual(server.code_to_cpp("ACT_SENTENCE_CASE"), "ACT_SENTENCE_CASE")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "SENTENCE_CASE"}
        server.validate_config(cfg, "R")
        self.assertIn("ACT_SENTENCE_CASE", server.generate_keymap_cpp(cfg["layers"]))
        combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "KEY_PRESS", "action": "SENTENCE_CASE"}
        self.assertIn("ACT_SENTENCE_CASE", server.generate_combos_cpp([combo]))
        combo["behavior"] = "MODIFIER_HOLD"
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([combo])

    def test_ble_host_codes_match_firmware_and_roundtrip(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_HOST_BASE\s+0x188")
        self.assertRegex(common, r"#define NUM_HOST_ACTIONS\s+3")
        for n in (1, 2, 3):
            self.assertEqual(server.code_to_cpp(f"HOST_{n}"), f"(ACT_HOST_BASE + {n - 1})")
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "HOST_2"}
        server.validate_config(cfg, "R")
        self.assertIn("(ACT_HOST_BASE + 1)", server.generate_keymap_cpp(cfg["layers"]))

    def test_ble_host_is_no_combo_action_and_master_only(self):
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "HOST_1"}
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])
        with open(server.LEFT_DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["layers"][0][2][1] = {"tap": "HOST_3"}
        with self.assertRaises(ValueError):
            server.validate_config(cfg, "L")

    def test_leader_codegen(self):
        cpp = server.generate_leader_cpp([
            {"keys": ["KEY_A", "KEY_B"], "action": "MACRO_0"},
            {"keys": ["KEY_C"], "action": "PAIR_2"},
            {"keys": ["KEY_D", "KEY_E", "KEY_F", "KEY_G"], "action": "KEY_Z"},
        ])
        self.assertIn("// [[[START_LEADER]]]", cpp)
        self.assertIn("uint8_t numLeaderSeqs = 3;", cpp)
        self.assertIn("LeaderSeq userLeaderSeqs[MAX_LEADER_SEQS] = {", cpp)
        self.assertIn("{ {'a', 'b', 0, 0}, (ACT_MACRO_BASE + 0) }", cpp)
        self.assertIn("{ {'c', 0, 0, 0}, (ACT_KEY_PAIR_BASE + 2) }", cpp)
        self.assertIn("{ {'d', 'e', 'f', 'g'}, 'z' }", cpp)
        self.assertIn("{ {0, 0, 0, 0}, 0 }", server.generate_leader_cpp([]))
        self.assertIn("numLeaderSeqs = 0;", server.generate_leader_cpp(None))

    def test_leader_validation(self):
        ok = {"keys": ["KEY_A"], "action": "KEY_Z"}
        bad_entries = (
            {"keys": [], "action": "KEY_Z"},                                          # keine Taste
            {"keys": ["KEY_A", "KEY_B", "KEY_C", "KEY_D", "KEY_E"], "action": "KEY_Z"},  # fünf Tasten
            {"keys": "KEY_A", "action": "KEY_Z"},                                     # keine Liste
            {"keys": ["KEY_LEFT_SHIFT"], "action": "KEY_Z"},                          # Modifier als Taste
            {"keys": ["KEY_129"], "action": "KEY_Z"},                                 # Modifier-Code als Zahl
            {"keys": ["PAIR_0"], "action": "KEY_Z"},                                  # Paar als Taste
            {"keys": ["NONE"], "action": "KEY_Z"},                                    # leere Taste
            {"keys": ["KEY_A"], "action": "KEY_LEFT_CTRL"},                           # Modifier als Aktion
            {"keys": ["KEY_A"], "action": "MO_1"},                                    # Layer-Aktion
            {"keys": ["KEY_A"], "action": "NONE"},                                    # keine Aktion
            {"keys": ["KEY_A"], "action": "LEADER"},                                  # Leader in Leader
            {"keys": ["KEY_A"], "action": "PAIR_16"},                                 # Paar außerhalb
            {"keys": ["KEY_A"]},                                                      # Aktion fehlt
            "kaputt",
        )
        for bad in bad_entries:
            with self.subTest(entry=bad), self.assertRaises(ValueError):
                server.generate_leader_cpp([bad])
        with self.assertRaises(ValueError):
            server.generate_leader_cpp("x")
        with self.assertRaises(ValueError):
            server.generate_leader_cpp([ok, {"keys": ["KEY_A"], "action": "KEY_Y"}])  # dieselben Tasten
        with self.assertRaises(ValueError):
            server.generate_leader_cpp([{"keys": [f"KEY_{n}"], "action": "KEY_Z"} for n in range(4, 21)])  # 17 Einträge
        server.generate_leader_cpp([{"keys": [f"KEY_{n}"], "action": "KEY_Z"} for n in range(4, 20)])  # 16 Einträge

    def test_leader_errors_name_the_leader_feature(self):
        for bad in ({"keys": ["KEY_LEFT_SHIFT"], "action": "KEY_Z"}, {"keys": ["KEY_A"], "action": "KEY_LEFT_CTRL"},
                    {"keys": ["KEY_A"], "action": "NONE"}):
            with self.subTest(entry=bad), self.assertRaises(ValueError) as ctx:
                server.generate_leader_cpp([bad])
            self.assertIn("Leader-Sequenz", str(ctx.exception))
            self.assertNotIn("Überschreibung", str(ctx.exception))

    def test_leader_named_key_without_known_value_is_rejected(self):
        with mock.patch.object(server, "keycode_values", return_value={}):
            with self.assertRaises(ValueError):
                server.generate_leader_cpp([{"keys": ["KEY_RETURN"], "action": "KEY_Z"}])

    def test_leader_keys_with_leading_zero_render_as_decimal(self):
        # KEY_0200 wäre in C++ ein Oktal-Literal (0x80, ein Modifier)
        self.assertEqual(server.standard_key_member_cpp("KEY_0200", "keys"), "200")
        self.assertIn("{ {200, 0, 0, 0}, ", server.generate_leader_cpp([{"keys": ["KEY_0200"], "action": "KEY_Z"}]))
        self.assertEqual(server.standard_key_member_cpp("KEY_097", "keys"), "97")
        with self.assertRaises(ValueError):
            server.generate_leader_cpp([{"keys": ["KEY_0128"], "action": "KEY_Z"}])   # Modifier

    def test_leader_digit_keys_are_ascii_and_match_the_app(self):
        # KEY_0 .. KEY_9 sind Zifferntasten ('0'..'9'), kein Zahlenwert 0..9
        self.assertEqual(server.standard_key_member_cpp("KEY_5", "keys"), "'5'")
        self.assertEqual(server.standard_key_member_cpp("KEY_0", "keys"), "'0'")
        self.assertIn("{ {'0', 0, 0, 0}, ", server.generate_leader_cpp([{"keys": ["KEY_0"], "action": "KEY_Z"}]))
        for a, b in (("KEY_5", "5"), ("KEY_0", "0")):
            with self.subTest(a=a), self.assertRaises(ValueError):
                server.generate_leader_cpp([{"keys": [a], "action": "KEY_Z"}, {"keys": [b], "action": "KEY_Y"}])
        # Zahlenwerte bleiben Zahlen, auch zweistellig
        self.assertEqual(server.standard_key_member_cpp("KEY_53", "keys"), "53")
        with self.assertRaises(ValueError):
            server.generate_leader_cpp([{"keys": ["KEY_5"], "action": "KEY_Z"}, {"keys": ["KEY_53"], "action": "KEY_Y"}])

    def test_digit_keys_render_as_ascii_for_pairs_macros_and_overrides(self):
        # standard_key_member_cpp speist auch Paare, Makros und Überschreibungen: KEY_0 und KEY_5 bleiben Zifferntasten
        self.assertIn("'0'", server.generate_key_pairs_cpp([{"first": "KEY_0", "second": "KEY_5"}]))
        self.assertIn("'5'", server.generate_key_pairs_cpp([{"first": "KEY_0", "second": "KEY_5"}]))
        macro = server.generate_macros_cpp([{"name": "d", "steps": [{"type": "tap", "code": "KEY_0"}, {"type": "tap", "code": "KEY_5"}]}])
        self.assertIn("'0'", macro)
        self.assertIn("'5'", macro)
        ovr = server.generate_key_overrides_cpp([{"mods": ["shift"], "key": "KEY_5", "replacement": "KEY_0"}])
        self.assertIn("'5'", ovr)
        self.assertIn("'0'", ovr)

    def test_keycode_values_are_not_cached_when_empty(self):
        saved = server_ino._KEYCODE_VALUES
        saved_ino = server.INO_FILE
        try:
            server_ino._KEYCODE_VALUES = None
            server.INO_FILE = os.path.join(tempfile.gettempdir(), "no-such-dir", "x.ino")
            self.assertEqual(server.keycode_values(), {})
            self.assertIsNone(server_ino._KEYCODE_VALUES)       # ein Fehlschlag wird nicht gemerkt
            server.INO_FILE = saved_ino
            self.assertIn("KEY_RETURN", server.keycode_values())
        finally:
            server_ino._KEYCODE_VALUES = saved
            server.INO_FILE = saved_ino

    def test_leader_duplicate_check_compares_key_values(self):
        for other in ("KEY_97", "a", "KEY_097"):
            with self.subTest(other=other), self.assertRaises(ValueError):
                server.generate_leader_cpp([{"keys": ["KEY_97"], "action": "KEY_Z"}, {"keys": [other], "action": "KEY_Y"}]
                                           if other != "KEY_97" else
                                           [{"keys": ["a"], "action": "KEY_Z"}, {"keys": [other], "action": "KEY_Y"}])
        with self.assertRaises(ValueError):
            server.generate_leader_cpp([{"keys": ["KEY_RETURN"], "action": "KEY_Z"}, {"keys": ["KEY_176"], "action": "KEY_Y"}])
        # Verschiedene Folgen bleiben gültig, auch mit gleichem Anfang
        server.generate_leader_cpp([{"keys": ["a"], "action": "KEY_Z"}, {"keys": ["a", "b"], "action": "KEY_Y"}])

    def test_leader_renders_in_both_sketches_and_validates_on_both_sides(self):
        seqs = [{"keys": ["KEY_A", "KEY_B"], "action": "KEY_Z"}]
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino, side, cfg_file in (("firmware/dactyl_right/dactyl_right.ino", "R", server.DEFAULT_CONFIG_FILE),
                                    ("firmware/dactyl_left/dactyl_left.ino", "L", server.LEFT_DEFAULT_CONFIG_FILE)):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                content = f.read()
            with open(cfg_file, encoding="utf-8") as f:
                cfg = json.load(f)
            self.assertEqual(content.count("// [[[START_LEADER]]]"), 1, ino)
            self.assertEqual(content.count("// [[[END_LEADER]]]"), 1, ino)
            out = server.render_ino_content(content, dict(cfg, leaderSequences=seqs), side=side)
            self.assertIn("uint8_t numLeaderSeqs = 1;", out)
            self.assertIn("{ {'a', 'b', 0, 0}, 'z' }", out)
            # Ohne Schlüssel bleibt die Liste der Vorlage unverändert
            self.assertEqual(server.render_ino_content(content, cfg, side=side).count("// [[[START_LEADER]]]"), 1)
            server.validate_config(dict(cfg, leaderSequences=seqs), side)
            with self.assertRaises(ValueError):
                server.validate_config(dict(cfg, leaderSequences=[{"keys": [], "action": "KEY_Z"}]), side)

    def test_leader_timeout_setting(self):
        self.assertEqual(server.SETTINGS_RANGES["leaderTimeoutMs"], (100, 5000, 1000))
        self.assertIn("uint16_t leaderTimeoutMs = 1000;", server.generate_settings_cpp({}))
        self.assertIn("uint16_t leaderTimeoutMs = 750;", server.generate_settings_cpp({"leaderTimeoutMs": 750}))
        for bad in (99, 5001, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"leaderTimeoutMs": bad})
        # Beide Sketches tragen die Einstellung im Settings-Block
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                self.assertIn("uint16_t leaderTimeoutMs", f.read(), ino)

    def test_one_shot_timeout_setting(self):
        self.assertEqual(server.SETTINGS_RANGES["oneShotTimeoutMs"], (0, 10000, 0))
        self.assertIn("uint16_t oneShotTimeoutMs = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint16_t oneShotTimeoutMs = 1500;", server.generate_settings_cpp({"oneShotTimeoutMs": 1500}))
        self.assertIn("uint16_t oneShotTimeoutMs = 500;", server.generate_settings_cpp({"oneShotTimeoutMs": 500}))
        for bad in (1, 499, 10001, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"oneShotTimeoutMs": bad})
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                self.assertIn("uint16_t oneShotTimeoutMs", f.read(), ino)

    def test_auto_mouse_settings(self):
        self.assertEqual(server.SETTINGS_RANGES["autoMouseLayer"], (0, 255, 255))
        self.assertEqual(server.SETTINGS_RANGES["mouseTimeoutMs"], (100, 2000, 500))
        default = server.generate_settings_cpp({})
        self.assertIn("uint8_t autoMouseLayer = 255;", default)
        self.assertIn("uint16_t mouseTimeoutMs = 500;", default)
        for layer in (0, 3, 7, 255):
            self.assertIn(f"uint8_t autoMouseLayer = {layer};", server.generate_settings_cpp({"autoMouseLayer": layer}))
        for ms in (100, 750, 2000):
            self.assertIn(f"uint16_t mouseTimeoutMs = {ms};", server.generate_settings_cpp({"mouseTimeoutMs": ms}))
        for bad in (8, 100, 254, 256, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"autoMouseLayer": bad})
        for bad in (0, 99, 2001, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"mouseTimeoutMs": bad})
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                src = f.read()
            self.assertIn("uint8_t autoMouseLayer", src, ino)
            self.assertIn("uint16_t mouseTimeoutMs", src, ino)

    def test_mouse_speed_settings(self):
        self.assertEqual(server.SETTINGS_RANGES["mouseMaxStep"], (4, 64, 16))
        self.assertEqual(server.SETTINGS_RANGES["mouseAccelMs"], (20, 300, 80))
        default = server.generate_settings_cpp({})
        self.assertIn("uint8_t mouseMaxStep = 16;", default)
        self.assertIn("uint16_t mouseAccelMs = 80;", default)
        for step in (4, 32, 64):
            self.assertIn(f"uint8_t mouseMaxStep = {step};", server.generate_settings_cpp({"mouseMaxStep": step}))
        for ms in (20, 150, 300):
            self.assertIn(f"uint16_t mouseAccelMs = {ms};", server.generate_settings_cpp({"mouseAccelMs": ms}))
        for bad in (0, 3, 65, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"mouseMaxStep": bad})
        for bad in (0, 19, 301, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"mouseAccelMs": bad})
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                src = f.read()
            self.assertIn("uint8_t mouseMaxStep", src, ino)
            self.assertIn("uint16_t mouseAccelMs", src, ino)

    def test_layer_timeout_setting(self):
        self.assertEqual(server.SETTINGS_RANGES["layerLockTimeoutMinutes"], (0, 60, 0))
        self.assertIn("uint8_t layerLockTimeoutMinutes = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint8_t layerLockTimeoutMinutes = 60;", server.generate_settings_cpp({"layerLockTimeoutMinutes": 60}))
        for bad in (-1, 61, "x"):
            with self.assertRaises(ValueError):
                server.generate_settings_cpp({"layerLockTimeoutMinutes": bad})
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(ino) as f:
                self.assertIn("uint8_t layerLockTimeoutMinutes", f.read(), ino)
        self.assertEqual(server.SETTINGS_RANGES["layerTimeoutMs"], (0, 60000, 0))
        self.assertIn("uint16_t layerTimeoutMs = 0;", server.generate_settings_cpp({}))
        self.assertIn("uint16_t layerTimeoutMs = 5000;", server.generate_settings_cpp({"layerTimeoutMs": 5000}))
        self.assertIn("uint16_t layerTimeoutMs = 1000;", server.generate_settings_cpp({"layerTimeoutMs": 1000}))
        for bad in (1, 999, 60001, -1, "x", True):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_settings_cpp({"layerTimeoutMs": bad})
        base = os.path.dirname(os.path.abspath(server.__file__))
        for ino in ("firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"):
            with open(os.path.join(base, ino), encoding="utf-8") as f:
                self.assertIn("uint16_t layerTimeoutMs", f.read(), ino)

    def test_leader_is_no_combo_action(self):
        for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": "LEADER"}
            with self.subTest(behavior=behavior), self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_leader_key_is_allowed_on_both_halves(self):
        layer = [[{"tap": "NONE"}] * 7 for _ in range(6)]
        layer[2] = list(layer[2])
        layer[2][1] = {"tap": "LEADER", "hold": "NONE"}
        server.validate_config({"layers": [layer]}, "R")
        server.validate_config({"layers": [layer]}, "L")

    def test_leader_ui_module_is_served(self):
        self.assertIn("/js/leader-ui.js", server.STATIC_ALLOWLIST)

    def test_pair_action_code_maps_to_firmware_constant(self):
        self.assertEqual(server.code_to_cpp("PAIR_0"), "(ACT_KEY_PAIR_BASE + 0)")
        self.assertEqual(server.code_to_cpp("PAIR_15"), "(ACT_KEY_PAIR_BASE + 15)")
        self.assertEqual(server.code_to_cpp("PAIR_16"), "0")
        self.assertEqual(server.code_to_cpp("PAIR_x"), "0")
        cpp = server.generate_keymap_cpp([[[{"tap": "PAIR_3", "hold": "PAIR_4"}]]])
        self.assertIn("(ACT_KEY_PAIR_BASE + 3)", cpp)
        self.assertIn("(ACT_KEY_PAIR_BASE + 4)", server.generate_holdmap_cpp([[[{"tap": "KEY_A", "hold": "PAIR_4"}]]]))

    def test_real_ino_renders_with_all_markers(self):
        with open(server.INO_FILE, encoding="utf-8") as f:
            content = f.read()
        # Versionierte Vorlage (current_config.json ist lokaler Laufzeitzustand und fehlt in CI)
        with open(server.DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        server.validate_config(cfg)
        out = server.render_ino_content(content, cfg)
        for marker in ("KEYMAP", "HOLDMAP", "DTAPMAP", "LAYER_NAMES", "COMBOS", "KEY_PAIRS", "KEY_OVERRIDES", "MACROS", "SETTINGS"):
            self.assertEqual(out.count(f"// [[[START_{marker}]]]"), 1)
        out = server.render_ino_content(content, dict(cfg, keyPairs=[{"first": "KEY_LEFT_SHIFT", "second": "KEY_PERIOD"}]))
        self.assertIn("uint8_t numKeyPairs = 1;", out)
        out = server.render_ino_content(content, dict(cfg, macros=[{"name": "x", "steps": [{"type": "tap", "code": "KEY_A"}]}]))
        self.assertIn("uint8_t numMacros = 1;", out)
        self.assertIn("{ { 1, 'a', 0 } }", out)

    def test_macros_codegen_and_validation(self):
        cpp = server.generate_macros_cpp([
            {"name": "Copy", "steps": [
                {"type": "down", "code": "KEY_LEFT_GUI"}, {"type": "tap", "code": "KEY_C"},
                {"type": "up", "code": "KEY_LEFT_GUI"}, {"type": "pause", "ms": 100}]},
            {"name": "leer", "steps": []},
        ])
        self.assertIn("uint8_t numMacros = 2;", cpp)
        self.assertIn("uint8_t macroLengths[MAX_MACROS] = { 4, 0 };", cpp)
        self.assertIn("{ { 2, KEY_LEFT_GUI, 0 }, { 1, 'c', 0 }, { 3, KEY_LEFT_GUI, 0 }, { 4, 0, 100 } }", cpp)
        self.assertIn("{ { 0, 0, 0 } }", cpp)
        self.assertIn("bool userMacroRepeat[MAX_MACROS] = { false, false };", cpp)
        rep = server.generate_macros_cpp([{"steps": [], "repeat": True}, {"steps": []}])
        self.assertIn("bool userMacroRepeat[MAX_MACROS] = { true, false };", rep)
        with self.assertRaises(ValueError):
            server.generate_macros_cpp([{"steps": [], "repeat": "yes"}])
        self.assertIn("uint8_t numMacros = 0;", server.generate_macros_cpp(None))
        self.assertIn("{ { 0, 0, 0 } }", server.generate_macros_cpp([]))
        bad_steps = [
            {"type": "tap", "code": "MO_1"}, {"type": "tap", "code": "MACRO_0"}, {"type": "tap", "code": "PAIR_0"},
            {"type": "tap", "code": "MOUSE_LEFT"}, {"type": "tap", "code": "MOUSE_WHEEL_LEFT"},
            {"type": "tap", "code": "UMLAUT_AE"}, {"type": "tap"}, {"type": "down", "code": "KEY_256"},
            {"type": "pause", "ms": 0}, {"type": "pause", "ms": 5001}, {"type": "pause", "ms": "100"},
            {"type": "pause", "ms": True}, {"type": "pause"}, {"type": "click", "code": "KEY_A"}, "tap", None,
        ]
        for bad in bad_steps:
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_macros_cpp([{"steps": [bad]}])
        with self.assertRaises(ValueError):
            server.generate_macros_cpp([{"steps": [{"type": "tap", "code": "KEY_A"}] * 33}])
        server.generate_macros_cpp([{"steps": [{"type": "tap", "code": "KEY_A"}] * 32}])
        with self.assertRaises(ValueError):
            server.generate_macros_cpp([{"steps": []}] * 17)
        for bad in ("kaputt", [None], [{"steps": "x"}], [{}]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.generate_macros_cpp(bad)
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "macros": [{"steps": [{"type": "pause", "ms": 0}]}]})

    def test_macro_repeat_step_codegen_and_validation(self):
        tap = lambda c: {"type": "tap", "code": c}
        cpp = server.generate_macros_cpp([{"name": "R", "steps": [
            tap("KEY_A"), tap("KEY_B"), tap("KEY_C"), {"type": "repeat", "stepsBack": 3, "count": 2}]}])
        # stepsBack steht im Feld code, count im Feld ms (wie MacroStep in DactylCommon.h)
        self.assertIn("{ { 1, 'a', 0 }, { 1, 'b', 0 }, { 1, 'c', 0 }, { 5, 3, 2 } }", cpp)
        self.assertIn("uint8_t macroLengths[MAX_MACROS] = { 4 };", cpp)
        # Grenzen: stepsBack 1..31, count 1..10
        server.generate_macros_cpp([{"steps": [tap("KEY_A")] * 31 + [{"type": "repeat", "stepsBack": 31, "count": 10}]}])
        bad = [
            {"type": "repeat", "stepsBack": 0, "count": 1}, {"type": "repeat", "stepsBack": 32, "count": 1},
            {"type": "repeat", "stepsBack": 1, "count": 0}, {"type": "repeat", "stepsBack": 1, "count": 11},
            {"type": "repeat", "stepsBack": "1", "count": 1}, {"type": "repeat", "stepsBack": True, "count": 1},
            {"type": "repeat", "stepsBack": 1}, {"type": "repeat", "count": 1},
            # reicht über den Anfang hinaus
            {"type": "repeat", "stepsBack": 2, "count": 1},
        ]
        for step in bad:
            with self.assertRaises(ValueError, msg=repr(step)):
                server.generate_macros_cpp([{"steps": [tap("KEY_A"), step]}])
        # Am Anfang des Makros gibt es nichts zu wiederholen
        with self.assertRaises(ValueError):
            server.generate_macros_cpp([{"steps": [{"type": "repeat", "stepsBack": 1, "count": 1}]}])
        # Keine Schachtelung: der Ausschnitt darf keinen repeat enthalten
        one = {"type": "repeat", "stepsBack": 1, "count": 2}
        server.generate_macros_cpp([{"steps": [tap("KEY_A"), tap("KEY_B"), one, tap("KEY_C"), one]}])
        for nested in ([tap("KEY_A"), one, dict(one)], [tap("KEY_A"), tap("KEY_B"), one, {"type": "repeat", "stepsBack": 3, "count": 1}]):
            with self.assertRaises(ValueError, msg=repr(nested)):
                server.generate_macros_cpp([{"steps": nested}])
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "macros": [{"steps": [{"type": "repeat", "stepsBack": 1, "count": 1}]}]})

    def test_macro_repeat_shared_slice_cases(self):
        import json
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "macro_repeat_cases.json")
        with open(path, encoding="utf-8") as f:
            cases = json.load(f)
        self.assertGreaterEqual(len(cases), 11)
        for case in cases:
            steps = []
            for tok in case["steps"]:
                if tok == "t":
                    steps.append({"type": "tap", "code": "KEY_A"})
                elif tok == "p":
                    steps.append({"type": "pause", "ms": 10})
                else:
                    _, back, count = tok.split(":")
                    steps.append({"type": "repeat", "stepsBack": int(back), "count": int(count)})
            try:
                server.generate_macros_cpp([{"steps": steps}])
                valid = True
            except ValueError:
                valid = False
            self.assertEqual(valid, case["valid"], case["id"])

    def test_macro_action_code_and_combo_rejection(self):
        self.assertEqual(server.code_to_cpp("MACRO_0"), "(ACT_MACRO_BASE + 0)")
        self.assertEqual(server.code_to_cpp("MACRO_15"), "(ACT_MACRO_BASE + 15)")
        self.assertEqual(server.code_to_cpp("MACRO_16"), "0")
        cpp = server.generate_keymap_cpp([[[{"tap": "MACRO_2"}]]])
        self.assertIn("(ACT_MACRO_BASE + 2)", cpp)
        self.assertIn("(ACT_MACRO_BASE + 4)", server.generate_holdmap_cpp([[[{"tap": "KEY_A", "hold": "MACRO_4"}]]]))
        self.assertIn("(ACT_MACRO_BASE + 5)", server.generate_dtapmap_cpp([[[{"tap": "KEY_A", "dtap": "MACRO_5"}]]]))
        # Combos unterstützen keine Makros (die Firmware lehnt ADD_COMBO mit Makro-Code ab)
        combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "KEY_PRESS", "action": "MACRO_0"}
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([combo])

    def test_layer_lock_combo_only_with_key_press(self):
        combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "KEY_PRESS", "action": "LAYER_LOCK"}
        self.assertIn("ACT_LAYER_LOCK", server.generate_combos_cpp([combo]))
        for beh in ("LAYER_TOGGLE", "MODIFIER_HOLD"):
            with self.subTest(beh=beh), self.assertRaises(ValueError):
                server.generate_combos_cpp([{**combo, "behavior": beh}])

    def test_osl_constants_match_firmware_and_codes_render(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_OSL_BASE\s+0x180")
        self.assertRegex(common, r"#define NUM_OSL_ACTIONS\s+8")
        keymap = [[[{"tap": f"OSL_{n}"} for n in range(7)] for _ in range(6)] for _ in range(8)]
        self.assertIn("(ACT_OSL_BASE + 3)", server.generate_keymap_cpp(keymap))
        self.assertIn("(ACT_OSL_BASE + 2)", server.generate_holdmap_cpp([[[{"tap": "KEY_A", "hold": "OSL_2"}]]]))
        self.assertIn("(ACT_OSL_BASE + 5)", server.generate_dtapmap_cpp([[[{"tap": "KEY_A", "dtap": "OSL_5"}]]]))

    def test_osl_combo_is_rejected_for_every_behavior(self):
        # Die Firmware führt eine Combo-Aktion nicht über dispatchPress aus: OSL wäre dort wirkungslos
        for beh in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": beh, "action": "OSL_2"}
            with self.subTest(beh=beh), self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])

    def test_modifier_hold_combo_rejects_one_shot_and_caps_word(self):
        # MODIFIER_HOLD hält nur Codes 1..255; One-Shot und Caps Word sendeten dort nichts (stille Fehlkonfiguration)
        for action in ("OSM_LSHIFT", "OSM_RGUI", "CAPS_WORD", "REPEAT", "ALT_REPEAT", "LAYER_LOCK"):
            combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "MODIFIER_HOLD", "action": action}
            with self.subTest(action=action), self.assertRaises(ValueError):
                server.generate_combos_cpp([combo])
            # Mit KEY_PRESS bleibt die Aktion erlaubt (One-Shot = tippen)
            self.assertIn("ACT_", server.generate_combos_cpp([{**combo, "behavior": "KEY_PRESS"}]))
        self.assertIn("KEY_LEFT_SHIFT", server.generate_combos_cpp([
            {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "MODIFIER_HOLD", "action": "KEY_LEFT_SHIFT"}]))

    def test_dynamic_macro_codes_match_firmware(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        self.assertRegex(common, r"#define ACT_DM_REC\s+0x16C")
        self.assertRegex(common, r"#define ACT_DM_PLAY\s+0x16D")
        self.assertRegex(common, r"#define ACT_DM_SAVE\s+0x19B")
        self.assertEqual(server.code_to_cpp("DM_SAVE"), "ACT_DM_SAVE")

    def test_dynamic_macro_is_no_combo_action(self):
        for action in ("DM_REC", "DM_PLAY", "DM_SAVE"):
            for behavior in ("KEY_PRESS", "MODIFIER_HOLD", "LAYER_TOGGLE"):
                combo = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": behavior, "action": action}
                with self.subTest(action=action, behavior=behavior), self.assertRaises(ValueError):
                    server.generate_combos_cpp([combo])

    def test_dynamic_macro_keys_render_on_master_and_are_rejected_on_left(self):
        layer = [[{"tap": "NONE"}] * 7 for _ in range(6)]
        layer[2] = list(layer[2])
        layer[2][1] = {"tap": "DM_REC", "hold": "NONE"}
        layer[2][2] = "DM_PLAY"
        layer[2][3] = "DM_SAVE"
        server.validate_config({"layers": [layer]}, "R")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [layer]}, "L")
        # auch als Halte- oder Doppel-Tipp-Aktion
        layer2 = [[{"tap": "NONE"}] * 7 for _ in range(6)]
        layer2[2] = list(layer2[2])
        layer2[2][1] = {"tap": "KEY_A", "hold": "DM_PLAY"}
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [layer2]}, "L")
        server.validate_config({"layers": [layer2]}, "R")
        layer3 = [[{"tap": "NONE"}] * 7 for _ in range(6)]
        layer3[2] = list(layer3[2])
        layer3[2][1] = {"tap": "DM_SAVE"}
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [layer3]}, "L")
        server.validate_config({"layers": [layer3]}, "R")

    def test_macro_constants_match_firmware(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        def define(name):
            return int(re.search(rf"#define {name}\s+(0x[0-9A-Fa-f]+|\d+)", common).group(1), 0)
        self.assertEqual(define("MAX_MACROS"), server.MAX_MACROS)
        self.assertEqual(define("MAX_MACRO_STEPS"), server.MAX_MACRO_STEPS)
        self.assertEqual(define("MACRO_MAX_PAUSE_MS"), server.MACRO_MAX_PAUSE_MS)
        for name, value in server.MACRO_STEP_TYPES.items():
            self.assertEqual(define(f"MACRO_STEP_{name.upper()}"), value)

    def test_system_keys_and_wheel_pan_codegen(self):
        # Neue Aktionen: Codes für Tasten, Combos (nur Medien), Tastenpaare und Makros
        for name in ("MEDIA_BRIGHTNESS_UP", "MEDIA_BRIGHTNESS_DOWN", "MEDIA_MISSION_CONTROL", "MEDIA_LAUNCHPAD",
                     "MOUSE_WHEEL_LEFT", "MOUSE_WHEEL_RIGHT"):
            self.assertEqual(server.code_to_cpp(name), f"ACT_{name}", name)
            self.assertEqual(server.code_to_cpp(f"ACT_{name}") if name.startswith("MOUSE") else f"ACT_{name}", f"ACT_{name}")
        # Tastenpaar
        cpp = server.generate_key_pairs_cpp([
            {"first": "KEY_LEFT_SHIFT", "second": "MEDIA_MISSION_CONTROL"},
            {"first": "MEDIA_LAUNCHPAD", "second": "MEDIA_BRIGHTNESS_UP"},
            {"first": "KEY_LEFT_CTRL", "second": "MOUSE_WHEEL_LEFT"},
            {"first": "MEDIA_BRIGHTNESS_DOWN", "second": "MOUSE_WHEEL_RIGHT"},
        ])
        self.assertIn("{ KEY_LEFT_SHIFT, ACT_MEDIA_MISSION_CONTROL }", cpp)
        self.assertIn("{ ACT_MEDIA_LAUNCHPAD, ACT_MEDIA_BRIGHTNESS_UP }", cpp)
        self.assertIn("{ KEY_LEFT_CTRL, ACT_MOUSE_WHEEL_LEFT }", cpp)
        self.assertIn("{ ACT_MEDIA_BRIGHTNESS_DOWN, ACT_MOUSE_WHEEL_RIGHT }", cpp)
        # Makro-Schritte: Consumer-Taste steht als code 0 mit der Aktion in ms
        cpp = server.generate_macros_cpp([{"name": "m", "steps": [
            {"type": "tap", "code": "MEDIA_MISSION_CONTROL"}, {"type": "down", "code": "MEDIA_BRIGHTNESS_UP"},
            {"type": "up", "code": "MEDIA_BRIGHTNESS_UP"}, {"type": "tap", "code": "MAC_GLOBE"},
            {"type": "tap", "code": "MEDIA_LAUNCHPAD"}, {"type": "tap", "code": "KEY_A"}]}])
        self.assertIn("{ 1, 0, ACT_MEDIA_MISSION_CONTROL }", cpp)
        self.assertIn("{ 2, 0, ACT_MEDIA_BRIGHTNESS_UP }", cpp)
        self.assertIn("{ 3, 0, ACT_MEDIA_BRIGHTNESS_UP }", cpp)
        self.assertIn("{ 1, 0, ACT_MAC_GLOBE }", cpp)
        self.assertIn("{ 1, 0, ACT_MEDIA_LAUNCHPAD }", cpp)
        self.assertIn("{ 1, 'a', 0 }", cpp)
        # Maus und Pan bleiben als Makro-Schritt ungültig
        for bad in ("MOUSE_LEFT", "MOUSE_WHEEL_RIGHT", "MEDIA_SCHROTT"):
            with self.assertRaises(ValueError, msg=bad):
                server.generate_macros_cpp([{"steps": [{"type": "tap", "code": bad}]}])
        # Eine Combo darf eine Systemtaste und Pan ausführen
        cfg = {"layers": [[]], "combos": [{"key1": {"r": 0, "c": 0}, "key2": {"r": 0, "c": 1}, "behavior": "KEY_PRESS",
                                          "action": "MEDIA_LAUNCHPAD"}]}
        server.validate_config(cfg)

    def test_system_key_and_pan_codes_match_firmware(self):
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        def define(name):
            return int(re.search(rf"#define {name}\s+(0x[0-9A-Fa-f]+|\d+)", common).group(1), 0)
        self.assertEqual(define("ACT_MEDIA_BRIGHTNESS_UP"), 0x128)
        self.assertEqual(define("ACT_MEDIA_BRIGHTNESS_DOWN"), 0x129)
        self.assertEqual(define("ACT_MEDIA_MISSION_CONTROL"), 0x12A)
        self.assertEqual(define("ACT_MEDIA_LAUNCHPAD"), 0x12B)
        self.assertEqual(define("ACT_MOUSE_WHEEL_LEFT"), 0x139)
        self.assertEqual(define("ACT_MOUSE_WHEEL_RIGHT"), 0x13A)
        # Jede Consumer-Aktion der Makro-Tabelle ist ein Aktionscode der Firmware im Bereich 0x120..0x12B
        for cpp in server.MACRO_CONSUMER_CPP.values():
            self.assertTrue(0x120 <= define(cpp) <= 0x12B, cpp)

    def test_app_flash_sets_new_nonzero_defaults_id(self):
        with tempfile.TemporaryDirectory() as d:
            cfg_path, ino_path = os.path.join(d, "current_config.json"), os.path.join(d, "dactyl_right.ino")
            with open(server.INO_FILE, encoding="utf-8") as f:
                real_ino = f.read()
            # Fixture mit Repository-Stand (ID 0); die echte .ino trägt nach einem App-Flash lokal eine andere ID
            fixture_ino, n = re.subn(r"#define KEYMAP_DEFAULTS_ID \d+UL", "#define KEYMAP_DEFAULTS_ID 0UL", real_ino)
            self.assertEqual(n, 1)
            with open(ino_path, "w", encoding="utf-8") as f:
                f.write(fixture_ino)
            old_cfg, old_ino = server.CONFIG_FILE, server.INO_FILE
            server.CONFIG_FILE, server.INO_FILE = cfg_path, ino_path
            try:
                ids = []
                for _ in range(2):
                    server.save_config_and_firmware({"layers": [[[{"tap": "KEY_A"}]]]})
                    with open(ino_path, encoding="utf-8") as f:
                        m = re.search(r"#define KEYMAP_DEFAULTS_ID (\d+)UL", f.read())
                    self.assertIsNotNone(m)
                    ids.append(int(m.group(1)))
                self.assertTrue(all(0 < i <= 0xFFFFFFFF for i in ids))
                self.assertNotEqual(ids[0], ids[1])  # jeder App-Flash überschreibt die Geräte-Belegung
            finally:
                server.CONFIG_FILE, server.INO_FILE = old_cfg, old_ino

    def test_load_config_falls_back_to_default_template(self):
        with tempfile.TemporaryDirectory() as d:
            user, default = os.path.join(d, "current_config.json"), os.path.join(d, "default_config.json")
            with open(default, "w") as f:
                f.write('{"layers": [[]], "tag": "default-file"}')
            old_cfg, old_default = server.CONFIG_FILE, server.DEFAULT_CONFIG_FILE
            server.CONFIG_FILE, server.DEFAULT_CONFIG_FILE = user, default
            try:
                cfg = server.load_config_for_app()                                   # keine Nutzer-Config
                self.assertEqual((cfg["tag"], cfg["source"]), ("default-file", "default"))
                with open(user, "w") as f:
                    f.write('{"layers": [[]], "tag": "user-file"}')
                cfg = server.load_config_for_app()                                   # Nutzer-Config gewinnt
                self.assertEqual((cfg["tag"], cfg["source"]), ("user-file", "user"))
                with open(user, "w") as f:
                    f.write("null")
                self.assertEqual(server.load_config_for_app(), {"exists": False})     # kein Objekt
                os.remove(user)
                os.mkdir(user)                                                        # unlesbar (IsADirectoryError)
                self.assertEqual(server.load_config_for_app(), {"exists": False})
                os.rmdir(user)
                with open(user, "w") as f:
                    f.write("{kaputt")
                self.assertEqual(server.load_config_for_app(), {"exists": False})     # kein stiller Fallback
                os.remove(user)
                os.remove(default)
                self.assertEqual(server.load_config_for_app(), {"exists": False})
            finally:
                server.CONFIG_FILE, server.DEFAULT_CONFIG_FILE = old_cfg, old_default

    def test_user_config_is_not_versioned(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, ".gitignore"), encoding="utf-8") as f:
            ignored = [line.strip() for line in f]
        self.assertIn("current_config.json", ignored)
        self.assertTrue(os.path.exists(os.path.join(root, "default_config.json")))

    def test_flash_uses_min_spiffs_partition_for_compile_and_upload(self):
        calls = []

        def fake_run(cmd, timeout_s, on_line=None):
            calls.append(cmd)
            return 0, ""

        old = (server.find_arduino_cli, server.find_serial_port, server.query_device_side, server.run_cli, server.dump_nvs)
        server.find_arduino_cli = lambda: "/opt/homebrew/bin/arduino-cli"
        server.find_serial_port = lambda side="R": "/dev/cu.usbserial-test"
        server.query_device_side = lambda port: "R"
        server.run_cli = fake_run
        server.dump_nvs = lambda port, side="R", on_line=None: "nvs-000001-20270101-000000-000.bin"
        try:
            server.flash_firmware()
        finally:
            server.find_arduino_cli, server.find_serial_port, server.query_device_side, server.run_cli, server.dump_nvs = old
        self.assertEqual([c[1] for c in calls], ["compile", "upload"])
        for cmd in calls:
            self.assertEqual(cmd[cmd.index("--fqbn") + 1], "esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs")

    def run_flash(self, side, port_for, side_before_upload=None, cli_lines=None, cli_code=0, on_output=None,
                  dump_nvs=None):
        """Führt flash_firmware(side) mit gefälschtem arduino-cli aus; port_for(side) ersetzt die Port-Erkennung.
        side_before_upload: Antwort der Nachprüfung vor dem Upload (Standard: die angefragte Hälfte).
        cli_lines(cmd): Ausgabezeilen des gefälschten Aufrufs; cli_code: sein Exit-Code."""
        calls = []
        probes = []

        def fake_run(cmd, timeout_s, on_line=None):
            calls.append(cmd)
            lines = cli_lines(cmd) if cli_lines else []
            for line in lines:
                if on_line:
                    on_line(line)
            return cli_code, "\n".join(lines)

        def fake_query(port):
            probes.append((port, len(calls)))
            return side if side_before_upload is None else side_before_upload

        dumps = []

        def fake_dump(port, side="R", on_line=None):
            dumps.append((port, side, len(calls)))
            if dump_nvs:
                return dump_nvs(port, side, on_line)
            return "nvs-000001-20270101-000000-000.bin"

        old = (server.find_arduino_cli, server.find_serial_port, server.query_device_side, server.run_cli, server.dump_nvs)
        server.find_arduino_cli = lambda: "/opt/homebrew/bin/arduino-cli"
        server.find_serial_port = port_for
        server.query_device_side = fake_query
        server.run_cli = fake_run
        server.dump_nvs = fake_dump
        try:
            result = server.flash_firmware(side, on_output=on_output)
        finally:
            server.find_arduino_cli, server.find_serial_port, server.query_device_side, server.run_cli, server.dump_nvs = old
        self.last_probes = probes
        self.last_dumps = dumps
        return result, calls

    def test_flash_rechecks_port_side_before_upload(self):
        # Kompilieren dauert lange: wurde umgesteckt, darf der Upload nicht auf die andere Hälfte gehen
        result, calls = self.run_flash("L", lambda s: "/dev/cu.usbserial-a", side_before_upload="R")
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "port")
        self.assertEqual([c[1] for c in calls], ["compile"])          # kein Upload
        self.assertEqual(self.last_probes, [("/dev/cu.usbserial-a", 1)])  # geprüft nach dem Compile
        result, calls = self.run_flash("L", lambda s: "/dev/cu.usbserial-a", side_before_upload=None)
        self.assertTrue(result["success"])
        self.assertEqual([c[1] for c in calls], ["compile", "upload"])

    def test_flash_reports_each_cli_line_with_its_stage(self):
        events = []
        result, calls = self.run_flash("R", lambda s: "/dev/cu.usbserial-a",
                                       cli_lines=lambda cmd: [f"{cmd[1]} 1", f"{cmd[1]} 2"],
                                       on_output=lambda stage, line: events.append((stage, line)))
        self.assertTrue(result["success"])
        cli_events = [e for e in events if e[1].startswith(("compile ", "upload "))]
        self.assertEqual(cli_events, [("compile", "compile 1"), ("compile", "compile 2"),
                                      ("upload", "upload 1"), ("upload", "upload 2")])
        # Statuszeilen vor jeder Phase: Port-Suche, Kompilieren, Port-Prüfung, NVS-Sicherung (Start, Ergebnis), Upload
        self.assertEqual([e[0] for e in events if e not in cli_events], ["port", "compile", "port", "nvs", "nvs", "upload"])

    def test_flash_dumps_nvs_after_port_check_and_before_upload(self):
        result, calls = self.run_flash("L", lambda s: "/dev/cu.usbserial-a")
        self.assertTrue(result["success"])
        self.assertEqual(result["nvsBackup"], "nvs-000001-20270101-000000-000.bin")
        # Nach dem Kompilieren (1 Aufruf) und der Port-Prüfung, vor dem Upload, am geprüften Port, für diese Hälfte
        self.assertEqual(self.last_dumps, [("/dev/cu.usbserial-a", "L", 1)])
        self.assertEqual(self.last_probes, [("/dev/cu.usbserial-a", 1)])
        self.assertEqual([c[1] for c in calls], ["compile", "upload"])

    def test_flash_continues_when_nvs_dump_fails(self):
        def failing(port, side, on_line):
            raise RuntimeError("esptool wurde nicht gefunden.")
        events = []
        result, calls = self.run_flash("R", lambda s: "/dev/cu.usbserial-a", dump_nvs=failing,
                                       on_output=lambda stage, line: events.append((stage, line)))
        self.assertTrue(result["success"])
        self.assertIsNone(result["nvsBackup"])
        self.assertEqual([c[1] for c in calls], ["compile", "upload"])
        self.assertTrue(any(stage == "nvs" and "fehlgeschlagen" in line for stage, line in events))

    def test_flash_skips_nvs_dump_when_port_changed(self):
        self.run_flash("L", lambda s: "/dev/cu.usbserial-a", side_before_upload="R")
        self.assertEqual(self.last_dumps, [])

    def test_flash_skips_nvs_dump_when_compile_fails(self):
        self.run_flash("R", lambda s: "/dev/cu.usbserial-a", cli_code=1)
        self.assertEqual(self.last_dumps, [])

    def test_flash_error_keeps_only_the_tail_of_the_output(self):
        long_lines = [f"zeile {i:05d}" for i in range(2000)]
        result, calls = self.run_flash("R", lambda s: "/dev/cu.usbserial-a", cli_lines=lambda cmd: long_lines, cli_code=1)
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "compile")
        self.assertEqual(len(result["error"]), server.FLASH_ERROR_TAIL_CHARS)
        self.assertTrue(result["error"].endswith("zeile 01999"))
        self.assertEqual([c[1] for c in calls], ["compile"])

    def test_run_cli_streams_lines_and_splits_carriage_returns(self):
        lines = []
        script = "import sys,time\nprint('a', flush=True)\nsys.stderr.write('b\\r\\nc\\rd')\nsys.stderr.flush()\nsys.exit(3)"
        code, output = server.run_cli([sys.executable, "-c", script], 10, lines.append)
        self.assertEqual(code, 3)
        self.assertEqual(lines, ["a", "b", "c", "d"])   # stderr zählt mit, \r trennt Fortschrittszeilen
        self.assertEqual(output, "a\nb\nc\nd")

    def test_run_cli_reports_lines_before_the_process_ends(self):
        seen_at = []
        script = "import time\nprint('erste', flush=True)\ntime.sleep(1.0)\nprint('zweite', flush=True)"
        start = time.monotonic()
        server.run_cli([sys.executable, "-c", script], 10, lambda line: seen_at.append((line, time.monotonic() - start)))
        self.assertEqual([line for line, _ in seen_at], ["erste", "zweite"])
        self.assertLess(seen_at[0][1], 0.8)    # live, nicht erst am Ende

    def test_run_cli_kills_the_process_group_on_timeout(self):
        # Wie arduino-cli -> esptool: ein Kindprozess hält die Pipe offen und muss mit beendet werden
        script = ("import subprocess,sys,time\n"
                  "c = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(30)'])\n"
                  "print(c.pid, flush=True)\n"
                  "time.sleep(30)")
        lines = []
        start = time.monotonic()
        with self.assertRaises(subprocess.TimeoutExpired):
            server.run_cli([sys.executable, "-c", script], 1.5, lines.append)
        self.assertLess(time.monotonic() - start, 10)
        child = int(lines[0])
        deadline = time.monotonic() + 5
        alive = True
        while alive and time.monotonic() < deadline:
            try:
                os.kill(child, 0)
                time.sleep(0.05)
            except ProcessLookupError:
                alive = False
        self.assertFalse(alive, "Kindprozess läuft nach dem Timeout weiter")

    def test_strip_terminal_controls(self):
        # Ausgabe von esptool beim echten Flash (2026-10-28)
        self.assertEqual(server.strip_terminal_controls("\x1b[1A\x1b[2KHash of data verified."), "Hash of data verified.")
        self.assertEqual(server.strip_terminal_controls("\x1b[KWriting at 0x00010000 [===]  100.0%"),
                         "Writing at 0x00010000 [===]  100.0%")
        self.assertEqual(server.strip_terminal_controls("\x1b[1;32mOK\x1b[0m"), "OK")
        self.assertEqual(server.strip_terminal_controls("\x1b]0;Titel\x07Text"), "Text")
        self.assertEqual(server.strip_terminal_controls("a\x08b\x00c\x1b"), "abc")
        self.assertEqual(server.strip_terminal_controls("Tab\tbleibt, Ümlaut auch [1A ohne ESC"), "Tab\tbleibt, Ümlaut auch [1A ohne ESC")
        # OSC mit ESC-Backslash als Abschluss, unvollständiges CSI am Zeilenende
        self.assertEqual(server.strip_terminal_controls("\x1b]0;T\x1b\\X"), "X")
        self.assertEqual(server.strip_terminal_controls("a\x1b["), "a[")
        # 8-Bit-CSI (U+009B) und andere C1-Zeichen, ohne Umlaute (U+00C4 ...) zu treffen
        self.assertEqual(server.strip_terminal_controls("\u009b2KÄ\u0085ö"), "2KÄö")
        # Ein einzelnes ESC verschluckt das Folgezeichen nicht
        self.assertEqual(server.strip_terminal_controls("\x1bAbc"), "Abc")

    def test_run_cli_removes_terminal_controls_from_lines(self):
        lines = []
        # Die Folge ESC[2K und der Umlaut kommen in zwei getrennten, geleerten Teilen (Chunk-Grenze mitten im Zeichen)
        script = ("import sys,time\nw = sys.stdout.buffer\n"
                  "w.write(b'\\x1b[1A\\x1b[2KHash of data verified.\\n\\x1b[2K\\n\\x1b[KSch\\xc3'); w.flush(); time.sleep(0.3)\n"
                  "w.write(b'\\xb6n 100%\\r'); w.flush()")
        code, output = server.run_cli([sys.executable, "-c", script], 10, lines.append)
        self.assertEqual(lines, ["Hash of data verified.", "Schön 100%"])   # reine Steuerzeile entfällt
        self.assertEqual(output, "Hash of data verified.\nSchön 100%")

    def test_run_cli_skips_empty_lines_from_split_crlf(self):
        lines = []
        script = "import sys,time\nsys.stdout.write('a\\r'); sys.stdout.flush(); time.sleep(0.3)\nsys.stdout.write('\\nb\\n')"
        code, output = server.run_cli([sys.executable, "-c", script], 10, lines.append)
        self.assertEqual(lines, ["a", "b"])
        self.assertEqual(output, "a\nb")

    def test_flash_uses_sketch_and_port_of_the_side(self):
        ports = {"L": "/dev/cu.usbserial-left", "R": "/dev/cu.usbserial-right"}
        for side, sketch in (("L", server.LEFT_SKETCH_DIR), ("R", server.SKETCH_DIR)):
            result, calls = self.run_flash(side, lambda s: ports[s])
            self.assertTrue(result["success"])
            self.assertEqual(result["side"], side)
            self.assertEqual([c[-1] for c in calls], [sketch, sketch])
            self.assertEqual(calls[1][calls[1].index("-p") + 1], ports[side])

    def test_flash_without_matching_side_does_not_compile_or_upload(self):
        result, calls = self.run_flash("L", lambda s: None)
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "port")
        self.assertIn("linke", result["error"])
        self.assertEqual(calls, [])

    def test_find_serial_port_picks_only_the_reporting_side(self):
        old = (server.list_serial_ports, server.query_device_side)
        answers = {"/dev/cu.usbserial-a": "R", "/dev/cu.usbserial-b": "L", "/dev/cu.usbserial-c": None}
        server.list_serial_ports = lambda: list(answers)
        server.query_device_side = lambda port: answers[port]
        try:
            self.assertEqual(server.find_serial_port("L"), "/dev/cu.usbserial-b")
            self.assertEqual(server.find_serial_port("R"), "/dev/cu.usbserial-a")
            answers["/dev/cu.usbserial-b"] = None
            self.assertIsNone(server.find_serial_port("L"))       # nie auf die rechte Hälfte ausweichen
            server.list_serial_ports = lambda: []
            self.assertIsNone(server.find_serial_port("R"))
        finally:
            server.list_serial_ports, server.query_device_side = old

    def test_parse_device_side(self):
        info = 'DEVICE_INFO:{"name":"Dactyl Links","side":"L","mac":"x"}\n'
        self.assertEqual(server.parse_device_side("boot\n" + info), "L")
        self.assertEqual(server.parse_device_side('DEVICE_INFO:{"name":"Dactyl Keyboard"}\n'), "R")  # alte Firmware
        self.assertIsNone(server.parse_device_side('DEVICE_INFO:{"side":"X"}\n'))
        self.assertIsNone(server.parse_device_side(info[:-1]))                                     # Zeile unvollständig
        self.assertIsNone(server.parse_device_side('DEVICE_INFO:{kaputt\n'))
        self.assertIsNone(server.parse_device_side('DEVICE_INFO:["L"]\n'))
        self.assertIsNone(server.parse_device_side("STATUS: ok\n"))

    def test_parse_side(self):
        self.assertEqual(server.parse_side("/api/config"), "R")
        self.assertEqual(server.parse_side("/api/config?side=L"), "L")
        self.assertEqual(server.parse_side("/api/config?side=R"), "R")
        self.assertIsNone(server.parse_side("/api/config?side=X"))
        self.assertIsNone(server.parse_side("/api/config?side=l"))
        self.assertIsNone(server.parse_side("/api/config?side=L&side=R"))

    def test_left_absent_keys_and_combos_are_rejected(self):
        for r, c in ((4, 5), (5, 0)):
            layer = [[{"tap": "NONE"}] * 7 for _ in range(6)]
            layer[r] = list(layer[r])
            layer[r][c] = {"tap": "KEY_A"}
            with self.assertRaises(ValueError):
                server.validate_config({"layers": [layer]}, "L")
            server.validate_config({"layers": [layer]}, "R")  # rechts existiert die Taste
        combo = {"key1": {"r": 0, "c": 0}, "key2": {"r": 4, "c": 5}, "behavior": "KEY_PRESS", "action": "KEY_ESC"}
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [combo]}, "L")
        combo_r = dict(combo, key2={"r": 4, "c": 0})
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [combo_r]}, "R")
        server.validate_config({"layers": [[]], "combos": [combo_r]}, "L")

    def test_absent_key_cell_rules_match_app(self):
        # Dieselben Fälle wie in tests/test_side_profiles.js: Doppel-Tipp ohne Tap ist keine Aktion
        def layer_with(cell):
            layer = [[{"tap": "NONE"}] * 7 for _ in range(6)]
            layer[5] = list(layer[5])
            layer[5][0] = cell
            return {"layers": [layer]}
        allowed = [{"tap": "NONE", "hold": "NONE", "dtap": "KEY_A"}, {"tap": "", "dtap": "KEY_A"},
                   {"tap": 7, "hold": "NONE"}, "0", {"tap": "0"}]
        rejected = [{"tap": "NONE", "hold": "MO_1", "dtap": "KEY_A"}, {"tap": "KEY_A", "hold": "NONE", "dtap": "NONE"},
                    {"tap": "KEY_A", "dtap": 5}, "KEY_A", {"tap": "0", "dtap": "KEY_A"}, {"tap": "0", "hold": "MO_1"},
                    {"hold": "KEY_A"}]
        for cell in allowed:
            server.validate_config(layer_with(cell), "L")
        for cell in rejected:
            with self.assertRaises(ValueError, msg=str(cell)):
                server.validate_config(layer_with(cell), "L")

    def test_left_default_name_in_settings(self):
        self.assertIn('String deviceName = "Dactyl Links";', server.generate_settings_cpp({}, "L"))
        self.assertIn('String deviceName = "Dactyl Keyboard";', server.generate_settings_cpp({}, "R"))

    def test_real_left_ino_renders_with_all_markers(self):
        with open(server.LEFT_INO_FILE, encoding="utf-8") as f:
            content = f.read()
        with open(server.LEFT_DEFAULT_CONFIG_FILE, encoding="utf-8") as f:
            cfg = json.load(f)
        server.validate_config(cfg, "L")
        out = server.render_ino_content(content, cfg, defaults_id=7, side="L")
        for marker in ("KEYMAP", "HOLDMAP", "DTAPMAP", "DEFAULTS_ID", "LAYER_NAMES", "COMBOS", "KEY_PAIRS", "MACROS", "SETTINGS"):
            self.assertEqual(out.count(f"// [[[START_{marker}]]]"), 1, marker)
        self.assertIn("#define KEYMAP_DEFAULTS_ID 7UL", out)
        self.assertIn('#define DEVICE_SIDE "L"', out)  # außerhalb der Marker, bleibt erhalten
        self.assertIn("'q'", out)

    def test_left_flash_writes_only_left_files(self):
        with tempfile.TemporaryDirectory() as d:
            paths = {name: os.path.join(d, name) for name in
                     ("current_config.json", "dactyl_right.ino", "current_config_left.json", "dactyl_left.ino")}
            with open(server.LEFT_INO_FILE, encoding="utf-8") as f:
                left_ino = f.read()
            with open(paths["dactyl_left.ino"], "w", encoding="utf-8") as f:
                f.write(left_ino)
            with open(paths["dactyl_right.ino"], "w", encoding="utf-8") as f:
                f.write("rechts unverändert")
            old = (server.CONFIG_FILE, server.INO_FILE, server.LEFT_CONFIG_FILE, server.LEFT_INO_FILE)
            server.CONFIG_FILE, server.INO_FILE = paths["current_config.json"], paths["dactyl_right.ino"]
            server.LEFT_CONFIG_FILE, server.LEFT_INO_FILE = paths["current_config_left.json"], paths["dactyl_left.ino"]
            try:
                server.save_config_and_firmware({"layers": [[[{"tap": "KEY_Z"}]]]}, "L")
                with open(paths["dactyl_left.ino"], encoding="utf-8") as f:
                    rendered = f.read()
                self.assertIn("'z'", rendered)
                self.assertNotIn("#define KEYMAP_DEFAULTS_ID 0UL", rendered)
                with open(paths["dactyl_right.ino"], encoding="utf-8") as f:
                    self.assertEqual(f.read(), "rechts unverändert")
                self.assertFalse(os.path.exists(paths["current_config.json"]))
                self.assertTrue(os.path.exists(paths["current_config_left.json"]))
            finally:
                server.CONFIG_FILE, server.INO_FILE, server.LEFT_CONFIG_FILE, server.LEFT_INO_FILE = old

    def test_generate_split_key_writes_private_header_once(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        script = os.path.join(root, "scripts", "generate-split-key.sh")
        with tempfile.TemporaryDirectory() as tmp:
            key = os.path.join(tmp, "DactylSplitKey.h")
            env = {**os.environ, "DACTYL_SPLIT_KEY_FILE": key}

            def run(*args):
                return subprocess.run(["bash", script, *args], env=env, capture_output=True, text=True, timeout=30)

            proc = run()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(os.stat(key).st_mode & 0o777, 0o600)
            with open(key, encoding="utf-8") as f:
                header = f.read()
            self.assertIn("#define DACTYL_SPLIT_KEY_PRESENT 1", header)
            keys = {}
            for name in ("SPLIT_ESPNOW_PMK", "SPLIT_ESPNOW_LMK"):
                m = re.search(r"static const uint8_t " + name + r"\[16\] = \{([^}]*)\};", header)
                self.assertIsNotNone(m, name)
                values = [v.strip() for v in m.group(1).split(",")]
                self.assertEqual(len(values), 16, name)
                self.assertTrue(all(re.fullmatch(r"0x[0-9a-f]{2}", v) for v in values), name)
                keys[name] = values
            self.assertNotEqual(keys["SPLIT_ESPNOW_PMK"], keys["SPLIT_ESPNOW_LMK"])
            # Keine Schlüsselwerte in der Ausgabe
            for values in keys.values():
                self.assertNotIn(values[0] + ", " + values[1], proc.stdout + proc.stderr)
            # Ein vorhandener Schlüssel bleibt ohne --force unverändert (sonst verstehen sich die Hälften nicht mehr)
            proc = run()
            self.assertNotEqual(proc.returncode, 0)
            with open(key, encoding="utf-8") as f:
                self.assertEqual(f.read(), header)
            # --if-missing (npm run build:app / rebuild:app) behält den Schlüssel und endet ohne Fehler
            proc = run("--if-missing")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            with open(key, encoding="utf-8") as f:
                self.assertEqual(f.read(), header)
            proc = run("--force")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            with open(key, encoding="utf-8") as f:
                self.assertNotEqual(f.read(), header)
            self.assertEqual(sorted(os.listdir(tmp)), ["DactylSplitKey.h"])
            # Ohne Schlüssel erzeugt --if-missing einen neuen
            os.remove(key)
            proc = run("--if-missing")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(os.stat(key).st_mode & 0o777, 0o600)
            with open(key, encoding="utf-8") as f:
                header = f.read()
            # Zu weite Rechte: --if-missing setzt 0600 und lässt den Inhalt unverändert
            os.chmod(key, 0o644)
            proc = run("--if-missing")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(os.stat(key).st_mode & 0o777, 0o600)
            with open(key, encoding="utf-8") as f:
                self.assertEqual(f.read(), header)
            # Beschädigte Datei (leer, ein Byte zu wenig): Abbruch statt eines Pakets mit kaputtem Schlüssel
            for broken in ("", header.rsplit(", ", 1)[0] + "};\n"):
                with open(key, "w", encoding="utf-8") as f:
                    f.write(broken)
                proc = run("--if-missing")
                self.assertEqual(proc.returncode, 1, broken[:40])
                self.assertIn("beschädigt", proc.stderr)
                with open(key, encoding="utf-8") as f:
                    self.assertEqual(f.read(), broken)
            # Unbekanntes Argument (Tippfehler) und zu viele Argumente: Aufrufhinweis, Datei unverändert
            for args in (("--if-mising",), ("--force", "--if-missing")):
                proc = run(*args)
                self.assertEqual(proc.returncode, 2, args)
                self.assertIn("Aufruf:", proc.stderr)
                with open(key, encoding="utf-8") as f:
                    self.assertEqual(f.read(), broken)

    def test_build_app_script_bundles_server_ui_and_firmware(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, "package.json"), encoding="utf-8") as f:
            pkg = json.load(f)
        self.assertEqual(pkg["main"], "main.js")
        # Der ESP-NOW-Schlüssel entsteht vor dem Bau, sonst kompiliert "Auf Dactyl flashen" in der App nicht
        self.assertEqual(pkg["scripts"]["build:app"],
                         "bash scripts/generate-split-key.sh --if-missing && python3 scripts/generate-ota-key.py --if-missing && bash scripts/build-app.sh")
        self.assertEqual(pkg["scripts"]["flash"],
                         "bash scripts/generate-split-key.sh --if-missing && python3 scripts/generate-ota-key.py --if-missing && python3 scripts/flash.py")
        with tempfile.TemporaryDirectory() as tmp:
            # Repository-Kopie mit einer Nutzer-Config, Electron-Paket mit einer veralteten Datei
            repo = os.path.join(tmp, "repo")
            os.makedirs(os.path.join(repo, "scripts"))
            shutil.copy(os.path.join(root, "scripts", "build-app.sh"), os.path.join(repo, "scripts"))
            shutil.copy(os.path.join(root, "scripts", "generate-git-hash.sh"), os.path.join(repo, "scripts"))
            shutil.copy(os.path.join(root, "scripts", "generate-actions.py"), os.path.join(repo, "scripts"))
            for name in ("main.js", "package.json", *SERVER_FILES, "dactyl_actions.py", "index.html", "app.js", "style.css",
                         "default_config.json", "default_config_left.json"):
                shutil.copy(os.path.join(root, name), repo)
            shutil.copytree(os.path.join(root, "js"), os.path.join(repo, "js"))
            for name in ("dactyl_right", "dactyl_left"):
                shutil.copytree(os.path.join(root, "firmware", name), os.path.join(repo, "firmware", name))
            with open(os.path.join(repo, "current_config.json"), "w", encoding="utf-8") as f:
                f.write('{"layers": "repo"}')
            # Testschlüssel mit zu weiten Rechten: das Paket bekommt ihn nur für den Nutzer lesbar (0600)
            repo_key = os.path.join(repo, "firmware", "dactyl_right", "DactylSplitKey.h")
            with open(repo_key, "w", encoding="utf-8") as f:
                f.write("#define DACTYL_SPLIT_KEY_PRESENT 1\n")
            os.chmod(repo_key, 0o644)
            # Rest eines abgebrochenen generate-split-key.sh: kommt nie ins Paket
            with open(repo_key + ".AbC123", "w", encoding="utf-8") as f:
                f.write("rest")
            app_path = os.path.join(tmp, "Dactyl.app")
            os.makedirs(os.path.join(app_path, "Contents", "Frameworks", "Electron Framework.framework"))
            app_dir = os.path.join(app_path, "Contents", "Resources", "app")
            os.makedirs(app_dir)
            with open(os.path.join(app_dir, "veraltet.js"), "w", encoding="utf-8") as f:
                f.write("alt")
            data_dir = os.path.join(tmp, "data")
            bin_dir = os.path.join(tmp, "bin")
            os.makedirs(bin_dir)

            def stub(name, body):
                path = os.path.join(bin_dir, name)
                with open(path, "w", encoding="utf-8") as f:
                    f.write(f"#!/bin/bash\n{body}\n")
                os.chmod(path, 0o755)

            stub("pgrep", "exit 1")
            stub("codesign", f'echo "$@" >> "{tmp}/codesign"')
            env = {**os.environ, "PATH": f"{bin_dir}:{os.environ['PATH']}", "DACTYL_APP": app_path,
                   "DACTYL_DATA_DIR": data_dir}

            def build():
                return subprocess.run(["bash", os.path.join(repo, "scripts", "build-app.sh")], env=env,
                                      capture_output=True, text=True, timeout=60)

            proc = build()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            for rel in ("main.js", "package.json", *SERVER_FILES, "dactyl_actions.py", "index.html", "app.js", "style.css",
                        "default_config.json", "default_config_left.json", "js/matrix-constants.js", "js/actions.js", "js/side-profiles.js",
                        "js/config-sync.js", "firmware/dactyl_right/DactylMatrixConstants.h", "firmware/dactyl_right/dactyl_right.ino",
                        "firmware/dactyl_right/DactylLogic.h", "firmware/dactyl_left/dactyl_left.ino"):
                self.assertTrue(os.path.isfile(os.path.join(app_dir, rel)), rel)
            bundle_key = os.path.join(app_dir, "firmware", "dactyl_right", "DactylSplitKey.h")
            self.assertEqual(os.stat(bundle_key).st_mode & 0o777, 0o600)
            self.assertEqual(sorted(n for n in os.listdir(os.path.dirname(bundle_key)) if n.startswith("DactylSplitKey")),
                             ["DactylSplitKey.h"])
            self.assertNotIn("Kein ESP-NOW-Schlüssel", proc.stderr)
            # Kein Laufzeitzustand und keine Altlasten im signierten Paket
            self.assertFalse(os.path.exists(os.path.join(app_dir, "current_config.json")))
            self.assertFalse(os.path.exists(os.path.join(app_dir, "veraltet.js")))
            self.assertFalse(os.path.exists(app_dir + ".new"))
            with open(os.path.join(tmp, "codesign"), encoding="utf-8") as f:
                self.assertIn(f"--force --deep --sign - {app_path}", f.read())
            # Nutzer-Config wird einmalig übernommen, eine vorhandene nie überschrieben
            with open(os.path.join(data_dir, "current_config.json"), encoding="utf-8") as f:
                self.assertEqual(f.read(), '{"layers": "repo"}')
            self.assertFalse(os.path.exists(os.path.join(data_dir, "current_config_left.json")))
            with open(os.path.join(data_dir, "current_config.json"), "w", encoding="utf-8") as f:
                f.write('{"layers": "app"}')
            proc = build()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            with open(os.path.join(data_dir, "current_config.json"), encoding="utf-8") as f:
                self.assertEqual(f.read(), '{"layers": "app"}')
            # Ohne Schlüssel baut das Paket weiter, warnt aber: "Auf Dactyl flashen" bricht dann ab
            os.remove(repo_key)
            proc = build()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn("Kein ESP-NOW-Schlüssel", proc.stderr)
            self.assertFalse(os.path.exists(bundle_key))
            # Das Backup liegt neben dem Paket, nicht darin: codesign versiegelt es sonst mit
            backup = os.path.join(tmp, ".Dactyl.app.app-dir.old")
            # Ein früherer Lauf wurde nach dem Verschieben ins Backup hart beendet: der nächste Lauf stellt es wieder her
            os.rename(app_dir, backup)
            proc = build()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn("Abgebrochener Lauf erkannt", proc.stderr)
            self.assertTrue(os.path.isfile(os.path.join(app_dir, "main.js")))
            self.assertFalse(os.path.exists(backup))
            # Lauf nach dem Einsetzen der neuen App vor der Signaturprüfung beendet: Backup und App-Verzeichnis
            # existieren beide. Ist das Paket nicht gültig signiert, bleibt das Backup die gültige App.
            shutil.copytree(app_dir, backup)
            with open(os.path.join(backup, "marker.txt"), "w", encoding="utf-8") as f:
                f.write("gueltig-alt")
            with open(os.path.join(app_dir, "marker.txt"), "w", encoding="utf-8") as f:
                f.write("kaputt-neu")
            stub("codesign", 'if [ "$1" = "--verify" ]; then exit 1; fi')
            proc = build()
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("Abgebrochener Lauf erkannt", proc.stderr)
            with open(os.path.join(app_dir, "marker.txt"), encoding="utf-8") as f:
                self.assertEqual(f.read(), "gueltig-alt")
            self.assertFalse(os.path.exists(backup))
            # Ist das vorhandene Paket gültig signiert, wird das Backup nur gelöscht
            shutil.copytree(app_dir, backup)
            stub("codesign", "exit 0")
            proc = build()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertNotIn("Abgebrochener Lauf erkannt", proc.stderr)
            self.assertFalse(os.path.exists(backup))
            # Während codesign läuft, liegt kein Backup im Paket (sein späteres Löschen bräche die Signatur)
            stub("codesign", 'if [ "$1" = "--force" ]; then find "' + app_path + '" -name "*.old" >> "' + tmp + '/inside"; fi; exit 0')
            proc = build()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            with open(os.path.join(tmp, "inside"), encoding="utf-8") as f:
                self.assertEqual(f.read().strip(), "")
            # SIGTERM während des Signierens: die vorherige App kommt zurück
            with open(os.path.join(app_dir, "marker.txt"), "w", encoding="utf-8") as f:
                f.write("vorher")
            stub("codesign", 'if [ "$1" = "--force" ] && [ ! -f "' + tmp + '/sigterm-done" ]; then '
                             'touch "' + tmp + '/sigterm-done"; kill -TERM $PPID; fi; exit 0')
            proc = build()
            self.assertEqual(proc.returncode, 143, proc.stderr)
            with open(os.path.join(app_dir, "marker.txt"), encoding="utf-8") as f:
                self.assertEqual(f.read(), "vorher")
            self.assertFalse(os.path.exists(backup))
            # Signaturprüfung scheitert: die vorherige App bleibt vollständig, kein .old oder .new bleibt liegen
            with open(os.path.join(app_dir, "marker.txt"), "w", encoding="utf-8") as f:
                f.write("vorher")
            stub("codesign", 'if [ "$1" = "--verify" ]; then exit 1; fi')
            proc = build()
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("wiederhergestellt", proc.stderr)
            # Scheitert auch die Prüfung der wiederhergestellten App, bleibt das nicht stumm
            self.assertIn("WARNUNG", proc.stderr)
            with open(os.path.join(app_dir, "marker.txt"), encoding="utf-8") as f:
                self.assertEqual(f.read(), "vorher")
            self.assertFalse(os.path.exists(backup))
            self.assertFalse(os.path.exists(app_dir + ".new"))
            stub("codesign", "exit 0")
            # Läuft die App, baut das Skript nicht
            stub("pgrep", "exit 0")
            proc = build()
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("läuft noch", proc.stderr)

    def test_sync_firmware_sources_rolls_back_both_sketches(self):
        # Scheitert das Einsetzen des zweiten Sketches, kommen beide alten Sketches zurück
        with tempfile.TemporaryDirectory() as tmp:
            source = os.path.join(tmp, "bundle")
            data = os.path.join(tmp, "data")
            for name in server.FIRMWARE_SKETCHES:
                os.makedirs(os.path.join(source, name))
                with open(os.path.join(source, name, "Neu.h"), "w", encoding="utf-8") as f:
                    f.write("neu")
                os.makedirs(os.path.join(data, name))
                with open(os.path.join(data, name, "Alt.h"), "w", encoding="utf-8") as f:
                    f.write("alt")
            old = (server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE)
            real_replace = os.replace
            calls = []

            def failing_replace(src, dst):
                calls.append(dst)
                # Der vierte Aufruf setzt den zweiten neuen Sketch ein
                if len(calls) == 4:
                    raise OSError("Platte voll")
                return real_replace(src, dst)

            server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE = source, data, True
            try:
                with mock.patch.object(server.os, "replace", failing_replace):
                    with self.assertRaises(OSError):
                        server.sync_firmware_sources()
            finally:
                server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE = old
            for name in server.FIRMWARE_SKETCHES:
                self.assertEqual(sorted(os.listdir(os.path.join(data, name))), ["Alt.h"], name)
            self.assertEqual(sorted(os.listdir(data)), sorted(server.FIRMWARE_SKETCHES))

    def test_sync_firmware_sources_keeps_private_split_key(self):
        # "Auf Dactyl flashen" kompiliert im Datenverzeichnis: der ESP-NOW-Schlüssel muss dort ankommen, mit 0600
        with tempfile.TemporaryDirectory() as tmp:
            source = os.path.join(tmp, "bundle")
            data = os.path.join(tmp, "data")
            for name in server.FIRMWARE_SKETCHES:
                os.makedirs(os.path.join(source, name))
                with open(os.path.join(source, name, f"{name}.ino"), "w", encoding="utf-8") as f:
                    f.write(name)
            key = os.path.join(source, "dactyl_right", "DactylSplitKey.h")
            with open(key, "w", encoding="utf-8") as f:
                f.write("#define DACTYL_SPLIT_KEY_PRESENT 1\n")
            os.chmod(key, 0o600)
            old = (server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE)
            server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE = source, data, True
            try:
                server.sync_firmware_sources()
            finally:
                server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE = old
            copied = os.path.join(data, "dactyl_right", "DactylSplitKey.h")
            with open(copied, encoding="utf-8") as f:
                self.assertEqual(f.read(), "#define DACTYL_SPLIT_KEY_PRESENT 1\n")
            self.assertEqual(os.stat(copied).st_mode & 0o777, 0o600)

    def test_sync_firmware_sources_handles_readonly_dirs_orphans_and_missing_ino(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = os.path.join(tmp, "bundle")
            data = os.path.join(tmp, "data")
            for name in server.FIRMWARE_SKETCHES:
                os.makedirs(os.path.join(source, name, "sub"))
                for rel in ("Neu.h", f"{name}.ino", "sub/x.h", f"sub/{name}.ino"):
                    with open(os.path.join(source, name, rel), "w", encoding="utf-8") as f:
                        f.write(rel)
            # Gerenderte rechte .ino im Datenverzeichnis, links noch keine; ein Rest eines abgebrochenen Laufs
            os.makedirs(os.path.join(data, "dactyl_right", "alt"))
            with open(os.path.join(data, "dactyl_right", "dactyl_right.ino"), "w", encoding="utf-8") as f:
                f.write("gerendert")
            os.makedirs(os.path.join(data, ".dactyl_left.abc.new", "sub"))
            os.makedirs(os.path.join(data, ".fremd.old"))
            # Kopien älterer App-Versionen haben schreibgeschützte Verzeichnisse (0555)
            for d in (os.path.join(data, "dactyl_right", "alt"), os.path.join(data, ".dactyl_left.abc.new", "sub"),
                      os.path.join(data, ".dactyl_left.abc.new")):
                os.chmod(d, 0o555)
            # Signiertes Paket: Dateien und Verzeichnisse schreibgeschützt
            for dirpath, dirs, files in os.walk(source, topdown=False):
                for f in files:
                    os.chmod(os.path.join(dirpath, f), 0o444)
                os.chmod(dirpath, 0o555)
            old = (server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE)
            server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE = source, data, True
            try:
                server.sync_firmware_sources()
                server.sync_firmware_sources()   # zweiter Lauf ersetzt die kopierten Verzeichnisse
            finally:
                server.SOURCE_FIRMWARE_DIR, server.FIRMWARE_DIR, server.SEPARATE_FIRMWARE = old
                for dirpath, _, _ in os.walk(source):
                    os.chmod(dirpath, 0o755)
            with open(os.path.join(data, "dactyl_right", "dactyl_right.ino"), encoding="utf-8") as f:
                self.assertEqual(f.read(), "gerendert")
            with open(os.path.join(data, "dactyl_left", "dactyl_left.ino"), encoding="utf-8") as f:
                self.assertEqual(f.read(), "dactyl_left.ino")    # Vorlage, weil noch nichts gerendert ist
            self.assertTrue(os.path.isfile(os.path.join(data, "dactyl_left", "sub", "x.h")))
            # Nur die .ino im Wurzelverzeichnis wird ausgelassen, eine gleichnamige Datei in einem Unterordner nicht
            self.assertTrue(os.path.isfile(os.path.join(data, "dactyl_left", "sub", "dactyl_left.ino")))
            # Nur Reste der eigenen Sketches werden entfernt, auch schreibgeschützte
            self.assertEqual(sorted(os.listdir(data)), [".fremd.old", "dactyl_left", "dactyl_right"])
            self.assertFalse(os.path.exists(os.path.join(data, "dactyl_right", "alt")))

    def test_migrate_config_converts_modifier_hold_one_shot_combos(self):
        cb = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "MODIFIER_HOLD", "action": "OSM_LSHIFT"}
        keep = {**cb, "action": "KEY_LEFT_SHIFT"}
        cfg = {"layers": [[[{"tap": "KEY_A"}]]], "combos": [cb, keep]}
        migrated = server.migrate_config(cfg)
        self.assertEqual([c["behavior"] for c in migrated["combos"]], ["KEY_PRESS", "MODIFIER_HOLD"])
        self.assertEqual(cfg["combos"][0]["behavior"], "MODIFIER_HOLD")     # nicht in-place
        server.validate_config(migrated)
        self.assertEqual(server.migrate_config({"layers": []}), {"layers": [], "schemaVersion": server.CONFIG_SCHEMA_VERSION})
        # Firmware-Namen (ACT_OSM_*, ACT_CAPS_WORD) gelten wie die App-Namen
        for action in ("ACT_OSM_LSHIFT", "ACT_CAPS_WORD", "ACT_REPEAT", "ACT_ALT_REPEAT"):
            raw = {**cb, "action": action}
            with self.subTest(action=action):
                with self.assertRaises(ValueError):
                    server.generate_combos_cpp([raw])
                self.assertEqual(server.migrate_config({"layers": [], "combos": [raw]})["combos"][0]["behavior"], "KEY_PRESS")
        self.assertIsNone(server.migrate_config(None))
        # Gespeicherte Config und Profil mit der alten Form bleiben ladbar
        with tempfile.TemporaryDirectory() as tmp:
            old = (server.CONFIG_FILE, server.PROFILES_FILE)
            server.CONFIG_FILE = os.path.join(tmp, "c.json")
            server.PROFILES_FILE = os.path.join(tmp, "p.json")
            try:
                with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
                    json.dump(cfg, f)
                with open(server.PROFILES_FILE, "w", encoding="utf-8") as f:
                    json.dump({"profiles": [{"name": "Alt", "savedAt": "", "config": cfg}]}, f)
                self.assertEqual(server.load_config_for_app("R")["combos"][0]["behavior"], "KEY_PRESS")
                loaded = server.load_profiles("R")
                self.assertEqual(loaded["skipped"], [])
                self.assertEqual(loaded["profiles"][0]["config"]["combos"][0]["behavior"], "KEY_PRESS")
                # Speichern mit der alten Form: abgelehnt wie bei /api/config, nicht still umgewandelt
                with self.assertRaises(ValueError):
                    server.save_profiles_atomic({"revision": 0, "profiles": [{"name": "Neu", "savedAt": "", "config": cfg}]})
                with self.assertRaises(ValueError):
                    server.save_config_atomic(cfg)
            finally:
                server.CONFIG_FILE, server.PROFILES_FILE = old

    def test_schema_version_migrates_each_older_version_to_the_reference(self):
        import server_config
        base = os.path.join(ROOT_DIR, "tests", "config_schema")
        with open(os.path.join(base, "current.json"), encoding="utf-8") as f:
            reference = json.load(f)
        with open(os.path.join(base, "v0.json"), encoding="utf-8") as f:
            v0 = json.load(f)
        self.assertNotIn("schemaVersion", v0)
        self.assertEqual(reference["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
        self.assertEqual(server.CONFIG_SCHEMA_VERSION, len(server.CONFIG_MIGRATIONS))
        # Datei ohne Version und Datei mit ausdrücklicher Version 0 ergeben dieselbe Referenz
        self.assertEqual(server.migrate_config(v0), reference)
        self.assertEqual(server.migrate_config({**v0, "schemaVersion": 0}), reference)
        # Eine Datei der aktuellen Version bleibt gleich
        self.assertEqual(server.migrate_config(reference), reference)
        self.assertNotIn("schemaVersion", v0)       # nicht in-place
        # Mit einem weiteren Schritt läuft jede ältere Version durch alle folgenden Schritte
        steps = list(server.CONFIG_MIGRATIONS) + [lambda c: {**c, "extra": c.get("extra", 0) + 1}]
        with mock.patch.object(server_config, "CONFIG_MIGRATIONS", steps), \
                mock.patch.object(server_config, "CONFIG_SCHEMA_VERSION", len(steps)):
            for old in (None, 0, 1):
                with self.subTest(old=old):
                    src = {**v0} if old is None else {**v0, "schemaVersion": old}
                    out = server.migrate_config(src)
                    self.assertEqual(out["schemaVersion"], 2)
                    self.assertEqual(out["extra"], 1)
                    # Version 1 hat den Schritt 0 -> 1 schon hinter sich: er läuft nicht noch einmal
                    self.assertEqual(out["combos"][0]["behavior"], "MODIFIER_HOLD" if old == 1 else "KEY_PRESS")
            self.assertEqual(server.migrate_config({**reference, "extra": 5})["extra"], 6)

    def test_schema_version_rejects_invalid_and_newer_versions(self):
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        newer = server.CONFIG_SCHEMA_VERSION + 1
        for bad in (newer, "1", 1.5, -1, True, None):
            with self.subTest(version=bad):
                with self.assertRaises(ValueError):
                    server.migrate_config({**cfg, "schemaVersion": bad})
                with self.assertRaises(ValueError):
                    server.validate_config({**cfg, "schemaVersion": bad})
        server.validate_config({**cfg, "schemaVersion": server.CONFIG_SCHEMA_VERSION})

    def test_save_never_overwrites_a_stored_config_of_a_newer_version(self):
        import contextlib
        import server_config
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        newer = {**cfg, "schemaVersion": server.CONFIG_SCHEMA_VERSION + 1}
        with tempfile.TemporaryDirectory() as tmp:
            old = server.CONFIG_FILE
            server.CONFIG_FILE = os.path.join(tmp, "c.json")
            try:
                with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
                    json.dump(newer, f)
                with self.assertRaises(ValueError):
                    server.save_config_atomic(cfg)
                with self.assertRaises(ValueError):
                    server.save_config_and_firmware(cfg)
                with open(server.CONFIG_FILE, encoding="utf-8") as f:
                    self.assertEqual(json.load(f), newer)
                # Eine ungültige Version (kein Text, keine Zahl) blockiert das Speichern nicht: sie ist nicht "neuer"
                for bad in ("x", -1, 1.5, True, None):
                    with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
                        json.dump({**cfg, "schemaVersion": bad}, f)
                    server.save_config_atomic(cfg)
                    with open(server.CONFIG_FILE, encoding="utf-8") as f:
                        self.assertEqual(json.load(f)["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                # Die Prüfung und das Schreiben laufen unter der Sperre der Config-Datei
                with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
                    json.dump(cfg, f)
                locked = []
                real = server_config.config_write_lock

                @contextlib.contextmanager
                def spy(path):
                    with real(path):
                        locked.append(path)
                        yield
                with mock.patch.object(server_config, "config_write_lock", spy):
                    server.save_config_atomic(cfg)
                self.assertEqual(locked, [server.CONFIG_FILE])
                # Eine unlesbare Datei blockiert das Speichern nicht
                with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
                    f.write("{kaputt")
                server.save_config_atomic(cfg)
            finally:
                server.CONFIG_FILE = old

    def test_schema_version_accepts_an_integral_float_like_the_app(self):
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        self.assertEqual(server.migrate_config(json.loads('{"layers": [[[{"tap": "KEY_A"}]]], "schemaVersion": 1.0}'))
                         ["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
        for bad in (1.5, float(server.CONFIG_SCHEMA_VERSION + 1)):
            with self.assertRaises(ValueError):
                server.migrate_config({**cfg, "schemaVersion": bad})

    def test_schema_version_is_written_to_config_profile_and_backup(self):
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        with tempfile.TemporaryDirectory() as tmp:
            old = (server.CONFIG_FILE, server.PROFILES_FILE, server.BACKUP_DIR)
            server.CONFIG_FILE = os.path.join(tmp, "c.json")
            server.PROFILES_FILE = os.path.join(tmp, "p.json")
            server.BACKUP_DIR = os.path.join(tmp, "b")
            try:
                server.save_config_atomic(cfg)
                with open(server.CONFIG_FILE, encoding="utf-8") as f:
                    self.assertEqual(json.load(f)["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                self.assertEqual(server.load_config_for_app("R")["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                server.save_profiles_atomic({"revision": 0, "profiles": [{"name": "A", "savedAt": "", "config": cfg}]})
                with open(server.PROFILES_FILE, encoding="utf-8") as f:
                    self.assertEqual(json.load(f)["profiles"][0]["config"]["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                name = server.create_backup(cfg, "R", "flash")
                with open(os.path.join(server.side_paths("R")["backups"], name), encoding="utf-8") as f:
                    self.assertEqual(json.load(f)["config"]["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                # Dieselbe Belegung mit und ohne Version ist kein neues Backup
                self.assertIsNone(server.create_backup({**cfg, "schemaVersion": server.CONFIG_SCHEMA_VERSION}, "R", "flash"))
            finally:
                server.CONFIG_FILE, server.PROFILES_FILE, server.BACKUP_DIR = old

    def test_stored_files_without_or_with_newer_version_on_read(self):
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        newer = {**cfg, "schemaVersion": server.CONFIG_SCHEMA_VERSION + 1}
        with tempfile.TemporaryDirectory() as tmp:
            old = (server.CONFIG_FILE, server.PROFILES_FILE, server.BACKUP_DIR)
            server.CONFIG_FILE = os.path.join(tmp, "c.json")
            server.PROFILES_FILE = os.path.join(tmp, "p.json")
            server.BACKUP_DIR = os.path.join(tmp, "b")
            try:
                with open(server.PROFILES_FILE, "w", encoding="utf-8") as f:
                    json.dump({"profiles": [{"name": "Alt", "savedAt": "", "config": cfg},
                                            {"name": "Neu", "savedAt": "", "config": newer}]}, f)
                loaded = server.load_profiles("R")
                self.assertEqual([p["name"] for p in loaded["profiles"]], ["Alt"])
                self.assertEqual(loaded["profiles"][0]["config"]["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                self.assertEqual(len(loaded["skipped"]), 1)
                self.assertIn("Neu", loaded["skipped"][0])
                folder = server.side_paths("R")["backups"]
                os.makedirs(folder)
                for n, c in ((1, cfg), (2, newer)):
                    with open(os.path.join(folder, f"backup-00000{n}-20260101-000000-000.json"), "w", encoding="utf-8") as f:
                        json.dump({"created": n, "savedAt": "", "reason": "sync", "config": c}, f)
                result = server.load_backups("R")
                self.assertEqual(len(result["backups"]), 1)
                self.assertEqual(result["backups"][0]["config"]["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
                self.assertEqual(result["skipped"], 1)
            finally:
                server.CONFIG_FILE, server.PROFILES_FILE, server.BACKUP_DIR = old

    def test_main_js_starts_bundled_server_with_data_dir(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, "main.js"), encoding="utf-8") as f:
            main_js = f.read()
        # Kein fest eingetragener Checkout-Pfad: server.py liegt im Paket neben main.js
        self.assertNotIn("/Users/", main_js)
        self.assertNotIn("REPO_DIR", main_js)
        self.assertIn("const SERVER_DIR = __dirname;", main_js)
        self.assertIn("path.join(SERVER_DIR, 'server.py')", main_js)
        self.assertIn("DACTYL_DATA_DIR: DATA_DIR", main_js)
        # build-app.sh nutzt denselben Datenpfad wie main.js (userData = Name aus package.json)
        with open(os.path.join(root, "package.json"), encoding="utf-8") as f:
            name = json.load(f)["name"]
        self.assertIn("path.join(app.getPath('userData'), 'data')", main_js)
        # WebSerial-Portauswahl: Handler fängt select-serial-port ab und wartet auf serial-port-added
        self.assertIn("select-serial-port", main_js)
        self.assertIn("serial-port-added", main_js)
        self.assertIn("matchSerialPort", main_js)
        with open(os.path.join(root, "scripts", "build-app.sh"), encoding="utf-8") as f:
            self.assertIn(f"$HOME/Library/Application Support/{name}/data", f.read())

    def test_data_dir_keeps_bundle_unchanged_and_flashes_a_copy(self):
        # server.py mit DACTYL_DATA_DIR wie in der App: Configs und gerenderte .ino nur im Datenverzeichnis
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with tempfile.TemporaryDirectory() as tmp:
            bundle = os.path.join(tmp, "bundle")
            os.makedirs(bundle)
            for name in (*SERVER_FILES, "dactyl_actions.py", "default_config.json", "default_config_left.json"):
                shutil.copy(os.path.join(root, name), bundle)
            for name in ("dactyl_right", "dactyl_left"):
                shutil.copytree(os.path.join(root, "firmware", name), os.path.join(bundle, "firmware", name))
            data = os.path.join(tmp, "data")
            # Das Paket ist signiert und schreibgeschützt: Kopien im Datenverzeichnis müssen trotzdem ersetzbar sein
            for dirpath, _, files in os.walk(os.path.join(bundle, "firmware")):
                for name in files:
                    os.chmod(os.path.join(dirpath, name), 0o444)
            stale = os.path.join(data, "firmware", "dactyl_right", "Veraltet.h")
            script = "\n".join([
                "import json, os, sys",
                f"sys.path.insert(0, {bundle!r})",
                "import server",
                "server.save_config_and_firmware({'layers': [[[{'tap': 'KEY_Z'}]]]}, 'L')",
                # Eine ältere App-Version hat eine Datei hinterlassen, die das Paket nicht mehr enthält
                f"open({stale!r}, 'w').write('alt')",
                "server.save_config_and_firmware({'layers': [[[{'tap': 'KEY_Y'}]]]}, 'R')",
                "server.save_config_atomic({'layers': [[[{'tap': 'KEY_Q'}]]]}, 'R')",
                "print(json.dumps({'sketch': server.side_paths('L')['sketch'],"
                " 'user': server.load_config_for_app('R').get('source')}))",
            ])
            env = {**os.environ, "DACTYL_DATA_DIR": data}
            proc = subprocess.run([sys.executable, "-c", script], env=env, capture_output=True, text=True,
                                  timeout=30, cwd=tmp)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            result = json.loads(proc.stdout.strip().splitlines()[-1])
            self.assertEqual(result["sketch"], os.path.join(data, "firmware", "dactyl_left"))
            self.assertEqual(result["user"], "user")
            # Gerenderte linke .ino im Datenverzeichnis; der spätere Flash der rechten Hälfte lässt sie stehen
            with open(os.path.join(data, "firmware", "dactyl_left", "dactyl_left.ino"), encoding="utf-8") as f:
                rendered = f.read()
            self.assertIn("'z'", rendered)
            self.assertNotIn("#define KEYMAP_DEFAULTS_ID 0UL", rendered)
            with open(os.path.join(data, "firmware", "dactyl_right", "dactyl_right.ino"), encoding="utf-8") as f:
                self.assertIn("'y'", f.read())
            # Der zweite Abgleich entfernt die veraltete Datei und lässt keine Temp-Verzeichnisse zurück
            self.assertFalse(os.path.exists(stale))
            self.assertEqual(sorted(os.listdir(os.path.join(data, "firmware"))), ["dactyl_left", "dactyl_right"])
            for name in ("dactyl_left/dactyl_left.ino", "dactyl_right/dactyl_right.ino"):
                with open(os.path.join(bundle, "firmware", name), encoding="utf-8") as f, \
                        open(os.path.join(root, "firmware", name), encoding="utf-8") as g:
                    self.assertEqual(f.read(), g.read(), name)
            # Der linke Sketch bindet ../dactyl_right/ ein: beide Sketches liegen im Datenverzeichnis
            self.assertTrue(os.path.isfile(os.path.join(data, "firmware", "dactyl_right", "DactylLogic.h")))
            self.assertTrue(os.path.isfile(os.path.join(data, "current_config_left.json")))
            self.assertTrue(os.path.isfile(os.path.join(data, "current_config.json")))
            self.assertFalse(os.path.exists(os.path.join(bundle, "current_config.json")))
            self.assertFalse(os.path.exists(os.path.join(bundle, "current_config_left.json")))

    def test_rebuild_app_script_quits_builds_and_restarts(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, "package.json"), encoding="utf-8") as f:
            pkg = json.load(f)
        self.assertEqual(pkg["scripts"]["rebuild:app"],
                         "bash scripts/generate-split-key.sh --if-missing && python3 scripts/generate-ota-key.py --if-missing && bash scripts/rebuild-app.sh")
        with open(os.path.join(root, "scripts", "rebuild-app.sh"), encoding="utf-8") as f:
            script = f.read()
        self.assertIn("set -euo pipefail", script)
        # Sauber beenden (before-quit stoppt server.py), nie per kill
        quit_at = script.index('to quit"')
        build_at = script.index('bash "$REPO_DIR/scripts/build-app.sh"')
        open_at = script.index('open -a "$APP"')
        self.assertLess(quit_at, build_at)
        self.assertLess(build_at, open_at)
        code = "\n".join(line for line in script.splitlines() if not line.lstrip().startswith("#"))
        self.assertNotRegex(code, r"\b(kill|pkill|killall)\b")
        # Erfolg erst mit neuer server.py-PID und HTTP 200
        self.assertIn('[ "$pid" != "$OLD_PID" ]', script)
        self.assertIn('-H "Host: localhost:$PORT"', script)

    def test_rebuild_app_script_paths_with_stubbed_commands(self):
        # Führt rebuild-app.sh mit Stub-Befehlen aus: Zustand (App läuft, Server-PID) liegt in Dateien
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with tempfile.TemporaryDirectory() as tmp:
            repo = os.path.join(tmp, "repo")
            os.makedirs(os.path.join(repo, "scripts"))
            shutil.copy(os.path.join(root, "scripts", "rebuild-app.sh"), os.path.join(repo, "scripts"))
            state = os.path.join(tmp, "state")
            os.makedirs(state)
            with open(os.path.join(repo, "scripts", "build-app.sh"), "w", encoding="utf-8") as f:
                f.write(f'echo build >> "{state}/log"\n[ ! -e "{state}/build_fails" ]\n')
            bin_dir = os.path.join(tmp, "bin")
            os.makedirs(bin_dir)
            stubs = {
                # Muster mitschreiben: pgrep -f bekommt einen Regex
                "pgrep": f'echo "$2" > "{state}/pattern"; [ -e "{state}/app" ]',
                "lsof": f'[ -e "{state}/pid" ] && cat "{state}/pid"; true',
                # Sauberes Beenden: App und ihr Server enden (außer quit_hangs); quit_denied = fehlende Berechtigung
                "osascript": f'[ -e "{state}/quit_denied" ] && exit 1; echo quit >> "{state}/log"; '
                             f'[ -e "{state}/quit_hangs" ] || rm -f "{state}/app" "{state}/pid"',
                "open": f'echo open >> "{state}/log"; touch "{state}/app"; echo 2222 > "{state}/pid"',
                "curl": "printf 200",
                "sleep": "true",
            }
            for name, body in stubs.items():
                path = os.path.join(bin_dir, name)
                with open(path, "w", encoding="utf-8") as f:
                    f.write(f"#!/bin/bash\n{body}\n")
                os.chmod(path, 0o755)
            app_path = os.path.join(tmp, "Dactyl.app")
            env = {**os.environ, "PATH": f"{bin_dir}:/usr/bin:/bin", "DACTYL_APP": app_path,
                   "DACTYL_QUIT_TIMEOUT": "1", "DACTYL_START_TIMEOUT": "1"}

            def run(*present, app=None):
                env["DACTYL_APP"] = app or app_path
                for name in ("app", "pid", "log", "quit_hangs", "quit_denied", "build_fails"):
                    p = os.path.join(state, name)
                    if os.path.exists(p):
                        os.remove(p)
                for name in present:
                    with open(os.path.join(state, name), "w", encoding="utf-8") as f:
                        f.write("1111\n" if name == "pid" else "")
                proc = subprocess.run(["bash", os.path.join(repo, "scripts", "rebuild-app.sh")], env=env,
                                      capture_output=True, text=True, timeout=30)
                log_path = os.path.join(state, "log")
                log = open(log_path, encoding="utf-8").read().split() if os.path.exists(log_path) else []
                return proc, log

            # App läuft: beenden, bauen, starten, neue PID
            proc, log = run("app", "pid")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(log, ["quit", "build", "open"])
            self.assertIn("1111 -> 2222", proc.stdout)
            # pgrep erhält den Pfad als wörtlichen Regex ("." escaped)
            with open(os.path.join(state, "pattern"), encoding="utf-8") as f:
                pattern = f.read().strip()
            self.assertTrue(pattern.endswith("/Dactyl\\.app/Contents/MacOS/"), pattern)
            self.assertIsNotNone(re.fullmatch(pattern, app_path + "/Contents/MacOS/"))
            # App läuft nicht, Port frei: bauen und starten ohne Quit; ohne alte PID meldet es "keine"
            proc, log = run()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(log, ["build", "open"])
            self.assertIn("keine -> 2222", proc.stdout)
            # Schrägstrich am Ende von DACTYL_APP: die laufende App wird trotzdem erkannt und beendet
            proc, log = run("app", "pid", app=app_path + "//")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(log, ["quit", "build", "open"])
            with open(os.path.join(state, "pattern"), encoding="utf-8") as f:
                self.assertNotIn("//", f.read())
            # osascript scheitert (Automation-Berechtigung verweigert): Meldung mit App-Pfad, nichts bauen
            proc, log = run("app", "pid", "quit_denied")
            self.assertNotEqual(proc.returncode, 0)
            self.assertEqual(log, [])
            self.assertIn("osascript", proc.stderr)
            self.assertIn(app_path, proc.stderr)
            # Kein Worktree (kein .git): keine Warnung
            self.assertNotIn("Worktree", proc.stderr)
            # Fremder Server auf dem Port ohne App: nichts bauen, nichts starten
            proc, log = run("pid")
            self.assertNotEqual(proc.returncode, 0)
            self.assertEqual(log, [])
            self.assertIn("Port 8088", proc.stderr)
            # App lässt sich nicht beenden: nichts bauen
            proc, log = run("app", "pid", "quit_hangs")
            self.assertNotEqual(proc.returncode, 0)
            self.assertEqual(log, ["quit"])
            # Build scheitert: nicht starten
            proc, log = run("build_fails")
            self.assertNotEqual(proc.returncode, 0)
            self.assertEqual(log, ["build"])
            self.assertIn("rebuild:app", proc.stderr)
            # DACTYL_APP=/ ergibt nach dem Kürzen einen leeren Pfad: abbrechen, nichts beenden oder bauen
            proc, log = run("app", "pid", app="/")
            self.assertNotEqual(proc.returncode, 0)
            self.assertEqual(log, [])
            self.assertIn("DACTYL_APP", proc.stderr)
            # Aufruf aus einem Worktree (.git ist eine Datei): Warnung, der Ablauf läuft weiter
            with open(os.path.join(repo, ".git"), "w", encoding="utf-8") as f:
                f.write("gitdir: /tmp/elsewhere\n")
            proc, log = run()
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn("Worktree", proc.stderr)
            self.assertEqual(log, ["build", "open"])

    def test_left_user_config_is_not_versioned(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, ".gitignore"), encoding="utf-8") as f:
            ignored = [line.strip() for line in f]
        self.assertIn("current_config_left.json", ignored)
        self.assertTrue(os.path.exists(os.path.join(root, "default_config_left.json")))


class TestNvsBackup(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.old = (server.BACKUP_DIR, server.LEFT_BACKUP_DIR, server.find_esptool, server.find_serial_port, server.run_cli,
                    server.query_device_side)
        server.BACKUP_DIR = os.path.join(self.tmp.name, "right")
        server.LEFT_BACKUP_DIR = os.path.join(self.tmp.name, "left")
        server.find_esptool = lambda: "/opt/esptool"
        server.find_serial_port = lambda side="R": "/dev/cu.usbserial-" + side
        server.query_device_side = lambda port: port[-1]
        self.calls = []
        self.written = []

    def tearDown(self):
        (server.BACKUP_DIR, server.LEFT_BACKUP_DIR, server.find_esptool, server.find_serial_port, server.run_cli,
         server.query_device_side) = self.old
        self.tmp.cleanup()

    def fake_esptool(self, data=None, code=0):
        """Ersetzt run_cli; read-flash schreibt data in die Zieldatei, wie esptool es tut."""
        def fake_run(cmd, timeout_s, on_line=None):
            self.calls.append(cmd)
            if "read-flash" in cmd and data is not None:
                with open(cmd[-1], "wb") as f:
                    f.write(data)
            if "write-flash" in cmd:
                with open(cmd[-1], "rb") as f:
                    self.written.append(f.read())
            if on_line:
                on_line("esptool line")
            return code, "esptool output"
        server.run_cli = fake_run

    def test_flash_and_restore_refuse_while_another_process_holds_the_usb_lock(self):
        lock_file = os.path.join(self.tmp.name, "usb.lock")
        name = server.save_nvs_image(b"\x00" * server.NVS_SIZE, "R")
        self.fake_esptool()
        holder = subprocess.Popen([sys.executable, "-c",
                                   "import fcntl, sys, time; f = open(sys.argv[1], 'a'); fcntl.flock(f, fcntl.LOCK_EX); "
                                   "print('locked', flush=True); time.sleep(30)", lock_file],
                                  stdout=subprocess.PIPE, text=True)
        try:
            self.assertEqual(holder.stdout.readline().strip(), "locked")
            with mock.patch.object(server, "USB_LOCK_FILE", lock_file):
                for result in (server.flash_firmware("R"), server.restore_nvs("R", name[:-4])):
                    self.assertFalse(result["success"])
                    self.assertIn("läuft bereits", result["error"])
            self.assertEqual(self.calls, [])
        finally:
            holder.kill()
            holder.wait()
            holder.stdout.close()
        # Nach dem Ende des anderen Prozesses ist die Sperre frei
        self.fake_esptool(b"\x01" * server.NVS_SIZE)
        with mock.patch.object(server, "USB_LOCK_FILE", lock_file):
            self.assertTrue(server.restore_nvs("R", name[:-4])["success"])

    def test_usb_lock_refuses_symlink_and_unusable_path(self):
        target = os.path.join(self.tmp.name, "target")
        link = os.path.join(self.tmp.name, "link.lock")
        os.symlink(target, link)
        self.fake_esptool()
        with mock.patch.object(server, "USB_LOCK_FILE", link):
            result = server.flash_firmware("R")
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "port")
        self.assertIn("USB-Sperre", result["error"])
        self.assertFalse(os.path.exists(target))
        with mock.patch.object(server, "USB_LOCK_FILE", os.path.join(self.tmp.name, "missing", "usb.lock")):
            self.assertIn("USB-Sperre", server.flash_firmware("R")["error"])
        self.assertEqual(self.calls, [])

    def test_usb_lock_file_is_private(self):
        lock = os.path.join(self.tmp.name, "new.lock")
        with mock.patch.object(server, "USB_LOCK_FILE", lock), \
                mock.patch.object(server, "find_arduino_cli", lambda: None):
            server.flash_firmware("R")
        self.assertEqual(os.stat(lock).st_mode & 0o777, 0o600)

    def test_nvs_layout_matches_min_spiffs_partition_table(self):
        self.assertEqual(server.NVS_OFFSET, 0x9000)
        self.assertEqual(server.NVS_SIZE, 20 * 1024)
        self.assertIn("PartitionScheme=min_spiffs", server.FIRMWARE_FQBN)

    def test_dump_reads_nvs_partition_and_saves_it_next_to_config_backups(self):
        image = bytes(range(256)) * (server.NVS_SIZE // 256)
        self.fake_esptool(image)
        lines = []
        name = server.dump_nvs("/dev/cu.usbserial-x", "L", lines.append)
        cmd = self.calls[0]
        self.assertEqual(cmd[0], "/opt/esptool")
        self.assertEqual(cmd[cmd.index("--port") + 1], "/dev/cu.usbserial-x")
        self.assertEqual(cmd[cmd.index("--baud") + 1], "115200")
        i = cmd.index("read-flash")
        self.assertEqual(cmd[i + 1:i + 3], ["0x9000", "0x5000"])
        self.assertEqual(lines, ["esptool line"])
        self.assertRegex(name, r"^nvs-000001-\d{8}-\d{6}-\d{3}\.bin$")
        with open(os.path.join(server.LEFT_BACKUP_DIR, name), "rb") as f:
            self.assertEqual(f.read(), image)
        # Die Temp-Datei von esptool bleibt nicht liegen
        self.assertFalse(os.path.exists(cmd[-1]))
        self.assertEqual(server.load_nvs_backups("L")["backups"][0]["id"], name[:-4])
        self.assertEqual(server.load_nvs_backups("R")["backups"], [])

    def test_dump_rejects_short_image_and_failed_read(self):
        self.fake_esptool(b"\xff" * 100)
        with self.assertRaises(RuntimeError):
            server.dump_nvs("/dev/cu.usbserial-x", "R")
        self.fake_esptool(b"\xff" * server.NVS_SIZE, code=2)
        with self.assertRaises(RuntimeError):
            server.dump_nvs("/dev/cu.usbserial-x", "R")
        self.assertEqual(server.nvs_backup_names(server.BACKUP_DIR), [])

    def test_dump_rejects_erased_partition(self):
        self.fake_esptool(b"\xff" * server.NVS_SIZE)
        with self.assertRaises(server.NvsEmptyError):
            server.dump_nvs("/dev/cu.usbserial-x", "R")
        self.assertEqual(server.nvs_backup_names(server.BACKUP_DIR), [])

    def test_backup_folder_is_private(self):
        server.save_nvs_image(b"\x00" * server.NVS_SIZE, "R")
        self.assertEqual(os.stat(server.BACKUP_DIR).st_mode & 0o777, 0o700)
        name = server.nvs_backup_names(server.BACKUP_DIR)[0]
        self.assertEqual(os.stat(os.path.join(server.BACKUP_DIR, name)).st_mode & 0o777, 0o600)

    def test_dump_without_esptool_raises(self):
        server.find_esptool = lambda: None
        with self.assertRaises(RuntimeError):
            server.dump_nvs("/dev/cu.usbserial-x", "R")

    def test_nvs_backups_keep_the_newest_and_count_up(self):
        image = b"\x00" * server.NVS_SIZE
        names = [server.save_nvs_image(image, "R", now=1_800_000_000 + i) for i in range(server.MAX_NVS_BACKUPS + 2)]
        kept = server.nvs_backup_names(server.BACKUP_DIR)
        self.assertEqual(len(kept), server.MAX_NVS_BACKUPS)
        self.assertEqual(kept[0], names[-1])
        self.assertNotIn(names[0], kept)
        # Eine zurückgestellte Uhr ändert die Reihenfolge nicht
        newest = server.save_nvs_image(image, "R", now=1)
        self.assertEqual(server.nvs_backup_names(server.BACKUP_DIR)[0], newest)

    def test_restore_writes_backup_to_nvs_offset_on_matching_port(self):
        image = b"\xab" * server.NVS_SIZE
        name = server.save_nvs_image(image, "L")
        current = b"\xcd" * server.NVS_SIZE
        self.fake_esptool(current)
        result = server.restore_nvs("L", name[:-4])
        self.assertTrue(result["success"], result)
        self.assertEqual(result["port"], "/dev/cu.usbserial-L")
        # Zuerst den aktuellen Stand lesen und sichern, dann schreiben
        self.assertEqual([c[c.index("--after") + 2] for c in self.calls], ["read-flash", "write-flash"])
        cmd = self.calls[1]
        self.assertEqual(cmd[cmd.index("--port") + 1], "/dev/cu.usbserial-L")
        i = cmd.index("write-flash")
        self.assertEqual(cmd[i + 1], "0x9000")
        self.assertEqual(self.written, [image])
        # Die Temp-Kopie des Abbilds bleibt nicht liegen
        self.assertFalse(os.path.exists(cmd[i + 2]))
        with open(os.path.join(server.LEFT_BACKUP_DIR, result["previousBackup"]), "rb") as f:
            self.assertEqual(f.read(), current)

    def test_restore_of_oldest_image_survives_pruning(self):
        oldest = b"\x11" * server.NVS_SIZE
        names = [server.save_nvs_image(oldest if i == 0 else b"\x22" * server.NVS_SIZE, "R", now=1_800_000_000 + i)
                 for i in range(server.MAX_NVS_BACKUPS)]
        self.fake_esptool(b"\x33" * server.NVS_SIZE)
        result = server.restore_nvs("R", names[0][:-4])
        self.assertTrue(result["success"], result)
        # Die Sicherung des aktuellen Stands hat das älteste Abbild aufgeräumt; geschrieben wird trotzdem sein Inhalt
        self.assertNotIn(names[0], server.nvs_backup_names(server.BACKUP_DIR))
        self.assertEqual(self.written, [oldest])

    def test_restore_rechecks_port_side_after_the_dump(self):
        name = server.save_nvs_image(b"\xab" * server.NVS_SIZE, "L")
        self.fake_esptool(b"\x01" * server.NVS_SIZE)
        server.query_device_side = lambda port: "R"
        result = server.restore_nvs("L", name[:-4])
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "port")
        self.assertEqual([c[c.index("--after") + 2] for c in self.calls], ["read-flash"])

    def test_restore_stops_when_backup_of_current_state_fails(self):
        name = server.save_nvs_image(b"\xab" * server.NVS_SIZE, "R")
        self.fake_esptool(b"\x00" * 10)
        result = server.restore_nvs("R", name[:-4])
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "nvs")
        self.assertNotIn("write-flash", [arg for c in self.calls for arg in c])

    def test_restore_onto_erased_partition_needs_no_previous_backup(self):
        name = server.save_nvs_image(b"\xab" * server.NVS_SIZE, "R")
        self.fake_esptool(b"\xff" * server.NVS_SIZE)
        result = server.restore_nvs("R", name[:-4])
        self.assertTrue(result["success"], result)
        self.assertIsNone(result["previousBackup"])
        self.assertIn("write-flash", self.calls[-1])

    def test_restore_rejects_invalid_ids_before_touching_a_port(self):
        server.save_nvs_image(b"\x00" * server.NVS_SIZE, "R")
        self.fake_esptool()
        probed = []
        server.find_serial_port = lambda side="R": probed.append(side) or "/dev/cu.usbserial-R"
        for bad in (None, 5, "", "../right/nvs-000001-20270101-000000-000", "nvs-1-x", "nvs-000099-20270101-000000-000"):
            with self.assertRaises(ValueError, msg=repr(bad)):
                server.restore_nvs("R", bad)
        # Eine Sicherung der rechten Hälfte ist links unbekannt
        with self.assertRaises(ValueError):
            server.restore_nvs("L", server.nvs_backup_names(server.BACKUP_DIR)[0][:-4])
        self.assertEqual(probed, [])
        self.assertEqual(self.calls, [])

    def test_restore_rejects_image_with_wrong_size(self):
        os.makedirs(server.BACKUP_DIR)
        with open(os.path.join(server.BACKUP_DIR, "nvs-000001-20270101-000000-000.bin"), "wb") as f:
            f.write(b"\x00" * 10)
        with self.assertRaises(ValueError):
            server.restore_nvs("R", "nvs-000001-20270101-000000-000")
        self.assertEqual(server.load_nvs_backups("R")["backups"], [])

    def test_restore_without_matching_port_writes_nothing(self):
        name = server.save_nvs_image(b"\x00" * server.NVS_SIZE, "R")
        server.find_serial_port = lambda side="R": None
        self.fake_esptool()
        result = server.restore_nvs("R", name[:-4])
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "port")
        self.assertEqual(self.calls, [])

    def test_restore_reports_esptool_failure(self):
        name = server.save_nvs_image(b"\x00" * server.NVS_SIZE, "R")
        self.fake_esptool(b"\x01" * server.NVS_SIZE)
        fake_read = server.run_cli

        def failing_write(cmd, timeout_s, on_line=None):
            if "write-flash" in cmd:
                self.calls.append(cmd)
                return 1, "write failed"
            return fake_read(cmd, timeout_s, on_line)
        server.run_cli = failing_write
        result = server.restore_nvs("R", name[:-4])
        self.assertFalse(result["success"])
        self.assertEqual(result["stage"], "nvs")
        self.assertIn("write-flash", self.calls[-1])


class TestFlashScript(unittest.TestCase):
    """scripts/flash.py (npm run flash): Flash aus dem Repository mit NVS-Sicherung im Datenordner der App."""

    @classmethod
    def setUpClass(cls):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        sys.path.insert(0, os.path.join(root, "scripts"))
        try:
            import flash
        finally:
            sys.path.pop(0)
        cls.flash = flash
        cls.root = os.path.abspath(root)

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.old = (server.BACKUP_DIR, server.LEFT_BACKUP_DIR, server.flash_firmware, server.SKETCH_DIR,
                    server.LEFT_SKETCH_DIR)
        self.env = {"DACTYL_DATA_DIR": self.tmp.name}
        self.seen = []

    def tearDown(self):
        (server.BACKUP_DIR, server.LEFT_BACKUP_DIR, server.flash_firmware, server.SKETCH_DIR,
         server.LEFT_SKETCH_DIR) = self.old
        self.tmp.cleanup()

    def fake_flash(self, result):
        def fake(side="R", on_output=None):
            self.seen.append((side, server.side_paths(side)["sketch"], server.side_paths(side)["backups"]))
            on_output("nvs", "esptool line")
            return dict(result, side=side)
        server.flash_firmware = fake

    def run_main(self, argv, boot_log=""):
        import io
        out, err = io.StringIO(), io.StringIO()
        self.boot_ports = []

        def reader(port):
            self.boot_ports.append(port)
            return boot_log

        with mock.patch("sys.stderr", err):
            code = self.flash.main(argv, environ=self.env, out=out, read_boot_log=reader)
        return code, out.getvalue(), err.getvalue()

    def test_package_json_runs_flash_script_after_key_check(self):
        with open(os.path.join(self.root, "package.json"), encoding="utf-8") as f:
            scripts = json.load(f)["scripts"]
        self.assertEqual(scripts["flash"],
                         "bash scripts/generate-split-key.sh --if-missing && python3 scripts/generate-ota-key.py --if-missing && python3 scripts/flash.py")

    def test_flash_uses_repository_sketch_and_app_backup_dir(self):
        # Ein vorher gesetzter Datenordner-Sketch (wie in der App) darf nicht gelten
        server.SKETCH_DIR = server.LEFT_SKETCH_DIR = os.path.join(self.tmp.name, "firmware", "copy")
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": "nvs-000001-x.bin",
                         "message": "ok"})
        code, out, _ = self.run_main(["l"])
        self.assertEqual(code, 0)
        side, sketch, backups = self.seen[0]
        self.assertEqual(side, "L")
        # Repository-Sketch, keine Kopie im Datenordner: kein Layout gerendert, die NVS-Keymap bleibt
        self.assertEqual(os.path.abspath(sketch), os.path.join(self.root, "firmware", "dactyl_left"))
        self.assertEqual(backups, os.path.join(self.tmp.name, "config_backups", "left"))
        self.assertIn("[nvs] esptool line", out)
        self.assertIn(os.path.join(backups, "nvs-000001-x.bin"), out)

    def test_flash_right_side(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": None, "message": "ok"})
        code, out, err = self.run_main(["R"])
        self.assertEqual(code, 0)
        self.assertEqual(self.seen[0][1:], (os.path.join(self.root, "firmware", "dactyl_right"),
                                            os.path.join(self.tmp.name, "config_backups", "right")))
        self.assertNotIn("keine NVS-Sicherung", out)
        self.assertIn("keine NVS-Sicherung", err)

    def test_default_backup_dir_is_the_app_data_dir(self):
        self.assertEqual(self.flash.app_data_dir({}),
                         os.path.expanduser("~/Library/Application Support/dactyl-configurator/data"))
        with open(os.path.join(self.root, "scripts", "build-app.sh"), encoding="utf-8") as f:
            self.assertIn('$HOME/Library/Application Support/dactyl-configurator/data', f.read())

    def test_npm_flash_backs_up_nvs_before_the_upload(self):
        # Echtes flash_firmware: nur arduino-cli, esptool und die Port-Erkennung sind ersetzt
        calls = []
        image = b"\x5a" * server.NVS_SIZE

        def fake_run(cmd, timeout_s, on_line=None):
            calls.append("read-flash" if "read-flash" in cmd else cmd[1])
            if "read-flash" in cmd:
                with open(cmd[-1], "wb") as f:
                    f.write(image)
            return 0, ""

        with mock.patch.object(server, "find_arduino_cli", lambda: "/opt/arduino-cli"), \
                mock.patch.object(server, "find_esptool", lambda: "/opt/esptool"), \
                mock.patch.object(server, "find_serial_port", lambda side="R": "/dev/cu.usbserial-a"), \
                mock.patch.object(server, "query_device_side", lambda port: "L"), \
                mock.patch.object(server, "run_cli", fake_run):
            code, out, _ = self.run_main(["L"])
        self.assertEqual(code, 0)
        self.assertEqual(calls, ["compile", "read-flash", "upload"])
        folder = os.path.join(self.tmp.name, "config_backups", "left")
        names = server.nvs_backup_names(folder)
        self.assertEqual(len(names), 1)
        with open(os.path.join(folder, names[0]), "rb") as f:
            self.assertEqual(f.read(), image)
        self.assertIn(os.path.join(folder, names[0]), out)

    def test_flash_prints_backup_path_and_restore_way_on_new_defaults(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": "nvs-000001-x.bin",
                         "message": "ok"})
        log = "boot\nNVS: Neue Default-Belegung (0x12345678). Synchronisiere NVS mit Firmware-Defaults.\n"
        code, out, _ = self.run_main(["R"], boot_log=log)
        self.assertEqual(code, 0)
        self.assertEqual(self.boot_ports, ["/dev/cu.usbserial-a"])
        backups = os.path.join(self.tmp.name, "config_backups", "right")
        self.assertIn(os.path.join(backups, "nvs-000001-x.bin"), out.split("Die vorherige Belegung")[1])
        self.assertIn("/api/nvs_restore?side=R", out)

    def test_flash_prints_no_restore_hint_when_keymap_is_kept(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": "nvs-000001-x.bin",
                         "message": "ok"})
        code, out, _ = self.run_main(["L"], boot_log="NVS: Gespeicherte Keymap geladen.\n")
        self.assertEqual(code, 0)
        self.assertIn("Keymap blieb erhalten", out)
        self.assertNotIn("nvs_restore", out)

    def test_flash_says_when_the_boot_log_has_no_marker(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": "nvs-000001-x.bin",
                         "message": "ok"})
        code, out, _ = self.run_main(["R"], boot_log="")
        self.assertEqual(code, 0)
        self.assertIn("Start-Log nicht gelesen", out)
        self.assertNotIn("nvs_restore", out)

    def test_flash_reports_nvs_write_error_from_the_boot_log(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": None, "message": "ok"})
        code, out, _ = self.run_main(["R"], boot_log="NVS: FEHLER beim Schreiben der Defaults, Wiederholung\n")
        self.assertEqual(code, 0)
        self.assertIn("NVS-Fehler", out)

    def test_flash_new_defaults_without_backup_names_the_gap(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": None, "message": "ok"})
        log = "NVS: Neue Default-Belegung (0x1).\n"
        code, out, _ = self.run_main(["L"], boot_log=log)
        self.assertEqual(code, 0)
        self.assertIn("keine NVS-Sicherung dieses Flashs", out)
        self.assertIn("/api/nvs_restore?side=L", out)

    def test_read_boot_log_returns_empty_text_for_an_unopenable_port(self):
        self.assertEqual(server.read_boot_log(os.path.join(self.tmp.name, "missing"), timeout_s=0.1), "")

    def test_read_boot_log_stops_at_the_marker_line(self):
        read_fd, write_fd = os.pipe()
        try:
            os.write(write_fd, b"boot\nNVS: Neue Default-Belegung (0x1).\n")
            started = time.monotonic()
            with mock.patch.object(server, "open_raw_port", lambda port: read_fd):
                text = server.read_boot_log("/dev/cu.usbserial-a", timeout_s=5.0,
                                            markers=(self.flash.NEW_DEFAULTS_MARKER,))
        finally:
            os.close(write_fd)
        self.assertIn(self.flash.NEW_DEFAULTS_MARKER, text)
        self.assertLess(time.monotonic() - started, 4.0)

    def test_read_boot_log_stops_at_the_kept_keymap_line(self):
        read_fd, write_fd = os.pipe()
        try:
            os.write(write_fd, b"NVS: Gespeicherte Keymap geladen.\n")
            started = time.monotonic()
            with mock.patch.object(server, "open_raw_port", lambda port: read_fd):
                text = server.read_boot_log("/dev/cu.usbserial-a", timeout_s=5.0,
                                            markers=(self.flash.NEW_DEFAULTS_MARKER, self.flash.KEPT_KEYMAP_MARKER))
        finally:
            os.close(write_fd)
        self.assertIn("Keymap geladen", text)
        self.assertLess(time.monotonic() - started, 4.0)

    def test_read_boot_log_with_reset_pulses_rts_and_flushes(self):
        read_fd, write_fd = os.pipe()
        calls = []
        try:
            with mock.patch.object(server, "open_raw_port", lambda port: read_fd), \
                    mock.patch.object(server.fcntl, "ioctl", lambda fd, req, arg: calls.append(req)), \
                    mock.patch.object(server.termios, "tcflush", lambda fd, q: calls.append("flush")), \
                    mock.patch.object(server.time, "sleep", lambda s: None):
                server.read_boot_log("/dev/cu.usbserial-a", timeout_s=0.1, reset=True)
        finally:
            os.close(write_fd)
        self.assertEqual(calls, [server.termios.TIOCMBIS, server.termios.TIOCMBIC, "flush"])

    def test_flash_refuses_rendered_ino_with_nonzero_defaults_id(self):
        self.fake_flash({"success": True, "port": "/dev/cu.usbserial-a", "nvsBackup": None, "message": "ok"})
        with mock.patch.object(self.flash, "defaults_id", lambda side: "123UL"):
            code, _, err = self.run_main(["L"])
        self.assertEqual(code, 1)
        self.assertIn("git restore firmware/dactyl_left", err)
        self.assertEqual(self.seen, [])

    def test_repository_sketches_keep_defaults_id_zero(self):
        self.assertEqual(self.flash.defaults_id("R"), "0UL")
        self.assertEqual(self.flash.defaults_id("L"), "0UL")

    def test_flash_script_in_subprocess_uses_repository_sketch_with_app_data_dir(self):
        # Eigener Prozess: kein schon importiertes server-Modul verdeckt die Pfadwahl unter DACTYL_DATA_DIR
        code = ("import sys; sys.path.insert(0, 'scripts'); import flash; s = flash.load_server(); "
                "print(s.side_paths('L')['sketch']); print(s.side_paths('R')['backups'])")
        env = {**os.environ, "DACTYL_DATA_DIR": self.tmp.name}
        out = subprocess.run([sys.executable, "-c", code], cwd=self.root, env=env, capture_output=True, text=True,
                             check=True).stdout.splitlines()
        self.assertEqual(out, [os.path.join(self.root, "firmware", "dactyl_left"),
                               os.path.join(self.tmp.name, "config_backups", "right")])

    def test_both_flashes_left_then_right_with_one_nvs_backup_each(self):
        calls = []

        def fake(side="R", on_output=None):
            calls.append(side)
            return {"success": True, "side": side, "port": f"/dev/cu.usbserial-{side}",
                    "nvsBackup": f"nvs-{side}.bin", "message": "ok"}

        server.flash_firmware = fake
        code, out, err = self.run_main(["both"], boot_log="NVS: Gespeicherte Keymap geladen.\n")
        self.assertEqual(code, 0)
        self.assertEqual(calls, ["L", "R"])
        self.assertEqual(self.boot_ports, ["/dev/cu.usbserial-L", "/dev/cu.usbserial-R"])
        self.assertIn(os.path.join(self.tmp.name, "config_backups", "left", "nvs-L.bin"), out)
        self.assertIn(os.path.join(self.tmp.name, "config_backups", "right", "nvs-R.bin"), out)
        self.assertEqual(out.count("NVS-Sicherung:"), 2)
        self.assertIn("L (dactyl_left): geflasht", out)
        self.assertIn("R (dactyl_right): geflasht", out)
        self.assertNotIn("keine NVS-Sicherung", err)
        self.assertLess(out.index("nvs-L.bin"), out.index("nvs-R.bin"))
        self.assertLess(out.index("L (dactyl_left)"), out.index("R (dactyl_right)"))

    def test_both_stops_before_the_second_half_after_a_failed_first_flash(self):
        calls = []

        def fake(side="R", on_output=None):
            calls.append(side)
            return {"success": False, "stage": "port", "error": "Keine linke Hälfte"}

        server.flash_firmware = fake
        code, out, err = self.run_main(["BOTH"])
        self.assertEqual(code, 1)
        self.assertEqual(calls, ["L"])
        self.assertEqual(self.boot_ports, [])
        self.assertIn("Keine linke Hälfte", err)
        self.assertIn("Hälfte L, Phase port", err)
        self.assertNotIn("unterschiedlicher Firmware", err)
        self.assertIn("L (dactyl_left): FEHLGESCHLAGEN", out)
        self.assertIn("R (dactyl_right): nicht gestartet", out)

    def test_both_reports_a_failed_second_flash_after_the_first_succeeded(self):
        def fake(side="R", on_output=None):
            if side == "L":
                return {"success": True, "port": "/dev/cu.usbserial-L", "nvsBackup": "nvs-L.bin", "message": "ok"}
            return {"success": False, "stage": "upload", "error": "kaputt"}

        server.flash_firmware = fake
        code, out, err = self.run_main(["both"])
        self.assertEqual(code, 1)
        self.assertIn("L (dactyl_left): geflasht", out)
        self.assertIn("R (dactyl_right): FEHLGESCHLAGEN", out)
        self.assertIn("npm run flash -- R", err)

    def test_both_prints_the_summary_when_a_flash_raises(self):
        def fake(side="R", on_output=None):
            raise OSError("Port weg")

        server.flash_firmware = fake
        code, out, err = self.run_main(["both"])
        self.assertEqual(code, 1)
        self.assertIn("OSError: Port weg", err)
        self.assertIn("L (dactyl_left): FEHLGESCHLAGEN", out)
        self.assertIn("R (dactyl_right): nicht gestartet", out)

    def test_both_flashes_nothing_when_one_sketch_is_rendered(self):
        for rendered, name in (("R", "dactyl_right"), ("L", "dactyl_left")):
            with self.subTest(rendered=rendered):
                calls = []
                server.flash_firmware = lambda side="R", on_output=None: calls.append(side)
                with mock.patch.object(self.flash, "defaults_id", lambda side: "123UL" if side == rendered else "0UL"):
                    code, _, err = self.run_main(["both"])
                self.assertEqual(code, 1)
                self.assertEqual(calls, [])
                self.assertIn(f"git restore firmware/{name}", err)

    def test_flash_failure_returns_1(self):
        self.fake_flash({"success": False, "stage": "port", "error": "Keine linke Hälfte"})
        code, _, err = self.run_main(["L"])
        self.assertEqual(code, 1)
        self.assertIn("Phase port", err)

    def test_invalid_arguments_return_2_without_flash(self):
        self.fake_flash({"success": True})
        for argv in ([], ["X"], ["L", "R"]):
            code, _, err = self.run_main(argv)
            self.assertEqual(code, 2, argv)
            self.assertIn("npm run flash -- L|R", err)
        self.assertEqual(self.seen, [])


class TestServerHttp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.old_cfg = (server.CONFIG_FILE, server.LEFT_CONFIG_FILE, server.PROFILES_FILE, server.LEFT_PROFILES_FILE)
        server.CONFIG_FILE = os.path.join(cls.tmp.name, "current_config.json")
        server.LEFT_CONFIG_FILE = os.path.join(cls.tmp.name, "current_config_left.json")
        server.PROFILES_FILE = os.path.join(cls.tmp.name, "layout_profiles.json")
        server.LEFT_PROFILES_FILE = os.path.join(cls.tmp.name, "layout_profiles_left.json")
        cls.httpd = socketserver.TCPServer(("127.0.0.1", 0), server.ConfiguratorHandler)
        cls.port = cls.httpd.server_address[1]
        cls.thread = threading.Thread(target=cls.httpd.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.httpd.shutdown()
        cls.httpd.server_close()
        server.CONFIG_FILE, server.LEFT_CONFIG_FILE, server.PROFILES_FILE, server.LEFT_PROFILES_FILE = cls.old_cfg
        cls.tmp.cleanup()

    def request(self, method, path, body=None, headers=None):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        hdrs = {"Host": "localhost:8088"}
        hdrs.update(headers or {})
        conn.request(method, path, body=body, headers=hdrs)
        resp = conn.getresponse()
        data = resp.read()
        self.last_headers = {k.lower(): v for k, v in resp.getheaders()}
        conn.close()
        return resp.status, data

    def assert_security_headers(self, label):
        h = self.last_headers
        self.assertEqual(h.get("x-content-type-options"), "nosniff", label)
        self.assertEqual(h.get("referrer-policy"), "no-referrer", label)
        csp = h.get("content-security-policy", "")
        self.assertIn("default-src 'self'", csp, label)
        self.assertIn("script-src 'self'", csp, label)
        self.assertNotRegex(csp, r"script-src[^;]*'unsafe-(inline|eval)'", label)
        self.assertIn("object-src 'none'", csp, label)
        self.assertIn("frame-ancestors 'none'", csp, label)
        self.assertEqual(h.get("content-security-policy"), server.CONTENT_SECURITY_POLICY, label)

    def test_security_headers_on_html_js_css_and_json(self):
        for path in ("/index.html", "/app.js", "/js/side-profiles.js", "/style.css", "/api/status", "/api/config?side=R"):
            with self.subTest(path=path):
                self.assertEqual(self.request("GET", path)[0], 200)
                self.assert_security_headers(path)

    def test_security_headers_on_errors_and_head(self):
        self.assertEqual(self.request("GET", "/server.py")[0], 404)
        self.assert_security_headers("404")
        self.assertEqual(self.request("GET", "/api/config", headers={"Host": "evil.example:8088"})[0], 403)
        self.assert_security_headers("403")
        self.assertEqual(self.request("GET", "/api/config?side=X")[0], 400)
        self.assert_security_headers("400")
        self.assertEqual(self.request("HEAD", "/index.html")[0], 200)
        self.assert_security_headers("HEAD")

    def test_security_headers_on_post_responses(self):
        status, _ = self.request("POST", "/api/config?side=R", body=b"null",
                                 headers={"Content-Type": "application/json", "Content-Length": "4"})
        self.assertEqual(status, 400)
        self.assert_security_headers("POST")

    def test_get_rejects_foreign_host(self):
        status, _ = self.request("GET", "/api/config", headers={"Host": "evil.example:8088"})
        self.assertEqual(status, 403)

    def test_static_allowlist(self):
        self.assertEqual(self.request("GET", "/index.html")[0], 200)
        self.assertEqual(self.request("GET", "/app.js?v=30")[0], 200)
        for name in SERVER_FILES:
            self.assertEqual(self.request("GET", "/" + name)[0], 404, name)
        self.assertEqual(self.request("GET", "/.git/config")[0], 404)
        self.assertEqual(self.request("GET", "/firmware/dactyl_right/dactyl_right.ino")[0], 404)
        self.assertEqual(self.request("GET", "/js/side-profiles.js?v=1")[0], 200)
        self.assertEqual(self.request("GET", "/js/side-state.js")[0], 200)
        self.assertEqual(self.request("GET", "/js/side-routing.js")[0], 200)
        self.assertEqual(self.request("GET", "/js/")[0], 404)
        # index.html lädt app.js als Modul; jede Datei, die app.js über import erreicht, muss ausgeliefert werden
        base = os.path.dirname(server.__file__)
        with open(os.path.join(base, "index.html"), encoding="utf-8") as f:
            scripts = re.findall(r'<script type="module" src="([^"]+)"', f.read())
        self.assertEqual(scripts, ["app.js"])
        seen, queue = set(), ["app.js"]
        while queue:
            rel = queue.pop()
            if rel in seen:
                continue
            seen.add(rel)
            with open(os.path.join(base, rel), encoding="utf-8") as f:
                text = f.read()
            for target in re.findall(r'^(?:import|export)\b[^;]*?\bfrom "(\.[^"]+)"|^import "(\.[^"]+)"', text, re.M):
                spec = target[0] or target[1]
                queue.append(os.path.normpath(os.path.join(os.path.dirname(rel), spec)))
        self.assertGreater(len(seen), 20)
        for rel in sorted(seen):
            self.assertEqual(self.request("GET", "/" + rel)[0], 200, rel)
        for src in scripts:
            self.assertEqual(self.request("GET", "/" + src)[0], 200, src)
        self.assertEqual(self.request("GET", "/js/../server.py")[0], 404)

    def test_config_per_side_roundtrip_and_invalid_side(self):
        origin = {"Origin": "http://localhost:8088"}
        left = {"layers": [[[{"tap": "KEY_Q"}]]]}
        right = {"layers": [[[{"tap": "KEY_P"}]]]}
        self.assertEqual(self.request("POST", "/api/config?side=L", body=json.dumps(left), headers=origin)[0], 200)
        self.assertEqual(self.request("POST", "/api/config?side=R", body=json.dumps(right), headers=origin)[0], 200)
        self.assertEqual(json.loads(self.request("GET", "/api/config?side=L")[1]), dict(left, source="user", schemaVersion=server.CONFIG_SCHEMA_VERSION))
        self.assertEqual(json.loads(self.request("GET", "/api/config?side=R")[1]), dict(right, source="user", schemaVersion=server.CONFIG_SCHEMA_VERSION))
        self.assertEqual(json.loads(self.request("GET", "/api/config")[1]), dict(right, source="user", schemaVersion=server.CONFIG_SCHEMA_VERSION))  # ohne side = rechts
        for method, path in (("GET", "/api/config?side=X"), ("POST", "/api/config?side=X"), ("POST", "/api/save_and_flash?side=X")):
            status, data = self.request(method, path, body=json.dumps(left) if method == "POST" else None, headers=origin)
            self.assertEqual(status, 400, path)
            self.assertFalse(json.loads(data)["success"])
        bad_left = {"layers": [[[], [], [], [], [], [{"tap": "KEY_A"}]]]}  # R5C0 existiert links nicht
        self.assertEqual(self.request("POST", "/api/config?side=L", body=json.dumps(bad_left), headers=origin)[0], 400)

    def test_post_rejects_foreign_origin_and_missing_host(self):
        body = json.dumps({"layers": [[]]})
        status, _ = self.request("POST", "/api/config", body=body, headers={"Origin": "http://evil.example"})
        self.assertEqual(status, 403)
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        conn.putrequest("POST", "/api/config", skip_host=True)
        conn.putheader("Content-Length", str(len(body)))
        conn.endheaders(body.encode())
        self.assertEqual(conn.getresponse().status, 403)
        conn.close()

    def test_post_content_length_validation(self):
        status, _ = self.request("POST", "/api/config", body="{}", headers={"Content-Length": "abc"})
        self.assertEqual(status, 400)
        status, _ = self.request("POST", "/api/config", body="{}", headers={"Content-Length": str(server.MAX_BODY_BYTES + 1)})
        self.assertEqual(status, 413)

    def test_save_and_flash_stream_sends_ndjson_lines_and_result(self):
        old = (server.save_config_and_firmware, server.flash_firmware)
        seen = {}

        def fake_flash(side, on_output=None):
            seen["side"] = side
            on_output("compile", "Sketch uses 1 bytes")
            on_output("upload", "Writing at 0x00010000 (50 %)")
            return {"success": True, "port": "/dev/cu.usbserial-a", "side": side}

        server.save_config_and_firmware = lambda cfg, side: None
        server.flash_firmware = fake_flash
        try:
            status, data = self.request("POST", "/api/save_and_flash?side=L&stream=1", body=json.dumps({"layers": [[]]}),
                                        headers={"Origin": "http://localhost:8088"})
        finally:
            server.save_config_and_firmware, server.flash_firmware = old
        self.assertEqual(status, 200)
        self.assert_security_headers("NDJSON flash")
        events = [json.loads(line) for line in data.decode("utf-8").splitlines()]
        self.assertEqual(seen["side"], "L")
        self.assertEqual(events[0], {"type": "log", "stage": "compile", "line": "Sketch uses 1 bytes"})
        self.assertEqual(events[1]["stage"], "upload")
        self.assertEqual(events[-1], {"type": "result", "success": True, "port": "/dev/cu.usbserial-a", "side": "L"})

    def test_save_and_flash_stream_reports_an_exception_as_result(self):
        old = (server.save_config_and_firmware, server.flash_firmware)

        def broken_flash(side, on_output=None):
            on_output("compile", "erste Zeile")
            raise PermissionError("arduino-cli nicht ausführbar")

        server.save_config_and_firmware = lambda cfg, side: None
        server.flash_firmware = broken_flash
        try:
            status, data = self.request("POST", "/api/save_and_flash?stream=1", body=json.dumps({"layers": [[]]}),
                                        headers={"Origin": "http://localhost:8088"})
        finally:
            server.save_config_and_firmware, server.flash_firmware = old
        events = [json.loads(line) for line in data.decode("utf-8").splitlines()]
        self.assertEqual(events[0]["line"], "erste Zeile")
        self.assertEqual(events[-1]["type"], "result")
        self.assertFalse(events[-1]["success"])
        self.assertIn("arduino-cli nicht ausführbar", events[-1]["error"])

    def test_save_and_flash_stream_continues_after_the_client_disconnects(self):
        # Ein geschlossenes App-Fenster darf den Upload nicht abbrechen: ein halber Flash wäre schlimmer
        writes = []

        class BrokenPipeFile:
            def write(self, data):
                writes.append(data)
                if len(writes) > 1:
                    raise BrokenPipeError()

            def flush(self):
                pass

        handler = server.ConfiguratorHandler.__new__(server.ConfiguratorHandler)
        handler.wfile = BrokenPipeFile()
        handler.request_version = "HTTP/1.0"
        handler.send_response = lambda code: None
        handler.send_header = lambda *a: None
        handler.end_headers = lambda: None
        finished = []

        def fake_flash(side, on_output=None):
            for i in range(5):
                on_output("upload", f"Writing {i}")
            finished.append(side)
            return {"success": True, "side": side}

        old = server.flash_firmware
        server.flash_firmware = fake_flash
        try:
            handler.stream_flash("R")
        finally:
            server.flash_firmware = old
        self.assertEqual(finished, ["R"])        # Flash lief bis zum Ende
        self.assertEqual(len(writes), 2)          # nach dem Fehler kein weiterer Schreibversuch
        self.assertTrue(handler.close_connection)

    def test_save_and_flash_stream_validation_error_stays_plain_json(self):
        # Eine ungültige Config scheitert vor dem Stream: normale 400-Antwort, nichts geflasht
        old = server.flash_firmware
        server.flash_firmware = lambda *a, **k: self.fail("darf nicht flashen")
        try:
            status, data = self.request("POST", "/api/save_and_flash?stream=1", body=json.dumps({"layers": []}),
                                        headers={"Origin": "http://localhost:8088"})
        finally:
            server.flash_firmware = old
        self.assertEqual(status, 400)
        self.assertFalse(json.loads(data)["success"])

    def test_post_json_null_returns_400(self):
        for path in ("/api/config", "/api/save_and_flash"):
            status, data = self.request("POST", path, body="null", headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 400, path)
            self.assertFalse(json.loads(data)["success"])

    def test_post_config_roundtrip_and_invalid(self):
        status, _ = self.request("POST", "/api/config", body=json.dumps({"layers": []}),
                                 headers={"Origin": "http://localhost:8088"})
        self.assertEqual(status, 400)
        cfg = {"layers": [[[{"tap": "KEY_A"}]]], "settings": {"debounceMs": 7}}
        status, _ = self.request("POST", "/api/config", body=json.dumps(cfg), headers={"Origin": "http://localhost:8088"})
        self.assertEqual(status, 200)
        status, data = self.request("GET", "/api/config")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(data), dict(cfg, source="user", schemaVersion=server.CONFIG_SCHEMA_VERSION))

    def test_post_config_does_not_persist_source_metadata(self):
        cfg = {"layers": [[[{"tap": "KEY_B"}]]], "source": "default"}
        status, _ = self.request("POST", "/api/config", body=json.dumps(cfg), headers={"Origin": "http://localhost:8088"})
        self.assertEqual(status, 200)
        with open(server.CONFIG_FILE, encoding="utf-8") as f:
            self.assertNotIn("source", json.load(f))
        self.assertEqual(json.loads(self.request("GET", "/api/config")[1])["source"], "user")

    def test_config_with_newer_schema_version_gives_http_400(self):
        origin = {"Origin": "http://localhost:8088"}
        newer = {"layers": [[[{"tap": "KEY_A"}]]], "schemaVersion": server.CONFIG_SCHEMA_VERSION + 1}
        # POST: abgelehnt, nichts geschrieben
        before = os.path.exists(server.CONFIG_FILE)
        status, body = self.request("POST", "/api/config", body=json.dumps(newer), headers=origin)
        self.assertEqual(status, 400)
        self.assertIn("Schema-Version", json.loads(body)["error"])
        self.assertEqual(os.path.exists(server.CONFIG_FILE), before)
        for path in ("/api/save_and_flash", "/api/compile_ota", "/api/backups"):
            self.assertEqual(self.request("POST", path + "?side=R", body=json.dumps(newer), headers=origin)[0], 400, path)
        # GET: eine Datei mit neuerer Version wird nicht durch die Vorlage ersetzt
        with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
            json.dump(newer, f)
        status, body = self.request("GET", "/api/config?side=R")
        self.assertEqual(status, 400)
        self.assertIn("Schema-Version", json.loads(body)["error"])
        # Datei ohne Version: GET migriert und trägt die aktuelle Version ein
        with open(server.CONFIG_FILE, "w", encoding="utf-8") as f:
            json.dump({"layers": [[[{"tap": "KEY_A"}]]]}, f)
        status, body = self.request("GET", "/api/config?side=R")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(body)["schemaVersion"], server.CONFIG_SCHEMA_VERSION)
        os.remove(server.CONFIG_FILE)

    def test_layout_profiles_per_side_roundtrip(self):
        origin = {"Origin": "http://localhost:8088"}
        old = (server.PROFILES_FILE, server.LEFT_PROFILES_FILE)
        server.PROFILES_FILE = os.path.join(self.tmp.name, "roundtrip_profiles.json")
        server.LEFT_PROFILES_FILE = os.path.join(self.tmp.name, "roundtrip_profiles_left.json")
        try:
            # Ohne Datei: leere Liste mit Revision 0
            self.assertEqual(json.loads(self.request("GET", "/api/profiles?side=R")[1]),
                             {"profiles": [], "revision": 0, "skipped": []})
            right = {"revision": 0, "profiles": [{"name": "Gaming", "savedAt": "2026-10-27T10:00:00Z",
                                                  "config": {"layers": [[[{"tap": "KEY_P"}]]], "source": "user"}}]}
            left = {"revision": 0, "profiles": [{"name": "Code", "savedAt": "", "config": {"layers": [[[{"tap": "KEY_Q"}]]]}}]}
            status, body = self.request("POST", "/api/profiles?side=R", body=json.dumps(right), headers=origin)
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(body)["revision"], 1)
            self.assertEqual(self.request("POST", "/api/profiles?side=L", body=json.dumps(left), headers=origin)[0], 200)
            got = json.loads(self.request("GET", "/api/profiles?side=R")[1])
            # "source" ist Server-Metadatum und wird nicht im Profil gespeichert
            self.assertEqual(got["profiles"][0]["config"], {"layers": [[[{"tap": "KEY_P"}]]], "schemaVersion": server.CONFIG_SCHEMA_VERSION})
            self.assertEqual(got["revision"], 1)
            self.assertEqual(json.loads(self.request("GET", "/api/profiles?side=L")[1])["profiles"],
                             [{**left["profiles"][0], "config": {**left["profiles"][0]["config"], "schemaVersion": server.CONFIG_SCHEMA_VERSION}}])
            # Zweites Fenster mit veraltetem Stand (Revision 0): HTTP 409, die gespeicherte Liste bleibt
            stale = {"revision": 0, "profiles": []}
            self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps(stale), headers=origin)[0], 409)
            self.assertEqual(len(json.loads(self.request("GET", "/api/profiles?side=R")[1])["profiles"]), 1)
            # Ohne Revision: HTTP 400
            self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps({"profiles": []}), headers=origin)[0], 400)
            self.assertEqual(self.request("GET", "/api/profiles?side=X")[0], 400)
            self.assertEqual(self.request("POST", "/api/profiles?side=X", body=json.dumps(left), headers=origin)[0], 400)
        finally:
            server.PROFILES_FILE, server.LEFT_PROFILES_FILE = old

    def test_layout_profiles_validation(self):
        origin = {"Origin": "http://localhost:8088"}
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        bad_bodies = [
            {"revision": 0, "profiles": "x"},
            {"revision": 0, "profiles": [{"name": "", "config": cfg}]},
            {"revision": 0, "profiles": [{"name": 'A"B', "config": cfg}]},
            {"revision": 0, "profiles": [{"name": "A", "config": cfg}, {"name": "a", "config": cfg}]},
            {"revision": 0, "profiles": [{"name": "A", "config": {"layers": []}}]},
            {"revision": 0, "profiles": [{"name": "A", "savedAt": 5, "config": cfg}]},
            {"revision": 0, "profiles": [{"name": f"P{i}", "config": cfg} for i in range(server.MAX_PROFILES + 1)]},
            {"revision": "0", "profiles": []},
            {"revision": True, "profiles": []},
        ]
        for body in bad_bodies:
            with self.subTest(body=str(body)[:60]):
                self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps(body), headers=origin)[0], 400)
        # Links gelten die Regeln der fehlenden Tasten (R5C0 trägt keine Aktion)
        bad_left = {"revision": 0, "profiles": [{"name": "A", "config": {"layers": [[[], [], [], [], [], [{"tap": "KEY_A"}]]]}}]}
        self.assertEqual(self.request("POST", "/api/profiles?side=L", body=json.dumps(bad_left), headers=origin)[0], 400)
        self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps(bad_left), headers=origin)[0], 200)

    def test_layout_profiles_names_normalized_like_app(self):
        origin = {"Origin": "http://localhost:8088"}
        old = server.PROFILES_FILE
        server.PROFILES_FILE = os.path.join(self.tmp.name, "names_profiles.json")
        cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
        try:
            # casefold: "Straße" und "STRASSE" sind derselbe Name (die App vergleicht ebenso)
            dup = {"revision": 0, "profiles": [{"name": "Straße", "config": cfg}, {"name": "STRASSE", "config": cfg}]}
            self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps(dup), headers=origin)[0], 400)
            # Ein Leerzeichen am Ende ist nach sanitize_name nicht unverändert: abgelehnt
            trailing = {"revision": 0, "profiles": [{"name": "Gaming ", "config": cfg}]}
            self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps(trailing), headers=origin)[0], 400)
            # 31 Zeichen nach dem Kürzen ohne Leerzeichen am Ende: gültig
            ok = {"revision": 0, "profiles": [{"name": "a" * 30 + "b", "config": cfg}]}
            self.assertEqual(self.request("POST", "/api/profiles?side=R", body=json.dumps(ok), headers=origin)[0], 200)
        finally:
            server.PROFILES_FILE = old

    def test_layout_profiles_skip_invalid_entries_on_load(self):
        old = server.PROFILES_FILE
        server.PROFILES_FILE = os.path.join(self.tmp.name, "partly_invalid_profiles.json")
        try:
            with open(server.PROFILES_FILE, "w", encoding="utf-8") as f:
                json.dump({"revision": 4, "profiles": [
                    {"name": "Gut", "savedAt": "", "config": {"layers": [[[{"tap": "KEY_A"}]]]}},
                    {"name": "Kaputt", "savedAt": "", "config": {"layers": []}},
                ]}, f)
            status, data = self.request("GET", "/api/profiles?side=R")
            self.assertEqual(status, 200)
            data = json.loads(data)
            self.assertEqual([p["name"] for p in data["profiles"]], ["Gut"])
            self.assertEqual(data["revision"], 4)
            self.assertEqual(len(data["skipped"]), 1)
            self.assertIn("Kaputt", data["skipped"][0])
            # Speichern mit der gelesenen Revision repariert die Datei und behält die alte als Backup
            body = json.dumps({"revision": 4, "profiles": data["profiles"]})
            status, _ = self.request("POST", "/api/profiles?side=R", body=body, headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(self.request("GET", "/api/profiles?side=R")[1])["skipped"], [])
            folder, base = os.path.split(server.PROFILES_FILE)
            backups = [n for n in os.listdir(folder) if n.startswith(base + ".") and n.endswith(".bak")]
            self.assertEqual(len(backups), 1)
            with open(os.path.join(folder, backups[0]), encoding="utf-8") as f:
                self.assertIn("Kaputt", f.read())
            # Ohne übersprungene Profile entsteht kein weiteres Backup
            body = json.dumps({"revision": 5, "profiles": data["profiles"]})
            self.request("POST", "/api/profiles?side=R", body=body, headers={"Origin": "http://localhost:8088"})
            self.assertEqual(len([n for n in os.listdir(folder) if n.startswith(base + ".") and n.endswith(".bak")]), 1)
            # Doppelte Namen, zu viele Profile und eine ungültige Revision in der Datei
            cfg = {"layers": [[[{"tap": "KEY_A"}]]]}
            with open(server.PROFILES_FILE, "w", encoding="utf-8") as f:
                json.dump({"revision": "x", "profiles": [{"name": "A", "config": cfg}, {"name": "a", "config": cfg}] +
                           [{"name": f"P{i}", "config": cfg} for i in range(server.MAX_PROFILES)]}, f)
            data = json.loads(self.request("GET", "/api/profiles?side=R")[1])
            self.assertEqual(len(data["profiles"]), server.MAX_PROFILES)
            self.assertEqual(data["revision"], 0)
            self.assertTrue(any("doppelt" in s for s in data["skipped"]))
            self.assertTrue(any("maximal" in s for s in data["skipped"]))
        finally:
            server.PROFILES_FILE = old

    def test_layout_profiles_corrupt_file_is_not_replaced(self):
        old = server.PROFILES_FILE
        server.PROFILES_FILE = os.path.join(self.tmp.name, "corrupt_profiles.json")
        try:
            with open(server.PROFILES_FILE, "w", encoding="utf-8") as f:
                f.write("{kaputt")
            status, data = self.request("GET", "/api/profiles?side=R")
            self.assertEqual(status, 500)
            self.assertFalse(json.loads(data)["success"])
        finally:
            server.PROFILES_FILE = old

    def with_backup_dirs(self):
        """Eigene Backup-Ordner je Test; gibt eine Funktion zum Zurücksetzen zurück."""
        old = (server.BACKUP_DIR, server.LEFT_BACKUP_DIR)
        folder = tempfile.mkdtemp(dir=self.tmp.name)
        server.BACKUP_DIR = os.path.join(folder, "right")
        server.LEFT_BACKUP_DIR = os.path.join(folder, "left")

        def restore():
            server.BACKUP_DIR, server.LEFT_BACKUP_DIR = old
        return restore

    def test_backup_skips_same_config_and_limits_sync_rate(self):
        restore = self.with_backup_dirs()
        try:
            a = {"layers": [[[{"tap": "KEY_A"}]]], "source": "user"}
            b = {"layers": [[[{"tap": "KEY_B"}]]]}
            c = {"layers": [[[{"tap": "KEY_C"}]]]}
            t = 1_800_000_000.0
            first = server.create_backup(a, "R", "sync", now=t)
            self.assertIsNotNone(first)
            # Gleicher Inhalt: kein neues Backup, auch nach dem Intervall und beim Flash
            self.assertIsNone(server.create_backup(a, "R", "flash", now=t + 5000))
            # Anderer Inhalt innerhalb von 10 Minuten: ein Sync legt keins an, ein Flash schon
            self.assertIsNone(server.create_backup(b, "R", "sync", now=t + server.BACKUP_MIN_INTERVAL_S - 1))
            self.assertIsNotNone(server.create_backup(b, "R", "flash", now=t + 10))
            self.assertIsNotNone(server.create_backup(c, "R", "sync", now=t + 10 + server.BACKUP_MIN_INTERVAL_S))
            data = server.load_backups("R")
            self.assertEqual([x["config"]["layers"][0][0][0]["tap"] for x in data["backups"]], ["KEY_C", "KEY_B", "KEY_A"])
            self.assertEqual([x["reason"] for x in data["backups"]], ["sync", "flash", "sync"])
            # "source" ist Server-Metadatum und landet nicht im Backup
            self.assertNotIn("source", data["backups"][-1]["config"])
            self.assertEqual(data["skipped"], 0)
            # Die linke Hälfte hat eigene Backups
            self.assertEqual(server.load_backups("L"), {"backups": [], "skipped": 0})
            # Eine zurückgestellte Uhr sperrt keine Backups, und das neue Backup bleibt das neueste
            self.assertIsNotNone(server.create_backup(a, "R", "sync", now=t))
            self.assertEqual(server.load_backups("R")["backups"][0]["config"], {"layers": [[[{"tap": "KEY_A"}]]], "schemaVersion": server.CONFIG_SCHEMA_VERSION})
            with self.assertRaises(ValueError):
                server.create_backup({"layers": []}, "R", "sync", now=t)
            with self.assertRaises(ValueError):
                server.create_backup(a, "R", "export", now=t)
        finally:
            restore()

    def test_backup_keeps_only_the_newest(self):
        restore = self.with_backup_dirs()
        try:
            t = 1_800_000_000.0
            for i in range(server.MAX_BACKUPS + 3):
                # Gleiche Millisekunde für die letzten: die Nummer im Namen trennt sie und hält die Reihenfolge
                now = t + i if i < server.MAX_BACKUPS else t + server.MAX_BACKUPS
                cfg = {"layers": [[[{"tap": "KEY_A"}]]], "layerNames": [f"v{i}"]}
                self.assertIsNotNone(server.create_backup(cfg, "R", "flash", now=now))
            names = server.backup_file_names(server.BACKUP_DIR)
            self.assertEqual(len(names), server.MAX_BACKUPS)
            got = [b["config"]["layerNames"][0] for b in server.load_backups("R")["backups"]]
            self.assertEqual(got[0], f"v{server.MAX_BACKUPS + 2}")
            self.assertEqual(got[-1], "v3")
            # Fremde Dateien im Ordner bleiben unberührt und erscheinen nicht in der Liste
            self.assertTrue(os.path.exists(os.path.join(server.BACKUP_DIR, ".lock")))
        finally:
            restore()

    def make_backups(self, count, side="R", start=0, t=1_800_000_000.0):
        names = []
        for i in range(start, start + count):
            cfg = {"layers": [[[{"tap": "KEY_A"}]]], "layerNames": [f"v{i}"]}
            names.append(server.create_backup(cfg, side, "flash", now=t + i)[:-len(".json")])
        return names

    def test_pinned_backup_survives_the_rotation(self):
        restore = self.with_backup_dirs()
        try:
            names = self.make_backups(1)
            pinned = names[0]
            server.set_backup_pin("R", pinned, True)
            self.make_backups(24, start=1)
            backups = server.load_backups("R")["backups"]
            unpinned = [b for b in backups if not b["pinned"]]
            self.assertEqual(len(unpinned), server.MAX_BACKUPS)
            self.assertEqual([b["id"] for b in backups if b["pinned"]], [pinned])
            self.assertEqual(len(backups), server.MAX_BACKUPS + 1)
            # Ein gelöstes Backup fällt mit der nächsten Rotation weg
            server.set_backup_pin("R", pinned, False)
            self.make_backups(1, start=25)
            ids = [b["id"] for b in server.load_backups("R")["backups"]]
            self.assertNotIn(pinned, ids)
            self.assertEqual(len(ids), server.MAX_BACKUPS)
        finally:
            restore()

    def test_pin_limit_unknown_id_and_sides(self):
        restore = self.with_backup_dirs()
        try:
            names = self.make_backups(server.MAX_PINNED_BACKUPS + 1)
            for name in names[:server.MAX_PINNED_BACKUPS]:
                server.set_backup_pin("R", name, True)
            # Erneutes Anheften zählt nicht doppelt
            server.set_backup_pin("R", names[0], True)
            with self.assertRaises(ValueError):
                server.set_backup_pin("R", names[-1], True)
            with self.assertRaises(server.BackupNotFound):
                server.set_backup_pin("R", "backup-999999-20270101-000000-000", True)
            with self.assertRaises(server.BackupNotFound):
                server.set_backup_pin("R", "../pins", True)
            # Die andere Hälfte hat eigene Backups und eigene Pins
            with self.assertRaises(server.BackupNotFound):
                server.set_backup_pin("L", names[0], True)
        finally:
            restore()

    def test_corrupt_pin_file_stops_the_rotation_and_can_be_rebuilt(self):
        restore = self.with_backup_dirs()
        try:
            names = self.make_backups(1)
            server.set_backup_pin("R", names[0], True)
            with open(os.path.join(server.BACKUP_DIR, server.BACKUP_PINS_FILE), "w", encoding="utf-8") as f:
                f.write("{kaputt")
            loaded = server.load_backups("R")
            self.assertFalse(loaded["backups"][0]["pinned"])
            self.assertTrue(loaded["pinsUnreadable"])
            # Mit unlesbarer pins.json löscht die Rotation nichts: das angeheftete Backup bleibt erhalten
            self.make_backups(server.MAX_BACKUPS + 4, start=1)
            self.assertIn(names[0], [b["id"] for b in server.load_backups("R")["backups"]])
            self.assertEqual(len(server.backup_file_names(server.BACKUP_DIR)), server.MAX_BACKUPS + 5)
            # Neues Anheften baut die Datei neu auf; danach rotiert es wieder
            server.set_backup_pin("R", names[0], True)
            self.assertEqual(server.read_backup_pins(server.BACKUP_DIR), {names[0]})
            self.assertNotIn("pinsUnreadable", server.load_backups("R"))
            self.make_backups(1, start=100)
            self.assertEqual(len(server.backup_file_names(server.BACKUP_DIR)), server.MAX_BACKUPS + 1)
            self.assertIn(names[0], [b["id"] for b in server.load_backups("R")["backups"] if b["pinned"]])
        finally:
            restore()

    def test_failed_pin_cleanup_does_not_fail_the_backup(self):
        restore = self.with_backup_dirs()
        try:
            names = self.make_backups(1)
            server.set_backup_pin("R", names[0], True)
            os.remove(os.path.join(server.BACKUP_DIR, names[0] + ".json"))
            with mock.patch.object(server, "write_backup_pins", side_effect=OSError("Platte voll")):
                created = server.create_backup({"layers": [[[{"tap": "KEY_B"}]]]}, "R", "flash", now=1_800_000_100.0)
            self.assertIsNotNone(created)
            self.assertEqual(len(server.backup_file_names(server.BACKUP_DIR)), 1)
        finally:
            restore()

    def test_unknown_pin_id_message_is_bounded(self):
        restore = self.with_backup_dirs()
        try:
            with self.assertRaises(server.BackupNotFound) as ctx:
                server.set_backup_pin("R", "x" * 5000, True)
            self.assertLess(len(str(ctx.exception)), 200)
        finally:
            restore()

    def test_rotation_drops_pins_of_deleted_files(self):
        restore = self.with_backup_dirs()
        try:
            names = self.make_backups(2)
            server.set_backup_pin("R", names[0], True)
            server.set_backup_pin("R", names[1], True)
            os.remove(os.path.join(server.BACKUP_DIR, names[0] + ".json"))
            self.make_backups(1, start=2)
            self.assertEqual(server.read_backup_pins(server.BACKUP_DIR), {names[1]})
        finally:
            restore()

    def test_backup_order_survives_a_clock_set_back(self):
        restore = self.with_backup_dirs()
        try:
            t = 1_800_000_000.0
            for i in range(server.MAX_BACKUPS):
                server.create_backup({"layers": [[[{"tap": "KEY_A"}]]], "layerNames": [f"v{i}"]}, "R", "flash", now=t + i)
            # Uhr um einen Tag zurück: das neue Backup bleibt erhalten, das älteste fällt weg
            server.create_backup({"layers": [[[{"tap": "KEY_A"}]]], "layerNames": ["neu"]}, "R", "flash", now=t - 86400)
            got = [b["config"]["layerNames"][0] for b in server.load_backups("R")["backups"]]
            self.assertEqual(len(got), server.MAX_BACKUPS)
            self.assertEqual(got[0], "neu")
            self.assertNotIn("v0", got)
            self.assertIn("v1", got)
        finally:
            restore()

    def test_backup_list_skips_invalid_files(self):
        restore = self.with_backup_dirs()
        try:
            os.makedirs(server.LEFT_BACKUP_DIR)
            with open(os.path.join(server.LEFT_BACKUP_DIR, "backup-000001-20270101-000000-000.json"), "w", encoding="utf-8") as f:
                f.write("{kaputt")
            # R5C0 existiert links nicht: ungültiges Backup
            bad = {"created": 1, "savedAt": "", "reason": "sync", "config": {"layers": [[[], [], [], [], [], [{"tap": "KEY_A"}]]]}}
            with open(os.path.join(server.LEFT_BACKUP_DIR, "backup-000002-20270101-000001-000.json"), "w", encoding="utf-8") as f:
                json.dump(bad, f)
            self.assertIsNotNone(server.create_backup({"layers": [[[{"tap": "KEY_Q"}]]]}, "L", "sync", now=1_800_000_000.0))
            data = json.loads(self.request("GET", "/api/backups?side=L")[1])
            self.assertEqual(len(data["backups"]), 1)
            self.assertEqual(data["skipped"], 2)
            self.assertEqual(data["backups"][0]["config"], {"layers": [[[{"tap": "KEY_Q"}]]], "schemaVersion": server.CONFIG_SCHEMA_VERSION})
        finally:
            restore()

    def test_backups_http_roundtrip(self):
        restore = self.with_backup_dirs()
        origin = {"Origin": "http://localhost:8088"}
        try:
            self.assertEqual(json.loads(self.request("GET", "/api/backups?side=R")[1]), {"backups": [], "skipped": 0})
            cfg = {"layers": [[[{"tap": "KEY_P"}]]]}
            status, body = self.request("POST", "/api/backups?side=R", body=json.dumps(cfg), headers=origin)
            self.assertEqual((status, json.loads(body)), (200, {"success": True, "created": True}))
            # Zweiter Sync direkt danach: kein neues Backup
            status, body = self.request("POST", "/api/backups?side=R", body=json.dumps({"layers": [[[{"tap": "KEY_O"}]]]}), headers=origin)
            self.assertEqual((status, json.loads(body)), (200, {"success": True, "created": False}))
            backups = json.loads(self.request("GET", "/api/backups?side=R")[1])["backups"]
            self.assertEqual(len(backups), 1)
            self.assertEqual(backups[0]["config"], dict(cfg, schemaVersion=server.CONFIG_SCHEMA_VERSION))
            self.assertEqual(backups[0]["reason"], "sync")
            self.assertTrue(backups[0]["id"].startswith("backup-"))
            self.assertEqual(self.request("POST", "/api/backups?side=R", body=json.dumps({"layers": []}), headers=origin)[0], 400)
            self.assertEqual(self.request("POST", "/api/backups?side=X", body=json.dumps(cfg), headers=origin)[0], 400)
            self.assertEqual(self.request("GET", "/api/backups?side=X")[0], 400)
            self.assertEqual(self.request("POST", "/api/backups?side=R", body=json.dumps(cfg),
                                          headers={"Origin": "http://evil.example"})[0], 403)
        finally:
            restore()

    def test_nvs_backups_and_restore_http(self):
        restore = self.with_backup_dirs()
        origin = {"Origin": "http://localhost:8088"}
        old = server.restore_nvs
        seen = []

        def fake_restore(side, backup_id, on_output=None):
            server.nvs_backup_path(side, backup_id)
            seen.append((side, backup_id))
            return {"success": True, "port": "/dev/cu.usbserial-a", "side": side, "id": backup_id}
        server.restore_nvs = fake_restore
        try:
            self.assertEqual(json.loads(self.request("GET", "/api/nvs_backups?side=L")[1]), {"backups": []})
            name = server.save_nvs_image(b"\x00" * server.NVS_SIZE, "L")[:-4]
            backups = json.loads(self.request("GET", "/api/nvs_backups?side=L")[1])["backups"]
            self.assertEqual([b["id"] for b in backups], [name])
            self.assertEqual(json.loads(self.request("GET", "/api/nvs_backups?side=R")[1]), {"backups": []})
            self.assertEqual(self.request("GET", "/api/nvs_backups?side=X")[0], 400)
            status, body = self.request("POST", "/api/nvs_restore?side=L", body=json.dumps({"id": name}), headers=origin)
            self.assertEqual(status, 200)
            self.assertTrue(json.loads(body)["success"])
            self.assertEqual(seen, [("L", name)])
            # Falsche Hälfte, fremder Pfad, kein Objekt: HTTP 400, nichts geschrieben
            for side, body in (("R", {"id": name}), ("L", {"id": "../" + name}), ("L", [name])):
                self.assertEqual(self.request("POST", f"/api/nvs_restore?side={side}", body=json.dumps(body),
                                              headers=origin)[0], 400)
            self.assertEqual(self.request("POST", "/api/nvs_restore?side=X", body=json.dumps({"id": name}), headers=origin)[0], 400)
            self.assertEqual(self.request("POST", "/api/nvs_restore?side=L", body=json.dumps({"id": name}),
                                          headers={"Origin": "http://evil.example"})[0], 403)
            self.assertEqual(seen, [("L", name)])
        finally:
            server.restore_nvs = old
            restore()

    def test_nvs_restore_http_reports_missing_port_as_500(self):
        restore = self.with_backup_dirs()
        old = (server.find_esptool, server.find_serial_port, server.run_cli)
        calls = []
        server.find_esptool = lambda: "/opt/esptool"
        server.find_serial_port = lambda side="R": None
        server.run_cli = lambda cmd, timeout_s, on_line=None: calls.append(cmd) or (0, "")
        try:
            name = server.save_nvs_image(b"\x00" * server.NVS_SIZE, "R")[:-4]
            status, body = self.request("POST", "/api/nvs_restore?side=R", body=json.dumps({"id": name}),
                                        headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 500)
            self.assertEqual(json.loads(body)["stage"], "port")
            self.assertEqual(calls, [])
        finally:
            server.find_esptool, server.find_serial_port, server.run_cli = old
            restore()

    def test_save_and_flash_creates_a_backup_before_flashing(self):
        restore = self.with_backup_dirs()
        old = (server.save_config_and_firmware, server.flash_firmware)
        seen = {}

        def fake_flash(side, on_output=None):
            seen["backups"] = len(server.load_backups(side)["backups"])
            return {"success": True, "port": "/dev/cu.usbserial-a", "side": side}

        server.save_config_and_firmware = lambda cfg, side: None
        server.flash_firmware = fake_flash
        try:
            cfg = {"layers": [[[{"tap": "KEY_F"}]]]}
            status, _ = self.request("POST", "/api/save_and_flash?side=L", body=json.dumps(cfg),
                                     headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 200)
            self.assertEqual(seen["backups"], 1)
            backup = server.load_backups("L")["backups"][0]
            self.assertEqual((backup["reason"], backup["config"]), ("flash", dict(cfg, schemaVersion=server.CONFIG_SCHEMA_VERSION)))
            # Ein fehlgeschlagenes Backup hält den Flash nicht auf
            with mock.patch.object(server, "create_backup", side_effect=OSError("Platte voll")):
                status, _ = self.request("POST", "/api/save_and_flash?side=L", body=json.dumps(cfg),
                                         headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 200)
        finally:
            server.save_config_and_firmware, server.flash_firmware = old
            restore()

    def test_backups_endpoint_pins_and_unpins(self):
        restore = self.with_backup_dirs()
        hdr = {"Origin": "http://localhost:8088"}
        try:
            names = self.make_backups(server.MAX_PINNED_BACKUPS + 1)
            for name in names[:server.MAX_PINNED_BACKUPS]:
                status, _ = self.request("POST", f"/api/backups?side=R&pin={name}", headers=hdr)
                self.assertEqual(status, 200)
            status, body = self.request("GET", "/api/backups?side=R")
            self.assertEqual(sum(b["pinned"] for b in json.loads(body)["backups"]), server.MAX_PINNED_BACKUPS)
            status, _ = self.request("POST", f"/api/backups?side=R&pin={names[-1]}", headers=hdr)
            self.assertEqual(status, 400)
            status, _ = self.request("POST", "/api/backups?side=R&pin=backup-999999-20270101-000000-000", headers=hdr)
            self.assertEqual(status, 404)
            status, _ = self.request("POST", "/api/backups?side=R&unpin=backup-999999-20270101-000000-000", headers=hdr)
            self.assertEqual(status, 404)
            status, _ = self.request("POST", f"/api/backups?side=R&pin={names[0]}&unpin={names[0]}", headers=hdr)
            self.assertEqual(status, 400)
            status, _ = self.request("POST", f"/api/backups?side=R&unpin={names[0]}", headers=hdr)
            self.assertEqual(status, 200)
            status, _ = self.request("POST", f"/api/backups?side=R&pin={names[-1]}", headers=hdr)
            self.assertEqual(status, 200)
            status, _ = self.request("POST", f"/api/backups?side=X&pin={names[0]}", headers=hdr)
            self.assertEqual(status, 400)
            # Leerer Wert, fehlende Hälfte und die andere Hälfte
            status, _ = self.request("POST", "/api/backups?side=R&pin=", headers=hdr)
            self.assertEqual(status, 404)
            # Ohne side gilt die rechte Hälfte; names[1] ist dort schon angeheftet
            status, _ = self.request("POST", f"/api/backups?pin={names[1]}", headers=hdr)
            self.assertEqual(status, 200)
            status, _ = self.request("POST", f"/api/backups?side=L&pin={names[0]}", headers=hdr)
            self.assertEqual(status, 404)
            status, _ = self.request("POST", f"/api/backups?side=R&pin={names[0]}&pin={names[1]}", headers=hdr)
            self.assertEqual(status, 400)
        finally:
            restore()

    def test_compile_ota_endpoint_checks_side(self):
        status, data = self.request("POST", "/api/compile_ota?side=X", body="{}",
                                    headers={"Origin": "http://localhost:8088"})
        self.assertEqual(status, 400)
        self.assertIn("Ungültiger Parameter 'side'", json.loads(data)["error"])

    def test_compile_ota_endpoint_validation_failure(self):
        status, data = self.request("POST", "/api/compile_ota?side=R", body=json.dumps({"layers": []}),
                                    headers={"Origin": "http://localhost:8088"})
        self.assertEqual(status, 400)

    def test_compile_ota_endpoint_compiles_and_signs(self):
        old = (getattr(server, "save_config_and_firmware", None),
               getattr(server, "compile_ota_firmware", None))
        fake_bin = b"MOCK_FIRMWARE_BINARY_12345"
        def fake_compile(side, on_output=None):
            return {
                "success": True,
                "side": side,
                "size": len(fake_bin),
                "signature": "ab" * 64,
                "fw_version": 9,
                "binary_b64": base64.b64encode(fake_bin).decode("ascii"),
                "message": "OTA-Firmware erfolgreich kompiliert und signiert!"
            }
        server.save_config_and_firmware = lambda cfg, side: None
        server.compile_ota_firmware = fake_compile
        try:
            status, data = self.request("POST", "/api/compile_ota?side=R", body=json.dumps({"layers": [[]]}),
                                        headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 200)
            res = json.loads(data)
            self.assertTrue(res["success"])
            self.assertEqual(res["side"], "R")
            self.assertEqual(res["size"], len(fake_bin))
            self.assertEqual(len(res["signature"]), 128)
            self.assertEqual(base64.b64decode(res["binary_b64"]), fake_bin)
        finally:
            server.save_config_and_firmware, server.compile_ota_firmware = old

    def test_compile_ota_stream_sends_ndjson_and_result(self):
        old = (getattr(server, "save_config_and_firmware", None),
               getattr(server, "compile_ota_firmware", None))
        fake_bin = b"MOCK_FIRMWARE_BINARY_LEFT"
        def fake_compile(side, on_output=None):
            if on_output:
                on_output("compile", "Compiling left firmware...")
                on_output("sign", "Signing with Ed25519 key...")
            return {
                "success": True,
                "side": side,
                "size": len(fake_bin),
                "signature": "cd" * 64,
                "fw_version": 9,
                "binary_b64": base64.b64encode(fake_bin).decode("ascii"),
                "message": "OTA-Firmware erfolgreich kompiliert und signiert!"
            }
        server.save_config_and_firmware = lambda cfg, side: None
        server.compile_ota_firmware = fake_compile
        try:
            status, data = self.request("POST", "/api/compile_ota?side=L&stream=1", body=json.dumps({"layers": [[]]}),
                                        headers={"Origin": "http://localhost:8088"})
            self.assertEqual(status, 200)
            self.assert_security_headers("NDJSON compile_ota")
            events = [json.loads(line) for line in data.decode("utf-8").splitlines()]
            self.assertTrue(any(e.get("stage") == "compile" for e in events))
            self.assertTrue(any(e.get("stage") == "sign" for e in events))
            self.assertEqual(events[-1]["type"], "result")
            self.assertTrue(events[-1]["success"])
            self.assertEqual(events[-1]["side"], "L")
        finally:
            server.save_config_and_firmware, server.compile_ota_firmware = old


    def test_layout_profiles_are_not_versioned(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, ".gitignore"), encoding="utf-8") as f:
            ignored = [line.strip() for line in f]
        self.assertIn("layout_profiles.json", ignored)
        self.assertIn("layout_profiles_left.json", ignored)
        # Sperr- und Backup-Dateien von save_profiles_atomic
        for name in ("layout_profiles.json.lock", "layout_profiles_left.json.lock"):
            self.assertIn(name, ignored)
        self.assertIn("layout_profiles*.json.*.bak", ignored)
        # Automatische Backups vor Sync und Flash
        self.assertIn("config_backups/", ignored)

    def test_save_config_atomic_validation(self):
        # Must reject non-dict or missing layers
        with self.assertRaises(ValueError):
            server.save_config_atomic("invalid")
        with self.assertRaises(ValueError):
            server.save_config_atomic({})
        with self.assertRaises(ValueError):
            server.save_config_atomic({"layers": []})
        with self.assertRaises(ValueError):
            server.save_config_atomic({"layers": [[]] * 9})

class FirmwareSizeCheckTests(unittest.TestCase):
    SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scripts", "check-firmware-size.py")
    MAX = 1966080

    def _used_for_free(self, free):
        return self.MAX - free

    def _output(self, used):
        return (f"Sketch uses {used} bytes ({used * 100 // self.MAX}%) of program storage space. "
                f"Maximum is {self.MAX} bytes.\nGlobal variables use 51000 bytes (15%) of dynamic memory.\n")

    def _run(self, *used_values, extra=None):
        with tempfile.TemporaryDirectory() as tmp:
            args = [sys.executable, self.SCRIPT] + (extra or [])
            for i, used in enumerate(used_values):
                path = os.path.join(tmp, f"out{i}.txt")
                with open(path, "w", encoding="utf-8") as f:
                    f.write(used if isinstance(used, str) else self._output(used))
                args.append(f"half{i}={path}")
            summary = os.path.join(tmp, "summary.md")
            env = dict(os.environ, GITHUB_STEP_SUMMARY=summary)
            result = subprocess.run(args, capture_output=True, text=True, env=env)
            text = open(summary, encoding="utf-8").read() if os.path.exists(summary) else ""
            return result, text

    def test_less_than_64kb_free_fails(self):
        result, _ = self._run(self._used_for_free(65535), 1000000)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)

    def test_exactly_64kb_free_passes(self):
        result, _ = self._run(self._used_for_free(65536), 1000000)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_more_free_space_passes_and_summary_lists_both_halves(self):
        result, summary = self._run(1500000, 1600000)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("half0", summary)
        self.assertIn("half1", summary)
        self.assertIn(str(self.MAX - 1500000), summary)

    def test_missing_size_line_fails(self):
        result, _ = self._run("error: compilation failed\n", 1000000)
        self.assertEqual(result.returncode, 1)

    def test_bad_usage_returns_2(self):
        result = subprocess.run([sys.executable, self.SCRIPT], capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)

    def test_min_free_option_changes_the_limit(self):
        result, _ = self._run(self._used_for_free(100000), extra=["--min-free", "200000"])
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        result, _ = self._run(self._used_for_free(100000), extra=["--min-free", "50000"])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unreadable_file_fails(self):
        result = subprocess.run([sys.executable, self.SCRIPT, "right=/nonexistent/compile.txt"],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)

    def test_invalid_size_values_report_their_own_error(self):
        bad = "Sketch uses 3000000 bytes (150%) of program storage space. Maximum is 1966080 bytes.\n"
        result, summary = self._run(bad)
        self.assertEqual(result.returncode, 1)
        self.assertIn("ungültige Programmgröße", summary)
        self.assertNotIn("keine Programmgröße", summary)

    def test_workflow_runs_compile_job_on_every_push_and_pull_request(self):
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".github", "workflows", "tests.yml")
        with open(path, encoding="utf-8") as f:
            text = f.read()
        job = text[text.index("  firmware-compile:"):]
        header = job.split("steps:")[0]
        self.assertNotRegex(header, r"(?m)^    if:", "the job must run on every event")
        # beide Compile-Schritte nutzen bash (pipefail), damit "| tee" einen Compile-Fehler nicht verdeckt
        self.assertEqual(len(re.findall(r"(?m)^        shell: bash$", job)), 2)
        order = [job.index(m) for m in ("actions/cache@", "core install esp32:esp32@3.3.12",
                                        "firmware/dactyl_right 2>&1", "firmware/dactyl_left 2>&1",
                                        "python3 scripts/check-firmware-size.py")]
        self.assertEqual(order, sorted(order))
        self.assertRegex(job, r"actions/cache@[0-9a-f]{40}")
        self.assertIn("key: ${{ runner.os }}-arduino15-esp32-3.3.12", job)


class MypyCheckTests(unittest.TestCase):
    """Static type check of the server modules (mypy.ini, pinned in .github/workflows/tests.yml)."""

    ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    MODULES = ["dactyl_actions.py"] + sorted(f for f in os.listdir(ROOT) if re.fullmatch(r"server(_\w+)?\.py", f))

    def _mypy(self, *args):
        return subprocess.run([sys.executable, "-m", "mypy", *args], cwd=self.ROOT, capture_output=True, text=True)

    def _require_mypy(self):
        probe = subprocess.run([sys.executable, "-m", "mypy", "--version"], capture_output=True, text=True)
        if probe.returncode != 0:
            # CI installs mypy in the same job: a missing mypy there must fail, not skip
            self.assertFalse(os.environ.get("CI"), "mypy is not installed, but CI must run it")
            self.skipTest("mypy is not installed (CI runs it in the step 'Type check server modules')")
        self.assertIn("mypy 1.13.0", probe.stdout, "mypy.ini and CI pin mypy 1.13.0")

    def test_mypy_config_lists_every_server_module(self):
        with open(os.path.join(self.ROOT, "mypy.ini"), encoding="utf-8") as f:
            config = f.read()
        parser = configparser.ConfigParser()
        parser.read_string(config)
        listed = [name.strip() for name in re.split(r"[,\n]", parser["mypy"]["files"]) if name.strip()]
        self.assertEqual(sorted(listed), sorted(self.MODULES))
        for flag in ("check_untyped_defs = True", "disallow_untyped_defs = True"):
            self.assertIn(flag, config)

    def test_server_modules_pass_mypy(self):
        self._require_mypy()
        result = self._mypy()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_mypy_rejects_a_str_passed_for_an_int(self):
        self._require_mypy()
        result = self._mypy("tests/mypy_fixtures/str_for_int.py")
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertRegex(result.stdout, r"str_for_int\.py:\d+: error: Argument 2 to \"validate_int\" has incompatible type \"str\"; expected \"int\"")

    def test_mypy_rejects_a_non_callable_status_callback(self):
        self._require_mypy()
        result = self._mypy("tests/mypy_fixtures/non_callable_status.py")
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertRegex(result.stdout, r"non_callable_status\.py:\d+: error: Argument 1 to \"generate_git_hash\" has incompatible type \"int\"")

    def test_workflow_pins_mypy_and_runs_the_negative_check(self):
        with open(os.path.join(self.ROOT, ".github", "workflows", "tests.yml"), encoding="utf-8") as f:
            text = f.read()
        install = re.search(r"(?m)^      - name: Install mypy \(pinned\)\n        run: (.*)$", text)
        self.assertIsNotNone(install, "mypy install step missing in tests.yml")
        self.assertEqual(install.group(1).strip(), "pip install mypy==1.13.0")
        step = re.search(r"(?ms)^      - name: Type check server modules \(mypy\)\n        run: \|\n(.*?)(?=^      - name:|\Z)", text)
        self.assertIsNotNone(step, "mypy step missing in tests.yml")
        lines = [line.strip() for line in step.group(1).splitlines() if line.strip()]
        self.assertEqual(lines[0], "mypy")
        self.assertEqual(lines[1], 'if mypy tests/mypy_fixtures/str_for_int.py; then echo "mypy accepted a str for an int"; exit 1; fi')
        self.assertEqual(len(lines), 2)
        # mypy must be installed before the Python tests run: they fail without it when CI is set
        self.assertLess(text.index("Install mypy (pinned)"), text.index("python3 tests/test_server.py"))
        with open(os.path.join(self.ROOT, "mypy.ini"), encoding="utf-8") as f:
            self.assertNotIn("str_for_int", f.read())


class ServerPortTests(unittest.TestCase):
    """DACTYL_PORT (für tests/test_ui_smoke.py): Host- und Origin-Allowlist folgen dem Port."""

    def _probe(self, value):
        env = {k: v for k, v in os.environ.items() if k != "DACTYL_PORT"}
        if value is not None:
            env["DACTYL_PORT"] = value
        code = "import server; print(server.PORT, sorted(server.ALLOWED_HOSTS), sorted(server.ALLOWED_ORIGINS))"
        root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
        return subprocess.run([sys.executable, "-c", code], cwd=root, env=env, capture_output=True, text=True)

    def test_default_port_is_8088(self):
        for value in (None, ""):
            res = self._probe(value)
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIn("8088 ['127.0.0.1:8088', 'localhost:8088'] ['http://127.0.0.1:8088', 'http://localhost:8088']",
                          res.stdout)

    def test_custom_port_changes_host_and_origin_allowlist(self):
        res = self._probe("45678")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("45678 ['127.0.0.1:45678', 'localhost:45678'] ['http://127.0.0.1:45678', 'http://localhost:45678']",
                      res.stdout)
        self.assertNotIn("8088", res.stdout)

    def test_invalid_port_stops_with_a_message(self):
        for value in ("abc", "0", "65536", "-1", "99999", "80 80", "8088.5"):
            res = self._probe(value)
            self.assertNotEqual(res.returncode, 0, value)
            self.assertIn("DACTYL_PORT", res.stderr, value)
            self.assertNotIn("Traceback", res.stderr, value)

    def test_desktop_app_does_not_pass_dactyl_port_to_the_server(self):
        root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
        with open(os.path.join(root, "main.js"), encoding="utf-8") as f:
            text = f.read()
        env_line = re.search(r"env:\s*\(\(\{\s*DACTYL_PORT,\s*\.\.\.rest\s*\}\)\s*=>[^\n]*\)\(process\.env\)", text)
        self.assertIsNotNone(env_line, "main.js muss DACTYL_PORT aus der Umgebung des Servers entfernen")
        self.assertNotRegex(text, r"env:\s*\{\s*\.\.\.process\.env")


class GitHashTests(unittest.TestCase):
    ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")

    def test_script_writes_valid_header(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "DactylGitHash.h")
            subprocess.run(["bash", os.path.join(self.ROOT, "scripts", "generate-git-hash.sh")],
                           env=dict(os.environ, DACTYL_GIT_HASH_FILE=out), check=True)
            with open(out, encoding="utf-8") as f:
                text = f.read()
            self.assertRegex(text, r'(?m)^#define DACTYL_GIT_HASH "[0-9a-f]{7,12}(-dirty)?"$')

    def _run_script(self, repo, out):
        return subprocess.run(["bash", os.path.join(self.ROOT, "scripts", "generate-git-hash.sh")],
                              env=dict(os.environ, DACTYL_GIT_HASH_FILE=out), capture_output=True, text=True, check=True,
                              cwd=repo)

    def test_script_ignores_rendered_ino_and_marks_other_changes_dirty(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            repo = os.path.join(tmp, "repo")
            os.makedirs(os.path.join(repo, "scripts"))
            os.makedirs(os.path.join(repo, "firmware", "dactyl_right"))
            shutil.copy(os.path.join(self.ROOT, "scripts", "generate-git-hash.sh"), os.path.join(repo, "scripts"))
            ino = os.path.join(repo, "firmware", "dactyl_right", "dactyl_right.ino")
            other = os.path.join(repo, "firmware", "dactyl_right", "DactylLogic.h")
            for path in (ino, other):
                with open(path, "w", encoding="utf-8") as f:
                    f.write("a\n")
            # Wie im echten Repo: die erzeugte Datei ist ignoriert
            with open(os.path.join(repo, ".gitignore"), "w", encoding="utf-8") as f:
                f.write("firmware/dactyl_right/DactylGitHash.h*\n")
            git = lambda *a: subprocess.run(["git", "-C", repo, "-c", "user.name=t", "-c", "user.email=t@t", *a],
                                            check=True, capture_output=True)
            git("init", "-q")
            git("add", ".")
            git("commit", "-q", "-m", "x")
            out = os.path.join(repo, "firmware", "dactyl_right", "DactylGitHash.h")
            script = os.path.join(repo, "scripts", "generate-git-hash.sh")
            run = lambda: subprocess.run(["bash", script], env=dict(os.environ, DACTYL_GIT_HASH_FILE=out), check=True)
            read = lambda: open(out, encoding="utf-8").read()
            # Gerenderte .ino (neue KEYMAP_DEFAULTS_ID beim Flash) ist kein "dirty"
            with open(ino, "w", encoding="utf-8") as f:
                f.write("rendered\n")
            run()
            self.assertNotIn("-dirty", read())
            with open(other, "w", encoding="utf-8") as f:
                f.write("changed\n")
            run()
            self.assertIn("-dirty", read())
            # Eine neue, nicht ignorierte Quelldatei ist ebenfalls ein anderer Stand als der Commit
            git("checkout", "--", ".")
            run()
            self.assertNotIn("-dirty", read())
            with open(os.path.join(repo, "firmware", "dactyl_right", "New.h"), "w", encoding="utf-8") as f:
                f.write("new\n")
            run()
            self.assertIn("-dirty", read())

    def test_script_removes_stale_header_without_git_and_creates_directory(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "missing", "sub", "DactylGitHash.h")
            nogit = os.path.join(tmp, "nogit")
            os.makedirs(os.path.join(nogit, "scripts"))
            shutil.copy(os.path.join(self.ROOT, "scripts", "generate-git-hash.sh"), os.path.join(nogit, "scripts"))
            env = dict(os.environ, DACTYL_GIT_HASH_FILE=out, GIT_CEILING_DIRECTORIES=tmp)
            # Kein Git-Checkout: eine veraltete Datei wird entfernt
            os.makedirs(os.path.dirname(out))
            with open(out, "w", encoding="utf-8") as f:
                f.write('#define DACTYL_GIT_HASH "deadbee"\n')
            subprocess.run(["bash", os.path.join(nogit, "scripts", "generate-git-hash.sh")], env=env, check=True)
            self.assertFalse(os.path.exists(out))
            # Fehlendes Zielverzeichnis wird angelegt (Skript im echten Checkout)
            shutil.rmtree(os.path.dirname(out))
            self._run_script(self.ROOT, out)
            self.assertTrue(os.path.isfile(out))

    def test_ota_compile_generates_hash_before_compile(self):
        calls = []
        old = (server.generate_git_hash, server.find_arduino_cli, server.run_cli)
        server.generate_git_hash = lambda status=None: calls.append("hash")
        server.find_arduino_cli = lambda: "/bin/arduino-cli"
        def fake_run(cmd, timeout, cb=None):
            calls.append(cmd[1])
            return 1, "stop"
        server.run_cli = fake_run
        import tempfile
        with tempfile.NamedTemporaryFile() as key:
            old_key = os.environ.get("DACTYL_OTA_PRIV_KEY_FILE")
            os.environ["DACTYL_OTA_PRIV_KEY_FILE"] = key.name
            try:
                server.compile_ota_firmware("R")
            finally:
                server.generate_git_hash, server.find_arduino_cli, server.run_cli = old
                if old_key is None:
                    os.environ.pop("DACTYL_OTA_PRIV_KEY_FILE", None)
                else:
                    os.environ["DACTYL_OTA_PRIV_KEY_FILE"] = old_key
        self.assertEqual(calls[:2], ["hash", "compile"])

    def test_version_header_exposes_macro_with_fallback(self):
        with open(os.path.join(self.ROOT, "firmware", "dactyl_right", "DactylVersion.h"), encoding="utf-8") as f:
            text = f.read()
        self.assertIn('#include "DactylGitHash.h"', text)
        self.assertRegex(text, r'#define DACTYL_GIT_HASH "unknown"')

    def test_hash_header_is_not_versioned(self):
        with open(os.path.join(self.ROOT, ".gitignore"), encoding="utf-8") as f:
            self.assertIn("firmware/dactyl_right/DactylGitHash.h*", [line.strip() for line in f])

    def test_flash_generates_hash_before_compile(self):
        calls = []
        old = (server.generate_git_hash, server.find_arduino_cli, server.find_serial_port, server.run_cli)
        server.generate_git_hash = lambda status=None: calls.append("hash")
        server.find_arduino_cli = lambda: "/bin/arduino-cli"
        server.find_serial_port = lambda side: "/dev/null"
        def fake_run(cmd, timeout, cb=None):
            calls.append(cmd[1])
            return 1, "stop"
        server.run_cli = fake_run
        try:
            server.flash_firmware("R")
        finally:
            server.generate_git_hash, server.find_arduino_cli, server.find_serial_port, server.run_cli = old
        self.assertEqual(calls[:2], ["hash", "compile"])

    def test_bilateral_combos(self):
        base = {"behavior": "KEY_PRESS", "action": "KEY_ESC"}
        normal = dict(base, key1={"r": 2, "c": 1}, key2={"r": 2, "c": 2})
        bilateral = dict(base, key1={"r": 2, "c": 1}, key2={"r": 2, "c": 2}, side1="L", side2="R", windowMs=60)
        out = server.generate_combos_cpp([bilateral, normal])
        # Normale Combos stehen vor den Hälften-Combos; Flags: Bit 0 = Taste 1 links, Bit 1 = Taste 2 links
        lines = [ln.strip() for ln in out.splitlines() if ln.strip().startswith("{ 2")]
        self.assertEqual(lines[0], "{ 2, 1, 2, 2, 0, KEY_ESC },")
        self.assertEqual(lines[1], "{ 2, 1, 2, 2, 0, KEY_ESC, 255, 255, 255, 60, 1 }")
        swapped = dict(bilateral, side1="R", side2="L")
        self.assertIn("255, 255, 60, 2 }", server.generate_combos_cpp([swapped]))
        # Eine normale Combo rendert wie bisher
        self.assertIn("{ 2, 1, 2, 2, 0, KEY_ESC }", server.generate_combos_cpp([normal]))
        for bad in (dict(bilateral, side2=None), dict(bilateral, side2="L"), dict(bilateral, side1="X"),
                    dict(bilateral, key3={"r": 2, "c": 3})):
            with self.assertRaises(ValueError):
                server.generate_combos_cpp([bad])

    def test_bilateral_combo_keys_checked_per_own_side(self):
        # R4C5 fehlt links, R4C0 fehlt rechts: jede Taste zählt nur an ihrer eigenen Hälfte
        base = {"behavior": "KEY_PRESS", "action": "KEY_ESC"}
        on_right = {"r": 4, "c": 5}   # rechts vorhanden
        on_left = {"r": 4, "c": 0}    # links vorhanden
        ok = dict(base, key1=on_left, key2=on_right, side1="L", side2="R")
        server.validate_config({"layers": [[]], "combos": [ok]}, "L")
        server.validate_config({"layers": [[]], "combos": [ok]}, "R")
        wrong = dict(base, key1=on_right, key2=on_left, side1="L", side2="R")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [wrong]}, "L")
        with self.assertRaises(ValueError):
            server.validate_config({"layers": [[]], "combos": [wrong]}, "R")

    def _load_generator(self):
        import importlib.util
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scripts", "generate-actions.py")
        spec = importlib.util.spec_from_file_location("generate_actions", path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod

    def test_generated_action_files_match_a_new_generator_run(self):
        gen = self._load_generator()
        for path, text in gen.render_all().items():
            with open(path, encoding="utf-8") as f:
                self.assertEqual(f.read(), text, f"{os.path.basename(path)} ist veraltet: npm run generate:actions")

    def test_action_table_codes_and_names_are_unique(self):
        gen = self._load_generator()
        entries = gen.load_table()
        codes = [e["code"] for e in entries]
        names = [e["name"] for e in entries]
        self.assertEqual(len(codes), len(set(codes)))
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue(all(c >= 0x100 for c in codes))

    def test_action_table_rejects_a_duplicate_code(self):
        gen = self._load_generator()
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "actions.json")
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"version": 1, "actions": [{"name": "A_ONE", "code": "0x100"}, {"name": "A_TWO", "code": "0x100"}]}, f)
            with self.assertRaises(ValueError):
                gen.load_table(path)
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"version": 1, "actions": [{"prefix": "X_", "count": 4, "code": "0x100"}, {"name": "A_TWO", "code": "0x102"}]}, f)
            with self.assertRaises(ValueError):
                gen.load_table(path)

    def test_action_table_requires_a_text_for_master_only_and_combo_deny(self):
        gen = self._load_generator()
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "actions.json")
            for row in ({"name": "A_ONE", "code": "0x100", "flags": {"masterOnly": True}},
                        {"name": "A_ONE", "code": "0x100", "flags": {"comboAllowed": False}},
                        {"name": "A_ONE", "code": "0x100", "masterOnlyText": "x"}):
                with open(path, "w", encoding="utf-8") as f:
                    json.dump({"version": 1, "actions": [row]}, f)
                with self.assertRaises(ValueError):
                    gen.load_table(path)
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"version": 1, "actions": [{"name": "A_ONE", "code": "0x100", "masterOnlyText": "x gelten", "flags": {"masterOnly": True}}]}, f)
            self.assertEqual(len(gen.load_table(path)), 1)

    def test_action_table_matches_the_firmware_defines(self):
        gen = self._load_generator()
        with open(os.path.join(os.path.dirname(server.INO_FILE), "DactylCommon.h"), encoding="utf-8") as f:
            common = f.read()
        for e in gen.load_table():
            row = e["row"]
            if "name" in row:
                self.assertRegex(common, rf"#define ACT_{e['name']}\s+0x{e['code']:03X}\b", e["name"])
        # Jeder Name der Tabelle erzeugt dieselbe Keymap-Zeile wie vorher
        self.assertEqual(server.code_to_cpp("HOST_2"), "(ACT_HOST_BASE + 1)")
        self.assertEqual(server.code_to_cpp("TT_UP"), "ACT_TT_UP")
        self.assertEqual(server.code_to_cpp("TT_3"), "(ACT_TT_BASE + 3)")

    def test_combo_rules_come_from_the_action_flags(self):
        denied = {"MOUSE_UP": "Mausbewegung", "MOUSE_SLOW": "Mausbewegung", "DM_SAVE": "dynamischen Makros", "LEADER": "Leader",
                  "KEY_LOCK": "Key Lock", "SWAP_HANDS": "Swap Hands", "NUM_WORD": "Num Word", "TT_UP": "Tapping-Term",
                  "KEEP_AWAKE": "Keep-awake", "DEEP_SLEEP": "Deep Sleep", "CLEAR_STATE": "Clear State", "HOST_3": "BLE-Host",
                  "TT_2": "Tap-Toggle", "OSL_4": "One-Shot-Ebene", "MACRO_1": "Makros"}
        for code, word in denied.items():
            with self.subTest(code=code):
                with self.assertRaises(ValueError) as cm:
                    server.generate_combos_cpp([{"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}, "behavior": "KEY_PRESS", "action": code}])
                self.assertIn(word, str(cm.exception))
        ok = {"key1": {"r": 2, "c": 1}, "key2": {"r": 2, "c": 2}}
        for code in ("REPEAT", "ALT_REPEAT", "LAYER_LOCK", "CAPS_WORD", "OSM_LSHIFT", "SENTENCE_CASE", "MEDIA_MUTE", "MOUSE_LEFT", "PAIR_0", "UMLAUT_AE", "MO_1"):
            with self.subTest(code=code):
                server.generate_combos_cpp([dict(ok, behavior="KEY_PRESS", action=code)])
        for code in ("REPEAT", "ALT_REPEAT", "LAYER_LOCK", "CAPS_WORD", "OSM_LSHIFT", "SENTENCE_CASE"):
            with self.subTest(code=code, behavior="MODIFIER_HOLD"):
                with self.assertRaises(ValueError):
                    server.generate_combos_cpp([dict(ok, behavior="MODIFIER_HOLD", action=code)])
        # Wie vor der Tabelle: nur Layer Lock lehnt LAYER_TOGGLE im Server ab; Repeat prüft nur die Firmware
        with self.assertRaises(ValueError):
            server.generate_combos_cpp([dict(ok, behavior="LAYER_TOGGLE", action="LAYER_LOCK")])
        for code in ("REPEAT", "ALT_REPEAT"):
            with self.subTest(code=code, behavior="LAYER_TOGGLE"):
                server.generate_combos_cpp([dict(ok, behavior="LAYER_TOGGLE", action=code)])
        with self.assertRaises(ValueError) as cm:
            server.generate_combos_cpp([dict(ok, behavior="LAYER_TOGGLE", action="LAYER_LOCK")])
        self.assertIn("Layer Lock", str(cm.exception))
        server.generate_combos_cpp([dict(ok, behavior="MODIFIER_HOLD", action="MEDIA_MUTE")])

    def test_migrate_config_converts_modifier_hold_for_every_no_modifier_hold_action(self):
        # Wie vor der Tabelle: auch die One-Shot-Ebenen werden von MODIFIER_HOLD zu KEY_PRESS
        for code in ("OSL_0", "OSL_7", "OSM_LSHIFT", "CAPS_WORD", "SENTENCE_CASE", "REPEAT", "ALT_REPEAT", "LAYER_LOCK"):
            with self.subTest(code=code):
                cfg = {"combos": [{"behavior": "MODIFIER_HOLD", "action": code}]}
                self.assertEqual(server.migrate_config(cfg)["combos"][0]["behavior"], "KEY_PRESS")
        keep = {"combos": [{"behavior": "MODIFIER_HOLD", "action": "KEY_LEFT_SHIFT"}]}
        self.assertEqual(server.migrate_config(keep)["combos"][0]["behavior"], "MODIFIER_HOLD")

    def test_master_only_actions_are_rejected_on_the_left_half(self):
        for code, word in (("DM_REC", "Dynamische Makros"), ("DM_PLAY", "Dynamische Makros"), ("DM_SAVE", "Dynamische Makros"),
                           ("KEEP_AWAKE", "Keep-awake"), ("HOST_1", "BLE-Host-Slots"), ("HOST_3", "BLE-Host-Slots")):
            with self.subTest(code=code):
                cfg = {"layers": [[[{"tap": code}]]]}
                server.validate_config(cfg, "R")
                with self.assertRaises(ValueError) as cm:
                    server.validate_config(cfg, "L")
                self.assertIn(word, str(cm.exception))
        # DEEP_SLEEP gilt auf beiden Hälften
        server.validate_config({"layers": [[[{"tap": "DEEP_SLEEP"}]]]}, "L")

    def test_combo_ui_module_is_served(self):
        self.assertIn("/js/combos-ui.js", server.STATIC_ALLOWLIST)
        self.assertIn("/js/actions.js", server.STATIC_ALLOWLIST)


if __name__ == "__main__":
    unittest.main()
