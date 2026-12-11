#include "test_logic_common.h"



// -----------------------------------------------------------------------------
// One-Shot-Modifier und Caps Word: DactylLogic.h meldet Drücken/Loslassen an den Master-Zustand
// -----------------------------------------------------------------------------
TEST(test_one_shot_key_reports_press_and_release) {
  resetState();
  KEYMAP[0][5][1] = ACT_OSM_LSHIFT;
  KEYMAP[0][5][2] = ACT_OSM_LCTRL;
  tapKeyAt(5, 1, 1000, 1050);
  tapKeyAt(5, 2, 1100, 1150);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{2, -2, 1, -1}));
  assert(bleKeyboard.pressHistory.empty()); // kein normaler Tastendruck
  bool sawName = false;
  for (const std::string &n : Serial.outputLines) sawName = sawName || n.find("\"key\":\"OSM Ctrl\"") != std::string::npos;
  assert(sawName);
}

TEST(test_caps_word_key_toggles_once_per_press) {
  resetState();
  KEYMAP[0][5][1] = ACT_CAPS_WORD;
  tapKeyAt(5, 1, 1000, 1050);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));
}

TEST(test_sentence_case_key_toggles_once_per_press) {
  resetState();
  KEYMAP[0][5][1] = ACT_SENTENCE_CASE;
  tapKeyAt(5, 1, 1000, 1050);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{BleKeyboard::SENTENCE_CASE_EVENT}));
}

TEST(test_one_shot_not_sent_without_host_or_in_config_mode) {
  resetState();
  KEYMAP[0][5][1] = ACT_OSM_LSHIFT;
  isConfigMode = true;
  tapKeyAt(5, 1, 1000, 1050);
  isConfigMode = false;
  bleKeyboard.connected = false;
  tapKeyAt(5, 1, 1100, 1150);
  bleKeyboard.connected = true;
  assert(bleKeyboard.oneShotEvents.empty());
}

TEST(test_caps_word_press_without_host_does_not_toggle_on_release) {
  resetState();
  KEYMAP[0][2][1] = ACT_CAPS_WORD;                         // kein Combo-Kandidat
  bleKeyboard.connected = false;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  bleKeyboard.connected = true;                           // Host kommt zurück, bevor die Taste losgelassen wird
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.oneShotEvents.empty());
}

TEST(test_new_press_clears_stale_caps_word_flag) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  capsWordBuffered[2][1] = true;                          // Rest eines früheren Drucks
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(!capsWordBuffered[2][1]);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
}

TEST(test_repeat_before_any_action_sends_nothing) {
  resetState();
  KEYMAP[0][2][2] = ACT_REPEAT;
  pressKey(2, 2);
  releaseKey(2, 2);
  assert(bleKeyboard.keyEvents.empty());
}

TEST(test_held_repeat_holds_the_last_key_until_release) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = ACT_REPEAT;
  pressKey(2, 1);
  releaseKey(2, 1);
  bleKeyboard.keyEvents.clear();

  pressKey(2, 2);
  std::vector<int> expected = { 'a' };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.size() == 1);
  // Eine Taste dazwischen ändert nichts am Loslassen von Repeat
  KEYMAP[0][2][3] = 'b';
  pressKey(2, 3);
  releaseKey(2, 3);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
  assert(bleKeyboard.keyEvents.back() == -'a');
}

TEST(test_repeat_repeats_the_newest_action_not_itself) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][3] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  tapKeyAt(2, 3, 1100, 1120);  // wiederholt 'a'
  tapKeyAt(2, 3, 1200, 1220);  // wiederholt wieder 'a', nicht Repeat
  tapKeyAt(2, 2, 1300, 1320);
  tapKeyAt(2, 3, 1400, 1420);  // wiederholt 'b'
  assert(countPresses('a') == 3);
  assert(countPresses('b') == 2);
}

TEST(test_repeat_ignores_layer_actions_and_lone_modifiers) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = ACT_REPEAT;
  KEYMAP[0][2][3] = ACT_TG_1;
  KEYMAP[0][2][4] = ACT_MO_1;
  KEYMAP[0][2][5] = KEY_LEFT_SHIFT;
  tapKeyAt(2, 1, 1000, 1020);
  tapKeyAt(2, 3, 1100, 1120);
  tapKeyAt(2, 4, 1200, 1220);
  tapKeyAt(2, 5, 1300, 1320);
  toggleLayers[1] = false;
  bleKeyboard.keyEvents.clear();
  tapKeyAt(2, 2, 1400, 1420);
  assert(countPresses('a') == 2);
  assert(countPresses(KEY_LEFT_SHIFT) == 1); // nur der eigene Tipp, keine Wiederholung
}

