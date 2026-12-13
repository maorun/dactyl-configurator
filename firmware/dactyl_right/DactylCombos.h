#pragma once
/*
 * DactylCombos.h — Combos: Laufzeitzustand (ComboRuntimeState, ComboPressState), Hälften-Combos: Zustand der gemeldeten linken Tasten (ComboRemoteState, Master) und Meldezustand
 * der linken Hälfte (ComboReportState) und Logik.
 *
 * Kein eigenständiger Header: DactylLogic.h bindet ihn an der Stelle der früheren Logik ein.
 * Details: FEATURES.md, Abschnitt "Cross-half combos".
 */

#include <string.h>

// Zustand "Combo aktiv" je gespeicherter Combo (flüchtig). comboRuntime[i] bleibt der Zugriff.
// Bewusst kein Teil von oslClearAll(): eine aktive Combo endet mit dem Loslassen ihrer Tasten (updateCombos); ein Rücksetzen
// bei RELEASE_ALL oder CLEAR_STATE änderte, wann eine gehaltene Combo endet. Nur Konfigurationsänderungen und Tests setzen sie zurück.
struct ComboRuntimeState {
  ComboRuntime items[MAX_COMBOS];

  ComboRuntime &operator[](int i) { return items[i]; }
  const ComboRuntime &operator[](int i) const { return items[i]; }
  void reset() { for (int i = 0; i < MAX_COMBOS; i++) items[i] = ComboRuntime(); }
  bool operator==(const ComboRuntimeState &o) const {
    for (int i = 0; i < MAX_COMBOS; i++)
      if (items[i].active != o.items[i].active || items[i].lastReleaseTime != o.items[i].lastReleaseTime) return false;
    return true;
  }
};
ComboRuntimeState comboRuntime;

// Ebene + 1 beim zweiten Druck einer Combo-Taste (0 = keine). Ein Druck, der in deferredQueue wartet, hat noch keinen Eintrag:
// er wird beim Abspielen mit der dann aktiven Ebene aufgelöst (wie seine Tastenbelegung), bis dahin gilt die aktive Ebene.
// Bewusst kein Teil von oslClearAll(): der Eintrag gehört zur gehaltenen Taste und endet mit ihrem Loslassen.
struct ComboPressState {
  uint8_t layer1[NUM_ROWS][NUM_COLS] = {};

  void reset() { *this = ComboPressState(); }
  bool operator==(const ComboPressState &o) const { return memcmp(layer1, o.layer1, sizeof(layer1)) == 0; }
};
ComboPressState comboPress;

// Linke Tasten einer Hälften-Combo, die der Master gemeldet hat (SPLIT_OP_COMBO_KEY): gedrückt, Ebene + 1 beim Druck
// und Empfangszeit. Nur der Master füllt sie. Ein Linkverlust oder RELEASE_ALL der linken Hälfte löscht sie.
struct ComboRemoteState {
  bool down[NUM_ROWS][NUM_COLS] = {};
  uint8_t layer1[NUM_ROWS][NUM_COLS] = {};
  unsigned long time[NUM_ROWS][NUM_COLS] = {};

  void reset() { *this = ComboRemoteState(); }
  bool operator==(const ComboRemoteState &o) const {
    return memcmp(down, o.down, sizeof(down)) == 0 && memcmp(layer1, o.layer1, sizeof(layer1)) == 0 &&
           memcmp(time, o.time, sizeof(time)) == 0;
  }
};
ComboRemoteState comboRemote;

// Zentraler Rücksetzpfad (oslClearAll: RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode; Standby) und
// RELEASE_ALL der linken Hälfte (onSplitComboKey)
void comboRemoteClear() { comboRemote.reset(); }

// Linke Hälfte: die Taste (r, c) ist Teil einer Hälften-Combo und wurde dem Master gemeldet (sent: Druck gesendet, Loslassen offen;
// refreshAt: letzte Meldung einer gehaltenen Taste, comboRemoteRefresh). Der Master meldet nichts und lässt sie leer.
struct ComboReportState {
  bool sent[NUM_ROWS][NUM_COLS] = {};
  unsigned long refreshAt[NUM_ROWS][NUM_COLS] = {};

  void reset() { *this = ComboReportState(); }
  bool operator==(const ComboReportState &o) const {
    return memcmp(sent, o.sent, sizeof(sent)) == 0 && memcmp(refreshAt, o.refreshAt, sizeof(refreshAt)) == 0;
  }
};
ComboReportState comboReport;

// Bewusst kein Teil von oslClearAll(): die Auffrischung (comboRemoteRefresh) meldet eine gehaltene Taste nach einem
// RELEASE_ALL, CLEAR_STATE oder Link-Ausfall erneut, und das spätere Loslassen sendet nur bei sent = true. Nur Tests setzen den Zustand zurück.

// refreshAge: 0 = neuer Druck, sonst Auffrischung einer gehaltenen Taste (1 + Alter in 100 ms, splitComboKeyRefreshAge).
// Eine Auffrischung ändert die Zeit einer gehaltenen Taste nie. Hat der Master den Zustand gelöscht, stempelt sie mit dem
// gemeldeten Alter zurück: eine lange gehaltene Taste (zum Beispiel Shift) bildet so nie eine Combo.
void comboRemoteKey(uint8_t r, uint8_t c, bool pressed, uint8_t layer, unsigned long now, uint8_t refreshAge = 0) {
  if (r >= NUM_ROWS || c >= NUM_COLS) return;
  if (pressed && refreshAge >= 1) {
    if (!comboRemote.down[r][c]) comboRemote.time[r][c] = now - (unsigned long)(refreshAge - 1) * 100UL - (refreshAge - 1 >= SPLIT_COMBO_KEY_AGE_MAX ? COMBO_WINDOW_MAX : 0);
    comboRemote.down[r][c] = true;
    comboRemote.layer1[r][c] = (uint8_t)((layer & 7) + 1);
  } else if (pressed) {
    // Ein Retry-Duplikat eines gehaltenen Drucks ändert die Zeit nicht. Ein Druck, der nach mehr als COMBO_WINDOW_MAX folgt,
    // ist ein neuer Druck (das Loslassen ging verloren): er stempelt neu, sonst fiele die Combo nie ins Fenster.
    if (!comboRemote.down[r][c] || (unsigned long)(now - comboRemote.time[r][c]) > COMBO_WINDOW_MAX) comboRemote.time[r][c] = now;
    comboRemote.down[r][c] = true;
    comboRemote.layer1[r][c] = (uint8_t)((layer & 7) + 1);
  } else {
    comboRemote.down[r][c] = false;
    comboRemote.layer1[r][c] = 0;
  }
}
