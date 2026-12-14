#include "test_logic_common.h"


TEST(test_layer_lock_as_hold_and_double_tap_action) {
  resetState();
  KEYMAP[0][5][0] = ACT_MO_3;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_LAYER_LOCK;
  setMillis(1000);
  pressKey(5, 0, true);
  pressKey(2, 1, true);
  setMillis(1000 + TAPPING_TERM_MS + 10);
  processDeferredKeys(millis());           // Halten: LAYER_LOCK rastet die gehaltene MO-Ebene 3 ein
  pressKey(2, 1, false);
  pressKey(5, 0, false);
  assert(toggleLayerMask() == (1 << 3) && getActiveLayer() == 3);
  HOLDMAP[0][2][1] = 0;
  resetState();
  KEYMAP[0][5][0] = ACT_MO_3;
  KEYMAP[3][2][2] = 'x';
  DTAPMAP[3][2][2] = ACT_LAYER_LOCK;
  pressKey(5, 0, true);
  setMillis(1000);
  pressKey(2, 2, true);
  setMillis(1020);
  pressKey(2, 2, false);
  setMillis(1050);
  pressKey(2, 2, true);                    // zweiter Tipp: Doppel-Tipp-Aktion
  pressKey(2, 2, false);
  pressKey(5, 0, false);
  assert(toggleLayerMask() == (1 << 3));
  DTAPMAP[3][2][2] = 0;
}

TEST(test_matrix_event_on_physical_change_for_tap_hold_key) {
  resetState();
  KEYMAP[0][5][3] = ' ';
  HOLDMAP[0][5][3] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  // Die Tap-Hold-Entscheidung ist offen, das Matrix-Ereignis kommt trotzdem sofort
  assert(countOutput("MATRIX:{\"r\":5,\"c\":3,\"pressed\":1,\"t\":1000}") == 1);
  assert(!hasOutputPrefix("KEY_PRESS:"));
  setMillis(1050);
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);
  assert(countOutput("MATRIX:{\"r\":5,\"c\":3,\"pressed\":0,\"t\":1050}") == 1);
  HOLDMAP[0][5][3] = 0;
}

// -----------------------------------------------------------------------------
// Test 12: Mod-Tap (Tap-Aktion + Halte-Aktion) über SET_K / SET_KEY
// -----------------------------------------------------------------------------
TEST(test_mod_tap_tap_and_hold) {
  resetState();
  // R5C3: Tap = Space, Hold = Left Ctrl
  handleConfigCommand("SET_K 0 5 3 32 128", false);
  assert(KEYMAP[0][5][3] == ' ');
  assert(HOLDMAP[0][5][3] == KEY_LEFT_CTRL);
  // SET_K ohne Hold-Argument bleibt kompatibel und löscht die Halte-Aktion
  HOLDMAP[0][2][0] = KEY_LEFT_ALT;
  handleConfigCommand("SET_K 0 2 0 104", false);
  assert(HOLDMAP[0][2][0] == 0);

  // Fall A: Kurzer Tap (< TAPPING_TERM_MS) sendet Space als Press + Release
  setMillis(1000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  assert(bleKeyboard.pressedKeys.empty()); // Noch unentschieden
  setMillis(1100);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressedKeys.empty());
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);
  assert(bleKeyboard.pressedKeys.empty()); // Space gedrückt und wieder losgelassen
  assert(tapHold[5][3].pending == false);

  // Fall B: Halten >= TAPPING_TERM_MS aktiviert Ctrl, Loslassen sendet kein Space
  setMillis(2000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  setMillis(2000 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressedKeys.size() == 1);
  assert(bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL);
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);
  assert(bleKeyboard.pressedKeys.empty());

  // Fall C: Andere Taste innerhalb des Tapping-Terms entscheidet sofort Hold (Ctrl + H)
  KEYMAP[0][2][0] = 'h';
  setMillis(3000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  setMillis(3050);
  keyState[2][0] = true;
  onMatrixKeyChange(2, 0, true);
  assert(bleKeyboard.pressedKeys.size() == 2);
  assert(bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL);
  assert(bleKeyboard.pressedKeys[1] == 'h');
  keyState[2][0] = false;
  onMatrixKeyChange(2, 0, false);
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);
  assert(bleKeyboard.pressedKeys.empty());

  // Fall D: Layer-Tap (Tap = Esc, Hold = MO_1)
  handleConfigCommand("SET_K 0 5 6 177 257", false);
  setMillis(4000);
  keyState[5][6] = true;
  onMatrixKeyChange(5, 6, true);
  setMillis(4000 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(getActiveLayer() == 1);
  keyState[5][6] = false;
  onMatrixKeyChange(5, 6, false);
  assert(getActiveLayer() == 0);

  // GET_CONFIG liefert die Halte-Aktionen als HOLD_DATA
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool foundHold = false;
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("HOLD_DATA:{\"l\":0,", 0) == 0 && n.find("128") != std::string::npos) foundHold = true;
  }
  assert(foundHold);
  assert(mockChar.notifications.back() == "CONFIG_SYNC_DONE");
}

// -----------------------------------------------------------------------------
// Test 14: Release nach Ablauf des Tapping-Terms ohne vorherigen Tick ist Hold, kein Tap
// -----------------------------------------------------------------------------
TEST(test_tap_hold_release_after_term_is_hold) {
  resetState();
  KEYMAP[0][5][3] = ' ';
  HOLDMAP[0][5][3] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  setMillis(1190);
  processDeferredKeys(millis()); // letzter Tick vor dem Tapping-Term
  assert(bleKeyboard.pressedKeys.empty());
  // Release wird im nächsten Scan (210 ms) vor processDeferredKeys() verarbeitet
  setMillis(1210);
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);
  assert(bleKeyboard.writtenKeys.empty());
  assert(bleKeyboard.pressedKeys.empty()); // Ctrl gedrückt und wieder losgelassen, kein Space
  for (const auto& n : Serial.outputLines) {
    assert(n.find("\"key\":\" \"") == std::string::npos); // kein Space-KEY_PRESS
  }
}

// -----------------------------------------------------------------------------
// Test 22: Combo-Partner außerhalb des Combo-Fensters: erzwungener Hold geht sofort an den Host
// -----------------------------------------------------------------------------
TEST(test_forced_hold_with_partner_outside_window_reaches_host) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false); // J + K -> Esc
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;                      // J: Tap j / Hold Ctrl
  KEYMAP[0][2][2] = 'k';
  KEYMAP[0][2][0] = 'h';
  setMillis(1000);
  keyState[2][2] = true;                                 // Partner K zuerst (gehalten)
  onMatrixKeyChange(2, 2, true);
  setMillis(1100);                                       // J 100 ms später: außerhalb 40 ms
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1110);
  keyState[2][0] = true;
  onMatrixKeyChange(2, 0, true);                         // H erzwingt J-Hold
  checkUserCombos();
  assert(!comboRuntime[0].active);                       // keine Combo
  bool ctrlBeforeH = false;
  for (size_t i = 0; i < bleKeyboard.pressHistory.size(); i++) {
    if (bleKeyboard.pressHistory[i] == KEY_LEFT_CTRL) { ctrlBeforeH = true; break; }
    assert(bleKeyboard.pressHistory[i] != 'h');          // H darf nicht vor Ctrl kommen
  }
  assert(ctrlBeforeH);
}

// -----------------------------------------------------------------------------
// Test 24: Beliebige Halte-Aktion: Tap A / Halten B
// -----------------------------------------------------------------------------
TEST(test_tap_a_hold_b) {
  resetState();
  handleConfigCommand("SET_K 0 1 1 97 98", false); // Tap 'a' / Hold 'b'
  // Tap
  setMillis(1000);
  keyState[1][1] = true;
  onMatrixKeyChange(1, 1, true);
  setMillis(1050);
  keyState[1][1] = false;
  onMatrixKeyChange(1, 1, false);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'a');
  // Hold
  setMillis(2000);
  keyState[1][1] = true;
  onMatrixKeyChange(1, 1, true);
  setMillis(2000 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'b');
  keyState[1][1] = false;
  onMatrixKeyChange(1, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  assert(bleKeyboard.pressHistory.size() == 2 && bleKeyboard.pressHistory[1] == 'b'); // kein 'a' beim Hold
}

// -----------------------------------------------------------------------------
// Test 40: Einzel-Tipp einer Doppel-Tipp-Taste wird erst nach dem Tapping-Term gesendet
// -----------------------------------------------------------------------------
TEST(test_double_tap_single_tap_sent_after_window) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false); // J: Tap = j, Doppel-Tipp = Esc
  assert(DTAPMAP[0][2][1] == KEY_ESC);
  tapKeyAt(2, 1, 1000, 1050);
  assert(bleKeyboard.pressHistory.empty());            // wartet auf zweiten Tipp
  setMillis(1050 + TAPPING_TERM_MS - 1);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory.empty());
  setMillis(1050 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(countPresses('j') == 1);
  assert(countPresses(KEY_ESC) == 0);
  assert(bleKeyboard.pressedKeys.empty());
  assert(!doubleTap[2][1].waiting);
}

// -----------------------------------------------------------------------------
// Test 41: Zwei Tipps innerhalb des Tapping-Terms senden nur die Doppel-Tipp-Aktion
// -----------------------------------------------------------------------------
TEST(test_double_tap_sends_dtap_action) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  tapKeyAt(2, 1, 1000, 1050);
  setMillis(1100);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_ESC); // gehalten
  setMillis(1500);
  processDeferredKeys(millis());                       // langes Halten wird nicht zu Hold oder Tap
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  setMillis(2000);
  processDeferredKeys(millis());
  assert(countPresses(KEY_ESC) == 1);
  assert(countPresses('j') == 0);
  assert(!doubleTap[2][1].active && !doubleTap[2][1].waiting);
}

// -----------------------------------------------------------------------------
// Test 42: Eine andere Taste sendet den wartenden Tipp vorher (Zeichenreihenfolge bleibt)
// -----------------------------------------------------------------------------
TEST(test_double_tap_flushed_before_other_key) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  KEYMAP[0][2][0] = 'h';
  tapKeyAt(2, 1, 1000, 1050);
  tapKeyAt(2, 0, 1080, 1120);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'j');
  assert(bleKeyboard.pressHistory[1] == 'h');
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 42a: Ein Druck der anderen Hälfte sendet den wartenden Tipp vorher (flushAllDoubleTaps)
// -----------------------------------------------------------------------------
TEST(test_double_tap_flush_all_for_other_half) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  assert(!anyDoubleTapWaiting());
  tapKeyAt(2, 1, 1000, 1050);
  assert(anyDoubleTapWaiting() && bleKeyboard.pressHistory.empty());
  setMillis(1080);
  flushAllDoubleTaps();
  assert(countPresses('j') == 1 && bleKeyboard.pressedKeys.empty());
  assert(!anyDoubleTapWaiting() && !doubleTap[2][1].waiting);
  // Das Fenster ist zu: der Tick sendet nichts mehr
  setMillis(2000);
  processDeferredKeys(millis());
  assert(countPresses('j') == 1 && countPresses(KEY_ESC) == 0);
}

// -----------------------------------------------------------------------------
// Test 42b: Eine später ausgeführte Änderung (Master, SplitLocalDefer) zählt ab ihrer Scan-Zeit
// -----------------------------------------------------------------------------
TEST(test_replayed_press_keeps_scan_time_for_tapping_term) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 128 0", false); // J: Tap j, Hold Ctrl
  setMillis(1040);                                     // 40 ms zurückgehalten
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1000 + TAPPING_TERM_MS + 10);              // ab der Scan-Zeit länger als der Tapping-Term
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(countPresses(KEY_LEFT_CTRL) == 1 && countPresses('j') == 0);
}

// -----------------------------------------------------------------------------
// Test 43: Zweiter Druck nach Ablauf des Fensters, aber vor dem Tick: zwei Einzel-Tipps
// -----------------------------------------------------------------------------
TEST(test_double_tap_late_second_press_is_two_taps) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  tapKeyAt(2, 1, 1000, 1050);
  tapKeyAt(2, 1, 1050 + TAPPING_TERM_MS, 1050 + TAPPING_TERM_MS + 40);
  assert(countPresses('j') == 1);                      // erster Tipp nachgeholt, zweiter wartet
  assert(doubleTap[2][1].waiting);
  setMillis(2000);
  processDeferredKeys(millis());
  assert(countPresses('j') == 2);
  assert(countPresses(KEY_ESC) == 0);
}

// -----------------------------------------------------------------------------
// Test 44: Tap, Halten und Doppel-Tipp auf derselben Taste
// -----------------------------------------------------------------------------
TEST(test_double_tap_with_hold_action) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 128 177", false); // J: Tap j, Hold Ctrl, Doppel-Tipp Esc
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1000 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_LEFT_CTRL);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  assert(!doubleTap[2][1].waiting);                    // Hold startet kein Doppel-Tipp-Fenster
  setMillis(2000);
  processDeferredKeys(millis());
  assert(countPresses('j') == 0);
}

// -----------------------------------------------------------------------------
// Test 45: Doppel-Tipp-Taste ohne Halte-Aktion verhält sich beim Halten wie eine normale Taste
// -----------------------------------------------------------------------------
TEST(test_double_tap_without_hold_holds_tap_action) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1000 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'j');
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  assert(!doubleTap[2][1].waiting);
}

// -----------------------------------------------------------------------------
// Test 46: Doppel-Tipp ohne Tap-Aktion bleibt wirkungslos, Transparenz berücksichtigt alle drei Aktionen
// -----------------------------------------------------------------------------
TEST(test_double_tap_resolve_actions) {
  resetState();
  uint16_t tap, hold, dtap;
  DTAPMAP[1][2][1] = KEY_ESC;                          // Layer 1: nur Doppel-Tipp, kein Tap
  KEYMAP[0][2][1] = 'j';
  resolveKeyActions(1, 2, 1, tap, hold, dtap);
  assert(tap == 0 && hold == 0 && dtap == 0);          // nicht transparent, ohne Wirkung
  HOLDMAP[1][2][1] = KEY_LEFT_CTRL;                    // Hold ohne Tap: normale Taste, kein Doppel-Tipp
  resolveKeyActions(1, 2, 1, tap, hold, dtap);
  assert(tap == KEY_LEFT_CTRL && hold == 0 && dtap == 0);
  DTAPMAP[0][2][1] = KEY_TAB;
  resolveKeyActions(2, 2, 1, tap, hold, dtap);         // Layer 2 leer: Fallback auf Layer 0
  assert(tap == 'j' && hold == 0 && dtap == KEY_TAB);
}

// -----------------------------------------------------------------------------
// Test 47: Taste ohne Doppel-Tipp-Aktion sendet weiterhin sofort
// -----------------------------------------------------------------------------
TEST(test_key_without_double_tap_is_immediate) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 0", false);
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'j');
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(!doubleTap[2][1].waiting);
}

// -----------------------------------------------------------------------------
// Test 49: SET_KEY / GET_CONFIG übertragen die Doppel-Tipp-Aktion, SAVE_NVS speichert sie
// -----------------------------------------------------------------------------
TEST(test_double_tap_commands_and_persistence) {
  resetState();
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 1 2 1 106 128 177", false);
  assert(mockChar.value == "OK SET_KEY 1 2 1 106 128 177");
  assert(DTAPMAP[1][2][1] == KEY_ESC);
  handleConfigCommand("SET_KEY 1 2 1 106 128", false); // ohne dtap: Doppel-Tipp wird gelöscht
  assert(DTAPMAP[1][2][1] == 0);
  handleConfigCommand("SET_K 1 2 1 106 128 177 5", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);    // zu viele Argumente
  handleConfigCommand("SET_K 1 2 1 106 128 65536", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("SET_K 1 2 1 106 128 177", false);
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "OK SAVE_NVS");

  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool foundDtap = false;
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("DTAP_DATA:{\"l\":1,", 0) == 0 && n.find("[0,177,0,0,0,0,0]") != std::string::npos) foundDtap = true;
  }
  assert(foundDtap);
  assert(mockChar.notifications.back() == "CONFIG_SYNC_DONE");

  KEYMAP[1][2][1] = 0;                                  // Neustart: einkompilierte Defaults im RAM
  HOLDMAP[1][2][1] = 0;
  DTAPMAP[1][2][1] = 0;
  loadKeymapFromNVS();                                  // gleiche Defaults: NVS-Belegung bleibt
  assert(DTAPMAP[1][2][1] == KEY_ESC);
}

