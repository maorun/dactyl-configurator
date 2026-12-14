#pragma once
/*
 * DactylMouse.h — Mausbewegung, Mausgeschwindigkeit und gehaltenes Mausrad.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

// -----------------------------------------------------------------------------
// Mausbewegung (ACT_MOUSE_UP .. ACT_MOUSE_RIGHT_MOVE)
// -----------------------------------------------------------------------------
// Eine gehaltene Bewegungstaste schickt alle MOUSE_MOVE_INTERVAL_MS einen Schritt. Der Schritt wächst mit der
// Haltezeit von 1 bis mouseMaxStep (4..64, Standard 16) und fällt beim Loslassen sofort auf 0. Je mouseAccelMs
// (20..300 ms, Standard 80) Haltezeit kommt ein Pixel dazu. Mehrere Tasten summieren sich.
// Bewegung ist keine Repeat-Aktion und kein Combo-Ziel.
#define MOUSE_MOVE_INTERVAL_MS 10

// MOUSE_SLOW und MOUSE_FAST laufen wie die Bewegungstasten (gehalten, kein Combo-Ziel, nicht wiederholbar), bewegen aber nichts

// Zustand der gehaltenen Bewegungstasten (und MOUSE_SLOW / MOUSE_FAST). reset() setzt alles zurück, stopAll() nur die Flags.
struct MouseMoveState {
  bool active[NUM_ROWS][NUM_COLS] = {};
  uint16_t action[NUM_ROWS][NUM_COLS] = {};
  unsigned long startMs[NUM_ROWS][NUM_COLS] = {};
  unsigned long lastMs = 0;

  void reset() { *this = MouseMoveState(); }
  void stopAll() { for (int r = 0; r < NUM_ROWS; r++) for (int c = 0; c < NUM_COLS; c++) active[r][c] = false; }
};
MouseMoveState mouseMove;

void mouseMoveStart(uint8_t r, uint8_t c, uint16_t action, unsigned long now) {
  if (mouseMove.active[r][c]) return;
  autoMouseNote(now);
  mouseMove.active[r][c] = true;
  mouseMove.action[r][c] = action;
  mouseMove.startMs[r][c] = now;
  mouseMove.lastMs = now;
}

void mouseMoveStop(uint8_t r, uint8_t c) { mouseMove.active[r][c] = false; }

// Mauspräzision: Bit 0 = MOUSE_SLOW gehalten, Bit 1 = MOUSE_FAST gehalten. Die eigene Maske folgt den gehaltenen Tasten,
// die der anderen Hälfte kommt mit SPLIT_OP_MOUSE_SPEED und verfällt ohne Paket nach MOUSE_SPEED_REMOTE_TIMEOUT_MS.
#ifndef MOUSE_SPEED_REMOTE_TIMEOUT_MS
#define MOUSE_SPEED_REMOTE_TIMEOUT_MS 3000
#endif
// Maske der anderen Hälfte und der Zeitpunkt ihres letzten Pakets
struct RemoteMouseSpeedState {
  uint8_t mask = 0;
  unsigned long rxMs = 0;

  void reset() { *this = RemoteMouseSpeedState(); }
};
RemoteMouseSpeedState remoteMouseSpeed;

uint8_t localMouseSpeedMask() {
  uint8_t mask = 0;
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++)
      if (mouseMove.active[r][c]) {
        if (mouseMove.action[r][c] == ACT_MOUSE_SLOW) mask |= 1;
        else if (mouseMove.action[r][c] == ACT_MOUSE_FAST) mask |= 2;
      }
  return mask;
}

void applyRemoteMouseSpeed(uint8_t mask, unsigned long now) {
  remoteMouseSpeed.mask = (uint8_t)(mask & 3);
  remoteMouseSpeed.rxMs = now;
}

// Wirksame Maske beider Hälften; 1 = nur langsam, 2 = nur schnell, sonst (0 oder 3) normale Beschleunigung
uint8_t effectiveMouseSpeed(unsigned long now) {
  if (remoteMouseSpeed.mask && (unsigned long)(now - remoteMouseSpeed.rxMs) >= MOUSE_SPEED_REMOTE_TIMEOUT_MS) remoteMouseSpeed.mask = 0;
  uint8_t mask = (uint8_t)(localMouseSpeedMask() | remoteMouseSpeed.mask);
  return mask == 3 ? 0 : mask;
}

// Gehaltene Rad-Taste (Hoch, Runter, Links, Rechts): der erste Schritt geht beim Drücken, nach WHEEL_REPEAT_DELAY_MS
// folgt alle WHEEL_REPEAT_INTERVAL_MS ein Schritt. Der Schritt wächst mit der Haltezeit von 1 bis WHEEL_MAX_STEP.
#define WHEEL_REPEAT_DELAY_MS    300
#define WHEEL_REPEAT_INTERVAL_MS 40
#define WHEEL_ACCEL_MS           400
#define WHEEL_MAX_STEP           8

// Zustand der gehaltenen Radtasten. reset() setzt alles zurück, stopAll() nur die Flags.
struct WheelHoldState {
  bool active[NUM_ROWS][NUM_COLS] = {};
  uint16_t action[NUM_ROWS][NUM_COLS] = {};
  unsigned long startMs[NUM_ROWS][NUM_COLS] = {};
  unsigned long lastMs[NUM_ROWS][NUM_COLS] = {};

  void reset() { *this = WheelHoldState(); }
  void stopAll() { for (int r = 0; r < NUM_ROWS; r++) for (int c = 0; c < NUM_COLS; c++) active[r][c] = false; }
};
WheelHoldState wheelHold;

void wheelHoldStart(uint8_t r, uint8_t c, uint16_t action, unsigned long now) {
  if (wheelHold.active[r][c]) return;
  autoMouseNote(now);
  wheelHold.active[r][c] = true;
  wheelHold.action[r][c] = action;
  wheelHold.startMs[r][c] = now;
  wheelHold.lastMs[r][c] = now;
}

void wheelHoldStop(uint8_t r, uint8_t c) { wheelHold.active[r][c] = false; }

int8_t wheelStepFor(unsigned long heldMs) {
  unsigned long extra = heldMs > WHEEL_REPEAT_DELAY_MS ? heldMs - WHEEL_REPEAT_DELAY_MS : 0;
  unsigned long step = 1 + extra / WHEEL_ACCEL_MS;
  return (int8_t)(step > WHEEL_MAX_STEP ? WHEEL_MAX_STEP : step);
}

void wheelHoldTick(unsigned long now) {
  bool slow = false, evaluated = false;
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (!wheelHold.active[r][c]) continue;
      // Ohne Host oder im Config Mode ruht die Taste; die Beschleunigung beginnt danach neu
      if (isConfigMode || !bleKeyboard.isConnected()) {
        wheelHold.startMs[r][c] = now;
        wheelHold.lastMs[r][c] = now;
        continue;
      }
      unsigned long held = (unsigned long)(now - wheelHold.startMs[r][c]);
      if (held < WHEEL_REPEAT_DELAY_MS || (unsigned long)(now - wheelHold.lastMs[r][c]) < WHEEL_REPEAT_INTERVAL_MS) continue;
      wheelHold.lastMs[r][c] = now;
      if (!evaluated) { slow = effectiveMouseSpeed(now) == 1; evaluated = true; }
      wheelSend(wheelHold.action[r][c], slow ? 1 : wheelStepFor(held));
    }
  }
}

void resetMouseMove() {
  mouseMove.stopAll();
  wheelHold.stopAll();
  remoteMouseSpeed.mask = 0;
  autoMouseStop();
}

// Aufruf in loop(): ohne Mausaktion für mouseTimeoutMs fällt die Auto-Mouse-Ebene zurück
void autoMouseExpire(unsigned long now) {
  if (!autoMouseOn) return;
  if (!autoMouseConfigured()) { autoMouseStop(); return; }
  if (autoMouseRemoteHeldHook && autoMouseRemoteHeldHook()) { autoMouseLastMs = now; return; }
  // Eine gehaltene Präzisionstaste der anderen Hälfte (MOUSE_SLOW / MOUSE_FAST) hält die Ebene ebenfalls offen
  if (remoteMouseSpeed.mask && (unsigned long)(now - remoteMouseSpeed.rxMs) < MOUSE_SPEED_REMOTE_TIMEOUT_MS) { autoMouseLastMs = now; return; }
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      // Gehaltene Bewegungs-, Rad- und Klick-Tasten halten die Ebene offen (auch ein Ziehen mit gehaltenem Klick)
      if (mouseMove.active[r][c] || wheelHold.active[r][c] || (keyState[r][c] && isMouseKeyAction(pressedAction[r][c]))) { autoMouseLastMs = now; return; }
    }
  }
  if ((unsigned long)(now - autoMouseLastMs) >= mouseTimeoutMs) autoMouseStop();
}

int8_t mouseMoveStepFor(unsigned long heldMs) {
  unsigned long step = 1 + heldMs / mouseAccelMs;
  return (int8_t)(step > mouseMaxStep ? mouseMaxStep : step);
}

void mouseMoveTick(unsigned long now) {
  bool any = false;
  for (int r = 0; r < NUM_ROWS && !any; r++)
    for (int c = 0; c < NUM_COLS; c++)
      if (mouseMove.active[r][c]) { any = true; break; }
  if (!any) return;
  // Ohne Host oder im Config Mode bewegt sich nichts; die Tasten bleiben aktiv bis zum Loslassen. Die
  // Beschleunigung beginnt danach neu, sonst springt der Zeiger nach dem Wiederverbinden auf den vollen Schritt.
  if (isConfigMode || !bleKeyboard.isConnected()) {
    for (int r = 0; r < NUM_ROWS; r++)
      for (int c = 0; c < NUM_COLS; c++)
        if (mouseMove.active[r][c]) mouseMove.startMs[r][c] = now;
    mouseMove.lastMs = now;
    return;
  }
  if ((unsigned long)(now - mouseMove.lastMs) < MOUSE_MOVE_INTERVAL_MS) return;
  mouseMove.lastMs = now;
  uint8_t speed = effectiveMouseSpeed(now);
  int x = 0, y = 0;
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (!mouseMove.active[r][c]) continue;
      int step = speed == 1 ? 1 : speed == 2 ? (int)mouseMaxStep : mouseMoveStepFor((unsigned long)(now - mouseMove.startMs[r][c]));
      switch (mouseMove.action[r][c]) {
        case ACT_MOUSE_UP: y -= step; break;
        case ACT_MOUSE_DOWN: y += step; break;
        case ACT_MOUSE_LEFT_MOVE: x -= step; break;
        case ACT_MOUSE_RIGHT_MOVE: x += step; break;
      }
    }
  }
  if (x > 127) x = 127;
  if (x < -127) x = -127;
  if (y > 127) y = 127;
  if (y < -127) y = -127;
  if (x != 0 || y != 0) bleKeyboard.mouseMove((int8_t)x, (int8_t)y);
}
