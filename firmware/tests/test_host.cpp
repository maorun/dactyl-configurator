#include "test_logic_common.h"


TEST(test_matrix_event_for_key_without_action) {
  resetState();
  for (int l = 0; l < NUM_LAYERS; l++) { KEYMAP[l][2][1] = 0; HOLDMAP[l][2][1] = 0; DTAPMAP[l][2][1] = 0; }
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  setMillis(1050);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(countOutput("MATRIX:{\"r\":2,\"c\":1,\"pressed\":1,\"t\":1000}") == 1);
  assert(countOutput("MATRIX:{\"r\":2,\"c\":1,\"pressed\":0,\"t\":1050}") == 1);
  assert(!hasOutputPrefix("KEY_PRESS:")); // Aktion 0 sendet weiterhin kein KEY_PRESS
  assert(bleKeyboard.pressHistory.empty());
}

// Die MATRIX:-Zeile kommt nach den HID-Ereignissen der Taste, damit sie den Tastendruck nicht verzögert
TEST(test_matrix_event_after_hid_press) {
  resetState();
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = 0;
  DTAPMAP[0][2][1] = 0;
  setMillis(1000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(!bleKeyboard.pressHistory.empty());
  assert(!Serial.outputLines.empty());
  assert(Serial.outputLines.back() == "MATRIX:{\"r\":2,\"c\":1,\"pressed\":1,\"t\":1000}");
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  assert(Serial.outputLines.back() == "MATRIX:{\"r\":2,\"c\":1,\"pressed\":0,\"t\":1000}");
}

// MATRIX: geht nur auf USB-Serial, auch im Config-Modus nie als BLE-Notification
TEST(test_matrix_event_never_over_ble) {
  for (int mode = 0; mode < 2; mode++) {
    resetState();
    isConfigMode = (mode == 1);
    KEYMAP[0][2][1] = 0;
    HOLDMAP[0][2][1] = 0;
    DTAPMAP[0][2][1] = 0;
    setMillis(1000);
    keyState[2][1] = true;
    onMatrixKeyChange(2, 1, true);
    keyState[2][1] = false;
    onMatrixKeyChange(2, 1, false);
    assert(countOutput("MATRIX:{\"r\":2,\"c\":1,\"pressed\":1,\"t\":1000}") == 1);
    for (const auto& n : mockChar.notifications) assert(n.rfind("MATRIX:", 0) != 0);
  }
  isConfigMode = false;
}

// "t" ist die Scan-Zeit der Änderung (atMs), nicht der Zeitpunkt der Ausgabe: der Master führt eine zurückgehaltene
// Taste später aus. Die App erkennt Prellen nur mit der echten Scan-Zeit.
TEST(test_matrix_event_reports_scan_time_not_print_time) {
  resetState();
  KEYMAP[0][2][1] = 0;
  HOLDMAP[0][2][1] = 0;
  DTAPMAP[0][2][1] = 0;
  setMillis(5000);
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true, 4321);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false, 4330);
  assert(countOutput("MATRIX:{\"r\":2,\"c\":1,\"pressed\":1,\"t\":4321}") == 1);
  assert(countOutput("MATRIX:{\"r\":2,\"c\":1,\"pressed\":0,\"t\":4330}") == 1);
}

// millis() läuft nach etwa 49 Tagen über 32 Bit: die längste Zeile (R5C6, t = 4294967295, 47 Zeichen) passt in den Puffer
TEST(test_matrix_event_longest_line_fits_buffer) {
  resetState();
  KEYMAP[0][5][4] = 0;
  HOLDMAP[0][5][4] = 0;
  DTAPMAP[0][5][4] = 0;
  keyState[5][4] = true;
  onMatrixKeyChange(5, 4, true, 4294967295UL);
  assert(countOutput("MATRIX:{\"r\":5,\"c\":4,\"pressed\":1,\"t\":4294967295}") == 1);
}

// -----------------------------------------------------------------------------
// BLE Connection Parameters & Standby Power Saving
// -----------------------------------------------------------------------------

TEST(test_ble_conn_params_apple_guidelines_compliance) {
  // Apple Accessory Design Guidelines for BLE:
  // 1. Interval Max * (Slave Latency + 1) <= 2 s
  // 2. Interval Min >= 15 ms OR Interval Min in {7.5 ms, 11.25 ms, 15 ms, ...}
  // 3. (Interval Min + 15 ms <= Interval Max) OR (Interval Min == Interval Max)
  // 4. Slave Latency <= 30
  // 5. connSupervisionTimeout <= 6 s (600 in 10 ms units)
  // 6. Interval Max * (Slave Latency + 1) * 3 < connSupervisionTimeout
  const BleConnParams active = bleConnParamsForStandby(false);
  const BleConnParams standby = bleConnParamsForStandby(true);

  // Active Profile: Fast typing response
  assert(active.min_int == 6);      // 7.5 ms
  assert(active.max_int == 18);     // 22.5 ms (min + 15 ms <= max for Apple guidelines)
  assert(active.latency == 0);      // No latency during active typing
  assert(active.timeout == 400);    // 4000 ms

  double activeMaxMs = active.max_int * 1.25;
  double activeEffMs = activeMaxMs * (active.latency + 1);
  double activeTimeoutMs = active.timeout * 10.0;
  assert(activeEffMs <= 2000.0);
  assert(active.latency <= 30);
  assert(activeTimeoutMs <= 6000.0);
  assert(activeEffMs * 3.0 < activeTimeoutMs);
  assert(active.min_int == active.max_int || active.min_int * 1.25 + 15.0 <= activeMaxMs);

  // Standby Profile: Skip up to 20 connection intervals when idle (~315..630 ms)
  assert(standby.min_int == 12);    // 15 ms
  assert(standby.max_int == 24);    // 30 ms
  assert(standby.latency == 20);    // Skips up to 20 empty intervals
  assert(standby.timeout == 400);   // 4000 ms

  double standbyMaxMs = standby.max_int * 1.25;
  double standbyEffMs = standbyMaxMs * (standby.latency + 1); // 30 ms * 21 = 630 ms
  double standbyTimeoutMs = standby.timeout * 10.0;           // 4000 ms
  assert(standbyEffMs <= 2000.0);
  assert(standby.latency <= 30);
  assert(standbyTimeoutMs <= 6000.0);
  assert(standbyEffMs * 3.0 < standbyTimeoutMs);              // 1890 ms < 4000 ms
  assert(standby.min_int * 1.25 + 15.0 <= standbyMaxMs);     // 15 ms + 15 ms <= 30 ms
}