TEST(test_triple_tap_sends_only_ttap_action) {
  ttapSetup();
  assert(TTAPMAP[0][2][1] == KEY_TAB);
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1080, 1120);
  assert(bleKeyboard.pressHistory.empty());             // zweiter Tipp wartet auf einen dritten
  assert(anyDoubleTapWaiting());
  setMillis(1160);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);                        // dritter Druck im Fenster
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_TAB);  // gehalten
  setMillis(1200);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  setMillis(3000);
  processDeferredKeys(millis());
  assert(countPresses(KEY_TAB) == 1);
  assert(countPresses('j') == 0 && countPresses(KEY_ESC) == 0);
  assert(!anyDoubleTapWaiting());
}

TEST(test_triple_tap_two_taps_still_send_dtap_action_after_window) {
  ttapSetup();
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1080, 1120);
  setMillis(1120 + TAPPING_TERM_MS - 1);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory.empty());             // Fenster noch offen
  setMillis(1120 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(countPresses(KEY_ESC) == 1);
  assert(countPresses('j') == 0 && countPresses(KEY_TAB) == 0);
  assert(bleKeyboard.pressedKeys.empty() && !anyDoubleTapWaiting());
}

TEST(test_triple_tap_held_second_press_is_held_dtap_action) {
  ttapSetup();
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1080);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);                        // zweiter Druck, noch unentschieden
  assert(bleKeyboard.pressHistory.empty());
  setMillis(1080 + TAPPING_TERM_MS);
  processDeferredKeys(millis());                        // länger als der Term gehalten: Esc gedrückt
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_ESC);
  setMillis(1500);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  assert(countPresses(KEY_ESC) == 1 && countPresses(KEY_TAB) == 0 && countPresses('j') == 0);
}

TEST(test_triple_tap_held_second_press_released_late_before_tick) {
  ttapSetup();
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1080);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1080 + TAPPING_TERM_MS + 5);                // Loslassen vor dem Tick, aber nach dem Term
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(countPresses(KEY_ESC) == 1 && bleKeyboard.pressedKeys.empty());
  assert(!anyDoubleTapWaiting());
}

TEST(test_triple_tap_without_ttap_action_keeps_timing) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);  // nur Doppel-Tipp, keine Dreifach-Tipp-Aktion
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1080);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);                        // zweiter Druck: Esc sofort, ohne Wartezeit
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_ESC);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(countPresses(KEY_ESC) == 1 && countPresses('j') == 0);
  assert(!anyDoubleTapWaiting());                       // kein zweites Fenster
}

TEST(test_triple_tap_first_tap_only_sends_tap_after_window) {
  ttapSetup();
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1040 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  assert(countPresses('j') == 1 && countPresses(KEY_ESC) == 0 && countPresses(KEY_TAB) == 0);
}

TEST(test_triple_tap_other_key_flushes_second_tap_in_order) {
  ttapSetup();
  KEYMAP[0][2][0] = 'h';
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1080, 1120);                           // zweiter Tipp wartet
  tapKeyAt(2, 0, 1150, 1190);                           // andere Taste: erst Esc, dann h
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_ESC && bleKeyboard.pressHistory[1] == 'h');
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_triple_tap_other_half_flush_sends_second_tap) {
  ttapSetup();
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1080, 1120);
  assert(anyDoubleTapWaiting());                        // TAP_PENDING bleibt gesetzt
  setMillis(1130);
  flushAllDoubleTaps();                                 // Druck der anderen Hälfte
  assert(countPresses(KEY_ESC) == 1 && bleKeyboard.pressedKeys.empty());
  assert(!anyDoubleTapWaiting());
}

TEST(test_triple_tap_held_second_flushed_by_other_key) {
  ttapSetup();
  KEYMAP[0][2][0] = 'h';
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1080);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);                        // zweiter Druck gehalten, unentschieden
  assert(anyDoubleTapWaiting());
  setMillis(1100);
  keyState[2][0] = true;
  onMatrixKeyChange(2, 0, true);                        // andere Taste: Esc wird zuerst gedrückt
  assert(bleKeyboard.pressHistory.size() >= 2 && bleKeyboard.pressHistory[0] == KEY_ESC);
}

TEST(test_triple_tap_ttap_without_dtap_or_tap_has_no_effect) {
  resetState();
  handleConfigCommand(("SET_KTT 0 2 1 " + std::to_string(KEY_TAB)).c_str(), false);
  KEYMAP[0][2][1] = 'j';                                // Tap ohne Doppel-Tipp: Tipp sofort, TTAPMAP wirkungslos
  tapKeyAt(2, 1, 1000, 1040);
  assert(countPresses('j') == 1 && !anyDoubleTapWaiting());
  uint16_t t, h, d, tt;
  resolveKeyActions(0, 2, 1, t, h, d, tt);
  assert(tt == 0);
}

TEST(test_triple_tap_commands_get_config_and_persistence) {
  resetState();
  loadKeymapFromNVS();
  handleConfigCommand("SET_KTT 0 2 1 177", false);
  assert(TTAPMAP[0][2][1] == KEY_ESC);
  for (const char* bad : { "SET_KTT 0 2 1 65536", "SET_KTT 8 2 1 5", "SET_KTT 0 6 1 5", "SET_KTT 0 2 7 5", "SET_KTT 0 2 1", "SET_KTT 0 2 1 5 9", "SET_KTT 0 2 1 -1" }) {
    handleConfigCommand(bad, false);
    assert(mockChar.value == std::string("ERR ARGS ") + bad);
  }
  assert(TTAPMAP[0][2][1] == KEY_ESC);                  // fehlerhafte Befehle ändern nichts
  handleConfigCommand("SET_K 0 2 1 106 0 177 5", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);     // SET_K bleibt bei sechs Werten
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "OK SAVE_NVS");
  assert(preferences.getBytesLength("ttapmap") == sizeof(TTAPMAP));
  assert(!storedLayoutChecksumInvalid());

  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool found = false;
  for (const auto& n : mockChar.notifications)
    if (n.rfind("TTAP_DATA:{\"l\":0,", 0) == 0 && n.find("[0,0,0,0,0,0,0],[0,0,0,0,0,0,0],[0,177,0,0,0,0,0]") != std::string::npos) found = true;
  assert(found);

  TTAPMAP[0][2][1] = 0;                                 // Neustart: einkompilierte Defaults im RAM
  loadKeymapFromNVS();
  assert(TTAPMAP[0][2][1] == KEY_ESC);                  // gleiche Defaults: NVS-Belegung bleibt

  handleConfigCommand("CLEAR_TTAPS", false);
  assert(mockChar.value == "OK CLEAR_TTAPS");
  assert(TTAPMAP[0][2][1] == 0);
  handleConfigCommand("SAVE_NVS", false);
  assert(!preferences.isKey("ttapmap"));                // ohne Bedarf entfällt der Schlüssel
  assert(!storedLayoutChecksumInvalid());
}

TEST(test_triple_tap_checksum_and_fingerprint_count_ttapmap_only_when_set) {
  resetState();
  loadKeymapFromNVS();
  const uint32_t crcEmpty = nvsLayoutCrcOfRam();
  const uint32_t fpEmpty = keymapDefaultsFingerprint();
  TTAPMAP[0][2][1] = KEY_ESC;
  assert(nvsLayoutCrcOfRam() != crcEmpty);
  assert(keymapDefaultsFingerprint() != fpEmpty);
  TTAPMAP[0][2][1] = 0;
  assert(nvsLayoutCrcOfRam() == crcEmpty && keymapDefaultsFingerprint() == fpEmpty);   // leer: Stand älterer Firmware

  // Beschädigter Blob: die Prüfsumme meldet es und der Start fällt auf die Defaults zurück
  TTAPMAP[0][2][1] = KEY_ESC;
  assert(saveKeymapToNVS());
  assert(!storedLayoutChecksumInvalid());
  uint16_t bad[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
  bad[0][2][1] = KEY_TAB;
  preferences.putBytes("ttapmap", bad, sizeof(bad));
  assert(storedLayoutChecksumInvalid());
  Serial.clear();
  loadKeymapFromNVS();
  bool logged = false;
  for (const auto& l : Serial.outputLines)
    if (l.find("Checksumme ung") != std::string::npos) logged = true;
  assert(logged);
}

TEST(test_triple_tap_update_from_older_firmware_keeps_layout) {
  resetState();
  loadKeymapFromNVS();                                  // Zustand der Vorgänger-Firmware: kein "ttapmap", Summe über drei Blobs
  assert(!preferences.isKey("ttapmap"));
  assert(!storedLayoutChecksumInvalid());
  KEYMAP[0][2][2] = 'q';
  assert(saveKeymapToNVS());
  KEYMAP[0][2][2] = 0;
  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'q' && !storedLayoutChecksumInvalid());
}

TEST(test_triple_tap_compiled_in_defaults_survive_empty_save) {
  resetState();
  TTAPMAP[0][2][1] = KEY_ESC;                           // einkompilierte Defaults tragen eine Dreifach-Tipp-Aktion
  testDefaultsId = 0x77;
  loadKeymapFromNVS();
  assert(TTAPMAP[0][2][1] == KEY_ESC);
  handleConfigCommand("CLEAR_TTAPS", false);
  handleConfigCommand("SAVE_NVS", false);
  assert(preferences.getBytesLength("ttapmap") == sizeof(TTAPMAP));   // Null-Blob statt fehlendem Schlüssel
  assert(!storedLayoutChecksumInvalid());
  TTAPMAP[0][2][1] = KEY_ESC;                           // Neustart mit denselben Defaults
  testDefaultsId = 0x77;
  loadKeymapFromNVS();
  assert(TTAPMAP[0][2][1] == 0);
}

// Der späte Entscheid über den zweiten Druck meldet die Ebene des zweiten Drucks, nicht die aktuelle Ebene
TEST(test_triple_tap_held_second_press_reports_press_layer) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 257", false);   // Doppel-Tipp MO_1: das KEY_PRESS nennt die Ebene
  handleConfigCommand(("SET_KTT 0 2 1 " + std::to_string(KEY_TAB)).c_str(), false);
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1080);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);                        // zweiter Druck auf Ebene 0
  momentaryLayers[3] = true;                            // danach wechselt die Ebene (zum Beispiel durch die andere Hälfte)
  setMillis(1080 + TAPPING_TERM_MS);
  processDeferredKeys(millis());
  bool found = false;
  for (const auto& l : Serial.outputLines)
    if (l.rfind("KEY_PRESS:", 0) == 0 && l.find("\"key\":\"MO_1\"") != std::string::npos) {
      found = true;
      assert(l.find("\"layer\":0,") != std::string::npos);
    }
  assert(found);
}

// Ein eigener Tapping-Term der Taste gilt für das Fenster des dritten Drucks und für den Zeitpunkt des Nachholens
TEST(test_triple_tap_uses_per_key_tapping_term_for_third_tap_window) {
  ttapSetup();
  handleConfigCommand("SET_KT 0 2 1 400", false);
  assert(effectiveTapTerm(TAPTERMMAP[0][2][1]) == 400);
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1080, 1120);
  setMillis(1120 + 300);                                // länger als der Term der Hälfte, kürzer als der eigene Term
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory.empty() && anyDoubleTapWaiting());
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);                        // dritter Druck noch im eigenen Fenster
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_TAB);
  keyState[2][1] = false;
  setMillis(1120 + 320);
  onMatrixKeyChange(2, 1, false);
  assert(countPresses(KEY_TAB) == 1 && countPresses(KEY_ESC) == 0);
  // Ohne dritten Druck wird der zweite Tipp erst nach dem eigenen Term nachgeholt
  ttapSetup();
  handleConfigCommand("SET_KT 0 2 1 400", false);
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1080, 1120);
  setMillis(1120 + 399);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory.empty());
  setMillis(1120 + 400);
  processDeferredKeys(millis());
  assert(countPresses(KEY_ESC) == 1 && countPresses(KEY_TAB) == 0);
}

// Migration einer Belegung ohne Prüfsumme mit einkompilierten Dreifach-Tipp-Aktionen: der Blob "ttapmap" steht vor
// der Summe, sonst setzt der nächste Start die Belegung des Nutzers zurück
TEST(test_triple_tap_migration_writes_ttapmap_before_checksum) {
  resetState();
  TTAPMAP[0][2][1] = KEY_ESC;                           // einkompilierte Defaults tragen eine Dreifach-Tipp-Aktion
  testDefaultsId = 0;
  KEYMAP[0][2][2] = 'q';
  preferences.putBytes("keymap", KEYMAP, sizeof(KEYMAP));
  preferences.putBytes("holdmap", HOLDMAP, sizeof(HOLDMAP));
  preferences.putBytes("dtapmap", DTAPMAP, sizeof(DTAPMAP));
  preferences.putUInt("defaults_fp", keymapDefaultsFingerprint());
  assert(!preferences.isKey("keymap_crc") && !preferences.isKey("ttapmap"));
  loadKeymapFromNVS();
  assert(preferences.isKey("keymap_crc") && preferences.isKey("ttapmap"));
  assert(!storedLayoutChecksumInvalid());
  TTAPMAP[0][2][1] = KEY_ESC;
  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'q');                       // die Belegung des Nutzers bleibt
}

// SET_K und SET_KEY ohne Doppel-Tipp-Aktion löschen eine verwaiste Dreifach-Tipp-Aktion
TEST(test_triple_tap_set_k_without_dtap_clears_orphan_ttap) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  handleConfigCommand(("SET_KTT 0 2 1 " + std::to_string(KEY_TAB)).c_str(), false);
  assert(TTAPMAP[0][2][1] == KEY_TAB);
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);  // mit Doppel-Tipp-Aktion bleibt sie
  assert(TTAPMAP[0][2][1] == KEY_TAB);
  handleConfigCommand("SET_K 0 2 1 106 0 0", false);
  assert(TTAPMAP[0][2][1] == 0);
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);  // kehrt nach erneutem Setzen nicht zurück
  assert(TTAPMAP[0][2][1] == 0);
  handleConfigCommand(("SET_KTT 0 2 1 " + std::to_string(KEY_TAB)).c_str(), false);
  handleConfigCommand("SET_KEY 0 2 1 106 0 0", false);
  assert(TTAPMAP[0][2][1] == 0);
}

TEST(test_triple_tap_fw_version_is_raised) {
  assert(DACTYL_FW_VERSION >= 65);
}

// -----------------------------------------------------------------------------
// Konfigurierbarer Tapping-Term: SET_TAPPING_TERM, NVS, GET_INFO, Mod-Tap und Doppel-Tipp
// -----------------------------------------------------------------------------
TEST(test_configurable_tapping_term) {
  resetState();
  handleConfigCommand("SET_TAPPING_TERM 99", false);
  assert(mockChar.value == "ERR ARGS SET_TAPPING_TERM 99");
  handleConfigCommand("SET_TAPPING_TERM 501", false);
  assert(mockChar.value == "ERR ARGS SET_TAPPING_TERM 501");
  assert(tappingTermMs == 200);

  handleConfigCommand("SET_TAPPING_TERM 300", false);
  assert(mockChar.value == "OK SET_TAPPING_TERM 300");
  assert(tappingTermMs == 300);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"tapping_term_ms\":300") != std::string::npos);

  // Neustart simulieren: der gespeicherte Wert überschreibt den einkompilierten
  tappingTermMs = 200;
  loadKeymapFromNVS();
  assert(tappingTermMs == 300);

  // Mod-Tap: Halten über 200 ms bleibt bei 300 ms noch unentschieden, Loslassen sendet den Tap
  handleConfigCommand("SET_K 0 5 3 32 128", false); // Tap = Space, Hold = Left Ctrl
  bleKeyboard.pressHistory.clear();
  setMillis(1000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  setMillis(1250);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory.empty());
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);
  assert(countPresses(' ') == 1);
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  // Ab 300 ms entscheidet die Taste als Hold
  setMillis(2000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  setMillis(2300);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  keyState[5][3] = false;
  onMatrixKeyChange(5, 3, false);

  // Doppel-Tipp: zweiter Tipp nach 250 ms liegt im 300-ms-Fenster
  handleConfigCommand("SET_K 0 2 1 106 0 177", false); // J: Tap = j, Doppel-Tipp = Esc
  bleKeyboard.pressHistory.clear();
  tapKeyAt(2, 1, 3000, 3050);
  tapKeyAt(2, 1, 3300, 3350);
  assert(countPresses(KEY_ESC) == 1);
  assert(countPresses('j') == 0);
}

