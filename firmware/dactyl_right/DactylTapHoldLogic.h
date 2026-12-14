#pragma once
/*
 * DactylTapHoldLogic.h — Tap-Hold-Entscheidungen, Doppel-Tipp (Tap-Dance) und Replay der Warteschlange.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */


void applyMatrixKeyChange(uint8_t r, uint8_t c, bool isPressed, unsigned long now);

// Eager debounce per key (DactylDebounce.h): the press passes in the first pass, the release after debounceMs.
// Returns the reported state of the key. The matrix scan compares it with rawKeyState.
EagerDebounceKey matrixDebounce[NUM_ROWS][NUM_COLS] = {};
bool debouncedMatrixKey(uint8_t r, uint8_t c, bool rawPressed, unsigned long nowMs) {
  return debounceUpdate(matrixDebounce[r][c], rawPressed, nowMs, debounceMs, debounceMode);
}
// Clears the debounce state of one key (config combo reset).
void resetMatrixDebounceKey(uint8_t r, uint8_t c) {
  eagerDebounceReset(matrixDebounce[r][c]);
}
// Clears the debounce state of every key (config mode change, tests).
void resetMatrixDebounce() {
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++) eagerDebounceReset(matrixDebounce[r][c]);
}
void replayDeferredQueue();
bool anyTapHoldPending();
bool deferredKeysWaiting() { return deferredQueue.count > 0; }

// Auto Shift: das umgeschaltete ASCII-Zeichen (US-Layout) einer unumgeschalteten Zeichentaste, sonst 0
// (Leerzeichen, schon umgeschaltete Zeichen und alles außerhalb von 0x21..0x7E)
static inline uint16_t autoShiftedAscii(uint16_t c) {
  if (c >= 'a' && c <= 'z') return (uint16_t)(c - 'a' + 'A');
  if (c >= '1' && c <= '9') return (uint16_t)("!@#$%^&*("[c - '1']);
  switch (c) {
    case '0': return ')';
    case '-': return '_';
    case '=': return '+';
    case '[': return '{';
    case ']': return '}';
    case '\\': return '|';
    case ';': return ':';
    case '\'': return '"';
    case '`': return '~';
    case ',': return '<';
    case '.': return '>';
    case '/': return '?';
    default: return 0;
  }
}

// Auto Shift: Zeichenklasse des Modus (1 = alle, 2 = Ziffern und Symbole, 3 = Buchstaben, 4 = Symbole); 0 = aus
static inline bool autoShiftModeAllows(uint8_t mode, uint16_t c) {
  bool letter = c >= 'a' && c <= 'z';
  bool digit = c >= '0' && c <= '9';
  switch (mode) {
    case 1: return true;
    case 2: return !letter;
    case 3: return letter;
    case 4: return !letter && !digit;
    default: return false;
  }
}

// Per-Key-Zustand von Tap-Hold, Auto Shift, Quick-Tap und Prior-Idle: TapHoldState in DactylTapHold.h.
// Die Referenzen halten die bisherigen Namen.
TapHoldKey (&tapHold)[NUM_ROWS][NUM_COLS] = tapHoldState.keys;
AutoShiftKey (&autoShiftKeys)[NUM_ROWS][NUM_COLS] = tapHoldState.autoShift;
bool (&quickTapValid)[NUM_ROWS][NUM_COLS] = tapHoldState.quickTapValid;
unsigned long (&quickTapAt)[NUM_ROWS][NUM_COLS] = tapHoldState.quickTapAt;
bool (&quickTapHeld)[NUM_ROWS][NUM_COLS] = tapHoldState.quickTapHeld;
uint16_t (&quickTapWin)[NUM_ROWS][NUM_COLS] = tapHoldState.quickTapWin;
bool &priorKeyValid = tapHoldState.priorKeyValid;
unsigned long &priorKeyAt = tapHoldState.priorKeyAt;

// Zähler aller Tastendrücke beider Hälften (retroTap): ein Druck zwischen Halten und Loslassen bricht den Retro-Tipp ab
uint32_t retroPressSeq = 0;

// Einen Tastendruck vormerken (eigene Matrix oder Meldung der anderen Hälfte). Ein späterer Zeitpunkt gewinnt.
void notePriorKeyPress(unsigned long at) {
  retroPressSeq++;
  if (keepAwake.active) keepAwake.lastMs = at;
  if (!priorKeyValid || (int32_t)(uint32_t)(at - priorKeyAt) > 0) priorKeyAt = at;
  priorKeyValid = true;
}

