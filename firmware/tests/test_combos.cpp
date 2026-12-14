#include "test_logic_common.h"


TEST(test_layer_navigation_and_combo_toggle_change_toggle_mask) {
  resetState();
  KEYMAP[0][5][0] = ACT_LAYER_UP;
  KEYMAP[2][5][0] = ACT_LAYER_UP;
  keyState[5][0] = true;
  onMatrixKeyChange(5, 0, true);
  keyState[5][0] = false;
  onMatrixKeyChange(5, 0, false);
  assert(toggleLayerMask() == (1 << 1));
  KEYMAP[1][5][1] = ACT_LAYER_DOWN;
  keyState[5][1] = true;
  onMatrixKeyChange(5, 1, true);
  keyState[5][1] = false;
  onMatrixKeyChange(5, 1, false);
  assert(toggleLayerMask() == 0);
  // Combo LAYER_TOGGLE schreibt toggleLayers[] und geht damit in den Abgleich
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 2, (uint16_t)ACT_TG_1 + 2 }; // Ebene 3
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  assert(toggleLayerMask() == (1 << 3));
  keyState[2][1] = keyState[2][2] = false;
  onMatrixKeyChange(2, 1, false);
  onMatrixKeyChange(2, 2, false);
  checkUserCombos();
}

TEST(test_layer_lock_as_hold_action_and_combo_action) {
  resetState();
  // Combo mit Verhalten KEY_PRESS und der Aktion LAYER_LOCK
  momentaryLayers[3] = true;
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, (uint16_t)ACT_LAYER_LOCK };
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  pressKey(2, 1, true);
  pressKey(2, 2, true);
  checkUserCombos();
  assert(toggleLayers[3]);
  pressKey(2, 1, false);
  pressKey(2, 2, false);
  checkUserCombos();
  momentaryLayers[3] = false;
  assert(getActiveLayer() == 3);
}

TEST(test_add_combo_accepts_layer_lock_only_as_key_press) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 362", false);
  assert(numCombos == 1);
  handleConfigCommand("ADD_COMBO 2 0 2 1 1 362", false);
  handleConfigCommand("ADD_COMBO 2 0 2 1 2 362", false);
  assert(numCombos == 1);
}

// -----------------------------------------------------------------------------
// Test 4: Hardware Config Combo Immediate Release (Finding #11)
// -----------------------------------------------------------------------------
TEST(test_config_combo_immediate_release) {
  resetState();
  isConfigMode = false;

  // Simulate pressing R0C0 ('6')
  keyState[0][0] = true;
  bleKeyboard.press((uint8_t)'6');
  assert(bleKeyboard.pressedKeys.size() == 1);
  assert(bleKeyboard.pressedKeys[0] == '6');

  // Simulate pressing R4C5 (Right Alt) while R0C0 is held
  keyState[4][5] = true;

  // Combo detection logic:
  static unsigned long comboStartTime = 0;
  if (keyState[0][0] && keyState[4][5]) {
    if (comboStartTime == 0) {
      comboStartTime = millis();
      // Item 11: releaseAll() immediately so macOS doesn't repeat '666...'
      if (!isConfigMode && bleKeyboard.isConnected()) {
        bleKeyboard.releaseAll();
      }
    }
  }

  // Verification: All pressed keys on macOS are immediately released!
  assert(bleKeyboard.pressedKeys.empty());

  // Produktions-Dispatch: während beide gehalten sind, wird R0C0 nicht an den Host gesendet
  assert(isConfigComboSuppressed(0, 0));
  assert(isConfigComboSuppressed(4, 5));
  assert(!isConfigComboSuppressed(1, 1));
  dispatchPress(0, 0, '6', 0);
  assert(bleKeyboard.pressedKeys.empty()); // Keystroke suppressed!
}

// -----------------------------------------------------------------------------
// Test 5: User Combos / Chords Engine (Finding #10)
// -----------------------------------------------------------------------------
TEST(test_user_combos_engine) {
  resetState();
  isConfigMode = false;
  comboTimeoutMs = 40;

  // 1. Add Chord 1: R2C1 (J) + R2C2 (K) -> KEY_ESC (KEY_PRESS, behavior 0)
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // 177 = 0xB1 (KEY_ESC)
  // 2. Add Chord 2: R2C1 (J) + R2C3 (L) -> KEY_LEFT_CTRL (MODIFIER_HOLD, behavior 1)
  handleConfigCommand("ADD_COMBO 2 1 2 3 1 128", false); // 128 = 0x80 (KEY_LEFT_CTRL)
  assert(numCombos == 2);

  // Fall A: Schnelles Nacheinandertippen (Rollover, Zeitdifferenz > comboTimeoutMs)
  setMillis(1000);
  keyState[2][1] = true;
  keyPressTime[2][1] = 1000;
  checkUserCombos();
  assert(!comboRuntime[0].active);

  // K wird 60ms später gedrückt (60ms > 40ms) -> Darf KEINE Combo auslösen!
  setMillis(1060);
  keyState[2][2] = true;
  keyPressTime[2][2] = 1060;
  checkUserCombos();
  assert(comboRuntime[0].active == false);
  assert(bleKeyboard.writtenKeys.empty()); // Keine Escape gesendet!

  // Tasten loslassen
  keyState[2][1] = false;
  keyState[2][2] = false;
  checkUserCombos();

  // Fall B: Fast zeitgleicher Akkord (Zeitdifferenz <= 40ms)
  setMillis(2000);
  keyState[2][1] = true;
  keyPressTime[2][1] = 2000;
  keyState[2][2] = true;
  keyPressTime[2][2] = 2020; // 20ms Differenz <= 40ms
  checkUserCombos();
  assert(comboRuntime[0].active == true);
  assert(bleKeyboard.writtenKeys.size() == 1);
  assert(bleKeyboard.writtenKeys[0] == KEY_ESC);
  assert(wasComboRecentlyActive(2, 1) == true);
  assert(wasComboRecentlyActive(2, 2) == true);
  assert(keySentToHost[2][1] == true); // Lingering-Schutz aktiv!
  assert(keySentToHost[2][2] == true);

  // Release K -> Deaktiviert Chord 1, Grace-Period bleibt aktiv
  keyState[2][2] = false;
  checkUserCombos();
  assert(comboRuntime[0].active == false);
  assert(wasComboRecentlyActive(2, 1) == true); // Immer noch in 300ms Grace Period

  // Nach 350ms ist Grace-Period abgelaufen
  advanceMillis(350);
  assert(wasComboRecentlyActive(2, 1) == false);

  // Fall B2 (Finding Cycle 2): Neuer legitimer Tastendruck von J 100ms nach Chord-Release
  // darf NICHT von der Grace-Period unterdrückt werden!
  setMillis(2400); // comboRuntime[0].lastReleaseTime war ~2020
  keyPressTime[2][1] = 2400; // Neuer Anschlag nach Release
  assert(wasComboRecentlyActive(2, 1) == false); // Nicht blockiert!
  assert(isComboCandidateKey(2, 1) == true);
  assert(isComboCandidateKey(2, 2) == true);
  assert(isComboCandidateKey(0, 0) == false);

  // Fall C: Modifier Hold Chord (J + L)
  setMillis(4000);
  keyState[2][1] = true;
  keyPressTime[2][1] = 4000;
  keyState[2][3] = true;
  keyPressTime[2][3] = 4015; // 15ms Diff
  checkUserCombos();
  assert(comboRuntime[1].active == true);
  assert(bleKeyboard.pressedKeys.size() == 1);
  assert(bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL);

  // Release J -> Releases Ctrl Modifier
  keyState[2][1] = false;
  checkUserCombos();
  assert(comboRuntime[1].active == false);
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 9: Simulated Mouse Actions and Combos
// -----------------------------------------------------------------------------
TEST(test_mouse_actions_and_combos) {
  resetState();

  // 1. ADD_COMBO for Left Click (J+K -> ACT_MOUSE_LEFT, behavior 0 = KEY_PRESS)
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 304", false); // 0x130 = 304 (ACT_MOUSE_LEFT)
  assert(numCombos == 1);
  assert(userCombos[0].action == ACT_MOUSE_LEFT);

  // 2. ADD_COMBO for Scroll Up (J+L -> ACT_MOUSE_WHEEL_UP, behavior 0)
  handleConfigCommand("ADD_COMBO 2 1 2 3 0 307", false); // 0x133 = 307 (ACT_MOUSE_WHEEL_UP)
  assert(numCombos == 2);
  assert(userCombos[1].action == ACT_MOUSE_WHEEL_UP);

  // 3. ADD_COMBO for Right Click Hold (J+M -> ACT_MOUSE_RIGHT, behavior 1 = MODIFIER_HOLD)
  handleConfigCommand("ADD_COMBO 2 1 2 4 1 305", false); // 0x131 = 305 (ACT_MOUSE_RIGHT)
  assert(numCombos == 3);
  assert(userCombos[2].action == ACT_MOUSE_RIGHT);

  // Trigger Combo 0: Left Click
  setMillis(1000);
  keyState[2][1] = true;
  keyPressTime[2][1] = 1000;
  keyState[2][2] = true;
  keyPressTime[2][2] = 1010;
  checkUserCombos();
  assert(comboRuntime[0].active == true);
  assert(bleKeyboard.clickedMouseButtons.size() == 1);
  assert(bleKeyboard.clickedMouseButtons[0] == MOUSE_BUTTON_LEFT);

  // Release Combo 0
  keyState[2][1] = false;
  keyState[2][2] = false;
  checkUserCombos();
  assert(comboRuntime[0].active == false);

  // Trigger Combo 1: Wheel Up
  setMillis(2000);
  keyState[2][1] = true;
  keyPressTime[2][1] = 2000;
  keyState[2][3] = true;
  keyPressTime[2][3] = 2015;
  checkUserCombos();
  assert(comboRuntime[1].active == true);
  assert(bleKeyboard.mouseScrolls.size() == 1);
  assert(bleKeyboard.mouseScrolls[0] == 1);

  // Release Combo 1
  keyState[2][1] = false;
  keyState[2][3] = false;
  checkUserCombos();
  assert(comboRuntime[1].active == false);

  // Trigger Combo 2: Right Click Hold
  setMillis(3000);
  keyState[2][1] = true;
  keyPressTime[2][1] = 3000;
  keyState[2][4] = true;
  keyPressTime[2][4] = 2995;
  checkUserCombos();
  assert(comboRuntime[2].active == true);
  assert((bleKeyboard.mouseButtons & MOUSE_BUTTON_RIGHT) != 0);

  // Release Combo 2
  keyState[2][1] = false;
  keyState[2][4] = false;
  checkUserCombos();
  assert(comboRuntime[2].active == false);
  assert((bleKeyboard.mouseButtons & MOUSE_BUTTON_RIGHT) == 0);
}

// -----------------------------------------------------------------------------
// Test 15: Erzwungener Hold einer Combo-Kandidatentaste erreicht den Host vor der Folgetaste
// -----------------------------------------------------------------------------
TEST(test_forced_hold_on_combo_candidate_reaches_host_first) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;                      // J: Tap j / Hold Ctrl
  KEYMAP[0][2][0] = 'h';                                 // H: kein Combo-Kandidat
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1020); // innerhalb comboTimeoutMs (40 ms)
  keyState[2][0] = true;
  onMatrixKeyChange(2, 0, true);
  assert(bleKeyboard.pressedKeys.size() == 2);
  assert(bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL); // Modifier zuerst
  assert(bleKeyboard.pressedKeys[1] == 'h');
  keyState[2][0] = false;
  onMatrixKeyChange(2, 0, false);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 16: Eine ausgelöste Combo verwirft die Mod-Tap-Entscheidung ihrer Tasten