TEST(test_repeat_repeats_key_pair_umlaut_media_and_mouse) {
  resetState();
  numKeyPairs = 1;
  userKeyPairs[0].first = KEY_LEFT_ALT;
  userKeyPairs[0].second = '*';
  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE;
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.keyEvents.clear();
  pressKey(2, 2);
  std::vector<int> pairDown = { KEY_LEFT_ALT, '*' };
  assert(bleKeyboard.keyEvents == pairDown);
  releaseKey(2, 2);
  std::vector<int> pairAll = { KEY_LEFT_ALT, '*', -'*', -KEY_LEFT_ALT };
  assert(bleKeyboard.keyEvents == pairAll);

  resetState();
  KEYMAP[0][2][1] = ACT_UMLAUT_AE;
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  std::vector<int> first = bleKeyboard.keyEvents;
  assert(!first.empty());
  bleKeyboard.keyEvents.clear();
  tapKeyAt(2, 2, 1100, 1120);
  assert(bleKeyboard.keyEvents == first);

  resetState();
  KEYMAP[0][2][1] = 0x122; // Vol+
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  assert(bleKeyboard.writtenMediaKeys.size() == 1);
  tapKeyAt(2, 2, 1100, 1120);
  assert(bleKeyboard.writtenMediaKeys.size() == 2);
  assert(bleKeyboard.writtenMediaKeys[0] == bleKeyboard.writtenMediaKeys[1]);

  resetState();
  KEYMAP[0][2][1] = 0x131; // Rechtsklick
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.clickedMouseButtons.clear();
  pressKey(2, 2);
  assert(bleKeyboard.mouseButtons == MOUSE_BUTTON_RIGHT);
  releaseKey(2, 2);
  assert(bleKeyboard.mouseButtons == 0);
}

TEST(test_repeat_repeats_one_shot_and_caps_word) {
  resetState();
  KEYMAP[0][2][1] = ACT_OSM_LSHIFT;
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.oneShotEvents.clear();
  pressKey(2, 2);
  releaseKey(2, 2);
  std::vector<int> expected = { 2, -2 };
  assert(bleKeyboard.oneShotEvents == expected);

  resetState();
  KEYMAP[0][2][1] = ACT_CAPS_WORD;
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.oneShotEvents.clear();
  tapKeyAt(2, 2, 1100, 1120);
  assert(bleKeyboard.oneShotEvents == std::vector<int>{0});
}

TEST(test_repeat_as_hold_and_double_tap_action_releases_the_resolved_action) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'x';
  HOLDMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.keyEvents.clear();

  setMillis(2000);
  pressKey(2, 2);
  runTicks(2000 + TAPPING_TERM_MS + 10);
  assert(countPresses('a') == 2);       // Halten wiederholt 'a'
  assert(countPresses('x') == 0);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());

  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'x';
  DTAPMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  setMillis(2000);
  pressKey(2, 2);
  releaseKey(2, 2);
  setMillis(2050);
  pressKey(2, 2);                        // zweiter Tipp: Doppel-Tipp-Aktion wiederholt 'a'
  assert(countPresses('a') == 2);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_repeat_without_host_sends_nothing_and_keeps_the_record) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.connected = false;
  bleKeyboard.keyEvents.clear();
  tapKeyAt(2, 2, 1100, 1120);
  assert(bleKeyboard.keyEvents.empty());
  bleKeyboard.connected = true;
  assert(lastRepeatAction == 'a');
}

TEST(test_repeat_remote_hook_hands_the_repeat_to_the_other_half) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.keyEvents.clear();
  testRemoteTakesRepeat = true;
  pressKey(2, 2);
  assert(bleKeyboard.keyEvents.empty());                       // die andere Hälfte führt aus, diese sendet nichts
  assert((testRemoteCalls == std::vector<std::string>{"press22"}));
  releaseKey(2, 2);
  assert((testRemoteCalls == std::vector<std::string>{"press22", "release22"}));
  assert(bleKeyboard.keyEvents.empty());
}

TEST(test_actions_without_host_are_not_recorded) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  bleKeyboard.setDisconnected();
  tapKeyAt(2, 1, 1000, 1020);
  assert(lastRepeatAction == 0 && testRecorded == 0);
  bleKeyboard.connected = true;
  tapKeyAt(2, 1, 1100, 1120);
  assert(lastRepeatAction == 'a' && testRecorded >= 1);
}