// layerTimeoutMs (0 = aus): ohne Tastendruck beider Hälften für diese Zeit fallen alle per TG_n eingerasteten Ebenen
// zurück. Von LAYER_LOCK eingerastete Ebenen (layerLockedMask) und MO_n bleiben. Ein Tastendruck (retroPressSeq) oder
// eine Änderung der eingerasteten Ebenen startet die Frist neu. Aufruf in loop() mit millis().
uint32_t layerTimeoutSeenSeq = 0;
uint8_t layerTimeoutSeenMask = 0;
unsigned long layerTimeoutStampMs = 0;
void layerTimeoutExpire(unsigned long now) {
  layerLockedMask &= toggleLayerMask();   // eine gelöste Ebene ist nicht mehr eingerastet
  uint8_t mask = (uint8_t)(toggleLayerMask() & ~layerLockedMask);
  bool keyHeld = false;   // eine gehaltene Taste (z. B. Mausbewegung) hält die Ebene: die Frist läuft erst nach dem Loslassen
  for (int r = 0; r < NUM_ROWS && !keyHeld; r++) for (int c = 0; c < NUM_COLS; c++) if (keyState[r][c]) { keyHeld = true; break; }
  if (keyHeld || retroPressSeq != layerTimeoutSeenSeq || mask != layerTimeoutSeenMask) {
    layerTimeoutSeenSeq = retroPressSeq;
    layerTimeoutSeenMask = mask;
    layerTimeoutStampMs = now;
    return;
  }
  if (layerTimeoutMs == 0 || mask == 0 || (unsigned long)(now - layerTimeoutStampMs) < layerTimeoutMs) return;
  uint8_t before = getActiveLayer();
  for (int l = 1; l < NUM_LAYERS && l < 8; l++) if (mask & (1u << l)) toggleLayers[l] = false;
  layerTimeoutSeenMask = 0;
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: TIMEOUT -> Layer %d\n", after);
}

// layerLockTimeoutMinutes (0 = aus): ohne Tastendruck beider Hälften für diese Zeit löst sich jede von LAYER_LOCK
// eingerastete Ebene der eigenen Hälfte (jede Hälfte führt ihre Locks selbst). Die Start-Ebene (bootLayer) bleibt. Ein Tastendruck (retroPressSeq), eine gehaltene Taste oder eine
// Änderung der eingerasteten Ebenen startet die Frist neu. Aufruf in loop() mit millis().
uint32_t layerLockSeenSeq = 0;
uint8_t layerLockSeenMask = 0;
unsigned long layerLockStampMs = 0;
void layerLockTimeoutExpire(unsigned long now) {
  layerLockedMask &= toggleLayerMask();   // eine gelöste Ebene ist nicht mehr eingerastet
  uint8_t mask = layerLockedMask;
  if (bootLayer > 0 && bootLayer < 8) mask &= (uint8_t)~(1u << bootLayer);
  bool keyHeld = false;
  for (int r = 0; r < NUM_ROWS && !keyHeld; r++) for (int c = 0; c < NUM_COLS; c++) if (keyState[r][c]) { keyHeld = true; break; }
  if (keyHeld || retroPressSeq != layerLockSeenSeq || mask != layerLockSeenMask) {
    layerLockSeenSeq = retroPressSeq;
    layerLockSeenMask = mask;
    layerLockStampMs = now;
    return;
  }
  if (layerLockTimeoutMinutes == 0 || mask == 0 || (unsigned long)(now - layerLockStampMs) < (unsigned long)layerLockTimeoutMinutes * 60000UL) return;
  uint8_t before = getActiveLayer();
  for (int l = 1; l < NUM_LAYERS && l < 8; l++) if (mask & (1u << l)) toggleLayers[l] = false;
  layerLockedMask &= (uint8_t)~mask;
  layerLockSeenMask = 0;
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: LOCK_TIMEOUT -> Layer %d\n", after);
}

// true, wenn ein Druck zur Zeit now weniger als requirePriorIdleMs nach dem letzten Tastendruck liegt.
// Nur ein Tastendruck vor oder zur Zeit now zählt: ein zurückgehaltener Druck, der später mit seiner Scan-Zeit läuft,
// darf einen späteren Druck der anderen Hälfte nicht als "davor" sehen. 32-Bit-Differenz: nach über 24 Tagen ohne
// Tastendruck wird sie negativ und gilt nicht als kurz davor.
bool priorKeyRecent(unsigned long now) {
  if (requirePriorIdleMs == 0 || !priorKeyValid) return false;
  int32_t since = (int32_t)(uint32_t)(now - priorKeyAt);
  return since >= 0 && since < (int32_t)requirePriorIdleMs;
}

