#pragma once
/*
 * DactylNvsLoad.h — Fingerabdruck der Defaults und loadKeymapFromNVS().
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

// FNV-1a-Prüfsumme über die EINKOMPILIERTEN Defaults (KEYMAP + HOLDMAP vor dem NVS-Laden) und
// KEYMAP_DEFAULTS_ID. Die ID ist im Repository 0; "Auf Dactyl flashen" (server.py) setzt bei jedem Flash
// aus der App eine neue ID. Ein Flash aus der App übernimmt so immer die App-Belegung, ein Flash aus
// dem Repository (ID 0) behält die Belegung im NVS (loadKeymapFromNVS vergleicht die ID, nicht den Fingerprint).
// DTAPMAP zählt nur mit, wenn sie belegt ist: eine leere DTAPMAP ergibt den Fingerprint älterer Firmware,
// sonst würde das erste Update auf diese Firmware die gespeicherte Belegung überschreiben.
uint32_t keymapDefaultsFingerprint() {
  uint32_t h = 2166136261u;
  const uint32_t id = KEYMAP_DEFAULTS_ID;
  bool hasDtap = false;
  const uint8_t* dtapBytes = (const uint8_t*)DTAPMAP;
  for (size_t i = 0; i < sizeof(DTAPMAP); i++) {
    if (dtapBytes[i] != 0) { hasDtap = true; break; }
  }
  // TAPTERMMAP zählt wie DTAPMAP nur mit, wenn sie belegt ist (Fingerprint älterer Firmware bleibt gleich)
  // HOLDFLAVORMAP und QUICKTAPMAP ebenso
  // TTAPMAP ebenso (zuletzt angehängt, damit der Fingerprint ohne Dreifach-Tipp-Aktion unverändert bleibt)
  const uint8_t* parts[8] = { (const uint8_t*)KEYMAP, (const uint8_t*)HOLDMAP, dtapBytes, (const uint8_t*)&id, (const uint8_t*)TAPTERMMAP, (const uint8_t*)HOLDFLAVORMAP, (const uint8_t*)QUICKTAPMAP, (const uint8_t*)TTAPMAP };
  const size_t sizes[8] = { sizeof(KEYMAP), sizeof(HOLDMAP), hasDtap ? sizeof(DTAPMAP) : 0, sizeof(id), anyKeyTapTerm() ? sizeof(TAPTERMMAP) : 0, anyKeyHoldFlavor() ? sizeof(HOLDFLAVORMAP) : 0, anyKeyQuickTap() ? sizeof(QUICKTAPMAP) : 0, anyKeyTtap() ? sizeof(TTAPMAP) : 0 };
  for (int p = 0; p < 8; p++) {
    for (size_t i = 0; i < sizes[p]; i++) {
      h ^= parts[p][i];
      h *= 16777619u;
    }
  }
  return h;
}

void loadKeymapFromNVS() {
  nvsCompiledIn.tapTerms = anyKeyTapTerm();
  nvsCompiledIn.ttaps = anyKeyTtap();
  nvsCompiledIn.holdFlavors = anyKeyHoldFlavor();
  nvsCompiledIn.quickTaps = anyKeyQuickTap();
  preferences.begin("dactyl", false);
  uint32_t defaultsHash = keymapDefaultsFingerprint();
  bool hasStoredHash = preferences.isKey("defaults_fp");
  uint32_t storedHash = hasStoredHash ? preferences.getUInt("defaults_fp", 0) : 0;
  bool hasKeymap = preferences.isKey("keymap") && preferences.getBytesLength("keymap") == sizeof(KEYMAP);

  // Angewendete ID (NVS-Key "applied_id"): die letzte Nicht-Null-ID, deren Defaults dieses Gerät übernommen hat.
  bool hasAppliedId = preferences.isKey("applied_id");
  uint32_t appliedId = hasAppliedId ? preferences.getUInt("applied_id", 0) : 0;

  // Defaults übernehmen bei: erstem Start / nach RESET_CONFIG (keine Keymap) oder einer neuen Nicht-Null-ID
  // (Flash aus der App). ID 0 (Flash aus dem Repository) ersetzt nie eine vorhandene Keymap, auch nicht
  // bei geänderten Repository-Defaults. Ohne "applied_id" (Firmware davor) gilt der alte Fingerprint-Vergleich
  // bzw. die fw_build-Migration (ID != 0).
  bool useDefaults = !hasKeymap;
  if (hasKeymap && storedLayoutChecksumInvalid()) {
    Serial.println("NVS: Checksumme ungültig! Verwende Firmware-Defaults.");
    useDefaults = true;
  }
  if (!useDefaults && KEYMAP_DEFAULTS_ID != 0) {
    useDefaults = hasAppliedId ? appliedId != (uint32_t)KEYMAP_DEFAULTS_ID
                               : (hasStoredHash ? storedHash != defaultsHash : true);
  }

  if (useDefaults) {
    Serial.printf("NVS: Neue Default-Belegung (0x%08X). Synchronisiere NVS mit Firmware-Defaults.\n", (unsigned)defaultsHash);
    bool ok = preferences.putBytes("keymap", KEYMAP, sizeof(KEYMAP)) == sizeof(KEYMAP);
    ok = (preferences.putBytes("holdmap", HOLDMAP, sizeof(HOLDMAP)) == sizeof(HOLDMAP)) && ok;
    ok = (preferences.putBytes("dtapmap", DTAPMAP, sizeof(DTAPMAP)) == sizeof(DTAPMAP)) && ok;
    ok = writeTtapsToOpenNVS() && ok;   // vor der Prüfsumme: sie zählt den Schlüssel mit
    // Eigene Tapping-Terme gehören zur Belegung: gespeicherte durch die einkompilierten ersetzen
    ok = writeLayoutCrcOrDropOpenNVS(ok) && ok;
    ok = writeTapTermsToOpenNVS() && ok;
    ok = writeHoldFlavorsToOpenNVS() && ok;
    ok = writeQuickTapsToOpenNVS() && ok;
    // Neue App-Belegung über einer gespeicherten Keymap: sie verweist auf die einkompilierten Tastenpaare (PAIR_n),
    // alte Paare aus dem NVS daher verwerfen. Ohne Keymap (erster Start) gibt es nichts zu ersetzen.
    if (hasKeymap) {
      preferences.remove("num_pairs");
      preferences.remove("pairs_data");
#ifdef DACTYL_KEY_OVERRIDES
      // Überschreibungen kommen mit der App-Belegung mit: die einkompilierte Liste ersetzt die gespeicherte
      preferences.remove("num_ovr");
      preferences.remove("ovr_data");
      preferences.remove("ovr_v2");
#endif
      // Leader-Folgen verweisen auf Tastenpaare und Makros: die einkompilierte Liste ersetzt die gespeicherte
      preferences.remove("num_leader");
      preferences.remove("num_altrep");
      preferences.remove("altrep_data");
      preferences.remove("leader_data");
      // Makros ebenso: MACRO_n verweist auf die einkompilierten Makros
      preferences.remove("num_macros");
      preferences.remove("macro_lens");
      preferences.remove("macro_rep");
      preferences.remove("macros_data");
    }
    // Fingerprint zuletzt und nur nach vollständigem Schreiben: sonst beim nächsten Start erneut versuchen
    // Angewendete ID vor dem Fingerprint schreiben: schlägt sie fehl, wiederholt der nächste Start das Übernehmen
    if (KEYMAP_DEFAULTS_ID != 0) {
      ok = (preferences.putUInt("applied_id", (uint32_t)KEYMAP_DEFAULTS_ID) == sizeof(uint32_t)) && ok;
    } else {
      preferences.remove("applied_id");
    }
    if (ok) {
      preferences.putUInt("defaults_fp", defaultsHash);
      preferences.remove("fw_build");
    } else {
      Serial.println("NVS: FEHLER beim Schreiben der Defaults, Wiederholung beim nächsten Start.");
    }
  } else {
    // Gleiche Defaults (reiner Firmware-Flash) oder Migration ohne App-Flash:
    // die im NVS gespeicherte Belegung des Nutzers bleibt erhalten.
    bool hasHoldmap = preferences.isKey("holdmap") && preferences.getBytesLength("holdmap") == sizeof(HOLDMAP);
    // Fehlende Holdmap (älteres Schema oder abgebrochenes Schreiben) mit den einkompilierten Defaults ergänzen
    bool holdmapOk = hasHoldmap || preferences.putBytes("holdmap", HOLDMAP, sizeof(HOLDMAP)) == sizeof(HOLDMAP);
    // Fehlende Doppel-Tipp-Belegung (Firmware vor Tap-Dance) ebenso mit den einkompilierten Defaults ergänzen
    bool hasDtapmap = preferences.isKey("dtapmap") && preferences.getBytesLength("dtapmap") == sizeof(DTAPMAP);
    bool dtapmapOk = hasDtapmap || preferences.putBytes("dtapmap", DTAPMAP, sizeof(DTAPMAP)) == sizeof(DTAPMAP);
    if (!hasStoredHash && holdmapOk && dtapmapOk) {
      preferences.putUInt("defaults_fp", defaultsHash);
      preferences.remove("fw_build");
    }
    // Gleiche ID wie die gespeicherte Belegung (Firmware davor ohne "applied_id"): ID nachtragen
    if (KEYMAP_DEFAULTS_ID != 0 && !hasAppliedId && hasStoredHash && storedHash == defaultsHash) {
      preferences.putUInt("applied_id", (uint32_t)KEYMAP_DEFAULTS_ID);
    }
    preferences.getBytes("keymap", KEYMAP, sizeof(KEYMAP));
    Serial.println("NVS: Gespeicherte Keymap geladen.");
    if (hasHoldmap) {
      preferences.getBytes("holdmap", HOLDMAP, sizeof(HOLDMAP));
    }
    if (hasDtapmap) {
      preferences.getBytes("dtapmap", DTAPMAP, sizeof(DTAPMAP));
    }
    // Dreifach-Tipp-Aktionen: fehlender Schlüssel = einkompilierte Werte (ältere Firmware)
    if (preferences.isKey("ttapmap") && preferences.getBytesLength("ttapmap") == sizeof(TTAPMAP)) {
      preferences.getBytes("ttapmap", TTAPMAP, sizeof(TTAPMAP));
    }
    // Firmware davor ohne Prüfsumme: die geladene Belegung gilt als gültig (ein früherer abgebrochener Schreibvorgang
    // ist ohne Summe nicht erkennbar), Summe nachtragen
    if (!preferences.isKey("keymap_crc") && holdmapOk && dtapmapOk) {
      // Die Summe zählt "ttapmap" mit, sobald ttapmapStored(): den Blob vorher schreiben, sonst meldet der nächste Start
      // eine ungültige Summe und setzt die Belegung zurück
      if (writeTtapsToOpenNVS()) writeLayoutCrcToOpenNVS();
    }
    // Eigene Tapping-Terme: fehlender Schlüssel = einkompilierte Werte; ungültige Werte zählen als 0
    if (preferences.isKey("tapterms") && preferences.getBytesLength("tapterms") == sizeof(TAPTERMMAP)) {
      preferences.getBytes("tapterms", TAPTERMMAP, sizeof(TAPTERMMAP));
      for (int l = 0; l < NUM_LAYERS; l++)
        for (int r = 0; r < NUM_ROWS; r++)
          for (int c = 0; c < NUM_COLS; c++)
            if (!isValidKeyTapTerm(TAPTERMMAP[l][r][c])) TAPTERMMAP[l][r][c] = 0;
    }
    // Eigene Hold-Tap-Varianten: ebenso; ungültige Werte zählen als 0
    if (preferences.isKey("holdflv") && preferences.getBytesLength("holdflv") == sizeof(HOLDFLAVORMAP)) {
      preferences.getBytes("holdflv", HOLDFLAVORMAP, sizeof(HOLDFLAVORMAP));
      for (int l = 0; l < NUM_LAYERS; l++)
        for (int r = 0; r < NUM_ROWS; r++)
          for (int c = 0; c < NUM_COLS; c++)
            if (!isValidKeyHoldFlavor(HOLDFLAVORMAP[l][r][c])) HOLDFLAVORMAP[l][r][c] = 0;
    }
    // Eigene Quick-Tap-Terme: ebenso; ungültige Werte zählen als 0
    if (preferences.isKey("quickflv") && preferences.getBytesLength("quickflv") == sizeof(QUICKTAPMAP)) {
      preferences.getBytes("quickflv", QUICKTAPMAP, sizeof(QUICKTAPMAP));
      for (int l = 0; l < NUM_LAYERS; l++)
        for (int r = 0; r < NUM_ROWS; r++)
          for (int c = 0; c < NUM_COLS; c++)
            if (!isValidKeyQuickTap(QUICKTAPMAP[l][r][c])) QUICKTAPMAP[l][r][c] = 0;
    }
  }
  for (int i = 0; i < NUM_LAYERS; i++) {
    String k = "name_" + String(i);
    if (preferences.isKey(k.c_str())) {
      layerNames[i] = preferences.getString(k.c_str());
      Serial.printf("NVS: Layer %d Name geladen: %s\n", i, layerNames[i].c_str());
    }
  }
  standbyTimeoutMinutes = preferences.isKey("standby_timeout") ? preferences.getUInt("standby_timeout", 5) : 5;
  deepSleepTimeoutMinutes = preferences.isKey("sleep_timeout") ? preferences.getUInt("sleep_timeout", 60) : 60;
  if (preferences.isKey("dev_name")) {
    deviceName = preferences.getString("dev_name", DEFAULT_DEVICE_NAME);
  }
  if (preferences.isKey("debounce")) {
    debounceMs = preferences.getUChar("debounce", 5);
  }
  if (preferences.isKey("combo_to")) {
    comboTimeoutMs = preferences.getUShort("combo_to", 40);
  }
  if (preferences.isKey("tap_term")) {
    uint16_t tt = preferences.getUShort("tap_term", TAPPING_TERM_MS);
    if (tt >= TAPPING_TERM_MIN_MS && tt <= TAPPING_TERM_MAX_MS) tappingTermMs = tt;
  }
  if (preferences.isKey("quick_tap")) {
    uint16_t qt = preferences.getUShort("quick_tap", 0);
    if (qt <= QUICK_TAP_MAX_MS) quickTapMs = qt;
  }
  if (preferences.isKey("leader_to")) {
    uint16_t lt = preferences.getUShort("leader_to", LEADER_TIMEOUT_DEFAULT_MS);
    if (lt >= LEADER_TIMEOUT_MIN_MS && lt <= LEADER_TIMEOUT_MAX_MS) leaderTimeoutMs = lt;
  }
  if (preferences.isKey("osm_to")) {
    uint16_t ot = preferences.getUShort("osm_to", 0);
    if (ot == 0 || (ot >= ONE_SHOT_TIMEOUT_MIN_MS && ot <= ONE_SHOT_TIMEOUT_MAX_MS)) oneShotTimeoutMs = ot;
  }
  if (preferences.isKey("am_layer")) {
    uint8_t am = preferences.getUChar("am_layer", AUTO_MOUSE_LAYER_OFF);
    if (am < NUM_LAYERS || am == AUTO_MOUSE_LAYER_OFF) autoMouseLayer = am;
  }
  if (preferences.isKey("am_to")) {
    uint16_t at = preferences.getUShort("am_to", MOUSE_TIMEOUT_DEFAULT_MS);
    if (at >= MOUSE_TIMEOUT_MIN_MS && at <= MOUSE_TIMEOUT_MAX_MS) mouseTimeoutMs = at;
  }
  if (preferences.isKey("mouse_max")) {
    uint8_t mm = preferences.getUChar("mouse_max", MOUSE_MAX_STEP_DEFAULT);
    if (mm >= MOUSE_MAX_STEP_MIN && mm <= MOUSE_MAX_STEP_MAX) mouseMaxStep = mm;
  }
  if (preferences.isKey("mouse_acc")) {
    uint16_t ma = preferences.getUShort("mouse_acc", MOUSE_ACCEL_DEFAULT_MS);
    if (ma >= MOUSE_ACCEL_MIN_MS && ma <= MOUSE_ACCEL_MAX_MS) mouseAccelMs = ma;
  }
  if (preferences.isKey("layer_to")) {
    uint16_t lt = preferences.getUShort("layer_to", 0);
    if (lt == 0 || (lt >= LAYER_TIMEOUT_MIN_MS && lt <= LAYER_TIMEOUT_MAX_MS)) layerTimeoutMs = lt;
  }
  if (preferences.isKey("ll_to_min")) {
    uint8_t ll = preferences.getUChar("ll_to_min", 0);
    if (ll <= LAYER_LOCK_TIMEOUT_MAX_MIN) layerLockTimeoutMinutes = ll;
  }
  if (preferences.isKey("prior_idle")) {
    uint16_t pi = preferences.getUShort("prior_idle", 0);
    if (pi <= PRIOR_IDLE_MAX_MS) requirePriorIdleMs = pi;
  }
  if (preferences.isKey("chordal")) {
    uint8_t ch = preferences.getUChar("chordal", 0);
    if (ch <= 1) chordalHold = ch;
  }
  if (preferences.isKey("chordal_ex") && preferences.getBytesLength("chordal_ex") == sizeof(uint64_t)) {
    uint64_t ex = 0;
    preferences.getBytes("chordal_ex", &ex, sizeof(ex));
    chordalHoldExclusions = ex & chordalExValidMask();
  }
  if (preferences.isKey("debounce_mode")) {
    uint8_t dm = preferences.getUChar("debounce_mode", 0);
    if (dm <= 1) debounceMode = dm;
  }
  if (preferences.isKey("retro_tap")) {
    uint8_t rt = preferences.getUChar("retro_tap", 0);
    if (rt <= 1) retroTap = rt;
  }
  if (preferences.isKey("nw_layer")) {
    uint8_t nw = preferences.getUChar("nw_layer", 1);
    if (nw < NUM_LAYERS) numWordLayer = nw;
  }
  if (preferences.isKey("boot_layer")) {
    uint8_t bl = preferences.getUChar("boot_layer", 0);
    if (bl < NUM_LAYERS) bootLayer = bl;
  }
  if (preferences.isKey("auto_shift")) {
    uint8_t as = preferences.getUChar("auto_shift", 0);
    if (as <= AUTO_SHIFT_MAX_MODE) autoShift = as;
  }
  if (preferences.isKey("auto_shift_ms")) {
    uint16_t am = preferences.getUShort("auto_shift_ms", AUTO_SHIFT_DEFAULT_MS);
    if (am >= AUTO_SHIFT_MIN_MS && am <= AUTO_SHIFT_MAX_MS) autoShiftMs = am;
  }
  if (preferences.isKey("hold_mode")) {
    uint8_t hm = preferences.getUChar("hold_mode", 0);
    if (hm <= HOLD_MODE_TAP_PREFERRED) holdTapMode = hm;
  }
  // Tri-Layer: gespeicherte Regeln (auch leer nach SET_TRI_LAYER -) überschreiben die einkompilierten
  if (preferences.isKey("tri_n")) {
    uint8_t n = preferences.getUChar("tri_n", 0);
    size_t want = (size_t)n * TRI_LAYER_RULE_BYTES;
    if (n == 0) {
      numTriLayers = 0;
    } else if (n <= TRI_LAYER_MAX_RULES && preferences.getBytesLength("tri_data") == want) {
      uint8_t tmp[TRI_LAYER_MAX_RULES * TRI_LAYER_RULE_BYTES];
      preferences.getBytes("tri_data", tmp, want);
      bool valid = true;
      for (int i = 0; i < n; i++) {
        if (!isValidTriLayerRule(tmp[i * 3], tmp[i * 3 + 1], tmp[i * 3 + 2])) valid = false;
      }
      if (valid) {
        memcpy(triLayerRules, tmp, want);
        numTriLayers = n;
      }
    }
  }
  // Caps-Lock-LED: gespeicherter Wert überschreibt den einkompilierten
  if (preferences.isKey("caps_led")) {
    uint8_t cl = preferences.getUChar("caps_led", 0);
    if (cl <= 1) capsLedEnabled = cl;
  }
  // Tastenpaare: gespeicherte Liste (auch leer nach CLEAR_PAIRS + SAVE_PAIRS) überschreibt die einkompilierte
  if (preferences.isKey("num_pairs")) {
    uint8_t n = preferences.getUChar("num_pairs", 0);
    if (n == 0) {
      numKeyPairs = 0;
    } else if (n <= MAX_KEY_PAIRS && preferences.isKey("pairs_data")) {
      size_t byteLen = preferences.getBytesLength("pairs_data");
      if (byteLen == n * sizeof(KeyPair)) {
        preferences.getBytes("pairs_data", userKeyPairs, n * sizeof(KeyPair));
        numKeyPairs = n;
      } else if (byteLen == n * 2) {
        uint8_t oldPairs[MAX_KEY_PAIRS][2];
        preferences.getBytes("pairs_data", oldPairs, byteLen);
        for (uint8_t i = 0; i < n; i++) {
          userKeyPairs[i].first = oldPairs[i][0];
          userKeyPairs[i].second = oldPairs[i][1];
        }
        numKeyPairs = n;
        preferences.putBytes("pairs_data", userKeyPairs, n * sizeof(KeyPair));
      }
    }
    Serial.printf("NVS: %d Tastenpaare geladen.\n", numKeyPairs);
  }
#ifdef DACTYL_KEY_OVERRIDES
  // Tasten-Überschreibungen: gespeicherte Liste (auch leer nach CLEAR_OVERRIDES + SAVE_OVERRIDES) überschreibt die einkompilierte
  if (preferences.isKey("num_ovr")) {
    uint8_t n = preferences.getUChar("num_ovr", 0);
    if (n == 0) {
      numKeyOverrides = 0;
    } else if (n <= MAX_KEY_OVERRIDES && preferences.isKey("ovr_v2") &&
               preferences.getBytesLength("ovr_v2") == n * KEY_OVERRIDE_NVS_RECORD_BYTES) {
      // ovr_v2: je Eintrag mods, key, replacement, layerMask
      uint8_t raw[MAX_KEY_OVERRIDES * KEY_OVERRIDE_NVS_RECORD_BYTES];
      preferences.getBytes("ovr_v2", raw, n * KEY_OVERRIDE_NVS_RECORD_BYTES);
      KeyOverride loaded[MAX_KEY_OVERRIDES];
      uint8_t valid = 1;
      for (uint8_t i = 0; i < n; i++) {
        const uint8_t *r = raw + i * KEY_OVERRIDE_NVS_RECORD_BYTES;
        loaded[i].mods = r[0]; loaded[i].key = r[1]; loaded[i].replacement = r[2]; loaded[i].layerMask = r[3];
        valid &= keyOverrideValid(r[0], r[1], r[2], r[3]);
      }
      if (valid) {
        memcpy(userKeyOverrides, loaded, n * sizeof(KeyOverride));
        numKeyOverrides = n;
      }
    } else if (n <= MAX_KEY_OVERRIDES && preferences.isKey("ovr_data") &&
               preferences.getBytesLength("ovr_data") == n * KEY_OVERRIDE_NVS_LEGACY_BYTES) {
      // Altes Format ohne Ebenenmaske: gilt auf allen Ebenen
      uint8_t raw[MAX_KEY_OVERRIDES * KEY_OVERRIDE_NVS_LEGACY_BYTES];
      preferences.getBytes("ovr_data", raw, n * KEY_OVERRIDE_NVS_LEGACY_BYTES);
      KeyOverride loaded[MAX_KEY_OVERRIDES];
      uint8_t valid = 1;
      for (uint8_t i = 0; i < n; i++) {
        const uint8_t *r = raw + i * KEY_OVERRIDE_NVS_LEGACY_BYTES;
        loaded[i].mods = r[0]; loaded[i].key = r[1]; loaded[i].replacement = r[2]; loaded[i].layerMask = KEY_OVERRIDE_ALL_LAYERS;
        valid &= keyOverrideValid(r[0], r[1], r[2]);
      }
      if (valid) {
        memcpy(userKeyOverrides, loaded, n * sizeof(KeyOverride));
        numKeyOverrides = n;
      }
    }
    Serial.printf("NVS: %d Tasten-Überschreibungen geladen.\n", numKeyOverrides);
  }
#endif
  // Eigene Alternate-Repeat-Paare: gespeicherte Liste (auch leer nach CLEAR_ALT_REPEATS + SAVE_ALT_REPEATS) überschreibt die einkompilierte
  if (preferences.isKey("num_altrep")) {
    uint8_t n = preferences.getUChar("num_altrep", 0);
    if (n == 0) {
      numAltRepeats = 0;
    } else if (n <= MAX_ALT_REPEATS && preferences.isKey("altrep_data") &&
               preferences.getBytesLength("altrep_data") == n * sizeof(AltRepeatPair)) {
      AltRepeatPair loaded[MAX_ALT_REPEATS];
      preferences.getBytes("altrep_data", loaded, n * sizeof(AltRepeatPair));
      bool valid = true;
      for (uint8_t i = 0; i < n; i++) valid = valid && loaded[i].key != 0 && loaded[i].alt != 0;
      if (valid) {
        memcpy(userAltRepeats, loaded, n * sizeof(AltRepeatPair));
        numAltRepeats = n;
        Serial.printf("NVS: %d Alt-Repeat-Paare geladen.\n", numAltRepeats);
      } else {
        Serial.println("NVS: Alt-Repeat-Paare ungültig, die einkompilierte Liste bleibt.");
      }
    } else {
      Serial.println("NVS: Alt-Repeat-Paare unvollständig (Anzahl und Daten passen nicht), die einkompilierte Liste bleibt.");
    }
  }
  // Leader-Folgen: gespeicherte Liste (auch leer nach CLEAR_LEADER + SAVE_LEADER) überschreibt die einkompilierte
  if (preferences.isKey("num_leader")) {
    uint8_t n = preferences.getUChar("num_leader", 0);
    if (n == 0) {
      numLeaderSeqs = 0;
    } else if (n <= MAX_LEADER_SEQS && preferences.isKey("leader_data") &&
               preferences.getBytesLength("leader_data") == n * sizeof(LeaderSeq)) {
      LeaderSeq loaded[MAX_LEADER_SEQS];
      preferences.getBytes("leader_data", loaded, n * sizeof(LeaderSeq));
      bool valid = true;
      for (uint8_t i = 0; i < n; i++) valid = valid && leaderSeqValid(loaded[i]);
      if (valid) {
        memcpy(userLeaderSeqs, loaded, n * sizeof(LeaderSeq));
        numLeaderSeqs = n;
        Serial.printf("NVS: %d Leader-Folgen geladen.\n", numLeaderSeqs);
      } else {
        Serial.println("NVS: Leader-Folgen ungültig, die einkompilierte Liste bleibt.");
      }
    } else {
      Serial.println("NVS: Leader-Folgen unvollständig (Anzahl und Daten passen nicht), die einkompilierte Liste bleibt.");
    }
  }
  // Makros: gespeicherte Liste (auch leer nach CLEAR_MACROS + SAVE_MACROS) überschreibt die einkompilierte.
  // macros_data enthält nur die belegten Schritte hintereinander, macro_lens die Länge jedes Makros.
  if (preferences.isKey("num_macros")) {
    uint8_t n = preferences.getUChar("num_macros", 0);
    uint8_t lens[MAX_MACROS] = {0};
    bool valid = n <= MAX_MACROS;
    size_t total = 0;
    if (valid && n > 0) {
      valid = preferences.isKey("macro_lens") && preferences.getBytesLength("macro_lens") == n &&
              preferences.getBytes("macro_lens", lens, n) == n;
      for (int i = 0; valid && i < n; i++) {
        valid = lens[i] <= MAX_MACRO_STEPS;
        total += lens[i];
      }
      size_t bytes = total * sizeof(MacroStep);
      if (valid && bytes > 0) {
        valid = preferences.isKey("macros_data") && preferences.getBytesLength("macros_data") == bytes;
      } else if (valid) {
        valid = !preferences.isKey("macros_data");
      }
    }
    if (valid) {
      static MacroStep packed[MAX_MACROS * MAX_MACRO_STEPS];
      if (total > 0) preferences.getBytes("macros_data", packed, total * sizeof(MacroStep));
      size_t pos = 0;
      for (int i = 0; i < MAX_MACROS; i++) {
        macroLengths[i] = i < n ? lens[i] : 0;
        for (int j = 0; j < macroLengths[i]; j++) userMacros[i][j] = packed[pos++];
      }
      numMacros = n;
      // Wiederholen-Flags (ab Stand 39); fehlt der Schlüssel (älterer Stand), läuft kein Makro wiederholt
      uint8_t rep[MAX_MACROS] = {0};
      bool repOk = n > 0 && preferences.isKey("macro_rep") && preferences.getBytesLength("macro_rep") == n &&
                   preferences.getBytes("macro_rep", rep, n) == n;
      for (int i = 0; i < MAX_MACROS; i++) userMacroRepeat[i] = repOk && i < n && rep[i] == 1;
    }
    Serial.printf("NVS: %d Makros geladen.\n", numMacros);
  }
  if (preferences.isKey("num_combos")) {
    uint8_t n = preferences.getUChar("num_combos", 0);
    if (n == 0) {
      // Gespeicherte leere Liste (CLEAR_COMBOS + SAVE_COMBOS) überschreibt die einkompilierten Combos
      numCombos = 0;
      Serial.println("NVS: 0 Combos geladen.");
    } else if (n <= MAX_COMBOS) {
      bool loaded = false;
      // Ein gültiges altes Blob (Länge passt zu num_combos) gewinnt vor combos_v2. Beide Blobs liegen nur vor, wenn
      // ein Speichern vor dem Entfernen des alten Blobs scheiterte (der alte Stand gilt) oder eine ältere Firmware
      // danach geschrieben hat (deren Stand ist der neuere). SAVE_COMBOS entfernt das alte Blob vor dem Zähler.
      if (preferences.isKey("combos_data") && preferences.getBytesLength("combos_data") == n * COMBO_NVS_LEGACY_BYTES) {
        // Altes Format: 8 Bytes je Combo (sizeof des alten KeyCombo: r1, c1, r2, c2, behavior, 1 Byte Padding,
        // action 16 Bit), ohne Ebenenmaske. Die Combo gilt auf allen Ebenen.
        uint8_t legacy[MAX_COMBOS * COMBO_NVS_LEGACY_BYTES];
        size_t sz = n * COMBO_NVS_LEGACY_BYTES;
        if (preferences.getBytes("combos_data", legacy, sz) == sz) {
          numCombos = n;
          for (int i = 0; i < n; i++) {
            const uint8_t *rec = legacy + i * COMBO_NVS_LEGACY_BYTES;
            userCombos[i].r1 = rec[0];
            userCombos[i].c1 = rec[1];
            userCombos[i].r2 = rec[2];
            userCombos[i].c2 = rec[3];
            userCombos[i].behavior = rec[4];
            userCombos[i].action = (uint16_t)(rec[6] | (rec[7] << 8));
            userCombos[i].layerMask = COMBO_ALL_LAYERS;
            userCombos[i].r3 = COMBO_NO_KEY;
            userCombos[i].c3 = COMBO_NO_KEY;
            userCombos[i].windowMs = 0;
            userCombos[i].sideFlags = 0;
          }
          loaded = true;
          Serial.printf("NVS: %d Combos geladen.\n", numCombos);
        }
      }
      if (!loaded && preferences.isKey("combos_v2")) {
        // Neues Format: Kopf (Version, Satzlänge) und je Combo ein Satz fester Länge (siehe COMBO_NVS_*).
        // Die Anzahl folgt aus der Länge des Blobs, nicht aus num_combos: nach einem unterbrochenen Speichern
        // (Blob geschrieben, Zähler nicht) passt der alte Zähler nicht, das Blob ist aber vollständig.
        uint8_t buf[2 + MAX_COMBOS * COMBO_NVS_RECORD_BYTES];
        size_t sz = preferences.getBytesLength("combos_v2");
        size_t blobCount = sz >= 2 ? (sz - 2) / COMBO_NVS_RECORD_BYTES : 0;
        if (sz >= 2 + COMBO_NVS_RECORD_BYTES && (sz - 2) % COMBO_NVS_RECORD_BYTES == 0 && blobCount <= MAX_COMBOS &&
            preferences.getBytes("combos_v2", buf, sz) == sz && (buf[0] == COMBO_NVS_VERSION || buf[0] == COMBO_NVS_VERSION_SIDE) &&
            buf[1] == COMBO_NVS_RECORD_BYTES) {
          numCombos = (uint8_t)blobCount;
          for (int i = 0; i < (int)blobCount; i++) {
            const uint8_t *rec = buf + 2 + i * COMBO_NVS_RECORD_BYTES;
            userCombos[i].r1 = rec[0];
            userCombos[i].c1 = rec[1];
            userCombos[i].r2 = rec[2];
            userCombos[i].c2 = rec[3];
            userCombos[i].behavior = rec[4];
            userCombos[i].action = (uint16_t)(rec[5] | (rec[6] << 8));
            userCombos[i].layerMask = rec[7] ? rec[7] : COMBO_ALL_LAYERS;
            // Dritte Taste: gültig nur als Paar innerhalb der Matrix, sonst keine. Fenster 0 = comboTimeoutMs.
            // Hälften-Combo: Byte 8 = COMBO_NVS_SIDE_MARK, Byte 9 = sideFlags (genau eine Taste links); sie hat keine dritte Taste
            bool sideOk = buf[0] == COMBO_NVS_VERSION_SIDE && rec[8] == COMBO_NVS_SIDE_MARK && (rec[9] == COMBO_SIDE_KEY1_LEFT || rec[9] == COMBO_SIDE_KEY2_LEFT);
            bool thirdOk = !sideOk && rec[8] < NUM_ROWS && rec[9] < NUM_COLS &&
                           !(rec[8] == rec[0] && rec[9] == rec[1]) && !(rec[8] == rec[2] && rec[9] == rec[3]);
            userCombos[i].r3 = thirdOk ? rec[8] : COMBO_NO_KEY;
            userCombos[i].c3 = thirdOk ? rec[9] : COMBO_NO_KEY;
            userCombos[i].sideFlags = sideOk ? rec[9] : 0;
            uint16_t w = (uint16_t)(rec[10] | (rec[11] << 8));
            userCombos[i].windowMs = (w >= COMBO_WINDOW_MIN && w <= COMBO_WINDOW_MAX) ? w : 0;
          }
          loaded = true;
          Serial.printf("NVS: %d Combos geladen (v2).\n", numCombos);
        }
      }
      if (loaded) comboRuntime.reset();
    }
  }
  Serial.printf("NVS: Timeouts & Settings geladen: Standby=%u Min, DeepSleep=%u Min, Debounce=%u ms, ComboTO=%u ms, TappingTerm=%u ms, HoldMode=%u, ChordalHold=%u, Name='%s'\n",
    standbyTimeoutMinutes, deepSleepTimeoutMinutes, debounceMs, comboTimeoutMs, tappingTermMs, holdTapMode, (unsigned)chordalHold, deviceName.c_str());
  preferences.end();
}
