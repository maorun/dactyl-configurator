#pragma once
/*
 * DactylMatrixEvents.h — Matrix-Ereignisse: Auto Shift, applyMatrixKeyChange, onMatrixKeyChange, processDeferredKeys.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

// -----------------------------------------------------------------------------
// Matrix-Ereignisse (vom Scan in loop() aufgerufen)
// -----------------------------------------------------------------------------
// Auto Shift: wartende Taste jetzt senden, mit dem umgeschalteten Zeichen (shifted) oder als normaler Tipp-Druck.
// Der Druck bleibt gehalten; das Loslassen läuft über pressedAction.
void autoShiftFire(uint8_t r, uint8_t c, bool shifted) {
  AutoShiftKey &k = autoShiftKeys[r][c];
  if (!k.pending) return;
  k.pending = false;
  dispatchPress(r, c, shifted ? k.shiftedAction : k.tapAction, k.layer);
}

// Eine andere Taste wird gedrückt: wartende Auto-Shift-Tasten vorher als Tipp senden (Reihenfolge der Zeichen bleibt)
void autoShiftFlushExcept(uint8_t exceptR, uint8_t exceptC) {
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++)
      if (!(r == exceptR && c == exceptC) && autoShiftKeys[r][c].pending) autoShiftFire(r, c, false);
}

void autoShiftTick(unsigned long now) {
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++)
      if (autoShiftKeys[r][c].pending && (unsigned long)(now - autoShiftKeys[r][c].pressTime) >= autoShiftMs) autoShiftFire(r, c, true);
}

// now: Zeitpunkt des Anschlags. Der Master führt eine zurückgehaltene Änderung später aus (SplitLocalDefer) und
// gibt ihre Scan-Zeit mit, damit Tapping-Term und Combo-Fenster die echten Abstände sehen.
void applyMatrixKeyChangeImpl(uint8_t r, uint8_t c, bool isPressed, unsigned long now) {
  if (isPressed) {
    // chordalHold: offene Mod-Tap-Tasten derselben Hälfte sofort als Tipp entscheiden, vor der Entscheidung von holdTapMode
    if (chordalHold && !deferredQueue.replaying && anyTapHoldPending()) {
      resolvePendingTapHoldsAsTapSameHalf(r, c, now);
      if (!anyTapHoldPending() && deferredQueue.count > 0) replayDeferredQueue();
    }
    // In permissiveHold oder tapPreferred nachfolgende Tastendrücke puffern, solange eine Mod-Tap-Taste wartet
    if (!deferredQueue.replaying && anyTapHoldPending() && pendingDeferMode() != HOLD_MODE_OTHER_KEY_PRESS) {
      if (deferredQueuePush(r, c, true, now)) {
        return;
      }
      resolveAllPendingTapHoldsAsHold();
      replayDeferredQueue();
    }
    // Wartende Einzel-Tipps und Auto-Shift-Tasten anderer Tasten zuerst senden, damit die Reihenfolge der Zeichen stimmt
    autoShiftFlushExcept(r, c);
    flushDoubleTapsExcept(r, c);
    DoubleTapKey &d = doubleTap[r][c];
    bool isSecondTap = d.waiting && (unsigned long)(now - d.releaseTime) < effectiveTapTerm(d.term);
    bool isThirdTap = d.waiting2 && (unsigned long)(now - d.releaseTime) < effectiveTapTerm(d.term);
    // Fenster abgelaufen, aber noch kein Tick: ersten Tipp vor dem neuen Anschlag nachholen
    if (!isSecondTap && !isThirdTap) flushDoubleTap(r, c);
    keyPressTime[r][c] = now;
    keySentToHost[r][c] = false;
    capsWordBuffered[r][c] = false;
    // Hold nur nach einer Tipp-Pause: Abstand zum letzten Druck beider Hälften vor dem Vormerken dieses Drucks prüfen
    bool priorRecent = priorKeyRecent(now);
    notePriorKeyPress(now);
    // Modus 0 (holdOnOtherKeyPress): Ein weiterer Tastendruck entscheidet offene Mod-Tap-Tasten sofort als Hold
    // (Tasten mit einer eigenen Variante entscheiden nach ihrem Modus)
    resolvePendingTapHoldsAsHold(r, c, true);
    uint8_t layer = getActiveLayer();
    comboPress.layer1[r][c] = (uint8_t)(layer + 1);
    comboRemoteNoteKey(r, c, true, layer);   // Hälften-Combo: die linke Hälfte meldet dem Master den Druck
    if (isThirdTap) {
      // Dritter Druck im Fenster: die Dreifach-Tipp-Aktion, gehalten bis zum Loslassen. Sie ersetzt die Doppel-Tipp-Aktion
      // im Datensatz, damit Loslassen und Combo-Abbruch sie wie eine Doppel-Tipp-Aktion behandeln.
      d.waiting2 = false;
      d.dtapAction = d.ttapAction;
      swapNoteKeyPress();
      doubleTapPressActive(r, c, layer, now);
      return;
    }
    if (isSecondTap && d.ttapAction != 0) {
      // Mit Dreifach-Tipp-Aktion entscheidet der zweite Druck erst beim Loslassen oder nach dem Term
      d.waiting = false;
      d.secondDown = true;
      d.secondPress = now;
      swapNoteKeyPress();
      return;
    }
    if (isSecondTap) {
      d.waiting = false;
      swapNoteKeyPress();                        // auch dieser Druck verbraucht die Vormerkung
      doubleTapPressActive(r, c, layer, now);
      return;
    }
    uint16_t tapAct, holdAct, dtapAct, ttapAct;
    resolveKeyActions(layer, r, c, tapAct, holdAct, dtapAct, ttapAct);
    // Num Word: eine Taste, die keine Zahl ist, beendet es und gilt auf der Ebene darunter
    if (numWordNoteKeyPress(tapAct, holdAct, dtapAct, now)) {
      layer = getActiveLayer();
      comboPress.layer1[r][c] = (uint8_t)(layer + 1);
      resolveKeyActions(layer, r, c, tapAct, holdAct, dtapAct, ttapAct);
    }
    // Swap hands: bei aktivem Wechsel gilt die gespiegelte Taste. Eine SWAP_HANDS-Taste bleibt an ihrem Platz,
    // sonst ließe sich eine Einrastung nicht lösen. Das Loslassen liest pressedAction[r][c] und bleibt sauber.
    bool isSwapKey = tapAct == ACT_SWAP_HANDS || holdAct == ACT_SWAP_HANDS;
    if (swapActive() && !isSwapKey) {
      resolveKeyActions(layer, r, swapMirrorCol(r, c), tapAct, holdAct, dtapAct, ttapAct);
    }
    if (!isSwapKey) swapNoteKeyPress();
    // Dieser Druck verbraucht eine vorgemerkte One-Shot-Ebene (die Ebene der Taste ist schon aufgelöst)
    oslNoteKeyPress(tapAct, holdAct, dtapAct);
    // Quick-Tap: derselbe Mod-Tap-Druck kurz nach seinem Tipp gilt sofort als gehaltener Tipp.
    // Ein Druck einer anderen Taste verwirft den Merker (nur ein ununterbrochener Tipp-Druck zählt).
    const uint16_t quickWin = effectiveQuickTap(resolveKeyQuickTap(layer, r, c));
    bool quickTap = quickWin > 0 && quickTapValid[r][c] && holdAct != 0 && dtapAct == 0 && tapAct != 0 &&
                    (unsigned long)(now - quickTapAt[r][c]) < quickWin;
    for (int qr = 0; qr < NUM_ROWS; qr++)
      for (int qc = 0; qc < NUM_COLS; qc++)
        if (qr != r || qc != c) quickTapValid[qr][qc] = false;
    quickTapValid[r][c] = false;
    if (quickTap) {
      quickTapHeld[r][c] = true;
      quickTapWin[r][c] = quickWin;
      tapHoldDtap[r][c] = 0;
      dispatchPress(r, c, tapAct, layer);
      return;
    }
    // Hold nur nach einer Tipp-Pause: ein Mod-Tap-Druck kurz nach dem letzten Tastendruck (beider Hälften) ist sofort ein
    // Tipp. Layer-Tap mit MO_n und Tasten mit Doppel-Tipp-Aktion behalten ihre Entscheidung.
    bool priorIdleTap = holdAct != 0 && dtapAct == 0 && tapAct != 0 &&
                        !(holdAct >= ACT_MO_BASE && holdAct < ACT_MO_BASE + NUM_LAYERS) && !isTapToggleAction(holdAct) && priorRecent;
    if (priorIdleTap) {
      tapHoldDtap[r][c] = 0;
      dispatchPress(r, c, tapAct, layer);
      return;
    }
    if (holdAct != 0 || dtapAct != 0) {
      tapHoldOnPress(r, c, tapAct, holdAct, layer, now, resolveKeyTapTerm(layer, r, c), resolveKeyHoldFlavor(layer, r, c));
      tapHoldDtap[r][c] = dtapAct;
      tapHoldTtap[r][c] = ttapAct;
    } else if (autoShift && autoShiftedAscii(tapAct) != 0 && autoShiftModeAllows(autoShift, tapAct) && !leaderState.active && heldModifierMask() == 0) {
      // Auto Shift (nicht bei gehaltenem Modifikator dieser Hälfte, z. B. Cmd+Z, und nicht in einer Leader-Erfassung): erst nach dem Zeitlimit oder beim Loslassen entscheiden; Tasten mit Halte- oder Doppel-Tipp-Aktion,
      // Modifikatoren und Layer-Tasten (kein ASCII-Zeichen) laufen nie hierher
      autoShiftKeys[r][c] = { true, tapAct, autoShiftedAscii(tapAct), layer, now };
    } else {
      dispatchPress(r, c, tapAct, layer);
    }
  } else {
    // Wenn eine andere Taste losgelassen wird, während eine Mod-Tap-Taste wartet:
    uint8_t deferMode = deferredQueue.replaying ? (uint8_t)HOLD_MODE_OTHER_KEY_PRESS : pendingDeferMode();
    if (deferMode != HOLD_MODE_OTHER_KEY_PRESS && anyTapHoldPending() && !tapHold[r][c].pending) {
      if (deferredQueueHasPress(r, c)) {
        if (deferMode == HOLD_MODE_PERMISSIVE) {
          // Permissive Hold: verschachteltes Press-Release-Paar innerhalb des Fensters -> Mod-Tap sofort Hold
          resolveAllPendingTapHoldsAsHold();
          deferredQueuePush(r, c, false, now);
          replayDeferredQueue();
          return;
        } else if (deferMode == HOLD_MODE_TAP_PREFERRED) {
          // Tap Preferred: Loslassen vor Ablauf des Tapping-Terms löst keinen Hold aus -> Release puffern
          if (deferredQueuePush(r, c, false, now)) {
            return;
          }
          resolveAllPendingTapHoldsAsHold();
          replayDeferredQueue();
        }
      }
    }
    DoubleTapKey &d = doubleTap[r][c];
    if (quickTapHeld[r][c]) {
      // Gehaltener Quick-Tap endet: der nächste Druck kann wieder ein Quick-Tap sein
      quickTapHeld[r][c] = false;
      if (quickTapWin[r][c] > 0) { quickTapValid[r][c] = true; quickTapAt[r][c] = now; }
      dispatchRelease(r, c, pressedAction[r][c]);
    } else if (autoShiftKeys[r][c].pending) {
      // Loslassen: nach dem Zeitlimit das umgeschaltete Zeichen, sonst ein normaler Tipp
      bool shifted = (unsigned long)(now - autoShiftKeys[r][c].pressTime) >= autoShiftMs;
      autoShiftFire(r, c, shifted);
      dispatchRelease(r, c, pressedAction[r][c]);
    } else if (d.active) {
      d.active = false;
      dispatchRelease(r, c, d.dtapAction);
    } else if (d.secondDown) {
      if ((unsigned long)(now - d.secondPress) >= effectiveTapTerm(d.term)) {
        // Zweiter Druck länger als der Term: gehaltene Doppel-Tipp-Aktion, jetzt losgelassen
        doubleTapActivateSecond(r, c);
        d.active = false;
        dispatchRelease(r, c, d.dtapAction);
      } else {
        // Zweiter Tipp im Fenster: wartet auf einen dritten Druck
        d.secondDown = false;
        d.waiting2 = true;
        d.releaseTime = now;
      }
    } else if (!tapHoldOnRelease(r, c, now, tapHoldDtap[r][c], tapHoldTtap[r][c])) {
      dispatchRelease(r, c, pressedAction[r][c]);
    }
    tapHoldDtap[r][c] = 0;
    tapHoldTtap[r][c] = 0;
    // KEY_RELEASE erst nach einem eventuellen Tap-KEY_PRESS senden, damit die UI nicht hängen bleibt
    sendKeyReleaseNotification(r, c);

    // keyPressTime erst NACH wasComboRecentlyActive auf 0 setzen,
    // damit der echte Anschlag-Zeitstempel für den Grace-Period-Check erhalten bleibt!
    keyPressTime[r][c] = 0;
    comboPress.layer1[r][c] = 0;
    comboRemoteNoteKey(r, c, false, 0);
  }
}

// Setzt die Scan-Zeit des Ereignisses für Swap hands (Tipp-Erkennung beim nachgespielten Loslassen)
void applyMatrixKeyChange(uint8_t r, uint8_t c, bool isPressed, unsigned long now) {
  unsigned long outer = swapEventMs;           // das Nachspielen ruft diese Funktion verschachtelt auf
  swapEventMs = now;
  applyMatrixKeyChangeImpl(r, c, isPressed, now);
  swapEventMs = outer;
}

void onMatrixKeyChange(uint8_t r, uint8_t c, bool isPressed, unsigned long atMs) {
  applyMatrixKeyChange(r, c, isPressed, atMs);
  // Reines Matrix-Ereignis für die Diagnose (Matrix-Test), unabhängig von Belegung, Ebene und Tap-Hold.
  // Erst nach den HID-Ereignissen senden: die serielle Ausgabe verzögert den Tastendruck nicht.
  // Nur USB-Serial, nie BLE: kein Keylogger-Kanal und keine zusätzliche Last neben den Sync-Acks.
  // "t" = Scan-Zeit der Änderung (32 Bit, millis()): die App erkennt daran Prellen (Druck kurz nach dem Loslassen)
  char matrixBuf[64];
  snprintf(matrixBuf, sizeof(matrixBuf), "MATRIX:{\"r\":%d,\"c\":%d,\"pressed\":%d,\"t\":%lu}", r, c, isPressed ? 1 : 0,
    (unsigned long)(uint32_t)atMs);
  Serial.println(matrixBuf);
}

void onMatrixKeyChange(uint8_t r, uint8_t c, bool isPressed) {
  onMatrixKeyChange(r, c, isPressed, millis());
}

// Zeitgesteuerte Entscheidungen: Mod-Tap Tapping-Term, gepufferte Combo-Kandidaten und laufende Makros
void processDeferredKeys(unsigned long now) {
  tapHoldTick(now);
  autoShiftTick(now);
  doubleTapTick(now);
  leaderTick(now);

  // Gepufferte Combo-Kandidaten senden, falls Zeitfenster (comboTimeoutMs) ohne zweiten Tastendruck abgelaufen ist
  if (!isConfigMode && bleKeyboard.isConnected()) {
    for (int r = 0; r < NUM_ROWS; r++) {
      for (int c = 0; c < NUM_COLS; c++) {
        if (keyState[r][c] && !keySentToHost[r][c] && isComboCandidateKey(r, c)) {
          if ((unsigned long)(now - keyPressTime[r][c]) >= comboBufferMs(r, c)) {
            uint16_t act = pressedAction[r][c];
            recordRepeatAction(act);
            if (act > 0 && act <= 0xFF) {
              bleKeyboard.pressLockable((uint8_t)act);
              keySentToHost[r][c] = true;
            } else if (isKeyPairAction(act)) {
              if (pressKeyPair(act)) keySentToHost[r][c] = true;
            } else if (isUmlautAction(act)) {
              sendUmlaut(act);
              keySentToHost[r][c] = true;
            } else if (isMacroAction(act)) {
              startMacro(act, now, r, c);
              keySentToHost[r][c] = true;
            } else if (isBleHostAction(act)) {
              bleHostSwitchPress(act);
              keySentToHost[r][c] = true;
            } else if (isDynamicMacroAction(act)) {
              dynamicMacroPress(act, now);
              keySentToHost[r][c] = true;
            } else if (act == ACT_KEY_LOCK) {
              if (keyLockBuffered[r][c]) bleKeyboard.keyLockArm();
              keyLockBuffered[r][c] = false;
              keySentToHost[r][c] = true;
            } else if (act == ACT_LEADER) {
              if (leaderBuffered[r][c]) leaderState.start(now);
              leaderBuffered[r][c] = false;
              keySentToHost[r][c] = true;
            } else if (isRepeatKeyAction(act)) {
              repeatStartAt(r, c, act == ACT_ALT_REPEAT);
              keySentToHost[r][c] = true;
            } else if (isTextToggleAction(act)) {
              if (capsWordBuffered[r][c]) sendTextToggle(act);
              capsWordBuffered[r][c] = false;
              keySentToHost[r][c] = true;
            } else if (isMouseKeyAction(act)) {
              if (act >= 0x130 && act <= 0x132) autoMouseNote(now);
              if (act == 0x130) bleKeyboard.mousePressLockable(MOUSE_BUTTON_LEFT);
              else if (act == 0x131) bleKeyboard.mousePressLockable(MOUSE_BUTTON_RIGHT);
              else if (act == 0x132) bleKeyboard.mousePressLockable(MOUSE_BUTTON_MIDDLE);
              else { wheelSend(act, 1); wheelHoldStart(r, c, act, now); }
              keySentToHost[r][c] = true;
            } else if (isMouseMoveAction(act)) {
              mouseMoveStart(r, c, act, now);
              keySentToHost[r][c] = true;
            }
          }
        }
      }
    }
  }
  macroTick(now);
  debugMacroTick(now);
  mouseMoveTick(now);
  wheelHoldTick(now);
}