// Grenzen des Tapping-Terms: 100 und 500 sind gültig, ein gespeicherter Wert außerhalb gilt nicht
TEST(test_tapping_term_bounds_and_stored_out_of_range) {
  resetState();
  handleConfigCommand("SET_TAPPING_TERM 100", false);
  assert(mockChar.value == "OK SET_TAPPING_TERM 100");
  assert(tappingTermMs == 100);
  handleConfigCommand("SET_TAPPING_TERM 500", false);
  assert(mockChar.value == "OK SET_TAPPING_TERM 500");
  assert(tappingTermMs == 500);

  // Ein gespeicherter Wert außerhalb des Bereichs (alte oder defekte NVS) lässt den Standardwert stehen
  resetState();
  Preferences::uintStore["tap_term"] = 50;
  assert(preferences.isKey("tap_term") && preferences.getUShort("tap_term", 0) == 50);
  tappingTermMs = 300; // ein angewendeter Wert 50 wäre sichtbar, ein ungeprüfter Rückfall ebenso
  loadKeymapFromNVS();
  assert(tappingTermMs == 300);
  Preferences::uintStore["tap_term"] = 501;
  loadKeymapFromNVS();
  assert(tappingTermMs == 300);
  // Gegenprobe: ein gültiger gespeicherter Wert wird übernommen
  Preferences::uintStore["tap_term"] = 450;
  loadKeymapFromNVS();
  assert(tappingTermMs == 450);
}

// -----------------------------------------------------------------------------
// Tapping-Term je Taste (TAPTERMMAP, SET_KT): 0 = Wert der Hälfte
// -----------------------------------------------------------------------------
TEST(test_tapping_term_per_key_resolution) {
  resetState();
  // Zwei gleiche Mod-Tap-Tasten; nur J hat einen eigenen Term von 300 ms, die Hälfte hat 200 ms
  handleConfigCommand("SET_K 0 2 1 106 128", false);   // J: Tap j, Hold Left Ctrl
  handleConfigCommand("SET_K 0 2 2 107 129", false);   // K: Tap k, Hold Left Shift
  handleConfigCommand("SET_KT 0 2 1 300", false);
  assert(TAPTERMMAP[0][2][1] == 300 && TAPTERMMAP[0][2][2] == 0);
  bleKeyboard.pressHistory.clear();

  // J: bei 250 ms noch unentschieden, Loslassen ergibt einen Tap
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1250);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(countPresses('j') == 1);
  assert(countPresses(KEY_LEFT_CTRL) == 0);

  // K ohne eigenen Wert: nach 250 ms (> 200 ms der Hälfte) ist es ein Hold
  setMillis(2000);
  keyState[2][2] = true;
  onMatrixKeyChange(2, 2, true);
  setMillis(2250);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_SHIFT) == 1);
  keyState[2][2] = false;
  onMatrixKeyChange(2, 2, false);
  assert(countPresses('k') == 0);

  // J erreicht den eigenen Term von 300 ms und wird Hold
  setMillis(3000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(3300);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);

  // Das Loslassen allein (ohne Tick) entscheidet nach dem eigenen Term ebenfalls als Hold
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 128", false);
  handleConfigCommand("SET_KT 0 2 1 300", false);
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1299);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(countPresses('j') == 1 && countPresses(KEY_LEFT_CTRL) == 0);
}

TEST(test_tapping_term_per_key_double_tap_window) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false); // J: Tap j, Doppel-Tipp Esc
  handleConfigCommand("SET_KT 0 2 1 400", false);
  bleKeyboard.pressHistory.clear();
  // Zweiter Tipp 350 ms nach dem ersten Loslassen: im Fenster von 400 ms, außerhalb von 200 ms
  tapKeyAt(2, 1, 1000, 1050);
  tapKeyAt(2, 1, 1400, 1450);
  assert(countPresses(KEY_ESC) == 1);
  assert(countPresses('j') == 0);

  // Ohne eigenen Wert gilt der Wert der Hälfte: derselbe Abstand ergibt zwei Einzel-Tipps
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  bleKeyboard.pressHistory.clear();
  tapKeyAt(2, 1, 1000, 1050);
  tapKeyAt(2, 1, 1400, 1450);
  setMillis(2000);
  processDeferredKeys(millis());
  assert(countPresses(KEY_ESC) == 0);
  assert(countPresses('j') == 2);
}

TEST(test_tapping_term_per_key_commands_and_nvs) {
  resetState();
  handleConfigCommand("SET_KT 0 2 1 99", false);
  assert(mockChar.value == "ERR ARGS SET_KT 0 2 1 99");
  handleConfigCommand("SET_KT 0 2 1 501", false);
  assert(mockChar.value == "ERR ARGS SET_KT 0 2 1 501");
  handleConfigCommand("SET_KT 8 2 1 300", false);
  assert(mockChar.value == "ERR ARGS SET_KT 8 2 1 300");
  handleConfigCommand("SET_KT 0 2 1 300 7", false);
  assert(mockChar.value == "ERR ARGS SET_KT 0 2 1 300 7");
  assert(TAPTERMMAP[0][2][1] == 0);
  handleConfigCommand("SET_KT 0 2 1 100", false);
  handleConfigCommand("SET_KT 1 3 4 500", false);
  assert(TAPTERMMAP[0][2][1] == 100 && TAPTERMMAP[1][3][4] == 500);

  // GET_CONFIG meldet die Werte je Ebene
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool foundL0 = false, foundL1 = false;
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("TERM_DATA:{\"l\":0,", 0) == 0 && n.find("[0,0,0,0,0,0,0],[0,0,0,0,0,0,0],[0,100,0,") != std::string::npos) foundL0 = true;
    if (n.rfind("TERM_DATA:{\"l\":1,", 0) == 0 && n.find("[0,0,0,0,500,0,0]") != std::string::npos) foundL1 = true;
  }
  assert(foundL0 && foundL1);

  // Ohne SAVE_NVS bleibt der NVS leer; danach überlebt der Wert einen Neustart
  assert(!preferences.isKey("tapterms"));
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "OK SAVE_NVS");
  assert(preferences.getBytesLength("tapterms") == sizeof(TAPTERMMAP));
  memset(TAPTERMMAP, 0, sizeof(TAPTERMMAP));
  loadKeymapFromNVS();
  assert(TAPTERMMAP[0][2][1] == 100 && TAPTERMMAP[1][3][4] == 500);

  // CLEAR_TAP_TERMS + SAVE_NVS entfernt den Schlüssel: danach gilt überall der Wert der Hälfte
  handleConfigCommand("CLEAR_TAP_TERMS", false);
  assert(mockChar.value == "OK CLEAR_TAP_TERMS");
  assert(TAPTERMMAP[0][2][1] == 0);
  handleConfigCommand("SAVE_NVS", false);
  assert(!preferences.isKey("tapterms"));
  loadKeymapFromNVS();
  assert(TAPTERMMAP[0][2][1] == 0);

  // Ungültiger gespeicherter Wert zählt als 0, ein fehlender Schlüssel lässt alles beim Alten
  std::vector<uint8_t> raw(sizeof(TAPTERMMAP), 0);
  uint16_t bad = 50, good = 250;
  memcpy(raw.data(), &bad, sizeof(bad));
  memcpy(raw.data() + sizeof(uint16_t), &good, sizeof(good));
  Preferences::bytesStore["tapterms"] = raw;
  loadKeymapFromNVS();
  assert(TAPTERMMAP[0][0][0] == 0 && TAPTERMMAP[0][0][1] == 250);
}

// Einkompilierte Terme dürfen nach CLEAR_TAP_TERMS + SAVE_NVS nicht beim nächsten Start zurückkommen
TEST(test_tapping_term_per_key_cleared_compiled_in_terms_stay_cleared) {
  resetState();
  TAPTERMMAP[0][2][1] = 300;                 // einkompilierter Wert (Flash aus dem Repository)
  loadKeymapFromNVS();                       // erster Start: Defaults landen im NVS
  assert(TAPTERMMAP[0][2][1] == 300);
  handleConfigCommand("CLEAR_TAP_TERMS", false);
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "OK SAVE_NVS");
  assert(preferences.isKey("tapterms"));     // Null-Blob statt fehlendem Schlüssel
  // Neustart: die Firmware trägt wieder den einkompilierten Wert, der NVS hat Vorrang
  TAPTERMMAP[0][2][1] = 300;
  nvsCompiledIn.tapTerms = false;
  loadKeymapFromNVS();
  assert(TAPTERMMAP[0][2][1] == 0);
  assert(!anyKeyTapTerm());
}

// Eine transparente Taste auf Ebene 1 erbt den Term von Ebene 0 wie ihre Aktionen
TEST(test_tapping_term_per_key_transparent_key_inherits_layer0_term) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 128", false);   // Ebene 0: J, Hold Ctrl
  handleConfigCommand("SET_KT 0 2 1 300", false);
  handleConfigCommand("SET_K 1 2 1 0", false);         // Ebene 1: transparent
  assert(resolveKeyTapTerm(1, 2, 1) == 300);
  assert(resolveKeyTapTerm(0, 2, 1) == 300);
  handleConfigCommand("SET_K 1 2 1 107", false);       // Ebene 1: eigene Taste, kein eigener Term
  assert(resolveKeyTapTerm(1, 2, 1) == 0);
}

TEST(test_tapping_term_per_key_fingerprint_and_defaults) {
  resetState();
  uint32_t base = keymapDefaultsFingerprint();
  TAPTERMMAP[0][2][1] = 300;
  assert(keymapDefaultsFingerprint() != base);          // belegte Terme gehören zur Belegung
  TAPTERMMAP[0][2][1] = 0;
  assert(keymapDefaultsFingerprint() == base);          // leer = Fingerprint der Firmware davor

  // Ein Flash aus der App (ID != 0) ersetzt gespeicherte Terme durch die einkompilierten
  resetState();
  TAPTERMMAP[0][2][1] = 300;
  handleConfigCommand("SAVE_NVS", false);
  memset(TAPTERMMAP, 0, sizeof(TAPTERMMAP));
  testDefaultsId = 77;
  loadKeymapFromNVS();
  assert(TAPTERMMAP[0][2][1] == 0);
  assert(!preferences.isKey("tapterms"));
  testDefaultsId = 0;
}


// -----------------------------------------------------------------------------
// Mod-Tap über beide Hälften, Master-Seite: ein Druck der linken Hälfte entscheidet offene Mod-Tap-Tasten als Halten
// (resolveAllPendingTapHoldsAsHold, anyTapHoldPending)
// -----------------------------------------------------------------------------
TEST(test_cross_half_press_decides_open_mod_tap_key_as_hold_layer) {
  resetState();
  // Rechts R5C0: Tap = Delete, Hold = MO_1. Die linke Taste meldet sich, bevor der Tapping-Term abläuft.
  KEYMAP[0][5][0] = KEY_DELETE;
  HOLDMAP[0][5][0] = ACT_MO_1;
  setMillis(1000);
  keyState[5][0] = true;
  onMatrixKeyChange(5, 0, true);
  assert(anyTapHoldPending() && getActiveLayer() == 0);
  assert(bleKeyboard.pressHistory.empty());                  // unentschieden: nichts am Host
  // Ein Druck der anderen Hälfte (onSplitBeforeLeftPress): vor ihm entscheiden
  setMillis(1030);
  resolveAllPendingTapHoldsAsHold();
  assert(!anyTapHoldPending());
  assert(getActiveLayer() == 1 && momentaryLayers[1]);       // die linke Taste sieht Ebene 1
  assert(bleKeyboard.pressHistory.empty());                  // auch jetzt kein Delete: der Tipp entfällt
  // Loslassen nach der Entscheidung: kein nachträglicher Tipp (Delete)
  setMillis(1200);
  keyState[5][0] = false;
  onMatrixKeyChange(5, 0, false);
  assert(bleKeyboard.pressHistory.empty());
  assert(getActiveLayer() == 0 && !momentaryLayers[1]);
}

TEST(test_cross_half_press_without_hold_action_changes_nothing) {
  resetState();
  KEYMAP[0][2][1] = 'j';
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(!anyTapHoldPending());
  resolveAllPendingTapHoldsAsHold();                          // nichts offen
  assert(getActiveLayer() == 0);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'j');
}

TEST(test_cross_half_press_decides_every_open_key_not_only_one) {
  resetState();
  // Zwei offene Mod-Tap-Tasten (Ctrl und Layer): beide gelten als Halten
  KEYMAP[0][5][3] = ' ';
  HOLDMAP[0][5][3] = KEY_LEFT_CTRL;
  KEYMAP[0][5][0] = KEY_DELETE;
  HOLDMAP[0][5][0] = ACT_MO_2;
  setMillis(1000);
  keyState[5][3] = true;
  onMatrixKeyChange(5, 3, true);
  setMillis(1010);
  keyState[5][0] = true;                                      // die zweite Taste entscheidet die erste schon
  onMatrixKeyChange(5, 0, true);
  assert(tapHold[5][3].holdActive && tapHold[5][0].pending);   // eine ist offen
  assert(anyTapHoldPending());
  setMillis(1020);
  resolveAllPendingTapHoldsAsHold();
  assert(!anyTapHoldPending() && tapHold[5][0].holdActive);
  assert(getActiveLayer() == 2);
}

TEST(test_cross_half_resolve_after_tap_decision_is_a_noop) {
  resetState();
  // Die Taste ist schon als Tipp entschieden (schnell losgelassen): ein späteres HOLD_RESOLVE ändert nichts
  KEYMAP[0][5][0] = KEY_DELETE;
  HOLDMAP[0][5][0] = ACT_MO_1;
  setMillis(1000);
  keyState[5][0] = true;
  onMatrixKeyChange(5, 0, true);
  setMillis(1050);
  keyState[5][0] = false;
  onMatrixKeyChange(5, 0, false);
  assert(!anyTapHoldPending());
  size_t history = bleKeyboard.pressHistory.size();
  resolveAllPendingTapHoldsAsHold();
  assert(bleKeyboard.pressHistory.size() == history && getActiveLayer() == 0);
}

TEST(test_cross_half_resolve_is_idempotent) {
  resetState();
  KEYMAP[0][5][0] = KEY_DELETE;
  HOLDMAP[0][5][0] = ACT_MO_1;
  setMillis(1000);
  keyState[5][0] = true;
  onMatrixKeyChange(5, 0, true);
  resolveAllPendingTapHoldsAsHold();
  resolveAllPendingTapHoldsAsHold();                          // ein Retry-Duplikat von HOLD_RESOLVE
  assert(getActiveLayer() == 1 && !anyTapHoldPending() && bleKeyboard.pressHistory.empty());
}

// Mod-Tap: Halten löst die Bewegung aus, Loslassen beendet sie; ein Tipp bewegt nichts
TEST(test_mouse_move_as_hold_action_moves_and_stops) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_MOUSE_DOWN;
  bleKeyboard.mouseMoves.clear();
  setMillis(1000);
  keyState[2][1] = true;
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1100);
  assert(bleKeyboard.mouseMoves.empty());          // noch im Tapping-Term
  setMillis(1300);
  processDeferredKeys(1300);                       // Tapping-Term abgelaufen: Halten gilt
  processDeferredKeys(1400);
  assert(!bleKeyboard.mouseMoves.empty());
  assert(bleKeyboard.mouseMoves.back().first == 0 && bleKeyboard.mouseMoves.back().second > 0);
  keyState[2][1] = false;
  applyMatrixKeyChange(2, 1, false, 1450);
  size_t n = bleKeyboard.mouseMoves.size();
  processDeferredKeys(1600);
  assert(bleKeyboard.mouseMoves.size() == n);
}

TEST(test_hold_tap_mode_hold_on_other_key_press) {
  resetState();
  holdTapMode = 0; // HOLD_MODE_OTHER_KEY_PRESS
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';

  // Rolled typing: A down -> B down -> A up -> B up (all within tapping term)
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000); // Mod-Tap A down
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050); // B down
  setMillis(1080);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1080); // A up
  setMillis(1120);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120); // B up

  // In Mode 0: B down immediately forced A to Hold (Ctrl + B)
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL);
  assert(bleKeyboard.pressHistory[1] == 'b');
}

TEST(test_hold_flavor_per_key_overrides_only_that_key) {
  resetState();
  holdTapMode = 0;                       // Hälfte: sofort bei zweiter Taste
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c'; HOLDMAP[0][2][2] = KEY_LEFT_CTRL;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 1 2", false);   // nur R2C1: Permissive (Modus 1 + 1)
  assert(HOLDFLAVORMAP[0][2][1] == 2 && HOLDFLAVORMAP[0][2][2] == 0);

  holdFlavorRoll(2, 1);                  // R2C1 mit eigener Variante: Rollen ergibt a, b
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a' && bleKeyboard.pressHistory[1] == 'b');

  resetState();
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c'; HOLDMAP[0][2][2] = KEY_LEFT_CTRL;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 1 2", false);
  holdFlavorRoll(2, 2);                  // R2C2 ohne Variante bleibt beim Modus der Hälfte: Ctrl + b
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == 'b');
}

