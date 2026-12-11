#include "test_logic_common.h"


// -----------------------------------------------------------------------------
// Test 28: Tastenpaar drückt beide Tasten in Reihenfolge und lässt sie umgekehrt los
// -----------------------------------------------------------------------------
TEST(test_key_pair_press_and_release_order) {
  resetState();
  handleConfigCommand("ADD_PAIR 129 46", false);      // Shift + "."
  assert(mockChar.value == "OK ADD_PAIR 0");
  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE + 0;

  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressHistory.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 129 && bleKeyboard.pressHistory[1] == 46);
  assert(bleKeyboard.pressedKeys.size() == 2);
  assert(keySentToHost[2][1]);

  setMillis(1100);
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  assert(!keySentToHost[2][1]);
}

// -----------------------------------------------------------------------------
// Test 28b: Tastenpaar als Halte-Aktion (Mod-Tap) und nicht belegter Index
// -----------------------------------------------------------------------------
TEST(test_key_pair_as_hold_action_and_unknown_index) {
  resetState();
  handleConfigCommand("ADD_PAIR 128 99", false);      // Ctrl + "c"
  KEYMAP[0][2][2] = 'k';
  HOLDMAP[0][2][2] = ACT_KEY_PAIR_BASE + 0;

  setMillis(1000);
  onMatrixKeyChange(2, 2, true);
  setMillis(1000 + TAPPING_TERM_MS);
  processDeferredKeys(1000 + TAPPING_TERM_MS);
  assert(bleKeyboard.pressedKeys.size() == 2);
  assert(bleKeyboard.pressHistory[0] == 128 && bleKeyboard.pressHistory[1] == 99);
  setMillis(1300);
  onMatrixKeyChange(2, 2, false);
  assert(bleKeyboard.pressedKeys.empty());

  // Index 5 ist nicht belegt: kein Tastendruck, kein Absturz
  resetState();
  KEYMAP[0][1][1] = ACT_KEY_PAIR_BASE + 5;
  setMillis(2000);
  onMatrixKeyChange(1, 1, true);
  setMillis(2050);
  onMatrixKeyChange(1, 1, false);
  assert(bleKeyboard.pressHistory.empty());
}

// -----------------------------------------------------------------------------
// Test 28c: ADD_PAIR validiert Argumente und die Obergrenze
// -----------------------------------------------------------------------------
TEST(test_add_pair_validation) {
  resetState();
  handleConfigCommand("ADD_PAIR 0 46", false);
  assert(mockChar.value == "ERR ARGS ADD_PAIR 0 46");
  handleConfigCommand("ADD_PAIR 129 256", false);
  assert(mockChar.value == "ERR ARGS ADD_PAIR 129 256");
  handleConfigCommand("ADD_PAIR 129", false);
  assert(mockChar.value == "ERR ARGS ADD_PAIR 129");
  handleConfigCommand("ADD_PAIR 129 46 7", false);
  assert(mockChar.value == "ERR ARGS ADD_PAIR 129 46 7");
  // Globe, Media und Maus sind gültige Mitglieder
  handleConfigCommand("ADD_PAIR 295 129", false); // Globe + Shift
  assert(mockChar.value == "OK ADD_PAIR 0");
  handleConfigCommand("ADD_PAIR 288 129", false); // Play/Pause + Shift
  assert(mockChar.value == "OK ADD_PAIR 1");
  handleConfigCommand("ADD_PAIR 304 129", false); // Left Click + Shift
  assert(mockChar.value == "OK ADD_PAIR 2");
  handleConfigCommand("CLEAR_PAIRS", false);
  assert(numKeyPairs == 0);
  for (int i = 0; i < MAX_KEY_PAIRS; i++) handleConfigCommand("ADD_PAIR 129 46", false);
  assert(numKeyPairs == MAX_KEY_PAIRS);
  handleConfigCommand("ADD_PAIR 129 46", false);
  assert(mockChar.value == "ERR ARGS ADD_PAIR 129 46");
  handleConfigCommand("CLEAR_PAIRS", false);
  assert(mockChar.value == "OK CLEAR_PAIRS" && numKeyPairs == 0);
}

