// =============================================================================
// Keycodes, Presets und Action-Codes
// =============================================================================
// Keycode-Liste, Layout-Presets, Action-Code-Tabellen, Tastenpaare und Sonderzeichen (macOS US).

const KEYCODES = [
  { group: "Buchstaben", keys: [
    { code: "KEY_A", label: "A", char: "a" }, { code: "KEY_B", label: "B", char: "b" },
    { code: "KEY_C", label: "C", char: "c" }, { code: "KEY_D", label: "D", char: "d" },
    { code: "KEY_E", label: "E", char: "e" }, { code: "KEY_F", label: "F", char: "f" },
    { code: "KEY_G", label: "G", char: "g" }, { code: "KEY_H", label: "H", char: "h" },
    { code: "KEY_I", label: "I", char: "i" }, { code: "KEY_J", label: "J", char: "j" },
    { code: "KEY_K", label: "K", char: "k" }, { code: "KEY_L", label: "L", char: "l" },
    { code: "KEY_M", label: "M", char: "m" }, { code: "KEY_N", label: "N", char: "n" },
    { code: "KEY_O", label: "O", char: "o" }, { code: "KEY_P", label: "P", char: "p" },
    { code: "KEY_Q", label: "Q", char: "q" }, { code: "KEY_R", label: "R", char: "r" },
    { code: "KEY_S", label: "S", char: "s" }, { code: "KEY_T", label: "T", char: "t" },
    { code: "KEY_U", label: "U", char: "u" }, { code: "KEY_V", label: "V", char: "v" },
    { code: "KEY_W", label: "W", char: "w" }, { code: "KEY_X", label: "X", char: "x" },
    { code: "KEY_Y", label: "Y", char: "y" }, { code: "KEY_Z", label: "Z", char: "z" },
    { code: "UMLAUT_AE", label: "ä", char: "ä" }, { code: "UMLAUT_OE", label: "ö", char: "ö" },
    { code: "UMLAUT_UE", label: "ü", char: "ü" }, { code: "UMLAUT_AE_UPPER", label: "Ä", char: "Ä" },
    { code: "UMLAUT_OE_UPPER", label: "Ö", char: "Ö" }, { code: "UMLAUT_UE_UPPER", label: "Ü", char: "Ü" },
    { code: "UMLAUT_SZ", label: "ß", char: "ß" }
  ]},
  { group: "Zahlen & Symbole", keys: [
    { code: "KEY_1", label: "1", char: "1" }, { code: "KEY_2", label: "2", char: "2" },
    { code: "KEY_3", label: "3", char: "3" }, { code: "KEY_4", label: "4", char: "4" },
    { code: "KEY_5", label: "5", char: "5" }, { code: "KEY_6", label: "6", char: "6" },
    { code: "KEY_7", label: "7", char: "7" }, { code: "KEY_8", label: "8", char: "8" },
    { code: "KEY_9", label: "9", char: "9" }, { code: "KEY_0", label: "0", char: "0" },
    { code: "KEY_MINUS", label: "-", char: "-" }, { code: "KEY_EQUAL", label: "=", char: "=" },
    { code: "KEY_LEFT_BRACKET", label: "[", char: "[" }, { code: "KEY_RIGHT_BRACKET", label: "]", char: "]" },
    { code: "KEY_BACKSLASH", label: "\\", char: "\\" }, { code: "KEY_SEMICOLON", label: ";", char: ";" },
    { code: "KEY_QUOTE", label: "'", char: "'" }, { code: "KEY_GRAVE", label: "`", char: "`" },
    { code: "KEY_COMMA", label: ",", char: "," }, { code: "KEY_PERIOD", label: ".", char: "." },
    { code: "KEY_SLASH", label: "/", char: "/" }
  ]},
  { group: "Steuerung & Navigation", keys: [
    { code: "KEY_SPACE", label: "Space", char: " " },
    { code: "KEY_RETURN", label: "Enter", char: "\n" },
    { code: "KEY_ESC", label: "Escape", char: "" },
    { code: "KEY_BACKSPACE", label: "Backspace", char: "" },
    { code: "KEY_TAB", label: "Tab", char: "\t" },
    { code: "KEY_DELETE", label: "Delete", char: "" },
    { code: "KEY_UP_ARROW", label: "↑ Oben", char: "" },
    { code: "KEY_DOWN_ARROW", label: "↓ Unten", char: "" },
    { code: "KEY_LEFT_ARROW", label: "← Links", char: "" },
    { code: "KEY_RIGHT_ARROW", label: "→ Rechts", char: "" },
    { code: "KEY_PAGE_UP", label: "Bild ↑", char: "" },
    { code: "KEY_PAGE_DOWN", label: "Bild ↓", char: "" },
    { code: "KEY_HOME", label: "Pos 1", char: "" },
    { code: "KEY_END", label: "Ende", char: "" },
    { code: "KEY_NON_US_BACKSLASH", label: "ISO-Taste (§ ±)", char: "§" }
  ]},
  { group: "Modifier Tasten", keys: [
    { code: "KEY_LEFT_CTRL", label: "Strg (Links)", char: "" },
    { code: "KEY_LEFT_SHIFT", label: "Umschalt (Links)", char: "" },
    { code: "KEY_LEFT_ALT", label: "Alt/Option (Links)", char: "" },
    { code: "KEY_LEFT_GUI", label: "Cmd/Win (Links)", char: "" },
    { code: "KEY_RIGHT_CTRL", label: "Strg (Rechts)", char: "" },
    { code: "KEY_RIGHT_SHIFT", label: "Umschalt (Rechts)", char: "" },
    { code: "KEY_RIGHT_ALT", label: "Alt/Option (Rechts)", char: "" },
    { code: "KEY_RIGHT_GUI", label: "Cmd/Win (Rechts)", char: "" }
  ]},
  { group: "One-Shot, Caps Word & Repeat", keys: [
    { code: "OSM_LSHIFT", label: "One-Shot Umschalt (nächste Taste)", char: "" },
    { code: "OSM_LCTRL", label: "One-Shot Strg (nächste Taste)", char: "" },
    { code: "OSM_LALT", label: "One-Shot Alt/Option (nächste Taste)", char: "" },
    { code: "OSM_LGUI", label: "One-Shot Cmd/Win (nächste Taste)", char: "" },
    { code: "OSM_RSHIFT", label: "One-Shot Umschalt rechts (nächste Taste)", char: "" },
    { code: "OSM_RCTRL", label: "One-Shot Strg rechts (nächste Taste)", char: "" },
    { code: "OSM_RALT", label: "One-Shot Alt/Option rechts (nächste Taste)", char: "" },
    { code: "OSM_RGUI", label: "One-Shot Cmd/Win rechts (nächste Taste)", char: "" },
    { code: "CAPS_WORD", label: "Caps Word (ein Wort in Großbuchstaben)", char: "" },
    { code: "SENTENCE_CASE", label: "Satzanfang groß (an/aus)", char: "" },
    { code: "REPEAT", label: "Repeat (letzte Aktion wiederholen)", char: "" },
    { code: "ALT_REPEAT", label: "Alt Repeat (Gegenteil der letzten Aktion)", char: "" },
    { code: "DM_REC", label: "Makro aufnehmen (Start/Stopp, nur Master)", char: "" },
    { code: "DM_PLAY", label: "Aufgenommenes Makro abspielen (nur Master)", char: "" },
    { code: "DM_SAVE", label: "Aufgenommenes Makro in Makro 0 speichern (überschreibt Makro 0, nur Master)", char: "" },
    { code: "LEADER", label: "Leader-Taste (Sequenz mit bis zu 4 Tasten)", char: "" },
    { code: "KEY_LOCK", label: "Key Lock (nächste Taste bleibt gedrückt)", char: "" },
    { code: "HOST_1", label: "BLE-Host 1 (nur Master)", char: "" },
    { code: "HOST_2", label: "BLE-Host 2 (nur Master)", char: "" },
    { code: "HOST_3", label: "BLE-Host 3 (nur Master)", char: "" },
    { code: "SWAP_HANDS", label: "Swap Hands (Hälften spiegeln)", char: "" },
    { code: "NUM_WORD", label: "Num Word (Ebene bis zur ersten Nicht-Zahl-Taste)", char: "" },
    { code: "TT_UP", label: "Tapping Term +10 ms (beide lange halten: speichern)", char: "" },
    { code: "TT_DOWN", label: "Tapping Term -10 ms (beide lange halten: speichern)", char: "" },
    { code: "KEEP_AWAKE", label: "Keep-awake (alle 60 s Mausschritt, nur Master)", char: "" },
    { code: "DEEP_SLEEP", label: "Deep Sleep (nach dem Loslassen aller Tasten)", char: "" },
    { code: "CLEAR_STATE", label: "Clear State (Ebenen und alle Modi zurücksetzen)", char: "" }
  ]},
  { group: "Funktionstasten (F1 bis F12)", keys: [
    { code: "KEY_F1", label: "F1", char: "" }, { code: "KEY_F2", label: "F2", char: "" },
    { code: "KEY_F3", label: "F3", char: "" }, { code: "KEY_F4", label: "F4", char: "" },
    { code: "KEY_F5", label: "F5", char: "" }, { code: "KEY_F6", label: "F6", char: "" },
    { code: "KEY_F7", label: "F7", char: "" }, { code: "KEY_F8", label: "F8", char: "" },
    { code: "KEY_F9", label: "F9", char: "" }, { code: "KEY_F10", label: "F10", char: "" },
    { code: "KEY_F11", label: "F11", char: "" }, { code: "KEY_F12", label: "F12", char: "" },
    { code: "KEY_F13", label: "F13", char: "" }, { code: "KEY_F14", label: "F14", char: "" },
    { code: "KEY_F15", label: "F15", char: "" }, { code: "KEY_F16", label: "F16", char: "" },
    { code: "KEY_F17", label: "F17", char: "" }, { code: "KEY_F18", label: "F18", char: "" },
    { code: "KEY_F19", label: "F19", char: "" }, { code: "KEY_F20", label: "F20", char: "" },
    { code: "KEY_F21", label: "F21", char: "" }, { code: "KEY_F22", label: "F22", char: "" },
    { code: "KEY_F23", label: "F23", char: "" }, { code: "KEY_F24", label: "F24", char: "" }
  ]},
  { group: "Ziffernblock (Numpad)", keys: [
    { code: "KEY_NUM_0", label: "Numpad 0", char: "0" },
    { code: "KEY_NUM_1", label: "Numpad 1", char: "1" },
    { code: "KEY_NUM_2", label: "Numpad 2", char: "2" },
    { code: "KEY_NUM_3", label: "Numpad 3", char: "3" },
    { code: "KEY_NUM_4", label: "Numpad 4", char: "4" },
    { code: "KEY_NUM_5", label: "Numpad 5", char: "5" },
    { code: "KEY_NUM_6", label: "Numpad 6", char: "6" },
    { code: "KEY_NUM_7", label: "Numpad 7", char: "7" },
    { code: "KEY_NUM_8", label: "Numpad 8", char: "8" },
    { code: "KEY_NUM_9", label: "Numpad 9", char: "9" },
    { code: "KEY_NUM_PLUS", label: "Numpad +", char: "+" },
    { code: "KEY_NUM_MINUS", label: "Numpad -", char: "-" },
    { code: "KEY_NUM_ASTERISK", label: "Numpad *", char: "*" },
    { code: "KEY_NUM_SLASH", label: "Numpad /", char: "/" },
    { code: "KEY_NUM_ENTER", label: "Numpad Enter", char: "\n" },
    { code: "KEY_NUM_PERIOD", label: "Numpad . / ,", char: "." }
  ]},
  { group: "Media & Lautstärke", keys: [
    { code: "MEDIA_PLAY_PAUSE", label: "⏯ Play / Pause", char: "" },
    { code: "MEDIA_MUTE", label: "🔇 Stumm (Mute)", char: "" },
    { code: "MEDIA_VOLUME_UP", label: "🔊 Lauter (Vol +)", char: "" },
    { code: "MEDIA_VOLUME_DOWN", label: "🔉 Leiser (Vol -)", char: "" },
    { code: "MEDIA_NEXT_TRACK", label: "⏭ Nächster Titel (Next)", char: "" },
    { code: "MEDIA_PREVIOUS_TRACK", label: "⏮ Vorheriger Titel (Prev)", char: "" },
    { code: "MEDIA_STOP", label: "⏹ Stop", char: "" }
  ]},
  { group: "macOS-Systemtasten", keys: [
    { code: "MEDIA_BRIGHTNESS_UP", label: "🔆 Helligkeit +", char: "" },
    { code: "MEDIA_BRIGHTNESS_DOWN", label: "🔅 Helligkeit -", char: "" },
    { code: "MEDIA_MISSION_CONTROL", label: "🪟 Mission Control", char: "" },
    { code: "MEDIA_LAUNCHPAD", label: "🚀 Launchpad", char: "" }
  ]},
  { group: "Erweiterte Steuerung & System", keys: [
    { code: "MAC_GLOBE", label: "🌐 Mac Fn / Globus-Taste (Emoji & Sprache)", char: "" },
    { code: "KEY_CAPS_LOCK", label: "⇪ Caps Lock (Großschrift)", char: "" },
    { code: "KEY_INSERT", label: "Einfügen (Insert)", char: "" },
    { code: "KEY_PRTSC", label: "Drucken (Print Screen)", char: "" },
    { code: "NONE", label: "--- Keine Belegung (Transparent)", char: "" }
  ]},
  { group: "Maus-Aktionen", keys: [
    { code: "MOUSE_LEFT", label: "🖱️ Linksklick (Left Click)", char: "" },
    { code: "MOUSE_RIGHT", label: "🖱️ Rechtsklick (Right Click)", char: "" },
    { code: "MOUSE_MIDDLE", label: "🖱️ Mittelklick (Middle Click)", char: "" },
    { code: "MOUSE_WHEEL_UP", label: "🖱️ Mausrad Hoch (Scroll Up)", char: "" },
    { code: "MOUSE_WHEEL_DOWN", label: "🖱️ Mausrad Runter (Scroll Down)", char: "" },
    { code: "MOUSE_WHEEL_LEFT", label: "🖱️ Mausrad Links (halten wiederholt)", char: "" },
    { code: "MOUSE_WHEEL_RIGHT", label: "🖱️ Mausrad Rechts (halten wiederholt)", char: "" },
    { code: "MOUSE_UP", label: "🖱️ Maus nach oben (halten beschleunigt)", char: "" },
    { code: "MOUSE_DOWN", label: "🖱️ Maus nach unten (halten beschleunigt)", char: "" },
    { code: "MOUSE_LEFT_MOVE", label: "🖱️ Maus nach links (halten beschleunigt)", char: "" },
    { code: "MOUSE_RIGHT_MOVE", label: "🖱️ Maus nach rechts (halten beschleunigt)", char: "" },
    { code: "MOUSE_SLOW", label: "🖱️ Maus langsam (halten: Schritt 1)", char: "" },
    { code: "MOUSE_FAST", label: "🖱️ Maus schnell (halten: Höchstschritt)", char: "" }
  ]},
  { group: "Layer Umschalter", keys: [
    { code: "LAYER_UP", label: "⬆️ Layer +1 Hoch (Nächste Ebene)", char: "" },
    { code: "LAYER_DOWN", label: "⬇️ Layer -1 Runter (Vorherige Ebene)", char: "" },
    { code: "LAYER_LOCK", label: "🔒 Layer Lock (gehaltene MO-Ebene einrasten)", char: "" },
    ...Array.from({ length: 8 }, (_, n) => ({
      code: `OSL_${n}`, label: `One-Shot Layer ${n} (nächste Taste${n === 0 ? ", zurück zur Base" : ""})`, char: ""
    })),
    { code: "MO_0", label: "Momentary Layer 0 (Base)", char: "" },
    { code: "MO_1", label: "Momentary Layer 1", char: "" },
    { code: "MO_2", label: "Momentary Layer 2", char: "" },
    { code: "MO_3", label: "Momentary Layer 3", char: "" },
    { code: "MO_4", label: "Momentary Layer 4", char: "" },
    { code: "MO_5", label: "Momentary Layer 5", char: "" },
    { code: "MO_6", label: "Momentary Layer 6", char: "" },
    { code: "MO_7", label: "Momentary Layer 7", char: "" },
    { code: "TG_0", label: "Toggle Layer 0 (Zurück zur Base)", char: "" },
    { code: "TG_1", label: "Toggle Layer 1", char: "" },
    { code: "TG_2", label: "Toggle Layer 2", char: "" },
    { code: "TG_3", label: "Toggle Layer 3", char: "" },
    { code: "TG_4", label: "Toggle Layer 4", char: "" },
    { code: "TG_5", label: "Toggle Layer 5", char: "" },
    { code: "TG_6", label: "Toggle Layer 6", char: "" },
    { code: "TG_7", label: "Toggle Layer 7", char: "" },
    ...Array.from({ length: 8 }, (_, n) => ({
      code: `TT_${n}`, label: `Tap-Toggle Layer ${n} (Ebene bei Hold, einrasten bei Doppel-Tap)`, char: ""
    }))
  ]}
];

