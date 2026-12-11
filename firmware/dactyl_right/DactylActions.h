#pragma once
// GENERIERT von scripts/generate-actions.py aus firmware/dactyl_right/actions.json. Nicht von Hand aendern.
/*
 * DactylActions.h: Flags und Gruppen aller Aktionscodes (Combo erlaubt, nur Master, bricht Leader ab,
 * wiederholbar, laesst Num Word offen). Die Codewerte stehen in DactylCommon.h; die static_asserts unten
 * pruefen sie gegen die Tabelle. Wird am Ende von DactylCommon.h eingebunden.
 */
#include <stdint.h>

#define ACTION_FLAG_COMBO_DENIED 0x01
#define ACTION_FLAG_MASTER_ONLY 0x02
#define ACTION_FLAG_LEADER_ABORTS 0x04
#define ACTION_FLAG_REPEATABLE 0x08
#define ACTION_FLAG_NUM_WORD_KEEPS 0x10
#define ACTION_FLAG_COMBO_KEY_PRESS_ONLY 0x20
#define ACTION_FLAG_COMBO_NO_MODIFIER_HOLD 0x40

struct ActionRange {
  uint16_t first;
  uint16_t last;
  uint8_t flags;
};

static const ActionRange ACTION_RANGES[] = {
  {0x100, 0x107, 0x10},
  {0x110, 0x119, 0x10},
  {0x120, 0x12B, 0x08},
  {0x130, 0x134, 0x08},
  {0x135, 0x138, 0x01},
  {0x139, 0x13A, 0x08},
  {0x13B, 0x13C, 0x01},
  {0x140, 0x156, 0x0C},
  {0x160, 0x168, 0x4C},
  {0x169, 0x169, 0x64},
  {0x16A, 0x16A, 0x70},
  {0x16B, 0x16B, 0x64},
  {0x16C, 0x16D, 0x07},
  {0x16E, 0x16F, 0x05},
  {0x170, 0x17F, 0x0D},
  {0x180, 0x187, 0x51},
  {0x188, 0x18A, 0x07},
  {0x18B, 0x18B, 0x05},
  {0x18C, 0x18C, 0x4C},
  {0x18D, 0x18F, 0x15},
  {0x190, 0x190, 0x17},
  {0x191, 0x192, 0x15},
  {0x193, 0x19A, 0x11},
  {0x19B, 0x19B, 0x07},
};

// Flags der Aktion; 0 fuer jeden Code, den die Tabelle nicht kennt (Tastencodes, 0)
inline uint8_t actionFlags(uint16_t a) {
  for (const ActionRange &r : ACTION_RANGES) {
    if (a >= r.first && a <= r.last) return r.flags;
  }
  return 0;
}
inline bool actionComboAllowed(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_COMBO_DENIED) == 0; }
inline bool actionMasterOnly(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_MASTER_ONLY) != 0; }
inline bool actionLeaderAborts(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_LEADER_ABORTS) != 0; }
inline bool actionRepeatable(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_REPEATABLE) != 0; }
inline bool actionNumWordKeeps(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_NUM_WORD_KEEPS) != 0; }
// Combo mit einem anderen Verhalten als KEY_PRESS (MODIFIER_HOLD, LAYER_TOGGLE) ist fuer die Aktion nicht erlaubt
inline bool actionComboKeyPressOnly(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_COMBO_KEY_PRESS_ONLY) != 0; }
// Combo mit MODIFIER_HOLD haelt einen Code 1..255; die Aktion sendet dort nichts
inline bool actionComboNoModifierHold(uint16_t a) { return (actionFlags(a) & ACTION_FLAG_COMBO_NO_MODIFIER_HOLD) != 0; }