// -----------------------------------------------------------------------------
// Test 28c2: Tastenpaar mit Mac Globe (Fn) und Maustaste
// -----------------------------------------------------------------------------
TEST(test_key_pair_with_globe_and_mouse) {
  resetState();
  handleConfigCommand("ADD_PAIR 295 129", false); // Globe + Shift
  assert(mockChar.value == "OK ADD_PAIR 0");
  handleConfigCommand("ADD_PAIR 304 129", false); // Left Click + Shift
  assert(mockChar.value == "OK ADD_PAIR 1");

  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE + 0;
  KEYMAP[0][2][2] = ACT_KEY_PAIR_BASE + 1;

  // Globe + Shift drücken
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(mediaBits(KEY_MEDIA_GLOBE) == 0x0400);
  assert(std::find(bleKeyboard.pressedMediaKeys.begin(), bleKeyboard.pressedMediaKeys.end(), 0x0400) != bleKeyboard.pressedMediaKeys.end());
  assert(std::find(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 129) != bleKeyboard.pressedKeys.end());

  // Loslassen
  setMillis(1100);
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedMediaKeys.empty());
  assert(bleKeyboard.pressedKeys.empty());

  // Maus Linksklick + Shift drücken
  setMillis(1200);
  onMatrixKeyChange(2, 2, true);
  assert((bleKeyboard.mouseButtons & MOUSE_BUTTON_LEFT) != 0);
  assert(std::find(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 129) != bleKeyboard.pressedKeys.end());

  // Loslassen
  setMillis(1300);
  onMatrixKeyChange(2, 2, false);
  assert(bleKeyboard.mouseButtons == 0);
  assert(bleKeyboard.pressedKeys.empty());
}

// -----------------------------------------------------------------------------
// Test 28d: SAVE_PAIRS persistiert die Liste, auch eine leere Liste überschreibt die Defaults
// -----------------------------------------------------------------------------
TEST(test_key_pairs_persist_in_nvs) {
  resetState();
  handleConfigCommand("ADD_PAIR 129 46", false);
  handleConfigCommand("ADD_PAIR 131 52", false);
  handleConfigCommand("SAVE_PAIRS", false);
  assert(mockChar.value == "OK SAVE_PAIRS");

  // Neustart: RAM leer, NVS lädt die Paare
  numKeyPairs = 0;
  userKeyPairs[0] = { 0, 0 };
  userKeyPairs[1] = { 0, 0 };
  loadKeymapFromNVS();
  assert(numKeyPairs == 2);
  assert(userKeyPairs[1].first == 131 && userKeyPairs[1].second == 52);

  // Leere Liste gespeichert: einkompilierte Paare gelten beim nächsten Start nicht mehr
  handleConfigCommand("CLEAR_PAIRS", false);
  handleConfigCommand("SAVE_PAIRS", false);
  assert(mockChar.value == "OK SAVE_PAIRS");
  numKeyPairs = 1;
  userKeyPairs[0] = { 129, 46 };
  loadKeymapFromNVS();
  assert(numKeyPairs == 0);
}

// -----------------------------------------------------------------------------
// Tasten-Überschreibungen: Befehle, NVS und GET_CONFIG
// -----------------------------------------------------------------------------
TEST(test_key_override_commands_validate_arguments) {
  resetState();
  handleConfigCommand("CLEAR_OVERRIDES", false);
  assert(mockChar.value == "OK CLEAR_OVERRIDES");
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);  // Shift + Backspace -> Delete
  assert(mockChar.value == "OK ADD_OVERRIDE 0");
  assert(numKeyOverrides == 1 && userKeyOverrides[0].mods == 2 && userKeyOverrides[0].key == 178 && userKeyOverrides[0].replacement == 212);
  const char* bad[] = {
    "ADD_OVERRIDE 0 178 212",     // keine Modifier-Klasse
    "ADD_OVERRIDE 16 178 212",    // Klasse außerhalb
    "ADD_OVERRIDE 2 0 212",       // Taste 0
    "ADD_OVERRIDE 2 178 0",       // Ersatz 0
    "ADD_OVERRIDE 2 256 212",     // zu groß
    "ADD_OVERRIDE 2 129 212",     // Modifier als Taste
    "ADD_OVERRIDE 2 178 129",     // Modifier als Ersatz
    "ADD_OVERRIDE 2 178",         // zu wenig Argumente
    "ADD_OVERRIDE 2 178 212 1 1", // zu viele Argumente
  };
  for (const char* cmd : bad) {
    handleConfigCommand(cmd, false);
    assert(mockChar.value == std::string("ERR ARGS ") + cmd);
  }
  assert(numKeyOverrides == 1);
  // Obergrenze
  for (int i = 1; i < MAX_KEY_OVERRIDES; i++) handleConfigCommand("ADD_OVERRIDE 2 178 212", false);
  assert(numKeyOverrides == MAX_KEY_OVERRIDES);
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);
  assert(mockChar.value == "ERR ARGS ADD_OVERRIDE 2 178 212");
}