// Wirksamer Tapping-Term: der eigene Wert der Taste, sonst der Wert der Hälfte
static inline uint16_t effectiveTapTerm(uint16_t keyTerm) {
  return keyTerm != 0 ? keyTerm : tappingTermMs;
}

// Wirksamer Hold-Tap-Modus der Mod-Tap-Taste (r, c): die beim Druck gemerkte eigene Variante, sonst holdTapMode der Hälfte
static inline uint8_t effectiveHoldMode(uint8_t r, uint8_t c) {
  uint8_t f = tapHold[r][c].flavor;
  return (f >= 1 && f <= HOLD_FLAVOR_MAX) ? (uint8_t)(f - 1) : holdTapMode;
}

void resetTapHold() {
  tapHoldState.reset();
  deferredQueue.reset();
}

void tapHoldOnPress(uint8_t r, uint8_t c, uint16_t tapAct, uint16_t holdAct, uint8_t layer, unsigned long now, uint16_t term = 0, uint8_t flavor = 0) {
  tapHold[r][c] = { true, false, tapAct, holdAct, layer, now, term, retroPressSeq, flavor };
}

// -----------------------------------------------------------------------------
// Doppel-Tipp (Tap-Dance): zweiter Tipp innerhalb von TAPPING_TERM_MS nach dem ersten Loslassen
// -----------------------------------------------------------------------------
// Ein erster Tipp einer Taste mit Doppel-Tipp-Aktion wird zurückgehalten (waiting). Kommt der zweite
// Druck rechtzeitig, löst er die Doppel-Tipp-Aktion aus (active, solange gehalten). Sonst wird der
// erste Tipp nachträglich als normaler Tipp gesendet: nach Ablauf des Fensters oder sofort, wenn eine
// andere Taste gedrückt wird (Reihenfolge der Zeichen bleibt erhalten).
struct DoubleTapKey {
  bool waiting;          // Erster Tipp losgelassen, wartet auf zweiten Druck
  bool active;           // Doppel-Tipp-Aktion ist gedrückt
  uint16_t tapAction;    // Aufgeschobener Einzel-Tipp
  uint16_t dtapAction;
  uint8_t layer;
  unsigned long pressTime;     // Anschlag des ersten Tipps (für die Combo-Grace-Prüfung beim Nachholen)
  unsigned long releaseTime;
  uint16_t term;               // Eigener Tapping-Term der Taste (0 = Wert der Hälfte), gilt auch für das Fenster
  // Dreifach-Tipp (TTAPMAP): nur mit ttapAction != 0. Der zweite Druck entscheidet dann erst beim Loslassen oder nach
  // dem Tapping-Term: loslassen im Fenster -> waiting2 (wartet auf den dritten Druck), länger halten -> Doppel-Tipp-Aktion gehalten.
  uint16_t ttapAction;
  bool secondDown;             // Zweiter Druck gehalten, noch unentschieden
  bool waiting2;               // Zweiter Tipp losgelassen, wartet auf den dritten Druck
  unsigned long secondPress;   // Zeitpunkt des zweiten Drucks
};
DoubleTapKey doubleTap[NUM_ROWS][NUM_COLS];
// Beim Anschlag aufgelöste Doppel-Tipp-Aktion (ein Layer-Wechsel während des Haltens ändert sie nicht)
uint16_t tapHoldDtap[NUM_ROWS][NUM_COLS];
// Ebenso die Dreifach-Tipp-Aktion (0 = keine)
uint16_t tapHoldTtap[NUM_ROWS][NUM_COLS];

void resetDoubleTap() {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      doubleTap[r][c] = { false, false, 0, 0, 0, 0, 0, 0, 0, false, false, 0 };
      tapHoldDtap[r][c] = 0;
      tapHoldTtap[r][c] = 0;
    }
  }
}

void sendKeyReleaseNotification(uint8_t r, uint8_t c) {
  char buf[64];
  snprintf(buf, sizeof(buf), "KEY_RELEASE:{\"r\":%d,\"c\":%d}", r, c);
  sendConfigNotification(String(buf));
}