TEST(test_alt_repeat_action_table_is_symmetric) {
  for (const auto &p : ALT_REPEAT_TABLE) {
    assert(altRepeatAction(p.a) == p.b);
    assert(altRepeatAction(p.b) == p.a);
  }
  for (uint16_t none : std::initializer_list<uint16_t>{0, 'a', KEY_RETURN, 0x120, 0x121, 0x130, ACT_REPEAT, ACT_ALT_REPEAT, 0x100}) {
    assert(altRepeatAction(none) == 0);
  }
  assert(ACT_ALT_REPEAT == 0x16B && isRepeatKeyAction(ACT_ALT_REPEAT) && isRepeatKeyAction(ACT_REPEAT));
}

TEST(test_alt_repeat_sends_the_opposite_for_each_pair_in_both_directions) {
  for (const auto &p : ALT_REPEAT_TABLE) {
    for (int dir = 0; dir < 2; dir++) {
      uint16_t first = dir ? p.b : p.a;
      uint16_t opposite = dir ? p.a : p.b;
      resetState();
      KEYMAP[0][2][1] = first;
      KEYMAP[0][2][2] = ACT_ALT_REPEAT;
      tapKeyAt(2, 1, 1000, 1020);
      assert(altRepeatOutputs(opposite) == 0);
      tapKeyAt(2, 2, 1100, 1120);
      assert(altRepeatOutputs(opposite) == 1);
      assert(altRepeatOutputs(first) == 1);                      // die erste Aktion wurde nicht wiederholt
      assert(lastRepeatAction == first);                          // ALT_REPEAT zeichnet nichts auf
      assert(bleKeyboard.pressedKeys.empty());
    }
  }
}

TEST(test_alt_repeat_without_opposite_or_without_action_sends_nothing) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = ACT_ALT_REPEAT;
  tapKeyAt(2, 2, 900, 920);                                       // noch keine Aktion
  assert(bleKeyboard.keyEvents.empty());
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.keyEvents.clear();
  tapKeyAt(2, 2, 1100, 1120);                                     // 'a' hat kein Gegenteil
  assert(bleKeyboard.keyEvents.empty() && bleKeyboard.pressedKeys.empty());
  assert(bleKeyboard.writtenMediaKeys.empty() && bleKeyboard.mouseScrolls.empty());
}

TEST(test_alt_repeat_twice_goes_back_and_forth_from_the_last_real_action) {
  resetState();
  KEYMAP[0][2][1] = KEY_LEFT_ARROW;
  KEYMAP[0][2][2] = ACT_ALT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  tapKeyAt(2, 2, 1100, 1120);
  tapKeyAt(2, 2, 1200, 1220);
  assert(countPresses(KEY_LEFT_ARROW) == 1);
  assert(countPresses(KEY_RIGHT_ARROW) == 2);                     // beide Male das Gegenteil der echten Aktion
}

TEST(test_custom_alt_repeat_pair_sends_the_alt_key) {
  resetState();
  handleConfigCommand("ADD_ALT_REPEAT 101 117", false);           // e -> u
  assert(mockChar.value == "OK ADD_ALT_REPEAT 0" && numAltRepeats == 1);
  KEYMAP[0][2][1] = 'e';
  KEYMAP[0][2][2] = ACT_ALT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  bleKeyboard.keyEvents.clear();
  pressKey(2, 2);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'u');
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
  assert(lastRepeatAction == 'e');                                // ALT_REPEAT zeichnet nichts auf
}

TEST(test_custom_alt_repeat_pair_is_directed) {
  resetState();
  handleConfigCommand("ADD_ALT_REPEAT 101 117", false);
  assert(altRepeatResolve('e') == 'u' && altRepeatResolve('u') == 0);
}

TEST(test_custom_alt_repeat_is_checked_before_the_default_table) {
  resetState();
  assert(altRepeatResolve(KEY_LEFT_ARROW) == KEY_RIGHT_ARROW);
  handleConfigCommand("ADD_ALT_REPEAT 216 10", false);            // Left Arrow (0xD8) -> Zeilenumbruch
  assert(altRepeatResolve(KEY_LEFT_ARROW) == 10);
  assert(altRepeatResolve(KEY_RIGHT_ARROW) == KEY_LEFT_ARROW);    // die feste Tabelle gilt weiter für den Rest
  assert(altRepeatResolve(KEY_UP_ARROW) == KEY_DOWN_ARROW);
  handleConfigCommand("CLEAR_ALT_REPEATS", false);
  assert(altRepeatResolve(KEY_LEFT_ARROW) == KEY_RIGHT_ARROW);
}