// Gruppen: is<Gruppe>Action(a) ist true fuer jeden Code der Gruppe
inline bool isMediaAction(uint16_t a) { return (a >= 0x120 && a <= 0x12B); }
inline bool isMouseKeyAction(uint16_t a) { return (a >= 0x130 && a <= 0x134) || (a >= 0x139 && a <= 0x13A); }
inline bool isWheelAction(uint16_t a) { return (a >= 0x133 && a <= 0x134) || (a >= 0x139 && a <= 0x13A); }
inline bool isMouseMoveAction(uint16_t a) { return (a >= 0x135 && a <= 0x138) || (a >= 0x13B && a <= 0x13C); }
inline bool isWheelPanAction(uint16_t a) { return (a >= 0x139 && a <= 0x13A); }
inline bool isMouseSpeedAction(uint16_t a) { return (a >= 0x13B && a <= 0x13C); }
inline bool isKeyPairAction(uint16_t a) { return (a >= 0x140 && a <= 0x14F); }
inline bool isUmlautAction(uint16_t a) { return (a >= 0x150 && a <= 0x156); }
inline bool isOneShotAction(uint16_t a) { return (a >= 0x160 && a <= 0x167); }
inline bool isTextToggleAction(uint16_t a) { return a == 0x168 || a == 0x18C; }
inline bool isRepeatKeyAction(uint16_t a) { return a == 0x169 || a == 0x16B; }
inline bool isDynamicMacroAction(uint16_t a) { return (a >= 0x16C && a <= 0x16D) || a == 0x19B; }
inline bool isLeaderAction(uint16_t a) { return a == 0x16E; }
inline bool isKeyLockAction(uint16_t a) { return a == 0x16F; }
inline bool isMacroAction(uint16_t a) { return (a >= 0x170 && a <= 0x17F); }
inline bool isOslAction(uint16_t a) { return (a >= 0x180 && a <= 0x187); }
inline bool isBleHostAction(uint16_t a) { return (a >= 0x188 && a <= 0x18A); }
inline bool isSwapHandsAction(uint16_t a) { return a == 0x18B; }
inline bool isNumWordAction(uint16_t a) { return a == 0x18D; }
inline bool isTtAction(uint16_t a) { return (a >= 0x18E && a <= 0x18F); }
inline bool isKeepAwakeAction(uint16_t a) { return a == 0x190; }
inline bool isDeepSleepAction(uint16_t a) { return a == 0x191; }
inline bool isClearStateAction(uint16_t a) { return a == 0x192; }
inline bool isTapToggleAction(uint16_t a) { return (a >= 0x193 && a <= 0x19A); }