TEST(test_ble_conn_param_tracker_transitions) {
  BleConnParamTracker tracker;
  bleConnInitTracker(tracker);
  assert(!tracker.hasPeer);
  assert(!tracker.inStandby);
  assert(!tracker.appliedValid);

  BleConnParams req = {};
  // 1. Changing standby before any peer is connected does not emit request
  assert(!bleConnTrackStandby(tracker, true, req));
  assert(tracker.inStandby == true);

  // 2. Peer connects while in standby -> immediately requests standby parameters
  uint8_t mac[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  assert(bleConnTrackConnect(tracker, mac, req));
  assert(tracker.hasPeer);
  assert(req.latency == BLE_CONN_STANDBY_LATENCY);
  bleConnTrackResult(tracker, req, true);
  assert(tracker.appliedValid);

  // 3. Repeated standby call with identical parameters -> suppressed
  assert(!bleConnTrackStandby(tracker, true, req));

  // 4. Exit standby -> requests active parameters
  assert(bleConnTrackStandby(tracker, false, req));
  assert(req.latency == BLE_CONN_ACTIVE_LATENCY);
  bleConnTrackResult(tracker, req, true);

  // 5. Repeated active call -> suppressed
  assert(!bleConnTrackStandby(tracker, false, req));

  // 6. Disconnect clears peer and applied state
  bleConnTrackDisconnect(tracker);
  assert(!tracker.hasPeer);
  assert(!tracker.appliedValid);

  // 7. Reconnect -> requests active parameters again
  assert(bleConnTrackConnect(tracker, mac, req));
  assert(req.latency == BLE_CONN_ACTIVE_LATENCY);
}

TEST(test_ble_keyboard_standby_mode_requests) {
  BleKeyboard mockKbd("Test", "Dactyl", 100);
  mockKbd.disconnectPeer();
  mockKbd.connParamRequests.clear();

  // No requests when disconnected
  mockKbd.setStandbyMode(true);
  assert(mockKbd.connParamRequests.empty());

  // Connect peer -> requests standby profile because standby was set
  mockKbd.connectPeer();
  assert(mockKbd.connParamRequests.size() == 1);
  assert(mockKbd.connParamRequests.back().latency == BLE_CONN_STANDBY_LATENCY);

  // Return to active mode
  mockKbd.setStandbyMode(false);
  assert(mockKbd.connParamRequests.size() == 2);
  assert(mockKbd.connParamRequests.back().latency == BLE_CONN_ACTIVE_LATENCY);

  // Transition back to standby
  mockKbd.setStandbyMode(true);
  assert(mockKbd.connParamRequests.size() == 3);
  assert(mockKbd.connParamRequests.back().latency == BLE_CONN_STANDBY_LATENCY);

  // Redundant transition does not send duplicate request
  mockKbd.setStandbyMode(true);
  assert(mockKbd.connParamRequests.size() == 3);
}

TEST(test_ble_conn_param_retry_on_failure) {
  BleKeyboard mockKbd("Test", "Dactyl", 100);
  mockKbd.connectPeer();
  mockKbd.connParamRequests.clear();

  // Simulate GAP update failure during standby transition
  mockKbd.failConnUpdate = true;
  mockKbd.setStandbyMode(true);
  assert(mockKbd.connParamRequests.size() == 1);
  assert(!bleConnParamsEqual(mockKbd.connTracker.applied, bleConnParamsForStandby(true)));

  // Because previous attempt failed, next attempt retries instead of suppressing
  mockKbd.failConnUpdate = false;
  mockKbd.setStandbyMode(true);
  assert(mockKbd.connParamRequests.size() == 2);
  assert(bleConnParamsEqual(mockKbd.connTracker.applied, bleConnParamsForStandby(true)));

  // Now that it succeeded, next call is suppressed
  mockKbd.setStandbyMode(true);
  assert(mockKbd.connParamRequests.size() == 2);
}

TEST(test_host_leds_report_stores_state_and_prints_line) {
  resetState();
  Serial.clear();
  feedLedReport(0x02);  // Caps Lock
  assert(testHostLeds.bits == HOST_LED_CAPS);
  hostLedsService(testHostLeds);
  assert(Serial.outputLines.size() == 1);
  assert(Serial.outputLines[0] == "HOST_LEDS:{\"num\":0,\"caps\":1,\"scroll\":0}");
  // Ohne Änderung keine weitere Zeile
  hostLedsService(testHostLeds);
  feedLedReport(0x02);
  hostLedsService(testHostLeds);
  assert(Serial.outputLines.size() == 1);
  // Alle drei Bits; die oberen Bits (Compose, Kana) zählen nicht
  feedLedReport(0xFF);
  assert(testHostLeds.bits == 0x07);
  hostLedsService(testHostLeds);
  assert(Serial.outputLines.back() == "HOST_LEDS:{\"num\":1,\"caps\":1,\"scroll\":1}");
  // Ein leerer Report ändert nichts
  assert(!hostLedsOnReport(testHostLeds, nullptr, 0));
  uint8_t none = 0;
  assert(!hostLedsOnReport(testHostLeds, &none, 0));
  assert(testHostLeds.bits == 0x07);
}

TEST(test_host_leds_two_changes_between_loops_print_latest) {
  resetState();
  Serial.clear();
  feedLedReport(0x02);
  feedLedReport(0x00);   // zurück auf den Ausgangswert vor der Ausgabe: eine Zeile mit dem neuen Stand
  hostLedsService(testHostLeds);
  assert(Serial.outputLines.size() == 1);
  assert(Serial.outputLines[0] == "HOST_LEDS:{\"num\":0,\"caps\":0,\"scroll\":0}");
}

TEST(test_host_leds_line_uses_the_given_snapshot) {
  resetState();
  feedLedReport(0x02);
  char line[64];
  assert(hostLedsTakeLine(testHostLeds, 0x01, line, sizeof(line)));
  assert(std::string(line) == "HOST_LEDS:{\"num\":1,\"caps\":0,\"scroll\":0}");
  assert(!hostLedsTakeLine(testHostLeds, 0x01, line, sizeof(line)));
}

TEST(test_host_leds_disconnect_clears_state) {
  resetState();
  feedLedReport(0x02);
  hostLedsReset(testHostLeds);
  assert(testHostLeds.bits == 0);
  Serial.clear();
  hostLedsService(testHostLeds);
  assert(Serial.outputLines.back() == "HOST_LEDS:{\"num\":0,\"caps\":0,\"scroll\":0}");
}

TEST(test_host_leds_device_info_field) {
  resetState();
  feedLedReport(0x02);
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"host_leds\":{\"num\":0,\"caps\":1,\"scroll\":0},\"caps_led\":0") != std::string::npos);
  assert(mockChar.value.back() == '}');
}