TEST(test_hold_flavor_per_key_overrides_half_mode_both_ways) {
  // Hälfte Permissive, Taste auf "sofort bei zweiter Taste" (Wert 1): nur diese Taste wird Ctrl
  resetState();
  holdTapMode = 1;
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c'; HOLDMAP[0][2][2] = KEY_LEFT_CTRL;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 1 1", false);
  holdFlavorRoll(2, 1);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == 'b');

  resetState();
  holdTapMode = 1;
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c'; HOLDMAP[0][2][2] = KEY_LEFT_CTRL;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 1 1", false);
  holdFlavorRoll(2, 2);                  // Taste ohne Variante: Permissive der Hälfte, Rollen ergibt a/c, b
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'c' && bleKeyboard.pressHistory[1] == 'b');
}

TEST(test_hold_flavor_per_key_tap_preferred_buffers_next_key) {
  // Hälfte "sofort", Taste Tap Preferred (Wert 3): der nächste Druck wird gepuffert, Rollen ergibt a, b
  resetState();
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 1 3", false);
  holdFlavorRoll(2, 1);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a' && bleKeyboard.pressHistory[1] == 'b');
}

TEST(test_hold_flavor_per_key_mixed_pending_keys_resolve_by_own_mode) {
  // Zwei offene Tasten: R2C1 Modus 0 (Hälfte), R2C2 Tap Preferred. Ein Druck löst nur R2C1 als Hold.
  resetState();
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c'; HOLDMAP[0][2][2] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 2 3", false);
  setMillis(1000);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1000);   // Tap Preferred, offen
  setMillis(1010);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1010);   // wird gepuffert, solange R2C2 offen ist
  assert(tapHold[2][2].pending);
  setMillis(1500);                                              // Tapping-Term abgelaufen: R2C2 wird Hold
  tapHoldTick(1500);
  assert(tapHold[2][2].holdActive);
}

TEST(test_hold_flavor_per_key_release_path_uses_key_mode) {
  // Hälfte Modus 0, Taste Permissive: verschachteltes Drücken und Loslassen von B entscheidet A als Hold
  resetState();
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a'; HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][5] = 'b';
  handleConfigCommand("SET_KF 0 2 1 2", false);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][5] = true; onMatrixKeyChange(2, 5, true, 1050);
  assert(tapHold[2][1].pending);                                // Modus 0 hätte A schon als Hold entschieden
  setMillis(1080);
  keyState[2][5] = false; onMatrixKeyChange(2, 5, false, 1080); // volles Paar: A wird Hold
  assert(tapHold[2][1].holdActive);
}

TEST(test_hold_flavor_per_key_commands_and_nvs) {
  resetState();
  assert(isValidKeyHoldFlavor(0) && isValidKeyHoldFlavor(HOLD_FLAVOR_MAX));
  assert(!isValidKeyHoldFlavor(HOLD_FLAVOR_MAX + 1) && !isValidKeyHoldFlavor(-1));
  handleConfigCommand("SET_KF 0 2 1 4", false);
  assert(mockChar.value == "ERR ARGS SET_KF 0 2 1 4");
  handleConfigCommand("SET_KF 8 2 1 1", false);
  assert(mockChar.value == "ERR ARGS SET_KF 8 2 1 1");
  handleConfigCommand("SET_KF 0 2 1 1 7", false);
  assert(mockChar.value == "ERR ARGS SET_KF 0 2 1 1 7");
  assert(HOLDFLAVORMAP[0][2][1] == 0);
  handleConfigCommand("SET_KF 0 2 1 2", false);
  handleConfigCommand("SET_KF 1 3 4 3", false);
  assert(HOLDFLAVORMAP[0][2][1] == 2 && HOLDFLAVORMAP[1][3][4] == 3);

  // GET_CONFIG meldet die Werte je Ebene
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool foundL0 = false, foundL1 = false;
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("FLAVOR_DATA:{\"l\":0,", 0) == 0 && n.find("[0,2,0,0,0,0,0]") != std::string::npos) foundL0 = true;
    if (n.rfind("FLAVOR_DATA:{\"l\":1,", 0) == 0 && n.find("[0,0,0,0,3,0,0]") != std::string::npos) foundL1 = true;
  }
  assert(foundL0 && foundL1);

  // Ohne SAVE_NVS bleibt der NVS leer; danach überlebt der Wert einen Neustart
  assert(!preferences.isKey("holdflv"));
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "OK SAVE_NVS");
  assert(preferences.getBytesLength("holdflv") == sizeof(HOLDFLAVORMAP));
  memset(HOLDFLAVORMAP, 0, sizeof(HOLDFLAVORMAP));
  loadKeymapFromNVS();
  assert(HOLDFLAVORMAP[0][2][1] == 2 && HOLDFLAVORMAP[1][3][4] == 3);

  // CLEAR_HOLD_FLAVORS + SAVE_NVS entfernt den Schlüssel
  handleConfigCommand("CLEAR_HOLD_FLAVORS", false);
  assert(mockChar.value == "OK CLEAR_HOLD_FLAVORS");
  assert(HOLDFLAVORMAP[0][2][1] == 0);
  handleConfigCommand("SAVE_NVS", false);
  assert(!preferences.isKey("holdflv"));
  loadKeymapFromNVS();
  assert(HOLDFLAVORMAP[0][2][1] == 0);

  // Ungültiger gespeicherter Wert zählt als 0
  std::vector<uint8_t> raw(sizeof(HOLDFLAVORMAP), 0);
  uint16_t bad = 9, good = 2;
  memcpy(raw.data(), &bad, sizeof(bad));
  memcpy(raw.data() + sizeof(uint16_t), &good, sizeof(good));
  Preferences::bytesStore["holdflv"] = raw;
  loadKeymapFromNVS();
  assert(HOLDFLAVORMAP[0][0][0] == 0 && HOLDFLAVORMAP[0][0][1] == 2);
}

TEST(test_hold_flavor_per_key_cleared_compiled_in_stay_cleared_and_fingerprint) {
  resetState();
  uint32_t base = keymapDefaultsFingerprint();
  HOLDFLAVORMAP[0][2][1] = 2;
  assert(keymapDefaultsFingerprint() != base);
  HOLDFLAVORMAP[0][2][1] = 0;
  assert(keymapDefaultsFingerprint() == base);          // leer = Fingerprint der Firmware davor

  HOLDFLAVORMAP[0][2][1] = 2;                           // einkompilierter Wert
  loadKeymapFromNVS();
  handleConfigCommand("CLEAR_HOLD_FLAVORS", false);
  handleConfigCommand("SAVE_NVS", false);
  assert(preferences.isKey("holdflv"));                 // Null-Blob statt fehlendem Schlüssel
  HOLDFLAVORMAP[0][2][1] = 2;
  nvsCompiledIn.holdFlavors = false;
  loadKeymapFromNVS();
  assert(HOLDFLAVORMAP[0][2][1] == 0 && !anyKeyHoldFlavor());
}

TEST(test_hold_flavor_per_key_transparent_key_inherits_layer0_flavor) {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 0", false);
  handleConfigCommand("SET_K 0 2 1 97 128 0", false);
  handleConfigCommand("SET_KF 0 2 1 2", false);
  assert(resolveKeyHoldFlavor(0, 2, 1) == 2);
  assert(resolveKeyHoldFlavor(1, 2, 1) == 2);           // Ebene 1 leer: erbt von Ebene 0
  handleConfigCommand("SET_K 1 2 1 107", false);
  assert(resolveKeyHoldFlavor(1, 2, 1) == 0);
}

TEST(test_quick_tap_per_key_off_on_space_never_holds_on_double_tap) {
  quickTapPerKeySetup();
  handleConfigCommand("SET_KQ 0 2 1 1", false);   // Space: Quick-Tap aus
  assert(QUICKTAPMAP[0][2][1] == 1 && QUICKTAPMAP[0][2][2] == 0);
  tapKeyAt(2, 1, 1000, 1040);
  assert(countPresses(' ') == 1);
  setMillis(1100);                                // 60 ms nach dem Tipp: ohne Override wäre es ein gehaltener Tipp
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses(' ') == 1);                 // kein Quick-Tap: wartet auf die Entscheidung
  assert(!quickTapHeld[2][1]);
  setMillis(1140);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  processDeferredKeys(millis());
  assert(countPresses(' ') == 2);                 // zweiter Tipp
  assert(countPresses(KEY_LEFT_SHIFT) == 0);      // nie Hold
  // A (150 ms der Hälfte) bleibt ein Quick-Tap
  tapKeyAt(2, 2, 2000, 2040);
  setMillis(2100);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  assert(countPresses('a') == 2 && quickTapHeld[2][2]);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false);
}

TEST(test_quick_tap_per_key_own_term_overrides_half_both_ways) {
  quickTapPerKeySetup();
  handleConfigCommand("SET_KQ 0 2 2 40", false);  // A: nur 40 ms
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1100);                                // 60 ms >= 40 ms
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  assert(!quickTapHeld[2][2] && countPresses('a') == 1);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false);
  processDeferredKeys(millis());
  // Hälfte aus (0), Taste mit eigenem Wert: Quick-Tap gilt für diese Taste
  resetState();
  KEYMAP[0][2][2] = 'a';  HOLDMAP[0][2][2] = KEY_LEFT_CTRL;
  quickTapMs = 0;
  handleConfigCommand("SET_KQ 0 2 2 200", false);
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1100);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  assert(quickTapHeld[2][2] && countPresses('a') == 2);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false);
  setMillis(1150);                                // Loslassen des gehaltenen Tipps startet das Fenster neu
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  assert(quickTapHeld[2][2]);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false);
}

TEST(test_quick_tap_per_key_commands_and_nvs) {
  resetState();
  assert(isValidKeyQuickTap(0) && isValidKeyQuickTap(1) && isValidKeyQuickTap(10) && isValidKeyQuickTap(QUICK_TAP_MAX_MS));
  assert(!isValidKeyQuickTap(2) && !isValidKeyQuickTap(9) && !isValidKeyQuickTap(QUICK_TAP_MAX_MS + 1) && !isValidKeyQuickTap(-1));
  handleConfigCommand("SET_KQ 0 2 1 501", false);
  assert(mockChar.value == "ERR ARGS SET_KQ 0 2 1 501");
  handleConfigCommand("SET_KQ 8 2 1 1", false);
  assert(mockChar.value == "ERR ARGS SET_KQ 8 2 1 1");
  handleConfigCommand("SET_KQ 0 2 1 1 7", false);
  assert(mockChar.value == "ERR ARGS SET_KQ 0 2 1 1 7");
  assert(QUICKTAPMAP[0][2][1] == 0);
  handleConfigCommand("SET_KQ 0 2 1 1", false);
  handleConfigCommand("SET_KQ 1 3 4 120", false);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool foundL0 = false, foundL1 = false;
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("QTAP_DATA:{\"l\":0,", 0) == 0 && n.find("[0,1,0,0,0,0,0]") != std::string::npos) foundL0 = true;
    if (n.rfind("QTAP_DATA:{\"l\":1,", 0) == 0 && n.find("[0,0,0,0,120,0,0]") != std::string::npos) foundL1 = true;
  }
  assert(foundL0 && foundL1);
  handleConfigCommand("SAVE_NVS", false);
  assert(preferences.getBytesLength("quickflv") == sizeof(QUICKTAPMAP));
  memset(QUICKTAPMAP, 0, sizeof(QUICKTAPMAP));
  loadKeymapFromNVS();
  assert(QUICKTAPMAP[0][2][1] == 1 && QUICKTAPMAP[1][3][4] == 120);
  handleConfigCommand("CLEAR_QUICK_TAPS", false);
  assert(mockChar.value == "OK CLEAR_QUICK_TAPS");
  handleConfigCommand("SAVE_NVS", false);
  assert(!preferences.isKey("quickflv"));
  // Fingerprint: leer = Fingerprint der Firmware davor
  uint32_t base = keymapDefaultsFingerprint();
  QUICKTAPMAP[0][2][1] = 1;
  assert(keymapDefaultsFingerprint() != base);
  QUICKTAPMAP[0][2][1] = 0;
  assert(keymapDefaultsFingerprint() == base);
  // Transparente Taste erbt den Wert von Ebene 0
  handleConfigCommand("SET_K 0 2 1 97 128 0", false);
  handleConfigCommand("SET_KQ 0 2 1 1", false);
  assert(resolveKeyQuickTap(1, 2, 1) == 1);
  handleConfigCommand("SET_K 1 2 1 107", false);
  assert(resolveKeyQuickTap(1, 2, 1) == 0);
}

TEST(test_quick_tap_per_key_nvs_invalid_values_and_compiled_in_zero_blob) {
  resetState();
  // Ungültiger gespeicherter Wert zählt als 0 (2 und 9 liegen außerhalb von 0, 1, 10..500)
  std::vector<uint8_t> raw(sizeof(QUICKTAPMAP), 0);
  uint16_t bad = 9, bad2 = 2, good = 150;
  memcpy(raw.data(), &bad, sizeof(bad));
  memcpy(raw.data() + sizeof(uint16_t), &bad2, sizeof(bad2));
  memcpy(raw.data() + 2 * sizeof(uint16_t), &good, sizeof(good));
  handleConfigCommand("SAVE_NVS", false);       // gespeicherte Keymap: der Start lädt den NVS statt der Defaults
  Preferences::bytesStore["quickflv"] = raw;
  loadKeymapFromNVS();
  assert(QUICKTAPMAP[0][0][0] == 0 && QUICKTAPMAP[0][0][1] == 0 && QUICKTAPMAP[0][0][2] == 150);

  // Einkompilierter Wert, vom Nutzer gelöscht: Null-Blob statt fehlendem Schlüssel
  resetState();
  QUICKTAPMAP[0][2][1] = 1;
  loadKeymapFromNVS();
  assert(nvsCompiledIn.quickTaps);
  handleConfigCommand("CLEAR_QUICK_TAPS", false);
  handleConfigCommand("SAVE_NVS", false);
  assert(preferences.isKey("quickflv"));
  QUICKTAPMAP[0][2][1] = 1;
  nvsCompiledIn.quickTaps = false;
  loadKeymapFromNVS();
  assert(QUICKTAPMAP[0][2][1] == 0 && !anyKeyQuickTap());

  // Erster Start ohne Keymap schreibt die einkompilierten Werte in den NVS
  resetState();
  QUICKTAPMAP[0][2][1] = 150;
  loadKeymapFromNVS();
  assert(preferences.isKey("quickflv") && QUICKTAPMAP[0][2][1] == 150);
}

TEST(test_hold_tap_mode_permissive_hold) {
  resetState();
  holdTapMode = 1; // HOLD_MODE_PERMISSIVE
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';

  // Fall 1: Rolled typing: A down -> B down -> A up (< tappingTermMs) -> B up
  // Weil A vor dem Loslassen von B losgelassen wurde, entscheidet A als Tap ('a')!
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  setMillis(1080);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1080);
  setMillis(1120);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);

  // Erwartet: Tap 'a', dann Tap 'b' (kein Ctrl!)
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a');
  assert(bleKeyboard.pressHistory[1] == 'b');

  // Fall 2: Verschachteltes Press-Release: A down -> B down -> B up (< tappingTermMs) -> A up
  // Weil B während A vollständig gedrückt und losgelassen wurde, entscheidet A als Hold (Ctrl + B)!
  resetState();
  holdTapMode = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';

  setMillis(2000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 2000);
  setMillis(2050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 2050);
  setMillis(2080);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 2080);
  setMillis(2150);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 2150);

  // Erwartet: Ctrl down, dann 'b' down, dann 'b' up, dann Ctrl up
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL);
  assert(bleKeyboard.pressHistory[1] == 'b');
}