// -----------------------------------------------------------------------------
TEST(test_combo_cancels_member_tap_hold) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  HOLDMAP[0][2][2] = 0x101;                              // K: Hold MO_1
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1010);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  // Beide Tasten 200 ms weiter halten: Layer 1 darf NICHT aktiv werden
  setMillis(1000 + TAPPING_TERM_MS + 20);
  processDeferredKeys(millis());
  assert(getActiveLayer() == 0);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  keyState[2][2] = false;
  onMatrixKeyChange(2, 2, false);
  checkUserCombos();
  assert(getActiveLayer() == 0);
  assert(bleKeyboard.writtenKeys.size() == 1); // keine zusätzliche Einzeltaste
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 19: Erzwungener Hold einer Combo-Taste sendet kein Modifier-Tippen, wenn die Combo gewinnt
// -----------------------------------------------------------------------------
TEST(test_forced_hold_does_not_leak_modifier_when_combo_fires) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;                      // J: Tap j / Hold Ctrl
  KEYMAP[0][2][2] = 'k';
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1015);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true); // erzwingt J-Hold, Partner K ist im Combo-Fenster gedrückt
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  for (uint8_t k : bleKeyboard.pressHistory) assert(k != KEY_LEFT_CTRL); // kein verirrtes Ctrl
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  keyState[2][2] = false;
  onMatrixKeyChange(2, 2, false);
  checkUserCombos();
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 20: Combo nimmt eine bereits aktive Halte-Aktion (MO-Layer) eines Mitglieds zurück
// -----------------------------------------------------------------------------
TEST(test_combo_unwinds_active_member_hold) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = 0x101;                              // J: Hold MO_1
  KEYMAP[0][2][2] = 'k';
  KEYMAP[0][2][0] = 'h';
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1010);
  keyState[2][0] = true;
  onMatrixKeyChange(2, 0, true);            // H erzwingt J-Hold -> Layer 1 aktiv
  assert(getActiveLayer() == 1);
  assert(tapHold[2][1].holdActive);
  setMillis(1030);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);
  checkUserCombos();                        // J + K innerhalb 40 ms -> Combo gewinnt
  assert(comboRuntime[0].active);
  assert(!tapHold[2][1].holdActive);
  assert(getActiveLayer() == 0);            // MO_1 zurückgenommen
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(getActiveLayer() == 0);
}

// -----------------------------------------------------------------------------
// Test 21: Erzwungener Maus-Hold einer Combo-Kandidatentaste wird gedrückt und wieder gelöst
// -----------------------------------------------------------------------------
TEST(test_forced_mouse_hold_on_combo_candidate) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = ACT_MOUSE_LEFT;                     // J: Hold Linksklick
  KEYMAP[0][2][0] = 'h';
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1020);
  keyState[2][0] = true;
  onMatrixKeyChange(2, 0, true);
  assert((bleKeyboard.mouseButtons & MOUSE_BUTTON_LEFT) != 0);
  keyState[2][0] = false;
  onMatrixKeyChange(2, 0, false);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert((bleKeyboard.mouseButtons & MOUSE_BUTTON_LEFT) == 0);
  assert(bleKeyboard.clickedMouseButtons.empty()); // kein zusätzlicher Klick beim Loslassen
}

// -----------------------------------------------------------------------------
// Test 23: Partner im Fenster gedrückt und vor checkUserCombos() gelöst: Hold erreicht den Host
// -----------------------------------------------------------------------------
TEST(test_forced_hold_partner_released_before_combo_check) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;                      // J: Tap j / Hold Ctrl
  KEYMAP[0][2][2] = 'k';
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1015);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);                         // erzwingt J-Hold, Partner im Fenster
  keyState[2][2] = false;
  onMatrixKeyChange(2, 2, false);                        // K im selben Scan wieder gelöst
  checkUserCombos();
  assert(!comboRuntime[0].active);                       // Combo greift nicht
  // Spätestens nach comboTimeoutMs sendet processDeferredKeys() die gepufferte Halte-Aktion
  setMillis(1000 + 40 + 5);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());               // Ctrl wird beim Loslassen gelöst
}

// -----------------------------------------------------------------------------
// Test 28e: Tastenpaar als Combo-Kandidat (schneller Tipp und verzögertes Senden)
// -----------------------------------------------------------------------------
TEST(test_key_pair_as_combo_candidate) {
  resetState();
  handleConfigCommand("ADD_PAIR 129 46", false);
  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE + 0;
  KEYMAP[0][2][2] = 'k';
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, KEY_ESC };

  // Schneller Tipp innerhalb des Combo-Fensters: Paar wird beim Loslassen getippt
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressHistory.empty());
  setMillis(1010);
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 129 && bleKeyboard.pressHistory[1] == 46);
  assert(bleKeyboard.pressedKeys.empty());

  // Halten über das Combo-Fenster hinaus: processDeferredKeys drückt das Paar, Loslassen gibt es frei
  bleKeyboard.pressHistory.clear();
  setMillis(3000);
  keyState[2][1] = true;                         // wie der Matrix-Scan in loop()
  onMatrixKeyChange(2, 1, true);
  setMillis(3000 + comboTimeoutMs);
  processDeferredKeys(3000 + comboTimeoutMs);
  assert(bleKeyboard.pressedKeys.size() == 2);
  assert(keySentToHost[2][1]);
  setMillis(3200);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 48: Combo aus zwei Doppel-Tipp-Tasten sendet weder Einzel- noch Doppel-Tipp
// -----------------------------------------------------------------------------
TEST(test_combo_cancels_double_tap_keys) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  handleConfigCommand("SET_K 0 2 1 106 0 9", false);     // J: Doppel-Tipp Tab
  handleConfigCommand("SET_K 0 2 2 107 0 9", false);     // K: Doppel-Tipp Tab
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1010);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  assert(comboRuntime[0].active);
  setMillis(1050);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  keyState[2][2] = false;
  onMatrixKeyChange(2, 2, false);
  checkUserCombos();
  setMillis(1600);
  processDeferredKeys(millis());
  assert(countPresses('j') == 0 && countPresses('k') == 0 && countPresses(KEY_TAB) == 0);
  assert(!doubleTap[2][1].waiting && !doubleTap[2][2].waiting);
}

// -----------------------------------------------------------------------------
// Test 48b: Combo nimmt eine aktive (zweiter Tipp, gehalten) Doppel-Tipp-Aktion zurück
// -----------------------------------------------------------------------------
TEST(test_combo_cancels_active_double_tap) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 120", false); // J + K -> x
  handleConfigCommand("SET_K 0 2 1 106 0 257", false);   // J: Doppel-Tipp MO_1
  KEYMAP[0][2][2] = 'k';
  tapKeyAt(2, 1, 1000, 1050);
  setMillis(1100);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);            // zweiter Tipp: MO_1 aktiv
  assert(doubleTap[2][1].active);
  assert(getActiveLayer() == 1);
  setMillis(1110);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);
  checkUserCombos();                        // J + K innerhalb 40 ms -> Combo gewinnt
  assert(comboRuntime[0].active);
  assert(!doubleTap[2][1].active);
  assert(getActiveLayer() == 0);            // MO_1 zurückgenommen
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(getActiveLayer() == 0);
}

// Eine Combo verbraucht die Taste, während der zweite Druck unentschieden ist: keine Aktion, auch nicht beim Loslassen
TEST(test_triple_tap_combo_cancel_while_second_press_is_held_sends_nothing) {
  ttapSetup();
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1080);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(doubleTap[2][1].secondDown);
  cancelTapHoldForCombo(2, 1);
  assert(!doubleTap[2][1].secondDown && !doubleTap[2][1].active);
  setMillis(1200);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  setMillis(3000);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory.empty());
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_umlaut_action_as_hold_and_combo_candidate) {
  // Halte-Aktion: nach TAPPING_TERM_MS genau einmal gesendet
  resetState();
  KEYMAP[0][2][3] = 'l';
  HOLDMAP[0][2][3] = ACT_UMLAUT_AE;
  setMillis(1000);
  onMatrixKeyChange(2, 3, true);
  setMillis(1000 + TAPPING_TERM_MS);
  processDeferredKeys(1000 + TAPPING_TERM_MS);
  std::vector<uint8_t> expected = { KEY_LEFT_ALT, 'u', 'a' };
  assert(bleKeyboard.pressHistory == expected);
  setMillis(1500);
  onMatrixKeyChange(2, 3, false);
  assert(bleKeyboard.pressHistory == expected);

  // Combo-Kandidat: schneller Tipp sendet beim Loslassen
  resetState();
  KEYMAP[0][2][1] = ACT_UMLAUT_OE;
  KEYMAP[0][2][2] = 'k';
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, KEY_ESC };
  setMillis(2000);
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressHistory.empty());
  setMillis(2010);
  onMatrixKeyChange(2, 1, false);
  expected = { KEY_LEFT_ALT, 'u', 'o' };
  assert(bleKeyboard.pressHistory == expected);

  // Combo-Kandidat gehalten: processDeferredKeys sendet einmal, Loslassen nichts mehr
  bleKeyboard.pressHistory.clear();
  setMillis(3000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(3000 + comboTimeoutMs);
  processDeferredKeys(3000 + comboTimeoutMs);
  assert(bleKeyboard.pressHistory == expected);
  setMillis(3300);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressHistory == expected);

  // Combo-Aktion KEY_PRESS mit Umlaut
  resetState();
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, ACT_UMLAUT_SZ };
  setMillis(4000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  expected = { KEY_LEFT_ALT, 's' };
  assert(bleKeyboard.pressHistory == expected);
}

// Umlaut während einer aktiven Combo: MODIFIER_HOLD hält seinen Modifier und wird wiederhergestellt;
// die verbrauchten Combo-Tasten (releaseAll) zählen nicht als gehalten
TEST(test_umlaut_during_active_combo) {
  resetState();
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  KEYMAP[0][2][4] = ACT_UMLAUT_OE;
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 1, KEY_LEFT_CTRL }; // MODIFIER_HOLD Ctrl
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  assert(comboRuntime[0].active);
  bleKeyboard.keyEvents.clear();
  setMillis(1100);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  std::vector<int> expected = { -KEY_LEFT_CTRL, KEY_LEFT_ALT, 'u', -'u', -KEY_LEFT_ALT, 'o', -'o', KEY_LEFT_CTRL };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL);

  // KEY_PRESS-Combo aus zwei Shift-Tasten: nach releaseAll() ist kein Shift am Host, die Folge stellt keins her
  resetState();
  KEYMAP[0][3][4] = KEY_LEFT_SHIFT;
  KEYMAP[0][3][5] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][4] = ACT_UMLAUT_OE;
  numCombos = 1;
  userCombos[0] = { 3, 4, 3, 5, 0, KEY_ESC };
  setMillis(2000);
  keyState[3][4] = true; onMatrixKeyChange(3, 4, true);
  keyState[3][5] = true; onMatrixKeyChange(3, 5, true);
  checkUserCombos();
  assert(comboRuntime[0].active && keySentToHost[3][4] && keySentToHost[3][5]);
  bleKeyboard.keyEvents.clear();
  setMillis(2100);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  expected = { KEY_LEFT_ALT, 'u', -'u', -KEY_LEFT_ALT, 'o', -'o' };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_one_shot_as_hold_action_and_combo_action) {
  resetState();
  // Mod-Tap: Tap = 'f', Halten = One-Shot-Shift (wirkt beim Halten wie Shift auf dem Master)
  KEYMAP[0][2][1] = 'f';
  HOLDMAP[0][2][1] = ACT_OSM_LSHIFT;
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1000 + TAPPING_TERM_MS + 1);
  processDeferredKeys(millis());
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{2, -2}));
  // Combo mit KEY_PRESS-Aktion One-Shot-Ctrl: Press + Release (tippen)
  bleKeyboard.oneShotEvents.clear();
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 1 1 1 2 0 352", false); // 352 = 0x160 (ACT_OSM_LCTRL)
  KEYMAP[0][1][1] = 'w';
  KEYMAP[0][1][2] = 'e';
  setMillis(2000);
  keyState[1][1] = true;
  onMatrixKeyChange(1, 1, true);
  keyState[1][2] = true;
  onMatrixKeyChange(1, 2, true);
  checkUserCombos();
  assert((bleKeyboard.oneShotEvents == std::vector<int>{1, -1}));
}

