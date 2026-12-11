#include "test_logic_common.h"


// -----------------------------------------------------------------------------
// Test 13: Transparente Taste mit Halte-Aktion fällt auf Layer 0 zurück
// -----------------------------------------------------------------------------
TEST(test_resolve_key_actions_fallback) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  HOLDMAP[0][1][1] = KEY_LEFT_SHIFT;
  uint16_t tap, hold;
  resolveKeyActions(2, 1, 1, tap, hold);
  assert(tap == 'u' && hold == KEY_LEFT_SHIFT);

  // Nur Halte-Aktion ohne Tap verhält sich wie eine normale Taste
  HOLDMAP[3][1][1] = KEY_LEFT_ALT;
  resolveKeyActions(3, 1, 1, tap, hold);
  assert(tap == KEY_LEFT_ALT && hold == 0);
}

// ---- Aktionstabelle (actions.json -> DactylActions.h) ----
// Die Tabelle: sortiert, ohne Überlappung (jeder Code gehört höchstens einem Bereich)
TEST(test_action_ranges_are_sorted_and_unique) {
  const size_t n = sizeof(ACTION_RANGES) / sizeof(ACTION_RANGES[0]);
  assert(n > 10);
  for (size_t i = 0; i < n; i++) {
    assert(ACTION_RANGES[i].first <= ACTION_RANGES[i].last);
    assert(ACTION_RANGES[i].first >= 0x100);
    if (i > 0) assert(ACTION_RANGES[i].first > ACTION_RANGES[i - 1].last);
  }
  assert(actionFlags(0) == 0 && actionFlags('a') == 0 && actionFlags(KEY_LEFT_SHIFT) == 0 && actionFlags(0x1FF) == 0 && actionFlags(0xFFFF) == 0);
}

// Die Regeln aus den Flags gleichen für jeden Code 0..0x1FF einer unabhängigen Liste (Stand vor der Tabelle)
TEST(test_action_flags_match_the_independent_rules) {
  for (uint16_t a = 0; a < 0x200; a++) {
    bool noCombo = (a >= ACT_MACRO_BASE && a < ACT_MACRO_BASE + MAX_MACROS) || a == ACT_DM_REC || a == ACT_DM_PLAY || a == ACT_DM_SAVE ||
                   (a >= ACT_MOUSE_UP && a <= ACT_MOUSE_RIGHT_MOVE) || a == ACT_MOUSE_SLOW || a == ACT_MOUSE_FAST ||
                   (a >= ACT_OSL_BASE && a < ACT_OSL_BASE + NUM_OSL_ACTIONS) || (a >= ACT_TT_BASE && a < ACT_TT_BASE + NUM_TT_ACTIONS) ||
                   a == ACT_LEADER || a == ACT_KEY_LOCK || a == ACT_SWAP_HANDS || a == ACT_NUM_WORD || a == ACT_TT_UP || a == ACT_TT_DOWN ||
                   a == ACT_KEEP_AWAKE || a == ACT_DEEP_SLEEP || a == ACT_CLEAR_STATE || (a >= ACT_HOST_BASE && a < ACT_HOST_BASE + NUM_HOST_ACTIONS);
    assert(actionComboAllowed(a) == !noCombo);
    bool master = a == ACT_DM_REC || a == ACT_DM_PLAY || a == ACT_DM_SAVE || a == ACT_KEEP_AWAKE || (a >= ACT_HOST_BASE && a < ACT_HOST_BASE + NUM_HOST_ACTIONS);
    assert(actionMasterOnly(a) == master);
    bool leader = (a >= ACT_KEY_PAIR_BASE && a < ACT_KEY_PAIR_BASE + MAX_KEY_PAIRS) || (a >= ACT_MACRO_BASE && a < ACT_MACRO_BASE + MAX_MACROS) ||
                  (a >= ACT_UMLAUT_BASE && a < ACT_UMLAUT_BASE + NUM_UMLAUT_ACTIONS) || a == ACT_REPEAT || a == ACT_ALT_REPEAT ||
                  a == ACT_DM_REC || a == ACT_DM_PLAY || a == ACT_DM_SAVE || (a >= ACT_ONE_SHOT_BASE && a < ACT_ONE_SHOT_BASE + NUM_ONE_SHOT_ACTIONS) ||
                  a == ACT_CAPS_WORD || a == ACT_SENTENCE_CASE || a == ACT_LEADER || a == ACT_KEY_LOCK || a == ACT_SWAP_HANDS || a == ACT_NUM_WORD ||
                  a == ACT_TT_UP || a == ACT_TT_DOWN || a == ACT_KEEP_AWAKE || a == ACT_DEEP_SLEEP || a == ACT_CLEAR_STATE ||
                  (a >= ACT_HOST_BASE && a < ACT_HOST_BASE + NUM_HOST_ACTIONS);
    assert(actionLeaderAborts(a) == leader);
    bool keeps = (a >= ACT_MO_0 && a <= ACT_MO_7) || (a >= ACT_TG_0 && a <= ACT_LAYER_DOWN) || (a >= ACT_TT_BASE && a < ACT_TT_BASE + NUM_TT_ACTIONS) || a == ACT_LAYER_LOCK ||
                 (a >= ACT_OSL_BASE && a < ACT_OSL_BASE + NUM_OSL_ACTIONS) || a == ACT_NUM_WORD || a == ACT_TT_UP || a == ACT_TT_DOWN ||
                 a == ACT_KEEP_AWAKE || a == ACT_DEEP_SLEEP || a == ACT_CLEAR_STATE;
    assert(actionNumWordKeeps(a) == keeps);
    if (a >= 0x100) assert(isNumWordKeepAction(a) == (keeps || (a >= ACT_MO_BASE && a <= ACT_LAYER_DOWN)));   // darunter entscheiden Ziffern, Zahlzeichen und Modifier
    bool rep = (a >= ACT_MEDIA_FIRST && a <= ACT_MEDIA_LAST) || (a >= ACT_MOUSE_LEFT && a <= ACT_MOUSE_WHEEL_DOWN) || a == ACT_MOUSE_WHEEL_LEFT ||
               a == ACT_MOUSE_WHEEL_RIGHT || (a >= ACT_KEY_PAIR_BASE && a < ACT_KEY_PAIR_BASE + MAX_KEY_PAIRS) ||
               (a >= ACT_MACRO_BASE && a < ACT_MACRO_BASE + MAX_MACROS) || (a >= ACT_UMLAUT_BASE && a < ACT_UMLAUT_BASE + NUM_UMLAUT_ACTIONS) ||
               (a >= ACT_ONE_SHOT_BASE && a < ACT_ONE_SHOT_BASE + NUM_ONE_SHOT_ACTIONS) || a == ACT_CAPS_WORD || a == ACT_SENTENCE_CASE;
    assert(actionRepeatable(a) == rep);
    if (a >= 0x100) assert(isRepeatableAction(a) == rep);
  }
}

