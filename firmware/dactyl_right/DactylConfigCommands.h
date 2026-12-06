#pragma once
/*
 * =============================================================================
 * Dactyl Firmware — Konfigurationsbefehle (Parser, Tabelle, Handler)
 * =============================================================================
 * Wird von DactylLogic.h an der Stelle des früheren handleConfigCommand() eingebunden und ist
 * nicht eigenständig übersetzbar: Zustand, Speicherfunktionen und sendConfigNotification()
 * stammen aus DactylLogic.h.
 *
 * Aufbau:
 *   - Jeder Befehl hat einen Handler cfgCmd_<NAME>(String &cmd, bool fromBle).
 *   - CONFIG_COMMANDS[] ordnet Befehlstext, Vergleichsart, Handler und Quellregel zu.
 *     Die Reihenfolge der Tabelle ist die Reihenfolge der Prüfung; der erste Treffer gewinnt.
 *   - usbOnly = true: Über BLE antwortet der Parser "ERR FORBIDDEN <denyName>" und ruft den Handler nicht auf.
 *   - Im Tastaturmodus lässt der Parser über BLE nur GET_INFO zu (vor der Tabelle).
 *   - Neue Befehle hängen die Handler-Funktion und eine Tabellenzeile an; der Parser ändert sich nicht.
 *   - Die Zeilen von GET_CONFIG stehen unverändert im Handler cfgCmd_GET_NAMES.
 * =============================================================================
 */

enum ConfigCommandMatch : uint8_t {
  CFG_MATCH_EXACT = 0,   // cmd == name
  CFG_MATCH_PREFIX = 1,  // cmd beginnt mit name (name endet meist mit einem Leerzeichen)
  CFG_MATCH_WORD = 2     // cmd == name oder cmd beginnt mit name + " " (Argumente optional)
};

typedef void (*ConfigCommandHandler)(String &cmd, bool fromBle);

struct ConfigCommandEntry {
  const char *name;
  ConfigCommandMatch match;
  ConfigCommandHandler handler;
  bool usbOnly;            // true: BLE wird mit "ERR FORBIDDEN <denyName>" abgelehnt
  const char *denyName;    // Name in der Ablehnung, nur bei usbOnly
};

// Test-Hook: zählt jeden Handleraufruf des Parsers (4 Byte RAM, ein Inkrement je Befehl).
// Nur die Unit-Tests lesen ihn, um zu prüfen, dass abgelehnte Befehle keinen Handler erreichen.
static uint32_t configCommandDispatchCount = 0;

// Name in der Ablehnung "ERR FORBIDDEN <name>": denyName, ohne denyName der Befehlsname
static const char *configCommandDenyName(const ConfigCommandEntry &e) {
  return e.denyName ? e.denyName : e.name;
}

