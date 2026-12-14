#pragma once
/*
 * DactylComboCheck.h — Combo-Prüfung (checkUserCombos), Remote-Aktualisierung und Kandidaten-Abfragen.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

// -----------------------------------------------------------------------------
// Benutzerdefinierte Combos / Chords
// -----------------------------------------------------------------------------
bool wasComboRecentlyActive(uint8_t r, uint8_t c) {
  unsigned long now = millis();
  for (uint8_t i = 0; i < numCombos; i++) {
    if (comboContainsKey(i, r, c)) {
      if (comboRuntime[i].active) return true;
      if (comboRuntime[i].lastReleaseTime > 0 && ((unsigned long)(now - comboRuntime[i].lastReleaseTime) < 300)) {
        // Nur unterdrücken, wenn der Tastendruck VOR oder WÄHREND des Chords gestartet wurde.
        // Ein NEUER Tastendruck nach dem Chord ist legitim und wird nicht blockiert!
        // Vorzeichenbehafteter Cast für sichere Rollover-Differenz:
        if ((long)(keyPressTime[r][c] - comboRuntime[i].lastReleaseTime) <= 0) {
          return true;
        }
      }
    }
  }
  return false;
}

// Ein Combo-Kandidat wird gepuffert. Das gilt nur, wenn eine Combo mit der Taste auf der Ebene des Drucks gilt:
// eine Taste außerhalb der Ebenenmaske sendet sofort, ohne Combo-Verzögerung.
bool isComboCandidateKey(uint8_t r, uint8_t c) {
  uint8_t layer = comboLayerForKey(r, c);
  for (uint8_t i = 0; i < numCombos; i++) {
    if (comboContainsKey(i, r, c)) {
      if (comboAppliesOnLayer(i, layer)) return true;
    }
  }
  return false;
}

// Linke Hälfte: eine gehaltene Taste einer Hälften-Combo alle COMBO_REMOTE_REFRESH_MS erneut melden. Der Master löscht den Zustand bei
// RELEASE_ALL (auch bei dem RELEASE_ALL einer linken Combo oder eines Makros); ohne Auffrischung löste der rechte Partner dann nie aus.
#define COMBO_REMOTE_REFRESH_MS 200
void comboRemoteRefresh(unsigned long now) {
  if (!DEVICE_IS_LEFT) return;
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (!comboReport.sent[r][c]) continue;
      if (!keyState[r][c]) { comboReport.sent[r][c] = false; continue; }
      if ((unsigned long)(now - comboReport.refreshAt[r][c]) < COMBO_REMOTE_REFRESH_MS) continue;
      comboReport.refreshAt[r][c] = now;
      unsigned long heldMs = (unsigned long)(now - keyPressTime[r][c]);
      uint8_t ageSteps = heldMs >= 100UL * SPLIT_COMBO_KEY_AGE_MAX ? SPLIT_COMBO_KEY_AGE_MAX : (uint8_t)(heldMs / 100UL);
      COMBO_REMOTE_KEY_SEND(r, c, true, comboLayerForKey(r, c), (uint8_t)(1 + ageSteps));
    }
  }
}

// Linke Hälfte: der Master hat die Hälften-Combo mit der linken Taste (r, c) ausgelöst. Die Taste ist verbraucht wie bei einer
// Combo dieser Hälfte. Eine Taste, die schon als Einzeltaste ging oder losgelassen ist, bleibt unberührt.
void comboRemoteConsumed(uint8_t r, uint8_t c) {
  if (!DEVICE_IS_LEFT || r >= NUM_ROWS || c >= NUM_COLS) return;
  if (!keyState[r][c] || keySentToHost[r][c]) return;
  // Ein Treffer gilt nur für einen frischen Druck: ein spät zugestelltes Paket trifft keinen neuen Druck derselben Taste
  if ((unsigned long)(millis() - keyPressTime[r][c]) > COMBO_WINDOW_MAX + COMBO_SPLIT_GRACE_MS) return;
  for (uint8_t i = 0; i < numCombos; i++) {
    if (!comboIsBilateral(i) || !comboContainsKey(i, r, c) || comboRuntime[i].active) continue;
    if (!comboAppliesOnLayer(i, comboLayerForKey(r, c))) continue;
    comboRuntime[i].active = true;
    cancelTapHoldForCombo(r, c);
    keySentToHost[r][c] = true;
    mouseMoveStop(r, c);
    wheelHoldStop(r, c);
    return;
  }
}

void checkUserCombos() {
  unsigned long now = millis();
  comboRemoteRefresh(now);
  for (uint8_t i = 0; i < numCombos; i++) {
    // Erste Taste dieser Hälfte (Repeat-Aktion als Tipp dieser Taste); eine Hälften-Combo hat genau eine lokale Taste
    uint8_t r1 = 0, c1 = 0;
    for (uint8_t k = 0; k < comboKeyCount(i); k++) {
      if (comboKeyIsLocal(i, k)) { r1 = comboKeyRow(i, k); c1 = comboKeyCol(i, k); break; }
    }

    bool bothPressed = comboAllPressed(i);
    // Die linke Hälfte löst eine Hälften-Combo nie selbst aus (bothPressed ist dort immer false): sie erfährt den Treffer
    // mit COMBO_CONSUMED (comboRemoteConsumed). Ihre Combo bleibt aktiv, solange die eigene Taste gehalten wird.
    bool held = (DEVICE_IS_LEFT && comboIsBilateral(i)) ? comboLocalPressed(i) : bothPressed;
    bool leaderBlocked = false;
    for (uint8_t k = 0; k < comboKeyCount(i); k++) {
      if (comboKeyIsLocal(i, k) && leaderConsumed[comboKeyRow(i, k)][comboKeyCol(i, k)]) leaderBlocked = true;
    }
    if (bothPressed && !comboRuntime[i].active && !leaderBlocked) {
      // Alle Tasten müssen innerhalb des Fensters der Combo (windowMs oder comboTimeoutMs) gedrückt worden sein!
      // Wenn eine Taste schon lange gehalten wurde und man dann schnell tippt, ist es KEINE Combo!
      bool inWindow = comboKeysInWindow(i);
      // Alle Tasten müssen auf einer Ebene der Maske gedrückt worden sein: nur dann wurden sie gepuffert
      bool onMaskLayers = comboOnMaskLayers(i);

      if (inWindow && onMaskLayers) {
        comboRuntime[i].active = true;
        // Die Combo verbraucht ihre Tasten dieser Hälfte: deren Mod-Tap-Entscheidung darf nicht mehr greifen.
        // Beide Tasten als an Host gesendet markieren, damit lingernde Tasten nach dem Chord
        // nicht nach Ablauf der 300ms Grace Period versehentlich als Einzeltaste nachfeuern!
        for (uint8_t k = 0; k < comboKeyCount(i); k++) {
          if (!comboKeyIsLocal(i, k)) {
            // Taste der linken Hälfte: der Master meldet ihr den Treffer; sie verbraucht ihre Taste selbst
            COMBO_REMOTE_CONSUMED_SEND(comboKeyRow(i, k), comboKeyCol(i, k));
            continue;
          }
          uint8_t kr = comboKeyRow(i, k), kc = comboKeyCol(i, k);
          cancelTapHoldForCombo(kr, kc);
          keySentToHost[kr][kc] = true;
          mouseMoveStop(kr, kc);
          wheelHoldStop(kr, kc);
        }

        // Sofort Einzeltasten auf Mac loslassen, damit der Combo-Chord die Einzeltasten überschreibt.
        // releaseAll() löst auch die Codes eines laufenden Makros; das Makro endet hier.
      stopMacro(false);
        if (!isConfigMode && bleKeyboard.isConnected()) {
          bleKeyboard.releaseAll();
        }
        uint16_t act = userCombos[i].action;
        if (userCombos[i].behavior != 2) recordRepeatAction(act);
        if (userCombos[i].behavior == 0 && act == ACT_LAYER_LOCK) { // KEY_PRESS: Layer lock braucht keinen Host
          applyLayerLock();
          sendConfigNotification("COMBO_TRIGGER:{\"idx\":" + String(i) + ",\"act\":" + String(act) + "}");
        } else if (userCombos[i].behavior == 0) { // KEY_PRESS
          if (!isConfigMode && bleKeyboard.isConnected()) {
            if (isMediaAction(act)) {
              if (act == ACT_MAC_GLOBE) { bleKeyboard.press(KEY_MEDIA_GLOBE); delay(10); bleKeyboard.release(KEY_MEDIA_GLOBE); }
              else bleKeyboard.write(mediaKeyForAction(act));
            } else if (isMouseKeyAction(act)) {
              if (act >= 0x130 && act <= 0x132) autoMouseNote(millis());
              if (act == 0x130) bleKeyboard.mouseClick(MOUSE_BUTTON_LEFT);
              else if (act == 0x131) bleKeyboard.mouseClick(MOUSE_BUTTON_RIGHT);
              else if (act == 0x132) bleKeyboard.mouseClick(MOUSE_BUTTON_MIDDLE);
              else wheelSend(act, 1);
            } else if (isUmlautAction(act)) {
              sendUmlaut(act);
            } else if (isOneShotAction(act)) {
              bleKeyboard.oneShotPress(oneShotMaskForAction(act));
              bleKeyboard.oneShotRelease(oneShotMaskForAction(act));
            } else if (isTextToggleAction(act)) {
              sendTextToggle(act);
            } else if (isRepeatKeyAction(act)) {
              // Wie ein Tipp der ersten Combo-Taste
              if (repeatStartAt(r1, c1, act == ACT_ALT_REPEAT)) {
                delay(5);
                repeatStopAt(r1, c1);
              }
            } else if (act <= 0xFF) {
              bleKeyboard.write((uint8_t)act);
            }
          }
          sendConfigNotification("COMBO_TRIGGER:{\"idx\":" + String(i) + ",\"act\":" + String(act) + "}");
        } else if (userCombos[i].behavior == 1) { // MODIFIER_HOLD
          if (!isConfigMode && bleKeyboard.isConnected()) {
            if (act >= 0x130 && act <= 0x132) {
              autoMouseNote(millis());
              if (act == 0x130) bleKeyboard.mousePress(MOUSE_BUTTON_LEFT);
              else if (act == 0x131) bleKeyboard.mousePress(MOUSE_BUTTON_RIGHT);
              else if (act == 0x132) bleKeyboard.mousePress(MOUSE_BUTTON_MIDDLE);
            } else if (act <= 0xFF) {
              bleKeyboard.press((uint8_t)act);
            }
          }
          sendConfigNotification("COMBO_TRIGGER:{\"idx\":" + String(i) + ",\"act\":" + String(act) + "}");
        } else if (userCombos[i].behavior == 2) { // LAYER_TOGGLE
          uint8_t l = act & 0x07;
          if (l == 0) {
            for (int j = 1; j < NUM_LAYERS; j++) toggleLayers[j] = false;
          } else if (l < NUM_LAYERS) {
            toggleLayers[l] = !toggleLayers[l];
          }
          sendConfigNotification("COMBO_TRIGGER:{\"idx\":" + String(i) + ",\"act\":" + String(act) + "}");
        }
      }
    } else if (!held && comboRuntime[i].active) {
      comboRuntime[i].active = false;
      comboRuntime[i].lastReleaseTime = now;
      // Die linke Hälfte hat eine Hälften-Combo nie gedrückt: den Halt löst der Master
      if (userCombos[i].behavior == 1 && !(DEVICE_IS_LEFT && comboIsBilateral(i))) { // MODIFIER_HOLD
        uint16_t act = userCombos[i].action;
        if (!isConfigMode && bleKeyboard.isConnected()) {
          if (act >= 0x130 && act <= 0x132) {
            if (act == 0x130) bleKeyboard.mouseRelease(MOUSE_BUTTON_LEFT);
            else if (act == 0x131) bleKeyboard.mouseRelease(MOUSE_BUTTON_RIGHT);
            else if (act == 0x132) bleKeyboard.mouseRelease(MOUSE_BUTTON_MIDDLE);
          } else if (act <= 0xFF) {
            bleKeyboard.release((uint8_t)act);
          }
        }
      }
    }
  }
}
