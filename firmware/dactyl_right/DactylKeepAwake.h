#pragma once
/*
 * DactylKeepAwake.h — Keep-awake (ACT_KEEP_AWAKE): Zustand (KeepAwakeState) und Logik.
 *
 * Kein eigenständiger Header: er braucht bleKeyboard, isConfigMode und KEEP_AWAKE_INTERVAL_MS aus DactylLogic.h
 * und wird dort an der Stelle der früheren Keep-awake-Logik eingebunden. Details: FEATURES.md, Abschnitt "Keep-awake key".
 */

// -----------------------------------------------------------------------------
// Keep-awake (ACT_KEEP_AWAKE)
// -----------------------------------------------------------------------------
// Nur der Master. Tippen schaltet keepAwake.active um. Aktiv, schickt keepAwakeTick alle KEEP_AWAKE_INTERVAL_MS einen Mausschritt
// +1 und danach -1 (Nettobewegung 0), wenn der Mac verbunden und der Config Mode aus ist. Jeder Tastendruck beider Hälften
// (notePriorKeyPress) startet die Frist neu. Der Zustand liegt nur im RAM und endet bei RELEASE_ALL, Verlust des Hosts,
// Config Mode (oslClearAll) und Standby.
struct KeepAwakeState {
  bool active = false;
  unsigned long lastMs = 0;   // letzter Mausschritt, Einschalten oder Tastendruck

  void reset() { *this = KeepAwakeState(); }
  bool operator==(const KeepAwakeState &o) const { return active == o.active && lastMs == o.lastMs; }
};
KeepAwakeState keepAwake;

// Zentraler Rücksetzpfad (oslClearAll: RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode; Standby des Masters)
void keepAwakeStop() { keepAwake.reset(); }

void keepAwakeToggle(unsigned long now) {
  // Einschalten nur mit Mac-Verbindung: keepAwakeTick beendet den Zustand sonst beim nächsten Aufruf ohne Hinweis
  if (!keepAwake.active && (isConfigMode || !bleKeyboard.isConnected())) return;
  keepAwake.active = !keepAwake.active;
  keepAwake.lastMs = now;
  Serial.printf("KEEP_AWAKE: %s\n", keepAwake.active ? "an" : "aus");
}

// Aufruf in loop(): nach KEEP_AWAKE_INTERVAL_MS ohne Tastendruck zwei Mausberichte mit entgegengesetztem Schritt
void keepAwakeTick(unsigned long now) {
  if (!keepAwake.active) return;
  if (isConfigMode || !bleKeyboard.isConnected()) { keepAwakeStop(); return; }
  if ((unsigned long)(now - keepAwake.lastMs) < KEEP_AWAKE_INTERVAL_MS) return;
  keepAwake.lastMs = now;
  bleKeyboard.mouseMove(1, 0);
  bleKeyboard.mouseMove(-1, 0);
}