TEST(test_caps_led_setting_command_and_nvs) {
  resetState();
  handleConfigCommand("SET_CAPS_LED 1", false);
  assert(mockChar.value == "OK SET_CAPS_LED 1");
  assert(capsLedEnabled == 1);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"caps_led\":1") != std::string::npos);
  capsLedEnabled = 0;
  loadKeymapFromNVS();
  assert(capsLedEnabled == 1);
  const char* bad[] = {"SET_CAPS_LED 2", "SET_CAPS_LED", "SET_CAPS_LED x", "SET_CAPS_LED -1"};
  for (const char* b : bad) {
    handleConfigCommand(b, false);
    assert(mockChar.value.rfind("ERR", 0) == 0);
  }
  assert(capsLedEnabled == 1);
  // NVS-Fehler: RAM-Stand bleibt
  Preferences::failUCharKey = "caps_led";
  handleConfigCommand("SET_CAPS_LED 0", false);
  assert(mockChar.value == "ERR NVS SET_CAPS_LED");
  assert(capsLedEnabled == 1);
}

TEST(test_host_leds_state_hidden_from_keyboard_mode_ble) {
  resetState();
  feedLedReport(0x02);
  isConfigMode = false;
  handleConfigCommand("GET_INFO", true);
  assert(mockChar.value.find("DEVICE_INFO:") != std::string::npos);
  assert(mockChar.value.find("host_leds") == std::string::npos && mockChar.value.find("caps_led") == std::string::npos);
  handleConfigCommand("GET_INFO", false);   // USB
  assert(mockChar.value.find("\"host_leds\":{\"num\":0,\"caps\":1") != std::string::npos);
  isConfigMode = true;                      // Config Mode über BLE
  handleConfigCommand("GET_INFO", true);
  assert(mockChar.value.find("\"host_leds\"") != std::string::npos);
  isConfigMode = false;
}

TEST(test_caps_led_pin_follows_caps_lock_only_when_enabled) {
  resetState();
  _mock_pin_state[HOST_LED_PIN] = 1;
  feedLedReport(0x02);
  capsLedEnabled = 0;
  hostLedsService(testHostLeds);
  assert(_mock_pin_state[HOST_LED_PIN] == 1);       // Setting aus: LED bleibt aus
  capsLedEnabled = 1;
  hostLedsService(testHostLeds);
  assert(_mock_pin_state[HOST_LED_PIN] == 0);       // aktiv LOW: LED an
  feedLedReport(0x01);                              // nur Num Lock
  hostLedsService(testHostLeds);
  assert(_mock_pin_state[HOST_LED_PIN] == 1);
  feedLedReport(0x03);
  hostLedsService(testHostLeds);
  assert(_mock_pin_state[HOST_LED_PIN] == 0);
  capsLedEnabled = 0;                               // Setting aus bei Caps Lock: LED löschen
  hostLedsService(testHostLeds);
  assert(_mock_pin_state[HOST_LED_PIN] == 1);
}

