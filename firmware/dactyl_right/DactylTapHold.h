#pragma once
/*
 * DactylTapHold.h — Tap-Hold: Zustand je Taste (TapHoldState: Tap-Hold, Auto Shift, Quick-Tap, Prior-Idle) und
 * Ereignis-Warteschlange (DeferredKeyQueue) mit Hilfsfunktionen.
 *
 * Kein eigenständiger Header: DactylLogic.h bindet ihn an der Stelle der früheren Logik ein.
 * Details: FEATURES.md, Abschnitt "Mod-Tap / Layer-Tap".
 */

// Event-Pufferung für Rolled / Permissive Typing: Tasten, die während einer offenen Mod-Tap-Entscheidung gedrückt
// oder losgelassen werden, warten hier und laufen nach der Entscheidung wieder durch applyMatrixKeyChange.
struct DeferredKeyEvent {
  uint8_t row = 0;
  uint8_t col = 0;
  bool pressed = false;
  unsigned long time = 0;
};

#define MAX_DEFERRED_KEYS 8

struct DeferredKeyQueue {
  DeferredKeyEvent items[MAX_DEFERRED_KEYS] = {};
  uint8_t head = 0;
  uint8_t count = 0;
  bool replaying = false;   // die Warteschlange läuft gerade durch (kein erneutes Puffern)

  void reset() { *this = DeferredKeyQueue(); }
  bool operator==(const DeferredKeyQueue &o) const {
    if (head != o.head || count != o.count || replaying != o.replaying) return false;
    for (int i = 0; i < MAX_DEFERRED_KEYS; i++) {
      if (items[i].row != o.items[i].row || items[i].col != o.items[i].col ||
          items[i].pressed != o.items[i].pressed || items[i].time != o.items[i].time) return false;
    }
    return true;
  }
};
static DeferredKeyQueue deferredQueue;

inline bool deferredQueueHasPress(uint8_t r, uint8_t c) {
  for (uint8_t i = 0; i < deferredQueue.count; i++) {
    uint8_t idx = (deferredQueue.head + i) % MAX_DEFERRED_KEYS;
    if (deferredQueue.items[idx].row == r &&
        deferredQueue.items[idx].col == c &&
        deferredQueue.items[idx].pressed) {
      return true;
    }
  }
  return false;
}

inline bool deferredQueuePush(uint8_t r, uint8_t c, bool pressed, unsigned long time) {
  if (deferredQueue.count >= MAX_DEFERRED_KEYS) return false;
  uint8_t idx = (deferredQueue.head + deferredQueue.count) % MAX_DEFERRED_KEYS;
  deferredQueue.items[idx] = { r, c, pressed, time };
  deferredQueue.count++;
  return true;
}

inline bool deferredQueuePop(DeferredKeyEvent &out) {
  if (deferredQueue.count == 0) return false;
  out = deferredQueue.items[deferredQueue.head];
  deferredQueue.head = (deferredQueue.head + 1) % MAX_DEFERRED_KEYS;
  deferredQueue.count--;
  return true;
}

// Auto Shift: Taste wartet auf das Zeitlimit; ein Loslassen oder eine andere Taste davor macht sie zum normalen Tipp
struct AutoShiftKey {
  bool pending = false;
  uint16_t tapAction = 0;
  uint16_t shiftedAction = 0;
  uint8_t layer = 0;
  unsigned long pressTime = 0;
};

struct TapHoldKey {
  bool pending = false;      // Gedrückt, Tap oder Hold noch nicht entschieden
  bool holdActive = false;   // Halte-Aktion ist aktiv
  uint16_t tapAction = 0;
  uint16_t holdAction = 0;
  uint8_t layer = 0;
  unsigned long pressTime = 0;
  uint16_t term = 0;         // Eigener Tapping-Term dieser Taste (0 = tappingTermMs der Hälfte)
  uint32_t retroSeq = 0;     // retroPressSeq beim Druck: gleicher Wert beim Loslassen = kein Tastendruck dazwischen (retroTap)
  uint8_t flavor = 0;        // Eigene Hold-Tap-Variante dieser Taste beim Druck (0 = holdTapMode der Hälfte, sonst Modus + 1)
};

// Zustand je Taste: offene Tap-Hold-Entscheidung, Auto Shift, Quick-Tap (Zeitpunkt des letzten Tipps; nur der Tipp der
// zuletzt gedrückten Taste zählt) und der letzte Tastendruck beider Hälften (Prior-Idle). reset() setzt alles zurück.
struct TapHoldState {
  TapHoldKey keys[NUM_ROWS][NUM_COLS] = {};
  AutoShiftKey autoShift[NUM_ROWS][NUM_COLS] = {};
  bool quickTapValid[NUM_ROWS][NUM_COLS] = {};
  unsigned long quickTapAt[NUM_ROWS][NUM_COLS] = {};
  bool quickTapHeld[NUM_ROWS][NUM_COLS] = {};      // Der laufende Druck gilt als gehaltener Tipp
  uint16_t quickTapWin[NUM_ROWS][NUM_COLS] = {};   // Quick-Tap-Fenster (ms) der Taste beim Druck
  bool priorKeyValid = false;                      // Hold nur nach einer Tipp-Pause: letzter Tastendruck einer Hälfte
  unsigned long priorKeyAt = 0;

  void reset() { *this = TapHoldState(); }
  bool operator==(const TapHoldState &o) const {
    for (int r = 0; r < NUM_ROWS; r++) {
      for (int c = 0; c < NUM_COLS; c++) {
        const TapHoldKey &a = keys[r][c], &b = o.keys[r][c];
        const AutoShiftKey &x = autoShift[r][c], &y = o.autoShift[r][c];
        if (a.pending != b.pending || a.holdActive != b.holdActive || a.tapAction != b.tapAction ||
            a.holdAction != b.holdAction || a.layer != b.layer || a.pressTime != b.pressTime ||
            a.term != b.term || a.retroSeq != b.retroSeq || a.flavor != b.flavor) return false;
        if (x.pending != y.pending || x.tapAction != y.tapAction || x.shiftedAction != y.shiftedAction ||
            x.layer != y.layer || x.pressTime != y.pressTime) return false;
        if (quickTapValid[r][c] != o.quickTapValid[r][c] || quickTapAt[r][c] != o.quickTapAt[r][c] ||
            quickTapHeld[r][c] != o.quickTapHeld[r][c] || quickTapWin[r][c] != o.quickTapWin[r][c]) return false;
      }
    }
    return priorKeyValid == o.priorKeyValid && priorKeyAt == o.priorKeyAt;
  }
};
static TapHoldState tapHoldState;