TEST(test_key_overrides_persist_in_nvs) {
  resetState();
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);
  handleConfigCommand("ADD_OVERRIDE 9 97 98", false);
  handleConfigCommand("SAVE_OVERRIDES", false);
  assert(mockChar.value == "OK SAVE_OVERRIDES");

  // Neustart: RAM leer, NVS lädt die Liste
  numKeyOverrides = 0;
  userKeyOverrides[0] = { 0, 0, 0, KEY_OVERRIDE_ALL_LAYERS };
  userKeyOverrides[1] = { 0, 0, 0, KEY_OVERRIDE_ALL_LAYERS };
  loadKeymapFromNVS();
  assert(numKeyOverrides == 2);
  assert(userKeyOverrides[1].mods == 9 && userKeyOverrides[1].key == 97 && userKeyOverrides[1].replacement == 98);

  // Leere Liste gespeichert: die einkompilierte Liste gilt beim nächsten Start nicht mehr
  handleConfigCommand("CLEAR_OVERRIDES", false);
  handleConfigCommand("SAVE_OVERRIDES", false);
  assert(mockChar.value == "OK SAVE_OVERRIDES");
  numKeyOverrides = 1;
  userKeyOverrides[0] = { 2, 178, 212, KEY_OVERRIDE_ALL_LAYERS };
  loadKeymapFromNVS();
  assert(numKeyOverrides == 0);
}

TEST(test_key_overrides_in_nvs_with_invalid_entry_are_ignored) {
  resetState();
  // Beschädigte NVS-Daten: eine Überschreibung mit Modifier als Taste
  const uint8_t broken[4] = { 2, 129, 212, 0xFF };
  preferences.begin("dactyl", false);
  preferences.putUChar("num_ovr", 1);
  preferences.putBytes("ovr_v2", broken, sizeof(broken));
  preferences.end();
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(numKeyOverrides == 0);
}

TEST(test_key_overrides_failed_data_write_keeps_old_count_and_reports_error) {
  resetState();
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);
  handleConfigCommand("SAVE_OVERRIDES", false);
  assert(mockChar.value == "OK SAVE_OVERRIDES");
  // Die Daten schlagen fehl: die Anzahl darf nicht zu neuen Daten passen, der Fehler wird gemeldet
  handleConfigCommand("ADD_OVERRIDE 9 97 98", false);
  Preferences::failBytesKey = "ovr_v2";
  handleConfigCommand("SAVE_OVERRIDES", false);
  Preferences::failBytesKey = "";
  assert(mockChar.value == "ERR NVS SAVE_OVERRIDES");
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(numKeyOverrides == 1 && userKeyOverrides[0].key == 178);
}

TEST(test_key_override_strict_flag_command_nvs_and_get_config) {
  resetState();
  handleConfigCommand("CLEAR_OVERRIDES", false);
  handleConfigCommand("ADD_OVERRIDE 18 178 212", false);  // Shift strikt
  assert(mockChar.value == "OK ADD_OVERRIDE 0");
  assert(userKeyOverrides[0].mods == 18);
  handleConfigCommand("ADD_OVERRIDE 16 178 212", false);  // strikt ohne Modifier
  assert(mockChar.value == "ERR ARGS ADD_OVERRIDE 16 178 212");
  handleConfigCommand("SAVE_OVERRIDES", false);
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(numKeyOverrides == 1 && userKeyOverrides[0].mods == 18);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool data = false;
  for (const auto& n : mockChar.notifications) if (n == "OVERRIDE_DATA:{\"o\":0,\"e\":[[18,178,212,255]]}") data = true;
  assert(data);
}