// Standard Layer-Namen (Layer 0 bis 7)
const DEFAULT_LAYER_NAMES = [
  "Base", "Nav & Pfeile", "Symbole", "Numpad",
  "Function", "Media", "Shortcuts", "Custom"
];

// BLE GATT Service & Characteristic UUIDs
const CONFIG_SERVICE_UUID = "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
const CONFIG_CHARACTERISTIC_UUID = "beb5483e-36e1-4688-b7f5-ea07361b26a8";
const OTA_CHAR_UUID = "beb5483e-36e1-4688-b7f5-ea07361b26a9";

// Action Code to Numeric uint16 mapping for Firmware NVS
const ACTION_TO_NUMERIC = {
  "NONE": 0,
  "": 0,
  // Modifiers
  "KEY_LEFT_CTRL": 0x80, // 128
  "KEY_LEFT_SHIFT": 0x81, // 129
  "KEY_LEFT_ALT": 0x82, // 130
  "KEY_LEFT_GUI": 0x83, // 131
  "KEY_RIGHT_CTRL": 0x84, // 132
  "KEY_RIGHT_SHIFT": 0x85, // 133
  "KEY_RIGHT_ALT": 0x86, // 134
  "KEY_RIGHT_GUI": 0x87, // 135
  "MOD_LCTRL": 0x80,
  "MOD_LSHIFT": 0x81,
  "MOD_LALT": 0x82,
  "MOD_LGUI": 0x83,
  "MOD_RCTRL": 0x84,
  "MOD_RSHIFT": 0x85,
  "MOD_RALT": 0x86,
  "MOD_RGUI": 0x87,

  // System & Control
  "KEY_RETURN": 0xB0, // 176
  "KEY_ESC": 0xB1, // 177
  "KEY_BACKSPACE": 0xB2, // 178
  "KEY_TAB": 0xB3, // 179
  "KEY_CAPS_LOCK": 0xC1, // 193
  "KEY_DELETE": 0xD4, // 212
  "KEY_INSERT": 0xD1, // 209
  "KEY_PAGE_UP": 0xD3, // 211
  "KEY_PAGE_DOWN": 0xD6, // 214
  "KEY_HOME": 0xD2, // 210
  "KEY_END": 0xD5, // 213

  // Arrows
  "KEY_UP_ARROW": 0xDA, // 218
  "KEY_DOWN_ARROW": 0xD9, // 217
  "KEY_LEFT_ARROW": 0xD8, // 216
  "KEY_RIGHT_ARROW": 0xD7, // 215

  "KEY_PRTSC": 0xCE, // 206

  // Function Keys F1..F12 (0xC2..0xCD) & F13..F24 (0xF0..0xFB)
  "KEY_F1": 0xC2, "KEY_F2": 0xC3, "KEY_F3": 0xC4, "KEY_F4": 0xC5,
  "KEY_F5": 0xC6, "KEY_F6": 0xC7, "KEY_F7": 0xC8, "KEY_F8": 0xC9,
  "KEY_F9": 0xCA, "KEY_F10": 0xCB, "KEY_F11": 0xCC, "KEY_F12": 0xCD,
  "KEY_F13": 0xF0, "KEY_F14": 0xF1, "KEY_F15": 0xF2, "KEY_F16": 0xF3,
  "KEY_F17": 0xF4, "KEY_F18": 0xF5, "KEY_F19": 0xF6, "KEY_F20": 0xF7,
  "KEY_F21": 0xF8, "KEY_F22": 0xF9, "KEY_F23": 0xFA, "KEY_F24": 0xFB,

  // Numpad Keys
  "KEY_NUM_0": 0xEA, "KEY_NUM_1": 0xE1, "KEY_NUM_2": 0xE2, "KEY_NUM_3": 0xE3,
  "KEY_NUM_4": 0xE4, "KEY_NUM_5": 0xE5, "KEY_NUM_6": 0xE6, "KEY_NUM_7": 0xE7,
  "KEY_NUM_8": 0xE8, "KEY_NUM_9": 0xE9,
  "KEY_NUM_SLASH": 0xDC, "KEY_NUM_ASTERISK": 0xDD, "KEY_NUM_MINUS": 0xDE,
  "KEY_NUM_PLUS": 0xDF, "KEY_NUM_ENTER": 0xE0, "KEY_NUM_PERIOD": 0xEB,

  // ISO-Taste zwischen linkem Shift und Z (HID 0x64)
  "KEY_NON_US_BACKSLASH": 0xEC,

  // Media Keys (0x120..0x12B)
  "MEDIA_PLAY_PAUSE": 0x120,
  "MEDIA_MUTE": 0x121,
  "MEDIA_VOLUME_UP": 0x122,
  "MEDIA_VOLUME_DOWN": 0x123,
  "MEDIA_NEXT_TRACK": 0x124,
  "MEDIA_PREVIOUS_TRACK": 0x125,
  "MEDIA_STOP": 0x126,
  "MAC_GLOBE": 0x127,
  "MEDIA_BRIGHTNESS_UP": 0x128,
  "MEDIA_BRIGHTNESS_DOWN": 0x129,
  "MEDIA_MISSION_CONTROL": 0x12A,
  "MEDIA_LAUNCHPAD": 0x12B,

  // Layer switches (0x100..0x107, 0x110..0x117, 0x118..0x119)
  "MO_0": 0x100, "MO_1": 0x101, "MO_2": 0x102, "MO_3": 0x103, "MO_4": 0x104,
  "MO_5": 0x105, "MO_6": 0x106, "MO_7": 0x107,
  "TG_0": 0x110, "TG_1": 0x111, "TG_2": 0x112, "TG_3": 0x113, "TG_4": 0x114,
  "TG_5": 0x115, "TG_6": 0x116, "TG_7": 0x117,
  "LAYER_UP": 0x118,
  "LAYER_DOWN": 0x119,
  "LAYER_LOCK": 0x16A,
  // Tap-Toggle-Ebene (0x193..0x19A): halten = MO_n, zweimal schnell tippen = TG_n
  "TT_0": 0x193, "TT_1": 0x194, "TT_2": 0x195, "TT_3": 0x196,
  "TT_4": 0x197, "TT_5": 0x198, "TT_6": 0x199, "TT_7": 0x19A,
  // One-Shot-Ebene (0x180..0x187): Tippen merkt die Ebene für den nächsten Tastendruck beider Hälften vor
  "OSL_0": 0x180, "OSL_1": 0x181, "OSL_2": 0x182, "OSL_3": 0x183,
  "OSL_4": 0x184, "OSL_5": 0x185, "OSL_6": 0x186, "OSL_7": 0x187,

  // Umlaute für das macOS-Layout "U.S." (0x150..0x156): Tottaste Alt + u, dann Vokal; ß = Alt + s
  "UMLAUT_AE": 0x150, "UMLAUT_OE": 0x151, "UMLAUT_UE": 0x152,
  "UMLAUT_AE_UPPER": 0x153, "UMLAUT_OE_UPPER": 0x154, "UMLAUT_UE_UPPER": 0x155,
  "UMLAUT_SZ": 0x156,

  // One-Shot-Modifier (0x160..0x167) und Caps Word (0x168); den Zustand führt der Master für beide Hälften
  "OSM_LCTRL": 0x160, "OSM_LSHIFT": 0x161, "OSM_LALT": 0x162, "OSM_LGUI": 0x163,
  "OSM_RCTRL": 0x164, "OSM_RSHIFT": 0x165, "OSM_RALT": 0x166, "OSM_RGUI": 0x167,
  "CAPS_WORD": 0x168,
  "REPEAT": 0x169,
  "ALT_REPEAT": 0x16B,
  "DM_REC": 0x16C,
  "DM_PLAY": 0x16D,
  "DM_SAVE": 0x19B,
  "LEADER": 0x16E,
  "KEY_LOCK": 0x16F,
  "HOST_1": 0x188,
  "HOST_2": 0x189,
  "HOST_3": 0x18A,
  "SWAP_HANDS": 0x18B,
  "SENTENCE_CASE": 0x18C,
  "NUM_WORD": 0x18D,
  "TT_UP": 0x18E,
  "TT_DOWN": 0x18F,
  "KEEP_AWAKE": 0x190,
  "DEEP_SLEEP": 0x191,
  "CLEAR_STATE": 0x192,

  // Mouse Actions (0x130..0x13A)
  "MOUSE_LEFT": 0x130,
  "MOUSE_RIGHT": 0x131,
  "MOUSE_MIDDLE": 0x132,
  "MOUSE_WHEEL_UP": 0x133,
  "MOUSE_WHEEL_DOWN": 0x134,
  "ACT_MOUSE_LEFT": 0x130,
  "ACT_MOUSE_RIGHT": 0x131,
  "ACT_MOUSE_MIDDLE": 0x132,
  "ACT_MOUSE_WHEEL_UP": 0x133,
  "ACT_MOUSE_WHEEL_DOWN": 0x134,
  "MOUSE_WHEEL_LEFT": 0x139,
  "MOUSE_WHEEL_RIGHT": 0x13A,
  "ACT_MOUSE_WHEEL_LEFT": 0x139,
  "ACT_MOUSE_WHEEL_RIGHT": 0x13A,
  "MOUSE_UP": 0x135,
  "MOUSE_DOWN": 0x136,
  "MOUSE_LEFT_MOVE": 0x137,
  "MOUSE_RIGHT_MOVE": 0x138,
  "ACT_MOUSE_UP": 0x135,
  "ACT_MOUSE_DOWN": 0x136,
  "ACT_MOUSE_LEFT_MOVE": 0x137,
  "ACT_MOUSE_RIGHT_MOVE": 0x138,
  "MOUSE_SLOW": 0x13B,
  "MOUSE_FAST": 0x13C,
  "ACT_MOUSE_SLOW": 0x13B,
  "ACT_MOUSE_FAST": 0x13C
};