// Die Doppel-Tipp-Aktion einer Taste wird jetzt gedrückt (gehalten, bis die Taste losgelassen wird). Gemeinsamer Schritt
// für den zweiten Druck, den entschiedenen zweiten Druck mit Dreifach-Tipp-Aktion und den dritten Druck.
void doubleTapPressActive(uint8_t r, uint8_t c, uint8_t layer, unsigned long now) {
  DoubleTapKey &d = doubleTap[r][c];
  d.active = true;
  oslNoteKeyPress(d.dtapAction, 0, 0);
  numWordNoteKeyPress(d.dtapAction, 0, 0, now);   // die Doppel-Tipp-Aktion steht schon fest
  dispatchPress(r, c, d.dtapAction, layer);
}

// Zweiter Druck einer Taste mit Dreifach-Tipp-Aktion ist entschieden: die Doppel-Tipp-Aktion wird jetzt gedrückt.
void doubleTapActivateSecond(uint8_t r, uint8_t c) {
  doubleTap[r][c].secondDown = false;
  // Ebene des zweiten Drucks (comboPress.layer1), nicht die Ebene beim späten Entscheiden
  const uint8_t pressLayer = comboPress.layer1[r][c] > 0 ? (uint8_t)(comboPress.layer1[r][c] - 1) : getActiveLayer();
  doubleTapPressActive(r, c, pressLayer, millis());
}

// Wartenden Einzel-Tipp jetzt als normalen Tipp senden. Eine Taste mit Dreifach-Tipp-Aktion kann im zweiten Schritt
// warten: ein gehaltener zweiter Druck wird zur gehaltenen Doppel-Tipp-Aktion, ein losgelassener zweiter Tipp
// zum Tipp der Doppel-Tipp-Aktion.
void flushDoubleTap(uint8_t r, uint8_t c) {
  DoubleTapKey &d = doubleTap[r][c];
  if (d.secondDown) {
    doubleTapActivateSecond(r, c);
    DOUBLE_TAP_FLUSHED();
    return;
  }
  if (!d.waiting && !d.waiting2) return;
  const bool secondTap = d.waiting2;
  const uint16_t flushAction = secondTap ? d.dtapAction : d.tapAction;
  d.waiting = false;
  d.waiting2 = false;
  // Der Tipp gehört zum ersten Anschlag: dessen Zeitstempel für wasComboRecentlyActive() herstellen
  unsigned long savedPressTime = keyPressTime[r][c];
  keyPressTime[r][c] = d.pressTime;
  // Die Combo-Ebenenmaske gilt für die Ebene des ersten Anschlags, nicht für die Ebene beim Nachholen
  uint8_t savedPressLayer = comboPress.layer1[r][c];
  comboPress.layer1[r][c] = (uint8_t)(d.layer + 1);
  dispatchPress(r, c, flushAction, d.layer);
  dispatchRelease(r, c, flushAction);
  comboPress.layer1[r][c] = savedPressLayer;
  keyPressTime[r][c] = savedPressTime;
  // Die UI hat KEY_RELEASE schon beim Loslassen erhalten; nach dem späten KEY_PRESS erneut senden
  sendKeyReleaseNotification(r, c);
  DOUBLE_TAP_FLUSHED();
}

// Eine andere Taste wird gedrückt: wartende Einzel-Tipps vorher senden
void flushDoubleTapsExcept(uint8_t exceptR, uint8_t exceptC) {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (r == exceptR && c == exceptC) continue;
      flushDoubleTap(r, c);
    }
  }
}

// Ein Tastendruck der anderen Hälfte: alle wartenden Einzel-Tipps vorher senden (Master: vor einem linken
// Druck aus splitProcessRx; links: auf SPLIT_OP_TAP_FLUSH des Masters)
// Eine wartende Auto-Shift-Taste (autoShiftKeys) zählt wie ein wartender Tipp: sie geht als normaler Tipp vor der Taste der anderen Hälfte raus.
void autoShiftFlushExcept(uint8_t exceptR, uint8_t exceptC);
void flushAllDoubleTaps() {
  autoShiftFlushExcept(NUM_ROWS, NUM_COLS);
  flushDoubleTapsExcept(NUM_ROWS, NUM_COLS);
}

// true, wenn ein Einzel-Tipp auf einen möglichen zweiten Tipp wartet (links: SPLIT_OP_TAP_PENDING)
bool anyDoubleTapWaiting() {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (doubleTap[r][c].waiting || doubleTap[r][c].secondDown || doubleTap[r][c].waiting2 || autoShiftKeys[r][c].pending) return true;
    }
  }
  return false;
}

