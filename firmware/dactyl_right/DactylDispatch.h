#pragma once
/*
 * DactylDispatch.h — dispatchPress() und dispatchRelease(): Aktionen einer aufgelösten Taste ausführen.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

void dispatchPress(uint8_t r, uint8_t c, uint16_t action, uint8_t currentLayer) {
  pressedAction[r][c] = action;
  // Ein Merker ohne Loslassen (Combo, RELEASE_ALL) darf das Loslassen dieses Drucks nicht verschlucken
  leaderConsumed[r][c] = false;
  leaderBuffered[r][c] = false;
  keyLockBuffered[r][c] = false;
  // Leader: eine Taste der laufenden Erfassung sendet nichts und zählt nicht für Repeat
  if (leaderConsumeKey(r, c, action)) {
    // Nur die Anzeige: die Live-Ansicht sieht den Druck wie sein KEY_RELEASE; an den Host geht nichts
    char lbuf[128];
    snprintf(lbuf, sizeof(lbuf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Leader-Folge\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(lbuf));
    return;
  }
  // Ein Combo-Kandidat zählt erst, wenn seine Aktion gesendet wird (Release, Combo-Fenster, Halte-Entscheidung):
  // eine Combo verbraucht beide Tasten, ihre Einzelaktionen laufen nie
  // Solange beide Config-Combo-Tasten gehalten werden, geht von diesen Tasten nichts an den Host
  if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) recordRepeatAction(action);

  if (action >= 0x100 && action <= 0x107) {
    uint8_t l = action - 0x100;
    if (l < NUM_LAYERS) momentaryLayers[l] = true;
    uint8_t newL = getActiveLayer();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"MO_%d\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, l, action, currentLayer, newL);
    sendConfigNotification(String(buf));
    Serial.printf("LAYER: MO(%d) aktiv -> Layer %d\n", l, newL);
  } else if (isTapToggleAction(action)) {
    uint8_t l = tapToggleLayer(action);
    bool toggled = tapTogglePress(l, keyPressTime[r][c] ? keyPressTime[r][c] : millis());
    uint8_t newL = getActiveLayer();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"TT_%d\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, l, action, currentLayer, newL);
    sendConfigNotification(String(buf));
    Serial.printf("LAYER: TT(%d)%s -> Layer %d\n", l, toggled ? " Toggle" : "", newL);
  } else if (action >= 0x110 && action <= 0x117) {
    uint8_t l = action - 0x110;
    if (l == 0) {
      // TG_0 setzt alle getoggelten Ebenen zurück und wechselt fest auf Layer 0
      for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
    } else if (l < NUM_LAYERS) {
      toggleLayers[l] = !toggleLayers[l];
    }
    uint8_t newL = getActiveLayer();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"TG_%d\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, l, action, currentLayer, newL);
    sendConfigNotification(String(buf));
    Serial.printf("LAYER: TG(%d) -> Layer %d\n", l, newL);
  } else if (action == ACT_LAYER_UP || action == ACT_LAYER_DOWN) {
    uint8_t targetL = (action == ACT_LAYER_UP)
      ? ((currentLayer + 1) % NUM_LAYERS)
      : ((currentLayer == 0) ? (NUM_LAYERS - 1) : (currentLayer - 1));
    for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
    if (targetL > 0 && targetL < NUM_LAYERS) {
      toggleLayers[targetL] = true;
    }
    uint8_t newL = getActiveLayer();
    const char* actName = (action == ACT_LAYER_UP) ? "LAYER_UP" : "LAYER_DOWN";
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, actName, action, currentLayer, newL);
    sendConfigNotification(String(buf));
    Serial.printf("LAYER: %s -> Layer %d\n", actName, newL);
  } else if (isOslAction(action)) {
    oslPress(action, keyPressTime[r][c], effectiveTapTerm(resolveKeyTapTerm(currentLayer, r, c)));
    uint8_t newL = getActiveLayer();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"OSL_%d\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, action - ACT_OSL_BASE, action, currentLayer, newL);
    sendConfigNotification(String(buf));
    Serial.printf("LAYER: OSL(%d) gedrückt -> Layer %d\n", action - ACT_OSL_BASE, newL);
  } else if (action == ACT_NUM_WORD) {
    // Combo-Kandidaten sind ausgeschlossen (ADD_COMBO lehnt die Aktion ab): der Druck wirkt sofort
    numWordPress(keyPressTime[r][c] ? keyPressTime[r][c] : millis());
    uint8_t newL = getActiveLayer();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"NUM_WORD\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, action, currentLayer, newL);
    sendConfigNotification(String(buf));
  } else if (isTtAction(action)) {
    // Kein Combo-Kandidat (ADD_COMBO lehnt die Aktion ab): der Druck wird sofort vermerkt, der Tipp wirkt beim Loslassen
    ttPress(action, keyPressTime[r][c] ? keyPressTime[r][c] : millis());
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, action == ACT_TT_UP ? "TT_UP" : "TT_DOWN", action, currentLayer);
    sendConfigNotification(String(buf));
  } else if (isKeepAwakeAction(action)) {
    // Der Druck wirkt sofort, auch auf einer Combo-Position (ADD_COMBO lehnt die Aktion nur als Combo-Aktion ab).
    // Die linke Hälfte hat keine Maus: dort ohne Wirkung
#ifdef DACTYL_BLE_HOST
    if (!isConfigMode) keepAwakeToggle(keyPressTime[r][c] ? keyPressTime[r][c] : millis());
#endif
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"KEEP_AWAKE\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
  } else if (isDeepSleepAction(action)) {
    // Beide Hälften: die eigene Hälfte schläft, sobald alle Tasten losgelassen sind
    if (!isConfigMode) deepSleepKey.requested = true;
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"DEEP_SLEEP\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
  } else if (isClearStateAction(action)) {
    // Beide Hälften: die eigene Hälfte räumt auf; die linke bittet den Master um das Löschen seiner Text-Modi
    clearStatePress();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"CLEAR_STATE\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
  } else if (action == ACT_LAYER_LOCK) {
    uint8_t newL = applyLayerLock();
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"LAYER_LOCK\",\"code\":%d,\"layer\":%d,\"target_layer\":%d}", r, c, action, currentLayer, newL);
    sendConfigNotification(String(buf));
    Serial.printf("LAYER: LAYER_LOCK -> Layer %d\n", newL);
  } else if (isMediaAction(action)) {
    static const char* const mediaNames[] = {"Play/Pause", "Mute", "Vol+", "Vol-", "Next", "Prev", "Stop", "Mac Globe (Fn)",
                                             "Helligkeit +", "Helligkeit -", "Mission Control", "Launchpad"};
    const char* mediaName = mediaNames[action - ACT_MEDIA_FIRST];
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (action == ACT_MAC_GLOBE) bleKeyboard.press(KEY_MEDIA_GLOBE);
      else bleKeyboard.write(mediaKeyForAction(action));
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, mediaName, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Media-Taste gedrückt: [R%d, C%d] (L%d) -> %s (0x%02X)\n", r, c, currentLayer, mediaName, action);
  } else if (isMouseKeyAction(action)) {
    const char* mouseName = "MOUSE";
    if (action == 0x130) mouseName = "Linksklick";
    else if (action == 0x131) mouseName = "Rechtsklick";
    else if (action == 0x132) mouseName = "Mittelklick";
    else if (action == 0x133) mouseName = "Mausrad Hoch";
    else if (action == 0x134) mouseName = "Mausrad Runter";
    else if (action == ACT_MOUSE_WHEEL_LEFT) mouseName = "Mausrad Links";
    else if (action == ACT_MOUSE_WHEEL_RIGHT) mouseName = "Mausrad Rechts";

    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, mouseName, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Maus-Aktion gedrückt: [R%d, C%d] (L%d) -> %s (0x%02X)\n", r, c, currentLayer, mouseName, action);

    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        autoMouseNote(millis());
        if (action == 0x130) bleKeyboard.mousePressLockable(MOUSE_BUTTON_LEFT);
        else if (action == 0x131) bleKeyboard.mousePressLockable(MOUSE_BUTTON_RIGHT);
        else if (action == 0x132) bleKeyboard.mousePressLockable(MOUSE_BUTTON_MIDDLE);
        else { wheelSend(action, 1); wheelHoldStart(r, c, action, millis()); }
        keySentToHost[r][c] = true;
      }
    }
  } else if (isMouseMoveAction(action)) {
    static const char* const moveNames[4] = {"Maus Hoch", "Maus Runter", "Maus Links", "Maus Rechts"};
    const char* moveName = action == ACT_MOUSE_SLOW ? "Maus langsam" : action == ACT_MOUSE_FAST ? "Maus schnell" : moveNames[action - ACT_MOUSE_UP];
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, moveName, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Mausbewegung gedrückt: [R%d, C%d] (L%d) -> %s (0x%02X)\n", r, c, currentLayer, moveName, action);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        mouseMoveStart(r, c, action, millis());
        keySentToHost[r][c] = true;
      }
    }
  } else if (isKeyPairAction(action)) {
    uint8_t idx = action - ACT_KEY_PAIR_BASE;
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Paar %d\",\"code\":%d,\"layer\":%d}", r, c, idx, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Tastenpaar gedrückt: [R%d, C%d] (L%d) -> Paar %d\n", r, c, currentLayer, idx);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        if (pressKeyPair(action)) keySentToHost[r][c] = true;
      }
    }
  } else if (isMacroAction(action)) {
    uint8_t idx = action - ACT_MACRO_BASE;
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Makro %d\",\"code\":%d,\"layer\":%d}", r, c, idx, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Makro gedrückt: [R%d, C%d] (L%d) -> Makro %d\n", r, c, currentLayer, idx);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        // Auch ein ignorierter Start (Makro läuft schon) verbraucht die Taste: das Loslassen startet nichts
        startMacro(action, millis(), r, c);
        keySentToHost[r][c] = true;
      }
    }
  } else if (action == ACT_SWAP_HANDS) {
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Swap Hands\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Swap Hands gedrückt: [R%d, C%d] (L%d)\n", r, c, currentLayer);
    swapHandsPress(r, c);
    keySentToHost[r][c] = true;
  } else if (action == ACT_KEY_LOCK) {
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Key Lock\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Key Lock gedrückt: [R%d, C%d] (L%d)\n", r, c, currentLayer);
    // Die Taste sendet nichts; ohne Mac oder im Config Mode merkt sie nichts vor.
    // Als Combo-Kandidat gepuffert: eine ausgelöste Combo darf keine Vormerkung zurücklassen
    if (!isConfigMode && bleKeyboard.isConnected() && !isConfigComboSuppressed(r, c)) {
      if (isComboCandidateKey(r, c)) keyLockBuffered[r][c] = true;
      else { bleKeyboard.keyLockArm(); keySentToHost[r][c] = true; }
    }
  } else if (action == ACT_LEADER) {
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Leader\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Leader gedrückt: [R%d, C%d] (L%d)\n", r, c, currentLayer);
    // Die Taste sendet nichts; ohne Mac oder im Config Mode beginnt keine Erfassung
    if (!isConfigMode && bleKeyboard.isConnected() && !isConfigComboSuppressed(r, c)) {
      // Als Combo-Kandidat gepuffert: eine ausgelöste Combo darf keine Erfassung zurücklassen, die die nächste Taste verschluckt
      if (isComboCandidateKey(r, c)) leaderBuffered[r][c] = true;
      else { leaderState.start(millis()); keySentToHost[r][c] = true; }
    }
#ifdef DACTYL_BLE_HOST
  } else if (isBleHostAction(action)) {
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Host %d\",\"code\":%d,\"layer\":%d}", r, c, action - ACT_HOST_BASE + 1, action, currentLayer);
    sendConfigNotification(String(buf));
    if (!isConfigMode && !isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
      bleHostSwitchPress(action);
      keySentToHost[r][c] = true;
    }
#endif
  } else if (isDynamicMacroAction(action)) {
    const char* dmName = action == ACT_DM_REC ? "DM Rec" : (action == ACT_DM_SAVE ? "DM Save" : "DM Play");
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, dmName, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("%s gedrückt: [R%d, C%d] (L%d)\n", dmName, r, c, currentLayer);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        dynamicMacroPress(action, millis());
        keySentToHost[r][c] = true;
      }
    }
  } else if (isUmlautAction(action)) {
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Umlaut %d\",\"code\":%d,\"layer\":%d}", r, c, action - ACT_UMLAUT_BASE, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Umlaut gedrückt: [R%d, C%d] (L%d) -> 0x%03X\n", r, c, currentLayer, action);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        sendUmlaut(action);
        keySentToHost[r][c] = true;
      }
    }
  } else if (isRepeatKeyAction(action)) {
    repeatResolved[r][c] = 0;
    repeatRemote[r][c] = false;
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"Repeat\",\"code\":%d,\"layer\":%d}", r, c, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Repeat gedrückt: [R%d, C%d] (L%d)\n", r, c, currentLayer);
    // Als Combo-Kandidat gepuffert wie eine normale Taste: eine ausgelöste Combo verbraucht den Druck
    if (!isConfigMode && bleKeyboard.isConnected() && !isConfigComboSuppressed(r, c) && !isComboCandidateKey(r, c)) {
      repeatStartAt(r, c, action == ACT_ALT_REPEAT);
      keySentToHost[r][c] = true;
    }
  } else if (isOneShotAction(action) || isTextToggleAction(action)) {
    static const char* const osmNames[NUM_ONE_SHOT_ACTIONS] = {
      "OSM Ctrl", "OSM Shift", "OSM Alt", "OSM Cmd", "OSM RCtrl", "OSM RShift", "OSM RAlt", "OSM RCmd"
    };
    const char* name = action == ACT_SENTENCE_CASE ? "Sentence Case" : action == ACT_CAPS_WORD ? "Caps Word" : osmNames[action - ACT_ONE_SHOT_BASE];
    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, name, action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("%s gedrückt: [R%d, C%d] (L%d)\n", name, r, c, currentLayer);
    // Caps Word als Combo-Kandidat wird gepuffert: eine ausgelöste Combo schaltet es sonst bleibend um.
    // One-Shot-Tasten senden sofort; releaseAll() einer Combo lässt sie ohne Vormerken los.
    capsWordBuffered[r][c] = false;
    if (!isConfigMode && bleKeyboard.isConnected() && !isConfigComboSuppressed(r, c)) {
      if (isTextToggleAction(action) && isComboCandidateKey(r, c)) {
        // Gepuffert: nur ein Druck mit Host darf beim Loslassen oder nach dem Combo-Fenster umschalten
        capsWordBuffered[r][c] = true;
      } else {
        if (isTextToggleAction(action)) sendTextToggle(action);
        else bleKeyboard.oneShotPress(oneShotMaskForAction(action));
        keySentToHost[r][c] = true;
      }
    }
  } else if (action > 0 && action <= 0xFF) {
    String keyLabel = "";
    if (action >= 'a' && action <= 'z') keyLabel = String((char)toupper(action));
    else if (action >= 32 && action <= 126 && action != '"' && action != '\\') keyLabel = String((char)action);
    else if (action >= KEY_F1 && action <= KEY_F12) keyLabel = "F" + String(action - KEY_F1 + 1);
    else if (action >= KEY_F13 && action <= KEY_F24) keyLabel = "F" + String(action - KEY_F13 + 13);
    else if (action == KEY_RETURN) keyLabel = "Enter";
    else if (action == KEY_ESC) keyLabel = "Esc";
    else if (action == KEY_BACKSPACE) keyLabel = "Bksp";
    else if (action == KEY_TAB) keyLabel = "Tab";
    else if (action == KEY_DELETE) keyLabel = "Del";
    else if (action == KEY_CAPS_LOCK) keyLabel = "Caps";
    else if (action == KEY_INSERT) keyLabel = "Ins";
    else if (action == KEY_PRTSC) keyLabel = "PrtSc";
    else if (action == KEY_UP_ARROW) keyLabel = "Up";
    else if (action == KEY_DOWN_ARROW) keyLabel = "Down";
    else if (action == KEY_LEFT_ARROW) keyLabel = "Left";
    else if (action == KEY_RIGHT_ARROW) keyLabel = "Right";
    else if (action >= KEY_NUM_1 && action <= KEY_NUM_9) keyLabel = "Num" + String(action - KEY_NUM_1 + 1);
    else if (action == KEY_NUM_0) keyLabel = "Num0";
    else keyLabel = "Key" + String(action);

    char buf[128];
    snprintf(buf, sizeof(buf), "KEY_PRESS:{\"r\":%d,\"c\":%d,\"key\":\"%s\",\"code\":%d,\"layer\":%d}", r, c, keyLabel.c_str(), action, currentLayer);
    sendConfigNotification(String(buf));
    Serial.printf("Taste gedrückt: [R%d, C%d] (L%d) -> '%s' (0x%02X)\n", r, c, currentLayer, keyLabel.c_str(), action);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      // Wenn die Taste Teil einer definierten Combo ist, puffern wir das Senden um comboTimeoutMs,
      // damit beim Drücken des Chords (z. B. J+K) kein Buchstabe vorab gesendet wird!
      if (!isComboCandidateKey(r, c) && !isConfigComboSuppressed(r, c)) {
        bleKeyboard.pressLockable((uint8_t)action);
        keySentToHost[r][c] = true;
      }
    }
  }
}

void dispatchRelease(uint8_t r, uint8_t c, uint16_t action) {
  pressedAction[r][c] = 0;
  // Eine von Leader verbrauchte Taste sendet auch beim Loslassen nichts
  if (leaderConsumed[r][c]) {
    leaderConsumed[r][c] = false;
    keySentToHost[r][c] = false;
    return;
  }
  // Ein Combo-Kandidat, der nie gesendet wurde, sendet beim schnellen Loslassen seine Aktion (Einzeltipp).
  // Erst jetzt zählt sie für Repeat; eine ausgelöste Combo verbraucht beide Tasten und zählt nie.
  if (!keySentToHost[r][c] && isComboCandidateKey(r, c) && !wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
    recordRepeatAction(action);
  }

  if (action >= 0x100 && action <= 0x107) {
    uint8_t l = action - 0x100;
    if (l < NUM_LAYERS) momentaryLayers[l] = false;
    Serial.printf("LAYER: MO(%d) gelöst -> Layer %d\n", l, getActiveLayer());
  } else if (isTapToggleAction(action)) {
    uint8_t l = tapToggleLayer(action);
    tapToggleRelease(l, swapEventMs != 0 ? swapEventMs : millis());
    Serial.printf("LAYER: TT(%d) gelöst -> Layer %d\n", l, getActiveLayer());
  } else if (isOslAction(action)) {
    oslRelease(action);
  } else if (isTtAction(action)) {
    ttRelease(action);
  } else if (isMediaAction(action)) {
    if (!isConfigMode && action == ACT_MAC_GLOBE && bleKeyboard.isConnected()) {
      bleKeyboard.release(KEY_MEDIA_GLOBE);
    }
  } else if (isMouseKeyAction(action)) {
    // Das Halten einer Rad-Taste endet beim Loslassen, auch nach Host-Verlust
    wheelHoldStop(r, c);
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (keySentToHost[r][c]) {
        if (action == 0x130) bleKeyboard.mouseRelease(MOUSE_BUTTON_LEFT);
        else if (action == 0x131) bleKeyboard.mouseRelease(MOUSE_BUTTON_RIGHT);
        else if (action == 0x132) bleKeyboard.mouseRelease(MOUSE_BUTTON_MIDDLE);
        keySentToHost[r][c] = false;
      } else if (!wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
        // Wenn die Taste vor Ablauf des Combo-Timeouts losgelassen wurde (schneller Einzeltipp)
        if (action == 0x130) bleKeyboard.mouseClick(MOUSE_BUTTON_LEFT);
        else if (action == 0x131) bleKeyboard.mouseClick(MOUSE_BUTTON_RIGHT);
        else if (action == 0x132) bleKeyboard.mouseClick(MOUSE_BUTTON_MIDDLE);
        else wheelSend(action, 1);
      }
    }
  } else if (isMouseMoveAction(action)) {
    // Die Bewegung endet beim Loslassen, auch nach Host-Verlust; ein nie gesendeter Druck (Combo-Kandidat) tippt nichts
    mouseMoveStop(r, c);
    keySentToHost[r][c] = false;
  } else if (isRepeatKeyAction(action)) {
    if (repeatRemote[r][c] || repeatResolved[r][c]) {
      // Eine laufende Wiederholung endet immer, auch nach Host-Verlust oder einer Combo (die anderen Hälfte
      // läuft sonst weiter); repeatRelease prüft den Host selbst
      repeatStopAt(r, c);
      keySentToHost[r][c] = false;
    } else if (keySentToHost[r][c]) {
      keySentToHost[r][c] = false;
    } else if (!isConfigMode && bleKeyboard.isConnected() && !wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
      // Schneller Einzeltipp vor Ablauf des Combo-Timeouts
      if (repeatStartAt(r, c, action == ACT_ALT_REPEAT)) {
        delay(5);
        repeatStopAt(r, c);
      }
    }
  } else if (isOneShotAction(action)) {
    if (keySentToHost[r][c]) {
      if (bleKeyboard.isConnected()) bleKeyboard.oneShotRelease(oneShotMaskForAction(action));
      keySentToHost[r][c] = false;
      // Eine One-Shot-Taste sendet sofort, auch als Combo-Kandidat: sie zählt, wenn keine Combo sie verbraucht hat
      if (isComboCandidateKey(r, c) && !wasComboRecentlyActive(r, c)) recordRepeatAction(action);
    }
  } else if (isTextToggleAction(action)) {
    // Nur ein gepufferter Combo-Kandidat schaltet jetzt um (schneller Einzeltipp)
    // Ein Druck ohne Host (keySentToHost false, kein Combo-Kandidat) schaltet beim Loslassen nichts um
    if (keySentToHost[r][c]) {
      keySentToHost[r][c] = false;
    } else if (!isConfigMode && bleKeyboard.isConnected() && capsWordBuffered[r][c] &&
               !wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
      sendTextToggle(action);
    }
    capsWordBuffered[r][c] = false;
  } else if (isUmlautAction(action)) {
    // Die Folge ist beim Drücken schon vollständig gesendet; nur ein gepufferter Combo-Kandidat sendet jetzt
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (keySentToHost[r][c]) {
        keySentToHost[r][c] = false;
      } else if (!wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
        sendUmlaut(action);
      }
    }
  } else if (action == ACT_SWAP_HANDS) {
    keySentToHost[r][c] = false;
    swapHandsRelease(r, c, swapEventMs != 0 ? swapEventMs : millis());
  } else if (action == ACT_KEY_LOCK) {
    // Die Vormerkung begann beim Drücken; nur ein gepufferter Combo-Kandidat (schneller Einzeltipp) merkt sie jetzt vor
    if (keySentToHost[r][c]) {
      keySentToHost[r][c] = false;
    } else if (keyLockBuffered[r][c] && !isConfigMode && bleKeyboard.isConnected() && !wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
      bleKeyboard.keyLockArm();
    }
    keyLockBuffered[r][c] = false;
  } else if (action == ACT_LEADER) {
    // Die Erfassung begann beim Drücken; nur ein gepufferter Combo-Kandidat (schneller Einzeltipp) beginnt sie jetzt
    if (keySentToHost[r][c]) {
      keySentToHost[r][c] = false;
    } else if (leaderBuffered[r][c] && !isConfigMode && bleKeyboard.isConnected() && !wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
      leaderState.start(millis());
    }
    leaderBuffered[r][c] = false;
  } else if (isBleHostAction(action)) {
    if (keySentToHost[r][c]) {
      keySentToHost[r][c] = false;
    } else if (!isConfigMode && !wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
      bleHostSwitchPress(action);
    }
  } else if (isDynamicMacroAction(action)) {
    // Die Aktion lief schon beim Drücken; nur ein gepufferter Combo-Kandidat führt sie jetzt aus
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (keySentToHost[r][c]) {
        keySentToHost[r][c] = false;
      } else if (!wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
        dynamicMacroPress(action, millis());
      }
    }
  } else if (isMacroAction(action)) {
    // Das Makro läuft unabhängig vom Halten der Taste; nur ein gepufferter Combo-Kandidat startet jetzt
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (keySentToHost[r][c]) {
        keySentToHost[r][c] = false;
      } else if (!wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
        startMacro(action, millis());
      }
    }
  } else if (isKeyPairAction(action)) {
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (keySentToHost[r][c]) {
        releaseKeyPair(action);
        keySentToHost[r][c] = false;
      } else if (!wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
        // Schneller Einzeltipp vor Ablauf des Combo-Timeouts
        tapKeyPair(action);
      }
    }
  } else if (action > 0 && action <= 0xFF) {
    if (!isConfigMode && bleKeyboard.isConnected()) {
      if (keySentToHost[r][c]) {
        bleKeyboard.release((uint8_t)action);
        keySentToHost[r][c] = false;
      } else if (!wasComboRecentlyActive(r, c) && !isConfigComboKey(r, c)) {
        // Wenn die Taste vor Ablauf des Combo-Timeouts losgelassen wurde (schneller Einzeltipp)
        // UND nicht gerade Teil einer ausgelösten Combo war:
        bleKeyboard.pressLockable((uint8_t)action);
        delay(5);
        bleKeyboard.release((uint8_t)action);
      }
    }
  }
}