// Erste Firmware-Version (DACTYL_FW_VERSION in DactylVersion.h), die die Aktion kennt. Eine ältere Firmware ignoriert
// den Code: die Taste tut nichts. 1 = Aktion aus der Zeit vor der Versionszählung. Jede Aktion aus ACTION_TO_NUMERIC
// braucht einen Eintrag (tests/test_app_logic.js). Eine neue Aktion trägt die DACTYL_FW_VERSION ihres Pull Requests ein.
const ACTION_MIN_FW_GROUPS = {
  1: [  // Basis (vor der Versionszählung)
    "KEY_LEFT_CTRL", "KEY_LEFT_SHIFT", "KEY_LEFT_ALT", "KEY_LEFT_GUI", "KEY_RIGHT_CTRL", "KEY_RIGHT_SHIFT",
    "KEY_RIGHT_ALT", "KEY_RIGHT_GUI", "MOD_LCTRL", "MOD_LSHIFT", "MOD_LALT", "MOD_LGUI", "MOD_RCTRL", "MOD_RSHIFT",
    "MOD_RALT", "MOD_RGUI", "KEY_RETURN", "KEY_ESC", "KEY_BACKSPACE", "KEY_TAB", "KEY_CAPS_LOCK", "KEY_DELETE",
    "KEY_INSERT", "KEY_PAGE_UP", "KEY_PAGE_DOWN", "KEY_HOME", "KEY_END", "KEY_UP_ARROW", "KEY_DOWN_ARROW",
    "KEY_LEFT_ARROW", "KEY_RIGHT_ARROW", "KEY_PRTSC", "KEY_F1", "KEY_F2", "KEY_F3", "KEY_F4", "KEY_F5", "KEY_F6",
    "KEY_F7", "KEY_F8", "KEY_F9", "KEY_F10", "KEY_F11", "KEY_F12", "KEY_F13", "KEY_F14", "KEY_F15", "KEY_F16",
    "KEY_F17", "KEY_F18", "KEY_F19", "KEY_F20", "KEY_F21", "KEY_F22", "KEY_F23", "KEY_F24", "KEY_NUM_0", "KEY_NUM_1",
    "KEY_NUM_2", "KEY_NUM_3", "KEY_NUM_4", "KEY_NUM_5", "KEY_NUM_6", "KEY_NUM_7", "KEY_NUM_8", "KEY_NUM_9",
    "KEY_NUM_SLASH", "KEY_NUM_ASTERISK", "KEY_NUM_MINUS", "KEY_NUM_PLUS", "KEY_NUM_ENTER", "KEY_NUM_PERIOD",
    "KEY_NON_US_BACKSLASH", "MEDIA_PLAY_PAUSE", "MEDIA_MUTE", "MEDIA_VOLUME_UP", "MEDIA_VOLUME_DOWN",
    "MEDIA_NEXT_TRACK", "MEDIA_PREVIOUS_TRACK", "MEDIA_STOP", "MAC_GLOBE", "MO_0", "MO_1", "MO_2", "MO_3", "MO_4",
    "MO_5", "MO_6", "MO_7", "TG_0", "TG_1", "TG_2", "TG_3", "TG_4", "TG_5", "TG_6", "TG_7", "LAYER_UP", "LAYER_DOWN",
    "UMLAUT_AE", "UMLAUT_OE", "UMLAUT_UE", "UMLAUT_AE_UPPER", "UMLAUT_OE_UPPER", "UMLAUT_UE_UPPER", "UMLAUT_SZ",
    "OSM_LCTRL", "OSM_LSHIFT", "OSM_LALT", "OSM_LGUI", "OSM_RCTRL", "OSM_RSHIFT", "OSM_RALT", "OSM_RGUI",
    "CAPS_WORD", "MOUSE_LEFT", "MOUSE_RIGHT", "MOUSE_MIDDLE", "MOUSE_WHEEL_UP", "MOUSE_WHEEL_DOWN", "ACT_MOUSE_LEFT",
    "ACT_MOUSE_RIGHT", "ACT_MOUSE_MIDDLE", "ACT_MOUSE_WHEEL_UP", "ACT_MOUSE_WHEEL_DOWN"
  ],
  3: [
    "REPEAT"
  ],
  6: [
    "MOUSE_UP", "MOUSE_DOWN", "MOUSE_LEFT_MOVE", "MOUSE_RIGHT_MOVE", "ACT_MOUSE_UP", "ACT_MOUSE_DOWN",
    "ACT_MOUSE_LEFT_MOVE", "ACT_MOUSE_RIGHT_MOVE"
  ],
  16: [
    "LAYER_LOCK"
  ],
  21: [
    "OSL_0", "OSL_1", "OSL_2", "OSL_3", "OSL_4", "OSL_5", "OSL_6", "OSL_7"
  ],
  23: [
    "ALT_REPEAT"
  ],
  25: [
    "DM_REC", "DM_PLAY"
  ],
  26: [
    "LEADER"
  ],
  28: [
    "MEDIA_BRIGHTNESS_UP", "MEDIA_BRIGHTNESS_DOWN", "MEDIA_MISSION_CONTROL", "MEDIA_LAUNCHPAD", "MOUSE_WHEEL_LEFT",
    "MOUSE_WHEEL_RIGHT", "ACT_MOUSE_WHEEL_LEFT", "ACT_MOUSE_WHEEL_RIGHT"
  ],
  29: [
    "KEY_LOCK"
  ],
  30: [
    "HOST_1", "HOST_2", "HOST_3"
  ],
  32: [
    "SWAP_HANDS"
  ],
  33: [
    "SENTENCE_CASE"
  ],
  35: [
    "MOUSE_SLOW", "MOUSE_FAST", "ACT_MOUSE_SLOW", "ACT_MOUSE_FAST"
  ],
  43: [
    "NUM_WORD"
  ],
  44: [
    "TT_UP", "TT_DOWN"
  ],
  47: [
    "KEEP_AWAKE"
  ],
  48: [
    "DEEP_SLEEP"
  ],
  49: [
    "CLEAR_STATE"
  ],
  50: [
    "TT_0", "TT_1", "TT_2", "TT_3", "TT_4", "TT_5", "TT_6", "TT_7"
  ],
  60: [
    "DM_SAVE"
  ]

};
const ACTION_MIN_FW = {};
for (const [version, names] of Object.entries(ACTION_MIN_FW_GROUPS)) {
  for (const name of names) ACTION_MIN_FW[name] = Number(version);
}