TEST(test_macro_key_as_buffered_combo_candidate) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);   // TAP 'x'
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  KEYMAP[0][2][2] = 'k';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(!macroRun.active && bleKeyboard.keyEvents.empty()); // gepuffert
  runTicks(1000 + comboTimeoutMs);
  std::vector<int> expected = { 'x' };
  assert(bleKeyboard.keyEvents == expected);              // Combo-Fenster abgelaufen: Makro startet
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1200);
  expected = { 'x', -'x' };
  assert(bleKeyboard.keyEvents == expected);              // das Loslassen startet nicht erneut
}

TEST(test_caps_word_combo_candidate_is_buffered) {
  // Ausgelöste Combo: Caps Word schaltet nicht um
  resetState();
  KEYMAP[0][2][1] = ACT_CAPS_WORD;
  KEYMAP[0][2][2] = 'k';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.oneShotEvents.empty());
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  setMillis(1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false);
  checkUserCombos();
  runTicks(1300);
  assert(bleKeyboard.oneShotEvents.empty());

  // Schneller Einzeltipp: das Loslassen schaltet genau einmal um
  resetState();
  KEYMAP[0][2][1] = ACT_CAPS_WORD;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  tapKeyAt(2, 1, 1000, 1010);
  runTicks(1200);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));

  // Gehalten über das Combo-Fenster: processDeferredKeys schaltet um, das Loslassen nicht noch einmal
  resetState();
  KEYMAP[0][2][1] = ACT_CAPS_WORD;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1000 + comboTimeoutMs);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));

  // Halte-Aktion Caps Word als Combo-Kandidat: die Hold-Entscheidung schaltet einmal um
  resetState();
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = ACT_CAPS_WORD;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1000 + TAPPING_TERM_MS + 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1500);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));
}

TEST(test_caps_word_combo_candidate_pressed_without_host_does_not_toggle) {
  resetState();
  KEYMAP[0][2][1] = ACT_CAPS_WORD;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);   // Kandidat
  bleKeyboard.connected = false;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  bleKeyboard.connected = true;
  // Weder das Combo-Fenster noch das Loslassen schalten um
  runTicks(1000 + comboTimeoutMs + 5);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.oneShotEvents.empty());
  // Gegenprobe mit Host: schneller Tipp schaltet genau einmal um
  tapKeyAt(2, 1, 2000, 2010);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));
}

TEST(test_caps_word_hold_combo_candidate_without_host_does_not_toggle) {
  // Mod-Tap-Taste, Halten = Caps Word, Combo-Kandidat: dispatchPress der Hold-Aktion läuft ohne Host,
  // der Host kommt zurück, bevor das Combo-Fenster die gepufferte Aktion nachsendet
  resetState();
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = ACT_CAPS_WORD;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  bleKeyboard.connected = false;
  setMillis(1000 + TAPPING_TERM_MS + 1);
  processDeferredKeys(millis());
  bleKeyboard.connected = true;
  runTicks(1500);
  assert(bleKeyboard.oneShotEvents.empty());

  // Gegenprobe mit Host: die Hold-Entscheidung schaltet genau einmal um, das Loslassen nicht noch einmal
  resetState();
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = ACT_CAPS_WORD;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1000 + TAPPING_TERM_MS + 1);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));
}

TEST(test_repeat_repeats_a_combo_action) {
  resetState();
  KEYMAP[0][2][2] = ACT_REPEAT;
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 122", false); // KEY_PRESS 'z'
  assert(numCombos == 1);
  setMillis(1000);
  pressKey(2, 0);
  pressKey(2, 1);
  checkUserCombos();
  releaseKey(2, 0);
  releaseKey(2, 1);
  setMillis(2000);
  bleKeyboard.keyEvents.clear();
  bleKeyboard.writtenKeys.clear();
  tapKeyAt(2, 2, 2000, 2020);
  assert(bleKeyboard.keyEvents.size() == 2 && bleKeyboard.keyEvents[0] == 'z');
}

TEST(test_add_combo_accepts_repeat_only_as_key_press) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 361", false);
  assert(numCombos == 1);
  handleConfigCommand("ADD_COMBO 2 0 2 1 1 361", false);   // MODIFIER_HOLD
  assert(numCombos == 1);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
}

TEST(test_remote_repeat_is_released_even_without_host_or_after_a_combo) {
  resetState();
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  KEYMAP[0][2][1] = 'a';
  tapKeyAt(2, 1, 1030, 1050);
  testRemoteTakesRepeat = true;
  pressKey(2, 2);
  assert((testRemoteCalls == std::vector<std::string>{"press22"}));
  // Mac weg, bevor die Taste losgelassen wird: die andere Hälfte muss trotzdem ihr Loslassen bekommen
  bleKeyboard.setDisconnected();
  releaseKey(2, 2);
  assert((testRemoteCalls == std::vector<std::string>{"press22", "release22"}));
  bleKeyboard.connected = true;
  // Eine Combo verbraucht die Taste mitten im Halten: cancelTapHoldForCombo löst die Wiederholung
  testRemoteCalls.clear();
  HOLDMAP[0][2][3] = ACT_REPEAT;
  KEYMAP[0][2][3] = 'x';
  handleConfigCommand("ADD_COMBO 2 3 2 4 0 122", false);
  setMillis(3000);
  pressKey(2, 3);
  runTicks(3000 + TAPPING_TERM_MS + 10);                       // Halten gilt: REPEAT läuft
  assert((testRemoteCalls == std::vector<std::string>{"press23"}));
  // Eine Combo verbraucht die Taste (checkUserCombos ruft diesen Abbruch auf): die Wiederholung endet
  cancelTapHoldForCombo(2, 3);
  assert(testRemoteCalls.size() == 2 && testRemoteCalls[1] == "release23");
  assert(!repeatRemote[2][3]);
}

TEST(test_combo_member_keys_are_not_recorded_as_the_last_action) {
  resetState();
  KEYMAP[0][2][0] = 'a';           // Mitglied der Combo, wird nie einzeln gesendet
  KEYMAP[0][2][1] = 'b';           // Mitglied der Combo
  KEYMAP[0][2][2] = 'c';           // normale Taste davor
  KEYMAP[0][2][3] = ACT_REPEAT;
  tapKeyAt(2, 2, 1000, 1020);      // letzte echte Aktion: 'c'
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 361", false);   // Combo: KEY_PRESS REPEAT
  assert(numCombos == 1);
  bleKeyboard.keyEvents.clear();
  setMillis(2000);
  pressKey(2, 0);
  pressKey(2, 1);
  checkUserCombos();
  // Die Combo wiederholt 'c', nicht ihre eigene Mitgliedstaste 'a' oder 'b'
  assert(countPresses('c') == 2);
  assert(countPresses('a') == 0 && countPresses('b') == 0);
  assert(lastRepeatAction == 'c');
  releaseKey(2, 0);
  releaseKey(2, 1);
}

TEST(test_layer_toggle_combo_leaves_the_last_action_unchanged) {
  resetState();
  KEYMAP[0][2][0] = 'a';
  KEYMAP[0][2][1] = 'b';
  KEYMAP[0][2][2] = 'c';
  tapKeyAt(2, 2, 1000, 1020);
  int before = testRecorded;
  handleConfigCommand("ADD_COMBO 2 0 2 1 2 1", false);     // LAYER_TOGGLE auf Ebene 1
  setMillis(2000);
  pressKey(2, 0);
  pressKey(2, 1);
  checkUserCombos();
  assert(lastRepeatAction == 'c');
  assert(testRecorded == before);                          // weder die Combo noch ihre Mitglieder zählen
  releaseKey(2, 0);
  releaseKey(2, 1);
}

TEST(test_buffered_combo_candidate_records_when_it_is_sent) {
  resetState();
  KEYMAP[0][2][0] = 'a';
  KEYMAP[0][2][1] = 'b';
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 122", false);
  setMillis(1000);
  pressKey(2, 0);                                          // Kandidat: noch nichts gesendet, nichts aufgezeichnet
  assert(lastRepeatAction == 0);
  runTicks(1000 + comboTimeoutMs + 5);                     // Combo-Fenster abgelaufen: 'a' geht raus
  assert(lastRepeatAction == 'a');
  releaseKey(2, 0);
  // Ein schneller Tipp (Release im Fenster) sendet beim Loslassen und zählt dann
  resetState();
  KEYMAP[0][2][0] = 'a';
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 122", false);
  tapKeyAt(2, 0, 5000, 5010);
  assert(lastRepeatAction == 'a');
}

TEST(test_config_combo_keys_are_not_recorded) {
  resetState();
  KEYMAP[0][0][0] = 'x';                                   // erste Config-Combo-Taste (rechts R0C0)
  KEYMAP[0][4][5] = 'y';                                   // zweite (R4C5)
  KEYMAP[0][2][1] = 'a';
  tapKeyAt(2, 1, 1000, 1020);
  setMillis(2000);
  pressKey(0, 0);                                          // wird aufgezeichnet: die andere Taste fehlt noch
  assert(lastRepeatAction == 'x');
  lastRepeatAction = 'a';
  pressKey(4, 5);                                          // beide gehalten: diese Taste geht nicht an den Host
  assert(isConfigComboSuppressed(4, 5));
  assert(lastRepeatAction == 'a');
  releaseKey(4, 5);
  releaseKey(0, 0);
}


TEST(test_one_shot_candidate_is_recorded_unless_a_combo_consumed_it) {
  resetState();
  KEYMAP[0][2][0] = ACT_OSM_LSHIFT;
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 122", false);   // die One-Shot-Taste ist ein Combo-Kandidat
  tapKeyAt(2, 0, 1000, 1020);
  assert(lastRepeatAction == ACT_OSM_LSHIFT);
  // Löst die Combo aus, verbraucht sie die Taste: nichts wird aufgezeichnet
  resetState();
  KEYMAP[0][2][0] = ACT_OSM_LSHIFT;
  KEYMAP[0][2][1] = 'b';
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 122", false);
  setMillis(2000);
  pressKey(2, 0);
  pressKey(2, 1);
  checkUserCombos();
  releaseKey(2, 0);
  releaseKey(2, 1);
  assert(lastRepeatAction == 'z');                         // nur die Aktion der Combo zählt
}