void doubleTapTick(unsigned long now) {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      const DoubleTapKey &d = doubleTap[r][c];
      if ((d.waiting || d.waiting2) && (unsigned long)(now - d.releaseTime) >= effectiveTapTerm(d.term)) {
        flushDoubleTap(r, c);
      } else if (d.secondDown && (unsigned long)(now - d.secondPress) >= effectiveTapTerm(d.term)) {
        flushDoubleTap(r, c);   // zweiter Druck länger als der Term gehalten: gehaltene Doppel-Tipp-Aktion
      }
    }
  }
}

// true, wenn eine Combo mit drei Tasten erst zwei gedrückte Tasten hat (darunter (r, c)), beide im Fenster und
// auf der Maske, und die dritte Taste noch im Fenster ab dem ersten Druck eintreffen kann.
bool hasPendingThreeKeyCombo(uint8_t i, uint8_t r, uint8_t c) {
  if (!comboHasThirdKey(i) || comboAllPressed(i) || !keyState[r][c]) return false;
  const KeyCombo &cb = userCombos[i];
  const uint8_t rs[3] = { cb.r1, cb.r2, cb.r3 }, cs[3] = { cb.c1, cb.c2, cb.c3 };
  unsigned long window = comboWindowMs(i), now = millis(), first = 0;
  int pressed = 0;
  for (int k = 0; k < 3; k++) {
    if (!keyState[rs[k]][cs[k]]) continue;
    if (!comboAppliesOnLayer(i, comboLayerForKey(rs[k], cs[k]))) return false;
    unsigned long t = keyPressTime[rs[k]][cs[k]];
    // Alle gedrückten Tasten liegen paarweise im Fenster; first = der älteste Druck (Abstand zu now am größten)
    for (int j = 0; j < k; j++) {
      if (keyState[rs[j]][cs[j]] && !comboTimesWithin(t, keyPressTime[rs[j]][cs[j]], window)) return false;
    }
    if (pressed == 0 || (unsigned long)(now - t) > (unsigned long)(now - first)) first = t;
    pressed++;
  }
  return pressed == 2 && (unsigned long)(now - first) < window;
}

// true, wenn (r, c) mit bereits gedrückten Partnertasten innerhalb des Fensters der Combo eine Combo bildet
// (bei drei Tasten müssen beide Partner gedrückt sein) oder eine Combo mit drei Tasten noch auf die dritte Taste wartet.
// Eine vollständige Combo wird im selben Scan von checkUserCombos() ausgelöst.
bool hasPressedComboPartnerInWindow(uint8_t r, uint8_t c) {
  for (uint8_t i = 0; i < numCombos; i++) {
    if (!comboContainsKey(i, r, c)) continue;
    if (hasPendingThreeKeyCombo(i, r, c)) return true;
    if (!comboAllPressed(i) || !comboOnMaskLayers(i) || !comboKeysInWindow(i)) continue;
    return true;
  }
  return false;
}

