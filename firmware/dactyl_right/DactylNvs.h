// NVS-Persistenz der Belegung (logicHeaderSplit): Blobs TTAPMAP, TAPTERMMAP, HOLDFLAVORMAP, QUICKTAPMAP, die Prüfsumme
// keymap_crc und saveKeymapToNVS(). Wird nur von DactylLogic.h eingebunden und braucht dessen Zustand
// (KEYMAP, HOLDMAP, DTAPMAP, preferences).
#pragma once

// Einkompilierte Defaults mit Werten je Zusatzkarte (gesetzt am Anfang von loadKeymapFromNVS, bevor der NVS die Karten
// überschreibt). Eine leere Karte speichert dann einen Null-Blob, sonst kämen die einkompilierten Werte beim Start zurück.
// Bewusst kein Teil von oslClearAll(): der Zustand gehört zum Laden der Belegung, nicht zu gehaltenen Eingaben.
struct NvsCompiledInState {
  bool ttaps = false;         // TTAPMAP
  bool tapTerms = false;      // TAPTERMMAP
  bool holdFlavors = false;   // HOLDFLAVORMAP
  bool quickTaps = false;     // QUICKTAPMAP
  void reset() { *this = NvsCompiledInState(); }
  bool operator==(const NvsCompiledInState &o) const {
    return ttaps == o.ttaps && tapTerms == o.tapTerms && holdFlavors == o.holdFlavors && quickTaps == o.quickTaps;
  }
};
NvsCompiledInState nvsCompiledIn;

// true, wenn mindestens eine Taste eine Dreifach-Tipp-Aktion hat (TTAPMAP)
bool anyKeyTtap() {
  for (int l = 0; l < NUM_LAYERS; l++)
    for (int r = 0; r < NUM_ROWS; r++)
      for (int c = 0; c < NUM_COLS; c++)
        if (TTAPMAP[l][r][c] != 0) return true;
  return false;
}

// true, wenn der Schlüssel "ttapmap" im NVS steht oder stehen soll: mit belegter TTAPMAP, oder wenn die einkompilierten
// Defaults selbst Aktionen tragen (dann speichert eine leere TTAPMAP einen Null-Blob, sonst kämen sie beim Start zurück).
// Die Prüfsumme keymap_crc zählt TTAPMAP genau dann mit.
bool ttapmapStored() { return anyKeyTtap() || nvsCompiledIn.ttaps; }

// Schreibt TTAPMAP als Blob "ttapmap" in den geöffneten Namespace "dactyl"; ohne Bedarf entfällt der Schlüssel
// (fehlend = einkompilierte Werte, ältere Firmware).
bool writeTtapsToOpenNVS() {
  if (!ttapmapStored()) {
    if (preferences.isKey("ttapmap")) preferences.remove("ttapmap");
    return true;
  }
  return preferences.putBytes("ttapmap", TTAPMAP, sizeof(TTAPMAP)) == sizeof(TTAPMAP);
}

// true, wenn mindestens eine Taste einen eigenen Tapping-Term hat
bool anyKeyTapTerm() {
  for (int l = 0; l < NUM_LAYERS; l++)
    for (int r = 0; r < NUM_ROWS; r++)
      for (int c = 0; c < NUM_COLS; c++)
        if (TAPTERMMAP[l][r][c] != 0) return true;
  return false;
}

// Schreibt TAPTERMMAP in den geöffneten Namespace "dactyl". Ohne eigene Werte entfällt der Schlüssel
// "tapterms": ein fehlender Schlüssel heißt "einkompilierte Werte" (altes Verhalten). Tragen die
// einkompilierten Defaults selbst Terme, speichert ein leeres TAPTERMMAP einen Null-Blob, sonst
// kämen die einkompilierten Terme beim nächsten Start zurück.
bool writeTapTermsToOpenNVS() {
  if (!anyKeyTapTerm() && !nvsCompiledIn.tapTerms) {
    if (preferences.isKey("tapterms")) preferences.remove("tapterms");
    return true;
  }
  return preferences.putBytes("tapterms", TAPTERMMAP, sizeof(TAPTERMMAP)) == sizeof(TAPTERMMAP);
}

// true, wenn mindestens eine Taste eine eigene Hold-Tap-Variante hat
bool anyKeyHoldFlavor() {
  for (int l = 0; l < NUM_LAYERS; l++)
    for (int r = 0; r < NUM_ROWS; r++)
      for (int c = 0; c < NUM_COLS; c++)
        if (HOLDFLAVORMAP[l][r][c] != 0) return true;
  return false;
}

// Schreibt HOLDFLAVORMAP als Blob "holdflv" in den geöffneten Namespace "dactyl". Ohne eigene Werte entfällt der
// Schlüssel (fehlend = einkompilierte Werte); tragen die einkompilierten Defaults selbst Varianten, speichert eine
// leere HOLDFLAVORMAP einen Null-Blob, sonst kämen sie beim nächsten Start zurück.
bool writeHoldFlavorsToOpenNVS() {
  if (!anyKeyHoldFlavor() && !nvsCompiledIn.holdFlavors) {
    if (preferences.isKey("holdflv")) preferences.remove("holdflv");
    return true;
  }
  return preferences.putBytes("holdflv", HOLDFLAVORMAP, sizeof(HOLDFLAVORMAP)) == sizeof(HOLDFLAVORMAP);
}