// Mindest-Firmware einer Aktion (auch als Firmware-Name ACT_...); 0 = unbekannter Code (z. B. Tastenpaar, Makro, Zeichen)
function actionMinFw(code) {
  const name = String(code || "").replace(/^ACT_/, "");
  return Object.prototype.hasOwnProperty.call(ACTION_MIN_FW, name) ? ACTION_MIN_FW[name] : 0;
}

// true, wenn die Firmware der Hälfte (fw: Versionsnummer > 0) die Aktion noch nicht kennt. Ohne bekannte Version
// (null, 0 = Firmware ohne Versionsfeld, ungültig) gibt es keine Aussage: false.
function actionNeedsFlash(code, fw) {
  return Number.isInteger(fw) && fw > 0 && actionMinFw(code) > fw;
}

// Beschriftung der Umlaut-Aktionen (Keycap, GET_CONFIG-Rückweg)
const UMLAUT_LABELS = {
  UMLAUT_AE: "ä", UMLAUT_OE: "ö", UMLAUT_UE: "ü", UMLAUT_AE_UPPER: "Ä", UMLAUT_OE_UPPER: "Ö", UMLAUT_UE_UPPER: "Ü", UMLAUT_SZ: "ß"
};

// Kurze Beschriftung der One-Shot-, Caps-Word- und Repeat-Aktionen (Keycap, GET_CONFIG-Rückweg, Halte-Unterzeile)
const ONE_SHOT_LABELS = {
  OSM_LCTRL: "OS Ctrl", OSM_LSHIFT: "OS Shift", OSM_LALT: "OS Alt", OSM_LGUI: "OS Cmd",
  OSM_RCTRL: "OS RCtl", OSM_RSHIFT: "OS RSft", OSM_RALT: "OS RAlt", OSM_RGUI: "OS RCmd",
  CAPS_WORD: "CapsWd", SENTENCE_CASE: "Sentence", REPEAT: "Repeat", ALT_REPEAT: "AltRep", LAYER_LOCK: "Lock",
  DM_REC: "DM Rec", DM_PLAY: "DM Play", DM_SAVE: "DM Save", LEADER: "Leader", KEY_LOCK: "KeyLock",
  HOST_1: "Host 1", HOST_2: "Host 2", HOST_3: "Host 3", SWAP_HANDS: "Swap", NUM_WORD: "NumWd", TT_UP: "TT+", TT_DOWN: "TT-", KEEP_AWAKE: "Awake", DEEP_SLEEP: "Sleep", CLEAR_STATE: "Clear"
};

