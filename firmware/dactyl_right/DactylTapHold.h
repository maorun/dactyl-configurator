#pragma once
/*
 * DactylTapHold.h — Tap-Hold: Zustand (DeferredKeyQueue) und Hilfsfunktionen der Ereignis-Warteschlange.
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
