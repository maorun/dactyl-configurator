#include "test_logic_common.h"
#include "settings_ranges_cases.h"  // erzeugt aus tests/settings_ranges.json (scripts/settings-ranges-header.py)


// -----------------------------------------------------------------------------
// Test 2: Security - BLE Command Rejection in Normal Mode (Finding #1)
// -----------------------------------------------------------------------------
TEST(test_security_ble_command_rejection) {
  resetState();
  isConfigMode = false;

  // Attempting to write a key over BLE while in normal keyboard mode MUST fail
  handleConfigCommand("SET_KEY 0 0 0 42", true);
  assert(KEYMAP[0][0][0] == 0); // Not modified!
  assert(mockChar.notifications.empty());

  // Attempting to reset config over BLE in normal mode MUST fail
  Preferences prefs;
  prefs.putString("test", "val");
  handleConfigCommand("RESET_CONFIG", true);
  assert(prefs.isKey("test")); // NVS not wiped!

  // In normal mode, ENTER_CONFIG and GET_INFO over BLE MUST be permitted
  handleConfigCommand("GET_INFO", true);
  assert(!mockChar.notifications.empty());
  assert(mockChar.value.find("DEVICE_INFO:") != std::string::npos);
  assert(mockChar.value.find("\"side\":\"R\"") != std::string::npos);
  assert(mockChar.value.find("\"fw\":" + std::to_string(DACTYL_FW_VERSION) + ",") != std::string::npos);
  // Master-Build: left_fw und left_link am Ende, die Zeile endet mit der schließenden Klammer
  std::string linkTail = std::string(",\"left_link\":") + testLeftLink + "}";
  for (long v : {0L, -1L, 65535L}) {
    testLeftFw = v;
    handleConfigCommand("GET_INFO", true);
    std::string tail = ",\"left_fw\":" + std::to_string(v) + linkTail;
    assert(mockChar.value.size() > tail.size());
    assert(mockChar.value.compare(mockChar.value.size() - tail.size(), tail.size(), tail) == 0);
    assert(mockChar.value.find("\"config_mode\":false,\"left_fw\"") != std::string::npos);
  }
  // Ein langer Gerätename schneidet die Zeile nicht ab
  String savedName = deviceName;
  deviceName = "1234567890123456789012345678901";
  testLeftFw = -1;
  handleConfigCommand("GET_INFO", true);
  assert(mockChar.value.find("\"left_fw\":-1" + linkTail) != std::string::npos);
  // Größte Zahlen in left_link (je 10 Stellen) mit langem Namen: gültig abgeschlossen, im Puffer (768) und
  // unter dem BLE-Attributlimit (512)
  testLeftLink = "{\"up\":1,\"ms\":4294967295,\"ever\":1,\"losses\":4294967295,\"rx_dropped\":4294967295,\"key_dropped\":4294967295,\"rssi\":-127,\"rssi_min\":-127}";
  testLeftFw = 65535;
  oneShotTimeoutMs = 10000;                    // größtes "ot"-Feld
  handleConfigCommand("GET_INFO", true);
  oneShotTimeoutMs = 0;
  std::string maxTail = std::string(",\"left_fw\":65535,\"left_link\":") + testLeftLink + "}";
  assert(mockChar.value.size() < 512 && mockChar.value.size() > maxTail.size());
  assert(mockChar.value.compare(mockChar.value.size() - maxTail.size(), maxTail.size(), maxTail) == 0);
  testLeftLink = "null";                       // Config Mode oder ESP-NOW nicht gestartet (deviceInfoLeftLink)
  handleConfigCommand("GET_INFO", true);
  assert(mockChar.value.find(",\"left_link\":null}") != std::string::npos);
  testLeftLink = "{\"up\":1,\"ms\":1234,\"ever\":1,\"losses\":2,\"rx_dropped\":3,\"key_dropped\":4,\"rssi\":-61,\"rssi_min\":-70}";
  deviceName = savedName;
  testLeftFw = 0;

  // ENTER_CONFIG über BLE ist im Tastaturmodus abgelehnt: Config-Modus nur physisch oder per USB
  handleConfigCommand("ENTER_CONFIG", true);
  assert(enterConfigRequested == false);
  handleConfigCommand("ENTER_CONFIG", false);
  assert(enterConfigRequested == true);

  // In config mode, SET_KEY over BLE MUST succeed
  isConfigMode = true;
  handleConfigCommand("SET_KEY 0 0 0 42", true);
  assert(KEYMAP[0][0][0] == 42);

  // Commands via USB Serial (fromBle = false) are ALWAYS permitted
  isConfigMode = false;
  handleConfigCommand("SET_KEY 0 0 0 99", false);
  assert(KEYMAP[0][0][0] == 99);
}

TEST(test_config_command_table_names_are_unique) {
  assert(CONFIG_COMMAND_COUNT > 60);
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    assert(CONFIG_COMMANDS[i].name != nullptr && CONFIG_COMMANDS[i].name[0] != '\0');
    assert(CONFIG_COMMANDS[i].handler != nullptr);
    for (size_t j = i + 1; j < CONFIG_COMMAND_COUNT; j++) {
      assert(std::strcmp(CONFIG_COMMANDS[i].name, CONFIG_COMMANDS[j].name) != 0);
    }
  }
}

TEST(test_config_command_table_every_entry_is_reachable) {
  // Kein früherer Eintrag verdeckt einen späteren (Präfix vor Exakt, SET_K vor SET_KEY und ähnlich)
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    String cmd = configCommandTextForTest(CONFIG_COMMANDS[i]);
    const ConfigCommandEntry *found = findConfigCommand(cmd);
    assert(found == &CONFIG_COMMANDS[i]);
  }
  assert(findConfigCommand(String("NO_SUCH_COMMAND")) == nullptr);
  // ADD_MACRO ohne Argument und mit Argument, aber kein Präfix-Treffer auf ADD_MACRO_STEP
  assert(findConfigCommand(String("ADD_MACRO")) != nullptr);
  assert(findConfigCommand(String("ADD_MACRO 3")) == findConfigCommand(String("ADD_MACRO")));
  assert(findConfigCommand(String("ADD_MACROX")) == nullptr);
}

TEST(test_config_command_ble_in_keyboard_mode_runs_nothing_except_get_info) {
  resetState();
  isConfigMode = false;
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    String cmd = configCommandTextForTest(CONFIG_COMMANDS[i]);
    mockChar.notifications.clear();
    uint32_t before = configCommandDispatchCount;
    bool enterBefore = enterConfigRequested;
    handleConfigCommand(cmd, true);
    bool isGetInfo = std::strcmp(CONFIG_COMMANDS[i].name, "GET_INFO") == 0;
    if (isGetInfo) {
      assert(configCommandDispatchCount == before + 1);
      assert(!mockChar.notifications.empty());
      assert(mockChar.notifications.back().find("DEVICE_INFO:") != std::string::npos);
    } else {
      // Der Handler läuft nicht. Genau zwei Befehlsgruppen antworten über BLE im Tastaturmodus:
      // OTA_* mit OTA_ERR:NOT_CONFIG_MODE und GET_DIAG mit ERR FORBIDDEN GET_DIAG; alle anderen schweigen.
      assert(configCommandDispatchCount == before);
      assert(enterConfigRequested == enterBefore);
      if (std::strncmp(CONFIG_COMMANDS[i].name, "OTA_", 4) == 0) {
        assert(mockChar.notifications.size() == 1);
        assert(mockChar.notifications[0] == "OTA_ERR:NOT_CONFIG_MODE");
      } else if (std::strcmp(CONFIG_COMMANDS[i].name, "GET_DIAG") == 0) {
        assert(mockChar.notifications.size() == 1);
        assert(mockChar.notifications[0] == "ERR FORBIDDEN GET_DIAG");
      } else {
        assert(mockChar.notifications.empty());
      }
    }
  }
}

TEST(test_config_command_deny_name_falls_back_to_command_name) {
  ConfigCommandEntry withDeny = {"X_CMD ", CFG_MATCH_PREFIX, nullptr, true, "X_CMD"};
  ConfigCommandEntry noDeny = {"Y_CMD", CFG_MATCH_EXACT, nullptr, true, nullptr};
  assert(std::strcmp(configCommandDenyName(withDeny), "X_CMD") == 0);
  assert(std::strcmp(configCommandDenyName(noDeny), "Y_CMD") == 0);
}