// true für die Leader-Taste (keine Combo-Aktion)
function isLeaderCode(code) {
  return /^(ACT_)?LEADER$/.test(String(code || ""));
}

// true für Key Lock (keine Combo-Aktion)
function isKeyLockCode(code) {
  return /^(ACT_)?KEY_LOCK$/.test(String(code || ""));
}

// true für Swap Hands (keine Combo-Aktion)
function isSwapHandsCode(code) {
  return /^(ACT_)?SWAP_HANDS$/.test(String(code || ""));
}

// true für Num Word (keine Combo-Aktion)
function isNumWordCode(code) {
  return /^(ACT_)?NUM_WORD$/.test(String(code || ""));
}

// true für die Tapping-Term-Tasten TT_UP und TT_DOWN (keine Combo-Aktion)
function isTtCode(code) {
  return /^(ACT_)?TT_(UP|DOWN)$/.test(String(code || ""));
}

// true für die Keep-awake-Taste (nur Master, keine Combo-Aktion)
function isKeepAwakeCode(code) {
  return /^(ACT_)?KEEP_AWAKE$/.test(String(code || ""));
}

// true für die Deep-sleep-Taste (beide Hälften, keine Combo-Aktion)
function isDeepSleepCode(code) {
  return /^(ACT_)?DEEP_SLEEP$/.test(String(code || ""));
}

