#include "test_logic_common.h"



TEST(test_ota_ed25519_signature_verification) {
  // Test valid signature
  bool ok = dactyl_ota_verify(OTA_TEST_PUB, OTA_TEST_SIG, OTA_TEST_MSG, OTA_TEST_MSG_LEN);
  assert(ok);

  // Test manipulated message byte
  uint8_t bad_msg[OTA_TEST_MSG_LEN];
  memcpy(bad_msg, OTA_TEST_MSG, OTA_TEST_MSG_LEN);
  bad_msg[0] ^= 1;
  assert(!dactyl_ota_verify(OTA_TEST_PUB, OTA_TEST_SIG, bad_msg, OTA_TEST_MSG_LEN));

  // Test manipulated signature byte
  uint8_t bad_sig[64];
  memcpy(bad_sig, OTA_TEST_SIG, 64);
  bad_sig[63] ^= 1;
  assert(!dactyl_ota_verify(OTA_TEST_PUB, bad_sig, OTA_TEST_MSG, OTA_TEST_MSG_LEN));
}

TEST(test_ota_state_machine_begin_and_abort) {
  resetState();
  isConfigMode = true;
  mockChar.value = "";
  mockChar.notifications.clear();

  std::string sigHex = hexEncode(OTA_TEST_SIG, 64);
  handleConfigCommand(String(("OTA_BEGIN 1024 " + sigHex).c_str()), true);
  assert(mockChar.value == "OTA_READY");

  handleConfigCommand("OTA_ABORT", true);
  assert(mockChar.value == "OTA_ABORTED");
}

TEST(test_ota_state_machine_chunk_sequences) {
  resetState();
  isConfigMode = true;
  mockChar.value = "";
  mockChar.notifications.clear();

  std::string sigHex = hexEncode(OTA_TEST_SIG, 64);
  handleConfigCommand(String(("OTA_BEGIN 400 " + sigHex).c_str()), true);
  assert(mockChar.value == "OTA_READY");

  // Send chunk seq 0 (2 header bytes + 200 payload bytes)
  uint8_t chunk0[202];
  chunk0[0] = 0x00; chunk0[1] = 0x00; // seq = 0
  memset(chunk0 + 2, 0x41, 200);
  handleOtaChunk(chunk0, sizeof(chunk0));

  // Send chunk seq 2 (skipped seq 1!) -> sequence mismatch
  uint8_t chunk2[202];
  chunk2[0] = 0x02; chunk2[1] = 0x00; // seq = 2
  memset(chunk2 + 2, 0x42, 200);
  handleOtaChunk(chunk2, sizeof(chunk2));
  assert(mockChar.value.rfind("OTA_ERR:SEQ_MISMATCH", 0) == 0);
}

TEST(test_ota_state_machine_invalid_signature_at_end) {
  resetState();
  isConfigMode = true;
  mockChar.value = "";
  mockChar.notifications.clear();

  // Begin with invalid signature
  uint8_t bad_sig[64];
  memcpy(bad_sig, OTA_TEST_SIG, 64);
  bad_sig[0] ^= 0x55;
  std::string badSigHex = hexEncode(bad_sig, 64);

  handleConfigCommand(String(("OTA_BEGIN 100 " + badSigHex).c_str()), true);
  assert(mockChar.value == "OTA_READY");

  // Send chunk 0 with 100 bytes
  uint8_t chunk[102];
  chunk[0] = 0; chunk[1] = 0;
  memset(chunk + 2, 0xAA, 100);
  handleOtaChunk(chunk, sizeof(chunk));

  handleConfigCommand("OTA_END", true);
  assert(mockChar.value.rfind("OTA_ERR:SIGNATURE_INVALID", 0) == 0);
}

TEST(test_ota_timeout_and_config_mode_pause) {
  resetState();
  isConfigMode = true;
  mockChar.value = "";
  mockChar.notifications.clear();

  std::string sigHex = hexEncode(OTA_TEST_SIG, 64);
  handleConfigCommand(String(("OTA_BEGIN 1024 " + sigHex).c_str()), true);
  assert(mockChar.value == "OTA_READY");

  // Advance time by 10s -> still within 15s chunk timeout
  advanceMillis(10000);
  processOtaTimeout();
  assert(mockChar.value == "OTA_READY");

  // Advance time by another 6s (total 16s without chunk) -> chunk timeout triggers abort
  advanceMillis(6000);
  processOtaTimeout();
  assert(mockChar.value == "OTA_ERR:TIMEOUT");
}