TEST(test_config_command_usb_only_rule_in_config_mode) {
  resetState();
  isConfigMode = true;
  size_t usbOnlyCount = 0;
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    const ConfigCommandEntry &e = CONFIG_COMMANDS[i];
    if (!e.usbOnly) continue;
    usbOnlyCount++;
    assert(e.denyName != nullptr);
    mockChar.notifications.clear();
    uint32_t before = configCommandDispatchCount;
    handleConfigCommand(configCommandTextForTest(e), true);
    assert(configCommandDispatchCount == before);
    assert(mockChar.notifications.size() == 1);
    assert(mockChar.notifications[0] == std::string("ERR FORBIDDEN ") + e.denyName);
  }
  // Genau diese Befehle sind nur über USB-Serial erlaubt
  assert(usbOnlyCount == 4);
  for (const char *name : {"TEST_MATRIX 1", "TEST_MATRIX 0", "DEBUG_MACRO_STEP RELEASE", "DEBUG_MACRO_STEP "}) {
    bool found = false;
    for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
      if (std::strcmp(CONFIG_COMMANDS[i].name, name) == 0) { found = CONFIG_COMMANDS[i].usbOnly; break; }
    }
    assert(found);
  }
  // Über USB-Serial laufen sie
  mockChar.notifications.clear();
  uint32_t before = configCommandDispatchCount;
  handleConfigCommand("DEBUG_MACRO_STEP RELEASE", false);
  assert(configCommandDispatchCount == before + 1);
  assert(mockChar.notifications.size() == 1);
  assert(mockChar.notifications[0] == "OK DEBUG_MACRO_RELEASE");
  // Jeder andere Eintrag erreicht seinen Handler über BLE im Config-Modus (ein ERR ARGS ist zulässig)
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    const ConfigCommandEntry &e = CONFIG_COMMANDS[i];
    if (e.usbOnly || std::strncmp(e.name, "OTA_", 4) == 0 || std::strcmp(e.name, "RESET_CONFIG") == 0 ||
        std::strcmp(e.name, "ENTER_CONFIG") == 0 || std::strcmp(e.name, "EXIT_CONFIG") == 0) continue;
    uint32_t b = configCommandDispatchCount;
    handleConfigCommand(configCommandTextForTest(e), true);
    assert(configCommandDispatchCount == b + 1);
  }
  isConfigMode = false;
}

// -----------------------------------------------------------------------------
// Test 3: Security - BLE Keystroke Notification Suppression (Finding #1)
// -----------------------------------------------------------------------------
TEST(test_security_ble_notification_suppression) {
  resetState();
  isConfigMode = false;

  // In normal mode, sending KEY_PRESS/KEY_RELEASE must NOT notify BLE subscribers
  mockChar.notifications.clear();
  sendConfigNotification("KEY_PRESS:{\"r\":1,\"c\":1,\"key\":\"A\"}");
  assert(mockChar.notifications.empty()); // Blocked!

  sendConfigNotification("KEY_RELEASE:{\"r\":1,\"c\":1}");
  assert(mockChar.notifications.empty()); // Blocked!

  // Non-keystroke notifications (e.g. MODE:CONFIG, DEVICE_INFO) MUST still notify
  sendConfigNotification("MODE:CONFIG");
  assert(mockChar.notifications.size() == 1);
  assert(mockChar.notifications[0] == "MODE:CONFIG");

  // In Config Mode, live monitor keystrokes MUST be notified to configurator app
  isConfigMode = true;
  sendConfigNotification("KEY_PRESS:{\"r\":1,\"c\":1,\"key\":\"A\"}");
  assert(mockChar.notifications.size() == 2);
  assert(mockChar.notifications[1] == "KEY_PRESS:{\"r\":1,\"c\":1,\"key\":\"A\"}");
}

TEST(test_config_countdown_entry_and_period) {
  resetState();
  isConfigMode = true;
  setMillis(10000);
  lastActivityTime = 10000;
  mockChar.notifications.clear(); mockChar.countdown.clear();
  configCountdownReset(millis());
  configCountdownTick(millis());
  std::string last;
  assert(countCountdownLines(mockChar.countdown, &last) == 1);
  assert(last == "CONFIG_LEFT:180");
  // Innerhalb von 15 s keine weitere Zeile
  advanceMillis(14000);
  configCountdownTick(millis());
  assert(countCountdownLines(mockChar.countdown) == 1);
  advanceMillis(1000);
  configCountdownTick(millis());
  assert(countCountdownLines(mockChar.countdown, &last) == 2);
  assert(last == "CONFIG_LEFT:165");
  // Die Restzeit endet bei 0, nie negativ
  assert(configCountdownSeconds(lastActivityTime + 180000UL, lastActivityTime) == 0);
  assert(configCountdownSeconds(lastActivityTime + 999999UL, lastActivityTime) == 0);
  assert(configCountdownSeconds(lastActivityTime + 150500UL, lastActivityTime) == 29);
}

TEST(test_config_countdown_after_ok_answer_and_get_info) {
  resetState();
  isConfigMode = true;
  setMillis(50000);
  mockChar.notifications.clear(); mockChar.countdown.clear(); mockChar.order.clear();
  configCountdownReset(millis());
  handleConfigCommand("SAVE_NVS", true);
  // Der Befehl startet den Timer neu; direkt nach der OK-Antwort folgt die volle Frist
  assert(!mockChar.notifications.empty() && mockChar.notifications.back().rfind("OK SAVE_NVS", 0) == 0);
  assert(mockChar.countdown.size() == 1 && mockChar.countdown[0] == "CONFIG_LEFT:180");
  // Reihenfolge: erst die OK-Antwort, dann die Restzeit
  assert(mockChar.order.size() >= 2);
  assert(mockChar.order[mockChar.order.size() - 2].rfind("OK SAVE_NVS", 0) == 0);
  assert(mockChar.order.back() == "CONFIG_LEFT:180");
  // Eine zweite OK-Antwort binnen 1 s bekommt keine zweite Zeile (sonst verdoppelt eine Sync-Folge die Notifications)
  advanceMillis(500);
  handleConfigCommand("SAVE_NVS", true);
  assert(mockChar.countdown.size() == 1);
  // Nach 1 s folgt die Zeile wieder
  advanceMillis(600);
  handleConfigCommand("SAVE_NVS", true);
  assert(mockChar.countdown.size() == 2);
  // Die Zeile nach der OK-Antwort setzt die 15-s-Periode neu
  mockChar.countdown.clear();
  advanceMillis(14000);
  configCountdownTick(millis());
  assert(mockChar.countdown.empty());
  advanceMillis(1000);
  configCountdownTick(millis());
  assert(mockChar.countdown.size() == 1);
  // GET_INFO (Verlängern-Button) hat keine OK-Antwort und liefert die Restzeit trotzdem
  advanceMillis(100000);
  mockChar.notifications.clear(); mockChar.countdown.clear();
  handleConfigCommand("GET_INFO", true);
  std::string last;
  assert(countCountdownLines(mockChar.countdown, &last) == 1);
  assert(last == "CONFIG_LEFT:180");
}

TEST(test_config_countdown_absent_in_keyboard_mode) {
  resetState();
  isConfigMode = false;
  setMillis(20000);
  mockChar.notifications.clear(); mockChar.countdown.clear();
  Serial.clear();
  configCountdownReset(millis());
  configCountdownTick(millis());
  sendConfigCountdown();
  handleConfigCommand("GET_INFO", true);
  handleConfigCommand("SAVE_NVS", false);
  // Auch eine direkt gesendete Zeile bleibt im Tastaturmodus aus
  sendConfigNotification("CONFIG_LEFT:100");
  assert(countCountdownLines(mockChar.countdown) == 0);
  assert(countCountdownLines(mockChar.notifications) == 0);
  // Auch USB-Serial bleibt frei von der Zeile
  assert(countCountdownLines(Serial.outputLines) == 0);
}

// Ohne configMutex (vor dem Setup) sendet der Tick ohne Take
TEST(test_config_countdown_tick_without_config_mutex) {
  resetState();
  isConfigMode = true;
  setMillis(40000);
  lastActivityTime = 40000;
  mockChar.countdown.clear();
  SemaphoreHandle_t saved = configMutex;
  configMutex = nullptr;
  configCountdownReset(millis());
  configCountdownTick(millis());
  configMutex = saved;
  assert(mockChar.countdown.size() == 1);
}

// Der Tick läuft in loop() und teilt die Characteristic mit dem BLE-Task: bei besetztem configMutex entfällt er
// und die Zeile bleibt fällig
TEST(test_config_countdown_tick_waits_for_config_mutex) {
  resetState();
  isConfigMode = true;
  setMillis(30000);
  lastActivityTime = 30000;
  mockChar.notifications.clear(); mockChar.countdown.clear();
  configCountdownReset(millis());
  _mock_mutex_busy = true;
  configCountdownTick(millis());
  assert(countCountdownLines(mockChar.countdown) == 0);
  _mock_mutex_busy = false;
  configCountdownTick(millis());
  assert(countCountdownLines(mockChar.countdown) == 1);
}