void activateTapHoldAsHold(uint8_t r, uint8_t c) {
  TapHoldKey &k = tapHold[r][c];
  if (!k.pending) return;
  k.pending = false;
  k.holdActive = true;
  // Taste nur mit Doppel-Tipp-Aktion (ohne Halte-Aktion): Halten drückt die Tap-Aktion wie eine normale Taste
  if (k.holdAction == 0) k.holdAction = k.tapAction;
  dispatchPress(r, c, k.holdAction, k.layer);
  // Die Hold-Entscheidung ist endgültig: eine als Combo-Kandidat gepufferte Halte-Aktion
  // (z. B. Ctrl) sofort an den Host senden, damit sie VOR der abhängigen Taste ankommt.
  // Ausnahme: Der Combo-Partner ist im Combo-Fenster gedrückt. Dann gewinnt die Combo im selben Scan,
  // und ein vorab gesendetes Ctrl würde durch releaseAll() als einzelnes Ctrl-Tippen am Host ankommen.
  if (!keySentToHost[r][c] && !isConfigMode && bleKeyboard.isConnected() && !isConfigComboSuppressed(r, c) &&
      !hasPressedComboPartnerInWindow(r, c)) {
    uint16_t act = k.holdAction;
    if (isComboCandidateKey(r, c)) recordRepeatAction(act);
    if (act > 0 && act <= 0xFF) {
      bleKeyboard.pressLockable((uint8_t)act);
      keySentToHost[r][c] = true;
    } else if (isKeyPairAction(act)) {
      if (pressKeyPair(act)) keySentToHost[r][c] = true;
    } else if (isUmlautAction(act)) {
      sendUmlaut(act);
      keySentToHost[r][c] = true;
    } else if (isMacroAction(act)) {
      startMacro(act, millis(), r, c);
      keySentToHost[r][c] = true;
    } else if (isBleHostAction(act)) {
      bleHostSwitchPress(act);
      keySentToHost[r][c] = true;
    } else if (isDynamicMacroAction(act)) {
      dynamicMacroPress(act, millis());
      keySentToHost[r][c] = true;
    } else if (act == ACT_KEY_LOCK) {
      if (keyLockBuffered[r][c]) bleKeyboard.keyLockArm();
      keyLockBuffered[r][c] = false;
      keySentToHost[r][c] = true;
    } else if (act == ACT_LEADER) {
      if (leaderBuffered[r][c]) leaderState.start(millis());
      leaderBuffered[r][c] = false;
      keySentToHost[r][c] = true;
    } else if (isRepeatKeyAction(act)) {
      repeatStartAt(r, c, act == ACT_ALT_REPEAT);
      keySentToHost[r][c] = true;
    } else if (isTextToggleAction(act)) {
      // dispatchPress hat den Druck nur mit Host gepuffert; ohne ihn schaltet die Hold-Entscheidung nichts um
      if (capsWordBuffered[r][c]) sendTextToggle(act);
      capsWordBuffered[r][c] = false;
      keySentToHost[r][c] = true;
    } else if (act >= 0x130 && act <= 0x132) {
      autoMouseNote(millis());
      if (act == 0x130) bleKeyboard.mousePressLockable(MOUSE_BUTTON_LEFT);
      else if (act == 0x131) bleKeyboard.mousePressLockable(MOUSE_BUTTON_RIGHT);
      else bleKeyboard.mousePressLockable(MOUSE_BUTTON_MIDDLE);
      keySentToHost[r][c] = true;
    } else if (isWheelAction(act)) {
      wheelSend(act, 1);
      wheelHoldStart(r, c, act, millis());
      keySentToHost[r][c] = true;
    } else if (isMouseMoveAction(act)) {
      mouseMoveStart(r, c, act, millis());
      keySentToHost[r][c] = true;
    }
  }
}

// Vor einer Änderung der Paar-Tabelle: an den Host gesendete Paare mit der noch gültigen Tabelle loslassen.
// Sonst bleibt eine Taste am Host hängen, weil das spätere Release die geänderte Tabelle liest.
// Die Taste gilt danach als verbraucht: ihr physisches Loslassen sendet nichts mehr.
void releaseHeldKeyPairs() {
  REPEAT_RELEASE_HELD_PAIRS();
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      // Ein Paar, das REPEAT hält: pressedAction ist ACT_REPEAT, das Paar steht in repeatResolved
      if (isRepeatKeyAction(pressedAction[r][c]) && isKeyPairAction(repeatResolved[r][c])) {
        if (bleKeyboard.isConnected()) releaseKeyPair(repeatResolved[r][c]);
        repeatResolved[r][c] = 0;
        keySentToHost[r][c] = false;
        pressedAction[r][c] = 0;
        tapHold[r][c].holdActive = false;
        doubleTap[r][c].active = false;
        continue;
      }
      if (!keySentToHost[r][c] || !isKeyPairAction(pressedAction[r][c])) continue;
      if (bleKeyboard.isConnected()) releaseKeyPair(pressedAction[r][c]);
      keySentToHost[r][c] = false;
      pressedAction[r][c] = 0;
      tapHold[r][c].holdActive = false;
      doubleTap[r][c].active = false;
    }
  }
}

// Eine Combo hat die Taste verbraucht: offene Tap-Hold-Entscheidung verwerfen und eine bereits
// aktive Halte-Aktion zurücknehmen, damit die Einzelaktion nicht zusätzlich zur Combo wirkt.
void cancelTapHoldForCombo(uint8_t r, uint8_t c) {
  TapHoldKey &k = tapHold[r][c];
  if (k.holdActive) {
    k.holdActive = false;
    // Combo hat bereits releaseAll() gesendet; nur den Layer-/Aktionszustand zurücksetzen
    keySentToHost[r][c] = false;
    dispatchRelease(r, c, k.holdAction);
  }
  k.pending = false;
  autoShiftKeys[r][c].pending = false;
  DoubleTapKey &d = doubleTap[r][c];
  d.secondDown = false;   // ein unentschiedener zweiter Druck der Dreifach-Tipp-Taste fällt mit der Combo weg
  if (d.active) {
    d.active = false;
    keySentToHost[r][c] = false;
    dispatchRelease(r, c, d.dtapAction);
  }
  if (!anyTapHoldPending() && deferredQueue.count > 0) {
    replayDeferredQueue();
  }
}