TEST(test_ota_rejected_outside_config_mode) {
  resetState();
  isConfigMode = false;
  mockChar.value = "";
  mockChar.notifications.clear();

  std::string sigHex = hexEncode(OTA_TEST_SIG, 64);
  handleConfigCommand(String(("OTA_BEGIN 1024 " + sigHex).c_str()), true);
  assert(mockChar.value.rfind("OTA_ERR:NOT_CONFIG_MODE", 0) == 0);
}

TEST(test_ota_16_chunk_acknowledgement_boundary) {
  resetState();
  isConfigMode = true;
  mockChar.value = "";
  mockChar.notifications.clear();

  // 17 chunks of 100 bytes = 1700 bytes
  std::string sigHex = hexEncode(OTA_TEST_SIG, 64);
  handleConfigCommand(String(("OTA_BEGIN 1700 " + sigHex).c_str()), true);
  assert(mockChar.value == "OTA_READY");
  mockChar.notifications.clear();

  // Send chunks 0 to 14 (15 chunks) -> no ACK yet
  uint8_t chunk[102];
  memset(chunk + 2, 0x11, 100);
  for (uint16_t seq = 0; seq < 15; seq++) {
    chunk[0] = (uint8_t)(seq & 0xFF);
    chunk[1] = (uint8_t)((seq >> 8) & 0xFF);
    handleOtaChunk(chunk, sizeof(chunk));
    assert(mockChar.notifications.empty());
  }

  // Send chunk 15 (16th chunk) -> triggers OTA_ACK:15:1600
  chunk[0] = 15;
  chunk[1] = 0;
  handleOtaChunk(chunk, sizeof(chunk));
  assert(mockChar.notifications.size() == 1);
  assert(mockChar.notifications[0] == "OTA_ACK:15:1600");
  mockChar.notifications.clear();

  // Send chunk 16 (17th chunk, final chunk) -> triggers OTA_ACK:16:1700 because written == expected
  chunk[0] = 16;
  chunk[1] = 0;
  handleOtaChunk(chunk, sizeof(chunk));
  assert(mockChar.notifications.size() == 1);
  assert(mockChar.notifications[0] == "OTA_ACK:16:1700");
}

TEST(test_ota_blocks_non_ota_commands) {
  resetState();
  isConfigMode = true;
  mockChar.value = "";
  mockChar.notifications.clear();

  std::string sigHex = hexEncode(OTA_TEST_SIG, 64);
  handleConfigCommand(String(("OTA_BEGIN 1024 " + sigHex).c_str()), true);
  assert(mockChar.value == "OTA_READY");

  // Non-OTA command during OTA should be rejected
  handleConfigCommand("GET_CONFIG", true);
  assert(mockChar.value == "ERR BUSY OTA_IN_PROGRESS");

  handleConfigCommand("SET_NAME TestDactyl", true);
  assert(mockChar.value == "ERR BUSY OTA_IN_PROGRESS");

  // OTA_ABORT is allowed
  handleConfigCommand("OTA_ABORT", true);
  assert(mockChar.value == "OTA_ABORTED");

  // After abort, normal commands work again
  handleConfigCommand("GET_CONFIG", true);
  assert(mockChar.value != "ERR BUSY OTA_IN_PROGRESS");
}