// -----------------------------------------------------------------------------
// Test 6: Settings, Debounce & Device Name Persistence (Finding #10)
// -----------------------------------------------------------------------------
TEST(test_settings_and_nvs) {
  resetState();

  handleConfigCommand("SET_DEV_NAME Custom Dactyl", false);
  assert(deviceName == "Custom Dactyl");

  handleConfigCommand("SET_DEBOUNCE 12", false);
  assert(debounceMs == 12);

  handleConfigCommand("SET_COMBO_TIMEOUT 55", false);
  assert(comboTimeoutMs == 55);

  handleConfigCommand("SET_STANDBY 10", false);
  assert(standbyTimeoutMinutes == 10);

  handleConfigCommand("SET_SLEEP 45", false);
  assert(deepSleepTimeoutMinutes == 45);

  // Verify GET_INFO outputs updated settings in JSON
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  assert(!mockChar.notifications.empty());
  std::string info = mockChar.value;
  assert(info.find("\"name\":\"Custom Dactyl\"") != std::string::npos);
  assert(info.find("\"debounce_ms\":12") != std::string::npos);
  assert(info.find("\"combo_timeout_ms\":55") != std::string::npos);
  assert(info.find("\"standby_timeout\":10") != std::string::npos);
  assert(info.find("\"sleep_timeout\":45") != std::string::npos);
}

// -----------------------------------------------------------------------------
// Test 7: Non-blocking Serial Accumulator & Batch Transfer (Finding #2 & #13)
// -----------------------------------------------------------------------------
TEST(test_serial_accumulator_drain) {
  resetState();

  // Feed fragmented chunks into serial stream
  Serial.feed("SET_K 0 1 ");
  Serial.feed("2 45\r\nSET_K 0 ");
  Serial.feed("1 3 46\n");

  static String serialRxBuf = "";
  while (Serial.available()) {
    feedSerialChar((char)Serial.read(), serialRxBuf);
  }

  assert(KEYMAP[0][1][2] == 45);
  assert(KEYMAP[0][1][3] == 46);

  // Test batch stream of 336 commands (full 8-layer x 42 keys sync)
  std::string batch = "";
  for (int l = 0; l < 8; l++) {
    for (int r = 0; r < 6; r++) {
      for (int c = 0; c < 7; c++) {
        batch += "SET_K " + std::to_string(l) + " " + std::to_string(r) + " " + std::to_string(c) + " " + std::to_string(l * 100 + r * 10 + c) + "\n";
      }
    }
  }
  batch += "SAVE_NVS\n";
  Serial.feed(batch);

  while (Serial.available()) {
    feedSerialChar((char)Serial.read(), serialRxBuf);
  }

  // Verify all 336 keys arrived accurately
  for (int l = 0; l < 8; l++) {
    for (int r = 0; r < 6; r++) {
      for (int c = 0; c < 7; c++) {
        uint16_t expected = l * 100 + r * 10 + c;
        assert(KEYMAP[l][r][c] == expected);
      }
    }
  }
}

// -----------------------------------------------------------------------------
// Test 8: Isolated Config Mode Boot via RTC Magic Flag (BLE Bond Protection)
// -----------------------------------------------------------------------------
TEST(test_rtc_config_mode_boot_isolation) {
  resetState();
  uint32_t rtcConfigModeMagic = 0;

  // 1. Cold boot (ESP_RST_POWERON) even with garbage/magic in RTC RAM must boot into Normal Keyboard Mode
  rtcConfigModeMagic = CONFIG_MODE_MAGIC;
  esp_reset_reason_t reason = ESP_RST_POWERON;
  bool bootIntoConfig = shouldBootIntoConfigMode(reason, rtcConfigModeMagic);
  rtcConfigModeMagic = 0;
  isConfigMode = bootIntoConfig;
  assert(isConfigMode == false);
  assert(rtcConfigModeMagic == 0);

  // 2. enterConfigMode() sets rtcConfigModeMagic = CONFIG_MODE_MAGIC and triggers ESP_RST_SW
  rtcConfigModeMagic = CONFIG_MODE_MAGIC;
  reason = ESP_RST_SW;
  bootIntoConfig = shouldBootIntoConfigMode(reason, rtcConfigModeMagic);
  rtcConfigModeMagic = 0; // Cleared immediately on boot so subsequent resets return to Keyboard Mode
  isConfigMode = bootIntoConfig;
  assert(isConfigMode == true);
  assert(rtcConfigModeMagic == 0);

  // 3. Subsequent software reset (exitConfigMode or crash) boots back into Normal Keyboard Mode
  reason = ESP_RST_SW;
  bootIntoConfig = shouldBootIntoConfigMode(reason, rtcConfigModeMagic);
  isConfigMode = bootIntoConfig;
  assert(isConfigMode == false);
}

// -----------------------------------------------------------------------------
// Test 10: NVS-Schreibfehler werden als ERR gemeldet statt als OK
// -----------------------------------------------------------------------------
TEST(test_nvs_write_failure_reports_error) {
  resetState();
  Preferences::failWrites = true;

  mockChar.notifications.clear();
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "ERR NVS SAVE_NVS");

  handleConfigCommand("SET_KEY 0 0 0 42", false);
  assert(mockChar.value == "ERR NVS SET_KEY");

  handleConfigCommand("SAVE_COMBOS", false);
  assert(mockChar.value == "ERR NVS SAVE_COMBOS");

  handleConfigCommand("SET_DEV_NAME Broken", false);
  assert(mockChar.value == "ERR NVS SET_DEV_NAME");

  // ERR enthält den Layer-Index, auf den die App-Bestätigung ("SET_NAME <l>") wartet
  handleConfigCommand("SET_NAME 3 Broken", false);
  assert(mockChar.value == "ERR NVS SET_NAME 3");
  assert(layerNames[3] == "Numpad");
  assert(deviceName != "Broken"); // RAM-Zustand bleibt beim Fehler unverändert

  Preferences::failWrites = false;
  handleConfigCommand("SAVE_NVS", false);
  assert(mockChar.value == "OK SAVE_NVS");

  // Leere Combo-Liste ist kein Fehler
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("SAVE_COMBOS", false);
  assert(mockChar.value == "OK SAVE_COMBOS");
}

// -----------------------------------------------------------------------------
// Test 11: Busy-Mutex und ungültige Argumente werden gemeldet
// -----------------------------------------------------------------------------
TEST(test_busy_and_invalid_args_report_error) {
  resetState();
  _mock_mutex_busy = true;
  handleConfigCommand("SET_K 0 0 0 42", false);
  assert(KEYMAP[0][0][0] == 0);
  assert(mockChar.value == "ERR BUSY SET_K 0 0 0 42");
  _mock_mutex_busy = false;

  handleConfigCommand("SET_K 9 0 0 42", false);
  assert(mockChar.value == "ERR ARGS SET_K 9 0 0 42");
  handleConfigCommand("SET_DEBOUNCE 99", false);
  assert(mockChar.value == "ERR ARGS SET_DEBOUNCE 99");
  handleConfigCommand("ADD_COMBO 2 1 2 2 7 177", false);
  assert(mockChar.value == "ERR ARGS ADD_COMBO 2 1 2 2 7 177");
  assert(numCombos == 0);
}

// -----------------------------------------------------------------------------
// GET_CONFIG liefert Combos, Tastenpaare und Makros
// -----------------------------------------------------------------------------
TEST(test_get_config_sends_combos_pairs_macros) {
  resetState();
  loadKeymapFromNVS();
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  handleConfigCommand("CLEAR_PAIRS", false);
  handleConfigCommand("ADD_PAIR 130 46", false);
  handleConfigCommand("CLEAR_MACROS", false);
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  handleConfigCommand("ADD_MACRO_STEP 4 0 250", false);
  handleConfigCommand("ADD_MACRO", false);

  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool cc = false, combo = false, pc = false, pair = false, count = false, macro0 = false, macro1 = false;
  for (const auto& n : mockChar.notifications) {
    if (n == "COMBO_COUNT:1") cc = true;
    if (n == "COMBO_DATA:{\"o\":0,\"e\":[[2,1,2,2,0,177,255]]}") combo = true;
    if (n == "PAIR_COUNT:1") pc = true;
    if (n == "PAIR_DATA:{\"o\":0,\"e\":[[130,46]]}") pair = true;
    if (n == "MACRO_COUNT:2") count = true;
    if (n == "MACRO_DATA:{\"i\":0,\"n\":2,\"o\":0,\"s\":[[1,97,0],[4,0,250]]}") macro0 = true;
    if (n == "MACRO_DATA:{\"i\":1,\"n\":0,\"o\":0,\"s\":[]}") macro1 = true;
  }
  assert(cc && combo && pc && pair && count && macro0 && macro1);
  assert(mockChar.notifications.back() == "CONFIG_SYNC_DONE");

  // Leere Listen: nur die Zähler
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("CLEAR_PAIRS", false);
  handleConfigCommand("CLEAR_MACROS", false);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool empty = false, noData = true;
  for (const auto& n : mockChar.notifications) {
    if (n == "COMBO_COUNT:0") empty = true;
    if (n.rfind("COMBO_DATA", 0) == 0 || n.rfind("PAIR_DATA", 0) == 0 || n.rfind("MACRO_DATA", 0) == 0) noData = false;
  }
  assert(empty && noData);
}