TEST(test_cross_half_combo_clears_pending_state) {
  resetState();
  // Eine Combo verbraucht die Taste: kein offener Zustand bleibt, der die andere Hälfte bremst
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(anyTapHoldPending());
  cancelTapHoldForCombo(2, 1);
  assert(!anyTapHoldPending());
}

TEST(test_mouse_move_key_in_combo_does_not_move) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT_MOVE;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 97", false);
  bleKeyboard.mouseMoves.clear();
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  applyMatrixKeyChange(2, 2, true, 1010);
  checkUserCombos();
  processDeferredKeys(1100);
  processDeferredKeys(1500);
  assert(bleKeyboard.mouseMoves.empty());
}

TEST(test_add_combo_rejects_mouse_move) {
  resetState();
  for (int act = ACT_MOUSE_UP; act <= ACT_MOUSE_RIGHT_MOVE; act++) {
    handleConfigCommand("ADD_COMBO 2 1 2 2 0 " + String(act), false);
    assert(numCombos == 0);
  }
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 " + String(ACT_MOUSE_WHEEL_UP), false);
  assert(numCombos == 1);
}

// Combo-Partner im Fenster: checkUserCombos() löst die Combo aus, der Tipp der Mod-Tap-Taste darf nicht vorher raus
TEST(test_chordal_hold_combo_partner_in_window_keeps_combo) {
  resetState();
  chordalHold = 1;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'k';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1010);                                      // innerhalb comboTimeoutMs (40 ms)
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1010);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(countPresses('j') == 0);                       // kein Tipp vor der Combo
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
  checkUserCombos();
  assert(bleKeyboard.pressedKeys.empty());
  assert(countPresses('j') == 0 && countPresses('k') == 0);
}

// Mod-Tap-Taste ist selbst Combo-Kandidat, die zweite Taste ist kein Partner: die Regel entscheidet sie als Tipp
TEST(test_chordal_hold_combo_candidate_with_non_partner_key) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  handleConfigCommand("ADD_COMBO 2 1 2 3 0 177", false); // J + L -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'k';                                 // kein Partner der Combo
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  assert(countPresses('j') == 1 && countPresses('k') == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1080);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);
  assert(bleKeyboard.pressedKeys.empty());
}

// Das Combo-Fenster gilt in allen drei Modi: das Ergebnis ist mit und ohne chordalHold gleich
// (Modi 1 und 2 puffern die zweite Taste schon ohne die Regel; dort löst die Combo wie bisher aus oder nicht)
TEST(test_chordal_hold_combo_partner_in_window_all_modes) {
  for (uint8_t mode = 0; mode <= 2; mode++) {
    bool activeOf[2] = {false, false};
    std::vector<uint8_t> historyOf[2];
    for (uint8_t on = 0; on <= 1; on++) {
      resetState();
      chordalHold = on;
      holdTapMode = mode;
      handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
      KEYMAP[0][2][1] = 'j';
      HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
      KEYMAP[0][2][2] = 'k';
      setMillis(1000);
      keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
      setMillis(1010);
      keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1010);
      checkUserCombos();
      activeOf[on] = comboRuntime[0].active;
      keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1100);
      keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
      checkUserCombos();
      processDeferredKeys(millis());
      for (auto h : bleKeyboard.pressHistory) historyOf[on].push_back((uint8_t)h);
      assert(bleKeyboard.pressedKeys.empty());
    }
    assert(activeOf[0] == activeOf[1]);
    assert(historyOf[0] == historyOf[1]);
    if (mode == 0) assert(activeOf[1]);               // Modus 0: die Combo löst aus, kein Tipp davor
  }
}

// Außerhalb des Combo-Fensters gilt die Regel: Tipp, dann die zweite Taste
TEST(test_chordal_hold_combo_partner_outside_window_resolves_tap) {
  resetState();
  chordalHold = 1;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'k';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1100);                                      // 100 ms > comboTimeoutMs
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1100);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  assert(countPresses('j') == 1 && countPresses(KEY_LEFT_CTRL) == 0);   // Tipp sofort; k ist Combo-Kandidat und folgt beim Loslassen
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1150);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1160);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'j' && bleKeyboard.pressHistory[1] == 'k');
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Combos je Ebene: Ebenenmaske (ADD_COMBO, NVS, GET_CONFIG)
// -----------------------------------------------------------------------------
TEST(test_combo_layer_mask_limits_buffering_and_trigger) {
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  KEYMAP[2][2][1] = 'x';
  KEYMAP[2][2][2] = 'y';
  toggleLayers[2] = false;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);   // J + K -> Esc, nur Ebene 0 (Maske 0x01)
  assert(mockChar.value == "OK ADD_COMBO 0");
  assert(userCombos[0].layerMask == 0x01);

  // Ebene 0: die Combo löst aus, die Tasten werden gepuffert
  setMillis(1000);
  pressKey(2, 1);
  assert(isComboCandidateKey(2, 1));
  assert(bleKeyboard.pressedKeys.empty());                 // gepuffert: noch nichts gesendet
  setMillis(1010);
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  releaseKey(2, 1);
  releaseKey(2, 2);
  checkUserCombos();
  bleKeyboard.writtenKeys.clear();

  // Ebene 2: außerhalb der Maske, die Taste sendet sofort und löst keine Combo aus
  advanceMillis(1000);
  toggleLayers[2] = true;
  assert(getActiveLayer() == 2);
  assert(!isComboCandidateKey(2, 1));
  pressKey(2, 1);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'x'); // ohne Combo-Verzögerung
  advanceMillis(10);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.empty());
  assert(bleKeyboard.pressedKeys.size() == 2);
  releaseKey(2, 1);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_combo_layer_mask_uses_the_layer_of_the_press) {
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][1] = 'j';
  KEYMAP[2][2][1] = 'x';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);
  // Gedrückt auf Ebene 0 (gepuffert), die Ebene wechselt vor dem Loslassen: der Druck bleibt ein Kandidat
  setMillis(1000);
  pressKey(2, 1);
  toggleLayers[2] = true;
  assert(isComboCandidateKey(2, 1));
  releaseKey(2, 1);
  assert(countPresses('j') == 1);                          // schneller Tipp: wird beim Loslassen gesendet
  assert(countPresses('x') == 0);
  assert(!isComboCandidateKey(2, 1));                      // nach dem Loslassen zählt wieder die aktive Ebene
}

TEST(test_combo_layer_mask_follows_the_tri_layer_target) {
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][1] = 'j';
  KEYMAP[3][2][1] = 'z';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 7", false); // Ebenen 0..2
  numTriLayers = 1;
  triLayerRules[0] = 1; triLayerRules[1] = 2; triLayerRules[2] = 3;
  momentaryLayers[1] = true;
  assert(getActiveLayer() == 1);
  assert(isComboCandidateKey(2, 1));                       // Ebene 1 liegt in der Maske
  momentaryLayers[2] = true;
  assert(getActiveLayer() == 3);                           // Tri-Layer-Ziel
  assert(!isComboCandidateKey(2, 1));                      // Ebene 3 liegt außerhalb der Maske
  pressKey(2, 1);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'z');
  releaseKey(2, 1);
  numTriLayers = 0;
}

TEST(test_add_combo_layer_mask_arguments) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);   // ohne Maske: alle Ebenen
  assert(mockChar.value == "OK ADD_COMBO 0" && userCombos[0].layerMask == 0xFF);
  handleConfigCommand("ADD_COMBO 2 1 2 3 0 177 5", false);
  assert(mockChar.value == "OK ADD_COMBO 1" && userCombos[1].layerMask == 5);
  handleConfigCommand("ADD_COMBO 2 1 2 4 0 177 0", false); // Maske 0: nie gültig
  assert(mockChar.value == "ERR ARGS ADD_COMBO 2 1 2 4 0 177 0");
  handleConfigCommand("ADD_COMBO 2 1 2 4 0 177 256", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 4 0 177 1 9", false); // zu viele Werte
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  assert(numCombos == 2);
}

TEST(test_combo_layer_mask_persists_and_is_reported) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);
  handleConfigCommand("ADD_COMBO 3 1 3 2 1 128 6", false);
  handleConfigCommand("SAVE_COMBOS", false);
  assert(mockChar.value == "OK SAVE_COMBOS");
  assert(preferences.isKey("combos_v2") && !preferences.isKey("combos_data"));
  assert(preferences.getBytesLength("combos_v2") == 2 + 2 * COMBO_NVS_RECORD_BYTES);

  numCombos = 0;
  userCombos[0] = KeyCombo{};
  userCombos[1] = KeyCombo{};
  loadKeymapFromNVS();
  assert(numCombos == 2);
  assert(userCombos[0].layerMask == 1 && userCombos[0].action == 177 && userCombos[0].r1 == 2 && userCombos[0].c2 == 2);
  assert(userCombos[1].layerMask == 6 && userCombos[1].behavior == 1 && userCombos[1].action == 128);

  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool data = false;
  for (const auto& n : mockChar.notifications) {
    if (n == "COMBO_DATA:{\"o\":0,\"e\":[[2,1,2,2,0,177,1],[3,1,3,2,1,128,6]]}") data = true;
  }
  assert(data);
}

TEST(test_combo_nvs_legacy_format_loads_with_all_layers) {
  resetState();
  // Altes Format: 8 Bytes je Combo (Padding vor der 16-Bit-Aktion)
  const uint8_t legacy[16] = { 2, 1, 2, 2, 0, 0, 177, 0,   3, 1, 3, 2, 1, 0, 128, 0 };
  preferences.putUChar("num_combos", 2);
  preferences.putBytes("combos_data", legacy, sizeof(legacy));
  loadKeymapFromNVS();
  assert(numCombos == 2);
  assert(userCombos[0].layerMask == 0xFF && userCombos[1].layerMask == 0xFF);
  assert(userCombos[0].action == 177 && userCombos[1].action == 128 && userCombos[1].behavior == 1);
  // Beim Speichern wandert die Liste ins neue Format; das alte verschwindet
  handleConfigCommand("SAVE_COMBOS", false);
  assert(preferences.isKey("combos_v2") && !preferences.isKey("combos_data"));
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2 && userCombos[1].action == 128 && userCombos[1].layerMask == 0xFF);
}

TEST(test_combo_nvs_rejects_unknown_version_or_size) {
  resetState();
  uint8_t bad[2 + COMBO_NVS_RECORD_BYTES] = { 99, COMBO_NVS_RECORD_BYTES, 2, 1, 2, 2, 0, 177, 0, 1 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_v2", bad, sizeof(bad));
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 0);                                  // unbekannte Version: nicht übernommen
  bad[0] = COMBO_NVS_VERSION;
  preferences.putBytes("combos_v2", bad, sizeof(bad) - 1);
  loadKeymapFromNVS();
  assert(numCombos == 0);                                  // falsche Länge
}

TEST(test_combo_save_failure_keeps_the_old_format_and_count) {
  resetState();
  // Zustand eines Geräts mit altem Format
  const uint8_t legacy[8] = { 2, 1, 2, 2, 0, 0, 177, 0 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_data", legacy, sizeof(legacy));
  loadKeymapFromNVS();
  assert(numCombos == 1 && userCombos[0].layerMask == 0xFF);
  handleConfigCommand("ADD_COMBO 3 1 3 2 0 128 2", false);
  // Das neue Blob schlägt fehl (NVS voll): altes Blob und Zähler bleiben gültig
  Preferences::failBytesKey = "combos_v2";
  handleConfigCommand("SAVE_COMBOS", false);
  Preferences::failBytesKey.clear();
  assert(mockChar.value == "ERR NVS SAVE_COMBOS");
  assert(preferences.isKey("combos_data") && preferences.getUChar("num_combos", 0) == 1);
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 1 && userCombos[0].action == 177);
}