TEST(test_hold_tap_mode_tap_preferred) {
  resetState();
  holdTapMode = 2; // HOLD_MODE_TAP_PREFERRED
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';

  // Fall 1: Verschachteltes Press-Release innerhalb des Tapping-Terms:
  // A down -> B down -> B up -> A up (alles vor tappingTermMs 200ms)
  // In tap-preferred löst andere Taste vor Term NIE Hold aus -> Tap 'a' und Tap 'b'!
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  setMillis(1080);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1080);
  setMillis(1120);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);

  // Erwartet: 'a' gefolgt von 'b' (kein Ctrl!)
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a');
  assert(bleKeyboard.pressHistory[1] == 'b');

  // Fall 2: Halten über Tapping-Term hinaus:
  // A down bei 2000, B down bei 2050, B up bei 2080.
  // Zeit läuft ab (2200 >= 2000 + 200). Jetzt entscheidet A als Hold (Ctrl)!
  resetState();
  holdTapMode = 2;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';

  setMillis(2000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 2000);
  setMillis(2050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 2050);
  setMillis(2080);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 2080);

  // Vor Ablauf noch nichts gesendet
  assert(bleKeyboard.pressHistory.empty());

  // Nach Zeitablauf wird A zu Ctrl und die gepufferten B-Events laufen unter Ctrl
  setMillis(2200);
  processDeferredKeys(2200);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL);
  assert(bleKeyboard.pressHistory[1] == 'b');

  setMillis(2300);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 2300);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_hold_tap_mode_commands_and_nvs) {
  resetState();
  handleConfigCommand("SET_HOLD_MODE 1", false);
  assert(mockChar.value == "OK SET_HOLD_MODE 1");
  assert(holdTapMode == 1);

  handleConfigCommand("SET_HOLD_MODE 2", false);
  assert(mockChar.value == "OK SET_HOLD_MODE 2");
  assert(holdTapMode == 2);

  handleConfigCommand("SET_HOLD_MODE 0", false);
  assert(mockChar.value == "OK SET_HOLD_MODE 0");
  assert(holdTapMode == 0);

  handleConfigCommand("SET_HOLD_MODE 3", false);
  assert(mockChar.value == "ERR ARGS SET_HOLD_MODE 3");
  assert(holdTapMode == 0);

  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"hold_tap_mode\":0") != std::string::npos);

  Preferences::uintStore["hold_mode"] = 1;
  loadKeymapFromNVS();
  assert(holdTapMode == 1);
}

// Quick-Tap: erneuter Druck derselben Mod-Tap-Taste kurz nach ihrem Tipp gilt als gehaltener Tipp
TEST(test_quick_tap_holds_tap_action) {
  resetState();
  quickTapMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 1, 1000, 1040);                 // Tipp: 'a'
  assert(countPresses('a') == 1);
  setMillis(1100);                            // 60 ms nach dem Tipp (< quickTapMs)
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses('a') == 2);             // sofort gedrückt, ohne Wartezeit
  setMillis(1500);                            // Halten über den Tapping-Term: keine Halte-Aktion
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'a');
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_quick_tap_after_window_gives_hold) {
  resetState();
  quickTapMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1300);                            // 260 ms nach dem Tipp (>= quickTapMs)
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses('a') == 1);             // noch unentschieden
  setMillis(1550);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  assert(countPresses('a') == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
}

TEST(test_quick_tap_zero_keeps_old_behavior) {
  resetState();
  quickTapMs = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses('a') == 1);             // wartet auf die Entscheidung
  setMillis(1400);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
}

TEST(test_quick_tap_other_key_in_between_cancels) {
  resetState();
  quickTapMs = 300;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 2, 1060, 1080);                 // andere Taste dazwischen
  setMillis(1120);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses('a') == 1);             // kein Quick-Tap
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
}

TEST(test_quick_tap_window_boundary) {
  resetState();
  quickTapMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1189);                            // 149 ms nach dem Tipp: noch im Fenster
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses('a') == 2);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  // Das Loslassen des gehaltenen Tipps startet ein neues Fenster; genau quickTapMs danach gilt es nicht mehr
  setMillis(1189);
  setMillis(1339);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(countPresses('a') == 2);             // wartet wieder auf die Entscheidung
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
}

TEST(test_quick_tap_ignores_double_tap_and_plain_keys) {
  resetState();
  quickTapMs = 300;
  // Taste mit Doppel-Tipp-Aktion: Tap-Dance bleibt
  handleConfigCommand("SET_K 0 2 1 106 17 177", false); // Tap j, Hold Ctrl, Doppel-Tipp Esc
  bleKeyboard.pressHistory.clear();
  tapKeyAt(2, 1, 1000, 1040);
  tapKeyAt(2, 1, 1100, 1140);
  assert(countPresses(KEY_ESC) == 1);
  assert(countPresses('j') == 0);
  // Taste ohne Halte-Aktion: normales Verhalten
  KEYMAP[0][2][2] = 'b';
  HOLDMAP[0][2][2] = 0;
  bleKeyboard.pressHistory.clear();
  tapKeyAt(2, 2, 2000, 2040);
  tapKeyAt(2, 2, 2100, 2140);
  assert(countPresses('b') == 2);
}

TEST(test_quick_tap_reset_and_layer_change_while_held) {
  resetState();
  quickTapMs = 200;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(quickTapHeld[2][1]);
  resetTapHold();                              // Reset während des Haltens
  assert(!quickTapHeld[2][1] && !quickTapValid[2][1]);
  setMillis(1200);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert(!quickTapHeld[2][1]);
  // Ebenenwechsel vor dem Loslassen: das Loslassen gibt die gedrückte Aktion frei
  resetState();
  quickTapMs = 200;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  toggleLayers[1] = true;
  setMillis(1200);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  toggleLayers[1] = false;
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_quick_tap_with_pending_mod_tap_in_tap_preferred_mode) {
  resetState();
  quickTapMs = 300;
  holdTapMode = 2; // HOLD_MODE_TAP_PREFERRED: Druck wird gepuffert, solange eine andere Mod-Tap-Taste wartet
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  HOLDMAP[0][2][2] = KEY_LEFT_SHIFT;
  tapKeyAt(2, 1, 1000, 1040);
  setMillis(1100);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1100);   // B wartet
  setMillis(1120);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1120);   // A erneut: gepuffert
  setMillis(1140);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1140); // B Tipp
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1160);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  assert(countPresses('b') == 1);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_quick_tap_command_nvs_and_info) {
  resetState();
  handleConfigCommand("SET_QUICK_TAP 501", false);
  assert(mockChar.value == "ERR ARGS SET_QUICK_TAP 501");
  handleConfigCommand("SET_QUICK_TAP -1", false);
  assert(mockChar.value == "ERR ARGS SET_QUICK_TAP -1");
  handleConfigCommand("SET_QUICK_TAP abc", false);
  assert(mockChar.value == "ERR ARGS SET_QUICK_TAP abc");
  assert(quickTapMs == 0);
  handleConfigCommand("SET_QUICK_TAP 500", false);
  assert(mockChar.value == "OK SET_QUICK_TAP 500");
  handleConfigCommand("SET_QUICK_TAP 120", false);
  assert(mockChar.value == "OK SET_QUICK_TAP 120");
  assert(quickTapMs == 120);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"qt\":120") != std::string::npos);
  quickTapMs = 0;
  loadKeymapFromNVS();
  assert(quickTapMs == 120);
  Preferences::uintStore["quick_tap"] = 900;  // außerhalb des Bereichs
  quickTapMs = 0;
  loadKeymapFromNVS();
  assert(quickTapMs == 0);
  handleConfigCommand("SET_QUICK_TAP 0", false);
  assert(mockChar.value == "OK SET_QUICK_TAP 0");
}

// Opposite-Hand-Regel (chordalHold): Mod-Tap-Taste offen + Taste derselben Hälfte -> Tipp, dann die zweite Taste
TEST(test_chordal_hold_same_half_resolves_tap) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0; // ohne chordalHold wäre das Ctrl + B
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a');   // Tipp zuerst
  assert(bleKeyboard.pressHistory[1] == 'b');   // dann die zweite Taste
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  assert(!anyTapHoldPending());
  setMillis(1080);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1080);
  setMillis(1120);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);
  assert(bleKeyboard.pressedKeys.empty());
  assert(countPresses('a') == 1 && countPresses('b') == 1);
}

// chordalHoldExclusions: eine ausgenommene Mod-Tap-Taste bleibt bei einem Druck derselben Hälfte offen
TEST(test_chordal_ex_exempt_key_stays_pending_and_resolves_hold) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0; // Hold on other key press: die zweite Taste entscheidet Halten
  chordalHoldExclusions = chordalExBit(2, 1);
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  assert(countPresses('a') == 0);                 // kein Tipp erzwungen
  assert(countPresses(KEY_LEFT_CTRL) == 1);       // Halten nach holdTapMode
  assert(countPresses('b') == 1);
}

TEST(test_chordal_ex_exempt_key_stays_pending_in_tap_preferred_mode) {
  resetState();
  chordalHold = 1;
  holdTapMode = 2;
  chordalHoldExclusions = chordalExBit(2, 1);
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  resolvePendingTapHoldsAsTapSameHalf(2, 2, 1050);
  assert(anyTapHoldPending());                    // ausgenommene Taste bleibt offen
  assert(countPresses('a') == 0);
}

TEST(test_chordal_ex_non_exempt_key_still_resolves_tap) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  chordalHoldExclusions = chordalExBit(2, 2); // eine andere Taste ist ausgenommen
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  assert(countPresses('a') == 1);
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  assert(!anyTapHoldPending());
}

TEST(test_chordal_ex_commands_persist_and_report) {
  resetState();
  handleConfigCommand("SET_CHORDAL_EX 6", false);
  assert(mockChar.value == "OK SET_CHORDAL_EX");
  assert(chordalHoldExclusions == 6);
  assert(preferences.getBytesLength("chordal_ex") == 8);
  handleConfigCommand("ADD_CHORDAL_EX 5 6", false);
  assert(mockChar.value == "OK ADD_CHORDAL_EX");
  assert(chordalHoldExclusions == (6 | chordalExBit(5, 6)));
  handleConfigCommand("SET_CHORDAL_EX 40000000000", false); // Bit 42 liegt außerhalb der Matrix
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("SET_CHORDAL_EX xyz", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  handleConfigCommand("ADD_CHORDAL_EX 6 0", false);
  assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  assert(chordalExLine().length() == 10 + 1 + 16);
  assert(chordalExLine() == String("CHORDAL_EX:") + "0000020000000006");
  uint64_t saved = chordalHoldExclusions;
  chordalHoldExclusions = 0;
  loadKeymapFromNVS();
  assert(chordalHoldExclusions == saved);
  handleConfigCommand("CLEAR_CHORDAL_EX", false);
  assert(mockChar.value == "OK CLEAR_CHORDAL_EX");
  assert(chordalHoldExclusions == 0);
}

// Retro Tap: Halten über den Tapping-Term ohne weiteren Tastendruck, Loslassen sendet den Tipp nach
TEST(test_retro_tap_sends_tap_on_release_after_hold) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('a') == 1);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_retro_tap_off_sends_nothing_on_release) {
  resetState();
  retroTap = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('a') == 0);
}

TEST(test_retro_tap_cancelled_by_key_press_during_hold) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  setMillis(1350);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1350);
  setMillis(1400);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1400);
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('b') == 1);
  assert(countPresses('a') == 0);
}

TEST(test_retro_tap_cancelled_by_press_of_other_half) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  notePriorKeyPress(1350); // Druck der anderen Hälfte
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('a') == 0);
}

// Retro Tap: Ausnahmen (Halte-Aktion gleich Tipp, Doppel-Tipp, ohne Tipp-Aktion) senden nichts nach; Layer-Tap MO_n sendet den Tipp nach
TEST(test_retro_tap_exception_hold_equals_tap) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  size_t n = countPresses('a');
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('a') == n); // kein zusätzlicher Tipp
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_retro_tap_exception_double_tap_key) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  DTAPMAP[0][2][1] = 'd';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('a') == 0);
}

TEST(test_retro_tap_exception_tap_action_zero) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 0;
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  size_t before = bleKeyboard.pressHistory.size();
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(bleKeyboard.pressHistory.size() == before);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_retro_tap_layer_tap_mo_sends_tap) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_MO_2;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  assert(getActiveLayer() == 2);
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(getActiveLayer() == 0);
  assert(countPresses('a') == 1);
  assert(bleKeyboard.pressedKeys.empty());
}

// Retro Tap: der nachgesendete Tipp verbraucht eine vorgemerkte One-Shot-Ebene wie jeder Tastendruck
TEST(test_retro_tap_consumes_one_shot_layer_mark) {
  resetState();
  retroTap = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  tapHoldTick(1300);
  oslHeld = 1 << 2;
  oslUsed = 0;
  setMillis(1500);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(countPresses('a') == 1);
  assert((oslUsed & (1 << 2)) != 0);
}

TEST(test_chordal_hold_applies_in_every_hold_tap_mode) {
  for (uint8_t mode = 0; mode <= 2; mode++) {
    resetState();
    chordalHold = 1;
    holdTapMode = mode;
    KEYMAP[0][2][1] = 'a';
    HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
    KEYMAP[0][2][2] = 'b';
    setMillis(1000);
    keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
    setMillis(1050);
    keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
    assert(bleKeyboard.pressHistory.size() == 2);
    assert(bleKeyboard.pressHistory[0] == 'a' && bleKeyboard.pressHistory[1] == 'b');
    assert(countPresses(KEY_LEFT_CTRL) == 0);
    keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1080);
    keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);
    assert(bleKeyboard.pressedKeys.empty());
  }
}

TEST(test_chordal_hold_off_keeps_hold_tap_mode_decision) {
  resetState();
  chordalHold = 0;
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == 'b');
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1080);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);
}

// Die Daumenreihe behält die Entscheidung von holdTapMode: als Mod-Tap-Taste und als zweite Taste
TEST(test_chordal_hold_thumb_row_keeps_hold_tap_mode_decision) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][5][3] = ' ';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[5][3] = true; onMatrixKeyChange(5, 3, true, 1050);   // Daumentaste als zweite Taste
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == ' ');
  keyState[5][3] = false; onMatrixKeyChange(5, 3, false, 1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);

  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  KEYMAP[0][5][3] = ' ';
  HOLDMAP[0][5][3] = KEY_LEFT_SHIFT;           // Mod-Tap-Taste im Daumencluster
  KEYMAP[0][2][2] = 'b';
  setMillis(2000);
  keyState[5][3] = true; onMatrixKeyChange(5, 3, true, 2000);
  setMillis(2050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 2050);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_SHIFT && bleKeyboard.pressHistory[1] == 'b');
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 2100);
  keyState[5][3] = false; onMatrixKeyChange(5, 3, false, 2120);
}

// Layer-Tap mit MO_n behält sein Verhalten: die Ebene wirkt auf die zweite Taste
TEST(test_chordal_hold_layer_tap_unchanged) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_MO_BASE + 1;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[1][2][2] = 'x';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  assert(countPresses('a') == 0);
  assert(countPresses('x') == 1 && countPresses('b') == 0);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
}

// Eine Mod-Tap-Taste, die die Halte-Zeit erreicht hat, ist schon Hold: die Regel ändert sie nicht
TEST(test_chordal_hold_decided_hold_stays_hold) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1300);
  processDeferredKeys(millis());               // Tapping-Term abgelaufen: Hold
  setMillis(1350);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1350);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == 'c');
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1400);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1420);
}

// Taste mit Doppel-Tipp-Aktion behält Tap-Dance
TEST(test_chordal_hold_double_tap_key_unchanged) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  DTAPMAP[0][2][1] = 'z';
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1050);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == 'b');
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
}

// Modi 1 und 2 puffern die zweite Taste: ihr Zeitstempel darf danach keine Combo mit der offenen Taste bilden
TEST(test_chordal_hold_buffered_key_keeps_no_stale_press_time) {
  for (uint8_t mode = 1; mode <= 2; mode++) {
    resetState();
    chordalHold = 1;
    holdTapMode = mode;
    handleConfigCommand("ADD_COMBO 4 1 2 2 0 177", false);   // Layer-Taste (4,1) + K -> Esc
    KEYMAP[0][4][1] = 'l';
    HOLDMAP[0][4][1] = ACT_MO_BASE + 1;                      // Layer-Tap: von der Regel ausgenommen, bleibt offen
    KEYMAP[0][2][2] = 'k';
    setMillis(1000);
    keyState[4][1] = true; onMatrixKeyChange(4, 1, true, 1000);
    keyPressTime[2][2] = 0;
    comboPress.layer1[2][2] = 0;
    setMillis(1010);
    keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1010);   // wird gepuffert
    assert(anyTapHoldPending());
    assert(keyPressTime[2][2] == 0 && comboPress.layer1[2][2] == 0);   // Zeit und Ebene unverändert
    keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1050);
    keyState[4][1] = false; onMatrixKeyChange(4, 1, false, 1060);
    checkUserCombos();
    assert(!comboRuntime[0].active);                             // keine Combo aus der gepufferten Taste
    assert(bleKeyboard.writtenKeys.empty());
  }
}