// true für die Clear-state-Taste (beide Hälften, keine Combo-Aktion)
function isClearStateCode(code) {
  return /^(ACT_)?CLEAR_STATE$/.test(String(code || ""));
}

// true für BLE-Host-Slots HOST_1 .. HOST_3 (nur Master, keine Combo-Aktion)
function isBleHostCode(code) {
  return /^(ACT_)?HOST_[1-3]$/.test(String(code || ""));
}

// true für dynamische Makros DM_REC und DM_PLAY (nur Master, keine Combo-Aktion)
function isDynamicMacroCode(code) {
  return /^(ACT_)?DM_(REC|PLAY|SAVE)$/.test(String(code || ""));
}

// true für One-Shot-Ebenen OSL_0 .. OSL_7 (Combos führen sie nicht aus)
function isOslCode(code) {
  return /^(ACT_)?OSL_[0-7]$/.test(String(code || ""));
}

// true für Tap-Toggle-Ebenen TT_0 .. TT_7 (Combos führen sie nicht aus)
function isTapToggleCode(code) {
  return /^(ACT_)?TT_[0-7]$/.test(String(code || ""));
}

// true für Mausbewegung (Combos führen sie nicht aus)
function isMouseMoveCode(code) {
  return /^(ACT_)?MOUSE_(UP|DOWN|LEFT_MOVE|RIGHT_MOVE|SLOW|FAST)$/.test(String(code || ""));
}

// true für One-Shot-, Caps-Word- und Repeat-Codes (Combos nur mit KEY_PRESS, nicht mit MODIFIER_HOLD)
function isOneShotOrCapsWordCode(code) {
  // Der Server akzeptiert auch den Firmware-Namen (ACT_OSM_LSHIFT, ACT_CAPS_WORD)
  const name = String(code || "").replace(/^ACT_/, "");
  return Object.prototype.hasOwnProperty.call(ONE_SHOT_LABELS, name);
}

// Tastenpaar PAIR_<n>: eine Taste drückt zwei Tasten gleichzeitig (Index in currentConfig.keyPairs)
const ACT_KEY_PAIR_BASE = 0x140;
const MAX_KEY_PAIRS = 16;

// Tasten-Überschreibung (nur der Master): Modifier + Taste ergibt eine andere Taste (Index in currentConfig.keyOverrides)
const MAX_KEY_OVERRIDES = 16;
// Modifier-Klassen wie KEY_OVERRIDE_MOD_* in DactylKeyOverride.h (Bit pro Klasse, links und rechts zählen gleich)
const KEY_OVERRIDE_MODS = { ctrl: 1, shift: 2, alt: 4, gui: 8 };
const KEY_OVERRIDE_MOD_LABELS = { ctrl: "Ctrl", shift: "Shift", alt: "Alt", gui: "Cmd" };

// Leader-Sequenzen (Index in currentConfig.leaderSequences): bis zu 4 Tasten nach LEADER lösen eine Aktion aus
const MAX_LEADER_SEQS = 16;
const LEADER_MAX_KEYS = 4;

// Eigene Alternate-Repeat-Paare (currentConfig.altRepeats): { key, alt } vor der festen Tabelle der Firmware
const MAX_ALT_REPEATS = 16;

// Makro MACRO_<n>: Folge aus Tippen, Drücken, Loslassen und Pausen (Index in currentConfig.macros)
const ACT_MACRO_BASE = 0x170;
const MAX_MACROS = 16;
const MAX_MACRO_STEPS = 32;
const MACRO_MAX_PAUSE_MS = 5000;
// Schritt-Typen wie MACRO_STEP_* in DactylCommon.h
const MACRO_STEP_TYPES = { tap: 1, down: 2, up: 3, pause: 4, repeat: 5 };
// REPEAT: count 1..MACRO_REPEAT_MAX_COUNT weitere Läufe der letzten stepsBack Schritte (1..MAX_MACRO_STEPS - 1)
const MACRO_REPEAT_MAX_COUNT = 10;

function macroIndexFromCode(code) {
  const m = /^MACRO_(\d{1,2})$/.exec(String(code || ""));
  if (!m) return -1;
  const idx = Number(m[1]);
  return idx < MAX_MACROS ? idx : -1;
}

function pairIndexFromCode(code) {
  const m = /^PAIR_(\d{1,2})$/.exec(String(code || ""));
  if (!m) return -1;
  const idx = Number(m[1]);
  return idx < MAX_KEY_PAIRS ? idx : -1;
}

// Sonderzeichen für das macOS-Layout "U.S.". Die Firmware sendet US-HID-Codes, macOS gibt sie unverändert aus.
// code = ASCII-Zeichen (Shift implizit, dactylAsciiToHid) oder Tastencode,
// pair = Option-Zeichen als Tastenpaar (die App legt das Paar beim Übernehmen an oder nutzt ein gleiches).
const DE_MAC_CHARS = [
  { char: "!", name: "Ausrufezeichen", hint: "Shift + 1", code: "!" },
  { char: "@", name: "At-Zeichen", hint: "Shift + 2", code: "@" },
  { char: "#", name: "Raute", hint: "Shift + 3", code: "#" },
  { char: "$", name: "Dollar", hint: "Shift + 4", code: "$" },
  { char: "%", name: "Prozent", hint: "Shift + 5", code: "%" },
  { char: "^", name: "Zirkumflex", hint: "Shift + 6", code: "^" },
  { char: "&", name: "Und-Zeichen", hint: "Shift + 7", code: "&" },
  { char: "*", name: "Stern", hint: "Shift + 8", code: "*" },
  { char: "(", name: "Klammer auf", hint: "Shift + 9", code: "(" },
  { char: ")", name: "Klammer zu", hint: "Shift + 0", code: ")" },
  { char: "_", name: "Unterstrich", hint: "Shift + -", code: "_" },
  { char: "+", name: "Plus", hint: "Shift + =", code: "+" },
  { char: "{", name: "Geschweifte Klammer auf", hint: "Shift + [", code: "{" },
  { char: "}", name: "Geschweifte Klammer zu", hint: "Shift + ]", code: "}" },
  { char: "|", name: "Senkrechter Strich", hint: "Shift + \\", code: "|" },
  { char: ":", name: "Doppelpunkt", hint: "Shift + ;", code: ":" },
  { char: "\"", name: "Anführungszeichen", hint: "Shift + '", code: "\"" },
  { char: "~", name: "Tilde", hint: "Shift + `", code: "~" },
  { char: "<", name: "Kleiner als", hint: "Shift + ,", code: "<" },
  { char: ">", name: "Größer als", hint: "Shift + .", code: ">" },
  { char: "?", name: "Fragezeichen", hint: "Shift + /", code: "?" },
  { char: "§", name: "Paragraf", hint: "ISO-Taste", code: "KEY_NON_US_BACKSLASH" },
  { char: "°", name: "Grad", hint: "Alt + Shift + 8", pair: { first: "KEY_LEFT_ALT", second: "*" } },
  { char: "€", name: "Euro", hint: "Alt + Shift + 2", pair: { first: "KEY_LEFT_ALT", second: "@" } },
  { char: "´", name: "Akut (Tottaste, danach Leertaste)", hint: "Alt + E", pair: { first: "KEY_LEFT_ALT", second: "KEY_E" } }
];