// Die Gruppen-Helfer decken genau ihren Bereich ab
TEST(test_action_group_helpers_cover_their_ranges) {
  for (uint16_t a = 0; a < 0x200; a++) {
    assert(isMediaAction(a) == (a >= 0x120 && a <= 0x12B));
    assert(isMouseKeyAction(a) == ((a >= 0x130 && a <= 0x134) || a == 0x139 || a == 0x13A));
    assert(isWheelAction(a) == (a == 0x133 || a == 0x134 || a == 0x139 || a == 0x13A));
    assert(isWheelPanAction(a) == (a == 0x139 || a == 0x13A));
    assert(isMouseMoveAction(a) == ((a >= 0x135 && a <= 0x138) || a == 0x13B || a == 0x13C));
    assert(isMouseSpeedAction(a) == (a == 0x13B || a == 0x13C));
    assert(isKeyPairAction(a) == (a >= 0x140 && a < 0x150));
    assert(isUmlautAction(a) == (a >= 0x150 && a <= 0x156));
    assert(isOneShotAction(a) == (a >= 0x160 && a <= 0x167));
    assert(isTextToggleAction(a) == (a == 0x168 || a == 0x18C));
    assert(isRepeatKeyAction(a) == (a == 0x169 || a == 0x16B));
    assert(isDynamicMacroAction(a) == (a == 0x16C || a == 0x16D || a == 0x19B));
    assert(isMacroAction(a) == (a >= 0x170 && a <= 0x17F));
    assert(isOslAction(a) == (a >= 0x180 && a <= 0x187));
    assert(isBleHostAction(a) == (a >= 0x188 && a <= 0x18A));
    assert(isTtAction(a) == (a == 0x18E || a == 0x18F));
    assert(isKeepAwakeAction(a) == (a == 0x190));
    assert(isDeepSleepAction(a) == (a == 0x191));
    assert(isClearStateAction(a) == (a == 0x192));
    assert(isTapToggleAction(a) == (a >= 0x193 && a <= 0x19A));
  }
}

#include "test_logic_main.h"