// Hat die offene Taste den Tapping-Term erreicht (Tick lief noch nicht), bleibt sie Hold
TEST(test_chordal_hold_term_reached_stays_hold) {
  resetState();
  chordalHold = 1;
  holdTapMode = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  KEYMAP[0][2][2] = 'c';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1000 + TAPPING_TERM_MS + 10);                    // kein processDeferredKeys: die Taste ist noch offen
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1000 + TAPPING_TERM_MS + 10);
  assert(countPresses('a') == 0);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == KEY_LEFT_CTRL && bleKeyboard.pressHistory[1] == 'c');
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1300);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1320);
}

// Zweite Taste ist selbst eine Mod-Tap-Taste: die erste tippt, die zweite öffnet ihre eigene Entscheidung
TEST(test_chordal_hold_second_key_is_mod_tap) {
  for (uint8_t mode = 0; mode <= 2; mode++) {
    resetState();
    chordalHold = 1;
    holdTapMode = mode;
    KEYMAP[0][2][1] = 'a';
    HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
    KEYMAP[0][2][2] = 's';
    HOLDMAP[0][2][2] = KEY_LEFT_SHIFT;
    setMillis(1000);
    keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
    setMillis(1050);
    keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
    assert(countPresses('a') == 1 && countPresses(KEY_LEFT_CTRL) == 0);   // erste Taste: Tipp
    assert(tapHold[2][2].pending);                                         // zweite Taste: eigene offene Entscheidung
    setMillis(1300);
    processDeferredKeys(millis());                                         // Tapping-Term der zweiten Taste: Hold
    assert(countPresses(KEY_LEFT_SHIFT) == 1 && countPresses('s') == 0);
    keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1320);
    keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1340);
    assert(bleKeyboard.pressedKeys.empty());
  }
}

// Zwei gepufferte Drücke derselben Hälfte hinter einer offenen Layer-Taste (Modus 1 und 2): die Regel gilt beim Abspielen
TEST(test_chordal_hold_replayed_same_half_presses_resolve_tap) {
  for (uint8_t mode = 1; mode <= 2; mode++) {
    resetState();
    chordalHold = 1;
    holdTapMode = mode;
    KEYMAP[0][4][1] = 'l';
    HOLDMAP[0][4][1] = ACT_MO_BASE + 1;                 // Layer-Tap: von der Regel ausgenommen
    KEYMAP[0][2][1] = 'a';
    HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
    KEYMAP[0][2][2] = 'b';
    setMillis(1000);
    keyState[4][1] = true; onMatrixKeyChange(4, 1, true, 1000);
    setMillis(1020);
    keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1020);   // gepuffert
    setMillis(1040);
    keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1040);   // gepuffert
    setMillis(1060);
    keyState[4][1] = false; onMatrixKeyChange(4, 1, false, 1060); // Layer-Tap als Tipp: Queue läuft ab
    assert(countPresses(KEY_LEFT_CTRL) == 0);
    assert(countPresses('a') == 1 && countPresses('b') == 1);
    size_t ia = 0, ib = 0;
    for (size_t i = 0; i < bleKeyboard.pressHistory.size(); i++) {
      if (bleKeyboard.pressHistory[i] == 'a') ia = i;
      if (bleKeyboard.pressHistory[i] == 'b') ib = i;
    }
    assert(ia < ib);                                    // Reihenfolge bleibt
    keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1100);
    keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);
    assert(bleKeyboard.pressedKeys.empty());
  }
}

// Die Daumenreihe behält die Entscheidung von holdTapMode auch in den Modi 1 und 2
TEST(test_chordal_hold_thumb_row_in_buffered_modes) {
  for (uint8_t mode = 1; mode <= 2; mode++) {
    resetState();
    chordalHold = 1;
    holdTapMode = mode;
    KEYMAP[0][2][1] = 'a';
    HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
    KEYMAP[0][5][3] = ' ';
    setMillis(1000);
    keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
    setMillis(1050);
    keyState[5][3] = true; onMatrixKeyChange(5, 3, true, 1050);
    assert(countPresses('a') == 0);                     // nicht per Regel entschieden: bleibt offen / gepuffert
    assert(anyTapHoldPending());
    keyState[5][3] = false; onMatrixKeyChange(5, 3, false, 1080);
    keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1100);
  }
}

// GET_INFO bleibt mit dem längsten Gerätenamen und dem neuen Feld gültiges JSON (Puffer nicht abgeschnitten)
TEST(test_chordal_hold_device_info_fits_with_longest_name) {
  resetState();
  deviceName = String("0123456789012345678901234567890");   // 31 Zeichen
  chordalHold = 1;
  handleConfigCommand("GET_INFO", false);
  const std::string &v = mockChar.value;
  assert(v.rfind("DEVICE_INFO:{", 0) == 0);
  assert(v.back() == '}');
  assert(v.find("\"chordal_hold\":1") != std::string::npos);
  assert(v.find("\"config_mode\":") != std::string::npos);
  deviceName = DEFAULT_DEVICE_NAME;
}

// Guard-Test: Ein Druck der anderen Hälfte läuft über HOLD_RESOLVE (resolveAllPendingTapHoldsAsHold, nicht über die
// Regel) und entscheidet offene Mod-Tap-Tasten als Hold, mit und ohne chordalHold. Der Test besteht auch ohne die
// Funktion; er schützt davor, dass die Regel diesen Pfad später ändert.
TEST(test_chordal_hold_other_half_resolves_hold) {
  for (uint8_t on = 0; on <= 1; on++) {
    resetState();
    chordalHold = on;
    holdTapMode = 0;
    KEYMAP[0][2][1] = 'a';
    HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
    setMillis(1000);
    keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
    assert(anyTapHoldPending());
    resolveAllPendingTapHoldsAsHold();
    assert(!anyTapHoldPending());
    assert(countPresses(KEY_LEFT_CTRL) == 1 && countPresses('a') == 0);
    keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1100);
    assert(bleKeyboard.pressedKeys.empty());
  }
}

TEST(test_chordal_hold_command_nvs_and_info) {
  resetState();
  handleConfigCommand("SET_CHORDAL_HOLD 2", false);
  assert(mockChar.value == "ERR ARGS SET_CHORDAL_HOLD 2");
  handleConfigCommand("SET_CHORDAL_HOLD abc", false);
  assert(mockChar.value == "ERR ARGS SET_CHORDAL_HOLD abc");
  handleConfigCommand("SET_CHORDAL_HOLD -1", false);
  assert(mockChar.value == "ERR ARGS SET_CHORDAL_HOLD -1");
  assert(chordalHold == 0);
  handleConfigCommand("SET_CHORDAL_HOLD 1", false);
  assert(mockChar.value == "OK SET_CHORDAL_HOLD 1");
  assert(chordalHold == 1);
  handleConfigCommand("SET_CHORDAL_HOLD 0", false);
  handleConfigCommand("SET_CHORDAL_HOLD   1  ", false);   // Leerzeichen um den Wert
  assert(mockChar.value == "OK SET_CHORDAL_HOLD 1");
  assert(chordalHold == 1);
  handleConfigCommand("SET_CHORDAL_HOLD ", false);        // ohne Wert
  assert(mockChar.value.rfind("ERR", 0) == 0);
  assert(chordalHold == 1);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"chordal_hold\":1") != std::string::npos);
  chordalHold = 0;
  Serial.outputLines.clear();
  loadKeymapFromNVS();
  assert(chordalHold == 1);
  bool logged = false;                                    // das Boot-Log nennt den geladenen Wert
  for (const auto& l : Serial.outputLines) logged = logged || l.find("ChordalHold=1") != std::string::npos;
  assert(logged);
  Preferences::uintStore["chordal"] = 7;      // außerhalb des Bereichs
  chordalHold = 0;
  loadKeymapFromNVS();
  assert(chordalHold == 0);
  handleConfigCommand("SET_CHORDAL_HOLD 0", false);
  assert(mockChar.value == "OK SET_CHORDAL_HOLD 0");
  assert(chordalHold == 0);
  // Schreibfehler: Antwort ERR NVS, der Wert bleibt unverändert
  Preferences::failUCharKey = "chordal";
  handleConfigCommand("SET_CHORDAL_HOLD 1", false);
  assert(mockChar.value == "ERR NVS SET_CHORDAL_HOLD");
  assert(chordalHold == 0);
  Preferences::failUCharKey = "";
}

TEST(test_osl_double_tap_locks_layer_until_next_tap) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[1][2][1] = 'x';
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1100);   // zweiter Tipp innerhalb des Tapping-Terms (200 ms)
  assert(oslArmed == 0 && toggleLayers[1] && (layerLockedMask & (1 << 1)) && getActiveLayer() == 1);
  for (int i = 0; i < 3; i++) {
    setMillis(2000 + 100 * i);
    pressKey(2, 1, true);
    assert(pressedAction[2][1] == 'x' && getActiveLayer() == 1);
    pressKey(2, 1, false);
  }
  tapOslAt(5, 0, 3000);   // der nächste Tipp löst die Ebene
  assert(!toggleLayers[1] && layerLockedMask == 0 && oslArmed == 0 && getActiveLayer() == 0);
  setMillis(3200);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'a');
  pressKey(2, 1, false);
}

TEST(test_osl_double_tap_window_runs_from_release_to_next_release) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  tapOslAt(5, 0, 1000);   // erster Tipp löst bei 1030
  tapOslAt(5, 0, 1000 + 199);   // zweiter löst bei 1229: 199 ms nach dem ersten, im Term von 200 ms
  assert(layerLockedMask == (1 << 1) && oslArmed == 0);
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1000 + 200);   // genau 200 ms: außerhalb des Fensters, nimmt zurück
  assert(layerLockedMask == 0 && oslArmed == 0 && !toggleLayers[1]);
}

TEST(test_osl_double_tap_window_uses_the_tapping_term_of_the_key) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  TAPTERMMAP[0][5][0] = 400;
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1300);   // 300 ms: über dem Term der Hälfte (200), unter dem Term der Taste (400)
  assert(layerLockedMask == (1 << 1) && toggleLayers[1] && getActiveLayer() == 1);
}

TEST(test_osl_hold_acts_like_mo_and_arms_nothing) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  setMillis(1000);
  pressKey(5, 0, true);
  // Während des Haltens gilt die Ebene wie bei MO_2
  assert(getActiveLayer() == 2 && oslHeld == (1 << 2) && localMomentaryLayerMask() == (1 << 2));
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'x');
  pressKey(2, 1, false);
  assert(getActiveLayer() == 2);   // weiter gehalten
  pressKey(5, 0, false);
  // Loslassen nach einer Taste dazwischen merkt nichts vor
  assert(oslArmed == 0 && getActiveLayer() == 0 && oslHeld == 0 && localMomentaryLayerMask() == 0);
}

TEST(test_osl_long_hold_without_other_key_arms_nothing) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  setMillis(1000);
  pressKey(5, 0, true);
  setMillis(1000 + tappingTermMs + 50);
  pressKey(5, 0, false);
  assert(oslArmed == 0 && getActiveLayer() == 0);
}

TEST(test_osl_in_hold_and_double_tap_slot) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_OSL_BASE + 2;
  KEYMAP[2][2][2] = 'x';
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  pressKey(2, 1, true);
  setMillis(1000 + tappingTermMs + 10);
  processDeferredKeys(millis());   // Halten: die Taste hält OSL_2 wie MO_2
  assert(getActiveLayer() == 2);
  pressKey(2, 1, false);
  assert(getActiveLayer() == 0 && oslArmed == 0);
}

TEST(test_osl_uses_the_tapping_term_of_the_key) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  tappingTermMs = 200;
  TAPTERMMAP[0][5][0] = 400;   // eigener, längerer Term: ein Druck von 300 ms ist noch ein Tipp
  setMillis(1000);
  pressKey(5, 0, true);
  setMillis(1300);
  pressKey(5, 0, false);
  assert(oslArmed == (1 << 2));
  tapOsl(5, 0);                // zweites Tippen nimmt die Vormerkung zurück
  assert(oslArmed == 0);
  TAPTERMMAP[0][5][0] = 100;   // kürzerer Term: 150 ms sind schon Halten
  setMillis(2000);
  pressKey(5, 0, true);
  setMillis(2150);
  pressKey(5, 0, false);
  assert(oslArmed == 0);
  TAPTERMMAP[0][5][0] = 0;
}

// Hold nur nach einer Tipp-Pause (requirePriorIdleMs): Mod-Tap kurz nach dem letzten Tastendruck ist sofort ein Tipp
TEST(test_prior_idle_press_within_window_resolves_tap) {
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 2, 1000, 1040);                 // vorheriger Tastendruck
  setMillis(1100);                            // 100 ms nach dem Druck (< requirePriorIdleMs)
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1100);
  assert(countPresses('a') == 1);             // sofort Tipp, ohne Wartezeit
  setMillis(1500);                            // Halten über den Tapping-Term: keine Halte-Aktion
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_prior_idle_window_boundary) {
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 2, 1000, 1040);                 // Druck bei 1000
  setMillis(1149);                            // 149 ms: innerhalb
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1149);
  assert(countPresses('a') == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1160);
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1150);                            // genau requirePriorIdleMs: nicht mehr innerhalb
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1150);
  assert(countPresses('a') == 0);             // unentschieden
  setMillis(1400);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1450);
}

TEST(test_prior_idle_longer_pause_gives_normal_hold) {
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1500);                            // 500 ms Pause
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1500);
  assert(countPresses('a') == 0);             // noch unentschieden
  setMillis(1750);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);   // normaler Hold nach dem Tapping-Term
  assert(countPresses('a') == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1800);
}

TEST(test_prior_idle_key_of_other_half_counts) {
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  notePriorKeyPress(1050);                    // Druck der anderen Hälfte (Split-Ereignis)
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1100);
  assert(countPresses('a') == 1);             // Tipp sofort
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
  // Ohne die Meldung der anderen Hälfte bleibt die Taste unentschieden
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1100);
  assert(countPresses('a') == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
}

TEST(test_prior_idle_zero_keeps_old_behavior) {
  resetState();
  requirePriorIdleMs = 0;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1050);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1050);
  assert(countPresses('a') == 0);             // unentschieden wie zuvor
  setMillis(1300);
  processDeferredKeys(millis());
  assert(countPresses(KEY_LEFT_CTRL) == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1350);
}

TEST(test_prior_idle_layer_tap_and_double_tap_are_exempt) {
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_MO_BASE + 1;         // Layer-Tap: behält die Entscheidung
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1100);
  assert(countPresses('a') == 0);             // unentschieden
  setMillis(1350);
  processDeferredKeys(millis());
  assert(getActiveLayer() == 1);              // Hold
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1400);
  // Taste mit Doppel-Tipp-Aktion
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  DTAPMAP[0][2][1] = 'd';
  tapKeyAt(2, 2, 1000, 1040);
  setMillis(1100);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1100);
  assert(tapHold[2][1].pending);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1120);
}

TEST(test_prior_idle_later_press_and_wrap_do_not_count) {
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  // Ein Druck, der nach der Scan-Zeit der Taste vermerkt wurde (zurückgehaltene Taste läuft später), zählt nicht
  notePriorKeyPress(1100);
  assert(!priorKeyRecent(1050));
  assert(priorKeyRecent(1100) && priorKeyRecent(1249) && !priorKeyRecent(1250));
  // Ein älterer Zeitpunkt überschreibt einen neueren nicht
  notePriorKeyPress(1000);
  assert(priorKeyRecent(1249));
  // Nach über 24 Tagen ohne Druck wird die 32-Bit-Differenz negativ: kein "kurz davor"
  resetTapHold();
  notePriorKeyPress(1000);
  assert(!priorKeyRecent(1000UL + 0x80000000UL + 5UL));
  // Zeitumbruch von millis(): der Abstand bleibt richtig
  resetTapHold();
  notePriorKeyPress(0xFFFFFFF0UL);
  assert(priorKeyRecent(0x10UL) && !priorKeyRecent(0xFFFFFFF0UL + 150UL));
  // Zurückgehaltene Taste: Scan-Zeit 1050, der Druck der anderen Hälfte kam später (1100): die Taste bleibt unentschieden
  resetState();
  requirePriorIdleMs = 150;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  notePriorKeyPress(1100);
  setMillis(1120);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1050);
  assert(countPresses('a') == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1130);
}

