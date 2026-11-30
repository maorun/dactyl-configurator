// Debounce per key. Shared by both halves (DactylLogic.h, DactylLeftLogic.h).
// Mode 0 (eager, default): a press is reported in the first pass that sees it. The key then ignores all
// changes for debounceMs. A release is reported after the key stayed open for debounceMs without a break.
// Mode 1 (defer, symmetric): a press and a release are reported only after the raw contact kept the new
// state for debounceMs without a break. Chatter pulses shorter than debounceMs never reach the HID stack.
#pragma once
#include <stdint.h>

struct EagerDebounceKey {
  bool stable;              // reported state
  bool open;                // a release candidate is running
  unsigned long pressMs;    // time of the reported press
  unsigned long openMs;     // start of the release candidate
  bool cand;                // last raw sample (both modes, so a mode change keeps a clean state)
  unsigned long candMs;     // time of the last raw change
};

#define DEBOUNCE_MODE_EAGER 0
#define DEBOUNCE_MODE_DEFER 1

inline void eagerDebounceReset(EagerDebounceKey &k) {
  k.stable = false;
  k.open = false;
  k.pressMs = 0;
  k.openMs = 0;
  k.cand = false;
  k.candMs = 0;
}

// Returns the reported state of the key after this sample.
inline bool eagerDebounceUpdate(EagerDebounceKey &k, bool rawPressed, unsigned long nowMs, unsigned long debounceMs) {
  if (!k.stable) {
    if (rawPressed) {
      k.stable = true;
      k.open = false;
      k.pressMs = nowMs;
    }
    return k.stable;
  }
  if ((nowMs - k.pressMs) < debounceMs) return true; // bounce window after the press
  if (rawPressed) {
    k.open = false;
    return true;
  }
  if (!k.open) {
    k.open = true;
    k.openMs = nowMs;
  }
  if ((nowMs - k.openMs) >= debounceMs) {
    k.stable = false;
    k.open = false;
  }
  return k.stable;
}

// Defer debounce: the reported state follows the raw state after debounceMs of an unchanged raw state.
inline bool deferDebounceUpdate(EagerDebounceKey &k, bool rawPressed, unsigned long nowMs, unsigned long debounceMs) {
  if (k.cand != rawPressed) {
    k.cand = rawPressed;
    k.candMs = nowMs;
  }
  if (k.stable != k.cand && (nowMs - k.candMs) >= debounceMs) {
    k.stable = k.cand;
    k.open = false;
    k.pressMs = nowMs;
  }
  return k.stable;
}

// Debounce with the selected mode (DEBOUNCE_MODE_EAGER or DEBOUNCE_MODE_DEFER; every other value is eager).
inline bool debounceUpdate(EagerDebounceKey &k, bool rawPressed, unsigned long nowMs, unsigned long debounceMs, uint8_t mode) {
  if (mode == DEBOUNCE_MODE_DEFER) return deferDebounceUpdate(k, rawPressed, nowMs, debounceMs);
  bool state = eagerDebounceUpdate(k, rawPressed, nowMs, debounceMs);
  if (k.cand != rawPressed) { // keep the raw tracking current, so a switch to defer starts clean
    k.cand = rawPressed;
    k.candMs = nowMs;
  }
  return state;
}
