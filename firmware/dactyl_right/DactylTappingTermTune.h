#pragma once
/*
 * DactylTappingTermTune.h — Tapping-Term-Tasten (ACT_TT_UP, ACT_TT_DOWN): Zustand (TappingTermTuneState) und Logik.
 *
 * Kein eigenständiger Header: er braucht tappingTermMs, Serial und die Grenzen aus DactylCommon.h und wird von
 * DactylLogic.h an der Stelle der früheren Logik eingebunden. Details: FEATURES.md, Abschnitt "Tapping term tune keys".
 */

// -----------------------------------------------------------------------------
// Tapping-Term-Tasten (ACT_TT_UP, ACT_TT_DOWN)
// -----------------------------------------------------------------------------
// Ein Tipp auf TT_UP / TT_DOWN ändert tappingTermMs dieser Hälfte um TT_STEP_MS innerhalb TAPPING_TERM_MIN_MS..MAX_MS, nur im RAM.
// Der Tipp wirkt beim Loslassen. Werden beide Tasten zugleich gehalten, wirkt keine als Tipp; nach TT_SAVE_HOLD_MS speichert
// ttExpire den Wert im NVS. Ohne Speichern gilt nach einem Neustart wieder der NVS-Wert.
bool saveTappingTermToNVS(uint16_t ms);

struct TappingTermTuneState {
  bool upHeld = false;
  bool downHeld = false;
  bool chord = false;             // beide Tasten waren zugleich gehalten (kein Tipp, bis beide losgelassen sind)
  bool saved = false;
  unsigned long chordMs = 0;

  void reset() { *this = TappingTermTuneState(); }
  bool operator==(const TappingTermTuneState &o) const {
    return upHeld == o.upHeld && downHeld == o.downHeld && chord == o.chord && saved == o.saved && chordMs == o.chordMs;
  }
};
TappingTermTuneState ttTune;

// Zentraler Rücksetzpfad (oslClearAll: RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode)
void ttReset() { ttTune.reset(); }

void ttPress(uint16_t a, unsigned long now) {
  if (a == ACT_TT_UP) ttTune.upHeld = true; else ttTune.downHeld = true;
  if (ttTune.upHeld && ttTune.downHeld) {
    ttTune.chord = true;
    ttTune.saved = false;
    ttTune.chordMs = now;
  }
}

void ttRelease(uint16_t a) {
  if (!(a == ACT_TT_UP ? ttTune.upHeld : ttTune.downHeld)) return;   // nach ttReset (RELEASE_ALL) ändert das späte Loslassen nichts
  bool wasChord = ttTune.chord;
  if (a == ACT_TT_UP) ttTune.upHeld = false; else ttTune.downHeld = false;
  if (!wasChord) {
    int next = (int)tappingTermMs + (a == ACT_TT_UP ? TT_STEP_MS : -TT_STEP_MS);
    if (next < TAPPING_TERM_MIN_MS) next = TAPPING_TERM_MIN_MS;
    if (next > TAPPING_TERM_MAX_MS) next = TAPPING_TERM_MAX_MS;
    tappingTermMs = (uint16_t)next;
    Serial.printf("TAPPING_TERM: %u ms (RAM)\n", (unsigned)tappingTermMs);
  }
  if (!ttTune.upHeld && !ttTune.downHeld) { ttTune.chord = false; ttTune.saved = false; }
}

// Aufruf in loop(): beide Tasten TT_SAVE_HOLD_MS gehalten speichern den Wert einmal
void ttExpire(unsigned long now) {
  if (!ttTune.chord || ttTune.saved || !ttTune.upHeld || !ttTune.downHeld) return;
  if ((unsigned long)(now - ttTune.chordMs) < TT_SAVE_HOLD_MS) return;
  ttTune.saved = true;
  saveTappingTermToNVS(tappingTermMs);
}