TEST(test_prior_idle_reset_clears_last_press) {
  resetState();
  requirePriorIdleMs = 150;
  notePriorKeyPress(1000);
  resetTapHold();
  assert(!priorKeyValid && !priorKeyRecent(1010));
}

// logicHeaderSplit: der Per-Key-Zustand (TapHoldState, DactylTapHold.h) fällt über reset() und resetTapHold() auf den
// Ausgangswert; die Referenzen tapHold, autoShiftKeys, quickTap* und priorKey* zeigen auf dieselben Felder.
// resetTapHold() bleibt außerhalb von oslClearAll(), wie vor der Auslagerung.
TEST(test_tap_hold_state_resets_to_default) {
  resetState();
  assert(tapHoldState == TapHoldState());
  tapHold[1][2] = { true, true, 'a', 'b', 3, 1234, 77, 9, 2 };
  autoShiftKeys[2][3] = { true, 'x', 'X', 1, 55 };
  quickTapValid[0][1] = true;
  quickTapAt[0][1] = 42;
  quickTapHeld[3][4] = true;
  quickTapWin[3][4] = 150;
  notePriorKeyPress(900);
  assert(tapHoldState.keys[1][2].pending && tapHoldState.autoShift[2][3].pending);
  assert(tapHoldState.quickTapValid[0][1] && tapHoldState.quickTapAt[0][1] == 42);
  assert(tapHoldState.quickTapHeld[3][4] && tapHoldState.quickTapWin[3][4] == 150);
  assert(tapHoldState.priorKeyValid && tapHoldState.priorKeyAt == 900);
  assert(!(tapHoldState == TapHoldState()));
  tapHoldState.reset();
  assert(tapHoldState == TapHoldState());
  // resetTapHold() stellt ebenfalls den Ausgangswert her
  tapHold[5][6] = { true, false, 'q', 0, 0, 5, 0, 0, 0 };
  quickTapWin[5][6] = 9;
  priorKeyAt = 7;
  resetTapHold();
  assert(tapHoldState == TapHoldState());
  // oslClearAll() lässt den Zustand stehen: eine offene Entscheidung darf nicht verloren gehen
  tapHold[1][1] = { true, false, 'k', 0, 0, 5, 0, 0, 0 };
  quickTapValid[2][2] = true;
  notePriorKeyPress(300);
  oslClearAll();
  assert(tapHold[1][1].pending && quickTapValid[2][2] && priorKeyValid && priorKeyAt == 300);
  resetTapHold();
}

// Die Ereignis-Warteschlange (DeferredKeyQueue, DactylTapHold.h): reset() stellt den Standardwert her; resetTapHold() ruft es.
TEST(test_deferred_queue_reset_restores_default) {
  resetState();
  assert(deferredQueue == DeferredKeyQueue());
  assert(deferredQueuePush(2, 1, true, 100) && deferredQueuePush(2, 1, false, 120));
  deferredQueue.replaying = true;
  assert(!(deferredQueue == DeferredKeyQueue()));
  deferredQueue.reset();
  assert(deferredQueue == DeferredKeyQueue());
  // resetTapHold() leert die Warteschlange mit
  assert(deferredQueuePush(3, 2, true, 5));
  deferredQueue.replaying = true;
  resetTapHold();
  assert(deferredQueue == DeferredKeyQueue());
  assert(!deferredKeysWaiting());
}

// Bewusste Ausnahme: oslClearAll() (RELEASE_ALL, CLEAR_STATE, Standby) lässt die Warteschlange unberührt, wie vor der
// Extraktion. Ein Druck, der auf eine offene Mod-Tap-Entscheidung wartet, geht dabei nicht verloren.
TEST(test_deferred_queue_survives_osl_clear_all) {
  resetState();
  assert(deferredQueuePush(2, 1, true, 100));
  oslClearAll();
  assert(deferredQueue.count == 1 && deferredQueueHasPress(2, 1));
  resetTapHold();
}

TEST(test_prior_idle_command_nvs_and_info) {
  resetState();
  handleConfigCommand("SET_PRIOR_IDLE 501", false);
  assert(mockChar.value == "ERR ARGS SET_PRIOR_IDLE 501");
  handleConfigCommand("SET_PRIOR_IDLE -1", false);
  assert(mockChar.value == "ERR ARGS SET_PRIOR_IDLE -1");
  handleConfigCommand("SET_PRIOR_IDLE abc", false);
  assert(mockChar.value == "ERR ARGS SET_PRIOR_IDLE abc");
  assert(requirePriorIdleMs == 0);
  handleConfigCommand("SET_PRIOR_IDLE 500", false);
  assert(mockChar.value == "OK SET_PRIOR_IDLE 500");
  handleConfigCommand("SET_PRIOR_IDLE 120", false);
  assert(mockChar.value == "OK SET_PRIOR_IDLE 120");
  assert(requirePriorIdleMs == 120);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"pi\":120") != std::string::npos);
  requirePriorIdleMs = 0;
  loadKeymapFromNVS();
  assert(requirePriorIdleMs == 120);
  Preferences::uintStore["prior_idle"] = 900;  // außerhalb des Bereichs
  requirePriorIdleMs = 0;
  loadKeymapFromNVS();
  assert(requirePriorIdleMs == 0);
  handleConfigCommand("SET_PRIOR_IDLE 0", false);
  assert(mockChar.value == "OK SET_PRIOR_IDLE 0");
}

TEST(test_eager_debounce_reports_press_in_first_pass) {
  resetState();
  assert(debouncedMatrixKey(2, 3, true, 1000));        // first pass, no wait
  assert(debouncedMatrixKey(2, 3, true, 1001));
}

TEST(test_eager_debounce_bouncing_gives_one_press_and_one_release) {
  resetState();
  debounceMs = 5;
  const bool samples[] = {1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                          0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  int presses = 0, releases = 0;
  bool before = false;
  for (unsigned long t = 0; t < sizeof(samples); t++) {
    bool now = debouncedMatrixKey(1, 1, samples[t], 2000 + t);
    if (now && !before) presses++;
    if (!now && before) releases++;
    before = now;
  }
  assert(presses == 1);
  assert(releases == 1);
}

TEST(test_eager_debounce_release_waits_for_debounce_ms) {
  resetState();
  debounceMs = 8;
  assert(debouncedMatrixKey(0, 1, true, 3000));
  assert(debouncedMatrixKey(0, 1, false, 3010));       // open window starts
  assert(debouncedMatrixKey(0, 1, false, 3017));
  assert(!debouncedMatrixKey(0, 1, false, 3018));
}

TEST(test_eager_debounce_keys_are_independent) {
  resetState();
  assert(debouncedMatrixKey(0, 0, true, 4000));
  assert(debouncedMatrixKey(0, 1, true, 4001));
  assert(!debouncedMatrixKey(0, 2, false, 4001));
}

TEST(test_eager_debounce_survives_millis_wrap) {
  resetState();
  debounceMs = 5;
  const unsigned long nearWrap = ~0UL - 2;
  assert(debouncedMatrixKey(3, 2, true, nearWrap));
  assert(debouncedMatrixKey(3, 2, false, nearWrap + 6));   // open window starts after the wrap
  assert(debouncedMatrixKey(3, 2, false, nearWrap + 10));
  assert(!debouncedMatrixKey(3, 2, false, nearWrap + 11));
}

TEST(test_eager_debounce_short_open_glitch_keeps_key_pressed) {
  resetState();
  debounceMs = 5;
  assert(debouncedMatrixKey(4, 4, true, 5000));
  assert(debouncedMatrixKey(4, 4, false, 5010));
  assert(debouncedMatrixKey(4, 4, true, 5012));            // contact closes again: candidate lapses
  assert(debouncedMatrixKey(4, 4, false, 5014));
  assert(debouncedMatrixKey(4, 4, false, 5018));           // only 4 ms open since 5014
}

// Defer debounce (debounceMode 1): chatter pulses never report a press; one stabilized press and one release remain.
TEST(test_defer_debounce_chatter_gives_single_press_event) {
  resetState();
  debounceMs = 5;
  debounceMode = 1;
  // raw contact: 1 ms pulses with gaps, then stable closed from t=10, then stable open from t=30
  const bool samples[] = {1, 0, 1, 0, 1, 0, 1, 0, 1, 0,
                          1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                          0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  int presses = 0, releases = 0;
  bool before = false;
  size_t firstPressAt = 0;
  for (size_t t = 0; t < sizeof(samples); t++) {
    bool now = debouncedMatrixKey(1, 1, samples[t], 2000 + t);
    if (now && !before) { presses++; firstPressAt = t; }
    if (!now && before) releases++;
    before = now;
  }
  assert(presses == 1);
  assert(releases == 1);
  assert(firstPressAt == 15);                              // stable closed since t=10, reported after debounceMs
}

TEST(test_defer_debounce_press_reaches_hid_once) {
  resetState();
  debounceMs = 5;
  debounceMode = 1;
  KEYMAP[0][1][1] = 'a';
  const bool samples[] = {1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0};
  bool reported = false;
  for (size_t t = 0; t < sizeof(samples); t++) {
    unsigned long now = 3000 + t;
    setMillis(now);
    bool state = debouncedMatrixKey(1, 1, samples[t], now);
    if (state != reported) {
      reported = state;
      keyState[1][1] = state;
      onMatrixKeyChange(1, 1, state, now);
    }
  }
  assert(countPresses('a') == 1);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_defer_debounce_delays_press_by_debounce_ms) {
  resetState();
  debounceMs = 8;
  debounceMode = 1;
  assert(!debouncedMatrixKey(0, 1, true, 4000));
  assert(!debouncedMatrixKey(0, 1, true, 4007));
  assert(debouncedMatrixKey(0, 1, true, 4008));
  assert(debouncedMatrixKey(0, 1, false, 4010));           // release candidate starts
  assert(debouncedMatrixKey(0, 1, false, 4017));
  assert(!debouncedMatrixKey(0, 1, false, 4018));
}

TEST(test_defer_debounce_short_open_glitch_keeps_key_pressed) {
  resetState();
  debounceMs = 5;
  debounceMode = 1;
  assert(!debouncedMatrixKey(4, 4, true, 5000));
  assert(debouncedMatrixKey(4, 4, true, 5005));
  assert(debouncedMatrixKey(4, 4, false, 5010));
  assert(debouncedMatrixKey(4, 4, true, 5012));            // contact closes again: candidate lapses
  assert(debouncedMatrixKey(4, 4, false, 5014));
  assert(debouncedMatrixKey(4, 4, false, 5018));           // only 4 ms open since 5014
  assert(!debouncedMatrixKey(4, 4, false, 5019));
}

TEST(test_defer_debounce_survives_millis_wrap) {
  resetState();
  debounceMs = 5;
  debounceMode = 1;
  const unsigned long nearWrap = ~0UL - 2;
  assert(!debouncedMatrixKey(3, 2, true, nearWrap));
  assert(!debouncedMatrixKey(3, 2, true, nearWrap + 4));
  assert(debouncedMatrixKey(3, 2, true, nearWrap + 5));    // 5 ms after the wrap
}

TEST(test_unknown_debounce_mode_value_acts_as_eager) {
  resetState();
  debounceMs = 5;
  debounceMode = 2;                                         // not reachable through the command, but defined as eager
  assert(debouncedMatrixKey(1, 4, true, 8000));            // eager: press in the first pass
  assert(debouncedMatrixKey(1, 4, false, 8010));
  assert(!debouncedMatrixKey(1, 4, false, 8015));
}

TEST(test_eager_mode_still_reports_press_at_once_after_mode_switch) {
  resetState();
  debounceMs = 5;
  debounceMode = 1;
  assert(!debouncedMatrixKey(2, 2, true, 7000));
  assert(debouncedMatrixKey(2, 2, true, 7005));            // defer: stable
  debounceMode = 0;                                         // switch while held keeps the state
  assert(debouncedMatrixKey(2, 2, true, 7010));
  assert(debouncedMatrixKey(2, 2, false, 7020));           // eager release waits debounceMs
  assert(!debouncedMatrixKey(2, 2, false, 7025));
  assert(debouncedMatrixKey(2, 2, true, 7026));            // eager press at once
  debounceMode = 1;
  assert(debouncedMatrixKey(2, 2, true, 7027));
  assert(debouncedMatrixKey(2, 2, false, 7040));           // clean start: no early release from stale samples
  assert(debouncedMatrixKey(2, 2, false, 7044));
  assert(!debouncedMatrixKey(2, 2, false, 7045));
}

TEST(test_eager_debounce_key_reset_clears_one_key) {
  resetState();
  assert(debouncedMatrixKey(0, 0, true, 6000));
  assert(debouncedMatrixKey(4, 5, true, 6000));
  resetMatrixDebounceKey(0, 0);
  assert(!debouncedMatrixKey(0, 0, false, 6001));          // reset key reports open at once
  assert(debouncedMatrixKey(4, 5, true, 6001));            // other key keeps its state
}


// Auto Shift: kurzer Tipp 'a', langes Halten 'A', Taste mit Halte-Aktion, Reihenfolge beim schnellen Rollen
TEST(test_auto_shift_short_tap_sends_plain_character) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1100);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1100);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'a');
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_mode_1_shifts_all_classes) {
  assert(autoShiftHeldChar(1, 'a') == 'A');
  assert(autoShiftHeldChar(1, '1') == '!');
  assert(autoShiftHeldChar(1, ';') == ':');
}

TEST(test_auto_shift_mode_2_digits_and_symbols_only) {
  assert(autoShiftHeldChar(2, 'a') == 'a');
  assert(autoShiftHeldChar(2, '1') == '!');
  assert(autoShiftHeldChar(2, '-') == '_');
}

TEST(test_auto_shift_mode_3_letters_only) {
  assert(autoShiftHeldChar(3, 'a') == 'A');
  assert(autoShiftHeldChar(3, '1') == '1');
  assert(autoShiftHeldChar(3, ';') == ';');
}

TEST(test_auto_shift_mode_4_symbols_only) {
  assert(autoShiftHeldChar(4, 'a') == 'a');
  assert(autoShiftHeldChar(4, '1') == '1');
  assert(autoShiftHeldChar(4, '0') == '0');
  assert(autoShiftHeldChar(4, ';') == ':');
  assert(autoShiftHeldChar(4, '/') == '?');
}

TEST(test_auto_shift_mode_class_filter_waits_not_at_all) {
  // Gefilterte Taste sendet sofort beim Drücken, ohne Wartezeit
  resetState();
  autoShift = 2;
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'a');
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1050);
}

TEST(test_auto_shift_long_hold_sends_shifted_character) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  assert(bleKeyboard.pressHistory.empty());           // vor dem Zeitlimit geht nichts raus
  setMillis(1174); processDeferredKeys(1174);
  assert(bleKeyboard.pressHistory.empty());
  setMillis(1175); processDeferredKeys(1175);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'A');
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1300);
  assert(bleKeyboard.pressHistory.size() == 1);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_release_after_term_before_tick_sends_shifted) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = '1';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1200);   // Tick lief noch nicht
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == '!');
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_off_by_default_keeps_plain_character) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'a');   // sofort, ohne Wartezeit
  setMillis(1500); processDeferredKeys(1500);
  assert(bleKeyboard.pressHistory.size() == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1600);
}

TEST(test_auto_shift_key_with_hold_action_is_unchanged) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1250); processDeferredKeys(1250);
  assert(countPresses(KEY_LEFT_CTRL) == 1);            // Mod-Tap entscheidet Hold
  assert(countPresses('A') == 0 && countPresses('a') == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1300);
  // Kurzer Tipp bleibt ein normaler Tipp 'a'
  bleKeyboard.pressHistory.clear();
  setMillis(2000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 2000);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 2050);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'a');
}

TEST(test_auto_shift_modifier_and_layer_keys_are_unchanged) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][2] = ACT_MO_BASE + 1;
  KEYMAP[0][2][3] = ' ';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  assert(countPresses(KEY_LEFT_SHIFT) == 1);          // sofort, ohne Wartezeit
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1000);
  assert(getActiveLayer() == 1);                      // Layer-Taste wirkt sofort
  keyState[2][3] = true; onMatrixKeyChange(2, 3, true, 1000);   // Leerzeichen hat kein umgeschaltetes Zeichen
  assert(countPresses(' ') == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1400);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1400);
  keyState[2][3] = false; onMatrixKeyChange(2, 3, false, 1400);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_fast_roll_keeps_character_order) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1060);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1060);   // zweite Taste, bevor 'a' losgelassen ist
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1090);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1120);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a' && bleKeyboard.pressHistory[1] == 'b');
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_fast_roll_second_key_held_long_is_shifted) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1060);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1060);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1090);
  setMillis(1300); processDeferredKeys(1300);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 'a' && bleKeyboard.pressHistory[1] == 'B');
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1400);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_custom_term_and_symbols) {
  resetState();
  autoShift = 1;
  autoShiftMs = 300;
  KEYMAP[0][2][1] = ';';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1250); processDeferredKeys(1250);
  assert(bleKeyboard.pressHistory.empty());
  setMillis(1300); processDeferredKeys(1300);
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == ':');
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1400);
}