// true, wenn mindestens eine Taste einen eigenen Quick-Tap-Term hat
bool anyKeyQuickTap() {
  for (int l = 0; l < NUM_LAYERS; l++)
    for (int r = 0; r < NUM_ROWS; r++)
      for (int c = 0; c < NUM_COLS; c++)
        if (QUICKTAPMAP[l][r][c] != 0) return true;
  return false;
}

// Schreibt QUICKTAPMAP als Blob "quickflv" in den geöffneten Namespace "dactyl" (Regeln wie writeHoldFlavorsToOpenNVS)
bool writeQuickTapsToOpenNVS() {
  if (!anyKeyQuickTap() && !nvsCompiledIn.quickTaps) {
    if (preferences.isKey("quickflv")) preferences.remove("quickflv");
    return true;
  }
  return preferences.putBytes("quickflv", QUICKTAPMAP, sizeof(QUICKTAPMAP)) == sizeof(QUICKTAPMAP);
}

// CRC32 (IEEE, reflektiert) über KEYMAP + HOLDMAP + DTAPMAP (+ TTAPMAP, nur wenn belegt: ttapmapStored). Der NVS-Schlüssel "keymap_crc" hält die Summe
// der zuletzt vollständig geschriebenen Belegung; eine abgebrochene oder beschädigte Schreibung fällt beim Start auf.
uint32_t nvsCrc32Update(uint32_t crc, const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return crc;
}

uint32_t nvsLayoutCrcOfRam() {
  uint32_t crc = 0xFFFFFFFFu;
  crc = nvsCrc32Update(crc, (const uint8_t*)KEYMAP, sizeof(KEYMAP));
  crc = nvsCrc32Update(crc, (const uint8_t*)HOLDMAP, sizeof(HOLDMAP));
  crc = nvsCrc32Update(crc, (const uint8_t*)DTAPMAP, sizeof(DTAPMAP));
  if (ttapmapStored()) crc = nvsCrc32Update(crc, (const uint8_t*)TTAPMAP, sizeof(TTAPMAP));
  return ~crc;
}

bool writeLayoutCrcToOpenNVS() {
  return preferences.putUInt("keymap_crc", nvsLayoutCrcOfRam()) == sizeof(uint32_t);
}

// Schreibt die Summe nur, wenn alle drei Blobs geschrieben wurden. Nach einem fehlgeschlagenen Schreiben passen
// die alten Blobs nicht zur Summe der neuen RAM-Daten: der Schlüssel entfällt, damit der nächste Start die
// gespeicherte Belegung behält (ungeprüft wie Firmware davor) statt sie zurückzusetzen.
bool writeLayoutCrcOrDropOpenNVS(bool blobsOk) {
  if (blobsOk) return writeLayoutCrcToOpenNVS();
  return preferences.remove("keymap_crc");
}

// true, wenn "keymap_crc" existiert und die gespeicherten Blobs nicht dazu passen (fehlend, falsche Länge oder
// andere Summe). Ohne "keymap_crc" (Firmware davor) gibt es nichts zu prüfen: false.
bool storedLayoutChecksumInvalid() {
  if (!preferences.isKey("keymap_crc")) return false;
  // "ttapmap" zählt mit, wenn der Schlüssel steht (der Schreiber entfernt ihn ohne Bedarf)
  const char* keys[4] = { "keymap", "holdmap", "dtapmap", "ttapmap" };
  const size_t sizes[4] = { sizeof(KEYMAP), sizeof(HOLDMAP), sizeof(DTAPMAP), sizeof(TTAPMAP) };
  uint32_t crc = 0xFFFFFFFFu;
  uint8_t buf[sizeof(KEYMAP) > sizeof(HOLDMAP) ? sizeof(KEYMAP) : sizeof(HOLDMAP)];
  const int count = preferences.isKey("ttapmap") ? 4 : 3;
  for (int i = 0; i < count; i++) {
    if (!preferences.isKey(keys[i]) || preferences.getBytesLength(keys[i]) != sizes[i] || sizes[i] > sizeof(buf)) return true;
    preferences.getBytes(keys[i], buf, sizes[i]);
    crc = nvsCrc32Update(crc, buf, sizes[i]);
  }
  return ~crc != preferences.getUInt("keymap_crc", 0);
}

bool saveKeymapToNVS() {
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putBytes("keymap", KEYMAP, sizeof(KEYMAP)) == sizeof(KEYMAP);
  ok = (preferences.putBytes("holdmap", HOLDMAP, sizeof(HOLDMAP)) == sizeof(HOLDMAP)) && ok;
  ok = (preferences.putBytes("dtapmap", DTAPMAP, sizeof(DTAPMAP)) == sizeof(DTAPMAP)) && ok;
  ok = writeTtapsToOpenNVS() && ok;   // vor der Prüfsumme: sie zählt den Schlüssel mit
  ok = writeLayoutCrcOrDropOpenNVS(ok) && ok;
  ok = writeTapTermsToOpenNVS() && ok;
  ok = writeHoldFlavorsToOpenNVS() && ok;
  ok = writeQuickTapsToOpenNVS() && ok;
  preferences.end();
  Serial.println(ok ? "NVS: Keymap gespeichert." : "NVS: FEHLER beim Speichern der Keymap!");
  return ok;
}