TEST(test_host_leds_ble_composite_wired_to_core) {
  // Die BLE-Klasse darf nur den Kern aufrufen (onWrite läuft im BLE-Task)
  std::ifstream f(std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/../dactyl_right/DactylBleComposite.h");
  std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  assert(src.find("hostLedsOnReport(hostLeds, me->getData(), me->getLength());") != std::string::npos);
  assert(src.find("hostLedsReset(hostLeds);") != std::string::npos);
  assert(src.find("void onWrite(BLECharacteristic* me) override {}") == std::string::npos);
}

TEST(test_ble_rssi_prints_line_when_connected) {
  Serial.clear();
  testRssi = BleRssiState();
  rssiRequests = 0;
  bleRssiService(testRssi, true, 1000, fakeRssiRequest);
  assert(rssiRequests == 1);
  assert(Serial.outputLines.empty());  // das Ergebnis steht noch aus
  assert(bleRssiOnResult(testRssi, 0, -63));
  assert(!bleRssiOnResult(testRssi, 0, -50));  // ohne offene Abfrage zählt ein Ergebnis nicht
  bleRssiService(testRssi, true, 1100, fakeRssiRequest);
  assert(rssiRequests == 1);  // Intervall noch nicht erreicht
  assert(Serial.outputLines.size() == 1);
  assert(Serial.outputLines[0] == "BLE_RSSI:-63");
  bleRssiService(testRssi, true, 1200, fakeRssiRequest);
  assert(Serial.outputLines.size() == 1);  // kein neues Ergebnis, keine neue Zeile
  bleRssiService(testRssi, true, 1000 + BLE_RSSI_INTERVAL_MS, fakeRssiRequest);
  assert(rssiRequests == 2);
  assert(bleRssiOnResult(testRssi, 0, -63));  // gleicher Wert zählt als neues Ergebnis
  bleRssiService(testRssi, true, 3100, fakeRssiRequest);
  assert(Serial.outputLines.size() == 2);
}

TEST(test_ble_rssi_silent_without_connection) {
  Serial.clear();
  testRssi = BleRssiState();
  rssiRequests = 0;
  bleRssiService(testRssi, true, 1000, fakeRssiRequest);
  bleRssiOnResult(testRssi, 0, -70);
  bleRssiService(testRssi, true, 1001, fakeRssiRequest);
  assert(Serial.outputLines.size() == 1);
  // Verbindung weg: keine Abfrage, Zustand gelöscht, einmalig "none" damit die App den Wert verwirft
  bleRssiService(testRssi, false, 5000, fakeRssiRequest);
  assert(rssiRequests == 1 && !testRssi.valid && !testRssi.requested && !testRssi.pending);
  assert(Serial.outputLines.size() == 2 && Serial.outputLines[1] == "BLE_RSSI:none");
  bleRssiService(testRssi, false, 9000, fakeRssiRequest);
  assert(Serial.outputLines.size() == 2 && rssiRequests == 1);  // "none" nur einmal
  // Neue Verbindung fragt sofort ab, ein alter Wert erscheint nicht
  bleRssiService(testRssi, true, 9100, fakeRssiRequest);
  assert(rssiRequests == 2 && Serial.outputLines.size() == 2);
}

TEST(test_ble_rssi_rejects_unreadable_values) {
  testRssi = BleRssiState();
  testRssi.pending = true;
  assert(!bleRssiOnResult(testRssi, 0, BLE_RSSI_UNREADABLE));
  testRssi.pending = true;
  assert(!bleRssiOnResult(testRssi, 1, -60));   // Controller meldet Fehler
  testRssi.pending = true;
  assert(!bleRssiOnResult(testRssi, 0, -128));
  testRssi.pending = true;
  assert(!bleRssiOnResult(testRssi, 0, 21));
  assert(!testRssi.valid);
  testRssi.pending = true;
  assert(bleRssiOnResult(testRssi, 0, -127) && testRssi.rssi == -127);
  testRssi.pending = true;
  assert(bleRssiOnResult(testRssi, 0, 20) && testRssi.rssi == 20);
}

TEST(test_ble_rssi_failed_request_retries_next_loop) {
  Serial.clear();
  testRssi = BleRssiState();
  rssiRequests = 0;
  bleRssiService(testRssi, true, 1000, failingRssiRequest);
  bleRssiService(testRssi, true, 1001, failingRssiRequest);
  assert(rssiRequests == 2);  // kein Zeitstempel bei Fehlschlag: nächster Durchlauf versucht es erneut
  assert(Serial.outputLines.empty());
}

TEST(test_ble_rssi_late_result_after_reset_is_ignored) {
  Serial.clear();
  testRssi = BleRssiState();
  rssiRequests = 0;
  bleRssiService(testRssi, true, 1000, fakeRssiRequest);   // Abfrage offen
  bleRssiService(testRssi, false, 1100, fakeRssiRequest);  // Verbindung endet vor dem Ergebnis
  assert(!bleRssiOnResult(testRssi, 0, -55));              // spätes Ergebnis der alten Verbindung
  assert(!testRssi.valid);
  bleRssiService(testRssi, true, 1200, fakeRssiRequest);
  assert(Serial.outputLines.empty());                      // die neue Verbindung zeigt den alten Wert nicht
}

TEST(test_ble_rssi_result_before_request_returns_is_kept) {
  Serial.clear();
  testRssi = BleRssiState();
  rssiRequests = 0;
  bleRssiService(testRssi, true, 1000, instantRssiRequest);
  assert(testRssi.valid && testRssi.rssi == -58);
  assert(!testRssi.pending);  // das Ergebnis hat die Abfrage abgeschlossen
  assert(Serial.outputLines.size() == 1 && Serial.outputLines[0] == "BLE_RSSI:-58");
}

TEST(test_ble_rssi_failed_request_clears_pending) {
  testRssi = BleRssiState();
  bleRssiService(testRssi, true, 1000, failingRssiRequest);
  assert(!testRssi.pending);
  assert(!bleRssiOnResult(testRssi, 0, -50));  // keine offene Abfrage: Ergebnis zählt nicht
}

TEST(test_ble_rssi_unreadable_result_drops_old_value_once) {
  Serial.clear();
  testRssi = BleRssiState();
  rssiRequests = 0;
  bleRssiService(testRssi, true, 1000, fakeRssiRequest);
  assert(bleRssiOnResult(testRssi, 0, -66));
  bleRssiService(testRssi, true, 1100, fakeRssiRequest);
  assert(Serial.outputLines.size() == 1 && Serial.outputLines[0] == "BLE_RSSI:-66");
  // Nächste Abfrage liefert 127 (nicht lesbar): der alte Wert gilt nicht mehr
  bleRssiService(testRssi, true, 1000 + BLE_RSSI_INTERVAL_MS, fakeRssiRequest);
  assert(!bleRssiOnResult(testRssi, 0, BLE_RSSI_UNREADABLE));
  assert(!testRssi.valid);
  bleRssiService(testRssi, true, 3100, fakeRssiRequest);
  assert(Serial.outputLines.size() == 2 && Serial.outputLines[1] == "BLE_RSSI:none");
  // Weitere Fehlschläge melden "none" nicht erneut
  bleRssiService(testRssi, true, 3000 + BLE_RSSI_INTERVAL_MS + 200, fakeRssiRequest);
  assert(!bleRssiOnResult(testRssi, 1, -60));
  bleRssiService(testRssi, true, 9000, fakeRssiRequest);
  assert(Serial.outputLines.size() == 2);
  // Ein lesbarer Wert danach erscheint wieder
  bleRssiService(testRssi, true, 9000 + BLE_RSSI_INTERVAL_MS, fakeRssiRequest);
  assert(bleRssiOnResult(testRssi, 0, -72));
  bleRssiService(testRssi, true, 11100, fakeRssiRequest);
  assert(Serial.outputLines.back() == "BLE_RSSI:-72");
}

TEST(test_ble_rssi_link_gate_excludes_config_mode) {
  assert(bleRssiLinkActive(false, true));
  assert(!bleRssiLinkActive(true, true));    // Config Mode: keine Abfrage
  assert(!bleRssiLinkActive(false, false));  // kein Mac
  assert(!bleRssiLinkActive(true, false));
}

TEST(test_ble_rssi_composite_wired_to_core) {
  std::ifstream f(std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/../dactyl_right/DactylBleComposite.h");
  std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  assert(src.find("esp_ble_gap_read_rssi(rssiOwner->connTracker.peerBda)") != std::string::npos);
  assert(src.find("ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT") != std::string::npos);
  assert(src.find("BLEDevice::setCustomGapHandler(onGapEvent);") != std::string::npos);
  assert(src.find("bleRssiOnResult(rssiOwner->bleRssi") != std::string::npos);
  std::ifstream g(std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/../dactyl_right/dactyl_right.ino");
  std::string ino((std::istreambuf_iterator<char>(g)), std::istreambuf_iterator<char>());
  assert(ino.find("bleRssiService(bleKeyboard.bleRssi, bleRssiLinkActive(isConfigMode, bleKeyboard.isConnected())") != std::string::npos);
  // BLEDevice kennt nur einen Custom-GAP-Handler: nur diese eine Stelle darf ihn setzen
  std::string::size_type pos = 0;
  int handlerSets = 0;
  while ((pos = src.find("BLEDevice::setCustomGapHandler(", pos)) != std::string::npos) { handlerSets++; pos++; }
  assert(handlerSets == 1);
  assert(ino.find("BLEDevice::setCustomGapHandler(") == std::string::npos);
}

// -----------------------------------------------------------------------------
// BLE-Host-Slots (ACT_HOST_1 .. ACT_HOST_3)
// -----------------------------------------------------------------------------
TEST(test_ble_host_address_per_slot_is_static_random_and_distinct) {
  const uint8_t base[6] = {0x2E, 0xBC, 0xBB, 0x81, 0x61, 0xA8};
  uint8_t a[BLE_HOST_SLOTS + 1][6];
  for (int s = 1; s <= BLE_HOST_SLOTS; s++) {
    assert(bleHostAddress(base, s, a[s]));
    assert((a[s][0] & 0xC0) == 0xC0);                       // statische Random-Adresse: oberste Bits 11b
    uint8_t again[6];
    assert(bleHostAddress(base, s, again) && memcmp(again, a[s], 6) == 0);   // deterministisch
  }
  for (int i = 1; i <= BLE_HOST_SLOTS; i++)
    for (int j = i + 1; j <= BLE_HOST_SLOTS; j++) assert(memcmp(a[i], a[j], 6) != 0);
  // Die Adresse des Config Mode (DactylConfigBle.h) fällt mit keinem Slot zusammen
  uint8_t cfgAddr[6];
  memcpy(cfgAddr, base, 6);
  cfgAddr[0] |= 0xC0; cfgAddr[5] |= 0xC0; cfgAddr[4] ^= 0x55;
  for (int s = 1; s <= BLE_HOST_SLOTS; s++) assert(memcmp(cfgAddr, a[s], 6) != 0);
  uint8_t bad[6];
  assert(!bleHostAddress(base, 0, bad) && !bleHostAddress(base, BLE_HOST_SLOTS + 1, bad));
}

TEST(test_ble_host_slot_persists_in_nvs_and_defaults_to_one) {
  resetState();
  loadBleHostFromNVS();
  assert(bleHostSlot == 1);                                   // ohne Schlüssel Slot 1
  assert(saveBleHostToNVS(3));
  assert(Preferences::uintStore["ble_host"] == 3);
  bleHostSlot = 1;
  loadBleHostFromNVS();
  assert(bleHostSlot == 3);
  Preferences::uintStore["ble_host"] = 9;                     // ungültiger Wert fällt auf Slot 1 zurück
  loadBleHostFromNVS();
  assert(bleHostSlot == 1);
  assert(!saveBleHostToNVS(0) && !saveBleHostToNVS(4));
  Preferences::failWrites = true;
  bleHostSlot = 2;
  assert(!saveBleHostToNVS(3) && bleHostSlot == 2);           // Schreibfehler ändert den Stand nicht
  Preferences::failWrites = false;
}

TEST(test_ble_host_action_releases_all_keys_and_requests_switch) {
  resetState();
  bleHostSlot = 1;
  bleHostSwitchRequested = 0;
  KEYMAP[0][0][0] = 'a';
  KEYMAP[0][0][1] = ACT_HOST_BASE + 1;                        // HOST_2
  pressKey(0, 0);
  assert(!bleKeyboard.pressedKeys.empty());
  pressKey(0, 1);
  assert(bleKeyboard.pressedKeys.empty());                    // alles freigegeben
  assert(bleHostSwitchRequested == 2);
  releaseKey(0, 1);
  releaseKey(0, 0);
  assert(bleKeyboard.pressedKeys.empty());
  assert(bleHostSwitchRequested == 2);
}

TEST(test_ble_host_action_for_active_slot_only_releases) {
  resetState();
  bleHostSlot = 2;
  bleHostSwitchRequested = 0;
  KEYMAP[0][0][1] = ACT_HOST_BASE + 1;
  pressKey(0, 1);
  releaseKey(0, 1);
  assert(bleHostSwitchRequested == 0);                        // kein Neustart für den aktiven Slot
}

TEST(test_ble_host_action_does_nothing_in_config_mode_or_without_host) {
  resetState();
  bleHostSlot = 1;
  bleHostSwitchRequested = 0;
  KEYMAP[0][0][1] = ACT_HOST_BASE + 2;
  isConfigMode = true;
  pressKey(0, 1); releaseKey(0, 1);
  assert(bleHostSwitchRequested == 0);
  isConfigMode = false;
  bleKeyboard.connected = true;
}

TEST(test_ble_host_action_switches_without_mac_connection) {
  resetState();
  bleHostSlot = 1;
  bleHostSwitchRequested = 0;
  KEYMAP[0][0][1] = ACT_HOST_BASE + 2;
  bleKeyboard.connected = false;                              // verlorener Host darf den Wechsel nicht sperren
  pressKey(0, 1); releaseKey(0, 1);
  assert(bleHostSwitchRequested == 3);
  bleKeyboard.connected = true;
  bleHostSwitchRequested = 0;
}

TEST(test_ble_host_nvs_failure_reports_error) {
  resetState();
  mockChar.notifications.clear();
  Preferences::failWrites = true;
  bleHostSlot = 1;
  assert(!saveBleHostToNVS(2));
  bool err = false;
  for (const auto &n : mockChar.notifications) if (n == "ERR NVS BLE_HOST") err = true;
  assert(err);
  Preferences::failWrites = false;
}

TEST(test_ble_host_slot_in_device_info) {
  resetState();
  bleHostSlot = 3;
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", true);
  bool sawSlot = false;
  for (const auto &n : mockChar.notifications) if (n == "BLE_HOST:3") sawSlot = true;
  assert(sawSlot);
  assert(mockChar.value.find("DEVICE_INFO:") == 0);          // DEVICE_INFO bleibt die letzte Zeile
  assert(DACTYL_FW_VERSION >= 30);
}

TEST(test_keep_awake_key_press_resets_timer) {
  keepAwakeSetup();
  KEYMAP[0][5][1] = 'a';
  keepAwakeToggleOn(1000);
  setMillis(50000); pressKey(5, 1, true); pressKey(5, 1, false);
  keepAwakeTick(61000);                              // 60 s nach dem Einschalten, aber nur 11 s nach der Taste
  assert(bleKeyboard.mouseMoves.empty());
  keepAwakeTick(110500);
  assert(bleKeyboard.mouseMoves.size() == 2);
  notePriorKeyPress(120000);                         // Druck der anderen Hälfte
  keepAwakeTick(170000);
  assert(bleKeyboard.mouseMoves.size() == 2);
  keepAwakeTick(180100);
  assert(bleKeyboard.mouseMoves.size() == 4);
}

TEST(test_keep_awake_stops_on_release_all_standby_host_loss_and_config_mode) {
  keepAwakeSetup();
  keepAwakeToggleOn(1000);
  oslClearAll();                                     // RELEASE_ALL, Link-Ausfall, Verlust des Hosts
  assert(!keepAwake.active);
  keepAwakeTick(100000);
  assert(bleKeyboard.mouseMoves.empty());
  keepAwakeToggleOn(2000);
  bleKeyboard.setDisconnected();                     // ohne Mac: nichts senden, Zustand endet
  keepAwakeTick(100000);
  assert(!keepAwake.active && bleKeyboard.mouseMoves.empty());
  keepAwakeSetup();
  keepAwakeToggleOn(3000);
  isConfigMode = true;
  keepAwakeTick(100000);
  assert(!keepAwake.active && bleKeyboard.mouseMoves.empty());
  isConfigMode = false;
  keepAwakeSetup();
  keepAwakeToggleOn(4000);
  keepAwakeStop();                                   // enterStandby() in dactyl_right.ino
  keepAwakeTick(100000);
  assert(bleKeyboard.mouseMoves.empty());
}

TEST(test_deep_sleep_key_waits_for_release_then_fires_once) {
  assert(ACT_DEEP_SLEEP == 0x191 && ACT_DEEP_SLEEP > ACT_KEEP_AWAKE);
  resetState();
  deepSleepClear();
  KEYMAP[0][5][0] = ACT_DEEP_SLEEP;
  setMillis(1000); pressKey(5, 0, true);
  assert(deepSleepKey.requested);
  assert(!deepSleepKeyDue(false, anyHeldForTest()));   // Taste gehalten: kein Schlaf
  assert(deepSleepKey.requested);
  pressKey(5, 0, false);
  assert(!anyHeldForTest());
  assert(!deepSleepKeyDue(false, true));               // die Rohmatrix (rawKeyState des Sketches) hält noch
  assert(deepSleepKeyDue(false, anyHeldForTest()));    // alles losgelassen
  assert(!deepSleepKeyDue(false, false));              // nur einmal
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_deep_sleep_key_is_cancelled_or_ignored_in_config_mode) {
  resetState();
  deepSleepClear();
  KEYMAP[0][5][0] = ACT_DEEP_SLEEP;
  isConfigMode = true;
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(!deepSleepKey.requested);                         // im Config Mode ohne Wirkung
  isConfigMode = false;
  pressKey(5, 0, true); pressKey(5, 0, false);
  assert(deepSleepKey.requested);
  isConfigMode = true;                                 // Config Mode verwirft die Anforderung
  assert(!deepSleepKeyDue(true, false));
  assert(!deepSleepKey.requested);
  isConfigMode = false;
  assert(!deepSleepKeyDue(false, false));
  pressKey(5, 0, true); pressKey(5, 0, false);
  oslClearAll();                                       // enterConfigMode() ruft dies auf; oslClearAll() ruft deepSleepClear()
  assert(!deepSleepKeyDue(false, false));
}

// -----------------------------------------------------------------------------
// Matrix-Test (TEST_MATRIX 1|0, MATRIX_RAW)
// -----------------------------------------------------------------------------
TEST(test_matrix_test_command_toggles_ram_flag) {
  resetState();
  assert(!matrixTestMode);
  testMatrixForwardCalls.clear();
  handleConfigCommand("TEST_MATRIX 1", false);
  assert(matrixTestMode && matrixTestUsb && mockChar.value == "OK TEST_MATRIX 1");
  handleConfigCommand("TEST_MATRIX 0", false);
  assert(!matrixTestMode && !matrixTestUsb && mockChar.value == "OK TEST_MATRIX 0");
  // Der Master gibt jeden Wechsel an die linke Hälfte weiter (SPLIT_OP_MATRIX_TEST)
  assert((testMatrixForwardCalls == std::vector<int>{1, 0}));
  // Falsche Argumente ändern nichts
  handleConfigCommand("TEST_MATRIX 2", false);
  assert(!matrixTestMode && mockChar.value == "ERR ARGS TEST_MATRIX 2");
  handleConfigCommand("TEST_MATRIX", false);
  assert(!matrixTestMode && mockChar.value == "ERR ARGS TEST_MATRIX");
}

TEST(test_matrix_test_is_usb_serial_only_never_ble) {
  resetState();
  // Über BLE (Config Mode) lehnt die Firmware den Befehl ab: MATRIX_RAW wäre sonst ein Tastenprotokoll über BLE
  isConfigMode = true;
  handleConfigCommand("TEST_MATRIX 1", true);
  assert(!matrixTestMode && mockChar.value == "ERR FORBIDDEN TEST_MATRIX");
  isConfigMode = false;
  handleConfigCommand("TEST_MATRIX 1", true);
  assert(!matrixTestMode);
  // MATRIX_RAW läuft über Serial.println, nicht über sendConfigNotification (BLE-Notification)
  handleConfigCommand("TEST_MATRIX 1", false);
  mockChar.notifications.clear();
  Serial.outputLines.clear();
  matrixTestEmit('R', 2, 3, true);
  assert(Serial.outputLines.size() == 1 && Serial.outputLines[0] == "MATRIX_RAW:R,2,3,1");
  assert(mockChar.notifications.empty());
  matrixTestSet(false);
}

TEST(test_matrix_raw_line_format) {
  char buf[32];
  matrixRawFormat(buf, sizeof(buf), 'R', 2, 3, true);
  assert(std::string(buf) == "MATRIX_RAW:R,2,3,1");
  matrixRawFormat(buf, sizeof(buf), 'L', 1, 4, false);
  assert(std::string(buf) == "MATRIX_RAW:L,1,4,0");
  matrixRawFormat(buf, sizeof(buf), 'R', 5, 6, true);
  assert(std::string(buf) == "MATRIX_RAW:R,5,6,1");
  Serial.outputLines.clear();
  matrixTestEmit('L', 1, 4, false);
  assert(Serial.outputLines.back() == "MATRIX_RAW:L,1,4,0");
}

TEST(test_matrix_test_resets_on_config_mode_sleep_and_disconnect_paths) {
  // Der Standardwert ist aus; matrixTestSet(false) setzt beide Flags zurück (Sleep, Trennung, Config Mode)
  matrixTestSet(true, true);
  assert(matrixTestMode && matrixTestUsb);
  matrixTestSet(false);
  assert(!matrixTestMode && !matrixTestUsb);
  // Über den Master (nicht USB) gesetzt: die linke Hälfte meldet per ESP-NOW
  matrixTestSet(true, false);
  assert(matrixTestMode && !matrixTestUsb);
  matrixTestSet(false);
}

TEST(test_matrix_test_end_reports_off_on_usb_only_when_running) {
  Serial.outputLines.clear();
  assert(!matrixTestEnd() && Serial.outputLines.empty());   // kein Test: keine Zeile
  matrixTestSet(true, true);
  mockChar.notifications.clear();
  assert(matrixTestEnd());
  assert(!matrixTestMode && !matrixTestUsb);
  assert(Serial.outputLines.size() == 1 && Serial.outputLines[0] == "MATRIX_TEST:OFF");
  assert(mockChar.notifications.empty());                   // nie über BLE
  assert(!matrixTestEnd() && Serial.outputLines.size() == 1);
}

TEST(test_matrix_test_end_deferred_prints_only_from_loop) {
  Serial.outputLines.clear();
  matrixTestEndDeferred();                                   // kein Test: nichts vorgemerkt
  matrixTestOffService();
  assert(Serial.outputLines.empty());
  matrixTestSet(true, true);
  matrixTestEndDeferred();                                   // BLE-Task: Flag aus, noch keine Zeile
  assert(!matrixTestMode && Serial.outputLines.empty());
  matrixTestOffService();                                    // loop(): genau eine Zeile
  matrixTestOffService();
  assert(Serial.outputLines.size() == 1 && Serial.outputLines[0] == "MATRIX_TEST:OFF");
}

TEST(test_matrix_test_set_order_and_stray_off_throttle) {
  matrixTestSet(true, true);
  assert(matrixTestMode && matrixTestUsb);
  // Ein vom Master geschalteter Lauf löscht den USB-Weg des vorigen Laufs
  matrixTestSet(true, false);
  assert(matrixTestMode && !matrixTestUsb);
  matrixTestSet(false, true);   // aus gewinnt, auch mit gesetztem Weg
  assert(!matrixTestMode && !matrixTestUsb);
  // Verirrtes MATRIX_RAW bei "aus": das erste Paket geht sofort raus, danach höchstens eins je Sekunde
  unsigned long last = 0;
  bool sent = false;
  assert(matrixTestPaceDue(last, sent, 5000));
  assert(!matrixTestPaceDue(last, sent, 5000 + MATRIX_TEST_STRAY_OFF_MS - 1));
  assert(matrixTestPaceDue(last, sent, 5000 + MATRIX_TEST_STRAY_OFF_MS));
  assert(last == 5000 + MATRIX_TEST_STRAY_OFF_MS);
  // Auffrischung des "ein" mit eigenem Takt
  unsigned long r = 0;
  bool rs = false;
  assert(matrixTestPaceDue(r, rs, 100, MATRIX_TEST_REFRESH_MS));
  assert(!matrixTestPaceDue(r, rs, 100 + MATRIX_TEST_REFRESH_MS - 1, MATRIX_TEST_REFRESH_MS));
  assert(matrixTestPaceDue(r, rs, 100 + MATRIX_TEST_REFRESH_MS, MATRIX_TEST_REFRESH_MS));
  // Auffrischen nur bei laufendem Test und stehendem Link; ein neuer Test sendet sofort
  unsigned long rl = 0;
  bool rsent = false;
  assert(!matrixTestRefreshDue(false, true, rl, rsent, 1000));
  assert(!matrixTestRefreshDue(true, false, rl, rsent, 1000) && !rsent);
  assert(matrixTestRefreshDue(true, true, rl, rsent, 1000));
  assert(!matrixTestRefreshDue(true, true, rl, rsent, 1000 + MATRIX_TEST_REFRESH_MS - 1));
  assert(matrixTestRefreshDue(true, true, rl, rsent, 1000 + MATRIX_TEST_REFRESH_MS));
  assert(!matrixTestRefreshDue(false, true, rl, rsent, 9000) && !rsent);
  assert(matrixTestRefreshDue(true, true, rl, rsent, 9001));
}

#include "test_logic_main.h"
