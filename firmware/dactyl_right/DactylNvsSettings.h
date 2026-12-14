#pragma once
/*
 * DactylNvsSettings.h — Einzel-Schreibfunktionen save*ToNVS, Modus-Zustand und Listen-Persistenz.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */


bool saveStandbyTimeoutToNVS(uint32_t timeout) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUInt("standby_timeout", timeout) > 0;
  preferences.end();
  if (ok) standbyTimeoutMinutes = timeout;
  Serial.printf("NVS: Standby-Timeout %s: %u Min\n", ok ? "gespeichert" : "FEHLER", timeout);
  return ok;
}

bool saveSleepTimeoutToNVS(uint32_t timeout) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUInt("sleep_timeout", timeout) > 0;
  preferences.end();
  if (ok) deepSleepTimeoutMinutes = timeout;
  Serial.printf("NVS: Deep-Sleep-Timeout %s: %u Min\n", ok ? "gespeichert" : "FEHLER", timeout);
  return ok;
}

bool saveDeviceNameToNVS(String name) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putString("dev_name", name) == name.length();
  preferences.end();
  if (ok) deviceName = name;
  Serial.printf("NVS: Gerätename %s: %s\n", ok ? "gespeichert" : "FEHLER", name.c_str());
  return ok;
}

bool saveDebounceToNVS(uint8_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("debounce", ms) > 0;
  preferences.end();
  if (ok) debounceMs = ms;
  Serial.printf("NVS: Debounce %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveComboTimeoutToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("combo_to", ms) > 0;
  preferences.end();
  if (ok) comboTimeoutMs = ms;
  Serial.printf("NVS: Combo-Timeout %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveTappingTermToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("tap_term", ms) > 0;
  preferences.end();
  if (ok) tappingTermMs = ms;
  Serial.printf("NVS: Tapping-Term %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

// Schreibt die Tri-Layer-Regeln; die RAM-Werte ändern sich nur nach erfolgreichem Schreiben
bool saveTriLayerToNVS(const uint8_t* rules, uint8_t n) {
  if (n > TRI_LAYER_MAX_RULES) return false;
  if (!preferences.begin("dactyl", false)) return false;
  // Vorherigen Stand merken: schlägt der zweite Schreibvorgang fehl, stellt der Rückbau ihn wieder her
  bool hadN = preferences.isKey("tri_n");
  uint8_t oldData[TRI_LAYER_MAX_RULES * TRI_LAYER_RULE_BYTES];
  size_t oldLen = preferences.getBytesLength("tri_data");
  if (oldLen > sizeof(oldData)) oldLen = 0;
  if (oldLen > 0) preferences.getBytes("tri_data", oldData, oldLen);
  bool ok = true;
  if (n > 0) ok = preferences.putBytes("tri_data", rules, (size_t)n * TRI_LAYER_RULE_BYTES) > 0;
  if (ok) ok = preferences.putUChar("tri_n", n) > 0;
  if (!ok && n > 0 && oldLen > 0) preferences.putBytes("tri_data", oldData, oldLen);
  if (!ok && !hadN) preferences.remove("tri_data");
  preferences.end();
  if (ok) {
    memcpy(triLayerRules, rules, (size_t)n * TRI_LAYER_RULE_BYTES);
    numTriLayers = n;
  }
  Serial.printf("NVS: Tri-Layer %s: %u Regeln\n", ok ? "gespeichert" : "FEHLER", n);
  return ok;
}

bool saveBootLayerToNVS(uint8_t layer) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("boot_layer", layer) > 0;
  preferences.end();
  if (ok) bootLayer = layer;
  Serial.printf("NVS: Boot-Ebene %s: %u\n", ok ? "gespeichert" : "FEHLER", layer);
  return ok;
}

// bootLayer (1..7): rastet die Ebene beim Start und nach dem Deep Sleep als TG-Ebene ein. Sie gilt wie ein Lock (kein
// layerTimeoutMs-Rückfall); TG_0 oder ein Umschalten der Ebene löst sie wie jede TG-Ebene.
void applyBootLayer() {
  if (bootLayer == 0 || bootLayer >= NUM_LAYERS) return;
  toggleLayers[bootLayer] = true;
  layerLockedMask |= (uint8_t)(1u << bootLayer);
}

bool saveAutoMouseLayerToNVS(uint8_t layer) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("am_layer", layer) > 0;
  preferences.end();
  if (ok) { autoMouseLayer = layer; if (!autoMouseConfigured()) autoMouseStop(); }
  Serial.printf("NVS: Auto-Mouse-Ebene %s: %u\n", ok ? "gespeichert" : "FEHLER", layer);
  return ok;
}

bool saveMouseTimeoutToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("am_to", ms) > 0;
  preferences.end();
  if (ok) mouseTimeoutMs = ms;
  Serial.printf("NVS: Maus-Zeitlimit %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveMouseMaxStepToNVS(uint8_t step) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("mouse_max", step) > 0;
  preferences.end();
  if (ok) mouseMaxStep = step;
  Serial.printf("NVS: Maus-Höchstschritt %s: %u\n", ok ? "gespeichert" : "FEHLER", step);
  return ok;
}

bool saveMouseAccelToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("mouse_acc", ms) > 0;
  preferences.end();
  if (ok) mouseAccelMs = ms;
  Serial.printf("NVS: Maus-Beschleunigung %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveNumWordLayerToNVS(uint8_t layer) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("nw_layer", layer) > 0;
  preferences.end();
  if (ok) numWordLayer = layer;
  Serial.printf("NVS: Num-Word-Ebene %s: %u\n", ok ? "gespeichert" : "FEHLER", layer);
  return ok;
}

bool saveDebounceModeToNVS(uint8_t mode) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("debounce_mode", mode) > 0;
  preferences.end();
  if (ok) debounceMode = mode;
  Serial.printf("NVS: Debounce-Modus %s: %u\n", ok ? "gespeichert" : "FEHLER", mode);
  return ok;
}

bool saveRetroTapToNVS(uint8_t on) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("retro_tap", on) > 0;
  preferences.end();
  if (ok) retroTap = on;
  Serial.printf("NVS: Retro-Tap %s: %u\n", ok ? "gespeichert" : "FEHLER", on);
  return ok;
}