// Größter Fall: 16 Combos, 16 Tastenpaare, 16 Makros zu 32 Schritten. Jede Zeile bleibt kurz, nichts geht verloren.
TEST(test_get_config_lines_stay_short_at_maximum) {
  resetState();
  loadKeymapFromNVS();
  handleConfigCommand("CLEAR_COMBOS", false);
  for (int i = 0; i < 16; i++) handleConfigCommand("ADD_COMBO 5 6 4 5 2 65535", false);
  handleConfigCommand("CLEAR_PAIRS", false);
  for (int i = 0; i < 16; i++) handleConfigCommand("ADD_PAIR 255 255", false);
  handleConfigCommand("CLEAR_MACROS", false);
  for (int i = 0; i < 16; i++) {
    handleConfigCommand("ADD_MACRO", false);
    for (int j = 0; j < 32; j++) handleConfigCommand("ADD_MACRO_STEP 4 0 5000", false);
  }
  for (int i = 0; i < 16; i++) userMacroRepeat[i] = true;   // "r":1 verlängert jede Zeile
  assert(numCombos == 16 && numKeyPairs == 16 && numMacros == 16);

  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  size_t longest = 0;
  int comboEntries = 0, pairEntries = 0, steps = 0;
  auto countOf = [](const std::string& n, const std::string& needle) {
    int c = 0;
    for (size_t p = n.find(needle); p != std::string::npos; p = n.find(needle, p + 1)) c++;
    return c;
  };
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("LAYER_DATA", 0) == 0 || n.rfind("HOLD_DATA", 0) == 0 || n.rfind("DTAP_DATA", 0) == 0 || n.rfind("TERM_DATA", 0) == 0) continue;
    if (n.size() > longest) longest = n.size();
    if (n.rfind("COMBO_DATA", 0) == 0) comboEntries += countOf(n, "],[") + 1;
    if (n.rfind("PAIR_DATA", 0) == 0) pairEntries += countOf(n, "],[") + 1;
    if (n.rfind("MACRO_DATA", 0) == 0) steps += countOf(n, "],[") + 1;
  }
  assert(longest > 0 && longest <= 160);
  assert(comboEntries == 16 && pairEntries == 16 && steps == 16 * 32);
}

// -----------------------------------------------------------------------------
// Test 17: Gespeicherte leere Combo-Liste überlebt den Neustart
// -----------------------------------------------------------------------------
TEST(test_empty_combo_list_persists_across_reboot) {
  resetState();
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  handleConfigCommand("SAVE_COMBOS", false);
  handleConfigCommand("CLEAR_COMBOS", false);
  handleConfigCommand("SAVE_COMBOS", false);
  assert(mockChar.value == "OK SAVE_COMBOS");
  // Neustart simulieren: einkompilierte Default-Combo ist wieder im RAM
  numCombos = 1;
  loadKeymapFromNVS();
  assert(numCombos == 0);
}

// -----------------------------------------------------------------------------
// Test 25: Reiner Firmware-Flash (gleiche Defaults) behält die Nutzer-Belegung im NVS
// -----------------------------------------------------------------------------
TEST(test_reflash_with_same_defaults_keeps_user_keymap) {
  resetState();
  KEYMAP[0][1][1] = 'u';                      // einkompilierter Default
  loadKeymapFromNVS();                        // erster Start: Defaults -> NVS
  assert(KEYMAP[0][1][1] == 'u');
  handleConfigCommand("SET_KEY 0 1 1 98 99", false); // Nutzer: Tap b / Hold c
  assert(mockChar.value.rfind("OK SET_KEY", 0) == 0);

  // Neustart nach Flash mit unveränderten Defaults (anderer Build-Zeitpunkt egal)
  KEYMAP[0][1][1] = 'u';
  HOLDMAP[0][1][1] = 0;
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'b');             // Nutzer-Belegung bleibt
  assert(HOLDMAP[0][1][1] == 'c');
}

// -----------------------------------------------------------------------------
// Test 26: Neue Default-Belegung (Flash aus der App) überschreibt das NVS bewusst
// -----------------------------------------------------------------------------
TEST(test_flash_with_new_defaults_overwrites_keymap) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);

  // "Auf Dactyl flashen": App-Belegung wird als neue Defaults mit neuer ID einkompiliert
  testDefaultsId = 0xBEEF;
  KEYMAP[0][1][1] = 'x';
  HOLDMAP[0][1][1] = KEY_LEFT_ALT;
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'x');
  assert(HOLDMAP[0][1][1] == KEY_LEFT_ALT);
  uint32_t fp = keymapDefaultsFingerprint();
  assert(Preferences::uintStore["defaults_fp"] == fp);
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);
  // NVS enthält jetzt die neue Belegung (nächster Start ohne Änderung lädt sie)
  KEYMAP[0][1][1] = 'x';
  HOLDMAP[0][1][1] = KEY_LEFT_ALT;
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'x' && HOLDMAP[0][1][1] == KEY_LEFT_ALT);
}

// -----------------------------------------------------------------------------
// Test 26a: Flash aus dem Repository (ID 0) ersetzt nie eine App-Belegung, auch nicht bei anderen Defaults
// -----------------------------------------------------------------------------
TEST(test_repository_flash_id_zero_keeps_app_layout) {
  resetState();
  testDefaultsId = 0xBEEF;                    // Zustand nach "Auf Dactyl flashen"
  KEYMAP[0][1][1] = 'x';
  HOLDMAP[0][1][1] = KEY_LEFT_ALT;
  loadKeymapFromNVS();
  handleConfigCommand("ADD_PAIR 129 46", false);
  handleConfigCommand("SAVE_PAIRS", false);
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);

  // Flash aus dem Repository: ID 0 und andere Defaults
  testDefaultsId = 0;
  KEYMAP[0][1][1] = 'r';
  HOLDMAP[0][1][1] = 0;
  numKeyPairs = 0;
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'x');
  assert(HOLDMAP[0][1][1] == KEY_LEFT_ALT);
  assert(preferences.isKey("num_pairs"));
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);
  assert(numKeyPairs == 1);
}

// -----------------------------------------------------------------------------
// Test 26a2: Neue Nicht-Null-ID wirkt einmal; ein BLE-Edit bleibt beim zweiten Start mit gleicher ID
// -----------------------------------------------------------------------------
TEST(test_new_nonzero_id_applies_once) {
  resetState();
  testDefaultsId = 0xBEEF;
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'x');
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);   // Edit nach dem Flash
  KEYMAP[0][1][1] = 'x';                              // Neustart, gleiche ID
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'b');
  testDefaultsId = 0xCAFE;                            // nächster App-Flash
  KEYMAP[0][1][1] = 'y';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'y');
  assert(Preferences::uintStore["applied_id"] == 0xCAFE);
}

// -----------------------------------------------------------------------------
// Test 26a2b: Prüfsumme "keymap_crc" erkennt beschädigte Keymap-Blobs und fällt auf die Defaults zurück
// -----------------------------------------------------------------------------
TEST(test_nvs_checksum_corrupt_keymap_falls_back_to_defaults) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  assert(preferences.isKey("keymap_crc"));
  // Gültige Prüfsumme: die Nutzer-Belegung bleibt über den Neustart erhalten
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'b');

  // Unterbrochene Schreibung: ein Byte im Blob kippt, die Länge bleibt gleich
  Preferences::bytesStore["keymap"][10] ^= 0xFF;
  Serial.clear();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'u');             // Firmware-Defaults
  bool logged = false;
  for (const auto& l : Serial.outputLines)
    if (l.find("Checksumme ung") != std::string::npos) logged = true;
  assert(logged);
  // Defaults und Prüfsumme sind neu geschrieben: der nächste Start lädt ohne Warnung
  Serial.clear();
  loadKeymapFromNVS();
  for (const auto& l : Serial.outputLines) assert(l.find("Checksumme ung") == std::string::npos);
  assert(!storedLayoutChecksumInvalid());
}

TEST(test_nvs_checksum_corrupt_holdmap_and_missing_blob_fall_back) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::bytesStore["holdmap"][3] ^= 0x01;
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'u');
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::bytesStore.erase("dtapmap");   // fehlender Blob bei vorhandener Prüfsumme
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'u');
  assert(preferences.isKey("dtapmap"));
}

TEST(test_nvs_checksum_failed_blob_write_drops_crc_and_keeps_layout) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);   // gültige Summe, Belegung 'b'
  KEYMAP[0][1][1] = 'z';
  Preferences::failBytesKey = "holdmap";
  assert(!saveKeymapToNVS());
  Preferences::failBytesKey.clear();
  assert(!preferences.isKey("keymap_crc"));           // keine Summe der neuen RAM-Daten über alten Blobs
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'z');                     // Belegung bleibt, kein Zurücksetzen
  assert(preferences.isKey("keymap_crc"));
}