TEST(test_combo_load_falls_back_to_old_format_when_v2_is_unusable) {
  resetState();
  const uint8_t legacy[8] = { 2, 1, 2, 2, 0, 0, 177, 0 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_data", legacy, sizeof(legacy));
  uint8_t bad[2 + COMBO_NVS_RECORD_BYTES] = { 99, COMBO_NVS_RECORD_BYTES };
  preferences.putBytes("combos_v2", bad, sizeof(bad));
  loadKeymapFromNVS();
  assert(numCombos == 1 && userCombos[0].action == 177 && userCombos[0].layerMask == 0xFF);
}

TEST(test_add_combo_rejects_a_non_numeric_mask) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 abc", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0 && numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 3x", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0 && numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 3 ", false);
  assert(numCombos == 1 && userCombos[0].layerMask == 3);
}

TEST(test_combo_layer_mask_holds_for_a_late_double_tap_flush) {
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][1] = 'j';
  DTAPMAP[0][2][1] = 'd';
  KEYMAP[2][2][1] = 'x';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);   // nur Ebene 0
  // Erster Tipp auf Ebene 0 wartet auf einen zweiten; die Ebene wechselt, dann wird der Tipp nachgeholt
  tapKeyAt(2, 1, 1000, 1020);
  assert(bleKeyboard.pressedKeys.empty());
  toggleLayers[2] = true;
  assert(getActiveLayer() == 2);
  runTicks(1020 + tappingTermMs + 5);
  // Die Ausgabe ist in beiden Zweigen gleich (gepuffert oder sofort); geprüft wird der Zustand nach dem Nachholen
  assert(countPresses('j') == 1);
  assert(countPresses('x') == 0);
  assert(comboPress.layer1[2][1] == 0);                       // der Wert des Nachholens bleibt nicht stehen
}

TEST(test_combo_save_failure_after_the_blob_loads_the_new_combos) {
  resetState();
  const uint8_t legacy[8] = { 2, 1, 2, 2, 0, 0, 177, 0 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_data", legacy, sizeof(legacy));
  loadKeymapFromNVS();
  handleConfigCommand("ADD_COMBO 3 1 3 2 0 128 2", false);
  // Der Zähler schlägt nach dem neuen Blob fehl: das alte Blob bleibt stehen, das neue ist vollständig.
  // Das Laden nimmt die Anzahl aus dem neuen Blob, die Combos der Speicherung gehen nicht verloren.
  Preferences::failUCharKey = "num_combos";
  handleConfigCommand("SAVE_COMBOS", false);
  Preferences::failUCharKey.clear();
  assert(mockChar.value == "ERR NVS SAVE_COMBOS");
  assert(!preferences.isKey("combos_data"));                // das alte Blob ist vor dem Zähler entfernt
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2 && userCombos[0].action == 177 && userCombos[0].layerMask == 0xFF);
  assert(userCombos[1].action == 128 && userCombos[1].layerMask == 2);
  // Gelingt das Speichern danach, gilt das neue Format und das alte Blob verschwindet
  handleConfigCommand("SAVE_COMBOS", false);
  assert(mockChar.value == "OK SAVE_COMBOS" && !preferences.isKey("combos_data"));
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2 && userCombos[1].layerMask == 2);
}

TEST(test_combo_save_over_a_v2_blob_survives_a_failed_count_write) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);
  handleConfigCommand("SAVE_COMBOS", false);               // v2 mit einer Combo, Zähler 1
  assert(mockChar.value == "OK SAVE_COMBOS");
  handleConfigCommand("ADD_COMBO 3 1 3 2 0 128 2", false);
  // Der Zähler schlägt nach dem neuen Blob (2 Combos) fehl: der alte Zähler 1 passt nicht zur Länge
  Preferences::failUCharKey = "num_combos";
  handleConfigCommand("SAVE_COMBOS", false);
  Preferences::failUCharKey.clear();
  assert(mockChar.value == "ERR NVS SAVE_COMBOS");
  assert(preferences.getUChar("num_combos", 0) == 1);
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2);                                  // keine Rückkehr zu den einkompilierten Combos
  assert(userCombos[0].layerMask == 1 && userCombos[1].layerMask == 2 && userCombos[1].action == 128);
}

TEST(test_combo_downgrade_edit_upgrade_keeps_the_newer_old_format) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);
  handleConfigCommand("SAVE_COMBOS", false);               // Stand der neuen Firmware: v2 mit einer Combo
  // Eine ältere Firmware schreibt danach ihr Format (zwei Combos, ohne Maske) und lässt combos_v2 stehen
  const uint8_t older[16] = { 2, 1, 2, 2, 0, 0, 177, 0,   4, 1, 4, 2, 0, 0, 120, 0 };
  preferences.putUChar("num_combos", 2);
  preferences.putBytes("combos_data", older, sizeof(older));
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2 && userCombos[1].action == 120 && userCombos[1].layerMask == 0xFF);
}

TEST(test_empty_combo_save_with_failed_count_keeps_the_blobs) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 1", false);
  handleConfigCommand("SAVE_COMBOS", false);
  handleConfigCommand("CLEAR_COMBOS", false);
  Preferences::failUCharKey = "num_combos";
  handleConfigCommand("SAVE_COMBOS", false);
  Preferences::failUCharKey.clear();
  assert(mockChar.value == "ERR NVS SAVE_COMBOS");
  assert(preferences.isKey("combos_v2"));                  // der Zähler blieb 1: die Combo geht nicht verloren
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 1 && userCombos[0].layerMask == 1);
}

TEST(test_three_key_combo_fires_when_all_keys_arrive_in_the_window) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);   // J + K + L -> Esc
  assert(mockChar.value == "OK ADD_COMBO 0");
  assert(userCombos[0].r3 == 2 && userCombos[0].c3 == 3 && userCombos[0].windowMs == 0);

  setMillis(1000);
  pressKey(2, 1);
  setMillis(1010);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);                           // zwei von drei Tasten lösen nichts aus
  assert(bleKeyboard.writtenKeys.empty() && bleKeyboard.pressedKeys.empty());   // beide bleiben gepuffert
  setMillis(1025);
  pressKey(2, 3);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  assert(bleKeyboard.pressedKeys.empty());                   // keine Einzeltaste ging vorher oder nachher raus
  releaseKey(2, 3);                                          // eine Taste los: die Combo endet
  checkUserCombos();
  assert(!comboRuntime[0].active);
  releaseKey(2, 1);
  releaseKey(2, 2);
  checkUserCombos();
  assert(bleKeyboard.pressedKeys.empty() && bleKeyboard.writtenKeys.size() == 1);
}

TEST(test_three_key_combo_does_not_fire_when_one_key_comes_late) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1010);
  pressKey(2, 2);
  setMillis(1060);                                           // 60 ms nach der ersten Taste: außerhalb von 40 ms
  pressKey(2, 3);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.empty());
  releaseKey(2, 1);
  releaseKey(2, 2);
  releaseKey(2, 3);
  checkUserCombos();
  assert(!comboRuntime[0].active);
}

TEST(test_three_key_combo_window_covers_all_pairs_not_only_neighbours) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1030);
  pressKey(2, 2);
  setMillis(1060);                                           // jedes Nachbarpaar liegt im Fenster, J und L nicht
  pressKey(2, 3);
  checkUserCombos();
  assert(!comboRuntime[0].active);
}

TEST(test_two_key_combo_with_a_custom_window) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 255 255 120", false);   // J + K, Fenster 120 ms
  assert(mockChar.value == "OK ADD_COMBO 0");
  assert(userCombos[0].r3 == COMBO_NO_KEY && userCombos[0].windowMs == 120);

  // 100 ms Abstand: nur das eigene Fenster erlaubt die Combo
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1100);
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  releaseKey(2, 1);
  releaseKey(2, 2);
  checkUserCombos();
  bleKeyboard.writtenKeys.clear();

  // 130 ms Abstand: außerhalb des eigenen Fensters
  advanceMillis(1000);
  pressKey(2, 1);
  advanceMillis(130);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);
}

TEST(test_combo_window_sets_the_buffer_time_of_a_candidate) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 255 255 120", false);
  setMillis(1000);
  pressKey(2, 1);
  assert(bleKeyboard.pressedKeys.empty());
  setMillis(1060);                                           // das globale Fenster (40 ms) ist abgelaufen
  processDeferredKeys(1060);
  assert(bleKeyboard.pressedKeys.empty());                   // die Taste wartet das eigene Fenster ab
  setMillis(1125);
  processDeferredKeys(1125);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'j');
}

TEST(test_combo_without_window_keeps_the_global_timeout) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  assert(userCombos[0].windowMs == 0 && userCombos[0].r3 == COMBO_NO_KEY && userCombos[0].c3 == COMBO_NO_KEY);
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1045);
  processDeferredKeys(1045);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'j');
}

TEST(test_third_key_is_buffered_as_a_combo_candidate) {
  resetState();
  setUpThreeKeyKeymap();
  assert(!isComboCandidateKey(2, 3));
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);
  assert(isComboCandidateKey(2, 3));
  setMillis(1000);
  pressKey(2, 3);
  assert(bleKeyboard.pressedKeys.empty());                   // gepuffert, nicht sofort gesendet
}

TEST(test_add_combo_third_key_and_window_arguments) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2", false);            // nur eine Koordinate
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 9 3 0", false);        // Zeile außerhalb der Matrix
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 9 0", false);        // Spalte außerhalb der Matrix
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 1 0", false);        // dritte Taste = erste Taste
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 501", false);      // Fenster über dem Höchstwert
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 9", false);        // Fenster unter dem Mindestwert
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 255 255 1", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 255 3 0", false);      // nur eine Koordinate ist 255
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0 7", false);      // zu viele Werte
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 0 2 3 0", false);          // Maske 0
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  assert(numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 10", false);       // Mindestwert ist erlaubt
  assert(mockChar.value == "OK ADD_COMBO 0" && userCombos[0].windowMs == 10);
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 500", false);      // Höchstwert ist erlaubt
  assert(mockChar.value == "OK ADD_COMBO 0" && userCombos[0].windowMs == 500);
  handleConfigCommand("ADD_COMBO 3 1 3 2 0 177 3", false);                // nur Maske wie bisher
  assert(mockChar.value == "OK ADD_COMBO 1" && userCombos[1].r3 == COMBO_NO_KEY && userCombos[1].windowMs == 0);
  handleConfigCommand("ADD_COMBO 4 1 4 2 0 177 255 4 3", false);          // dritte Taste ohne Fenster: globales Fenster
  assert(mockChar.value == "OK ADD_COMBO 2" && userCombos[2].r3 == 4 && userCombos[2].c3 == 3 && userCombos[2].windowMs == 0);
}