TEST(test_alt_repeat_commands_validate_and_clear) {
  resetState();
  handleConfigCommand("ADD_ALT_REPEAT 0 5", false);
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 0 5");
  handleConfigCommand("ADD_ALT_REPEAT 5 256", false);
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 5 256");
  handleConfigCommand("ADD_ALT_REPEAT 7 7", false);
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 7 7" && numAltRepeats == 0);
  handleConfigCommand("ADD_ALT_REPEAT 5 6 7", false);
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 5 6 7");
  handleConfigCommand("ADD_ALT_REPEAT 5", false);
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 5");
  handleConfigCommand("ADD_ALT_REPEAT 101 117", false);
  handleConfigCommand("ADD_ALT_REPEAT 101 118", false);          // derselbe Auslöser
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 101 118" && numAltRepeats == 1);
  handleConfigCommand("CLEAR_ALT_REPEATS", false);
  assert(mockChar.value == "OK CLEAR_ALT_REPEATS" && numAltRepeats == 0);
  for (int i = 0; i < MAX_ALT_REPEATS; i++) handleConfigCommand((std::string("ADD_ALT_REPEAT ") + std::to_string(33 + i) + " 65").c_str(), false);
  assert(numAltRepeats == MAX_ALT_REPEATS);
  handleConfigCommand("ADD_ALT_REPEAT 120 65", false);
  assert(mockChar.value == "ERR ARGS ADD_ALT_REPEAT 120 65" && numAltRepeats == MAX_ALT_REPEATS);
}

TEST(test_alt_repeats_persist_in_nvs) {
  resetState();
  handleConfigCommand("ADD_ALT_REPEAT 101 117", false);
  handleConfigCommand("ADD_ALT_REPEAT 105 111", false);
  handleConfigCommand("SAVE_ALT_REPEATS", false);
  assert(mockChar.value == "OK SAVE_ALT_REPEATS");
  numAltRepeats = 0;
  userAltRepeats[0] = { 0, 0 };
  userAltRepeats[1] = { 0, 0 };
  loadKeymapFromNVS();
  assert(numAltRepeats == 2);
  assert(userAltRepeats[0].key == 101 && userAltRepeats[0].alt == 117 && userAltRepeats[1].key == 105 && userAltRepeats[1].alt == 111);
  // Leere Liste gespeichert: die einkompilierte Liste gilt beim nächsten Start nicht mehr
  handleConfigCommand("CLEAR_ALT_REPEATS", false);
  handleConfigCommand("SAVE_ALT_REPEATS", false);
  numAltRepeats = 1;
  userAltRepeats[0] = { 120, 121 };
  loadKeymapFromNVS();
  assert(numAltRepeats == 0);
  // Anzahl und Daten passen nicht: die einkompilierte Liste bleibt
  preferences.putUChar("num_altrep", 3);
  preferences.putBytes("altrep_data", userAltRepeats, sizeof(AltRepeatPair));
  numAltRepeats = 1;
  userAltRepeats[0] = { 120, 121 };
  loadKeymapFromNVS();
  assert(numAltRepeats == 1 && userAltRepeats[0].key == 120);
}

TEST(test_app_flash_discards_stored_alt_repeats) {
  resetState();
  handleConfigCommand("ADD_ALT_REPEAT 101 117", false);
  handleConfigCommand("SAVE_ALT_REPEATS", false);
  loadKeymapFromNVS();
  assert(preferences.isKey("num_altrep") && preferences.isKey("altrep_data"));
  testDefaultsId = 0xBEEF;
  numAltRepeats = 1;
  userAltRepeats[0] = { 98, 99 };
  loadKeymapFromNVS();
  assert(numAltRepeats == 1 && userAltRepeats[0].key == 98 && userAltRepeats[0].alt == 99);
  assert(!preferences.isKey("num_altrep") && !preferences.isKey("altrep_data"));
}

TEST(test_alt_repeats_get_config_sends_the_list) {
  resetState();
  loadKeymapFromNVS();
  handleConfigCommand("CLEAR_ALT_REPEATS", false);
  handleConfigCommand("ADD_ALT_REPEAT 101 117", false);
  handleConfigCommand("ADD_ALT_REPEAT 105 111", false);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool count = false, data = false;
  for (const auto &n : mockChar.notifications) {
    if (n == "ALTREP_COUNT:2") count = true;
    if (n == "ALTREP_DATA:{\"o\":0,\"e\":[[101,117],[105,111]]}") data = true;
  }
  assert(count && data);
}