// -----------------------------------------------------------------------------
// GET_DIAG: Reset-Grund, Laufzeit, Heap und längster loop()-Durchlauf
// -----------------------------------------------------------------------------
TEST(test_get_diag_json_and_reset_reason_mapping) {
  resetState();
  struct { esp_reset_reason_t r; const char* name; } expected[] = {
    {ESP_RST_UNKNOWN, "unknown"}, {ESP_RST_POWERON, "power_on"}, {ESP_RST_EXT, "external"},
    {ESP_RST_SW, "software"}, {ESP_RST_PANIC, "panic"}, {ESP_RST_INT_WDT, "int_wdt"},
    {ESP_RST_TASK_WDT, "task_wdt"}, {ESP_RST_WDT, "wdt"}, {ESP_RST_DEEPSLEEP, "deep_sleep"},
    {ESP_RST_BROWNOUT, "brownout"}, {ESP_RST_SDIO, "sdio"}, {ESP_RST_USB, "usb"},
    {ESP_RST_JTAG, "jtag"}, {ESP_RST_EFUSE, "efuse"}, {ESP_RST_PWR_GLITCH, "pwr_glitch"},
    {ESP_RST_CPU_LOCKUP, "cpu_lockup"},
  };
  for (auto& e : expected) assert(std::string(resetReasonName(e.r)) == e.name);
  // Unbekannter Zahlenwert: sicherer Name, kein JSON-Bruch
  assert(std::string(resetReasonName((esp_reset_reason_t)99)) == "unknown");

  assert(buildDiagLine(ESP_RST_TASK_WDT, 12, 3, 4, 5).c_str() == std::string(
    "DIAG:{\"reset\":\"task_wdt\",\"uptime_s\":12,\"heap_free\":3,\"heap_min\":4,\"loop_max_us\":5}"));
  // Größte Werte passen in den Puffer und bleiben gültig abgeschlossen
  std::string big = buildDiagLine(ESP_RST_CPU_LOCKUP, 4294967295u, 4294967295u, 4294967295u, 4294967295u).c_str();
  assert(big.size() < 159 && big.back() == '}' && big.find("\"loop_max_us\":4294967295}") != std::string::npos);

  // Linke Hälfte: Warteschlangenwerte am Ende; ohne Angabe bleibt die Zeile des Masters unverändert
  assert(buildDiagLine(ESP_RST_TASK_WDT, 12, 3, 4, 5, true, 64, 1).c_str() == std::string(
    "DIAG:{\"reset\":\"task_wdt\",\"uptime_s\":12,\"heap_free\":3,\"heap_min\":4,\"loop_max_us\":5,\"sq_max\":64,\"sq_drop\":1}"));
  std::string bigQ = buildDiagLine(ESP_RST_CPU_LOCKUP, 4294967295u, 4294967295u, 4294967295u, 4294967295u, true, 4294967295u, 4294967295u).c_str();
  assert(bigQ.size() < 223 && bigQ.back() == '}' && bigQ.find("\"sq_drop\":4294967295}") != std::string::npos);

  // Befehl über USB-Serial
  diagBootReason = ESP_RST_BROWNOUT;
  diagLoopMaxUs = 0;
  diagNoteLoopUs(700);
  diagNoteLoopUs(200);                      // kleinerer Wert senkt das Maximum nicht
  _mock_heap_free = 111; _mock_heap_min = 99;
  testSqMax = 64; testSqDrop = 1;
  setMillis(5000);
  mockChar.notifications.clear();
  handleConfigCommand("GET_DIAG", false);
  // Das Makro DIAG_SEND_QUEUE_* (nur die linke Hälfte) hängt die Warteschlangenwerte an
  assert(mockChar.value == "DIAG:{\"reset\":\"brownout\",\"uptime_s\":5,\"heap_free\":111,\"heap_min\":99,\"loop_max_us\":700,\"sq_max\":64,\"sq_drop\":1,\"tx_fail\":0,\"tx_retry\":0,\"tx_ok\":0,\"nvs_used\":120,\"nvs_free\":480}");
  // Ohne Messwert (nvs_get_stats schlägt fehl) fehlen beide NVS-Felder
  testNvsOk = false;
  handleConfigCommand("GET_DIAG", false);
  assert(mockChar.value.find("nvs_") == std::string::npos && mockChar.value.back() == '}');
  testNvsOk = true;
}