TEST(test_nvs_checksum_corrupt_blob_with_nonzero_id_and_id_zero) {
  resetState();
  testDefaultsId = 0xBEEF;
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::bytesStore["keymap"][7] ^= 0x40;
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();                                // gleiche ID, beschädigter Blob: Defaults
  assert(KEYMAP[0][1][1] == 'x');
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);
  assert(!storedLayoutChecksumInvalid());
  // ID 0 behält sonst die Belegung, die Summe hat aber Vorrang
  testDefaultsId = 0;
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::bytesStore["keymap"][7] ^= 0x40;
  KEYMAP[0][1][1] = 'r';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'r');
  assert(!Preferences::uintStore.count("applied_id"));
}

TEST(test_nvs_checksum_failed_crc_remove_reports_error) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::failBytesKey = "holdmap";
  Preferences::failRemoveKey = "keymap_crc";
  assert(!saveKeymapToNVS());                         // alte Summe bleibt: Fehler wird gemeldet
  Preferences::failBytesKey.clear();
  Preferences::failRemoveKey.clear();
}

TEST(test_nvs_checksum_wrong_length_keymap_uses_defaults) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::bytesStore["keymap"].pop_back();       // falsche Länge bei vorhandener Summe
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'u');
  assert(preferences.getBytesLength("keymap") == sizeof(KEYMAP));
  assert(!storedLayoutChecksumInvalid());
}

TEST(test_nvs_without_checksum_keeps_keymap_and_adds_crc) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  Preferences::uintStore.erase("keymap_crc"); // Firmware davor
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'b');
  assert(preferences.isKey("keymap_crc"));
}

// -----------------------------------------------------------------------------
// Test 26a3: Gerät aus der Firmware vor "applied_id" (defaults_fp ohne applied_id)
// -----------------------------------------------------------------------------
TEST(test_legacy_device_without_applied_id) {
  // ID 0: Keymap bleibt, auch bei anderen Defaults; applied_id wird nicht angelegt
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  preferences.begin("dactyl", false);
  preferences.remove("applied_id");
  preferences.end();
  KEYMAP[0][1][1] = 'r';                       // andere Repository-Defaults
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'b');
  assert(!preferences.isKey("applied_id"));

  // Gleiche Nicht-Null-ID wie der gespeicherte Fingerprint: Keymap bleibt, applied_id wird nachgetragen
  resetState();
  testDefaultsId = 0xBEEF;
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  preferences.begin("dactyl", false);
  preferences.remove("applied_id");
  preferences.end();
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'b');
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);

  // Andere Nicht-Null-ID: neue Defaults gelten einmal
  preferences.begin("dactyl", false);
  preferences.remove("applied_id");
  preferences.end();
  testDefaultsId = 0xCAFE;
  KEYMAP[0][1][1] = 'y';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'y');
  assert(Preferences::uintStore["applied_id"] == 0xCAFE);
}

// -----------------------------------------------------------------------------
// Test 26a4: RESET_CONFIG entfernt applied_id; ein fehlgeschlagenes Schreiben wird beim nächsten Start wiederholt
// -----------------------------------------------------------------------------
TEST(test_reset_config_clears_applied_id_and_failed_write_retries) {
  resetState();
  testDefaultsId = 0xBEEF;
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);
  handleConfigCommand("RESET_CONFIG", false);
  assert(!preferences.isKey("applied_id"));
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();                         // erster Start nach RESET: Defaults, ID wird gespeichert
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);

  // Neue ID, Schreiben schlägt fehl: applied_id bleibt alt, Wiederholung beim nächsten Start
  testDefaultsId = 0xCAFE;
  KEYMAP[0][1][1] = 'y';
  Preferences::failWrites = true;
  loadKeymapFromNVS();
  Preferences::failWrites = false;
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);
  KEYMAP[0][1][1] = 'y';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'y');
  assert(Preferences::uintStore["applied_id"] == 0xCAFE);
}

// Test 26a5: Schlägt nur das Schreiben von applied_id fehl, bleibt defaults_fp alt und der nächste Start wiederholt
TEST(test_failed_applied_id_write_is_retried) {
  resetState();
  testDefaultsId = 0xBEEF;
  KEYMAP[0][1][1] = 'x';
  loadKeymapFromNVS();
  uint32_t oldFp = Preferences::uintStore["defaults_fp"];
  testDefaultsId = 0xCAFE;
  KEYMAP[0][1][1] = 'y';
  Preferences::failUIntKey = "applied_id";
  loadKeymapFromNVS();
  Preferences::failUIntKey.clear();
  assert(Preferences::uintStore["defaults_fp"] == oldFp);
  assert(Preferences::uintStore["applied_id"] == 0xBEEF);
  KEYMAP[0][1][1] = 'y';
  loadKeymapFromNVS();
  assert(Preferences::uintStore["applied_id"] == 0xCAFE);
  assert(Preferences::uintStore["defaults_fp"] == keymapDefaultsFingerprint());
}

// -----------------------------------------------------------------------------
// Test 26b: Flash aus der App mit UNVERÄNDERTER Belegung überschreibt Geräte-Änderungen trotzdem
// -----------------------------------------------------------------------------
TEST(test_app_flash_with_same_layout_overwrites_device_edits) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false); // Änderung direkt auf dem Gerät
  // Flash aus der App: gleiche Belegung, aber neue Kennung
  testDefaultsId = 0x1234;
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'u');
}

// -----------------------------------------------------------------------------
// Test 26c: Fehlgeschlagenes Schreiben der Defaults speichert keinen Fingerprint (Retry beim nächsten Start)
// -----------------------------------------------------------------------------
TEST(test_failed_defaults_write_is_retried) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  Preferences::failWrites = true;
  loadKeymapFromNVS();
  assert(!preferences.isKey("defaults_fp"));
  Preferences::failWrites = false;
  loadKeymapFromNVS();
  assert(preferences.isKey("defaults_fp"));
  assert(preferences.getBytesLength("keymap") == sizeof(KEYMAP));
}

// -----------------------------------------------------------------------------
// Test 26e: Keymap geschrieben, Holdmap fehlgeschlagen: kein Fingerprint, Holdmap beim nächsten Start ergänzt
// -----------------------------------------------------------------------------
TEST(test_partial_defaults_write_retries_holdmap) {
  resetState();
  HOLDMAP[0][1][1] = KEY_LEFT_ALT;
  Preferences::failBytesKey = "holdmap";
  loadKeymapFromNVS();
  assert(preferences.getBytesLength("keymap") == sizeof(KEYMAP));
  assert(!preferences.isKey("holdmap"));
  assert(!preferences.isKey("defaults_fp"));

  Preferences::failBytesKey.clear();
  HOLDMAP[0][1][1] = KEY_LEFT_ALT;            // Neustart: einkompilierte Defaults im RAM
  loadKeymapFromNVS();
  assert(preferences.getBytesLength("holdmap") == sizeof(HOLDMAP));
  assert(Preferences::uintStore["defaults_fp"] == keymapDefaultsFingerprint());
  assert(HOLDMAP[0][1][1] == KEY_LEFT_ALT);
}

// -----------------------------------------------------------------------------
// Test 26f: Erhaltene Keymap ohne Holdmap, Ergänzen schlägt fehl: kein Fingerprint, Keymap bleibt, Retry
// -----------------------------------------------------------------------------
TEST(test_failed_holdmap_fill_keeps_keymap_and_retries) {
  resetState();
  uint16_t userMap[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
  userMap[0][2][2] = 'q';
  preferences.putBytes("keymap", userMap, sizeof(userMap)); // älteres Schema: keine Holdmap, kein Fingerprint
  HOLDMAP[0][2][2] = KEY_LEFT_ALT;
  Preferences::failBytesKey = "holdmap";
  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'q');
  assert(!preferences.isKey("holdmap"));
  assert(!preferences.isKey("defaults_fp"));

  Preferences::failBytesKey.clear();
  KEYMAP[0][2][2] = 'k';                      // Neustart: einkompilierte Defaults im RAM
  uint32_t fp = keymapDefaultsFingerprint();  // vor dem Laden: Fingerprint der einkompilierten Defaults
  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'q');
  assert(preferences.getBytesLength("holdmap") == sizeof(HOLDMAP));
  assert(Preferences::uintStore["defaults_fp"] == fp);
}

// -----------------------------------------------------------------------------
// Test 26d: RESET_CONFIG + Neustart stellt die einkompilierten Defaults wieder her
// -----------------------------------------------------------------------------
TEST(test_reset_config_restores_defaults_after_reboot) {
  resetState();
  KEYMAP[0][1][1] = 'u';
  loadKeymapFromNVS();
  handleConfigCommand("SET_KEY 0 1 1 98 0", false);
  handleConfigCommand("RESET_CONFIG", false);
  assert(mockChar.value == "OK RESET_CONFIG");
  KEYMAP[0][1][1] = 'u';                      // Neustart: einkompilierte Defaults im RAM
  loadKeymapFromNVS();
  assert(KEYMAP[0][1][1] == 'u');
  assert(preferences.isKey("keymap") && preferences.isKey("defaults_fp"));
}