bool saveChordalHoldToNVS(uint8_t on) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("chordal", on) > 0;
  preferences.end();
  if (ok) chordalHold = on;
  Serial.printf("NVS: Chordal-Hold %s: %u\n", ok ? "gespeichert" : "FEHLER", on);
  return ok;
}

bool saveChordalExToNVS(uint64_t mask) {
  mask &= chordalExValidMask();
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putBytes("chordal_ex", &mask, sizeof(mask)) == sizeof(mask);
  preferences.end();
  if (ok) chordalHoldExclusions = mask;
  Serial.printf("NVS: Chordal-Ausnahmen %s: %08lX%08lX\n", ok ? "gespeichert" : "FEHLER", (unsigned long)(mask >> 32), (unsigned long)(mask & 0xFFFFFFFFUL));
  return ok;
}

// "CHORDAL_EX:<16 Hex-Ziffern>": eigene Zeile, denn DEVICE_INFO hat kaum Reserve unter dem BLE-Limit (512 Byte)
String chordalExLine() {
  char buf[40];
  snprintf(buf, sizeof(buf), "CHORDAL_EX:%08lX%08lX", (unsigned long)(chordalHoldExclusions >> 32), (unsigned long)(chordalHoldExclusions & 0xFFFFFFFFUL));
  return String(buf);
}

bool saveAutoShiftToNVS(uint8_t on) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("auto_shift", on) > 0;
  preferences.end();
  if (ok) autoShift = on;
  Serial.printf("NVS: Auto Shift %s: %u\n", ok ? "gespeichert" : "FEHLER", on);
  return ok;
}

