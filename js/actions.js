// GENERIERT von scripts/generate-actions.py aus firmware/dactyl_right/actions.json. Nicht von Hand aendern.
// Aktionstabelle der Web-App: Codes, Flags und Gruppen (Quelle: firmware/dactyl_right/actions.json).

// Name -> Code; die Aliase ACT_<Name> gibt es nur fuer die Maus-Aktionen (wie im Server)
export const GENERATED_ACTION_CODES = {
  "MO_0": 0x100,
  "MO_1": 0x101,
  "MO_2": 0x102,
  "MO_3": 0x103,
  "MO_4": 0x104,
  "MO_5": 0x105,
  "MO_6": 0x106,
  "MO_7": 0x107,
  "TG_0": 0x110,
  "TG_1": 0x111,
  "TG_2": 0x112,
  "TG_3": 0x113,
  "TG_4": 0x114,
  "TG_5": 0x115,
  "TG_6": 0x116,
  "TG_7": 0x117,
  "LAYER_UP": 0x118,
  "LAYER_DOWN": 0x119,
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
  "MOUSE_LEFT": 0x130,
  "ACT_MOUSE_LEFT": 0x130,
  "MOUSE_RIGHT": 0x131,
  "ACT_MOUSE_RIGHT": 0x131,
  "MOUSE_MIDDLE": 0x132,
  "ACT_MOUSE_MIDDLE": 0x132,
  "MOUSE_WHEEL_UP": 0x133,
  "ACT_MOUSE_WHEEL_UP": 0x133,
  "MOUSE_WHEEL_DOWN": 0x134,
  "ACT_MOUSE_WHEEL_DOWN": 0x134,
  "MOUSE_UP": 0x135,
  "ACT_MOUSE_UP": 0x135,
  "MOUSE_DOWN": 0x136,
  "ACT_MOUSE_DOWN": 0x136,
  "MOUSE_LEFT_MOVE": 0x137,
  "ACT_MOUSE_LEFT_MOVE": 0x137,
  "MOUSE_RIGHT_MOVE": 0x138,
  "ACT_MOUSE_RIGHT_MOVE": 0x138,
  "MOUSE_WHEEL_LEFT": 0x139,
  "ACT_MOUSE_WHEEL_LEFT": 0x139,
  "MOUSE_WHEEL_RIGHT": 0x13A,
  "ACT_MOUSE_WHEEL_RIGHT": 0x13A,
  "MOUSE_SLOW": 0x13B,
  "ACT_MOUSE_SLOW": 0x13B,
  "MOUSE_FAST": 0x13C,
  "ACT_MOUSE_FAST": 0x13C,
  "UMLAUT_AE": 0x150,
  "UMLAUT_OE": 0x151,
  "UMLAUT_UE": 0x152,
  "UMLAUT_AE_UPPER": 0x153,
  "UMLAUT_OE_UPPER": 0x154,
  "UMLAUT_UE_UPPER": 0x155,
  "UMLAUT_SZ": 0x156,
  "OSM_LCTRL": 0x160,
  "OSM_LSHIFT": 0x161,
  "OSM_LALT": 0x162,
  "OSM_LGUI": 0x163,
  "OSM_RCTRL": 0x164,
  "OSM_RSHIFT": 0x165,
  "OSM_RALT": 0x166,
  "OSM_RGUI": 0x167,
  "CAPS_WORD": 0x168,
  "REPEAT": 0x169,
  "LAYER_LOCK": 0x16A,
  "ALT_REPEAT": 0x16B,
  "DM_REC": 0x16C,
  "DM_PLAY": 0x16D,
  "LEADER": 0x16E,
  "KEY_LOCK": 0x16F,
  "OSL_0": 0x180,
  "OSL_1": 0x181,
  "OSL_2": 0x182,
  "OSL_3": 0x183,
  "OSL_4": 0x184,
  "OSL_5": 0x185,
  "OSL_6": 0x186,
  "OSL_7": 0x187,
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
  "TT_0": 0x193,
  "TT_1": 0x194,
  "TT_2": 0x195,
  "TT_3": 0x196,
  "TT_4": 0x197,
  "TT_5": 0x198,
  "TT_6": 0x199,
  "TT_7": 0x19A,
  "DM_SAVE": 0x19B
};