// Die Codewerte in DactylCommon.h muessen mit der Tabelle uebereinstimmen
static_assert(ACT_MO_0 == 0x100, "ACT_MO_0 weicht von actions.json ab");
static_assert(ACT_MO_1 == 0x101, "ACT_MO_1 weicht von actions.json ab");
static_assert(ACT_MO_2 == 0x102, "ACT_MO_2 weicht von actions.json ab");
static_assert(ACT_MO_3 == 0x103, "ACT_MO_3 weicht von actions.json ab");
static_assert(ACT_MO_4 == 0x104, "ACT_MO_4 weicht von actions.json ab");
static_assert(ACT_MO_5 == 0x105, "ACT_MO_5 weicht von actions.json ab");
static_assert(ACT_MO_6 == 0x106, "ACT_MO_6 weicht von actions.json ab");
static_assert(ACT_MO_7 == 0x107, "ACT_MO_7 weicht von actions.json ab");
static_assert(ACT_TG_0 == 0x110, "ACT_TG_0 weicht von actions.json ab");
static_assert(ACT_TG_1 == 0x111, "ACT_TG_1 weicht von actions.json ab");
static_assert(ACT_TG_2 == 0x112, "ACT_TG_2 weicht von actions.json ab");
static_assert(ACT_TG_3 == 0x113, "ACT_TG_3 weicht von actions.json ab");
static_assert(ACT_TG_4 == 0x114, "ACT_TG_4 weicht von actions.json ab");
static_assert(ACT_TG_5 == 0x115, "ACT_TG_5 weicht von actions.json ab");
static_assert(ACT_TG_6 == 0x116, "ACT_TG_6 weicht von actions.json ab");
static_assert(ACT_TG_7 == 0x117, "ACT_TG_7 weicht von actions.json ab");
static_assert(ACT_LAYER_UP == 0x118, "ACT_LAYER_UP weicht von actions.json ab");
static_assert(ACT_LAYER_DOWN == 0x119, "ACT_LAYER_DOWN weicht von actions.json ab");
static_assert(ACT_MEDIA_PLAY_PAUSE == 0x120, "ACT_MEDIA_PLAY_PAUSE weicht von actions.json ab");
static_assert(ACT_MEDIA_MUTE == 0x121, "ACT_MEDIA_MUTE weicht von actions.json ab");
static_assert(ACT_MEDIA_VOLUME_UP == 0x122, "ACT_MEDIA_VOLUME_UP weicht von actions.json ab");
static_assert(ACT_MEDIA_VOLUME_DOWN == 0x123, "ACT_MEDIA_VOLUME_DOWN weicht von actions.json ab");
static_assert(ACT_MEDIA_NEXT_TRACK == 0x124, "ACT_MEDIA_NEXT_TRACK weicht von actions.json ab");
static_assert(ACT_MEDIA_PREVIOUS_TRACK == 0x125, "ACT_MEDIA_PREVIOUS_TRACK weicht von actions.json ab");
static_assert(ACT_MEDIA_STOP == 0x126, "ACT_MEDIA_STOP weicht von actions.json ab");
static_assert(ACT_MAC_GLOBE == 0x127, "ACT_MAC_GLOBE weicht von actions.json ab");
static_assert(ACT_MEDIA_BRIGHTNESS_UP == 0x128, "ACT_MEDIA_BRIGHTNESS_UP weicht von actions.json ab");
static_assert(ACT_MEDIA_BRIGHTNESS_DOWN == 0x129, "ACT_MEDIA_BRIGHTNESS_DOWN weicht von actions.json ab");
static_assert(ACT_MEDIA_MISSION_CONTROL == 0x12A, "ACT_MEDIA_MISSION_CONTROL weicht von actions.json ab");
static_assert(ACT_MEDIA_LAUNCHPAD == 0x12B, "ACT_MEDIA_LAUNCHPAD weicht von actions.json ab");
static_assert(ACT_MOUSE_LEFT == 0x130, "ACT_MOUSE_LEFT weicht von actions.json ab");
static_assert(ACT_MOUSE_RIGHT == 0x131, "ACT_MOUSE_RIGHT weicht von actions.json ab");
static_assert(ACT_MOUSE_MIDDLE == 0x132, "ACT_MOUSE_MIDDLE weicht von actions.json ab");
static_assert(ACT_MOUSE_WHEEL_UP == 0x133, "ACT_MOUSE_WHEEL_UP weicht von actions.json ab");
static_assert(ACT_MOUSE_WHEEL_DOWN == 0x134, "ACT_MOUSE_WHEEL_DOWN weicht von actions.json ab");
static_assert(ACT_MOUSE_UP == 0x135, "ACT_MOUSE_UP weicht von actions.json ab");
static_assert(ACT_MOUSE_DOWN == 0x136, "ACT_MOUSE_DOWN weicht von actions.json ab");
static_assert(ACT_MOUSE_LEFT_MOVE == 0x137, "ACT_MOUSE_LEFT_MOVE weicht von actions.json ab");
static_assert(ACT_MOUSE_RIGHT_MOVE == 0x138, "ACT_MOUSE_RIGHT_MOVE weicht von actions.json ab");
static_assert(ACT_MOUSE_WHEEL_LEFT == 0x139, "ACT_MOUSE_WHEEL_LEFT weicht von actions.json ab");
static_assert(ACT_MOUSE_WHEEL_RIGHT == 0x13A, "ACT_MOUSE_WHEEL_RIGHT weicht von actions.json ab");
static_assert(ACT_MOUSE_SLOW == 0x13B, "ACT_MOUSE_SLOW weicht von actions.json ab");
static_assert(ACT_MOUSE_FAST == 0x13C, "ACT_MOUSE_FAST weicht von actions.json ab");
static_assert(ACT_KEY_PAIR_BASE == 0x140, "ACT_KEY_PAIR_BASE weicht von actions.json ab");
static_assert(MAX_KEY_PAIRS == 16, "MAX_KEY_PAIRS weicht von actions.json ab");
static_assert(ACT_UMLAUT_AE == 0x150, "ACT_UMLAUT_AE weicht von actions.json ab");
static_assert(ACT_UMLAUT_BASE == 0x150, "ACT_UMLAUT_BASE weicht von actions.json ab");
static_assert(ACT_UMLAUT_OE == 0x151, "ACT_UMLAUT_OE weicht von actions.json ab");
static_assert(ACT_UMLAUT_UE == 0x152, "ACT_UMLAUT_UE weicht von actions.json ab");
static_assert(ACT_UMLAUT_AE_UPPER == 0x153, "ACT_UMLAUT_AE_UPPER weicht von actions.json ab");
static_assert(ACT_UMLAUT_OE_UPPER == 0x154, "ACT_UMLAUT_OE_UPPER weicht von actions.json ab");
static_assert(ACT_UMLAUT_UE_UPPER == 0x155, "ACT_UMLAUT_UE_UPPER weicht von actions.json ab");
static_assert(ACT_UMLAUT_SZ == 0x156, "ACT_UMLAUT_SZ weicht von actions.json ab");
static_assert(ACT_OSM_LCTRL == 0x160, "ACT_OSM_LCTRL weicht von actions.json ab");
static_assert(ACT_ONE_SHOT_BASE == 0x160, "ACT_ONE_SHOT_BASE weicht von actions.json ab");
static_assert(ACT_OSM_LSHIFT == 0x161, "ACT_OSM_LSHIFT weicht von actions.json ab");
static_assert(ACT_OSM_LALT == 0x162, "ACT_OSM_LALT weicht von actions.json ab");
static_assert(ACT_OSM_LGUI == 0x163, "ACT_OSM_LGUI weicht von actions.json ab");
static_assert(ACT_OSM_RCTRL == 0x164, "ACT_OSM_RCTRL weicht von actions.json ab");
static_assert(ACT_OSM_RSHIFT == 0x165, "ACT_OSM_RSHIFT weicht von actions.json ab");
static_assert(ACT_OSM_RALT == 0x166, "ACT_OSM_RALT weicht von actions.json ab");
static_assert(ACT_OSM_RGUI == 0x167, "ACT_OSM_RGUI weicht von actions.json ab");
static_assert(ACT_CAPS_WORD == 0x168, "ACT_CAPS_WORD weicht von actions.json ab");
static_assert(ACT_REPEAT == 0x169, "ACT_REPEAT weicht von actions.json ab");
static_assert(ACT_LAYER_LOCK == 0x16A, "ACT_LAYER_LOCK weicht von actions.json ab");
static_assert(ACT_ALT_REPEAT == 0x16B, "ACT_ALT_REPEAT weicht von actions.json ab");
static_assert(ACT_DM_REC == 0x16C, "ACT_DM_REC weicht von actions.json ab");
static_assert(ACT_DM_PLAY == 0x16D, "ACT_DM_PLAY weicht von actions.json ab");
static_assert(ACT_LEADER == 0x16E, "ACT_LEADER weicht von actions.json ab");
static_assert(ACT_KEY_LOCK == 0x16F, "ACT_KEY_LOCK weicht von actions.json ab");
static_assert(ACT_MACRO_BASE == 0x170, "ACT_MACRO_BASE weicht von actions.json ab");
static_assert(MAX_MACROS == 16, "MAX_MACROS weicht von actions.json ab");
static_assert(ACT_OSL_BASE == 0x180, "ACT_OSL_BASE weicht von actions.json ab");
static_assert(NUM_OSL_ACTIONS == 8, "NUM_OSL_ACTIONS weicht von actions.json ab");
static_assert(ACT_HOST_BASE == 0x188, "ACT_HOST_BASE weicht von actions.json ab");
static_assert(NUM_HOST_ACTIONS == 3, "NUM_HOST_ACTIONS weicht von actions.json ab");
static_assert(ACT_SWAP_HANDS == 0x18B, "ACT_SWAP_HANDS weicht von actions.json ab");
static_assert(ACT_SENTENCE_CASE == 0x18C, "ACT_SENTENCE_CASE weicht von actions.json ab");
static_assert(ACT_NUM_WORD == 0x18D, "ACT_NUM_WORD weicht von actions.json ab");
static_assert(ACT_TT_UP == 0x18E, "ACT_TT_UP weicht von actions.json ab");
static_assert(ACT_TT_DOWN == 0x18F, "ACT_TT_DOWN weicht von actions.json ab");
static_assert(ACT_KEEP_AWAKE == 0x190, "ACT_KEEP_AWAKE weicht von actions.json ab");
static_assert(ACT_DEEP_SLEEP == 0x191, "ACT_DEEP_SLEEP weicht von actions.json ab");
static_assert(ACT_CLEAR_STATE == 0x192, "ACT_CLEAR_STATE weicht von actions.json ab");
static_assert(ACT_TT_BASE == 0x193, "ACT_TT_BASE weicht von actions.json ab");
static_assert(NUM_TT_ACTIONS == 8, "NUM_TT_ACTIONS weicht von actions.json ab");
static_assert(ACT_DM_SAVE == 0x19B, "ACT_DM_SAVE weicht von actions.json ab");