bool saveAutoShiftMsToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("auto_shift_ms", ms) > 0;
  preferences.end();
  if (ok) autoShiftMs = ms;
  Serial.printf("NVS: Auto-Shift-Zeitlimit %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveRequirePriorIdleToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("prior_idle", ms) > 0;
  preferences.end();
  if (ok) requirePriorIdleMs = ms;
  Serial.printf("NVS: Hold nach Tipp-Pause %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveLeaderTimeoutToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("leader_to", ms) > 0;
  preferences.end();
  if (ok) leaderTimeoutMs = ms;
  Serial.printf("NVS: Leader-Zeitlimit %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveOneShotTimeoutToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("osm_to", ms) > 0;
  preferences.end();
  if (ok) oneShotTimeoutMs = ms;
  Serial.printf("NVS: One-Shot-Zeitlimit %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveLayerLockTimeoutToNVS(uint8_t minutes) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("ll_to_min", minutes) > 0;
  preferences.end();
  if (ok) {
    layerLockTimeoutMinutes = minutes;
    layerLockSeenMask = 0xFF;   // erzwingt einen neuen Stempel: die Frist zählt ab der Änderung, nicht ab dem letzten Druck
  }
  Serial.printf("NVS: Layer-Lock-Zeitlimit %s: %u min\n", ok ? "gespeichert" : "FEHLER", minutes);
  return ok;
}

bool saveLayerTimeoutToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("layer_to", ms) > 0;
  preferences.end();
  if (ok) {
    layerTimeoutMs = ms;
    layerTimeoutSeenMask = 0xFF;   // erzwingt einen neuen Stempel: die Frist zählt ab der Änderung, nicht ab dem letzten Druck
  }
  Serial.printf("NVS: Ebenen-Zeitlimit %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

bool saveQuickTapToNVS(uint16_t ms) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUShort("quick_tap", ms) > 0;
  preferences.end();
  if (ok) quickTapMs = ms;
  Serial.printf("NVS: Quick-Tap %s: %u ms\n", ok ? "gespeichert" : "FEHLER", ms);
  return ok;
}

#ifdef DEVICE_INFO_HOST_LEDS_BITS  // nur der Master
// Aktive Modi (MODE_STATE): Bits cw, nw, sc, sh, ka, ll (Caps Word, Num Word, Sentence Case, Swap Hands, Keep Awake,
// Layer Lock). lli = höchste eingerastete Ebene (0 ohne Layer Lock). ld = Leader-Erfassung der Master-Hälfte
// (0 = aus, 1 = aktiv mit 0 oder 1 erfasster Taste, 2..4 = Zahl der erfassten Tasten; 4 Tasten enden sofort).
// Nur der Master meldet sie, nur auf USB-Serial (nie über BLE). modeStateReported -1 = beim nächsten Durchlauf melden.
#define MODE_STATE_CW 0x01
#define MODE_STATE_NW 0x02
#define MODE_STATE_SC 0x04
#define MODE_STATE_SH 0x08
#define MODE_STATE_KA 0x10
#define MODE_STATE_LL 0x20
int16_t modeStateReported = 0;

inline uint8_t modeStateBits() {
  uint8_t b = 0;
  if (bleKeyboard.oneShot.capsWord) b |= MODE_STATE_CW;
  if (numWord.active) b |= MODE_STATE_NW;
  if (bleKeyboard.oneShot.sentenceCase) b |= MODE_STATE_SC;
  if (swapActive()) b |= MODE_STATE_SH;
  if (keepAwake.active) b |= MODE_STATE_KA;
  if (layerLockedMask != 0) b |= MODE_STATE_LL;
  return b;
}

inline uint8_t leaderStateIndicator() {
  if (!leaderState.active) return 0;
  return leaderState.count < 1 ? 1 : leaderState.count;
}

// Höchste gesetzte Ebene in layerLockedMask (0 ohne Layer Lock)
inline uint8_t lockedLayerIndex() {
  for (int l = 7; l > 0; l--) if (layerLockedMask & (1u << l)) return (uint8_t)l;
  return 0;
}

// Zeile "MODE_STATE:{...}", wenn sich der Stand seit der letzten Meldung geändert hat. Sie ändert sich auch, wenn nur
// die gesperrte Ebene wechselt: lli geht in den Vergleichswert ein.
inline bool modeStateTakeLine(uint8_t bits, char *buf, size_t size) {
  const uint8_t lli = (bits & MODE_STATE_LL) ? lockedLayerIndex() : 0;
  const uint8_t ld = leaderStateIndicator();
  const int16_t key = (int16_t)(bits | (lli << 8) | (ld << 11));
  if (modeStateReported == key) return false;
  modeStateReported = key;
  snprintf(buf, size, "MODE_STATE:{\"cw\":%d,\"nw\":%d,\"sc\":%d,\"sh\":%d,\"ka\":%d,\"ll\":%d,\"lli\":%d,\"ld\":%d}",
           (bits & MODE_STATE_CW) ? 1 : 0, (bits & MODE_STATE_NW) ? 1 : 0, (bits & MODE_STATE_SC) ? 1 : 0,
           (bits & MODE_STATE_SH) ? 1 : 0, (bits & MODE_STATE_KA) ? 1 : 0, (bits & MODE_STATE_LL) ? 1 : 0, lli, ld);
  return true;
}

inline void modeStateService() {
  char line[112];
  if (modeStateTakeLine(modeStateBits(), line, sizeof(line))) Serial.println(line);
}
#endif

// BLE-RSSI im Hauptdurchlauf: bei Mac-Verbindung alle BLE_RSSI_INTERVAL_MS eine Abfrage senden (das Ergebnis kommt
// asynchron) und jedes neue Ergebnis als "BLE_RSSI:<dBm>" auf USB-Serial ausgeben (nie über BLE). Ohne Verbindung
// oder im Config Mode kein Zugriff; der Zustand wird gelöscht und einmalig "BLE_RSSI:none" gemeldet, damit die App
// den alten Wert nicht weiter zeigt.
inline void bleRssiService(BleRssiState &st, bool connected, unsigned long now, bool (*request)()) {
  if (!connected) {
    if (st.valid || st.requested || st.pending) {
      const bool hadValue = st.valid;
      bleRssiReset(st);
      if (hadValue) Serial.println("BLE_RSSI:none");
    }
    return;
  }
  if (bleRssiRequestDue(st, now)) {
    // pending vor der Abfrage setzen: das GAP-Ergebnis kann im BLE-Task eintreffen, bevor request() zurückkehrt
    st.pending = true;
    if (request && request()) bleRssiRequestSent(st, now);
    else st.pending = false;
  }
  if (st.noneDue) {
    st.noneDue = false;
    Serial.println("BLE_RSSI:none");
  }
  char line[32];
  if (bleRssiTakeLine(st, line, sizeof(line))) Serial.println(line);
}

// Host-LEDs im Hauptdurchlauf: neue Zeile "HOST_LEDS:{...}" auf USB-Serial (nie über BLE) und Onboard-LED
// (GPIO 22) nach Setting. Ohne Setting bleibt der Pin unberührt.
inline void hostLedsService(HostLedsState &st) {
  static int8_t lastLevel = -1;
  char line[64];
  const uint8_t bits = st.bits;  // einmal lesen: Zeile und LED zeigen denselben Stand
  if (hostLedsTakeLine(st, bits, line, sizeof(line))) Serial.println(line);
  uint8_t level = hostLedPinLevel(bits, capsLedEnabled != 0);
  if (!capsLedEnabled) {
    if (lastLevel == 0) { digitalWrite(HOST_LED_PIN, 1); lastLevel = 1; }  // Setting aus: LED löschen
    return;
  }
  if (lastLevel != (int8_t)level) {
    pinMode(HOST_LED_PIN, OUTPUT);
    digitalWrite(HOST_LED_PIN, level);
    lastLevel = (int8_t)level;
  }
}

bool saveCapsLedToNVS(uint8_t on) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("caps_led", on) > 0;
  preferences.end();
  if (ok) capsLedEnabled = on;
  Serial.printf("NVS: Caps-Lock-LED %s: %u\n", ok ? "gespeichert" : "FEHLER", on);
  return ok;
}

bool saveHoldTapModeToNVS(uint8_t mode) {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("hold_mode", mode) > 0;
  preferences.end();
  if (ok) holdTapMode = mode;
  Serial.printf("NVS: Mod-Tap-Modus %s: %u\n", ok ? "gespeichert" : "FEHLER", mode);
  return ok;
}

// NVS-Format der Combos ("combos_v2"): 2 Bytes Kopf (COMBO_NVS_VERSION, COMBO_NVS_RECORD_BYTES), danach je Combo ein
// Satz fester Länge:
//   0 r1, 1 c1, 2 r2, 3 c2, 4 behavior, 5..6 action (little endian), 7 layerMask (Bit i = Ebene i),
//   8 r3, 9 c3 (dritte Taste, 0xFF = keine; Hälften-Combo: 8 = COMBO_NVS_SIDE_MARK, 9 = sideFlags), 10..11 eigenes Fenster in ms (little endian, 0 = comboTimeoutMs)
// Das alte Format ("combos_data") hat 8 Bytes je Combo (Padding vor action) und bleibt lesbar (Ebenenmaske = alle Ebenen).
bool saveCombosToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = true;
  if (numCombos > 0) {
    uint8_t buf[2 + MAX_COMBOS * COMBO_NVS_RECORD_BYTES];
    size_t len = 2 + (size_t)numCombos * COMBO_NVS_RECORD_BYTES;
    buf[0] = COMBO_NVS_VERSION;
    for (int i = 0; i < numCombos; i++) if (comboIsBilateral(i)) buf[0] = COMBO_NVS_VERSION_SIDE;
    buf[1] = COMBO_NVS_RECORD_BYTES;
    for (int i = 0; i < numCombos; i++) {
      uint8_t *rec = buf + 2 + i * COMBO_NVS_RECORD_BYTES;
      rec[0] = userCombos[i].r1;
      rec[1] = userCombos[i].c1;
      rec[2] = userCombos[i].r2;
      rec[3] = userCombos[i].c2;
      rec[4] = userCombos[i].behavior;
      rec[5] = (uint8_t)(userCombos[i].action & 0xFF);
      rec[6] = (uint8_t)(userCombos[i].action >> 8);
      rec[7] = userCombos[i].layerMask;
      rec[8] = comboIsBilateral(i) ? COMBO_NVS_SIDE_MARK : userCombos[i].r3;
      rec[9] = comboIsBilateral(i) ? userCombos[i].sideFlags : userCombos[i].c3;
      rec[10] = (uint8_t)(userCombos[i].windowMs & 0xFF);
      rec[11] = (uint8_t)(userCombos[i].windowMs >> 8);
    }
    // Reihenfolge: neues Blob, altes Blob entfernen, Zähler. Das Laden nimmt die Anzahl aus der Länge des neuen
    // Blobs und bevorzugt ein gültiges altes Blob. Zwischenstände: nach dem Blob gilt noch der alte Stand; nach dem
    // Entfernen gilt das neue Blob (auch mit altem Zähler); ein Fehler davor lässt den alten Stand unverändert.
    ok = (preferences.putBytes("combos_v2", buf, len) == len);
    if (ok && preferences.isKey("combos_data")) ok = preferences.remove("combos_data");
    if (ok) ok = preferences.putUChar("num_combos", numCombos) > 0;
  } else {
    // Leere Liste: zuerst der Zähler 0 (er entscheidet beim Laden), die Blobs nur nach Erfolg entfernen
    ok = preferences.putUChar("num_combos", 0) > 0;
    if (ok) {
      preferences.remove("combos_v2");
      if (preferences.isKey("combos_data")) preferences.remove("combos_data");
    }
  }
  preferences.end();
  Serial.printf("NVS: %d Combos %s.\n", numCombos, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

bool saveAltRepeatsToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  // Daten zuerst, Anzahl zuletzt: ein Fehler beim Schreiben der Daten lässt die alte Anzahl nicht mit neuen Daten stehen
  bool ok = true;
  size_t len = numAltRepeats * sizeof(AltRepeatPair);
  if (len > 0) {
    ok = preferences.putBytes("altrep_data", userAltRepeats, len) == len;
  } else {
    preferences.remove("altrep_data");
  }
  if (ok) ok = preferences.putUChar("num_altrep", numAltRepeats) > 0;
  preferences.end();
  Serial.printf("NVS: %d Alt-Repeat-Paare %s.\n", numAltRepeats, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

bool saveLeaderSeqsToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  // Daten zuerst, Anzahl zuletzt: ein Fehler beim Schreiben der Daten lässt die alte Anzahl nicht mit neuen Daten stehen
  bool ok = true;
  size_t len = numLeaderSeqs * sizeof(LeaderSeq);
  if (len > 0) {
    ok = preferences.putBytes("leader_data", userLeaderSeqs, len) == len;
  } else {
    preferences.remove("leader_data");
  }
  if (ok) ok = preferences.putUChar("num_leader", numLeaderSeqs) > 0;
  preferences.end();
  Serial.printf("NVS: %d Leader-Folgen %s.\n", numLeaderSeqs, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

bool saveKeyPairsToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("num_pairs", numKeyPairs) > 0;
  size_t len = numKeyPairs * sizeof(KeyPair);
  // Leere Liste: putBytes mit Länge 0 meldet 0 Bytes, das ist kein Fehler
  if (len > 0) {
    ok = (preferences.putBytes("pairs_data", userKeyPairs, len) == len) && ok;
  } else {
    preferences.remove("pairs_data");
  }
  preferences.end();
  Serial.printf("NVS: %d Tastenpaare %s.\n", numKeyPairs, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

#ifdef DACTYL_KEY_OVERRIDES
bool saveKeyOverridesToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  // Daten zuerst, Anzahl zuletzt: ein Fehler beim Schreiben der Daten lässt die alte Anzahl nicht mit neuen Daten stehen
  bool ok = true;
  size_t len = numKeyOverrides * KEY_OVERRIDE_NVS_RECORD_BYTES;
  // Leere Liste: putBytes mit Länge 0 meldet 0 Bytes, das ist kein Fehler
  if (len > 0) {
    uint8_t raw[MAX_KEY_OVERRIDES * KEY_OVERRIDE_NVS_RECORD_BYTES];
    for (uint8_t i = 0; i < numKeyOverrides; i++) {
      uint8_t *r = raw + i * KEY_OVERRIDE_NVS_RECORD_BYTES;
      r[0] = userKeyOverrides[i].mods; r[1] = userKeyOverrides[i].key;
      r[2] = userKeyOverrides[i].replacement; r[3] = userKeyOverrides[i].layerMask;
    }
    ok = preferences.putBytes("ovr_v2", raw, len) == len;
  } else {
    preferences.remove("ovr_v2");
  }
  // Das alte Format entfällt: ovr_v2 ersetzt es
  if (ok) preferences.remove("ovr_data");
  if (ok) ok = preferences.putUChar("num_ovr", numKeyOverrides) > 0;
  preferences.end();
  Serial.printf("NVS: %d Tasten-Überschreibungen %s.\n", numKeyOverrides, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}
#endif

// Nur die belegten Schritte speichern (kompakt), nicht das volle Array: spart NVS-Einträge
bool saveMacrosToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  static MacroStep packed[MAX_MACROS * MAX_MACRO_STEPS];
  size_t total = 0;
  for (int i = 0; i < numMacros; i++) {
    for (int j = 0; j < macroLengths[i]; j++) packed[total++] = userMacros[i][j];
  }
  // num_macros zuerst entfernen und zuletzt schreiben: ein Abbruch dazwischen lädt beim Start die
  // einkompilierten Makros, nie eine Mischung aus alter Anzahl und neuen Längen oder Daten
  preferences.remove("num_macros");
  bool ok = true;
  // Leere Daten: putBytes mit Länge 0 meldet 0 Bytes, deshalb den Schlüssel entfernen
  if (numMacros > 0) {
    ok = preferences.putBytes("macro_lens", macroLengths, numMacros) == numMacros;
  } else {
    preferences.remove("macro_lens");
  }
  size_t bytes = total * sizeof(MacroStep);
  if (bytes > 0) {
    ok = (preferences.putBytes("macros_data", packed, bytes) == bytes) && ok;
  } else {
    preferences.remove("macros_data");
  }
  if (numMacros > 0) {
    uint8_t rep[MAX_MACROS] = {0};
    for (int i = 0; i < numMacros; i++) rep[i] = userMacroRepeat[i] ? 1 : 0;
    ok = (preferences.putBytes("macro_rep", rep, numMacros) == numMacros) && ok;
  } else {
    preferences.remove("macro_rep");
  }
  if (ok) ok = preferences.putUChar("num_macros", numMacros) > 0;
  preferences.end();
  Serial.printf("NVS: %d Makros %s.\n", numMacros, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

bool saveLayerNameToNVS(int idx, String name) {
  if (idx < 0 || idx >= NUM_LAYERS) return false;
  if (!preferences.begin("dactyl", false)) return false;
  String k = "name_" + String(idx);
  bool ok = preferences.putString(k.c_str(), name) == name.length();
  preferences.end();
  if (ok) layerNames[idx] = name;
  Serial.printf("NVS: Layer %d Name %s: %s\n", idx, ok ? "gespeichert" : "FEHLER", name.c_str());
  return ok;
}