// Auswahlwert eines Option-Zeichens; wird beim Übernehmen in PAIR_<n> aufgelöst und nie gespeichert
function charPairCode(index) {
  return `CHAR_PAIR_${index}`;
}

function charPairIndexFromCode(code) {
  const m = /^CHAR_PAIR_(\d{1,2})$/.exec(String(code || ""));
  if (!m) return -1;
  const idx = Number(m[1]);
  return idx < DE_MAC_CHARS.length && DE_MAC_CHARS[idx].pair ? idx : -1;
}

// Index eines gleichen Tastenpaars (gleiche Zahlencodes, gleiche Reihenfolge) oder -1
function findKeyPairIndex(pairs, pair) {
  const first = actionCodeToNumeric(pair.first);
  const second = actionCodeToNumeric(pair.second);
  return (pairs || []).findIndex(p => p && actionCodeToNumeric(p.first) === first && actionCodeToNumeric(p.second) === second);
}

// Deutsches Zeichen zu einem Einzelcode (z. B. ">" -> ":"), sonst null
function deMacCharForCode(code) {
  const entry = DE_MAC_CHARS.find(e => e.code === code);
  return entry ? entry.char : null;
}

// Löst CHAR_PAIR_<i> in Tap/Halten/Doppel-Tipp zu PAIR_<n> auf: ein gleiches Paar wird wiederverwendet,
// sonst angehängt. Ändert pairs nicht; added = neu anzuhängende Paare in Reihenfolge. null = kein Platz.
function resolveCharPairActions(actions, pairs, max = MAX_KEY_PAIRS) {
  const all = [...(pairs || [])];
  const added = [];
  const resolved = {};
  for (const [field, code] of Object.entries(actions)) {
    const charIdx = charPairIndexFromCode(code);
    if (charIdx < 0) {
      resolved[field] = code;
      continue;
    }
    const pair = DE_MAC_CHARS[charIdx].pair;
    let idx = findKeyPairIndex(all, pair);
    if (idx < 0) {
      if (all.length >= max) return null;
      all.push({ ...pair });
      added.push({ ...pair });
      idx = all.length - 1;
    }
    resolved[field] = `PAIR_${idx}`;
  }
  return { actions: resolved, added };
}

// Suchfeld der Aktions-Auswahl: Teilstring ohne Groß-/Kleinschreibung, leere Suche trifft alles
function keycodeOptionMatches(text, query) {
  const q = String(query || "").trim().toLowerCase();
  return q === "" || String(text || "").toLowerCase().includes(q);
}

function actionCodeToNumeric(code) {
  if (!code || code === "NONE") return 0;
  if (ACTION_TO_NUMERIC[code] !== undefined) {
    return ACTION_TO_NUMERIC[code];
  }
  const pairIdx = pairIndexFromCode(code);
  if (pairIdx >= 0) return ACT_KEY_PAIR_BASE + pairIdx;
  const macroIdx = macroIndexFromCode(code);
  if (macroIdx >= 0) return ACT_MACRO_BASE + macroIdx;
  // Single-character ASCII (z.B. 'a', '1', '~', '@')
  if (code.length === 1) {
    const c = code.charCodeAt(0);
    if (c >= 32 && c <= 126) return c;
  }
  // Check KEY_A..KEY_Z -> 'a'..'z'
  if (code.startsWith("KEY_") && code.length === 5 && code[4] >= 'A' && code[4] <= 'Z') {
    return code[4].toLowerCase().charCodeAt(0);
  }
  // Check KEY_0..KEY_9 -> '0'..'9'
  if (code.startsWith("KEY_") && code.length === 5 && code[4] >= '0' && code[4] <= '9') {
    return code[4].charCodeAt(0);
  }
  // Punctuation
  const punct = {
    "KEY_SPACE": 32,
    "KEY_MINUS": 45,
    "KEY_EQUAL": 61,
    "KEY_LEFT_BRACKET": 91,
    "KEY_RIGHT_BRACKET": 93,
    "KEY_BACKSLASH": 92,
    "KEY_SEMICOLON": 59,
    "KEY_QUOTE": 39,
    "KEY_GRAVE": 96,
    "KEY_COMMA": 44,
    "KEY_PERIOD": 46,
    "KEY_SLASH": 47
  };
  if (punct[code] !== undefined) return punct[code];

  // Numeric fallback KEY_\d+ (Finding #15)
  if (code.startsWith("KEY_")) {
    const num = parseInt(code.substring(4), 10);
    if (!isNaN(num) && num >= 0 && num <= 0xFFFF) return num;
  }
  return 0;
}
const actionToNumeric = actionCodeToNumeric;

// Tap-, Halte- und Doppel-Tipp-Code einer Taste für SET_K/SET_KEY. Hold ohne Tap wirkt wie eine normale
// Taste, Doppel-Tipp ohne Tap bleibt ohne Wirkung (wie in Firmware und server.py).
function keyToNumericActions(k) {
  const tap = (k && k.tap && k.tap !== "NONE") ? k.tap : "NONE";
  const hold = (k && k.hold && k.hold !== "NONE") ? k.hold : "NONE";
  const dtap = (k && k.dtap && k.dtap !== "NONE") ? k.dtap : "NONE";
  if (tap === "NONE") return { tapCode: actionCodeToNumeric(hold), holdCode: 0, dtapCode: 0 };
  return { tapCode: actionCodeToNumeric(tap), holdCode: actionCodeToNumeric(hold), dtapCode: actionCodeToNumeric(dtap) };
}

// Dreifach-Tipp-Code einer Taste für SET_KTT (TTAPMAP). Er wirkt nur mit Tap- und Doppel-Tipp-Aktion (wie in
// Firmware und server.py): sonst 0.
function keyTtapCode(k) {
  if (!k || typeof k !== "object") return 0;
  const a = keyToNumericActions(k);
  if (!a.tapCode || !a.dtapCode) return 0;
  return (typeof k.ttap === "string" && k.ttap !== "NONE") ? actionCodeToNumeric(k.ttap) : 0;
}

// Eigener Tapping-Term einer Taste in ms: 0 = Wert der Hälfte. Wirkt nur bei einer Halte- oder Doppel-Tipp-Aktion
// mit Tap (wie in Firmware und server.py): sonst 0.
function keyTapTerm(k) {
  const a = keyToNumericActions(k);
  if (!a.holdCode && !a.dtapCode) return 0;
  const v = k && typeof k === "object" ? k.tapTerm : 0;
  return Number.isInteger(v) && v >= 100 && v <= 500 ? v : 0;
}

// Eigene Hold-Tap-Variante einer Taste: 0 = holdTapMode der Hälfte, 1..3 = fester Modus (Modus + 1). Wirkt nur bei einer
// Halte- oder Doppel-Tipp-Aktion mit Tap (wie in Firmware und server.py): sonst 0.
const HOLD_FLAVOR_MAX = 3;
function keyHoldFlavor(k) {
  const a = keyToNumericActions(k);
  if (!a.holdCode && !a.dtapCode) return 0;
  const v = k && typeof k === "object" ? k.holdFlavor : 0;
  return Number.isInteger(v) && v >= 1 && v <= HOLD_FLAVOR_MAX ? v : 0;
}