TEST(test_key_override_layer_mask_command_and_nvs) {
  resetState();
  handleConfigCommand("CLEAR_OVERRIDES", false);
  handleConfigCommand("ADD_OVERRIDE 2 178 212 1", false);  // nur Ebene 0
  assert(mockChar.value == "OK ADD_OVERRIDE 0");
  assert(userKeyOverrides[0].layerMask == 1);
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);    // ohne Maske: alle Ebenen
  assert(userKeyOverrides[1].layerMask == KEY_OVERRIDE_ALL_LAYERS);
  const char* bad[] = { "ADD_OVERRIDE 2 178 212 0", "ADD_OVERRIDE 2 178 212 256", "ADD_OVERRIDE 2 178 212 -1",
                        "ADD_OVERRIDE 2 178 212 1 9" };
  for (const char* b : bad) {
    handleConfigCommand(b, false);
    assert(mockChar.value == std::string("ERR ARGS ") + b);
  }
  assert(numKeyOverrides == 2);
  handleConfigCommand("SAVE_OVERRIDES", false);
  assert(mockChar.value == "OK SAVE_OVERRIDES");
  assert(preferences.isKey("ovr_v2") && !preferences.isKey("ovr_data"));
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(numKeyOverrides == 2 && userKeyOverrides[0].layerMask == 1 && userKeyOverrides[1].layerMask == KEY_OVERRIDE_ALL_LAYERS);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool data = false;
  for (const auto& n : mockChar.notifications) {
    if (n == "OVERRIDE_DATA:{\"o\":0,\"e\":[[2,178,212,1],[2,178,212,255]]}") data = true;
  }
  assert(data);
}

TEST(test_key_overrides_legacy_nvs_format_loads_for_all_layers) {
  resetState();
  // Altes Format ovr_data: 3 Bytes je Eintrag, ohne Ebenenmaske
  const uint8_t legacy[6] = { 2, 178, 212, 9, 97, 98 };
  preferences.begin("dactyl", false);
  preferences.putUChar("num_ovr", 2);
  preferences.putBytes("ovr_data", legacy, sizeof(legacy));
  preferences.end();
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(numKeyOverrides == 2);
  assert(userKeyOverrides[0].mods == 2 && userKeyOverrides[0].key == 178 && userKeyOverrides[0].replacement == 212);
  assert(userKeyOverrides[0].layerMask == KEY_OVERRIDE_ALL_LAYERS && userKeyOverrides[1].layerMask == KEY_OVERRIDE_ALL_LAYERS);
  assert(userKeyOverrides[1].mods == 9 && userKeyOverrides[1].key == 97 && userKeyOverrides[1].replacement == 98);
  // Ein ungültiger Maskenwert im neuen Format verwirft die Liste
  const uint8_t badMask[4] = { 2, 178, 212, 0 };
  preferences.begin("dactyl", false);
  preferences.putUChar("num_ovr", 1);
  preferences.putBytes("ovr_v2", badMask, sizeof(badMask));
  preferences.end();
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(numKeyOverrides == 0);
}

TEST(test_new_app_defaults_remove_stored_key_overrides) {
  resetState();
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);
  handleConfigCommand("SAVE_OVERRIDES", false);
  handleConfigCommand("SAVE_NVS", false);
  // Ein Flash aus der App (ID != 0) bringt die Überschreibungen mit: die gespeicherte Liste fällt weg
  testDefaultsId = 12345;
  numKeyOverrides = 0;
  loadKeymapFromNVS();
  assert(!preferences.isKey("num_ovr") && !preferences.isKey("ovr_v2") && !preferences.isKey("ovr_data"));
  testDefaultsId = 0;
}

// -----------------------------------------------------------------------------
// Test 28f: CLEAR_PAIRS während ein Paar gehalten wird lässt keine Taste hängen
// -----------------------------------------------------------------------------
TEST(test_clear_pairs_releases_held_pair) {
  resetState();
  handleConfigCommand("ADD_PAIR 129 46", false);
  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE + 0;
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressedKeys.size() == 2);

  handleConfigCommand("CLEAR_PAIRS", false);
  handleConfigCommand("ADD_PAIR 131 97", false);   // neues Paar 0 mit anderen Tasten
  assert(bleKeyboard.pressedKeys.empty());

  bleKeyboard.pressHistory.clear();
  setMillis(1100);
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty());
  assert(bleKeyboard.pressHistory.empty());         // kein nachträglicher Tipp mit dem neuen Paar
}