// Eine andere Taste wurde gedrückt, während Mod-Tap-Tasten noch unentschieden sind:
// Diese werden sofort zu Hold (z. B. Strg halten + C tippen innerhalb des Tapping-Terms).
// onlyOtherKeyMode: nur Tasten mit dem Modus HOLD_MODE_OTHER_KEY_PRESS (eigene Variante oder holdTapMode der Hälfte)
void resolvePendingTapHoldsAsHold(uint8_t exceptR, uint8_t exceptC, bool onlyOtherKeyMode = false) {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (r == exceptR && c == exceptC) continue;
      if (!tapHold[r][c].pending) continue;
      if (onlyOtherKeyMode && effectiveHoldMode(r, c) != HOLD_MODE_OTHER_KEY_PRESS) continue;
      activateTapHoldAsHold(r, c);
    }
  }
}

// Modus, der das Puffern weiterer Tasten bestimmt: der Modus der zuletzt gedrückten offenen Mod-Tap-Taste, die nicht
// sofort bei der zweiten Taste entscheidet. Ohne eine solche Taste HOLD_MODE_OTHER_KEY_PRESS (nichts wird gepuffert).
uint8_t pendingDeferMode() {
  uint8_t mode = HOLD_MODE_OTHER_KEY_PRESS;
  bool found = false;
  unsigned long newest = 0;
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (!tapHold[r][c].pending) continue;
      uint8_t m = effectiveHoldMode(r, c);
      if (m == HOLD_MODE_OTHER_KEY_PRESS) continue;
      if (!found || (long)(tapHold[r][c].pressTime - newest) > 0) {
        found = true;
        newest = tapHold[r][c].pressTime;
        mode = m;
      }
    }
  }
  return mode;
}

// Opposite-Hand-Regel (chordalHold): Ein Druck (r, c) derselben Hälfte entscheidet offene Mod-Tap-Tasten sofort als Tipp.
// Ausgenommen sind die Daumenreihe (gedrückte Taste und Mod-Tap-Taste), Layer-Tap mit MO_n, Tasten mit Doppel-Tipp-Aktion
// und Tasten in chordalHoldExclusions:
// sie behalten die Entscheidung von holdTapMode. Ein Druck der anderen Hälfte läuft nicht hierüber (HOLD_RESOLVE).
void resolvePendingTapHoldsAsTapSameHalf(uint8_t r, uint8_t c, unsigned long now) {
  if (!chordalHold || r >= CHORDAL_THUMB_ROW) return;
  // Zeit und Ebene des Drucks gelten nur für diese Prüfung (Combo-Fenster). Der Aufrufer kann den Druck danach noch
  // puffern: dann dürfen beide Werte nicht bleiben, sonst paart checkUserCombos() die gepufferte Taste mit der offenen.
  unsigned long savedTime = keyPressTime[r][c];
  uint8_t savedLayer = comboPress.layer1[r][c];
  keyPressTime[r][c] = now;
  comboPress.layer1[r][c] = (uint8_t)(getActiveLayer() + 1);
  for (int pr = 0; pr < CHORDAL_THUMB_ROW; pr++) {
    for (int pc = 0; pc < NUM_COLS; pc++) {
      if (pr == r && pc == c) continue;
      TapHoldKey &k = tapHold[pr][pc];
      if (!k.pending || tapHoldDtap[pr][pc] != 0 || k.tapAction == 0) continue;
      // Von chordalHold ausgenommene Taste (chordalHoldExclusions): bleibt offen und entscheidet nach holdTapMode
      if (chordalExIsExempt(chordalHoldExclusions, pr, pc)) continue;
      // Tapping-Term schon erreicht (Tick lief noch nicht): die Taste ist Hold, die Regel ändert das nicht
      if ((unsigned long)(now - k.pressTime) >= effectiveTapTerm(k.term)) continue;
      if ((k.holdAction >= ACT_MO_BASE && k.holdAction < ACT_MO_BASE + NUM_LAYERS) || isTapToggleAction(k.holdAction)) continue;
      // Beide Tasten bilden eine Combo im Fenster: checkUserCombos() löst sie im selben Scan aus; der Tipp darf nicht vorher raus
      if (hasPressedComboPartnerInWindow(pr, pc)) continue;
      k.pending = false;
      dispatchPress(pr, pc, k.tapAction, k.layer);
      dispatchRelease(pr, pc, k.tapAction);
    }
  }
  keyPressTime[r][c] = savedTime;
  comboPress.layer1[r][c] = savedLayer;
}