// -----------------------------------------------------------------------------
// Test 27: Migration vom alten fw_build-Schema behält die Nutzer-Belegung
// -----------------------------------------------------------------------------
TEST(test_migration_from_fw_build_keeps_user_keymap) {
  resetState();
  // Zustand einer älteren Firmware: keymap + fw_build, kein defaults_fp
  uint16_t userMap[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
  userMap[0][2][2] = 'q';
  preferences.putBytes("keymap", userMap, sizeof(userMap));
  preferences.putString("fw_build", "Oct 21 2026 10:00:00");

  KEYMAP[0][2][2] = 'k';                      // neue Firmware mit anderem Default
  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'q');             // Nutzer-Belegung bleibt
  assert(preferences.isKey("defaults_fp"));
  assert(!preferences.isKey("fw_build"));
}

// -----------------------------------------------------------------------------
// Test 27b: Migration vom fw_build-Schema mit einem Flash aus der App übernimmt die App-Belegung
// -----------------------------------------------------------------------------
TEST(test_migration_with_app_flash_uses_new_defaults) {
  resetState();
  uint16_t userMap[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
  userMap[0][2][2] = 'q';
  preferences.putBytes("keymap", userMap, sizeof(userMap));
  preferences.putString("fw_build", "Oct 21 2026 10:00:00");

  testDefaultsId = 0xBEEF;                    // "Auf Dactyl flashen" aus der App
  KEYMAP[0][2][2] = 'k';
  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'k');
  assert(!preferences.isKey("fw_build"));
}

// -----------------------------------------------------------------------------
// Test 28c3: Migration von altem 2-Byte-Format in NVS
// -----------------------------------------------------------------------------
TEST(test_key_pair_nvs_legacy_migration) {
  resetState();
  uint8_t legacy[2][2] = { { 129, 46 }, { 131, 52 } };
  preferences.putUChar("num_pairs", 2);
  preferences.putBytes("pairs_data", legacy, sizeof(legacy));

  // Altes NVS-Format: 8 Bytes je Combo (r1, c1, r2, c2, behavior, Padding, action als 16 Bit little endian)
  const uint8_t testCombo[8] = { 2, 1, 2, 2, 0, 0, 'x', 0 };
  preferences.putUChar("num_combos", 1);
  preferences.putBytes("combos_data", testCombo, sizeof(testCombo));

  numKeyPairs = 0;
  numCombos = 0;
  userKeyPairs[0] = { 0, 0 };
  userKeyPairs[1] = { 0, 0 };
  loadKeymapFromNVS();
  assert(numKeyPairs == 2);
  assert(userKeyPairs[0].first == 129 && userKeyPairs[0].second == 46);
  assert(userKeyPairs[1].first == 131 && userKeyPairs[1].second == 52);
  assert(preferences.getBytesLength("pairs_data") == 2 * sizeof(KeyPair));
  assert(numCombos == 1 && userCombos[0].action == 'x');
}

TEST(test_get_config_sends_key_overrides) {
  resetState();
  loadKeymapFromNVS();
  handleConfigCommand("CLEAR_OVERRIDES", false);
  handleConfigCommand("ADD_OVERRIDE 2 178 212", false);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  bool count = false, data = false;
  for (const auto& n : mockChar.notifications) {
    if (n == "OVERRIDE_COUNT:1") count = true;
    if (n == "OVERRIDE_DATA:{\"o\":0,\"e\":[[2,178,212,255]]}") data = true;
  }
  assert(count && data);

  // Größter Fall: jede Zeile bleibt kurz, nichts geht verloren
  handleConfigCommand("CLEAR_OVERRIDES", false);
  for (int i = 0; i < MAX_KEY_OVERRIDES; i++) handleConfigCommand("ADD_OVERRIDE 15 255 255", false);
  mockChar.notifications.clear();
  handleConfigCommand("GET_CONFIG", false);
  size_t longest = 0;
  int entries = 0;
  for (const auto& n : mockChar.notifications) {
    if (n.rfind("OVERRIDE_DATA", 0) != 0) continue;
    if (n.size() > longest) longest = n.size();
    for (size_t p = n.find("],["); p != std::string::npos; p = n.find("],[", p + 1)) entries++;
    entries++;
  }
  assert(longest > 0 && longest <= 160);
  assert(entries == MAX_KEY_OVERRIDES);
}

// -----------------------------------------------------------------------------
// Test 50: Update von Firmware ohne Doppel-Tipp behält die Belegung und ergänzt die dtapmap
// -----------------------------------------------------------------------------
TEST(test_update_without_dtapmap_keeps_keymap) {
  resetState();
  // Zustand der Vorgänger-Firmware: keymap + holdmap + defaults_fp über KEYMAP, HOLDMAP und ID
  uint16_t userMap[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
  userMap[0][2][2] = 'q';
  preferences.putBytes("keymap", userMap, sizeof(userMap));
  preferences.putBytes("holdmap", HOLDMAP, sizeof(HOLDMAP));
  uint32_t h = 2166136261u;
  const uint32_t id = 0;
  const uint8_t* parts[3] = { (const uint8_t*)KEYMAP, (const uint8_t*)HOLDMAP, (const uint8_t*)&id };
  const size_t sizes[3] = { sizeof(KEYMAP), sizeof(HOLDMAP), sizeof(id) };
  for (int p = 0; p < 3; p++)
    for (size_t i = 0; i < sizes[p]; i++) { h ^= parts[p][i]; h *= 16777619u; }
  preferences.putUInt("defaults_fp", h);

  loadKeymapFromNVS();
  assert(KEYMAP[0][2][2] == 'q');                      // Belegung des Nutzers bleibt erhalten
  assert(preferences.getBytesLength("dtapmap") == sizeof(DTAPMAP));
  assert(Preferences::uintStore["defaults_fp"] == h);

  // Eine belegte DTAPMAP verändert den Fingerprint: neue App-Defaults werden übernommen
  DTAPMAP[0][2][2] = KEY_ESC;
  assert(keymapDefaultsFingerprint() != h);
}

// SET_RETRO_TAP: Argumente, NVS-Roundtrip und rt in DEVICE_INFO
TEST(test_set_retro_tap_args_nvs_and_device_info) {
  resetState();
  handleConfigCommand("SET_RETRO_TAP 2", false);
  assert(mockChar.value == "ERR ARGS SET_RETRO_TAP 2");
  handleConfigCommand("SET_RETRO_TAP -1", false);
  assert(mockChar.value == "ERR ARGS SET_RETRO_TAP -1");
  handleConfigCommand("SET_RETRO_TAP abc", false);
  assert(mockChar.value == "ERR ARGS SET_RETRO_TAP abc");
  assert(retroTap == 0);
  handleConfigCommand("SET_RETRO_TAP 1", false);
  assert(mockChar.value == "OK SET_RETRO_TAP 1");
  assert(retroTap == 1);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"rt\":1,") != std::string::npos);
  // NVS-Roundtrip: Neustart liest den gespeicherten Wert
  retroTap = 0;
  loadKeymapFromNVS();
  assert(retroTap == 1);
  handleConfigCommand("SET_RETRO_TAP 0", false);
  assert(mockChar.value == "OK SET_RETRO_TAP 0");
  retroTap = 1;
  loadKeymapFromNVS();
  assert(retroTap == 0);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"rt\":0,") != std::string::npos);
  // Ungültiger NVS-Wert wird ignoriert
  preferences.begin("dactyl", false);
  preferences.putUChar("retro_tap", 7);
  preferences.end();
  retroTap = 0;
  loadKeymapFromNVS();
  assert(retroTap == 0);
}

TEST(test_one_shot_timeout_nvs_rejects_invalid_values) {
  resetState();
  oneShotTimeoutMs = 1500;
  const uint32_t bad[] = { 1, 499, 10001, 65535 };
  for (uint32_t v : bad) {
    Preferences::uintStore["osm_to"] = v;
    loadKeymapFromNVS();
    assert(oneShotTimeoutMs == 1500);           // ungültiger Wert ändert nichts
  }
  Preferences::uintStore["osm_to"] = 0;
  loadKeymapFromNVS();
  assert(oneShotTimeoutMs == 0);
}