// -----------------------------------------------------------------------------
// Test 28g: Neue App-Belegung verwirft alte Tastenpaare aus dem NVS
// -----------------------------------------------------------------------------
TEST(test_app_flash_discards_stored_key_pairs) {
  resetState();
  handleConfigCommand("ADD_PAIR 129 46", false);
  handleConfigCommand("SAVE_PAIRS", false);
  loadKeymapFromNVS();                              // Fingerprint der aktuellen Defaults speichern

  // Flash aus der App: neue Defaults-ID, neue einkompilierte Paare
  testDefaultsId = 0xBEEF;
  numKeyPairs = 1;
  userKeyPairs[0] = { 131, 97 };
  loadKeymapFromNVS();
  assert(numKeyPairs == 1);
  assert(userKeyPairs[0].first == 131 && userKeyPairs[0].second == 97);
  assert(!preferences.isKey("num_pairs"));

  // Reiner Firmware-Flash (gleiche Defaults): gespeicherte Paare bleiben erhalten
  handleConfigCommand("CLEAR_PAIRS", false);
  handleConfigCommand("ADD_PAIR 128 99", false);
  handleConfigCommand("SAVE_PAIRS", false);
  userKeyPairs[0] = { 131, 97 };
  loadKeymapFromNVS();
  assert(userKeyPairs[0].first == 128 && userKeyPairs[0].second == 99);
}

// -----------------------------------------------------------------------------
// Umlaut-Aktion: Tottaste Alt + u, danach der Vokal; ß = Alt + s; einmal pro Tastendruck
// -----------------------------------------------------------------------------
TEST(test_umlaut_action_sends_dead_key_sequence) {
  resetState();
  KEYMAP[0][2][4] = ACT_UMLAUT_OE;
  setMillis(1000);
  onMatrixKeyChange(2, 4, true);
  std::vector<uint8_t> expected = { KEY_LEFT_ALT, 'u', 'o' };
  assert(bleKeyboard.pressHistory == expected);
  assert(bleKeyboard.pressedKeys.empty());            // alles wieder losgelassen
  setMillis(1100);
  onMatrixKeyChange(2, 4, false);
  assert(bleKeyboard.pressHistory == expected);       // Loslassen sendet nichts nach

  // Großbuchstabe: der Vokal kommt als 'U' (Shift implizit über dactylAsciiToHid)
  resetState();
  KEYMAP[0][1][5] = ACT_UMLAUT_UE_UPPER;
  onMatrixKeyChange(1, 5, true);
  expected = { KEY_LEFT_ALT, 'u', 'U' };
  assert(bleKeyboard.pressHistory == expected);
  onMatrixKeyChange(1, 5, false);

  // ß ist Alt + s ohne Vokal
  resetState();
  KEYMAP[0][0][5] = ACT_UMLAUT_SZ;
  onMatrixKeyChange(0, 5, true);
  expected = { KEY_LEFT_ALT, 's' };
  assert(bleKeyboard.pressHistory == expected);
  assert(bleKeyboard.pressedKeys.empty());
  onMatrixKeyChange(0, 5, false);

  // Codes außerhalb des Bereichs sind keine Umlaute
  assert(isUmlautAction(ACT_UMLAUT_SZ) && !isUmlautAction(ACT_UMLAUT_BASE + NUM_UMLAUT_ACTIONS));
  assert(!isUmlautAction(ACT_KEY_PAIR_BASE + 15));
}

