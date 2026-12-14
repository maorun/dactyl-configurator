#pragma once
/*
 * DactylConfigNotify.h — Config-Mode-Countdown, Benachrichtigungen, GET_CONFIG-Hilfen und Diagnose-Zeile (GET_DIAG).
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

// -----------------------------------------------------------------------------
// Konfigurations-Benachrichtigungen & Befehle (USB-Serial und BLE GATT)
// -----------------------------------------------------------------------------
// Config-Mode-Countdown: Restzeit bis zum automatischen Ende (3 Min ohne Aktivität).
// "CONFIG_LEFT:<Sekunden>" geht nur im Config-Modus über Serial und die Config-Characteristic.
#define CONFIG_MODE_TIMEOUT_MS 180000UL
#define CONFIG_COUNTDOWN_PERIOD_MS 15000UL

static unsigned long configCountdownNextMs = 0;
static unsigned long configCountdownLastMs = 0;
static bool configCountdownSentOnce = false;
// Nach einer OK-Antwort höchstens eine Zeile je Sekunde: eine Sync-Folge verdoppelt sonst die Notifications
#define CONFIG_COUNTDOWN_AFTER_OK_MIN_MS 1000UL

// Restsekunden (abgerundet, 0..180) bei der letzten Aktivität lastActivity und der Zeit now
static inline uint16_t configCountdownSeconds(unsigned long now, unsigned long lastActivity) {
  unsigned long elapsed = now - lastActivity;
  if (elapsed >= CONFIG_MODE_TIMEOUT_MS) return 0;
  return (uint16_t)((CONFIG_MODE_TIMEOUT_MS - elapsed) / 1000UL);
}

void sendConfigNotification(String msg, bool addDelay);

void sendConfigCountdown() {
  if (!isConfigMode) return;
  unsigned long now = millis();
  configCountdownNextMs = now + CONFIG_COUNTDOWN_PERIOD_MS;
  configCountdownLastMs = now;
  configCountdownSentOnce = true;
  sendConfigNotification("CONFIG_LEFT:" + String(configCountdownSeconds(now, lastActivityTime)), false);
}

// Beim Eintritt in den Config-Modus: die erste Zeile ist sofort fällig
void configCountdownReset(unsigned long now) {
  configCountdownNextMs = now;
  configCountdownSentOnce = false;
}

// Aus loop() im Config-Modus: sendet die Zeile alle 15 s
void configCountdownTick(unsigned long now) {
  if (!isConfigMode) return;
  if ((long)(now - configCountdownNextMs) < 0) return;
  // Wie jeder Befehlspfad unter configMutex: der BLE-Task schreibt dieselbe Characteristic. Bei Besetzung
  // bleibt die Zeile fällig und der nächste loop()-Durchlauf versucht es erneut.
  if (configMutex && xSemaphoreTake(configMutex, 0) != pdTRUE) return;
  sendConfigCountdown();
  if (configMutex) xSemaphoreGive(configMutex);
}

void sendConfigNotification(String msg, bool addDelay) {
  // Der Countdown existiert nur im Config-Modus (nie im Tastaturmodus, auch nicht über USB-Serial)
  if (!isConfigMode && msg.startsWith("CONFIG_LEFT:")) return;
  Serial.println(msg);
  if (pConfigCharacteristic) {
    // Im normalen Mac-Tastaturmodus keine Tastendrücke über BLE-Notifications senden (Keylogger-Schutz)
    if (!isConfigMode && (msg.startsWith("KEY_PRESS") || msg.startsWith("KEY_RELEASE"))) {
      return;
    }
    pConfigCharacteristic->setValue(msg.c_str());
    pConfigCharacteristic->notify();
    if (addDelay) {
      delay(15);
    }
  }
  // Nach jeder OK-Antwort die Restzeit mitsenden (die Antwort hat den Timer gerade neu gestartet)
  if (isConfigMode && msg.startsWith("OK ") &&
      (!configCountdownSentOnce || millis() - configCountdownLastMs >= CONFIG_COUNTDOWN_AFTER_OK_MIN_MS)) {
    sendConfigCountdown();
  }
}

// Bereinigt Namen für NVS, C++-Codegen und JSON-Ausgabe
String sanitizeConfigName(String name) {
  name.replace("\"", "");
  name.replace("\\", "");
  name.trim();
  if (name.length() > 31) name = name.substring(0, 31);
  return name;
}

void sendMatrixData(const char* prefix, uint16_t (*matrix)[NUM_ROWS][NUM_COLS], int l) {
  String out = String(prefix) + "{\"l\":" + String(l) + ",\"k\":[";
  for (int r = 0; r < NUM_ROWS; r++) {
    out += "[";
    for (int c = 0; c < NUM_COLS; c++) {
      out += String(matrix[l][r][c]);
      if (c < NUM_COLS - 1) out += ",";
    }
    out += "]";
    if (r < NUM_ROWS - 1) out += ",";
  }
  out += "]}";
  sendConfigNotification(out, true);
}

// GET_CONFIG: Combos, Tastenpaare und Makros in kurzen Blöcken (je Zeile höchstens ~150 Zeichen, damit sie in eine
// BLE-Benachrichtigung bei kleiner MTU passt). Jede Liste beginnt mit ..._COUNT:<n>; ..._DATA trägt den Offset "o".
// Ein Makro sendet "n" (Schrittzahl) in jedem Block; ein leeres Makro sendet einen Block ohne Schritte.
#define GET_CONFIG_COMBOS_PER_LINE 3
#define GET_CONFIG_PAIRS_PER_LINE  8
#define GET_CONFIG_OVERRIDES_PER_LINE 6
#define GET_CONFIG_LEADER_PER_LINE 4
#define GET_CONFIG_ALTREP_PER_LINE 8
#define GET_CONFIG_STEPS_PER_LINE  8
void sendCombosPairsMacros() {
  sendConfigNotification("COMBO_COUNT:" + String(numCombos), true);
  for (int o = 0; o < numCombos; o += GET_CONFIG_COMBOS_PER_LINE) {
    String out = "COMBO_DATA:{\"o\":" + String(o) + ",\"e\":[";
    for (int i = o; i < numCombos && i < o + GET_CONFIG_COMBOS_PER_LINE; i++) {
      const KeyCombo &cb = userCombos[i];
      out += String(i > o ? "," : "") + "[" + cb.r1 + "," + cb.c1 + "," + cb.r2 + "," + cb.c2 + "," + cb.behavior + "," + cb.action + "," + cb.layerMask;
      // Dritte Taste und Fenster nur bei einer Combo, die sie nutzt: alle anderen Einträge bleiben bei sieben Werten
      if (comboHasThirdKey(i) || cb.windowMs || comboIsBilateral(i)) out += String(",") + cb.r3 + "," + cb.c3 + "," + cb.windowMs;
      // Hälften-Combo: dazu je Taste die Hälfte (1 = links), nur dann zwölf Werte
      if (comboIsBilateral(i)) out += String(",") + ((cb.sideFlags & COMBO_SIDE_KEY1_LEFT) ? 1 : 0) + "," + ((cb.sideFlags & COMBO_SIDE_KEY2_LEFT) ? 1 : 0);
      out += "]";
    }
    sendConfigNotification(out + "]}", true);
  }
  sendConfigNotification("PAIR_COUNT:" + String(numKeyPairs), true);
  for (int o = 0; o < numKeyPairs; o += GET_CONFIG_PAIRS_PER_LINE) {
    String out = "PAIR_DATA:{\"o\":" + String(o) + ",\"e\":[";
    for (int i = o; i < numKeyPairs && i < o + GET_CONFIG_PAIRS_PER_LINE; i++) {
      out += String(i > o ? "," : "") + "[" + userKeyPairs[i].first + "," + userKeyPairs[i].second + "]";
    }
    sendConfigNotification(out + "]}", true);
  }
#ifdef DACTYL_KEY_OVERRIDES
  sendConfigNotification("OVERRIDE_COUNT:" + String(numKeyOverrides), true);
  for (int o = 0; o < numKeyOverrides; o += GET_CONFIG_OVERRIDES_PER_LINE) {
    String out = "OVERRIDE_DATA:{\"o\":" + String(o) + ",\"e\":[";
    for (int i = o; i < numKeyOverrides && i < o + GET_CONFIG_OVERRIDES_PER_LINE; i++) {
      out += String(i > o ? "," : "") + "[" + userKeyOverrides[i].mods + "," + userKeyOverrides[i].key + "," + userKeyOverrides[i].replacement + "," + userKeyOverrides[i].layerMask + "]";
    }
    sendConfigNotification(out + "]}", true);
  }
#endif
  sendConfigNotification("LEADER_COUNT:" + String(numLeaderSeqs), true);
  for (int o = 0; o < numLeaderSeqs; o += GET_CONFIG_LEADER_PER_LINE) {
    String out = "LEADER_DATA:{\"o\":" + String(o) + ",\"e\":[";
    for (int i = o; i < numLeaderSeqs && i < o + GET_CONFIG_LEADER_PER_LINE; i++) {
      const LeaderSeq &ls = userLeaderSeqs[i];
      out += String(i > o ? "," : "") + "[" + ls.action;
      for (int k = 0; k < LEADER_MAX_KEYS; k++) out += String(",") + ls.keys[k];
      out += "]";
    }
    sendConfigNotification(out + "]}", true);
  }
  sendConfigNotification("ALTREP_COUNT:" + String(numAltRepeats), true);
  for (int o = 0; o < numAltRepeats; o += GET_CONFIG_ALTREP_PER_LINE) {
    String out = "ALTREP_DATA:{\"o\":" + String(o) + ",\"e\":[";
    for (int i = o; i < numAltRepeats && i < o + GET_CONFIG_ALTREP_PER_LINE; i++) {
      out += String(i > o ? "," : "") + "[" + userAltRepeats[i].key + "," + userAltRepeats[i].alt + "]";
    }
    sendConfigNotification(out + "]}", true);
  }
  sendConfigNotification("MACRO_COUNT:" + String(numMacros), true);
  for (int i = 0; i < numMacros; i++) {
    int n = macroLengths[i];
    for (int o = 0; o == 0 || o < n; o += GET_CONFIG_STEPS_PER_LINE) {
      String out = "MACRO_DATA:{\"i\":" + String(i) + ",\"n\":" + String(n) + ",\"o\":" + String(o) + (userMacroRepeat[i] ? ",\"r\":1" : "") + ",\"s\":[";
      for (int j = o; j < n && j < o + GET_CONFIG_STEPS_PER_LINE; j++) {
        const MacroStep &st = userMacros[i][j];
        out += String(j > o ? "," : "") + "[" + st.type + "," + st.code + "," + st.ms + "]";
      }
      sendConfigNotification(out + "]}", true);
    }
  }
}

// Parst "<CMD> l r c tap [hold [dtap]]". Fehlende Werte werden auf 0 gesetzt, überzählige abgelehnt.
// fmt endet mit " %c", damit ein siebter Wert erkannt wird.
bool parseKeyCommand(const String &cmd, const char *fmt, int &l, int &r, int &c, int &tap, int &hold, int &dtap) {
  hold = 0;
  dtap = 0;
  char extra;
  int n = sscanf(cmd.c_str(), fmt, &l, &r, &c, &tap, &hold, &dtap, &extra);
  if (n < 4 || n > 6) return false;
  return l >= 0 && l < NUM_LAYERS && r >= 0 && r < NUM_ROWS && c >= 0 && c < NUM_COLS &&
         tap >= 0 && tap <= 0xFFFF && hold >= 0 && hold <= 0xFFFF && dtap >= 0 && dtap <= 0xFFFF;
}

// -----------------------------------------------------------------------------
// Diagnose (GET_DIAG)
// -----------------------------------------------------------------------------
// Reset-Grund des letzten Starts; das Setup setzt ihn aus esp_reset_reason()
static volatile esp_reset_reason_t diagBootReason = ESP_RST_UNKNOWN;
// Längster loop()-Durchlauf seit dem Start in Mikrosekunden, ohne das absichtliche delay() am Ende
// (ein Schreiber: loop(); der BLE-Task liest nur)
static volatile uint32_t diagLoopMaxUs = 0;

void diagNoteLoopUs(uint32_t us) {
  if (us > diagLoopMaxUs) diagLoopMaxUs = us;
}

// Reiner Name des Reset-Grunds (JSON-sicher). Die App wertet die Namen "power_on", "deep_sleep" und
// "software" als normal; jeder andere Name erhält eine Markierung.
const char* resetReasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "power_on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT: return "wdt";
    case ESP_RST_DEEPSLEEP: return "deep_sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    case ESP_RST_USB: return "usb";
    case ESP_RST_JTAG: return "jtag";
    case ESP_RST_EFUSE: return "efuse";
    case ESP_RST_PWR_GLITCH: return "pwr_glitch";
    case ESP_RST_CPU_LOCKUP: return "cpu_lockup";
    default: return "unknown";
  }
}

// DIAG:{"reset":"<Grund>","uptime_s":n,"heap_free":n,"heap_min":n,"loop_max_us":n[,"sq_max":n,"sq_drop":n,"tx_fail":n,"tx_retry":n,"tx_ok":n][,"nvs_used":n,"nvs_free":n]}
// sq_max und sq_drop (Sendewarteschlange) meldet nur die linke Hälfte (DIAG_SEND_QUEUE_MAX / DIAG_SEND_QUEUE_DROPPED).
// tx_fail, tx_retry und tx_ok (Sendeergebnisse) stehen direkt nach sq_drop und kommen ebenfalls nur von der linken Hälfte
// (DIAG_SEND_TX_FAIL / DIAG_SEND_TX_RETRY / DIAG_SEND_TX_OK).
// nvs_used und nvs_free (NVS-Einträge à 32 Byte) melden beide Hälften (DIAG_NVS_STATS); ohne Messwert fehlen beide Felder.
// Längste Zeile: unter 384 Byte (Puffer), weit unter dem Limit von 512 Byte einer BLE-Antwort.
String buildDiagLine(esp_reset_reason_t reason, uint32_t uptimeS, uint32_t heapFree, uint32_t heapMin, uint32_t loopMaxUs,
                     bool withQueue = false, uint32_t sqMax = 0, uint32_t sqDrop = 0,
                     bool withNvs = false, uint32_t nvsUsed = 0, uint32_t nvsFree = 0,
                     bool withTx = false, uint32_t txFail = 0, uint32_t txRetry = 0, uint32_t txOk = 0) {
  char buf[384];
  int n = snprintf(buf, sizeof(buf), "DIAG:{\"reset\":\"%s\",\"uptime_s\":%lu,\"heap_free\":%lu,\"heap_min\":%lu,\"loop_max_us\":%lu",
    resetReasonName(reason), (unsigned long)uptimeS, (unsigned long)heapFree, (unsigned long)heapMin, (unsigned long)loopMaxUs);
  if (withQueue) n += snprintf(buf + n, sizeof(buf) - n, ",\"sq_max\":%lu,\"sq_drop\":%lu", (unsigned long)sqMax, (unsigned long)sqDrop);
  if (withTx) n += snprintf(buf + n, sizeof(buf) - n, ",\"tx_fail\":%lu,\"tx_retry\":%lu,\"tx_ok\":%lu", (unsigned long)txFail, (unsigned long)txRetry, (unsigned long)txOk);
  if (withNvs) n += snprintf(buf + n, sizeof(buf) - n, ",\"nvs_used\":%lu,\"nvs_free\":%lu", (unsigned long)nvsUsed, (unsigned long)nvsFree);
  snprintf(buf + n, sizeof(buf) - n, "}");
  return String(buf);
}