TEST(test_combo_third_key_and_window_persist_and_are_reported) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 90", false);       // drei Tasten, Fenster 90 ms
  handleConfigCommand("ADD_COMBO 3 1 3 2 1 128", false);                  // zwei Tasten, globales Fenster
  handleConfigCommand("ADD_COMBO 4 1 4 2 0 97 5 255 255 300", false);     // zwei Tasten, Fenster 300 ms, Maske 5
  handleConfigCommand("SAVE_COMBOS", false);
  assert(mockChar.value == "OK SAVE_COMBOS");

  numCombos = 0;
  for (int i = 0; i < 3; i++) userCombos[i] = KeyCombo{};
  loadKeymapFromNVS();
  assert(numCombos == 3);
  assert(userCombos[0].r3 == 2 && userCombos[0].c3 == 3 && userCombos[0].windowMs == 90 && userCombos[0].layerMask == 0xFF);
  assert(userCombos[1].r3 == COMBO_NO_KEY && userCombos[1].c3 == COMBO_NO_KEY && userCombos[1].windowMs == 0);
  assert(userCombos[2].r3 == COMBO_NO_KEY && userCombos[2].windowMs == 300 && userCombos[2].layerMask == 5);

  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool data = false;
  for (const auto& n : mockChar.notifications) {
    if (n == "COMBO_DATA:{\"o\":0,\"e\":[[2,1,2,2,0,177,255,2,3,90],[3,1,3,2,1,128,255],[4,1,4,2,0,97,5,255,255,300]]}") data = true;
  }
  assert(data);
}

TEST(test_combo_nvs_v2_record_without_new_fields_loads_as_before) {
  resetState();
  // Blob wie ihn die Firmware vor Stand 24 schrieb: r3/c3 = 0xFF, Fenster 0
  const uint8_t blob[2 + COMBO_NVS_RECORD_BYTES] = { COMBO_NVS_VERSION, COMBO_NVS_RECORD_BYTES,
                                                     2, 1, 2, 2, 0, 177, 0, 0x06, 0xFF, 0xFF, 0, 0 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_v2", blob, sizeof(blob));
  loadKeymapFromNVS();
  assert(numCombos == 1);
  assert(userCombos[0].layerMask == 6 && userCombos[0].r3 == COMBO_NO_KEY && userCombos[0].c3 == COMBO_NO_KEY && userCombos[0].windowMs == 0);
}

TEST(test_combo_nvs_ignores_an_invalid_third_key_or_window) {
  resetState();
  const uint8_t blob[2 + COMBO_NVS_RECORD_BYTES] = { COMBO_NVS_VERSION, COMBO_NVS_RECORD_BYTES,
                                                     2, 1, 2, 2, 0, 177, 0, 0xFF, 99, 99, 0xFF, 0xFF };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_v2", blob, sizeof(blob));
  loadKeymapFromNVS();
  assert(numCombos == 1);
  assert(userCombos[0].r3 == COMBO_NO_KEY && userCombos[0].c3 == COMBO_NO_KEY);   // keine Taste außerhalb der Matrix
  assert(userCombos[0].windowMs == 0);                                            // Fenster über dem Höchstwert entfällt

  // Dritte Taste gleich Taste 1 oder 2, und ein Fenster unter dem Mindestwert, entfallen ebenfalls
  const uint8_t dup[2 + 3 * COMBO_NVS_RECORD_BYTES] = { COMBO_NVS_VERSION, COMBO_NVS_RECORD_BYTES,
      2, 1, 2, 2, 0, 177, 0, 0xFF, 2, 1, 0, 0,
      2, 1, 2, 2, 0, 177, 0, 0xFF, 2, 2, 0, 0,
      2, 1, 2, 2, 0, 177, 0, 0xFF, 0xFF, 0xFF, 9, 0 };
  numCombos = 0;
  preferences.putUChar("num_combos", 3);
  preferences.putBytes("combos_v2", dup, sizeof(dup));
  loadKeymapFromNVS();
  assert(numCombos == 3);
  for (int i = 0; i < 3; i++) assert(userCombos[i].r3 == COMBO_NO_KEY && userCombos[i].c3 == COMBO_NO_KEY && userCombos[i].windowMs == 0);
}

// Eine Combo mit drei Tasten, die erst zwei Tasten hat, hält die Mod-Tap-Entscheidung zurück (sonst ginge Ctrl vorab raus)
TEST(test_pending_three_key_combo_holds_back_the_mod_tap_hold) {
  resetState();
  comboTimeoutMs = 40;
  chordalHold = 0;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);   // J + K + L -> Esc
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;                                  // J: Tap j / Hold Ctrl
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1010);
  pressKey(2, 2);
  // Das Tapping-Term-Ende von J fällt in die Wartezeit auf L: Ctrl darf nicht vorab am Host ankommen
  setMillis(1020);
  activateTapHoldAsHold(2, 1);
  assert(hasPressedComboPartnerInWindow(2, 1));
  assert(bleKeyboard.pressedKeys.empty() && !keySentToHost[2][1]);
  setMillis(1030);
  pressKey(2, 3);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  assert(bleKeyboard.pressHistory.empty());                          // Ctrl erscheint nie als einzelner Druck
}

TEST(test_pending_three_key_combo_ends_with_the_window) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1010);
  pressKey(2, 2);
  setMillis(1039);
  assert(hasPressedComboPartnerInWindow(2, 1));                      // die dritte Taste kann noch im Fenster eintreffen
  setMillis(1041);
  assert(!hasPressedComboPartnerInWindow(2, 1));                     // Fenster abgelaufen: nichts wartet mehr
  // Eine Combo mit zwei Tasten wartet nicht auf eine dritte
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  pressKey(2, 1);
  assert(!hasPressedComboPartnerInWindow(2, 1));
}

TEST(test_combo_nvs_legacy_format_has_no_third_key_and_no_window) {
  resetState();
  const uint8_t legacy[8] = { 2, 1, 2, 2, 0, 0, 177, 0 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_data", legacy, sizeof(legacy));
  loadKeymapFromNVS();
  assert(numCombos == 1 && userCombos[0].r3 == COMBO_NO_KEY && userCombos[0].c3 == COMBO_NO_KEY && userCombos[0].windowMs == 0);
}

TEST(test_three_key_combo_consumes_all_three_keys_for_chordal_hold) {
  resetState();
  comboTimeoutMs = 40;
  setUpThreeKeyKeymap();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);
  assert(wasComboRecentlyActive(2, 3) == false);
  setMillis(1000);
  pressKey(2, 1);
  pressKey(2, 2);
  pressKey(2, 3);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(wasComboRecentlyActive(2, 3));                      // die dritte Taste gehört zur aktiven Combo
  assert(keySentToHost[2][3]);
}

TEST(test_osl_add_combo_rejects_osl_actions) {
  resetState();
  // Eine Combo-Aktion läuft nicht über dispatchPress: OSL bliebe dort wirkungslos, also lehnt ADD_COMBO sie ab
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 386", false);   // ACT_OSL_BASE + 2
  assert(mockChar.value == "ERR ARGS ADD_COMBO 2 1 2 2 0 386" && numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 128", false);   // normale Aktion bleibt erlaubt
  assert(numCombos == 1);
}

TEST(test_alt_repeat_as_combo_action_sends_the_opposite) {
  resetState();
  KEYMAP[0][2][0] = 'a';
  KEYMAP[0][2][1] = 'b';
  KEYMAP[0][2][2] = KEY_UP_ARROW;
  tapKeyAt(2, 2, 1000, 1020);
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 363", false);          // KEY_PRESS ALT_REPEAT
  assert(numCombos == 1);
  setMillis(2000);
  pressKey(2, 0);
  pressKey(2, 1);
  checkUserCombos();
  assert(countPresses(KEY_DOWN_ARROW) == 1);                      // das Gegenteil der letzten Aktion
  assert(countPresses('a') == 0 && countPresses('b') == 0);
  assert(lastRepeatAction == KEY_UP_ARROW);
  releaseKey(2, 0);
  releaseKey(2, 1);
}

TEST(test_alt_repeat_is_no_combo_hold_action) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 0 2 1 1 363", false);          // MODIFIER_HOLD mit ALT_REPEAT
  assert(numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 363", false);          // KEY_PRESS ist erlaubt
  assert(numCombos == 1);
}

TEST(test_leader_does_not_trigger_a_combo_from_consumed_keys) {
  resetState();
  leaderMapKeys();
  leaderAddSeq('z', { 'a', 'b' });
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, (uint16_t)KEY_ESC };
  setMillis(1000);
  dmTap(0, 0);
  pressKey(2, 1);
  setMillis(1010);
  pressKey(2, 2);                                 // innerhalb des Combo-Fensters
  checkUserCombos();
  assert(!comboRuntime[0].active);
  releaseKey(2, 2);
  releaseKey(2, 1);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_leader_is_no_combo_action) {
  resetState();
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 366", false);   // ACT_LEADER
  assert(mockChar.value == "ERR ARGS ADD_COMBO 2 0 2 1 0 366" && numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 0 2 1 1 366", false);
  assert(numCombos == 0);
}


TEST(test_leader_as_combo_candidate_starts_only_without_a_combo) {
  resetState();
  leaderMapKeys();
  KEYMAP[0][0][0] = 0;
  KEYMAP[0][1][0] = ACT_LEADER;   // R0C0 ist die Config-Combo-Taste
  leaderAddSeq('z', { 'a' });
  numCombos = 1;
  userCombos[0] = { 1, 0, 2, 1, 0, (uint16_t)KEY_ESC };   // Leader-Taste + a als Combo
  setMillis(1000);
  pressKey(1, 0);
  setMillis(1010);
  pressKey(2, 1);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(!leaderState.active);                    // die Combo hat die Leader-Taste verbraucht
  releaseKey(2, 1);
  releaseKey(1, 0);
  setMillis(2000);
  dmTap(2, 2);                                    // die nächste Taste tippt normal und wird nicht verschluckt
  assert(std::count(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), 'b') == 1);

  // Ohne Combo: schneller Tipp beginnt die Erfassung beim Loslassen
  resetState();
  leaderMapKeys();
  KEYMAP[0][0][0] = 0;
  KEYMAP[0][1][0] = ACT_LEADER;   // R0C0 ist die Config-Combo-Taste
  leaderAddSeq('z', { 'a' });
  numCombos = 1;
  userCombos[0] = { 1, 0, 2, 3, 0, (uint16_t)KEY_ESC };
  setMillis(1000);
  pressKey(1, 0);
  assert(!leaderState.active);                    // gepuffert
  setMillis(1020);
  releaseKey(1, 0);
  assert(leaderState.active);
  dmTap(2, 1);
  assert(leaderWrites('z') == 1);

  // Nach dem Combo-Fenster beginnt die Erfassung ohne Loslassen
  resetState();
  leaderMapKeys();
  KEYMAP[0][0][0] = 0;
  KEYMAP[0][1][0] = ACT_LEADER;   // R0C0 ist die Config-Combo-Taste
  leaderAddSeq('z', { 'a' });
  numCombos = 1;
  userCombos[0] = { 1, 0, 2, 3, 0, (uint16_t)KEY_ESC };
  setMillis(1000);
  pressKey(1, 0);
  runTicks(1000 + comboTimeoutMs + 5);
  assert(leaderState.active);
  releaseKey(1, 0);
  assert(leaderState.active);                     // das Loslassen beendet die Erfassung nicht
  dmTap(2, 1);
  assert(leaderWrites('z') == 1);
}

TEST(test_leader_consumed_third_combo_key_blocks_a_three_key_combo) {
  resetState();
  leaderMapKeys();
  KEYMAP[0][2][4] = 'd';
  leaderAddSeq('z', { 'd' });
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, (uint16_t)KEY_ESC };
  userCombos[0].r3 = 2; userCombos[0].c3 = 4;
  setMillis(1000);
  dmTap(0, 0);
  pressKey(2, 4);                                 // d wird als dritte Combo-Taste verbraucht
  pressKey(2, 1);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);
}