// Gehaltene Modifier: vor der Folge gelöst, danach wiederhergestellt (kein Alt + Shift + u, Alt bleibt gehalten)
TEST(test_umlaut_releases_and_restores_held_modifiers) {
  resetState();
  KEYMAP[0][3][5] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][4] = ACT_UMLAUT_OE;
  setMillis(1000);
  keyState[3][5] = true; onMatrixKeyChange(3, 5, true);
  bleKeyboard.keyEvents.clear();
  setMillis(1100);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  std::vector<int> expected = { -KEY_LEFT_SHIFT, KEY_LEFT_ALT, 'u', -'u', -KEY_LEFT_ALT, 'o', -'o', KEY_LEFT_SHIFT };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_LEFT_SHIFT);
  keyState[2][4] = false; onMatrixKeyChange(2, 4, false);
  keyState[3][5] = false; onMatrixKeyChange(3, 5, false);
  assert(bleKeyboard.pressedKeys.empty());

  // Gehaltenes Alt bleibt nach der Folge gedrückt
  resetState();
  KEYMAP[0][4][5] = KEY_LEFT_ALT;
  KEYMAP[0][0][5] = ACT_UMLAUT_SZ;
  keyState[4][5] = true; onMatrixKeyChange(4, 5, true);
  bleKeyboard.keyEvents.clear();
  keyState[0][5] = true; onMatrixKeyChange(0, 5, true);
  expected = { -KEY_LEFT_ALT, KEY_LEFT_ALT, 's', -'s', -KEY_LEFT_ALT, KEY_LEFT_ALT };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == KEY_LEFT_ALT);

  // Ein Tastenpaar mit Modifier zählt ebenfalls als gehalten
  resetState();
  numKeyPairs = 1;
  userKeyPairs[0] = { KEY_LEFT_GUI, 'c' };
  KEYMAP[0][3][0] = ACT_KEY_PAIR_BASE;
  KEYMAP[0][2][5] = ACT_UMLAUT_AE;
  keyState[3][0] = true; onMatrixKeyChange(3, 0, true);
  bleKeyboard.keyEvents.clear();
  keyState[2][5] = true; onMatrixKeyChange(2, 5, true);
  assert(bleKeyboard.keyEvents.front() == -KEY_LEFT_GUI && bleKeyboard.keyEvents.back() == KEY_LEFT_GUI);

  // Ein gehaltenes Zeichen mit implizitem Shift ('A') zählt als gehaltenes Shift
  resetState();
  KEYMAP[0][2][0] = 'A';
  KEYMAP[0][2][4] = ACT_UMLAUT_OE;
  keyState[2][0] = true; onMatrixKeyChange(2, 0, true);
  bleKeyboard.keyEvents.clear();
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  expected = { -KEY_LEFT_SHIFT, KEY_LEFT_ALT, 'u', -'u', -KEY_LEFT_ALT, 'o', -'o', KEY_LEFT_SHIFT };
  assert(bleKeyboard.keyEvents == expected);

  // Ohne gehaltene Modifier bleibt die Folge unverändert
  resetState();
  KEYMAP[0][2][4] = ACT_UMLAUT_OE;
  onMatrixKeyChange(2, 4, true);
  expected = { KEY_LEFT_ALT, 'u', -'u', -KEY_LEFT_ALT, 'o', -'o' };
  assert(bleKeyboard.keyEvents == expected);
}

// Umlaut als Doppel-Tipp-Aktion und als Halten, das der Druck einer anderen Taste erzwingt
TEST(test_umlaut_as_double_tap_and_forced_hold) {
  resetState();
  KEYMAP[0][2][4] = ';';
  DTAPMAP[0][2][4] = ACT_UMLAUT_OE;
  tapKeyAt(2, 4, 1000, 1050);
  assert(bleKeyboard.pressHistory.empty());            // erster Tipp wartet auf das Fenster
  setMillis(1100);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  std::vector<uint8_t> expected = { KEY_LEFT_ALT, 'u', 'o' };
  assert(bleKeyboard.pressHistory == expected);
  assert(bleKeyboard.pressedKeys.empty());
  setMillis(1300);
  keyState[2][4] = false; onMatrixKeyChange(2, 4, false);
  setMillis(2000);
  processDeferredKeys(millis());
  assert(bleKeyboard.pressHistory == expected);       // kein Tap ';' und keine zweite Folge
  assert(countPresses(';') == 0);

  // Erzwungenes Halten: eine andere Taste entscheidet die Taste sofort als Halten
  resetState();
  KEYMAP[0][2][3] = 'l';
  HOLDMAP[0][2][3] = ACT_UMLAUT_AE;
  KEYMAP[0][2][0] = 'h';
  setMillis(1000);
  keyState[2][3] = true; onMatrixKeyChange(2, 3, true);
  setMillis(1050);
  keyState[2][0] = true; onMatrixKeyChange(2, 0, true);
  expected = { KEY_LEFT_ALT, 'u', 'a', 'h' };
  assert(bleKeyboard.pressHistory == expected);       // Folge vor der abhängigen Taste
  keyState[2][0] = false; onMatrixKeyChange(2, 0, false);
  setMillis(1500);
  processDeferredKeys(millis());
  keyState[2][3] = false; onMatrixKeyChange(2, 3, false);
  assert(bleKeyboard.pressHistory == expected);       // kein Tap 'l', keine zweite Folge
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_umlaut_ae_during_caps_word_sends_plain_sequence_and_keeps_caps_word) {
  // Schutztest: der Master gibt dem Vokal Shift und beendet Caps Word nicht (test_split_hid.cpp, dort auch der Ablauf
  // nach CAPS_WORD_IDLE_MS); die Logik sendet weder Shift noch ein Umschalten
  resetState();
  KEYMAP[0][5][1] = ACT_CAPS_WORD;
  KEYMAP[0][2][4] = ACT_UMLAUT_AE;
  tapKeyAt(5, 1, 1000, 1050);
  bleKeyboard.pressHistory.clear();
  tapKeyAt(2, 4, 1100, 1150);
  std::vector<uint8_t> expected = { KEY_LEFT_ALT, 'u', 'a' };
  assert(bleKeyboard.pressHistory == expected);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{0}));   // nur das erste Umschalten
}