// SET_DEBOUNCE_MODE: Argumente, NVS-Roundtrip und dm in DEVICE_INFO
TEST(test_set_debounce_mode_args_nvs_and_device_info) {
  resetState();
  handleConfigCommand("SET_DEBOUNCE_MODE 2", false);
  assert(mockChar.value == "ERR ARGS SET_DEBOUNCE_MODE 2");
  handleConfigCommand("SET_DEBOUNCE_MODE -1", false);
  assert(mockChar.value == "ERR ARGS SET_DEBOUNCE_MODE -1");
  handleConfigCommand("SET_DEBOUNCE_MODE abc", false);
  assert(mockChar.value == "ERR ARGS SET_DEBOUNCE_MODE abc");
  assert(debounceMode == 0);
  handleConfigCommand("SET_DEBOUNCE_MODE 1", false);
  assert(mockChar.value == "OK SET_DEBOUNCE_MODE 1");
  assert(debounceMode == 1);
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  bool seenDm1 = false;
  for (const std::string &n : mockChar.notifications) if (n.rfind("AUTO_MOUSE:", 0) == 0 && n.find("\"dm\":1,\"mms\"") != std::string::npos) seenDm1 = true;
  assert(seenDm1);                                         // dm lives in the AUTO_MOUSE line: DEVICE_INFO has no reserve
  debounceMode = 0;
  loadKeymapFromNVS();
  assert(debounceMode == 1);                               // NVS roundtrip
  handleConfigCommand("SET_DEBOUNCE_MODE 0", false);
  assert(mockChar.value == "OK SET_DEBOUNCE_MODE 0");
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  bool seenDm0 = false;
  for (const std::string &n : mockChar.notifications) if (n.rfind("AUTO_MOUSE:", 0) == 0 && n.find("\"dm\":0,\"mms\":16,\"mac\":80}") != std::string::npos) seenDm0 = true;
  assert(seenDm0);
  preferences.putUChar("debounce_mode", 7);                // invalid NVS value is ignored
  debounceMode = 0;
  loadKeymapFromNVS();
  assert(debounceMode == 0);
}

TEST(test_fw_version_increased_for_report_map_change) {
  assert(DACTYL_FW_VERSION >= 28);
}

// Boot layer: bootLayer rastet die Ebene beim Start ein; TG_0 löst sie
TEST(test_boot_layer_applies_at_boot_and_tg0_clears_it) {
  resetState();
  applyBootLayer();
  assert(getActiveLayer() == 0);                   // bootLayer 0: keine Wirkung
  bootLayer = 3;
  applyBootLayer();
  assert(getActiveLayer() == 3 && toggleLayers[3] && (layerLockedMask & (1u << 3)));
  layerTimeoutMs = 1000;                           // der Rückfall lässt die Start-Ebene stehen
  setMillis(0); layerTimeoutExpire(0);
  setMillis(5000); layerTimeoutExpire(5000);
  assert(getActiveLayer() == 3);
  KEYMAP[3][2][2] = ACT_TG_BASE;
  setMillis(100); pressKey(2, 2, true); pressKey(2, 2, false);
  assert(getActiveLayer() == 0 && !toggleLayers[3]);
}

TEST(test_set_boot_layer_args_nvs_and_device_info) {
  resetState();
  for (const char* bad : {"SET_BOOT_LAYER 8", "SET_BOOT_LAYER -1", "SET_BOOT_LAYER abc", "SET_BOOT_LAYER 12"}) {
    handleConfigCommand(bad, false);
    assert(mockChar.value == std::string("ERR ARGS ") + bad);
  }
  assert(bootLayer == 0);
  handleConfigCommand("SET_BOOT_LAYER 3", false);
  assert(mockChar.value == "OK SET_BOOT_LAYER 3" && bootLayer == 3);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"bl\":3,") != std::string::npos && mockChar.value.size() < 512);
  bootLayer = 0;
  loadKeymapFromNVS();
  assert(bootLayer == 3);
  preferences.begin("dactyl", false);
  preferences.putUChar("boot_layer", 9);
  preferences.end();
  bootLayer = 0;
  loadKeymapFromNVS();
  assert(bootLayer == 0);
}

TEST(test_set_num_word_layer_args_nvs_and_device_info) {
  resetState();
  for (const char* bad : {"SET_NUM_WORD_LAYER 8", "SET_NUM_WORD_LAYER -1", "SET_NUM_WORD_LAYER abc", "SET_NUM_WORD_LAYER 12"}) {
    handleConfigCommand(bad, false);
    assert(mockChar.value == std::string("ERR ARGS ") + bad);
  }
  assert(numWordLayer == 1);
  handleConfigCommand("SET_NUM_WORD_LAYER 3", false);
  assert(mockChar.value == "OK SET_NUM_WORD_LAYER 3" && numWordLayer == 3);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"nwl\":3,") != std::string::npos && mockChar.value.size() < 512);
  numWordLayer = 1;
  loadKeymapFromNVS();
  assert(numWordLayer == 3);
  preferences.begin("dactyl", false);
  preferences.putUChar("nw_layer", 9);
  preferences.end();
  numWordLayer = 1;
  loadKeymapFromNVS();
  assert(numWordLayer == 1);
}

TEST(test_get_info_reports_git_hash_in_own_line) {
  resetState();
  // Ohne DactylGitHash.h gilt "unknown"; mit der Datei ein Kurzhash
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  std::string expected = std::string("GIT_INFO:{\"githash\":\"") + DACTYL_GIT_HASH + "\"}";
  size_t gitAt = mockChar.notifications.size(), infoAt = gitAt;
  for (size_t i = 0; i < mockChar.notifications.size(); i++) {
    if (mockChar.notifications[i] == expected) gitAt = i;
    if (mockChar.notifications[i].rfind("DEVICE_INFO:", 0) == 0) infoAt = i;
  }
  assert(gitAt < mockChar.notifications.size());
  assert(gitAt < infoAt);                      // eigene Zeile vor DEVICE_INFO
  assert(mockChar.value.size() < 512);         // DEVICE_INFO bleibt unter dem BLE-Limit
  assert(mockChar.value.find("githash") == std::string::npos);
}

TEST(test_set_auto_mouse_commands_args_nvs_and_info) {
  resetState();
  handleConfigCommand("SET_AUTO_MOUSE_LAYER 0", false);   // Ebene 0 wird gespeichert, wirkt aber nicht
  assert(mockChar.value == "OK SET_AUTO_MOUSE_LAYER 0" && autoMouseLayer == 0);
  autoMouseNote(1000);
  assert(!autoMouseOn);
  autoMouseLayer = AUTO_MOUSE_LAYER_OFF;
  for (const char* bad : {"SET_AUTO_MOUSE_LAYER 05", "SET_AUTO_MOUSE_LAYER 8", "SET_AUTO_MOUSE_LAYER -1", "SET_AUTO_MOUSE_LAYER abc", "SET_AUTO_MOUSE_LAYER 254", "SET_AUTO_MOUSE_LAYER 12",
                          "SET_MOUSE_TIMEOUT 99", "SET_MOUSE_TIMEOUT 2001", "SET_MOUSE_TIMEOUT abc", "SET_MOUSE_TIMEOUT -5", "SET_MOUSE_TIMEOUT 12345"}) {
    handleConfigCommand(bad, false);
    assert(mockChar.value == std::string("ERR ARGS ") + bad);
  }
  assert(autoMouseLayer == AUTO_MOUSE_LAYER_OFF && mouseTimeoutMs == MOUSE_TIMEOUT_DEFAULT_MS);
  handleConfigCommand("SET_AUTO_MOUSE_LAYER 5", false);
  assert(mockChar.value == "OK SET_AUTO_MOUSE_LAYER 5" && autoMouseLayer == 5);
  handleConfigCommand("SET_MOUSE_TIMEOUT 750", false);
  assert(mockChar.value == "OK SET_MOUSE_TIMEOUT 750" && mouseTimeoutMs == 750);
  handleConfigCommand("SET_MOUSE_TIMEOUT 100", false);
  handleConfigCommand("SET_MOUSE_TIMEOUT 2000", false);
  assert(mouseTimeoutMs == 2000);
  handleConfigCommand("SET_MOUSE_TIMEOUT 750", false);
  // GET_INFO: eigene Zeile vor DEVICE_INFO, die DEVICE_INFO-Zeile bleibt unter dem BLE-Limit
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.size() < 512);
  bool seen = false;
  for (const std::string &n : mockChar.notifications) if (n == "AUTO_MOUSE:{\"aml\":5,\"amt\":750,\"llt\":0,\"dm\":0,\"mms\":16,\"mac\":80}") seen = true;
  assert(seen);
  // NVS-Schlüssel am_layer / am_to
  autoMouseLayer = AUTO_MOUSE_LAYER_OFF;
  mouseTimeoutMs = MOUSE_TIMEOUT_DEFAULT_MS;
  loadKeymapFromNVS();
  assert(autoMouseLayer == 5 && mouseTimeoutMs == 750);
  handleConfigCommand("SET_AUTO_MOUSE_LAYER 255", false);
  assert(mockChar.value == "OK SET_AUTO_MOUSE_LAYER 255" && autoMouseLayer == AUTO_MOUSE_LAYER_OFF);
  // ungültige NVS-Werte ändern nichts
  preferences.begin("dactyl", false);
  preferences.putUChar("am_layer", 9);
  preferences.putUShort("am_to", 50);
  preferences.end();
  autoMouseLayer = 2;
  mouseTimeoutMs = 400;
  loadKeymapFromNVS();
  assert(autoMouseLayer == 2 && mouseTimeoutMs == 400);
}