// Eigener Quick-Tap-Term einer Taste als Firmwarewert: 0 = Wert der Hälfte, 1 = aus, 10..500 = ms. Im Tastenfeld
// quickTap steht 0 für "aus" und 10..500 für ms. Wirkt nur mit Halte-Aktion ohne Doppel-Tipp-Aktion (wie in der Firmware).
const QUICK_TAP_KEY_OFF = 1;
function keyQuickTap(k) {
  const a = keyToNumericActions(k);
  if (!a.holdCode || a.dtapCode || !a.tapCode) return 0;
  const v = k && typeof k === "object" ? k.quickTap : undefined;
  if (v === 0) return QUICK_TAP_KEY_OFF;
  return Number.isInteger(v) && v >= 10 && v <= 500 ? v : 0;
}

// GET_CONFIG sendet pro Ebene LAYER_DATA (Tap), HOLD_DATA (Halten), DTAP_DATA (Doppel-Tipp), TTAP_DATA (Dreifach-Tipp) und
// TERM_DATA (eigener Tapping-Term in ms) und FLAVOR_DATA (eigene Hold-Tap-Variante)
const MATRIX_DATA_FIELDS = { "LAYER_DATA:": "tap", "HOLD_DATA:": "hold", "DTAP_DATA:": "dtap", "TTAP_DATA:": "ttap", "TERM_DATA:": "term", "FLAVOR_DATA:": "flavor", "QTAP_DATA:": "qtap" };

// Übernimmt eine Matrix aus GET_CONFIG in layers. LAYER_DATA setzt die Taste neu (Halten und
// Doppel-Tipp folgen danach), HOLD_DATA/DTAP_DATA setzen nur ihr Feld. Gerätedaten nur innerhalb der
// Matrixgrenzen übernehmen (kein "__proto__", keine Sparse-Arrays). Gibt true zurück, wenn übernommen.
function applyMatrixData(layers, field, data) {
  if (!field || !data || !isValidIndex(data.l, NUM_LAYERS) || !Array.isArray(data.k)) return false;
  while (layers.length <= data.l) layers.push([]);
  const layer = layers[data.l];
  for (let r = 0; r < Math.min(data.k.length, NUM_ROWS); r++) {
    if (!Array.isArray(data.k[r])) continue;
    if (!Array.isArray(layer[r])) layer[r] = [];
    for (let c = 0; c < Math.min(data.k[r].length, NUM_COLS); c++) {
      const code = data.k[r][c];
      if (!Number.isInteger(code) || code < 0 || code > 0xFFFF) continue;
      if (field === "ttap") {
        // Dreifach-Tipp-Aktion: das Feld steht nur an Tasten, die eine tragen (0 = keine)
        if (!layer[r][c]) layer[r][c] = { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
        if (code === 0) delete layer[r][c].ttap;
        else layer[r][c].ttap = findDefinitionByCode(code).tap;
        continue;
      }
      if (field === "term") {
        if (!layer[r][c]) layer[r][c] = { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
        if (code >= 100 && code <= 500) layer[r][c].tapTerm = code;
        else delete layer[r][c].tapTerm;
        continue;
      }
      if (field === "flavor") {
        if (!layer[r][c]) layer[r][c] = { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
        if (code >= 1 && code <= HOLD_FLAVOR_MAX) layer[r][c].holdFlavor = code;
        else delete layer[r][c].holdFlavor;
        continue;
      }
      if (field === "qtap") {
        if (!layer[r][c]) layer[r][c] = { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
        if (code === QUICK_TAP_KEY_OFF) layer[r][c].quickTap = 0;
        else if (code >= 10 && code <= 500) layer[r][c].quickTap = code;
        else delete layer[r][c].quickTap;
        continue;
      }
      const def = findDefinitionByCode(code);
      if (field === "tap") {
        layer[r][c] = { label: def.label, tap: def.tap, hold: "NONE", dtap: "NONE" };
      } else {
        if (!layer[r][c]) layer[r][c] = { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
        layer[r][c][field] = code === 0 ? "NONE" : def.tap;
      }
    }
  }
  return true;
}

function findDefinitionByCode(numericCode) {
  if (!numericCode || numericCode === 0) return { label: "---", tap: "NONE" };
  if (numericCode >= ACT_MACRO_BASE && numericCode < ACT_MACRO_BASE + MAX_MACROS) {
    const idx = numericCode - ACT_MACRO_BASE;
    return { label: `Makro ${idx}`, tap: `MACRO_${idx}` };
  }
  if (numericCode >= ACT_KEY_PAIR_BASE && numericCode < ACT_KEY_PAIR_BASE + MAX_KEY_PAIRS) {
    const idx = numericCode - ACT_KEY_PAIR_BASE;
    return { label: `Paar ${idx}`, tap: `PAIR_${idx}` };
  }
  for (const [key, num] of Object.entries(ACTION_TO_NUMERIC)) {
    if (num === numericCode) {
      let lbl = key.replace("KEY_", "").replace("ACT_", "");
      if (key === "ACT_MAC_GLOBE" || key === "MAC_GLOBE") lbl = "Globe";
      else if (key === "LAYER_UP") lbl = "Layer ▲";
      else if (key === "LAYER_DOWN") lbl = "Layer ▼";
      else if (key === "KEY_NON_US_BACKSLASH") lbl = "§";
      else if (UMLAUT_LABELS[key]) lbl = UMLAUT_LABELS[key];
      else if (ONE_SHOT_LABELS[key]) lbl = ONE_SHOT_LABELS[key];
      else if (isOslCode(key)) lbl = `OSL${key.slice(-1)}`;
      else if (isTapToggleCode(key)) lbl = `TT${key.slice(-1)}`;
      return { label: lbl, tap: key };
    }
  }
  if (numericCode >= 97 && numericCode <= 122) {
    const ch = String.fromCharCode(numericCode).toUpperCase();
    return { label: ch, tap: `KEY_${ch}` };
  }
  if (numericCode >= 48 && numericCode <= 57) {
    const ch = String.fromCharCode(numericCode);
    return { label: ch, tap: `KEY_${ch}` };
  }
  const punctRev = {
    32: { label: "Space", tap: "KEY_SPACE" },
    45: { label: "-", tap: "KEY_MINUS" },
    61: { label: "=", tap: "KEY_EQUAL" },
    91: { label: "[", tap: "KEY_LEFT_BRACKET" },
    93: { label: "]", tap: "KEY_RIGHT_BRACKET" },
    92: { label: "\\", tap: "KEY_BACKSLASH" },
    59: { label: ";", tap: "KEY_SEMICOLON" },
    39: { label: "'", tap: "KEY_QUOTE" },
    96: { label: "`", tap: "KEY_GRAVE" },
    44: { label: ",", tap: "KEY_COMMA" },
    46: { label: ".", tap: "KEY_PERIOD" },
    47: { label: "/", tap: "KEY_SLASH" }
  };
  if (punctRev[numericCode]) return punctRev[numericCode];

  // Printable ASCII fallback (Finding #15)
  if (numericCode >= 32 && numericCode <= 126) {
    const ch = String.fromCharCode(numericCode);
    return { label: deMacCharForCode(ch) || ch, tap: ch };
  }
  return { label: `Key ${numericCode}`, tap: `KEY_${numericCode}` };
}