TEST(test_alt_repeat_keeps_held_modifiers_applied) {
  resetState();
  KEYMAP[0][2][1] = KEY_LEFT_ARROW;
  KEYMAP[0][2][2] = KEY_LEFT_GUI;
  KEYMAP[0][2][3] = ACT_ALT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  pressKey(2, 2);                                                 // Cmd halten
  setMillis(1100);
  pressKey(2, 3);
  assert(bleKeyboard.pressedKeys.size() == 2);                    // Cmd + Rechts gleichzeitig
  assert(std::find(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), KEY_LEFT_GUI) != bleKeyboard.pressedKeys.end());
  assert(std::find(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), KEY_RIGHT_ARROW) != bleKeyboard.pressedKeys.end());
  releaseKey(2, 3);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
  assert(lastRepeatAction == KEY_LEFT_ARROW);                     // das gehaltene Cmd änderte die letzte Aktion nicht
}

TEST(test_alt_repeat_key_hands_over_to_the_other_half_with_the_alt_flag) {
  resetState();
  KEYMAP[0][2][2] = ACT_ALT_REPEAT;
  KEYMAP[0][2][3] = ACT_REPEAT;
  testRemoteTakesRepeat = true;
  testRemoteCalls.clear();
  tapKeyAt(2, 2, 1000, 1020);
  tapKeyAt(2, 3, 1100, 1120);
  assert((testRemoteCalls == std::vector<std::string>{"alt22", "release22", "press23", "release23"}));
  assert(bleKeyboard.keyEvents.empty());                          // die andere Hälfte führt aus, lokal geschieht nichts
  testRemoteTakesRepeat = false;
}

TEST(test_alt_repeat_runs_locally_when_the_other_half_does_not_take_it) {
  resetState();
  KEYMAP[0][2][1] = KEY_LEFT_ARROW;
  KEYMAP[0][2][2] = ACT_ALT_REPEAT;
  testRemoteTakesRepeat = false;
  testRemoteCalls.clear();
  tapKeyAt(2, 1, 1000, 1020);
  tapKeyAt(2, 2, 1100, 1120);
  assert(testRemoteCalls.empty());                                // der Hook lehnte ab und merkte sich nichts
  assert(countPresses(KEY_RIGHT_ARROW) == 1);
}

TEST(test_alt_repeat_as_hold_action_sends_the_opposite_while_held) {
  resetState();
  KEYMAP[0][2][1] = KEY_PAGE_UP;
  KEYMAP[0][2][2] = 'x';
  HOLDMAP[0][2][2] = ACT_ALT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  setMillis(3000);
  pressKey(2, 2);
  runTicks(3000 + TAPPING_TERM_MS + 10);                          // Halten gilt
  assert(countPresses(KEY_PAGE_DOWN) == 1);
  assert(countPresses('x') == 0);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_alt_repeat_as_double_tap_action_sends_the_opposite) {
  resetState();
  KEYMAP[0][2][1] = KEY_HOME;
  KEYMAP[0][2][2] = 'x';
  DTAPMAP[0][2][2] = ACT_ALT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  setMillis(2000);
  pressKey(2, 2);
  releaseKey(2, 2);
  setMillis(2050);
  pressKey(2, 2);                                                 // zweiter Tipp
  assert(countPresses(KEY_END) == 1);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_one_shot_timeout_command_and_device_info) {
  resetState();
  handleConfigCommand("SET_ONESHOT_TIMEOUT 1500", false);
  assert(mockChar.value == "OK SET_ONESHOT_TIMEOUT 1500" && oneShotTimeoutMs == 1500);
  handleConfigCommand("SET_ONESHOT_TIMEOUT 0", false);
  assert(mockChar.value == "OK SET_ONESHOT_TIMEOUT 0" && oneShotTimeoutMs == 0);
  handleConfigCommand("SET_ONESHOT_TIMEOUT 500", false);
  handleConfigCommand("SET_ONESHOT_TIMEOUT 10000", false);
  assert(mockChar.value == "OK SET_ONESHOT_TIMEOUT 10000" && oneShotTimeoutMs == 10000);
  const char *bad[] = { "SET_ONESHOT_TIMEOUT 1", "SET_ONESHOT_TIMEOUT 499", "SET_ONESHOT_TIMEOUT 10001", "SET_ONESHOT_TIMEOUT x", "SET_ONESHOT_TIMEOUT -5", "SET_ONESHOT_TIMEOUT 1e3", "SET_ONESHOT_TIMEOUT 123456" };
  for (const char *c : bad) {
    handleConfigCommand(c, false);
    assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
  }
  assert(oneShotTimeoutMs == 10000);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"ot\":10000") != std::string::npos);
  oneShotTimeoutMs = 0;
  loadKeymapFromNVS();
  assert(oneShotTimeoutMs == 10000);              // aus dem NVS geladen
}

#include "test_logic_main.h"