// Name -> Eintrag (nur Aktionen, die als Name in einer Taste stehen koennen)
const ACTION_META = {
  "MO_0": {"code": 256, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_1": {"code": 257, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_2": {"code": 258, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_3": {"code": 259, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_4": {"code": 260, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_5": {"code": 261, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_6": {"code": 262, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MO_7": {"code": 263, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_0": {"code": 272, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_1": {"code": 273, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_2": {"code": 274, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_3": {"code": 275, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_4": {"code": 276, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_5": {"code": 277, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_6": {"code": 278, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TG_7": {"code": 279, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "LAYER_UP": {"code": 280, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "LAYER_DOWN": {"code": 281, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_PLAY_PAUSE": {"code": 288, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_MUTE": {"code": 289, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_VOLUME_UP": {"code": 290, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_VOLUME_DOWN": {"code": 291, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_NEXT_TRACK": {"code": 292, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_PREVIOUS_TRACK": {"code": 293, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_STOP": {"code": 294, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MAC_GLOBE": {"code": 295, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_BRIGHTNESS_UP": {"code": 296, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_BRIGHTNESS_DOWN": {"code": 297, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_MISSION_CONTROL": {"code": 298, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MEDIA_LAUNCHPAD": {"code": 299, "groups": ["Media"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_LEFT": {"code": 304, "groups": ["MouseKey"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_RIGHT": {"code": 305, "groups": ["MouseKey"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_MIDDLE": {"code": 306, "groups": ["MouseKey"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_WHEEL_UP": {"code": 307, "groups": ["MouseKey", "Wheel"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_WHEEL_DOWN": {"code": 308, "groups": ["MouseKey", "Wheel"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_UP": {"code": 309, "groups": ["MouseMove"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Mausbewegung", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_DOWN": {"code": 310, "groups": ["MouseMove"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Mausbewegung", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_LEFT_MOVE": {"code": 311, "groups": ["MouseMove"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Mausbewegung", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_RIGHT_MOVE": {"code": 312, "groups": ["MouseMove"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Mausbewegung", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_WHEEL_LEFT": {"code": 313, "groups": ["MouseKey", "Wheel", "WheelPan"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_WHEEL_RIGHT": {"code": 314, "groups": ["MouseKey", "Wheel", "WheelPan"], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_SLOW": {"code": 315, "groups": ["MouseMove", "MouseSpeed"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Mausbewegung", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "MOUSE_FAST": {"code": 316, "groups": ["MouseMove", "MouseSpeed"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Mausbewegung", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_AE": {"code": 336, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_OE": {"code": 337, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_UE": {"code": 338, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_AE_UPPER": {"code": 339, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_OE_UPPER": {"code": 340, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_UE_UPPER": {"code": 341, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "UMLAUT_SZ": {"code": 342, "groups": ["Umlaut"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_LCTRL": {"code": 352, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_LSHIFT": {"code": 353, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_LALT": {"code": 354, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_LGUI": {"code": 355, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_RCTRL": {"code": 356, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_RSHIFT": {"code": 357, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_RALT": {"code": 358, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSM_RGUI": {"code": 359, "groups": ["OneShot"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "CAPS_WORD": {"code": 360, "groups": ["TextToggle"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "REPEAT": {"code": 361, "groups": ["RepeatKey"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": true, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "LAYER_LOCK": {"code": 362, "groups": [], "comboAllowed": true, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": true, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": "Layer Lock funktioniert nur mit dem Verhalten \"Einzeltaste senden\"."},
  "ALT_REPEAT": {"code": 363, "groups": ["RepeatKey"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": true, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "DM_REC": {"code": 364, "groups": ["DynamicMacro"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine dynamischen Makros", "masterOnlyText": "Dynamische Makros (DM_REC, DM_PLAY, DM_SAVE) gelten", "comboKeyPressOnlyText": ""},
  "DM_PLAY": {"code": 365, "groups": ["DynamicMacro"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine dynamischen Makros", "masterOnlyText": "Dynamische Makros (DM_REC, DM_PLAY, DM_SAVE) gelten", "comboKeyPressOnlyText": ""},
  "LEADER": {"code": 366, "groups": ["Leader"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Leader", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "KEY_LOCK": {"code": 367, "groups": ["KeyLock"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Key Lock", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_0": {"code": 384, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_1": {"code": 385, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_2": {"code": 386, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_3": {"code": 387, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_4": {"code": 388, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_5": {"code": 389, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_6": {"code": 390, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "OSL_7": {"code": 391, "groups": ["Osl"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "keine One-Shot-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "HOST_1": {"code": 392, "groups": ["BleHost"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine BLE-Host-Slots", "masterOnlyText": "BLE-Host-Slots (HOST_1 .. HOST_3) gelten", "comboKeyPressOnlyText": ""},
  "HOST_2": {"code": 393, "groups": ["BleHost"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine BLE-Host-Slots", "masterOnlyText": "BLE-Host-Slots (HOST_1 .. HOST_3) gelten", "comboKeyPressOnlyText": ""},
  "HOST_3": {"code": 394, "groups": ["BleHost"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine BLE-Host-Slots", "masterOnlyText": "BLE-Host-Slots (HOST_1 .. HOST_3) gelten", "comboKeyPressOnlyText": ""},
  "SWAP_HANDS": {"code": 395, "groups": ["SwapHands"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Swap Hands", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "SENTENCE_CASE": {"code": 396, "groups": ["TextToggle"], "comboAllowed": true, "masterOnly": false, "leaderAborts": true, "repeatable": true, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": true, "comboDenyText": "", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "NUM_WORD": {"code": 397, "groups": ["NumWord"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Num Word", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_UP": {"code": 398, "groups": ["Tt"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tapping-Term-Tasten", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_DOWN": {"code": 399, "groups": ["Tt"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tapping-Term-Tasten", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "KEEP_AWAKE": {"code": 400, "groups": ["KeepAwake"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Keep-awake", "masterOnlyText": "Keep-awake (KEEP_AWAKE) gilt", "comboKeyPressOnlyText": ""},
  "DEEP_SLEEP": {"code": 401, "groups": ["DeepSleep"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Deep Sleep", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "CLEAR_STATE": {"code": 402, "groups": ["ClearState"], "comboAllowed": false, "masterOnly": false, "leaderAborts": true, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "kein Clear State", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_0": {"code": 403, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_1": {"code": 404, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_2": {"code": 405, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_3": {"code": 406, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_4": {"code": 407, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_5": {"code": 408, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_6": {"code": 409, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "TT_7": {"code": 410, "groups": ["TapToggle"], "comboAllowed": false, "masterOnly": false, "leaderAborts": false, "repeatable": false, "numWordKeeps": true, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine Tap-Toggle-Ebene", "masterOnlyText": "", "comboKeyPressOnlyText": ""},
  "DM_SAVE": {"code": 411, "groups": ["DynamicMacro"], "comboAllowed": false, "masterOnly": true, "leaderAborts": true, "repeatable": false, "numWordKeeps": false, "comboKeyPressOnly": false, "comboNoModifierHold": false, "comboDenyText": "keine dynamischen Makros", "masterOnlyText": "Dynamische Makros (DM_REC, DM_PLAY, DM_SAVE) gelten", "comboKeyPressOnlyText": ""}
};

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
  return m && m.comboKeyPressOnly ? (m.comboKeyPressOnlyText || "Diese Aktion funktioniert nur mit dem Verhalten \"Einzeltaste senden\".") : "";
}

export function actionComboNoModifierHold(code) {
  const m = actionMeta(code);
  return !!m && m.comboNoModifierHold;
}

export function isMediaCode(code) { return actionInGroup(code, "Media"); }
export function isMouseKeyCode(code) { return actionInGroup(code, "MouseKey"); }
export function isWheelCode(code) { return actionInGroup(code, "Wheel"); }
export function isMouseMoveCode(code) { return actionInGroup(code, "MouseMove"); }
export function isWheelPanCode(code) { return actionInGroup(code, "WheelPan"); }
export function isMouseSpeedCode(code) { return actionInGroup(code, "MouseSpeed"); }
export function isUmlautCode(code) { return actionInGroup(code, "Umlaut"); }
export function isOneShotCode(code) { return actionInGroup(code, "OneShot"); }
export function isTextToggleCode(code) { return actionInGroup(code, "TextToggle"); }
export function isRepeatKeyCode(code) { return actionInGroup(code, "RepeatKey"); }
export function isDynamicMacroCode(code) { return actionInGroup(code, "DynamicMacro"); }
export function isLeaderCode(code) { return actionInGroup(code, "Leader"); }
export function isKeyLockCode(code) { return actionInGroup(code, "KeyLock"); }
export function isOslCode(code) { return actionInGroup(code, "Osl"); }
export function isBleHostCode(code) { return actionInGroup(code, "BleHost"); }
export function isSwapHandsCode(code) { return actionInGroup(code, "SwapHands"); }
export function isNumWordCode(code) { return actionInGroup(code, "NumWord"); }
export function isTtCode(code) { return actionInGroup(code, "Tt"); }
export function isKeepAwakeCode(code) { return actionInGroup(code, "KeepAwake"); }
export function isDeepSleepCode(code) { return actionInGroup(code, "DeepSleep"); }
export function isClearStateCode(code) { return actionInGroup(code, "ClearState"); }
export function isTapToggleCode(code) { return actionInGroup(code, "TapToggle"); }