TEST(test_set_mouse_speed_commands_args_nvs_and_info) {
  resetState();
  for (const char* bad : {"SET_MOUSE_MAX_STEP 3", "SET_MOUSE_MAX_STEP 65", "SET_MOUSE_MAX_STEP abc", "SET_MOUSE_MAX_STEP -5", "SET_MOUSE_MAX_STEP 123",
                          "SET_MOUSE_ACCEL 19", "SET_MOUSE_ACCEL 301", "SET_MOUSE_ACCEL abc", "SET_MOUSE_ACCEL -5", "SET_MOUSE_ACCEL 1000"}) {
    handleConfigCommand(bad, false);
    assert(mockChar.value == std::string("ERR ARGS ") + bad);
  }
  assert(mouseMaxStep == MOUSE_MAX_STEP_DEFAULT && mouseAccelMs == MOUSE_ACCEL_DEFAULT_MS);
  handleConfigCommand("SET_MOUSE_MAX_STEP 4", false);
  assert(mockChar.value == "OK SET_MOUSE_MAX_STEP 4" && mouseMaxStep == 4);
  handleConfigCommand("SET_MOUSE_MAX_STEP 64", false);
  assert(mockChar.value == "OK SET_MOUSE_MAX_STEP 64" && mouseMaxStep == 64);
  handleConfigCommand("SET_MOUSE_MAX_STEP 32", false);
  handleConfigCommand("SET_MOUSE_ACCEL 20", false);
  assert(mockChar.value == "OK SET_MOUSE_ACCEL 20" && mouseAccelMs == 20);
  handleConfigCommand("SET_MOUSE_ACCEL 300", false);
  assert(mockChar.value == "OK SET_MOUSE_ACCEL 300" && mouseAccelMs == 300);
  handleConfigCommand("SET_MOUSE_ACCEL 120", false);
  assert(mockChar.value == "OK SET_MOUSE_ACCEL 120" && mouseAccelMs == 120);
  // GET_INFO: Felder mms und mac in der AUTO_MOUSE-Zeile; DEVICE_INFO bleibt unter dem BLE-Limit
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.size() < 512);
  bool seen = false;
  for (const std::string &n : mockChar.notifications) {
    if (n.rfind("AUTO_MOUSE:", 0) == 0) { assert(n.size() < 112); seen = n.find("\"mms\":32,\"mac\":120}") != std::string::npos; }
  }
  assert(seen);
  // NVS-Schlüssel mouse_max / mouse_acc überleben einen Neustart
  mouseMaxStep = MOUSE_MAX_STEP_DEFAULT;
  mouseAccelMs = MOUSE_ACCEL_DEFAULT_MS;
  loadKeymapFromNVS();
  assert(mouseMaxStep == 32 && mouseAccelMs == 120);
  // ungültige NVS-Werte ändern nichts
  preferences.begin("dactyl", false);
  preferences.putUChar("mouse_max", 3);
  preferences.putUShort("mouse_acc", 19);
  preferences.end();
  loadKeymapFromNVS();
  assert(mouseMaxStep == 32 && mouseAccelMs == 120);
  preferences.begin("dactyl", false);
  preferences.putUChar("mouse_max", 65);
  preferences.putUShort("mouse_acc", 301);
  preferences.end();
  loadKeymapFromNVS();
  assert(mouseMaxStep == 32 && mouseAccelMs == 120);
}

TEST(test_fuzz_config_commands_random_lines_in_config_mode) {
  resetState();
  CfgFuzzRng rng{0xC0FF16ULL};
  uint32_t dispatched = 0;
  for (int i = 0; i < 20000; i++) {
    if (i % 500 == 0) { resetState(); otaInProgress = false; }  // ein angenommenes OTA_BEGIN darf spätere Zeilen nicht sperren
    isConfigMode = true;
    std::string line;
    uint32_t kind = rng.below(10);
    if (kind == 0) {  // reiner Zufall, auch leer und sehr lang
      uint32_t n = rng.below(4) == 0 ? rng.below(700) : rng.below(40);
      for (uint32_t k = 0; k < n; k++) line += (char)(rng.below(255) + 1);
    } else {          // gültiger Befehlsname, zufällige Argumente
      const ConfigCommandEntry &e = CONFIG_COMMANDS[rng.below((uint32_t)CONFIG_COMMAND_COUNT)];
      line = e.name;
      if (kind >= 8 && !line.empty()) line.pop_back();  // Name um ein Zeichen kürzen (prüft auch den Präfix-Vergleich)
      uint32_t args = rng.below(9);
      for (uint32_t a = 0; a < args; a++) {
        if (!line.empty() && line.back() != ' ') line += ' ';
        line += cfgFuzzToken(rng);
      }
    }
    bool fromBle = rng.below(2) != 0;
    mockChar.notifications.clear();
    Serial.clear();
    uint32_t before = configCommandDispatchCount;
    handleConfigCommand(String(line), fromBle);
    dispatched += configCommandDispatchCount - before;
    // Invarianten: kein Zähler läuft über seine Tabelle hinaus, die Antworten bleiben begrenzt
    assert(numCombos <= MAX_COMBOS);
    assert(numKeyPairs <= MAX_KEY_PAIRS);
    assert(numMacros <= MAX_MACROS);
    assert(numAltRepeats <= MAX_ALT_REPEATS);
    assert(numLeaderSeqs <= MAX_LEADER_SEQS);
    assert(numKeyOverrides <= MAX_KEY_OVERRIDES);
    assert(numTriLayers <= 3);
    for (int m = 0; m < MAX_MACROS; m++) assert(macroLengths[m] <= MAX_MACRO_STEPS);
    assert(mockChar.notifications.size() < 5000);
  }
  assert(dispatched > 5000);  // der Lauf erreicht wirklich die Handler
  isConfigMode = false;
  resetState();
}

// Gemeinsame Fälle tests/settings_ranges.json: Minimum und Maximum jedes SET_*-Befehls gelten, ein Wert außerhalb nicht.
TEST(test_settings_ranges_match_shared_case_file) {
  auto run = [](const char *command, long value) {
    resetState();
    mockChar.notifications.clear();
    mockChar.value.clear();
    std::string text = std::string(command) + " " + std::to_string(value);
    handleConfigCommand(String(text.c_str()), false);
    return mockChar.value;
  };
  for (const SettingsRangeCase &c : SETTINGS_RANGE_CASES) {
    std::string ok = std::string("OK ") + c.command + " ";
    std::string err = std::string("ERR ARGS ") + c.command + " ";
    std::string at = std::string(c.field) + " " + c.command;
    // OK-Antwort mit dem übernommenen Wert, kein geklemmter oder anderer Wert
    assert(run(c.command, c.minValue) == ok + std::to_string(c.minValue) && at.c_str());
    assert(run(c.command, c.maxValue) == ok + std::to_string(c.maxValue) && at.c_str());
    assert(run(c.command, c.maxValue + 1).rfind(err, 0) == 0 && at.c_str());
    assert(run(c.command, c.minValue - 1).rfind(err, 0) == 0 && at.c_str());
    // Werte innerhalb von min..max, die die Firmware ablehnt (die App klemmt sie)
    for (long v : c.rejected) {
      if (v >= 0) assert(run(c.command, v).rfind(err, 0) == 0 && at.c_str());
    }
  }
  // Jeder Name in commandsWithoutRange ist ein Befehl der Tabelle und hat keinen Bereich in der Datei
  for (const char *n : COMMANDS_WITHOUT_RANGE) {
    bool inTable = false;
    for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
      std::string name = CONFIG_COMMANDS[i].name;
      while (!name.empty() && name.back() == ' ') name.pop_back();
      inTable = inTable || name == n;
    }
    assert(inTable && n);
    for (const SettingsRangeCase &c : SETTINGS_RANGE_CASES) assert(std::string(c.command) != n);
  }
  // Jeder SET_*-Befehl der Tabelle steht in der Datei: mit Bereich oder in commandsWithoutRange
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    std::string name = CONFIG_COMMANDS[i].name;
    if (name.rfind("SET_", 0) != 0) continue;
    while (!name.empty() && name.back() == ' ') name.pop_back();
    bool listed = false;
    for (const SettingsRangeCase &c : SETTINGS_RANGE_CASES) listed = listed || name == c.command;
    for (const char *n : COMMANDS_WITHOUT_RANGE) listed = listed || name == n;
    assert(listed);
  }
}

#include "test_logic_main.h"