// true, wenn eine Mod-Tap-Taste noch unentschieden ist (links und rechts: SPLIT_OP_HOLD_PENDING an die andere Hälfte)
bool anyTapHoldPending() {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (tapHold[r][c].pending) return true;
    }
  }
  return false;
}

// Ein Druck der anderen Hälfte (SPLIT_OP_HOLD_RESOLVE, Master: vor einem linken Druck): alle offenen Mod-Tap-Tasten
// als Halten entscheiden. Eine Layer-Taste setzt dabei ihre Ebene; der Aufrufer meldet sie danach (LAYER_STATE).
void resolveAllPendingTapHoldsAsHold() {
  resolvePendingTapHoldsAsHold(NUM_ROWS, NUM_COLS);
}

// Während einer wartenden Mod-Tap-Taste gepufferte Tastenereignisse abspielen
void replayDeferredQueue() {
  if (deferredQueue.replaying) return;
  deferredQueue.replaying = true;
  while (deferredQueue.count > 0) {
    if (anyTapHoldPending()) {
      // chordalHold: ein gepufferter Druck derselben Hälfte entscheidet die offene Mod-Tap-Taste als Tipp
      const DeferredKeyEvent &next = deferredQueue.items[deferredQueue.head];
      if (!chordalHold || !next.pressed) break;
      resolvePendingTapHoldsAsTapSameHalf(next.row, next.col, next.time);
      if (anyTapHoldPending()) break;
    }
    DeferredKeyEvent ev;
    if (!deferredQueuePop(ev)) break;
    applyMatrixKeyChange(ev.row, ev.col, ev.pressed, ev.time);
  }
  deferredQueue.replaying = false;
}

// Gibt true zurück, wenn die Taste vom Tap-Hold-Automaten behandelt wurde.
// dtapAct != 0: ein Tipp wird nicht sofort gesendet, sondern wartet auf einen möglichen zweiten Tipp.
bool tapHoldOnRelease(uint8_t r, uint8_t c, unsigned long now, uint16_t dtapAct = 0, uint16_t ttapAct = 0) {
  TapHoldKey &k = tapHold[r][c];
  // Release wird vor dem Tick verarbeitet: Tapping-Term hier erneut prüfen,
  // sonst würde ein Halten über tappingTermMs noch als Tap gewertet.
  if (k.pending && (unsigned long)(now - k.pressTime) >= effectiveTapTerm(k.term)) {
    activateTapHoldAsHold(r, c);
  }
  if (k.pending) {
    k.pending = false;
    if (dtapAct != 0) {
      doubleTap[r][c] = { true, false, k.tapAction, dtapAct, k.layer, k.pressTime, now, k.term, ttapAct, false, false, 0 };
      if (!anyTapHoldPending() && deferredQueue.count > 0) replayDeferredQueue();
      return true;
    }
    dispatchPress(r, c, k.tapAction, k.layer);
    dispatchRelease(r, c, k.tapAction);
    if (effectiveQuickTap(resolveKeyQuickTap(k.layer, r, c)) > 0) {
      quickTapValid[r][c] = true;
      quickTapAt[r][c] = now;
    }
    if (!anyTapHoldPending() && deferredQueue.count > 0) replayDeferredQueue();
    return true;
  }
  if (k.holdActive) {
    k.holdActive = false;
    dispatchRelease(r, c, k.holdAction);
    // retroTap: Halten ohne Tastendruck beider Hälften dazwischen sendet beim Loslassen den Tipp nach.
    // Ausgenommen: Tasten mit Doppel-Tipp-Aktion und Tasten ohne eigene Halte-Aktion (Halten war schon der Tipp).
    if (retroTap && k.retroSeq == retroPressSeq && tapHoldDtap[r][c] == 0 && k.tapAction != 0 && k.holdAction != k.tapAction) {
      oslNoteKeyPress(k.tapAction, 0, 0);
      dispatchPress(r, c, k.tapAction, k.layer);
      dispatchRelease(r, c, k.tapAction);
    }
    if (!anyTapHoldPending() && deferredQueue.count > 0) replayDeferredQueue();
    return true;
  }
  return false;
}

void tapHoldTick(unsigned long now) {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (tapHold[r][c].pending && (unsigned long)(now - tapHold[r][c].pressTime) >= effectiveTapTerm(tapHold[r][c].term)) {
        activateTapHoldAsHold(r, c);
      }
    }
  }
  if (!anyTapHoldPending() && deferredQueue.count > 0) {
    replayDeferredQueue();
  }
}