// Gehaltene One-Shot-Tasten zählen nicht in heldModifierMask: das Umlaut löst und drückt keinen Modifier
TEST(test_umlaut_while_one_shot_key_held_sends_plain_sequence) {
  resetState();
  KEYMAP[0][5][1] = ACT_OSM_LSHIFT;
  KEYMAP[0][2][4] = ACT_UMLAUT_AE;
  setMillis(1000);
  keyState[5][1] = true; onMatrixKeyChange(5, 1, true);
  assert(heldModifierMask() == 0);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  std::vector<int> expected = { KEY_LEFT_ALT, 'u', -'u', -KEY_LEFT_ALT, 'a', -'a' };
  assert(bleKeyboard.keyEvents == expected);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{2}));
}

TEST(test_clear_pairs_during_held_repeat_releases_the_pair) {
  resetState();
  numKeyPairs = 1;
  userKeyPairs[0].first = KEY_LEFT_ALT;
  userKeyPairs[0].second = '*';
  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE;
  KEYMAP[0][2][2] = ACT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  pressKey(2, 2);
  assert(bleKeyboard.pressedKeys.size() == 2);
  handleConfigCommand("CLEAR_PAIRS", false);
  assert(bleKeyboard.pressedKeys.empty());                 // das Paar ist gelöst, bevor die Tabelle sich ändert
  assert(testPairReleases >= 1);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_clear_pairs_during_held_alt_repeat_keeps_the_key_state_clean) {
  resetState();
  KEYMAP[0][2][1] = KEY_DELETE;
  KEYMAP[0][2][2] = ACT_ALT_REPEAT;
  tapKeyAt(2, 1, 1000, 1020);
  pressKey(2, 2);
  assert(bleKeyboard.pressedKeys.size() == 1);                    // Backspace gehalten
  handleConfigCommand("CLEAR_PAIRS", false);
  releaseKey(2, 2);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_key_pairs_accept_new_system_and_pan_codes) {
  resetState();
  assert(isValidKeyPairMemberCode(ACT_MEDIA_BRIGHTNESS_UP) && isValidKeyPairMemberCode(ACT_MEDIA_BRIGHTNESS_DOWN));
  assert(isValidKeyPairMemberCode(ACT_MEDIA_MISSION_CONTROL) && isValidKeyPairMemberCode(ACT_MEDIA_LAUNCHPAD));
  assert(isValidKeyPairMemberCode(ACT_MOUSE_WHEEL_LEFT) && isValidKeyPairMemberCode(ACT_MOUSE_WHEEL_RIGHT));
  assert(!isValidKeyPairMemberCode(0x12C) && !isValidKeyPairMemberCode(0x13B));
  handleConfigCommand("ADD_PAIR 129 298", false); // Shift + Mission Control (0x12A)
  assert(mockChar.value == "OK ADD_PAIR 0");
  handleConfigCommand("ADD_PAIR 299 296", false); // Launchpad (0x12B) + Helligkeit + (0x128)
  assert(mockChar.value == "OK ADD_PAIR 1");
  handleConfigCommand("ADD_PAIR 128 313", false); // Ctrl + Pan links (0x139)
  assert(mockChar.value == "OK ADD_PAIR 2");
  handleConfigCommand("ADD_PAIR 128 300", false); // 0x12C ist keine Aktion
  assert(mockChar.value == "ERR ARGS ADD_PAIR 128 300");

  KEYMAP[0][2][1] = ACT_KEY_PAIR_BASE + 0;
  KEYMAP[0][2][2] = ACT_KEY_PAIR_BASE + 1;
  KEYMAP[0][2][3] = ACT_KEY_PAIR_BASE + 2;
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 129);
  assert(bleKeyboard.pressedMediaKeys.size() == 1 && bleKeyboard.pressedMediaKeys[0] == mediaBits(KEY_MEDIA_MISSION_CONTROL));
  onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.pressedKeys.empty() && bleKeyboard.pressedMediaKeys.empty());

  onMatrixKeyChange(2, 2, true);
  assert(bleKeyboard.pressedMediaKeys.size() == 2);
  assert(bleKeyboard.pressedMediaKeys[0] == mediaBits(KEY_MEDIA_LAUNCHPAD));
  assert(bleKeyboard.pressedMediaKeys[1] == mediaBits(KEY_MEDIA_BRIGHTNESS_UP));
  onMatrixKeyChange(2, 2, false);
  assert(bleKeyboard.pressedMediaKeys.empty());

  onMatrixKeyChange(2, 3, true);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 128);
  assert(bleKeyboard.mousePans.size() == 1 && bleKeyboard.mousePans[0] == -1);
  onMatrixKeyChange(2, 3, false);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_key_lock_keeps_mouse_button_held_and_second_press_releases) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT;
  klTap(0, 0);                                           // vormerken, sendet nichts
  assert(bleKeyboard.mouseButtons == 0 && bleKeyboard.pressedKeys.empty() && bleKeyboard.pressHistory.empty());
  pressKey(2, 1);
  assert(bleKeyboard.mouseButtons == MOUSE_BUTTON_LEFT);
  releaseKey(2, 1);
  assert(bleKeyboard.mouseButtons == MOUSE_BUTTON_LEFT); // gesperrt: bleibt nach dem Loslassen gehalten
  pressKey(2, 1);                                        // zweiter Druck löst
  assert(bleKeyboard.mouseButtons == 0);
  releaseKey(2, 1);
  assert(bleKeyboard.mouseButtons == 0);
  // Danach wirkt die Taste wieder normal und die Vormerkung ist verbraucht
  pressKey(2, 1);
  assert(bleKeyboard.mouseButtons == MOUSE_BUTTON_LEFT);
  releaseKey(2, 1);
  assert(bleKeyboard.mouseButtons == 0);
}

