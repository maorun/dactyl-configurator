#pragma once
/*
 * DactylDeepSleep.h — Deep-sleep key (ACT_DEEP_SLEEP): Zustand (DeepSleepKeyState) und Logik.
 *
 * Kein eigenständiger Header: DactylLogic.h bindet ihn an der Stelle der früheren Logik ein.
 * Details: FEATURES.md, Abschnitt "Deep-sleep key".
 */

// -----------------------------------------------------------------------------
// Deep-sleep key (ACT_DEEP_SLEEP)
// -----------------------------------------------------------------------------
// Jede Hälfte schläft für sich: Der Druck merkt den Schlaf nur an der eigenen Hälfte vor. Der Master schickt beim
// enterDeepSleep() SPLIT_OP_SLEEP an die linke Hälfte. Der Zustand liegt nur im RAM.
struct DeepSleepKeyState {
  bool requested = false;

  void reset() { *this = DeepSleepKeyState(); }
  bool operator==(const DeepSleepKeyState &o) const { return requested == o.requested; }
};
DeepSleepKeyState deepSleepKey;

// Zentraler Rücksetzpfad (oslClearAll: RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode; Standby beider Hälften)
void deepSleepClear() { deepSleepKey.reset(); }

// Aufruf in loop(): true genau einmal, sobald eine Anforderung vorliegt und keine Taste mehr gehalten ist
// (keyState und rawKeyState beider Seiten des Aufrufers). Im Config Mode verfällt die Anforderung.
bool deepSleepKeyDue(bool configMode, bool anyKeyHeld) {
  if (!deepSleepKey.requested) return false;
  if (configMode) { deepSleepKey.reset(); return false; }
  if (anyKeyHeld) return false;
  deepSleepKey.reset();
  return true;
}