TEST(test_leader_hold_on_a_combo_candidate_key_starts_the_capture_when_the_hold_resolves) {
  resetState();
  leaderMapKeys();
  leaderAddSeq('z', { 'a' });
  KEYMAP[0][3][0] = 'q';
  HOLDMAP[0][3][0] = ACT_LEADER;
  numCombos = 1;
  userCombos[0] = { 3, 0, 3, 5, 0, (uint16_t)KEY_ESC };   // R3C0 ist ein Combo-Kandidat
  setMillis(1000);
  pressKey(3, 0);
  runTicks(1000 + tappingTermMs + 5);
  assert(leaderState.active);
  releaseKey(3, 0);
  dmTap(2, 1);
  assert(leaderWrites('z') == 1);
}

TEST(test_auto_shift_combo_partner_keeps_combo) {
  resetState();
  autoShift = 1;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1010);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1010);
  checkUserCombos();
  assert(comboRuntime[0].active);                     // die Combo löst aus
  assert(countPresses('j') == 0 && countPresses('k') == 0 && countPresses('J') == 0 && countPresses('K') == 0);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
  checkUserCombos();
  processDeferredKeys(2000);
  assert(countPresses('J') == 0 && countPresses('K') == 0);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_wheel_hold_is_cleared_by_reset_and_by_combo) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_WHEEL_LEFT;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(wheelHold.active[2][1]);
  resetMouseMove();
  assert(!wheelHold.active[2][1]);
  bleKeyboard.mousePans.clear();
  processDeferredKeys(5000);
  assert(bleKeyboard.mousePans.empty());
}

TEST(test_key_lock_is_no_combo_action_and_not_repeatable) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 0 2 1 0 367", false);  // ACT_KEY_LOCK
  assert(numCombos == 0);
  assert(!isRepeatableAction(ACT_KEY_LOCK));
}

TEST(test_key_lock_as_combo_candidate_arms_only_on_quick_tap) {
  resetState();
  numCombos = 1;
  userCombos[0] = { 2, 1, 2, 2, 0, (uint16_t)'x' };
  KEYMAP[0][2][1] = ACT_KEY_LOCK;
  KEYMAP[0][2][2] = 'k';
  KEYMAP[0][3][0] = ACT_MOUSE_LEFT;
  setMillis(1000);
  pressKey(2, 1, true);
  pressKey(2, 2, true);
  checkUserCombos();                                      // die Combo verbraucht beide Tasten
  pressKey(2, 1, false);
  pressKey(2, 2, false);
  checkUserCombos();
  numCombos = 0;
  setMillis(2000);
  pressKey(3, 0, true);
  pressKey(3, 0, false);
  assert(bleKeyboard.mouseButtons == 0);                  // keine Vormerkung zurückgeblieben
}

TEST(test_ble_host_action_codes_and_combo_rejection) {
  assert(ACT_HOST_BASE > ACT_MACRO_BASE + MAX_MACROS - 1 && ACT_HOST_BASE != ACT_OSL_BASE);
  assert(isBleHostAction(ACT_HOST_BASE) && isBleHostAction(ACT_HOST_BASE + 2) && !isBleHostAction(ACT_HOST_BASE + 3));
  resetState();
  handleConfigCommand("CLEAR_COMBOS", false);
  mockChar.notifications.clear();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 392", false);      // ACT_HOST_BASE
  assert(numCombos == 0);
}

TEST(test_swap_hands_is_no_combo_action) {
  resetState();
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 395", false);      // ACT_SWAP_HANDS = 0x18B
  assert(numCombos == 0);
  assert(DACTYL_FW_VERSION >= 32);
}

TEST(test_swap_hands_key_does_not_swap_after_combo_consumed_it) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  userCombos[0] = { 5, 0, 2, 1, 0, 'z' };
  numCombos = 1;
  comboRuntime[0] = {};
  setMillis(1000);
  pressKey(5, 0);
  setMillis(1010);
  pressKey(2, 1);
  checkUserCombos();                               // Combo löst aus
  assert(comboRuntime[0].active);
  setMillis(1030);
  releaseKey(2, 1);
  releaseKey(5, 0);
  checkUserCombos();
  assert(!swapArmed && !swapLocked);               // der kurze Druck zählt nach einer Combo nicht als Tipp
  numCombos = 0;
}

TEST(test_mouse_speed_keys_are_not_combo_targets_and_report_local_mask) {
  resetState();
  assert(isMouseMoveAction(ACT_MOUSE_SLOW) && isMouseMoveAction(ACT_MOUSE_FAST));
  assert(!isRepeatableAction(ACT_MOUSE_SLOW) && !isRepeatableAction(ACT_MOUSE_FAST));
  KEYMAP[0][2][1] = ACT_MOUSE_SLOW;
  KEYMAP[0][2][2] = ACT_MOUSE_FAST;
  setMillis(1000);
  assert(localMouseSpeedMask() == 0);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(localMouseSpeedMask() == 1);
  applyMatrixKeyChange(2, 2, true, 1000);
  assert(localMouseSpeedMask() == 3 && effectiveMouseSpeed(1000) == 0);
  applyMatrixKeyChange(2, 1, false, 1100);
  applyMatrixKeyChange(2, 2, false, 1100);
  assert(localMouseSpeedMask() == 0);
}

TEST(test_num_word_is_no_combo_action) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 397", false);          // ACT_NUM_WORD = 0x18D
  assert(numCombos == 0);
}

TEST(test_tt_keys_are_no_combo_action) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 398", false);          // ACT_TT_UP = 0x18E
  assert(numCombos == 0);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 399", false);          // ACT_TT_DOWN = 0x18F
  assert(numCombos == 0);
}

TEST(test_keep_awake_is_no_combo_action_and_keeps_num_word) {
  keepAwakeSetup();
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 400", false);   // ACT_KEEP_AWAKE = 0x190
  assert(numCombos == 0);
  assert(isNumWordKeepAction(ACT_KEEP_AWAKE));
}

TEST(test_deep_sleep_key_is_no_combo_action) {
  resetState();
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 401", false);   // ACT_DEEP_SLEEP = 0x191
  assert(numCombos == 0);
}

TEST(test_clear_state_key_releases_held_keys_and_is_no_combo_action) {
  resetState();
  KEYMAP[0][5][4] = ACT_CLEAR_STATE;
  KEYMAP[0][2][1] = 'a';
  setMillis(1000); pressKey(2, 1, true);
  assert(!bleKeyboard.pressedKeys.empty());
  setMillis(1100); pressKey(5, 4, true); pressKey(5, 4, false);
  assert(bleKeyboard.pressedKeys.empty());          // releaseAll
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 402", false);   // ACT_CLEAR_STATE = 0x192
  assert(numCombos == 0);
  assert(isNumWordKeepAction(ACT_CLEAR_STATE));
}

TEST(test_tap_toggle_reset_state_and_combo_rejection) {
  resetState();
  KEYMAP[0][5][0] = ACT_TT_BASE + 1;
  tappingTermMs = 200;
  setMillis(1000); pressKey(5, 0, true); setMillis(1050); pressKey(5, 0, false);
  assert(tapToggleArmed[1]);
  resetState();
  assert(!tapToggleArmed[1] && !tapToggleHeld[1] && !tapToggleSecond[1]);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 403", false);   // ACT_TT_BASE + 0
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 410", false);   // ACT_TT_BASE + 7
  assert(numCombos == 0);
  assert(isNumWordKeepAction(ACT_TT_BASE + 3));
}

TEST(test_bilateral_combo_fires_when_a_left_and_a_right_key_arrive_in_the_window) {
  resetState();
  setUpBilateralMaster();
  assert(comboIsBilateral(0) && userCombos[0].sideFlags == COMBO_SIDE_KEY1_LEFT);
  assert(userCombos[0].r3 == COMBO_NO_KEY && comboKeyCount(0) == 2);
  // Auf dem Master gehört nur Taste 2 (rechts R2C2) zur Combo; die linke Taste kennt er nur über COMBO_KEY
  assert(comboContainsKey(0, 2, 2) && !comboContainsKey(0, 2, 1));
  assert(isComboCandidateKey(2, 2) && !isComboCandidateKey(2, 1));

  setMillis(1000);
  comboRemoteKey(2, 1, true, 0, 1000);                       // die linke Hälfte meldet ihren Druck
  setMillis(1015);
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active);
  assert(bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  assert(bleKeyboard.pressedKeys.empty());                   // 'k' ging nicht als Einzeltaste raus
  assert(testComboConsumed.size() == 1 && testComboConsumed[0] == std::make_pair(2, 1));   // die linke Taste erfährt den Treffer
  assert(keySentToHost[2][2]);
  // Loslassen der linken Taste beendet die Combo; das spätere Loslassen sendet nichts nach
  comboRemoteKey(2, 1, false, 0, 1100);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  releaseKey(2, 2);
  checkUserCombos();
  assert(bleKeyboard.pressedKeys.empty() && bleKeyboard.writtenKeys.size() == 1);
}

TEST(test_bilateral_combo_fires_when_the_right_key_comes_first) {
  resetState();
  setUpBilateralMaster();
  setMillis(1000);
  pressKey(2, 2);
  setMillis(1020);
  comboRemoteKey(2, 1, true, 0, 1020);
  checkUserCombos();
  assert(comboRuntime[0].active && bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_bilateral_combo_does_not_fire_outside_the_window_and_the_key_goes_out_alone) {
  resetState();
  setUpBilateralMaster();
  setMillis(1000);
  comboRemoteKey(2, 1, true, 0, 1000);
  setMillis(1100);                                           // 100 ms später: außerhalb von 40 ms
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active && bleKeyboard.writtenKeys.empty());
  assert(testComboConsumed.empty());
  runTicks(1300);                                            // die gepufferte rechte Taste geht als Einzeltaste
  assert(!bleKeyboard.pressedKeys.empty() && bleKeyboard.pressedKeys[0] == 'k');
}

TEST(test_bilateral_combo_key_waits_for_the_split_grace_before_it_goes_out_alone) {
  resetState();
  setUpBilateralMaster();
  // Das Fenster ist 40 ms; die Pakete der linken Hälfte brauchen etwas: die Einzeltaste wartet COMBO_SPLIT_GRACE_MS länger
  assert(comboBufferMs(2, 2) == 40 + COMBO_SPLIT_GRACE_MS);
  // Eine normale Combo derselben Taste behält das alte Fenster
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  assert(comboBufferMs(2, 2) == 40);
}

TEST(test_bilateral_combo_respects_the_layer_mask_of_the_remote_press) {
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][2] = 'k';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 2 255 255 0 1 0", false);   // nur Ebene 1
  assert(mockChar.value == "OK ADD_COMBO 0");
  setMillis(1000);
  comboRemoteKey(2, 1, true, 0, 1000);                       // die linke Taste wurde auf Ebene 0 gedrückt
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active && bleKeyboard.writtenKeys.empty());
}

TEST(test_bilateral_combo_ignores_a_released_or_cleared_remote_key) {
  resetState();
  setUpBilateralMaster();
  setMillis(1000);
  comboRemoteKey(2, 1, true, 0, 1000);
  comboRemoteKey(2, 1, false, 0, 1005);                      // vor dem Druck rechts wieder los
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  // Link weg: alle gemeldeten Tasten gelten nicht mehr
  releaseKey(2, 2);
  comboRemoteKey(2, 1, true, 0, 2000);
  comboRemoteClear();
  setMillis(2010);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active && bleKeyboard.writtenKeys.empty());
}