static void cfgCmd_OTA_BEGIN([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  if (!isConfigMode) {
    sendConfigNotification("OTA_ERR:NOT_CONFIG_MODE");
  } else {
    int firstSpace = cmd.indexOf(' ', 10);
    if (firstSpace < 0) {
      sendConfigNotification("OTA_ERR:ARGS");
    } else {
      long long sz = cmd.substring(10, firstSpace).toInt();
      if (sz <= 0 || sz > 1900000) {
        sendConfigNotification("OTA_ERR:SIZE_INVALID");
      } else {
        String sigHex = cmd.substring(firstSpace + 1);
        sigHex.trim();
        if (sigHex.length() != 128) {
          sendConfigNotification("OTA_ERR:SIG_FORMAT");
        } else {
          uint8_t sigBytes[64];
          bool hexOk = true;
          for (int i = 0; i < 64; i++) {
            char c1 = sigHex.charAt(i * 2);
            char c2 = sigHex.charAt(i * 2 + 1);
            int v1 = (c1 >= '0' && c1 <= '9') ? (c1 - '0') :
                     (c1 >= 'a' && c1 <= 'f') ? (c1 - 'a' + 10) :
                     (c1 >= 'A' && c1 <= 'F') ? (c1 - 'A' + 10) : -1;
            int v2 = (c2 >= '0' && c2 <= '9') ? (c2 - '0') :
                     (c2 >= 'a' && c2 <= 'f') ? (c2 - 'a' + 10) :
                     (c2 >= 'A' && c2 <= 'F') ? (c2 - 'A' + 10) : -1;
            if (v1 < 0 || v2 < 0) { hexOk = false; break; }
            sigBytes[i] = (uint8_t)((v1 << 4) | v2);
          }
          if (!hexOk) {
            sendConfigNotification("OTA_ERR:SIG_FORMAT");
          } else {
            if (otaInProgress) {
              Update.abort();
              otaInProgress = false;
            }
            if (!Update.begin((size_t)sz, U_FLASH)) {
              sendConfigNotification("OTA_ERR:UPDATE_BEGIN_FAILED");
            } else if (!otaVerifier.init(DACTYL_OTA_PUBLIC_KEY, sigBytes, (size_t)sz)) {
              Update.abort();
              sendConfigNotification("OTA_ERR:VERIFIER_INIT_FAILED");
            } else {
              otaExpectedSize = (size_t)sz;
              otaWrittenBytes = 0;
              otaNextSeq = 0;
              memcpy(otaExpectedSig, sigBytes, 64);
              otaInProgress = true;
              lastOtaChunkTime = millis();
              sendConfigNotification("OTA_READY");
            }
          }
        }
      }
    }
  }
}

static void cfgCmd_OTA_END([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  if (!otaInProgress) {
    sendConfigNotification("OTA_ERR:NOT_IN_PROGRESS");
  } else if (otaWrittenBytes != otaExpectedSize) {
    Update.abort();
    otaInProgress = false;
    sendConfigNotification("OTA_ERR:INCOMPLETE");
  } else if (!otaVerifier.verify()) {
    Update.abort();
    otaInProgress = false;
    sendConfigNotification("OTA_ERR:SIGNATURE_INVALID");
  } else if (!Update.end(true)) {
    otaInProgress = false;
    sendConfigNotification("OTA_ERR:UPDATE_END_FAILED");
  } else {
    otaInProgress = false;
    sendConfigNotification("OTA_OK");
#ifdef ARDUINO
    delay(200);
    ESP.restart();
#endif
  }
}

static void cfgCmd_OTA_ABORT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  if (otaInProgress) {
    Update.abort();
    otaInProgress = false;
  }
  sendConfigNotification("OTA_ABORTED");
}

static void cfgCmd_SET_KEY([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int l, r, c, val, hold, dtap;
  if (parseKeyCommand(cmd, "SET_KEY %d %d %d %d %d %d %c", l, r, c, val, hold, dtap)) {
    KEYMAP[l][r][c] = (uint16_t)val;
    HOLDMAP[l][r][c] = (uint16_t)hold;
    DTAPMAP[l][r][c] = (uint16_t)dtap;
    if (dtap == 0) TTAPMAP[l][r][c] = 0;   // ohne Doppel-Tipp-Aktion bleibt keine verwaiste Dreifach-Tipp-Aktion
    if (saveKeymapToNVS()) {
      sendConfigNotification("OK SET_KEY " + String(l) + " " + String(r) + " " + String(c) + " " + String(val) + " " + String(hold) + " " + String(dtap));
    } else {
      sendConfigNotification("ERR NVS SET_KEY");
    }
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_K([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // Schnelles RAM-Update für Batch-Sync (NVS wird am Ende einmalig mit SAVE_NVS geschrieben)
  int l, r, c, val, hold, dtap;
  if (parseKeyCommand(cmd, "SET_K %d %d %d %d %d %d %c", l, r, c, val, hold, dtap)) {
    KEYMAP[l][r][c] = (uint16_t)val;
    HOLDMAP[l][r][c] = (uint16_t)hold;
    DTAPMAP[l][r][c] = (uint16_t)dtap;
    if (dtap == 0) TTAPMAP[l][r][c] = 0;   // ohne Doppel-Tipp-Aktion bleibt keine verwaiste Dreifach-Tipp-Aktion
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_TTAPS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // RAM: alle Dreifach-Tipp-Aktionen löschen (der volle Sync sendet danach SET_KTT je Taste, SAVE_NVS speichert)
  memset(TTAPMAP, 0, sizeof(TTAPMAP));
  sendConfigNotification("OK CLEAR_TTAPS");
}

static void cfgCmd_SET_KTT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // "SET_KTT <l> <r> <c> <code>": Dreifach-Tipp-Aktion einer Taste (RAM, wie SET_K ohne OK; 0 = keine, sonst ein
  // Aktionscode 0..0xFFFF). Sie wirkt nur mit Tap- und Doppel-Tipp-Aktion. SAVE_NVS schreibt sie.
  int l, r, c, code;
  char extra;
  if (sscanf(cmd.c_str(), "SET_KTT %d %d %d %d %c", &l, &r, &c, &code, &extra) == 4 &&
      l >= 0 && l < NUM_LAYERS && r >= 0 && r < NUM_ROWS && c >= 0 && c < NUM_COLS && code >= 0 && code <= 0xFFFF) {
    TTAPMAP[l][r][c] = (uint16_t)code;  // wie SET_K: keine Bestätigung, nur ERR
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_TAP_TERMS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // RAM: alle eigenen Tapping-Terme löschen (der volle Sync sendet danach SET_KT je Taste, SAVE_NVS speichert)
  memset(TAPTERMMAP, 0, sizeof(TAPTERMMAP));
  sendConfigNotification("OK CLEAR_TAP_TERMS");
}

static void cfgCmd_SET_KT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // "SET_KT <l> <r> <c> <ms>": eigener Tapping-Term einer Taste (RAM, wie SET_K ohne OK; 0 = Wert der Hälfte,
  // sonst 100..500). SAVE_NVS schreibt ihn.
  int l, r, c, ms;
  char extra;
  if (sscanf(cmd.c_str(), "SET_KT %d %d %d %d %c", &l, &r, &c, &ms, &extra) == 4 &&
      l >= 0 && l < NUM_LAYERS && r >= 0 && r < NUM_ROWS && c >= 0 && c < NUM_COLS && isValidKeyTapTerm(ms)) {
    TAPTERMMAP[l][r][c] = (uint16_t)ms;  // wie SET_K: keine Bestätigung, nur ERR
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_HOLD_FLAVORS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // RAM: alle eigenen Hold-Tap-Varianten löschen (der volle Sync sendet danach SET_KF je Taste, SAVE_NVS speichert)
  memset(HOLDFLAVORMAP, 0, sizeof(HOLDFLAVORMAP));
  sendConfigNotification("OK CLEAR_HOLD_FLAVORS");
}

static void cfgCmd_SET_KF([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // "SET_KF <l> <r> <c> <f>": eigene Hold-Tap-Variante einer Taste (RAM, wie SET_K ohne OK; 0 = holdTapMode der
  // Hälfte, 1..3 = fester Modus). SAVE_NVS schreibt sie.
  int l, r, c, f;
  char extra;
  if (sscanf(cmd.c_str(), "SET_KF %d %d %d %d %c", &l, &r, &c, &f, &extra) == 4 &&
      l >= 0 && l < NUM_LAYERS && r >= 0 && r < NUM_ROWS && c >= 0 && c < NUM_COLS && isValidKeyHoldFlavor(f)) {
    HOLDFLAVORMAP[l][r][c] = (uint16_t)f;
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_QUICK_TAPS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // RAM: alle eigenen Quick-Tap-Terme löschen (der volle Sync sendet danach SET_KQ je Taste, SAVE_NVS speichert)
  memset(QUICKTAPMAP, 0, sizeof(QUICKTAPMAP));
  sendConfigNotification("OK CLEAR_QUICK_TAPS");
}

static void cfgCmd_SET_KQ([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // "SET_KQ <l> <r> <c> <v>": eigener Quick-Tap-Term einer Taste (RAM, wie SET_K ohne OK; 0 = quickTapMs der
  // Hälfte, 1 = aus, 10..500 = ms). SAVE_NVS schreibt ihn.
  int l, r, c, v;
  char extra;
  if (sscanf(cmd.c_str(), "SET_KQ %d %d %d %d %c", &l, &r, &c, &v, &extra) == 4 &&
      l >= 0 && l < NUM_LAYERS && r >= 0 && r < NUM_ROWS && c >= 0 && c < NUM_COLS && isValidKeyQuickTap(v)) {
    QUICKTAPMAP[l][r][c] = (uint16_t)v;
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SAVE_NVS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveKeymapToNVS() ? "OK SAVE_NVS" : "ERR NVS SAVE_NVS");
}

static void cfgCmd_SET_NAME([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int spaceIdx = cmd.indexOf(' ', 9);
  int l = cmd.substring(9, spaceIdx > 0 ? spaceIdx : 10).toInt();
  String name = sanitizeConfigName(spaceIdx > 0 ? cmd.substring(spaceIdx + 1) : "");
  if (l >= 0 && l < NUM_LAYERS && name.length() > 0) {
    if (saveLayerNameToNVS(l, name)) {
      sendConfigNotification("OK SET_NAME " + String(l) + " " + name);
    } else {
      // Layer-Index mitsenden: die App wartet auf "SET_NAME <l>" (OK und ERR)
      sendConfigNotification("ERR NVS SET_NAME " + String(l));
    }
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_STANDBY([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int t = cmd.substring(12).toInt();
  if (t >= 0 && t <= 120) {
    sendConfigNotification(saveStandbyTimeoutToNVS((uint32_t)t) ? "OK SET_STANDBY " + String(t) : String("ERR NVS SET_STANDBY"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_SLEEP([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int t = cmd.substring(10).toInt();
  if (t >= 0 && t <= 240) {
    sendConfigNotification(saveSleepTimeoutToNVS((uint32_t)t) ? "OK SET_SLEEP " + String(t) : String("ERR NVS SET_SLEEP"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_DEV_NAME([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String name = sanitizeConfigName(cmd.substring(13));
  if (name.length() > 0) {
    sendConfigNotification(saveDeviceNameToNVS(name) ? "OK SET_DEV_NAME " + name : String("ERR NVS SET_DEV_NAME"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_DEBOUNCE([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int d = cmd.substring(13).toInt();
  if (d >= 1 && d <= 50) {
    sendConfigNotification(saveDebounceToNVS((uint8_t)d) ? "OK SET_DEBOUNCE " + String(d) : String("ERR NVS SET_DEBOUNCE"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_COMBO_TIMEOUT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int ct = cmd.substring(18).toInt();
  if (ct >= 10 && ct <= 200) {
    sendConfigNotification(saveComboTimeoutToNVS((uint16_t)ct) ? "OK SET_COMBO_TIMEOUT " + String(ct) : String("ERR NVS SET_COMBO_TIMEOUT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_TAPPING_TERM([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int tt = cmd.substring(17).toInt();
  if (tt >= TAPPING_TERM_MIN_MS && tt <= TAPPING_TERM_MAX_MS) {
    sendConfigNotification(saveTappingTermToNVS((uint16_t)tt) ? "OK SET_TAPPING_TERM " + String(tt) : String("ERR NVS SET_TAPPING_TERM"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_TRI_LAYER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // "SET_TRI_LAYER -" löscht alle Regeln; sonst ein oder zwei Regeln "a b target" (Ebenen 1..7)
  String arg = cmd.substring(14);
  arg.trim();
  uint8_t rules[TRI_LAYER_MAX_RULES * TRI_LAYER_RULE_BYTES];
  int count = 0;
  bool valid = true;
  if (arg != "-") {
    int vals[TRI_LAYER_MAX_RULES * TRI_LAYER_RULE_BYTES + 1];
    int nv = 0;
    int pos = 0;
    while (valid && pos < (int)arg.length()) {
      while (pos < (int)arg.length() && arg.charAt(pos) == ' ') pos++;
      if (pos >= (int)arg.length()) break;
      int end = pos;
      while (end < (int)arg.length() && arg.charAt(end) != ' ') end++;
      String tok = arg.substring(pos, end);
      if (nv >= TRI_LAYER_MAX_RULES * TRI_LAYER_RULE_BYTES || tok.length() != 1 || tok.charAt(0) < '0' || tok.charAt(0) > '9') {
        valid = false;
      } else {
        vals[nv++] = tok.charAt(0) - '0';
      }
      pos = end;
    }
    if (nv == 0 || nv % TRI_LAYER_RULE_BYTES != 0) valid = false;
    for (int i = 0; valid && i + 2 < nv; i += 3) {
      if (!isValidTriLayerRule(vals[i], vals[i + 1], vals[i + 2])) valid = false;
      rules[count * 3] = (uint8_t)vals[i];
      rules[count * 3 + 1] = (uint8_t)vals[i + 1];
      rules[count * 3 + 2] = (uint8_t)vals[i + 2];
      count++;
    }
  }
  if (valid) {
    sendConfigNotification(saveTriLayerToNVS(rules, (uint8_t)count) ? "OK SET_TRI_LAYER " + String(count) : String("ERR NVS SET_TRI_LAYER"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_CHORDAL_HOLD([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(17);
  arg.trim();
  if (arg == "0" || arg == "1") {
    sendConfigNotification(saveChordalHoldToNVS(arg == "1" ? 1 : 0) ? "OK SET_CHORDAL_HOLD " + arg : String("ERR NVS SET_CHORDAL_HOLD"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_CHORDAL_EX([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // "SET_CHORDAL_EX <hex>": ganze Ausnahme-Maske (1..16 Hex-Ziffern, Bit r * NUM_COLS + c); Bits außerhalb der Matrix sind ungültig
  String arg = cmd.substring(15);
  arg.trim();
  bool valid = arg.length() >= 1 && arg.length() <= 16;
  uint64_t mask = 0;
  for (unsigned i = 0; valid && i < arg.length(); i++) {
    char ch = arg.charAt(i);
    int d = (ch >= '0' && ch <= '9') ? ch - '0' : (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10 : (ch >= 'A' && ch <= 'F') ? ch - 'A' + 10 : -1;
    if (d < 0) valid = false; else mask = (mask << 4) | (uint64_t)d;
  }
  if (valid && (mask & ~chordalExValidMask()) == 0) {
    sendConfigNotification(saveChordalExToNVS(mask) ? "OK SET_CHORDAL_EX" : String("ERR NVS SET_CHORDAL_EX"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_ADD_CHORDAL_EX([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int r, c;
  char extra;
  if (sscanf(cmd.c_str(), "ADD_CHORDAL_EX %d %d %c", &r, &c, &extra) == 2 && r >= 0 && r < NUM_ROWS && c >= 0 && c < NUM_COLS) {
    sendConfigNotification(saveChordalExToNVS(chordalHoldExclusions | chordalExBit(r, c)) ? "OK ADD_CHORDAL_EX" : String("ERR NVS ADD_CHORDAL_EX"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_CHORDAL_EX([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveChordalExToNVS(0) ? "OK CLEAR_CHORDAL_EX" : String("ERR NVS CLEAR_CHORDAL_EX"));
}

static void cfgCmd_SET_DEBOUNCE_MODE([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(18);
  arg.trim();
  if (arg == "0" || arg == "1") {
    sendConfigNotification(saveDebounceModeToNVS(arg == "1" ? 1 : 0) ? "OK SET_DEBOUNCE_MODE " + arg : String("ERR NVS SET_DEBOUNCE_MODE"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_RETRO_TAP([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(14);
  arg.trim();
  if (arg == "0" || arg == "1") {
    sendConfigNotification(saveRetroTapToNVS(arg == "1" ? 1 : 0) ? "OK SET_RETRO_TAP " + arg : String("ERR NVS SET_RETRO_TAP"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_NUM_WORD_LAYER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(19);
  arg.trim();
  if (arg.length() == 1 && arg.charAt(0) >= '0' && arg.charAt(0) <= '7') {
    sendConfigNotification(saveNumWordLayerToNVS((uint8_t)(arg.charAt(0) - '0')) ? "OK SET_NUM_WORD_LAYER " + arg : String("ERR NVS SET_NUM_WORD_LAYER"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_AUTO_MOUSE_LAYER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(21);
  arg.trim();
  bool off = arg == "255";
  if (off || (arg.length() == 1 && arg.charAt(0) >= '0' && arg.charAt(0) <= '7')) {
    uint8_t layer = off ? (uint8_t)AUTO_MOUSE_LAYER_OFF : (uint8_t)(arg.charAt(0) - '0');
    sendConfigNotification(saveAutoMouseLayerToNVS(layer) ? "OK SET_AUTO_MOUSE_LAYER " + arg : String("ERR NVS SET_AUTO_MOUSE_LAYER"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_MOUSE_TIMEOUT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int ms = cmd.substring(18).toInt();
  String arg = cmd.substring(18);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 4;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && ms >= MOUSE_TIMEOUT_MIN_MS && ms <= MOUSE_TIMEOUT_MAX_MS) {
    sendConfigNotification(saveMouseTimeoutToNVS((uint16_t)ms) ? "OK SET_MOUSE_TIMEOUT " + String(ms) : String("ERR NVS SET_MOUSE_TIMEOUT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_MOUSE_MAX_STEP([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(19);
  arg.trim();
  int step = arg.toInt();
  bool digits = arg.length() > 0 && arg.length() <= 2;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && step >= MOUSE_MAX_STEP_MIN && step <= MOUSE_MAX_STEP_MAX) {
    sendConfigNotification(saveMouseMaxStepToNVS((uint8_t)step) ? "OK SET_MOUSE_MAX_STEP " + String(step) : String("ERR NVS SET_MOUSE_MAX_STEP"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_MOUSE_ACCEL([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(16);
  arg.trim();
  int ms = arg.toInt();
  bool digits = arg.length() > 0 && arg.length() <= 3;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && ms >= MOUSE_ACCEL_MIN_MS && ms <= MOUSE_ACCEL_MAX_MS) {
    sendConfigNotification(saveMouseAccelToNVS((uint16_t)ms) ? "OK SET_MOUSE_ACCEL " + String(ms) : String("ERR NVS SET_MOUSE_ACCEL"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_BOOT_LAYER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(15);
  arg.trim();
  if (arg.length() == 1 && arg.charAt(0) >= '0' && arg.charAt(0) <= '7') {
    sendConfigNotification(saveBootLayerToNVS((uint8_t)(arg.charAt(0) - '0')) ? "OK SET_BOOT_LAYER " + arg : String("ERR NVS SET_BOOT_LAYER"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_AUTO_SHIFT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(15);
  arg.trim();
  if (arg.length() == 1 && arg.charAt(0) >= '0' && arg.charAt(0) <= '0' + AUTO_SHIFT_MAX_MODE) {
    sendConfigNotification(saveAutoShiftToNVS((uint8_t)(arg.charAt(0) - '0')) ? "OK SET_AUTO_SHIFT " + arg : String("ERR NVS SET_AUTO_SHIFT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_AUTO_SHIFT_TERM([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(20);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 3;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  int am = digits ? arg.toInt() : -1;
  if (digits && am >= AUTO_SHIFT_MIN_MS && am <= AUTO_SHIFT_MAX_MS) {
    sendConfigNotification(saveAutoShiftMsToNVS((uint16_t)am) ? "OK SET_AUTO_SHIFT_TERM " + String(am) : String("ERR NVS SET_AUTO_SHIFT_TERM"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_QUICK_TAP([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int qt = cmd.substring(14).toInt();
  String arg = cmd.substring(14);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 3;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && qt >= 0 && qt <= QUICK_TAP_MAX_MS) {
    sendConfigNotification(saveQuickTapToNVS((uint16_t)qt) ? "OK SET_QUICK_TAP " + String(qt) : String("ERR NVS SET_QUICK_TAP"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_PRIOR_IDLE([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int pi = cmd.substring(15).toInt();
  String arg = cmd.substring(15);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 3;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && pi >= 0 && pi <= PRIOR_IDLE_MAX_MS) {
    sendConfigNotification(saveRequirePriorIdleToNVS((uint16_t)pi) ? "OK SET_PRIOR_IDLE " + String(pi) : String("ERR NVS SET_PRIOR_IDLE"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

#ifdef DEVICE_INFO_HOST_LEDS_BITS
static void cfgCmd_SET_CAPS_LED([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(13);
  arg.trim();
  if (arg == "0" || arg == "1") {
    sendConfigNotification(saveCapsLedToNVS(arg == "1" ? 1 : 0) ? "OK SET_CAPS_LED " + arg : String("ERR NVS SET_CAPS_LED"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}
#endif

static void cfgCmd_SET_HOLD_MODE([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int hm = cmd.substring(14).toInt();
  if (hm >= 0 && hm <= 2) {
    sendConfigNotification(saveHoldTapModeToNVS((uint8_t)hm) ? "OK SET_HOLD_MODE " + String(hm) : String("ERR NVS SET_HOLD_MODE"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_COMBOS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  numCombos = 0;
  sendConfigNotification("OK CLEAR_COMBOS");
}

static void cfgCmd_ADD_COMBO([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int r1, c1, r2, c2, beh, act;
  int mask = COMBO_ALL_LAYERS;
  int r3 = COMBO_NO_KEY, c3 = COMBO_NO_KEY, windowMs = 0, sideFlags = 0;
  // Sechs Werte sind Pflicht. Danach folgen optional: Ebenenmaske (1..255), dritte Taste (r3 c3, beide 255 = keine)
  // und Fenster in ms (0 oder COMBO_WINDOW_MIN..COMBO_WINDOW_MAX, 0 = comboTimeoutMs). Dahinter für eine Hälften-Combo zwei Werte
  // (Taste 1 links, Taste 2 links, je 0/1, genau eine Taste links, keine dritte Taste). Erlaubt sind 0, 1, 3, 4 oder 6 Zusatzwerte; ohne Maske
  // gilt die Combo auf allen Ebenen. Jeder weitere oder nicht numerische Rest ist ein Fehler.
  int consumed = -1;
  bool parsed = sscanf(cmd.c_str(), "ADD_COMBO %d %d %d %d %d %d%n", &r1, &c1, &r2, &c2, &beh, &act, &consumed) == 6 &&
                consumed > 0;
  if (parsed) {
    long extra[6];
    int nExtra = 0;
    const char *rest = cmd.c_str() + consumed;
    while (parsed) {
      while (*rest == ' ') rest++;
      if (*rest == '\0') break;
      char *end = nullptr;
      long v = strtol(rest, &end, 10);
      parsed = end != rest && end && (*end == ' ' || *end == '\0') && nExtra < 6 && v >= 0 && v <= 0xFFFF;
      if (!parsed) break;
      extra[nExtra++] = v;
      rest = end;
    }
    parsed = parsed && (nExtra <= 1 || nExtra == 3 || nExtra == 4 || nExtra == 6);
    if (parsed && nExtra >= 1) {
      parsed = extra[0] >= 1 && extra[0] <= 0xFF;
      mask = (int)extra[0];
    }
    if (parsed && nExtra >= 3) {
      r3 = (int)extra[1];
      c3 = (int)extra[2];
      bool none = r3 == COMBO_NO_KEY && c3 == COMBO_NO_KEY;
      bool inMatrix = r3 < NUM_ROWS && c3 < NUM_COLS;
      parsed = none || (inMatrix && !(r3 == r1 && c3 == c1) && !(r3 == r2 && c3 == c2));
    }
    if (parsed && nExtra >= 4) {
      windowMs = (int)extra[3];
      parsed = windowMs == 0 || (windowMs >= COMBO_WINDOW_MIN && windowMs <= COMBO_WINDOW_MAX);
    }
    if (parsed && nExtra == 6) {
      bool k1Left = extra[4] == 1, k2Left = extra[5] == 1;
      parsed = extra[4] <= 1 && extra[5] <= 1 && k1Left != k2Left && r3 == COMBO_NO_KEY && c3 == COMBO_NO_KEY;
      sideFlags = (k1Left ? COMBO_SIDE_KEY1_LEFT : 0) | (k2Left ? COMBO_SIDE_KEY2_LEFT : 0);
    }
  }
  if (parsed &&
      mask >= 1 && mask <= 0xFF &&
      numCombos < MAX_COMBOS && r1 >= 0 && r1 < NUM_ROWS && c1 >= 0 && c1 < NUM_COLS &&
      r2 >= 0 && r2 < NUM_ROWS && c2 >= 0 && c2 < NUM_COLS &&
      beh >= 0 && beh <= 2 && act >= 0 && act <= 0xFFFF && !isMacroAction((uint16_t)act) && !isDynamicMacroAction((uint16_t)act) &&
      !isMouseMoveAction((uint16_t)act) && !isOslAction((uint16_t)act) && !isTapToggleAction((uint16_t)act) && act != ACT_LEADER && act != ACT_KEY_LOCK && act != ACT_SWAP_HANDS && act != ACT_NUM_WORD && !isTtAction((uint16_t)act) && !isKeepAwakeAction((uint16_t)act) && !isDeepSleepAction((uint16_t)act) && !isClearStateAction((uint16_t)act) && !isBleHostAction((uint16_t)act) &&
      !(beh != 0 && (isRepeatKeyAction((uint16_t)act) || act == ACT_LAYER_LOCK))) {
    userCombos[numCombos].r1 = (uint8_t)r1;
    userCombos[numCombos].c1 = (uint8_t)c1;
    userCombos[numCombos].r2 = (uint8_t)r2;
    userCombos[numCombos].c2 = (uint8_t)c2;
    userCombos[numCombos].behavior = (uint8_t)beh;
    userCombos[numCombos].action = (uint16_t)act;
    userCombos[numCombos].layerMask = (uint8_t)mask;
    userCombos[numCombos].r3 = (uint8_t)r3;
    userCombos[numCombos].c3 = (uint8_t)c3;
    userCombos[numCombos].windowMs = (uint16_t)windowMs;
    userCombos[numCombos].sideFlags = (uint8_t)sideFlags;
    comboRuntime[numCombos].active = false;
    comboRuntime[numCombos].lastReleaseTime = 0;
    numCombos++;
    sendConfigNotification("OK ADD_COMBO " + String(numCombos - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SAVE_COMBOS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveCombosToNVS() ? "OK SAVE_COMBOS" : "ERR NVS SAVE_COMBOS");
}

static void cfgCmd_CLEAR_PAIRS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  releaseHeldKeyPairs();
  numKeyPairs = 0;
  sendConfigNotification("OK CLEAR_PAIRS");
}

static void cfgCmd_ADD_PAIR([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // ADD_PAIR <erste> <zweite>: Tastatur- oder HID-Codes (1..255, Media 0x120..0x12B, Maus 0x130..0x134, Pan 0x139..0x13A)
  int first, second;
  char extra;
  if (sscanf(cmd.c_str(), "ADD_PAIR %d %d %c", &first, &second, &extra) == 2 &&
      numKeyPairs < MAX_KEY_PAIRS && isValidKeyPairMemberCode((uint16_t)first) && isValidKeyPairMemberCode((uint16_t)second)) {
    userKeyPairs[numKeyPairs].first = (uint16_t)first;
    userKeyPairs[numKeyPairs].second = (uint16_t)second;
    numKeyPairs++;
    sendConfigNotification("OK ADD_PAIR " + String(numKeyPairs - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SAVE_PAIRS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveKeyPairsToNVS() ? "OK SAVE_PAIRS" : "ERR NVS SAVE_PAIRS");
}

#ifdef DACTYL_KEY_OVERRIDES
static void cfgCmd_CLEAR_OVERRIDES([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  numKeyOverrides = 0;
  sendConfigNotification("OK CLEAR_OVERRIDES");
}

static void cfgCmd_ADD_OVERRIDE([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // ADD_OVERRIDE <Modifier-Klassen 1..15, +16 = strikt> <Taste> <Ersatz> [<Ebenenmaske 1..255>]: Tasten 1..255, keine Modifier; wird als nächster Index angehängt
  int mods, key, repl;
  char extra;
  int mask = KEY_OVERRIDE_ALL_LAYERS;
  int parsed = sscanf(cmd.c_str(), "ADD_OVERRIDE %d %d %d %d %c", &mods, &key, &repl, &mask, &extra);
  if ((parsed == 3 || parsed == 4) && numKeyOverrides < MAX_KEY_OVERRIDES && keyOverrideValid(mods, key, repl, mask)) {
    userKeyOverrides[numKeyOverrides].mods = (uint8_t)mods;
    userKeyOverrides[numKeyOverrides].key = (uint8_t)key;
    userKeyOverrides[numKeyOverrides].replacement = (uint8_t)repl;
    userKeyOverrides[numKeyOverrides].layerMask = (uint8_t)mask;
    numKeyOverrides++;
    sendConfigNotification("OK ADD_OVERRIDE " + String(numKeyOverrides - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SAVE_OVERRIDES([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveKeyOverridesToNVS() ? "OK SAVE_OVERRIDES" : "ERR NVS SAVE_OVERRIDES");
}
#endif

static void cfgCmd_CLEAR_ALT_REPEATS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  numAltRepeats = 0;
  sendConfigNotification("OK CLEAR_ALT_REPEATS");
}

static void cfgCmd_ADD_ALT_REPEAT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // ADD_ALT_REPEAT <Taste> <Alt>: Tastaturcodes 1..255, Taste != Alt; gerichtet; derselbe Auslöser nur einmal (der erste Eintrag gilt)
  int key, alt;
  char extra;
  if (sscanf(cmd.c_str(), "ADD_ALT_REPEAT %d %d %c", &key, &alt, &extra) == 2 && numAltRepeats < MAX_ALT_REPEATS &&
      key >= 1 && key <= 255 && alt >= 1 && alt <= 255 && key != alt && altRepeatCustom(userAltRepeats, numAltRepeats, (uint16_t)key) == 0) {
    userAltRepeats[numAltRepeats].key = (uint8_t)key;
    userAltRepeats[numAltRepeats].alt = (uint8_t)alt;
    numAltRepeats++;
    sendConfigNotification("OK ADD_ALT_REPEAT " + String(numAltRepeats - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SAVE_ALT_REPEATS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveAltRepeatsToNVS() ? "OK SAVE_ALT_REPEATS" : "ERR NVS SAVE_ALT_REPEATS");
}

static void cfgCmd_CLEAR_LEADER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  leaderReset();
  numLeaderSeqs = 0;
  sendConfigNotification("OK CLEAR_LEADER");
}

static void cfgCmd_ADD_LEADER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // ADD_LEADER <Aktion> <Taste1> [<Taste2> [<Taste3> [<Taste4>]]>]: Tasten 1..255 ohne Modifier; Aktion Taste, PAIR_n oder MACRO_n.
  // Zwei Folgen mit denselben Tasten sind ungültig; wird als nächster Index angehängt.
  // Strenger Parser: jedes Token ist eine Dezimalzahl bis 5 Stellen, sonst ungültig (sscanf übersieht nachgestellten Text)
  int v[1 + LEADER_MAX_KEYS];
  int n = 0;
  bool ok = true;
  {
    const char *p = cmd.c_str() + 11;
    while (ok && *p) {
      if (*p == ' ') { p++; continue; }
      int digits = 0, val = 0;
      while (*p >= '0' && *p <= '9' && digits < 6) { val = val * 10 + (*p - '0'); p++; digits++; }
      if (digits == 0 || digits > 5 || (*p != 0 && *p != ' ') || n >= 1 + LEADER_MAX_KEYS) ok = false;
      else v[n++] = val;
    }
  }
  LeaderSeq seq = { { 0, 0, 0, 0 }, 0 };
  ok = ok && n >= 2 && numLeaderSeqs < MAX_LEADER_SEQS && leaderActionValid(v[0]);
  for (int i = 1; ok && i < n; i++) {
    if (!leaderKeyCodeValid(v[i])) ok = false;
    else seq.keys[i - 1] = (uint8_t)v[i];
  }
  if (ok && leaderFindExact(userLeaderSeqs, numLeaderSeqs, seq.keys, (uint8_t)(n - 1)) >= 0) ok = false;
  if (ok) {
    seq.action = (uint16_t)v[0];
    userLeaderSeqs[numLeaderSeqs++] = seq;
    sendConfigNotification("OK ADD_LEADER " + String(numLeaderSeqs - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SAVE_LEADER([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveLeaderSeqsToNVS() ? "OK SAVE_LEADER" : "ERR NVS SAVE_LEADER");
}

static void cfgCmd_SET_LEADER_TIMEOUT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int lt = cmd.substring(19).toInt();
  String arg = cmd.substring(19);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 4;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && lt >= LEADER_TIMEOUT_MIN_MS && lt <= LEADER_TIMEOUT_MAX_MS) {
    sendConfigNotification(saveLeaderTimeoutToNVS((uint16_t)lt) ? "OK SET_LEADER_TIMEOUT " + String(lt) : String("ERR NVS SET_LEADER_TIMEOUT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_ONESHOT_TIMEOUT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int ot = cmd.substring(20).toInt();
  String arg = cmd.substring(20);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 5;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && (ot == 0 || (ot >= ONE_SHOT_TIMEOUT_MIN_MS && ot <= ONE_SHOT_TIMEOUT_MAX_MS))) {
    sendConfigNotification(saveOneShotTimeoutToNVS((uint16_t)ot) ? "OK SET_ONESHOT_TIMEOUT " + String(ot) : String("ERR NVS SET_ONESHOT_TIMEOUT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_LAYER_TIMEOUT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  int lt = cmd.substring(18).toInt();
  String arg = cmd.substring(18);
  arg.trim();
  bool digits = arg.length() > 0 && arg.length() <= 5;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && (lt == 0 || (lt >= LAYER_TIMEOUT_MIN_MS && lt <= LAYER_TIMEOUT_MAX_MS))) {
    sendConfigNotification(saveLayerTimeoutToNVS((uint16_t)lt) ? "OK SET_LAYER_TIMEOUT " + String(lt) : String("ERR NVS SET_LAYER_TIMEOUT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_SET_LAYER_LOCK_TIMEOUT([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String arg = cmd.substring(23);
  arg.trim();
  int ll = arg.toInt();
  bool digits = arg.length() > 0 && arg.length() <= 2;
  for (unsigned i = 0; digits && i < arg.length(); i++) digits = arg.charAt(i) >= '0' && arg.charAt(i) <= '9';
  if (digits && ll >= 0 && ll <= LAYER_LOCK_TIMEOUT_MAX_MIN) {
    sendConfigNotification(saveLayerLockTimeoutToNVS((uint8_t)ll) ? "OK SET_LAYER_LOCK_TIMEOUT " + String(ll) : String("ERR NVS SET_LAYER_LOCK_TIMEOUT"));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_CLEAR_MACROS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  stopMacro(true);
  numMacros = 0;
  for (int i = 0; i < MAX_MACROS; i++) { macroLengths[i] = 0; userMacroRepeat[i] = false; }
  sendConfigNotification("OK CLEAR_MACROS");
}

static void cfgCmd_ADD_MACRO([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // ADD_MACRO [0|1] hängt ein leeres Makro an (1 = wiederholen, solange die Taste gehalten wird);
  // ADD_MACRO_STEP füllt es. Ein laufendes Makro endet: die Liste ändert sich.
  // Genau ein Zeichen als Argument: kein Parser mit Überlauf bei langen Zahlen
  bool argsOk = cmd == "ADD_MACRO" || cmd == "ADD_MACRO 0" || cmd == "ADD_MACRO 1";
  int rep = cmd == "ADD_MACRO 1" ? 1 : 0;
  if (argsOk && numMacros < MAX_MACROS) {
    stopMacro(true);
    macroLengths[numMacros] = 0;
    userMacroRepeat[numMacros] = rep == 1;
    numMacros++;
    sendConfigNotification("OK ADD_MACRO " + String(numMacros - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_ADD_MACRO_STEP([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // ADD_MACRO_STEP <typ> <code> <ms> an das letzte Makro: ein Schritt pro Befehl (Zeilen max. 256 Zeichen)
  int type, code, ms;
  char extra;
  uint8_t idx = numMacros > 0 ? numMacros - 1 : 0;
  if (sscanf(cmd.c_str(), "ADD_MACRO_STEP %d %d %d %c", &type, &code, &ms, &extra) == 3 &&
      numMacros > 0 && macroLengths[idx] < MAX_MACRO_STEPS && isValidMacroStep(type, code, ms) &&
      (type != MACRO_STEP_REPEAT || isValidMacroRepeatSlice(userMacros[idx], macroLengths[idx], code))) {
    // Ein laufendes Makro endet, bevor sich seine Schritte ändern
    stopMacro(true);
    userMacros[idx][macroLengths[idx]] = { (uint8_t)type, (uint8_t)code, (uint16_t)ms };
    macroLengths[idx]++;
    sendConfigNotification("OK ADD_MACRO_STEP " + String(idx) + " " + String(macroLengths[idx] - 1));
  } else {
    sendConfigNotification("ERR ARGS " + cmd);
  }
}

static void cfgCmd_DEBUG_MACRO_STEP_RELEASE([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // Schrittweise Makro-Prüfung der App (nur USB-Serial, Quellregel der Tabelle): lässt alle Tasten los, die DEBUG_MACRO_STEP hält
  stopMacro(false);
  debugMacroHeldCount = 0;
  if (!isConfigMode && bleKeyboard.isConnected()) bleKeyboard.releaseAll();
  // Eigener Antwortname: die Bestätigung eines Schritts ("OK DEBUG_MACRO_STEP ...") bleibt eindeutig
  sendConfigNotification("OK DEBUG_MACRO_RELEASE");
}

static void cfgCmd_DEBUG_MACRO_STEP([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // DEBUG_MACRO_STEP <typ> <code> <ms>: führt genau einen Makro-Schritt sofort aus (tap, down, up; pause sendet nichts,
  // die App wartet selbst). Nur USB-Serial, ohne Host oder im Config-Modus kein HID-Ereignis (ERR NOHOST).
  int type, code, ms;
  char extra;
  if (sscanf(cmd.c_str(), "DEBUG_MACRO_STEP %d %d %d %c", &type, &code, &ms, &extra) != 3 ||
             !isValidMacroStep(type, code, ms) || type == MACRO_STEP_REPEAT) {
    // REPEAT sendet nichts und kennt nur im ganzen Makro einen Ausschnitt: die App spielt ihn Schritt für Schritt aus
    sendConfigNotification("ERR ARGS " + cmd);
  } else if (macroRun.active) {
    sendConfigNotification("ERR BUSY DEBUG_MACRO_STEP");
  } else if (type != MACRO_STEP_PAUSE && (isConfigMode || !bleKeyboard.isConnected())) {
    sendConfigNotification("ERR NOHOST DEBUG_MACRO_STEP");
  } else {
    MacroStep st = { (uint8_t)type, (uint8_t)code, (uint16_t)ms };
    uint16_t out = macroStepCode(st);
    if (type == MACRO_STEP_TAP) {
      macroPressCode(out);
      macroReleaseCode(out);
    } else if (type == MACRO_STEP_DOWN) {
      macroPressCode(out);
      bool tracked = false;
      for (uint8_t i = 0; i < debugMacroHeldCount; i++) tracked = tracked || debugMacroHeldCodes[i] == out;
      if (!tracked && debugMacroHeldCount < MAX_MACRO_STEPS) debugMacroHeldCodes[debugMacroHeldCount++] = out;
    } else if (type == MACRO_STEP_UP) {
      macroReleaseCode(out);
      for (uint8_t i = 0; i < debugMacroHeldCount; i++) {
        if (debugMacroHeldCodes[i] != out) continue;
        for (uint8_t j = i + 1; j < debugMacroHeldCount; j++) debugMacroHeldCodes[j - 1] = debugMacroHeldCodes[j];
        debugMacroHeldCount--;
        break;
      }
    }
    debugMacroLastMs = millis();
    lastActivityTime = debugMacroLastMs;
    sendConfigNotification("OK DEBUG_MACRO_STEP " + String(type) + " " + String(code) + " " + String(ms));
  }
}

static void cfgCmd_SAVE_MACROS([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification(saveMacrosToNVS() ? "OK SAVE_MACROS" : "ERR NVS SAVE_MACROS");
}

static void cfgCmd_GET_NAMES([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  String out = "LAYER_NAMES:[";
  for (int i = 0; i < NUM_LAYERS; i++) {
    out += "\"" + layerNames[i] + "\"";
    if (i < NUM_LAYERS - 1) out += ",";
  }
  out += "]";
  sendConfigNotification(out);

  if (cmd == "GET_CONFIG") {
    for (int l = 0; l < NUM_LAYERS; l++) {
      sendMatrixData("LAYER_DATA:", KEYMAP, l);
      sendMatrixData("HOLD_DATA:", HOLDMAP, l);
      sendMatrixData("DTAP_DATA:", DTAPMAP, l);
      // Dreifach-Tipp-Aktionen je Taste (0 = keine); Firmware davor sendet keine TTAP_DATA-Zeile
      sendMatrixData("TTAP_DATA:", TTAPMAP, l);
      // Eigene Tapping-Terme je Taste in ms (0 = Wert der Hälfte); Firmware davor sendet keine TERM_DATA-Zeile
      sendMatrixData("TERM_DATA:", TAPTERMMAP, l);
      // Eigene Hold-Tap-Varianten je Taste (0 = holdTapMode der Hälfte); Firmware davor sendet keine FLAVOR_DATA-Zeile
      sendMatrixData("FLAVOR_DATA:", HOLDFLAVORMAP, l);
      // Eigene Quick-Tap-Terme je Taste (0 = Wert der Hälfte, 1 = aus); Firmware davor sendet keine QTAP_DATA-Zeile
      sendMatrixData("QTAP_DATA:", QUICKTAPMAP, l);
    }
    // Chordal-Hold-Ausnahmen; Firmware davor sendet keine CHORDAL_EX-Zeile
    sendConfigNotification(chordalExLine());
    sendCombosPairsMacros();
    sendConfigNotification("CONFIG_SYNC_DONE", true);
  }
}

static void cfgCmd_GET_INFO([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  dynamicMacroResend();
#ifdef DEVICE_INFO_HOST_LEDS_BITS
  if (!fromBle) modeStateReported = -1;  // Master über USB: Modi beim nächsten Durchlauf erneut melden
#endif
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_BT);
  // Tri-Layer-Regeln als Liste [[a,b,target],...]
  char triJson[48] = "[";
  {
    size_t tn = 1;
    for (int i = 0; i < numTriLayers && i < TRI_LAYER_MAX_RULES; i++) {
      tn += snprintf(triJson + tn, sizeof(triJson) - tn, "%s[%u,%u,%u]", i ? "," : "", (unsigned)triLayerRules[i * 3], (unsigned)triLayerRules[i * 3 + 1], (unsigned)triLayerRules[i * 3 + 2]);
    }
    snprintf(triJson + tn, sizeof(triJson) - tn, "]");
  }
  // Nur der Master hat einen Host: LED-Zustand ("host_leds") und Setting der Onboard-LED ("caps_led")
  char hostJson[96] = "";
#ifdef DEVICE_INFO_HOST_LEDS_BITS
  // Im Tastaturmodus liest ein naher BLE-Client nur GET_INFO: den Zustand der Host-LEDs nicht preisgeben
  if (!fromBle || isConfigMode) {
    size_t hn = (size_t)snprintf(hostJson, sizeof(hostJson), ",\"host_leds\":");
    hn += (size_t)hostLedsJson(hostJson + hn, sizeof(hostJson) - hn, (uint8_t)DEVICE_INFO_HOST_LEDS_BITS());
    snprintf(hostJson + hn, sizeof(hostJson) - hn, ",\"caps_led\":%u", (unsigned)capsLedEnabled);
  }
#endif
#ifdef DACTYL_BLE_HOST
  // Eigene Zeile vor DEVICE_INFO: die Zeile hat nur wenige Bytes Reserve unter dem BLE-Attributlimit (512)
  sendConfigNotification("BLE_HOST:" + String((int)bleHostSlot));
#endif
  // Git-Kurzhash des Builds in einer eigenen Zeile: DEVICE_INFO hat keine Reserve unter dem BLE-Limit
  sendConfigNotification("GIT_INFO:{\"githash\":\"" DACTYL_GIT_HASH "\"}");
  // Auto-Mouse-Einstellung (und Entprell-Modus "dm") ebenfalls in einer eigenen Zeile: DEVICE_INFO hat im Worst Case nur 7 Byte Reserve
  {
    char amBuf[112];
    snprintf(amBuf, sizeof(amBuf), "AUTO_MOUSE:{\"aml\":%u,\"amt\":%u,\"llt\":%u,\"dm\":%u,\"mms\":%u,\"mac\":%u}", (unsigned)autoMouseLayer, (unsigned)mouseTimeoutMs, (unsigned)layerLockTimeoutMinutes, (unsigned)debounceMode, (unsigned)mouseMaxStep, (unsigned)mouseAccelMs);
    sendConfigNotification(String(amBuf));
  }
  char buf[768];
  int n = snprintf(buf, sizeof(buf), "DEVICE_INFO:{\"name\":\"%s\",\"side\":\"" DEVICE_SIDE "\",\"fw\":%u,\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"standby_timeout\":%u,\"sleep_timeout\":%u,\"debounce_ms\":%u,\"combo_timeout_ms\":%u,\"tapping_term_ms\":%u,\"hold_tap_mode\":%u,\"qt\":%u,\"pi\":%u,\"chordal_hold\":%u,\"rt\":%u,\"nwl\":%u,\"bl\":%u,\"as\":%u,\"at\":%u,\"ld\":%u,\"ot\":%u,\"lt\":%u,\"tri_layer\":%s%s,\"config_mode\":%s",
    isConfigMode ? CONFIG_BLE_NAME : deviceName.c_str(), (unsigned)DACTYL_FW_VERSION,
    m[0], m[1], m[2], m[3], m[4], m[5],
    (unsigned)standbyTimeoutMinutes, (unsigned)deepSleepTimeoutMinutes,
    (unsigned)debounceMs, (unsigned)comboTimeoutMs, (unsigned)tappingTermMs,
    (unsigned)holdTapMode, (unsigned)quickTapMs, (unsigned)requirePriorIdleMs, (unsigned)chordalHold, (unsigned)retroTap, (unsigned)numWordLayer, (unsigned)bootLayer, (unsigned)autoShift, (unsigned)autoShiftMs, (unsigned)leaderTimeoutMs, (unsigned)oneShotTimeoutMs, (unsigned)layerTimeoutMs, triJson, hostJson,
    isConfigMode ? "true" : "false");
  if (n < 0 || n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
#ifdef DEVICE_INFO_LEFT_FW
  n += snprintf(buf + n, sizeof(buf) - n, ",\"left_fw\":%ld", (long)DEVICE_INFO_LEFT_FW());
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
#endif
#ifdef DEVICE_INFO_LEFT_LINK
  n += snprintf(buf + n, sizeof(buf) - n, ",\"left_link\":");
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
  n += DEVICE_INFO_LEFT_LINK(buf + n, sizeof(buf) - n);
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
#endif
  snprintf(buf + n, sizeof(buf) - n, "}");
  sendConfigNotification(String(buf));
  // GET_INFO startet den Inaktivitäts-Timer neu und hat keine OK-Antwort: die App bekommt die Restzeit hier
  sendConfigCountdown();
}

static void cfgCmd_GET_DIAG([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // Über BLE im Tastaturmodus schon oben abgelehnt; hier: USB-Serial und Config-Modus
  bool withQueue = false;
  uint32_t sqMax = 0, sqDrop = 0;
#ifdef DIAG_SEND_QUEUE_MAX
  withQueue = true;
  sqMax = (uint32_t)DIAG_SEND_QUEUE_MAX();
  sqDrop = (uint32_t)DIAG_SEND_QUEUE_DROPPED();
#endif
  bool withTx = false;
  uint32_t txFail = 0, txRetry = 0, txOk = 0;
#ifdef DIAG_SEND_TX_FAIL
  withTx = true;
  txFail = (uint32_t)DIAG_SEND_TX_FAIL();
  txRetry = (uint32_t)DIAG_SEND_TX_RETRY();
  txOk = (uint32_t)DIAG_SEND_TX_OK();
#endif
  // NVS-Füllstand beider Hälften (Einträge à 32 Byte); ohne Messwert fehlen die Felder
  bool withNvs = false;
  uint32_t nvsUsed = 0, nvsFree = 0;
#ifdef DIAG_NVS_STATS
  withNvs = DIAG_NVS_STATS(&nvsUsed, &nvsFree);
#endif
  sendConfigNotification(buildDiagLine((esp_reset_reason_t)diagBootReason, (uint32_t)(esp_timer_get_time() / 1000000LL),
    (uint32_t)ESP.getFreeHeap(), (uint32_t)ESP.getMinFreeHeap(), diagLoopMaxUs,
    withQueue, sqMax, sqDrop, withNvs, nvsUsed, nvsFree, withTx, txFail, txRetry, txOk));
}

static void cfgCmd_TEST_MATRIX_1([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  // Matrix-Test nur über USB-Serial (Quellregel der Tabelle): MATRIX_RAW-Zeilen laufen nie über BLE
  bool on = cmd.endsWith("1");
  matrixTestSet(on, true);
#ifdef MATRIX_TEST_FORWARD
  MATRIX_TEST_FORWARD(on);   // Master: die linke Hälfte per ESP-NOW umschalten
#endif
  sendConfigNotification(on ? "OK TEST_MATRIX 1" : "OK TEST_MATRIX 0");
}

static void cfgCmd_TEST_MATRIX([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification("ERR ARGS " + cmd);
}

static void cfgCmd_RESET_CONFIG([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  bool ok = preferences.begin("dactyl", false) && preferences.clear();
  preferences.end();
  sendConfigNotification(ok ? "OK RESET_CONFIG" : "ERR NVS RESET_CONFIG");
}

static void cfgCmd_ENTER_CONFIG([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification("OK ENTER_CONFIG");
  enterConfigRequested = true;
}

static void cfgCmd_EXIT_CONFIG([[maybe_unused]] String &cmd, [[maybe_unused]] bool fromBle) {
  sendConfigNotification("OK EXIT_CONFIG");
  exitConfigRequested = true;
}

static const ConfigCommandEntry CONFIG_COMMANDS[] = {
  {"OTA_BEGIN ", CFG_MATCH_PREFIX, cfgCmd_OTA_BEGIN, false, nullptr},
  {"OTA_END", CFG_MATCH_EXACT, cfgCmd_OTA_END, false, nullptr},
  {"OTA_ABORT", CFG_MATCH_EXACT, cfgCmd_OTA_ABORT, false, nullptr},
  {"SET_KEY ", CFG_MATCH_PREFIX, cfgCmd_SET_KEY, false, nullptr},
  {"SET_K ", CFG_MATCH_PREFIX, cfgCmd_SET_K, false, nullptr},
  {"CLEAR_TTAPS", CFG_MATCH_EXACT, cfgCmd_CLEAR_TTAPS, false, nullptr},
  {"SET_KTT ", CFG_MATCH_PREFIX, cfgCmd_SET_KTT, false, nullptr},
  {"CLEAR_TAP_TERMS", CFG_MATCH_EXACT, cfgCmd_CLEAR_TAP_TERMS, false, nullptr},
  {"SET_KT ", CFG_MATCH_PREFIX, cfgCmd_SET_KT, false, nullptr},
  {"CLEAR_HOLD_FLAVORS", CFG_MATCH_EXACT, cfgCmd_CLEAR_HOLD_FLAVORS, false, nullptr},
  {"SET_KF ", CFG_MATCH_PREFIX, cfgCmd_SET_KF, false, nullptr},
  {"CLEAR_QUICK_TAPS", CFG_MATCH_EXACT, cfgCmd_CLEAR_QUICK_TAPS, false, nullptr},
  {"SET_KQ ", CFG_MATCH_PREFIX, cfgCmd_SET_KQ, false, nullptr},
  {"SAVE_NVS", CFG_MATCH_EXACT, cfgCmd_SAVE_NVS, false, nullptr},
  {"SET_NAME ", CFG_MATCH_PREFIX, cfgCmd_SET_NAME, false, nullptr},
  {"SET_STANDBY ", CFG_MATCH_PREFIX, cfgCmd_SET_STANDBY, false, nullptr},
  {"SET_SLEEP ", CFG_MATCH_PREFIX, cfgCmd_SET_SLEEP, false, nullptr},
  {"SET_DEV_NAME ", CFG_MATCH_PREFIX, cfgCmd_SET_DEV_NAME, false, nullptr},
  {"SET_DEBOUNCE ", CFG_MATCH_PREFIX, cfgCmd_SET_DEBOUNCE, false, nullptr},
  {"SET_COMBO_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_COMBO_TIMEOUT, false, nullptr},
  {"SET_TAPPING_TERM ", CFG_MATCH_PREFIX, cfgCmd_SET_TAPPING_TERM, false, nullptr},
  {"SET_TRI_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_TRI_LAYER, false, nullptr},
  {"SET_CHORDAL_HOLD ", CFG_MATCH_PREFIX, cfgCmd_SET_CHORDAL_HOLD, false, nullptr},
  {"SET_CHORDAL_EX ", CFG_MATCH_PREFIX, cfgCmd_SET_CHORDAL_EX, false, nullptr},
  {"ADD_CHORDAL_EX ", CFG_MATCH_PREFIX, cfgCmd_ADD_CHORDAL_EX, false, nullptr},
  {"CLEAR_CHORDAL_EX", CFG_MATCH_EXACT, cfgCmd_CLEAR_CHORDAL_EX, false, nullptr},
  {"SET_DEBOUNCE_MODE ", CFG_MATCH_PREFIX, cfgCmd_SET_DEBOUNCE_MODE, false, nullptr},
  {"SET_RETRO_TAP ", CFG_MATCH_PREFIX, cfgCmd_SET_RETRO_TAP, false, nullptr},
  {"SET_NUM_WORD_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_NUM_WORD_LAYER, false, nullptr},
  {"SET_AUTO_MOUSE_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_AUTO_MOUSE_LAYER, false, nullptr},
  {"SET_MOUSE_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_MOUSE_TIMEOUT, false, nullptr},
  {"SET_MOUSE_MAX_STEP ", CFG_MATCH_PREFIX, cfgCmd_SET_MOUSE_MAX_STEP, false, nullptr},
  {"SET_MOUSE_ACCEL ", CFG_MATCH_PREFIX, cfgCmd_SET_MOUSE_ACCEL, false, nullptr},
  {"SET_BOOT_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_BOOT_LAYER, false, nullptr},
  {"SET_AUTO_SHIFT ", CFG_MATCH_PREFIX, cfgCmd_SET_AUTO_SHIFT, false, nullptr},
  {"SET_AUTO_SHIFT_TERM ", CFG_MATCH_PREFIX, cfgCmd_SET_AUTO_SHIFT_TERM, false, nullptr},
  {"SET_QUICK_TAP ", CFG_MATCH_PREFIX, cfgCmd_SET_QUICK_TAP, false, nullptr},
  {"SET_PRIOR_IDLE ", CFG_MATCH_PREFIX, cfgCmd_SET_PRIOR_IDLE, false, nullptr},
#ifdef DEVICE_INFO_HOST_LEDS_BITS
  {"SET_CAPS_LED ", CFG_MATCH_PREFIX, cfgCmd_SET_CAPS_LED, false, nullptr},
#endif
  {"SET_HOLD_MODE ", CFG_MATCH_PREFIX, cfgCmd_SET_HOLD_MODE, false, nullptr},
  {"CLEAR_COMBOS", CFG_MATCH_EXACT, cfgCmd_CLEAR_COMBOS, false, nullptr},
  {"ADD_COMBO ", CFG_MATCH_PREFIX, cfgCmd_ADD_COMBO, false, nullptr},
  {"SAVE_COMBOS", CFG_MATCH_EXACT, cfgCmd_SAVE_COMBOS, false, nullptr},
  {"CLEAR_PAIRS", CFG_MATCH_EXACT, cfgCmd_CLEAR_PAIRS, false, nullptr},
  {"ADD_PAIR ", CFG_MATCH_PREFIX, cfgCmd_ADD_PAIR, false, nullptr},
  {"SAVE_PAIRS", CFG_MATCH_EXACT, cfgCmd_SAVE_PAIRS, false, nullptr},
#ifdef DACTYL_KEY_OVERRIDES
  {"CLEAR_OVERRIDES", CFG_MATCH_EXACT, cfgCmd_CLEAR_OVERRIDES, false, nullptr},
  {"ADD_OVERRIDE ", CFG_MATCH_PREFIX, cfgCmd_ADD_OVERRIDE, false, nullptr},
  {"SAVE_OVERRIDES", CFG_MATCH_EXACT, cfgCmd_SAVE_OVERRIDES, false, nullptr},
#endif
  {"CLEAR_ALT_REPEATS", CFG_MATCH_EXACT, cfgCmd_CLEAR_ALT_REPEATS, false, nullptr},
  {"ADD_ALT_REPEAT ", CFG_MATCH_PREFIX, cfgCmd_ADD_ALT_REPEAT, false, nullptr},
  {"SAVE_ALT_REPEATS", CFG_MATCH_EXACT, cfgCmd_SAVE_ALT_REPEATS, false, nullptr},
  {"CLEAR_LEADER", CFG_MATCH_EXACT, cfgCmd_CLEAR_LEADER, false, nullptr},
  {"ADD_LEADER ", CFG_MATCH_PREFIX, cfgCmd_ADD_LEADER, false, nullptr},
  {"SAVE_LEADER", CFG_MATCH_EXACT, cfgCmd_SAVE_LEADER, false, nullptr},
  {"SET_LEADER_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_LEADER_TIMEOUT, false, nullptr},
  {"SET_ONESHOT_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_ONESHOT_TIMEOUT, false, nullptr},
  {"SET_LAYER_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_LAYER_TIMEOUT, false, nullptr},
  {"SET_LAYER_LOCK_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_LAYER_LOCK_TIMEOUT, false, nullptr},
  {"CLEAR_MACROS", CFG_MATCH_EXACT, cfgCmd_CLEAR_MACROS, false, nullptr},
  {"ADD_MACRO", CFG_MATCH_WORD, cfgCmd_ADD_MACRO, false, nullptr},
  {"ADD_MACRO_STEP ", CFG_MATCH_PREFIX, cfgCmd_ADD_MACRO_STEP, false, nullptr},
  {"DEBUG_MACRO_STEP RELEASE", CFG_MATCH_EXACT, cfgCmd_DEBUG_MACRO_STEP_RELEASE, true, "DEBUG_MACRO_STEP"},
  {"DEBUG_MACRO_STEP ", CFG_MATCH_PREFIX, cfgCmd_DEBUG_MACRO_STEP, true, "DEBUG_MACRO_STEP"},
  {"SAVE_MACROS", CFG_MATCH_EXACT, cfgCmd_SAVE_MACROS, false, nullptr},
  {"GET_NAMES", CFG_MATCH_EXACT, cfgCmd_GET_NAMES, false, nullptr},
  {"GET_CONFIG", CFG_MATCH_EXACT, cfgCmd_GET_NAMES, false, nullptr},
  {"GET_INFO", CFG_MATCH_EXACT, cfgCmd_GET_INFO, false, nullptr},
  {"GET_DIAG", CFG_MATCH_EXACT, cfgCmd_GET_DIAG, false, nullptr},
  {"TEST_MATRIX 1", CFG_MATCH_EXACT, cfgCmd_TEST_MATRIX_1, true, "TEST_MATRIX"},
  {"TEST_MATRIX 0", CFG_MATCH_EXACT, cfgCmd_TEST_MATRIX_1, true, "TEST_MATRIX"},
  {"TEST_MATRIX", CFG_MATCH_PREFIX, cfgCmd_TEST_MATRIX, false, nullptr},
  {"RESET_CONFIG", CFG_MATCH_EXACT, cfgCmd_RESET_CONFIG, false, nullptr},
  {"ENTER_CONFIG", CFG_MATCH_EXACT, cfgCmd_ENTER_CONFIG, false, nullptr},
  {"EXIT_CONFIG", CFG_MATCH_EXACT, cfgCmd_EXIT_CONFIG, false, nullptr},
};
static const size_t CONFIG_COMMAND_COUNT = sizeof(CONFIG_COMMANDS) / sizeof(CONFIG_COMMANDS[0]);

static bool configCommandMatches(const ConfigCommandEntry &e, const String &cmd) {
  switch (e.match) {
    case CFG_MATCH_EXACT:
      return cmd == e.name;
    case CFG_MATCH_PREFIX:
      return cmd.startsWith(e.name);
    case CFG_MATCH_WORD:
      return cmd == e.name || (cmd.startsWith(e.name) && cmd.charAt(strlen(e.name)) == ' ');
  }
  return false;
}

static const ConfigCommandEntry *findConfigCommand(const String &cmd) {
  for (size_t i = 0; i < CONFIG_COMMAND_COUNT; i++) {
    if (configCommandMatches(CONFIG_COMMANDS[i], cmd)) return &CONFIG_COMMANDS[i];
  }
  return nullptr;
}

void handleConfigCommand(String cmd, bool fromBle) {
  cmd.trim();
  if (cmd.length() == 0) return;

  // Über BLE ist im normalen Tastaturmodus nur GET_INFO erlaubt. Der Config-Modus wird ausschließlich
  // physisch (Config-Combo CONFIG_COMBO_*) oder per USB-Serial (ENTER_CONFIG) aktiviert.
  if (fromBle && !isConfigMode && cmd != "GET_INFO") {
    if (cmd.startsWith("OTA_")) {
      sendConfigNotification("OTA_ERR:NOT_CONFIG_MODE");
    }
    // Diagnosewerte (Laufzeit, Heap) gibt es über BLE nur im Config-Modus
    if (cmd == "GET_DIAG") {
      sendConfigNotification("ERR FORBIDDEN GET_DIAG");
    }
    Serial.println("WARN: BLE-Befehl abgelehnt (nicht im Config-Modus): " + cmd);
    return;
  }

  if (otaInProgress && !cmd.startsWith("OTA_")) {
    sendConfigNotification("ERR BUSY OTA_IN_PROGRESS");
    return;
  }

  lastActivityTime = millis();

  bool mutexTaken = false;
  if (configMutex) {
    mutexTaken = (xSemaphoreTake(configMutex, pdMS_TO_TICKS(100)) == pdTRUE);
    if (!mutexTaken) {
      Serial.println("WARN: configMutex busy, skipping command: " + cmd);
      sendConfigNotification("ERR BUSY " + cmd);
      return;
    }
  }

  const ConfigCommandEntry *entry = findConfigCommand(cmd);
  if (!entry) {
    sendConfigNotification("ERR UNKNOWN " + cmd);
  } else if (fromBle && entry->usbOnly) {
    sendConfigNotification(String("ERR FORBIDDEN ") + configCommandDenyName(*entry));
  } else {
    configCommandDispatchCount++;
    entry->handler(cmd, fromBle);
  }

  if (mutexTaken) xSemaphoreGive(configMutex);
}