TEST(test_auto_shift_mapping_covers_letters_digits_and_symbols) {
  assert(autoShiftedAscii('a') == 'A' && autoShiftedAscii('z') == 'Z');
  assert(autoShiftedAscii('1') == '!' && autoShiftedAscii('9') == '(' && autoShiftedAscii('0') == ')');
  assert(autoShiftedAscii('-') == '_' && autoShiftedAscii('=') == '+' && autoShiftedAscii('/') == '?');
  assert(autoShiftedAscii('\'') == '"' && autoShiftedAscii('\\') == '|' && autoShiftedAscii('`') == '~');
  assert(autoShiftedAscii('A') == 0 && autoShiftedAscii('!') == 0 && autoShiftedAscii(' ') == 0);
  assert(autoShiftedAscii(KEY_LEFT_SHIFT) == 0 && autoShiftedAscii(0) == 0);
}

TEST(test_auto_shift_pending_key_counts_as_waiting_tap_for_other_half) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  assert(anyDoubleTapWaiting());                      // links: TAP_PENDING 1; Master: Druck der anderen Hälfte wartet
  flushAllDoubleTaps();                               // Druck der anderen Hälfte: wartende Taste geht als Tipp raus
  assert(!anyDoubleTapWaiting());
  assert(bleKeyboard.pressHistory.size() == 1 && bleKeyboard.pressHistory[0] == 'a');
  setMillis(1400); processDeferredKeys(1400);
  assert(bleKeyboard.pressHistory.size() == 1);       // kein zweites, umgeschaltetes Zeichen
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_held_modifier_or_shift_disables_it) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][0] = KEY_LEFT_GUI;
  KEYMAP[0][2][1] = 'z';
  setMillis(1000);
  keyState[2][0] = true; onMatrixKeyChange(2, 0, true, 1000);
  setMillis(1050);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1050);
  assert(countPresses('z') == 1);                     // Cmd+Z: sofort, ohne Wartezeit
  setMillis(1400); processDeferredKeys(1400);
  assert(countPresses('Z') == 0 && countPresses('z') == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1450);
  keyState[2][0] = false; onMatrixKeyChange(2, 0, false, 1500);
  assert(bleKeyboard.pressedKeys.empty());
  // Gehaltenes Shift: kein zweites Shift durch Auto Shift
  resetState();
  autoShift = 1;
  KEYMAP[0][2][0] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][1] = 'a';
  setMillis(1000);
  keyState[2][0] = true; onMatrixKeyChange(2, 0, true, 1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1010);
  assert(countPresses('a') == 1);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1500);
  keyState[2][0] = false; onMatrixKeyChange(2, 0, false, 1510);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_with_mod_tap_in_every_hold_tap_mode_and_chordal) {
  for (uint8_t mode = 0; mode <= 2; mode++) {
    for (uint8_t chordal = 0; chordal <= 1; chordal++) {
      resetState();
      autoShift = 1;
      holdTapMode = mode;
      chordalHold = chordal;
      KEYMAP[0][2][1] = 'a';
      HOLDMAP[0][2][1] = KEY_LEFT_CTRL;
      KEYMAP[0][2][2] = 'b';
      setMillis(1000);
      keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
      setMillis(1050);
      keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1050);
      setMillis(1150);
      keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1150);   // 'b' kürzer als das Zeitlimit gehalten
      setMillis(1300); processDeferredKeys(1300);
      keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1340);
      processDeferredKeys(1400);
      // Das gepufferte 'b' ist nicht umgeschaltet, kein hängender Druck
      assert(countPresses('b') == 1);
      assert(countPresses('B') == 0);
      assert(bleKeyboard.pressedKeys.empty());
    }
  }
}

TEST(test_auto_shift_keeps_layer_of_the_press) {
  resetState();
  autoShift = 1;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[1][2][1] = 'x';
  KEYMAP[0][2][2] = ACT_MO_BASE + 1;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true, 1010);   // Ebene 1 aktiv, während 'a' wartet
  setMillis(1300); processDeferredKeys(1300);
  assert(countPresses('A') == 1 || countPresses('a') == 1);     // die Ebene des Drucks gilt, nicht 'x'
  assert(countPresses('x') == 0 && countPresses('X') == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1400);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false, 1410);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_auto_shift_command_nvs_and_info) {
  resetState();
  handleConfigCommand("SET_AUTO_SHIFT 5", false);
  assert(mockChar.value == "ERR ARGS SET_AUTO_SHIFT 5");
  handleConfigCommand("SET_AUTO_SHIFT 12", false);
  assert(mockChar.value == "ERR ARGS SET_AUTO_SHIFT 12");
  handleConfigCommand("SET_AUTO_SHIFT 4", false);
  assert(mockChar.value == "OK SET_AUTO_SHIFT 4" && autoShift == 4);
  handleConfigCommand("SET_AUTO_SHIFT 1", false);
  assert(mockChar.value == "OK SET_AUTO_SHIFT 1");
  assert(autoShift == 1);
  handleConfigCommand("SET_AUTO_SHIFT_TERM 49", false);
  assert(mockChar.value == "ERR ARGS SET_AUTO_SHIFT_TERM 49");
  handleConfigCommand("SET_AUTO_SHIFT_TERM 501", false);
  assert(mockChar.value == "ERR ARGS SET_AUTO_SHIFT_TERM 501");
  handleConfigCommand("SET_AUTO_SHIFT_TERM abc", false);
  assert(mockChar.value == "ERR ARGS SET_AUTO_SHIFT_TERM abc");
  assert(autoShiftMs == 175);
  handleConfigCommand("SET_AUTO_SHIFT_TERM 220", false);
  assert(mockChar.value == "OK SET_AUTO_SHIFT_TERM 220");
  assert(autoShiftMs == 220);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"as\":1") != std::string::npos);
  assert(mockChar.value.find("\"at\":220") != std::string::npos);
  autoShift = 0; autoShiftMs = 175;
  loadKeymapFromNVS();
  assert(autoShift == 1 && autoShiftMs == 220);
  Preferences::uintStore["auto_shift"] = 5;           // außerhalb des Bereichs
  autoShift = 0;
  loadKeymapFromNVS();
  assert(autoShift == 0);
  Preferences::uintStore["auto_shift_ms"] = 9999;     // außerhalb des Bereichs
  autoShiftMs = 175;
  loadKeymapFromNVS();
  assert(autoShiftMs == 175);
}

TEST(test_wheel_key_as_hold_action_repeats_and_stops_at_release) {
  resetState();
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = ACT_MOUSE_WHEEL_RIGHT;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1000 + 400);              // über dem Tapping-Term: die Halte-Aktion greift
  assert(!bleKeyboard.mousePans.empty() && bleKeyboard.mousePans[0] == 1);
  size_t n = bleKeyboard.mousePans.size();
  processDeferredKeys(1000 + 400 + WHEEL_REPEAT_DELAY_MS + WHEEL_REPEAT_INTERVAL_MS);
  assert(bleKeyboard.mousePans.size() > n);
  applyMatrixKeyChange(2, 1, false, 3000);
  n = bleKeyboard.mousePans.size();
  processDeferredKeys(4000);
  assert(bleKeyboard.mousePans.size() == n);
  assert(!wheelHold.active[2][1]);
  assert(bleKeyboard.mouseScrolls.empty());
}

TEST(test_ble_host_action_as_hold_and_double_tap_action) {
  resetState();
  bleHostSlot = 1;
  bleHostSwitchRequested = 0;
  KEYMAP[0][2][1] = 'a';
  HOLDMAP[0][2][1] = ACT_HOST_BASE + 1;
  setMillis(1000);
  pressKey(2, 1, true);
  setMillis(1000 + tappingTermMs + 10);
  processDeferredKeys(millis());                              // Halten löst HOST_2 aus
  assert(bleHostSwitchRequested == 2);
  pressKey(2, 1, false);
  bleHostSwitchRequested = 0;
}

TEST(test_ble_host_action_as_double_tap_action) {
  resetState();
  bleHostSlot = 1;
  bleHostSwitchRequested = 0;
  KEYMAP[0][2][2] = 'x';
  DTAPMAP[0][2][2] = ACT_HOST_BASE + 2;
  setMillis(1000);
  pressKey(2, 2, true);
  setMillis(1020);
  pressKey(2, 2, false);
  setMillis(1050);
  pressKey(2, 2, true);                                       // zweiter Tipp: Doppel-Tipp-Aktion
  pressKey(2, 2, false);
  assert(bleHostSwitchRequested == 3);
  DTAPMAP[0][2][2] = 0;
  bleHostSwitchRequested = 0;
}

TEST(test_swap_hands_hold_mirrors_lookup_and_release_is_clean) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][4] = 'b';
  setMillis(1000);
  pressKey(5, 0);                                  // halten
  pressKey(2, 1);
  assert(pressedAction[2][1] == 'b');              // gespiegelte Spalte 1 -> 4
  assert(std::count(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 'b') == 1);
  setMillis(1500);
  releaseKey(5, 0);                                // SWAP_HANDS zuerst loslassen, die Taste bleibt gehalten
  assert(!swapActive());
  releaseKey(2, 1);                                // das Loslassen trifft weiter 'b', nicht 'a'
  assert(bleKeyboard.pressedKeys.empty());
  pressKey(2, 1);                                  // ohne Wechsel gilt wieder 'a'
  assert(pressedAction[2][1] == 'a');
  releaseKey(2, 1);
  assert(bleKeyboard.pressedKeys.empty());
  assert(swapHeldKeys == 0 && !swapArmed && !swapLocked);
}

TEST(test_swap_hands_hold_mirrors_thumb_keys) {
  resetState();
  KEYMAP[0][0][0] = ACT_SWAP_HANDS;
  KEYMAP[0][5][3] = ' ';
  KEYMAP[0][5][0] = 'x';
  setMillis(1000);
  pressKey(0, 0);
  pressKey(5, 3);                                  // Daumen 3 -> 0
  assert(pressedAction[5][3] == 'x');
  releaseKey(5, 3);
  releaseKey(0, 0);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_swap_hands_double_tap_toggles_until_tapped_again) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][4] = 'b';
  shTap(5, 0, 1000);
  shTap(5, 0, 1000 + 20 + 50);                     // zweiter Tipp im Tapping-Term
  assert(swapLocked && !swapArmed);
  for (int i = 0; i < 2; i++) {                    // bleibt über mehrere Drücke
    setMillis(3000 + i * 100);
    pressKey(2, 1);
    assert(pressedAction[2][1] == 'b' && swapLocked);
    releaseKey(2, 1);
  }
  shTap(5, 0, 5000);                               // ein Tipp löst die Einrastung
  assert(!swapLocked && !swapArmed);
  setMillis(6000);
  pressKey(2, 1);
  assert(pressedAction[2][1] == 'a');
  releaseKey(2, 1);
}

TEST(test_swap_hands_hold_with_key_press_is_no_tap) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][4] = 'b';
  setMillis(1000);
  pressKey(5, 0);
  setMillis(1010);
  pressKey(2, 1);
  releaseKey(2, 1);
  setMillis(1030);
  releaseKey(5, 0);                                // kurz, aber eine Taste dazwischen: kein Vormerken
  assert(!swapActive());
}

TEST(test_keep_awake_toggles_as_tap_of_hold_and_double_tap_keys_and_ignores_config_mode) {
  keepAwakeSetup();
  HOLDMAP[0][5][0] = KEY_LEFT_SHIFT;                 // Mod-Tap: der Tipp ist KEEP_AWAKE
  setMillis(1000); pressKey(5, 0, true); setMillis(1050); pressKey(5, 0, false);
  assert(keepAwake.active);
  keepAwakeSetup();
  handleConfigCommand("SET_K 0 5 0 400 0 120", false);   // Tipp KEEP_AWAKE, Doppel-Tipp 'x'
  setMillis(1000); keyState[5][0] = true; onMatrixKeyChange(5, 0, true);
  setMillis(1030); keyState[5][0] = false; onMatrixKeyChange(5, 0, false);
  setMillis(1400); doubleTapTick(1400);
  assert(keepAwake.active);
  keepAwakeSetup();
  isConfigMode = true;
  keepAwakeToggleOn(1000);
  assert(!keepAwake.active);
  isConfigMode = false;
  bleKeyboard.setDisconnected();
  keepAwakeToggleOn(2000);
  assert(!keepAwake.active);                          // ohne Mac schaltet der Tipp nicht ein
}

TEST(test_deep_sleep_key_as_mod_tap_tap_arms_sleep) {
  resetState();
  deepSleepClear();
  KEYMAP[0][3][0] = ACT_DEEP_SLEEP;
  HOLDMAP[0][3][0] = KEY_LEFT_SHIFT;
  setMillis(1000); pressKey(3, 0, true);
  setMillis(1050); pressKey(3, 0, false);          // kurz: Tap
  setMillis(1500); doubleTapTick(1500);
  assert(deepSleepKey.requested);
  deepSleepClear();
}

TEST(test_tap_toggle_hold_release_and_double_tap_latch) {
  assert(ACT_TT_BASE == 0x193 && NUM_TT_ACTIONS == 8 && DACTYL_FW_VERSION >= 50);
  assert(isTapToggleAction(0x193) && isTapToggleAction(0x19A) && !isTapToggleAction(0x192) && !isTapToggleAction(0x19B));
  assert(tapToggleLayer(0x194) == 1);
  resetState();
  KEYMAP[0][5][0] = ACT_TT_BASE + 1;
  tappingTermMs = 200;
  // Halten: Ebene 1 aktiv, Loslassen nach dem Tapping-Term: zurück auf Ebene 0, kein Umschalten
  setMillis(1000); pressKey(5, 0, true);
  assert(getActiveLayer() == 1);
  setMillis(1500); pressKey(5, 0, false);
  assert(getActiveLayer() == 0);
  setMillis(1600); pressKey(5, 0, true);       // kein vorgemerkter Tipp: kein Umschalten
  assert(!toggleLayers[1]);
  setMillis(1900); pressKey(5, 0, false);
  assert(getActiveLayer() == 0);
  // Einzeltipp: Ebene nach dem Loslassen wieder aus
  setMillis(3000); pressKey(5, 0, true); setMillis(3050); pressKey(5, 0, false);
  assert(getActiveLayer() == 0 && !toggleLayers[1]);
  // Zweiter Tipp innerhalb des Tapping-Terms: Ebene 1 rastet ein
  setMillis(3100); pressKey(5, 0, true);
  assert(toggleLayers[1] && getActiveLayer() == 1);
  setMillis(3150); pressKey(5, 0, false);
  assert(toggleLayers[1] && getActiveLayer() == 1);
  // Erneutes Doppeltippen schaltet wieder aus
  setMillis(4000); pressKey(5, 0, true); setMillis(4050); pressKey(5, 0, false);
  setMillis(4100); pressKey(5, 0, true); setMillis(4150); pressKey(5, 0, false);
  assert(!toggleLayers[1] && getActiveLayer() == 0);
}

TEST(test_tap_toggle_hold_at_term_does_not_arm_and_replayed_release) {
  resetState();
  KEYMAP[0][5][0] = ACT_TT_BASE + 1;
  tappingTermMs = 200;
  // Halten genau tappingTermMs ist kein Tipp
  setMillis(1000); pressKey(5, 0, true); setMillis(1200); pressKey(5, 0, false);
  assert(!tapToggleArmed[1]);
  // Ein Loslassen vor dem Druck-Zeitstempel (nachgespielt) zählt als Abstand 0: Tipp
  tapTogglePress(1, 5000);
  tapToggleRelease(1, 4990);
  assert(tapToggleArmed[1]);
  assert(localMomentaryLayerMask() == 0);
  tapTogglePress(1, 5100);
  assert(localMomentaryLayerMask() == (1u << 1) && toggleLayers[1]);
  tapToggleRelease(1, 5120);
  resetState();
}

#include "test_logic_main.h"