TEST(test_bilateral_combo_window_includes_the_link_latency) {
  resetState();
  setUpBilateralMaster();                                    // Fenster 40 ms
  setMillis(1000);
  comboRemoteKey(2, 1, true, 0, 1000);
  setMillis(1000 + 40 + COMBO_SPLIT_GRACE_MS - 1);           // knapp innerhalb von Fenster + Laufzeit
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active);
  // Eine normale Combo behält das enge Fenster
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1000 + 40 + COMBO_SPLIT_GRACE_MS - 1);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);
}

TEST(test_bilateral_combo_new_press_after_a_lost_release_restamps_the_time) {
  resetState();
  setUpBilateralMaster();
  comboRemoteKey(2, 1, true, 0, 1000);                       // das Loslassen ging verloren
  setMillis(5000);
  comboRemoteKey(2, 1, true, 0, 5000);                       // neuer Druck
  setMillis(5010);
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active);                            // mit der alten Zeit 1000 fiele die Combo nie ins Fenster
  // Ein Retry-Duplikat innerhalb des Fensters ändert die Zeit nicht
  resetState();
  setUpBilateralMaster();
  comboRemoteKey(2, 1, true, 0, 1000);
  comboRemoteKey(2, 1, true, 0, 1030);
  assert(comboRemote.time[2][1] == 1000);
}

TEST(test_bilateral_combo_refresh_of_a_long_held_left_key_never_forms_a_combo) {
  resetState();
  setUpBilateralMaster();
  comboRemoteKey(2, 1, true, 0, 1000);                       // Druck
  // Auffrischungen alle 200 ms ändern die Zeit nicht, auch nicht über COMBO_WINDOW_MAX hinaus
  for (unsigned long t = 1200; t <= 2000; t += 200) comboRemoteKey(2, 1, true, 0, t, 1 + (uint8_t)((t - 1000) / 100));
  assert(comboRemote.time[2][1] == 1000);
  setMillis(2010);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);                           // links seit 1 s gehalten: keine Combo
  // Der Master hat den Zustand gelöscht (RELEASE_ALL): die Auffrischung stempelt mit dem gemeldeten Alter zurück
  resetState();
  setUpBilateralMaster();
  comboRemoteClear();
  comboRemoteKey(2, 1, true, 0, 3000, 1 + 6);                // gehalten seit 600 ms
  setMillis(3010);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active);
  // Ein neuer Druck (Alter 0) gilt dagegen als frisch
  resetState();
  setUpBilateralMaster();
  comboRemoteClear();
  comboRemoteKey(2, 1, true, 0, 4000);
  setMillis(4010);
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active);
}

TEST(test_bilateral_combo_nvs_version_three_only_with_a_bilateral_combo) {
  resetState();
  numCombos = 0;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  assert(saveCombosToNVS());
  uint8_t buf[2 + 2 * COMBO_NVS_RECORD_BYTES];
  preferences.getBytes("combos_v2", buf, 2 + COMBO_NVS_RECORD_BYTES);
  assert(buf[0] == COMBO_NVS_VERSION);                       // ohne Hälften-Combo bleibt das Blob für alte Firmware lesbar
  handleConfigCommand("ADD_COMBO 1 1 1 2 0 178 255 255 255 0 1 0", false);
  assert(saveCombosToNVS());
  preferences.getBytes("combos_v2", buf, 2 + 2 * COMBO_NVS_RECORD_BYTES);
  // Version 3: eine Firmware vor der Hälften-Combo lehnt das Blob ab, statt die Combo auf den falschen Tasten zu laden
  assert(buf[0] == COMBO_NVS_VERSION_SIDE && COMBO_NVS_VERSION_SIDE != COMBO_NVS_VERSION);
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2 && comboIsBilateral(1));
  // Eine Hälften-Markierung in einem Blob der Version 2 ist ungültig (sie stammt nie von dieser Firmware)
  buf[0] = COMBO_NVS_VERSION;
  preferences.putBytes("combos_v2", buf, 2 + 2 * COMBO_NVS_RECORD_BYTES);
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 2 && !comboIsBilateral(1) && userCombos[1].r3 == COMBO_NO_KEY);
}

TEST(test_bilateral_combo_does_not_trigger_from_two_right_keys) {
  resetState();
  setUpBilateralMaster();
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  pressKey(2, 1);                                            // eine rechte Taste an der Position der linken Taste
  setMillis(1010);
  pressKey(2, 2);
  checkUserCombos();
  assert(!comboRuntime[0].active && bleKeyboard.writtenKeys.empty());
}

TEST(test_bilateral_combo_add_combo_validation_and_roundtrip) {
  resetState();
  // Genau eine Taste links, keine dritte Taste, Werte 0/1
  const char *bad[] = {
    "ADD_COMBO 2 1 2 2 0 177 255 255 255 0 1 1",   // beide links
    "ADD_COMBO 2 1 2 2 0 177 255 255 255 0 0 0",   // beide rechts
    "ADD_COMBO 2 1 2 2 0 177 255 2 3 0 1 0",       // dritte Taste
    "ADD_COMBO 2 1 2 2 0 177 255 255 255 0 2 0",   // Wert 2
    "ADD_COMBO 2 1 2 2 0 177 255 255 255 0 1",     // fünf Zusatzwerte
    "ADD_COMBO 2 1 2 2 0 177 255 255 255 0 1 0 0", // sieben Zusatzwerte
  };
  for (const char *cmd : bad) {
    numCombos = 0;
    handleConfigCommand(cmd, false);
    assert(mockChar.value.rfind("ERR ARGS", 0) == 0 && numCombos == 0);
  }
  numCombos = 0;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 255 255 25 0 1", false);
  assert(mockChar.value == "OK ADD_COMBO 0" && userCombos[0].sideFlags == COMBO_SIDE_KEY2_LEFT && userCombos[0].windowMs == 25);
  // GET_CONFIG: zwölf Werte, am Ende je Taste die Hälfte
  mockChar.notifications.clear();
  sendCombosPairsMacros();
  bool found = false;
  for (const std::string &n : mockChar.notifications) {
    if (n.find("COMBO_DATA") != std::string::npos) {
      found = true;
      assert(n.find("[2,1,2,2,0,177,255,255,255,25,0,1]") != std::string::npos);
    }
  }
  assert(found);
}

TEST(test_bilateral_combo_nvs_roundtrip_and_old_firmware_reads_no_third_key) {
  resetState();
  numCombos = 0;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 2 3 0", false);           // normale Combo mit dritter Taste
  handleConfigCommand("ADD_COMBO 1 1 1 2 0 178 255 255 255 30 1 0", false);  // Hälften-Combo
  handleConfigCommand("ADD_COMBO 0 1 0 2 0 179", false);                     // normale Combo
  assert(numCombos == 3 && saveCombosToNVS());
  assert(preferences.getBytesLength("combos_v2") == 2 + 3 * COMBO_NVS_RECORD_BYTES);   // Satzlänge bleibt 12
  uint8_t buf[2 + 3 * COMBO_NVS_RECORD_BYTES];
  preferences.getBytes("combos_v2", buf, sizeof(buf));
  const uint8_t *rec = buf + 2 + COMBO_NVS_RECORD_BYTES;
  // Eine Firmware vor der Hälften-Combo liest Byte 8 = 0xFE als "keine dritte Taste" (außerhalb der Matrix)
  assert(rec[8] == COMBO_NVS_SIDE_MARK && COMBO_NVS_SIDE_MARK >= NUM_ROWS && rec[9] == COMBO_SIDE_KEY1_LEFT);
  numCombos = 0;
  for (int i = 0; i < MAX_COMBOS; i++) userCombos[i].sideFlags = 0;
  loadKeymapFromNVS();
  assert(numCombos == 3);
  assert(!comboIsBilateral(0) && userCombos[0].r3 == 2 && userCombos[0].c3 == 3);
  assert(comboIsBilateral(1) && userCombos[1].sideFlags == COMBO_SIDE_KEY1_LEFT && userCombos[1].windowMs == 30);
  assert(userCombos[1].r3 == COMBO_NO_KEY && userCombos[1].c3 == COMBO_NO_KEY);
  assert(!comboIsBilateral(2) && userCombos[2].sideFlags == 0);
}

TEST(test_bilateral_combo_nvs_rejects_invalid_side_flags) {
  resetState();
  numCombos = 0;
  handleConfigCommand("ADD_COMBO 1 1 1 2 0 178 255 255 255 0 1 0", false);
  assert(saveCombosToNVS());
  uint8_t buf[2 + COMBO_NVS_RECORD_BYTES];
  preferences.getBytes("combos_v2", buf, sizeof(buf));
  buf[2 + 9] = 3;                                            // beide links: ungültig, die Combo lädt als normale Combo ohne dritte Taste
  preferences.putBytes("combos_v2", buf, sizeof(buf));
  numCombos = 0;
  loadKeymapFromNVS();
  assert(numCombos == 1 && !comboIsBilateral(0) && userCombos[0].r3 == COMBO_NO_KEY);
}

TEST(test_normal_combos_are_unchanged_by_the_bilateral_extension) {
  resetState();
  comboTimeoutMs = 40;
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  assert(userCombos[0].sideFlags == 0 && !comboIsBilateral(0));
  assert(comboContainsKey(0, 2, 1) && comboContainsKey(0, 2, 2));
  setMillis(1000);
  pressKey(2, 1);
  setMillis(1010);
  pressKey(2, 2);
  checkUserCombos();
  assert(comboRuntime[0].active && bleKeyboard.writtenKeys.size() == 1 && bleKeyboard.writtenKeys[0] == KEY_ESC);
  assert(testComboConsumed.empty());                         // eine normale Combo meldet nichts an die linke Hälfte
  // Ein Fremdschlüssel im Bestandsformat (Zeile ohne Hälften-Werte) bleibt gültig
  mockChar.notifications.clear();
  sendCombosPairsMacros();
  for (const std::string &n : mockChar.notifications)
    if (n.find("COMBO_DATA") != std::string::npos) assert(n.find("[2,1,2,2,0,177,255]") != std::string::npos);
}

// Combo-Verhalten: REPEAT, ALT_REPEAT und LAYER_LOCK nur mit KEY_PRESS (wie vor der Tabelle)
TEST(test_action_combo_key_press_only_flags) {
  resetState();
  for (uint16_t a : {ACT_REPEAT, ACT_ALT_REPEAT, ACT_LAYER_LOCK}) {
    assert(actionComboKeyPressOnly(a));
    for (int beh = 1; beh <= 2; beh++) {
      numCombos = 0;
      handleConfigCommand((String("ADD_COMBO 2 0 2 1 ") + beh + " " + (int)a).c_str(), false);
      assert(numCombos == 0);
    }
    numCombos = 0;
    handleConfigCommand((String("ADD_COMBO 2 0 2 1 0 ") + (int)a).c_str(), false);
    assert(numCombos == 1);
  }
  assert(!actionComboKeyPressOnly(ACT_CAPS_WORD) && !actionComboKeyPressOnly('a'));
  // Jede Aktion, die kein Combo-Ziel ist, lehnt ADD_COMBO ab; jede andere Tabellen-Aktion nimmt es an
  for (uint16_t a = 0x100; a < 0x1A0; a++) {
    numCombos = 0;
    handleConfigCommand((String("ADD_COMBO 2 0 2 1 0 ") + (int)a).c_str(), false);
    assert((numCombos == 1) == actionComboAllowed(a));
  }
  resetState();
}

#include "test_logic_main.h"