TEST(test_diag_line_send_results_and_min_fw_version) {
  // tx_fail, tx_retry und tx_ok stehen nach sq_drop und vor den NVS-Feldern
  assert(buildDiagLine(ESP_RST_TASK_WDT, 12, 3, 4, 5, true, 64, 1, false, 0, 0, true, 3, 3, 1).c_str() == std::string(
    "DIAG:{\"reset\":\"task_wdt\",\"uptime_s\":12,\"heap_free\":3,\"heap_min\":4,\"loop_max_us\":5,\"sq_max\":64,\"sq_drop\":1,\"tx_fail\":3,\"tx_retry\":3,\"tx_ok\":1}"));
  // Längste Zeile mit allen Feldern bleibt abgeschlossen und unter 512 Byte
  std::string all = buildDiagLine(ESP_RST_CPU_LOCKUP, 4294967295u, 4294967295u, 4294967295u, 4294967295u, true, 4294967295u, 4294967295u,
                                  true, 4294967295u, 4294967295u, true, 4294967295u, 4294967295u, 4294967295u).c_str();
  // Genaue Länge: eine abgeschnittene Zeile (Puffer 384 Byte) fiele kürzer aus
  assert(all.size() == 266 && all.back() == '}' && all.find("\"nvs_free\":4294967295}") != std::string::npos);
  // Befehl: das Makro DIAG_SEND_TX_* hängt die Werte an
  testSqMax = 64; testSqDrop = 1; testTxFail = 3; testTxRetry = 3; testTxOk = 1;
  mockChar.notifications.clear();
  handleConfigCommand("GET_DIAG", false);
  assert(mockChar.value.find("\"sq_drop\":1,\"tx_fail\":3,\"tx_retry\":3,\"tx_ok\":1,\"nvs_used\"") != std::string::npos);
  testTxFail = testTxRetry = testTxOk = 0;
  testSqMax = 0; testSqDrop = 0;
  assert(DACTYL_FW_VERSION >= 68);
}

TEST(test_diag_line_nvs_fill_level) {
  // Reihenfolge der Felder: Warteschlange der linken Hälfte, danach NVS
  assert(buildDiagLine(ESP_RST_TASK_WDT, 12, 3, 4, 5, false, 0, 0, true, 100, 500).c_str() == std::string(
    "DIAG:{\"reset\":\"task_wdt\",\"uptime_s\":12,\"heap_free\":3,\"heap_min\":4,\"loop_max_us\":5,\"nvs_used\":100,\"nvs_free\":500}"));
  assert(buildDiagLine(ESP_RST_TASK_WDT, 12, 3, 4, 5, true, 64, 1, true, 100, 500).c_str() == std::string(
    "DIAG:{\"reset\":\"task_wdt\",\"uptime_s\":12,\"heap_free\":3,\"heap_min\":4,\"loop_max_us\":5,\"sq_max\":64,\"sq_drop\":1,\"nvs_used\":100,\"nvs_free\":500}"));
  // Längste Zeile mit allen Feldern: abgeschlossen, mit beiden NVS-Feldern und weit unter 512 Byte
  std::string all = buildDiagLine(ESP_RST_CPU_LOCKUP, 4294967295u, 4294967295u, 4294967295u, 4294967295u, true, 4294967295u, 4294967295u,
                                  true, 4294967295u, 4294967295u).c_str();
  assert(all.size() < 319 && all.size() < 512 && all.back() == '}' && all.find("\"nvs_free\":4294967295}") != std::string::npos);
  assert(all.find("\"sq_drop\":4294967295,\"nvs_used\":4294967295") != std::string::npos);
  // Die Zeile über BLE bleibt unter dem Limit von 512 Byte
  testSqMax = 4294967295u; testSqDrop = 4294967295u; testNvsUsed = 4294967295u; testNvsFree = 4294967295u;
  mockChar.notifications.clear();
  handleConfigCommand("GET_DIAG", false);
  assert(mockChar.value.size() < 512 && mockChar.value.find("\"nvs_used\":4294967295,\"nvs_free\":4294967295}") != std::string::npos);
  testSqMax = 0; testSqDrop = 0; testNvsUsed = 120; testNvsFree = 480;
  assert(DACTYL_FW_VERSION >= 67);
}

TEST(test_get_diag_ble_rejected_in_keyboard_mode) {
  resetState();
  isConfigMode = false;
  mockChar.notifications.clear();
  mockChar.value.clear();
  handleConfigCommand("GET_DIAG", true);
  assert(mockChar.notifications.size() == 1);
  assert(mockChar.value == "ERR FORBIDDEN GET_DIAG");
  // Config-Modus: über BLE erlaubt
  isConfigMode = true;
  handleConfigCommand("GET_DIAG", true);
  assert(mockChar.value.rfind("DIAG:{", 0) == 0);
  isConfigMode = false;
}

#include "test_logic_main.h"