TEST(test_key_lock_keeps_key_held_across_halves_and_second_press_releases) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][2] = 'a';
  klTap(0, 0);
  pressKey(2, 1);
  releaseKey(2, 1);
  assert(std::count(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), KEY_LEFT_SHIFT) == 1);
  klTap(2, 2);                                            // die nächste Taste ist nicht gesperrt
  assert(std::count(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 'a') == 0);
  pressKey(2, 1);                                         // zweiter Druck
  releaseKey(2, 1);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_key_lock_locks_only_the_next_input) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
  klTap(0, 0);
  pressKey(2, 1);
  pressKey(2, 2);
  releaseKey(2, 2);
  releaseKey(2, 1);
  assert(std::count(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 'a') == 1);
  assert(std::count(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 'b') == 0);
}

TEST(test_key_lock_is_released_by_release_all_and_host_loss) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT;
  klTap(0, 0);
  klTap(2, 1);
  assert(bleKeyboard.mouseButtons == MOUSE_BUTTON_LEFT);
  bleKeyboard.releaseAll();
  assert(bleKeyboard.mouseButtons == 0);
  klTap(2, 1);                                            // die Sperre ist weg, die Vormerkung auch
  assert(bleKeyboard.mouseButtons == 0);
}

TEST(test_key_lock_is_released_by_standby_and_release_all) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = 'a';
  klTap(0, 0);
  klTap(2, 1);
  assert(std::count(bleKeyboard.pressedKeys.begin(), bleKeyboard.pressedKeys.end(), 'a') == 1);
  keyLockReleaseAll();                                    // Standby
  assert(bleKeyboard.pressedKeys.empty());
  klTap(0, 0);
  klTap(2, 1);
  assert(bleKeyboard.pressedKeys.size() == 1);
  bleKeyboard.releaseAll();                               // Config Mode ruft releaseAll() (dactyl_right.ino)
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_key_lock_without_host_arms_nothing) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = 'a';
  bleKeyboard.connected = false;
  klTap(0, 0);
  bleKeyboard.connected = true;
  klTap(2, 1);
  assert(bleKeyboard.pressedKeys.empty());                // normaler Tipp, nichts gesperrt
}

#include "test_logic_main.h"
