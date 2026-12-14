#pragma once
/*
 * DactylMacros.h — Makros, Dynamic-Macro-Anbindung, BLE-Host-Wechsel und Debug-Makro.
 *
 * Kein eigenständiger Header: er wird nur von DactylLogic.h an der Stelle des früheren Blocks
 * eingebunden und braucht dessen Zustand und Funktionen. Die Reihenfolge der Einbindung bleibt
 * gleich zur früheren Textreihenfolge. Details: FEATURES.md, Abschnitt "Split of `DactylLogic.h`".
 */

// -----------------------------------------------------------------------------
// Makros (ACT_MACRO_BASE + Index): nicht blockierende Folge aus TAP, DOWN, UP und PAUSE
// -----------------------------------------------------------------------------
// Darf der nächste Makro-Schritt ein HID-Ereignis erzeugen? Die linke Hälfte prüft hier den Platz in der
// Sendewarteschlange: ein Makro wartet, statt Ereignisse an einer vollen Warteschlange zu verlieren.
#ifndef MACRO_OUTPUT_READY
#define MACRO_OUTPUT_READY() true
#endif
// Nach jedem nachgeholten Einzel-Tipp (flushDoubleTap). Links: TAP_PENDING 0 sofort hinter den Tipp einreihen,
// vor die HID-Ereignisse der Taste, die den Tipp ausgelöst hat (DactylSplitHid.h)
#ifndef DOUBLE_TAP_FLUSHED
#define DOUBLE_TAP_FLUSHED()
#endif
// Repeat (ACT_REPEAT, ACT_ALT_REPEAT) über beide Hälften. REPEAT_REMOTE_PRESS(r, c, alt) liefert true, wenn die andere Hälfte die
// Wiederholung ausführt (oder, links, der Master entscheidet); REPEAT_REMOTE_RELEASE(r, c) löst sie.
// REPEAT_RECORDED() läuft nach jeder aufgezeichneten Aktion dieser Hälfte (Master: "rechts war zuletzt";
// links: Notiz an den Master, dass links zuletzt eine Aktion aufgezeichnet hat).
#ifndef REPEAT_REMOTE_PRESS
#define REPEAT_REMOTE_PRESS(r, c, alt) false
#endif
#ifndef REPEAT_REMOTE_RELEASE
#define REPEAT_REMOTE_RELEASE(r, c)
#endif
#ifndef REPEAT_RECORDED
#define REPEAT_RECORDED()
#endif
// Vor einer Änderung der Paar-Tabelle: ein Paar lösen, das eine Wiederholung der anderen Hälfte hält
#ifndef REPEAT_RELEASE_HELD_PAIRS
#define REPEAT_RELEASE_HELD_PAIRS()
#endif
// Abstand zwischen zwei HID-Ereignissen eines Makros (z. B. Drücken und Loslassen eines TAP)
#define MACRO_STEP_GAP_MS 5

struct MacroRun {
  bool active;
  uint8_t index;
  uint8_t step;            // nächster Schritt in userMacros[index]
  uint16_t tapCode;        // != 0: TAP gedrückt, sein Loslassen steht aus (Tastencode 1..255 oder Consumer-Aktion)
  bool loopOn;             // ein REPEAT-Schritt läuft: loopAt = sein Index, loopLeft = noch ausstehende Wiederholungen
  uint8_t loopAt;
  uint8_t loopLeft;
  uint8_t numHeld;
  uint16_t held[MAX_MACRO_STEPS]; // mit DOWN gedrückte Codes, das Makro-Ende lässt sie los
  unsigned long stepTime;  // Zeitpunkt des letzten Schritts
  unsigned long waitMs;    // Wartezeit ab stepTime bis zum nächsten Schritt
  bool repeat;             // Wiederholen, solange die auslösende Taste (repeatR, repeatC) gehalten wird
  uint8_t repeatR;
  uint8_t repeatC;
};
MacroRun macroRun = {};
#define MACRO_NO_KEY 0xFF

// true, wenn der Schritt gültig ist: TAP/DOWN/UP mit Code 1..255 und ms 0 oder mit Code 0 und einer Consumer-Aktion
// (Media, Globe, Helligkeit, Mission Control, Launchpad) in ms; PAUSE mit Code 0 und ms 1..MACRO_MAX_PAUSE_MS;
// REPEAT mit code 1..31 (stepsBack) und ms 1..10 (count); seine Lage im Makro prüft isValidMacroRepeatSlice
bool isValidMacroStep(int type, int code, int ms) {
  if (type == MACRO_STEP_TAP || type == MACRO_STEP_DOWN || type == MACRO_STEP_UP) {
    if (code == 0) return ms >= ACT_MEDIA_FIRST && ms <= ACT_MEDIA_LAST && mediaKeyForAction((uint16_t)ms) != nullptr;
    return code >= 1 && code <= 0xFF && ms == 0;
  }
  if (type == MACRO_STEP_PAUSE) return code == 0 && ms >= 1 && ms <= MACRO_MAX_PAUSE_MS;
  if (type == MACRO_STEP_REPEAT) return code >= 1 && code <= MACRO_REPEAT_MAX_BACK && ms >= 1 && ms <= MACRO_REPEAT_MAX_COUNT;
  return false;
}

// true, wenn ein REPEAT-Schritt an Position pos (stepsBack Schritte zurück) einen gültigen Ausschnitt wiederholt:
// der Ausschnitt liegt im Makro und enthält keinen weiteren REPEAT (keine Schachtelung, kein Endlos-Lauf)
bool isValidMacroRepeatSlice(const MacroStep *steps, int pos, int stepsBack) {
  if (stepsBack < 1 || stepsBack > pos) return false;
  for (int i = pos - stepsBack; i < pos; i++) if (steps[i].type == MACRO_STEP_REPEAT) return false;
  return true;
}

// Liefert den Index zur Aktion oder -1, wenn der Index nicht belegt oder das Makro leer ist
int macroIndexForAction(uint16_t action) {
  if (!isMacroAction(action)) return -1;
  uint8_t idx = action - ACT_MACRO_BASE;
  if (idx >= numMacros || macroLengths[idx] == 0) return -1;
  return idx;
}

// Der Code, den ein Makro-Schritt drückt: Tastencode 1..255 oder die Consumer-Aktion
uint16_t macroStepCode(const MacroStep &st) { return st.code ? st.code : st.ms; }

void macroPressCode(uint16_t code) {
  if (code <= 0xFF) bleKeyboard.press((uint8_t)code);
  else if (const uint8_t *media = mediaKeyForAction(code)) bleKeyboard.press(media);
}

void macroReleaseCode(uint16_t code) {
  if (code <= 0xFF) bleKeyboard.release((uint8_t)code);
  else if (const uint8_t *media = mediaKeyForAction(code)) bleKeyboard.release(media);
}

// Beendet ein laufendes Makro. releaseKeys: offene Codes loslassen; false, wenn der Aufrufer danach
// ohnehin releaseAll() sendet.
void stopMacro(bool releaseKeys) {
  if (!macroRun.active) return;
  if (releaseKeys && !isConfigMode && bleKeyboard.isConnected()) {
    if (macroRun.tapCode) macroReleaseCode(macroRun.tapCode);
    while (macroRun.numHeld > 0) macroReleaseCode(macroRun.held[--macroRun.numHeld]);
  }
  macroRun = {};
}

void macroTick(unsigned long now);
bool macroRunStep(const MacroStep &st);

// Der Slot des dynamischen Makros (nur Master, DACTYL_DYNAMIC_MACRO) läuft mit dem Index DM_SLOT_INDEX durch dieselbe Engine
#define DM_SLOT_INDEX 0xFF
uint8_t macroLengthOf(uint8_t idx) {
#ifdef DACTYL_DYNAMIC_MACRO
  if (idx == DM_SLOT_INDEX) return bleKeyboard.dynMacro.length;
#endif
  return macroLengths[idx];
}
const MacroStep &macroStepOf(uint8_t idx, uint8_t step) {
#ifdef DACTYL_DYNAMIC_MACRO
  if (idx == DM_SLOT_INDEX) return bleKeyboard.dynMacro.steps[step];
#endif
  return userMacros[idx][step];
}

// Startet das Makro. Ein laufendes Makro läuft zu Ende: ein weiterer Start während des Laufs entfällt.
// Mit gesetzter Wiederholung (userMacroRepeat) und einer Taste (r, c) läuft es von vorn, solange die Taste gehalten wird.
bool startMacro(uint16_t action, unsigned long now, uint8_t r = MACRO_NO_KEY, uint8_t c = MACRO_NO_KEY) {
  if (macroRun.active || isConfigMode || !bleKeyboard.isConnected()) return false;
  int idx = macroIndexForAction(action);
  if (idx < 0) return false;
  macroRun = {};
  macroRun.active = true;
  macroRun.index = (uint8_t)idx;
  // Nur bei noch gehaltener Taste: ein Tipp (Mod-Tap, Doppel-Tipp, Auto Shift) startet erst nach dem Loslassen
  if (userMacroRepeat[idx] && r < NUM_ROWS && c < NUM_COLS && keyState[r][c]) {
    macroRun.repeat = true;
    macroRun.repeatR = r;
    macroRun.repeatC = c;
  }
  macroRun.stepTime = now;
  // Erster Schritt sofort, die weiteren aus processDeferredKeys()
  macroTick(now);
  return true;
}

bool saveMacrosToNVS();

// DM_SAVE: schreibt den aufgenommenen Slot ausdrücklich in das Makro 0 im NVS (nie automatisch). Ein dort konfiguriertes
// Makro geht verloren; die Zeile "DM_SAVE:{...}" meldet das nur über USB-Serial (nie über BLE, der Slot kann ein Passwort
// enthalten). Ohne Aufnahme (leerer Slot, laufende Aufnahme, laufendes Makro) geschieht nichts.
#ifdef DACTYL_DYNAMIC_MACRO
bool dynamicMacroSave() {
  DynamicMacro &dm = bleKeyboard.dynMacro;
  if (dm.recording || dm.length == 0 || macroRun.active) return false;
  const bool overwrote = numMacros > 0 && macroLengths[0] > 0;
  // Altstand sichern: schlägt das Speichern fehl, bleibt das RAM-Makro 0 wie es war (kein Stand, den das NVS nicht hat)
  const uint8_t oldNum = numMacros, oldLen = macroLengths[0];
  const bool oldRepeat = userMacroRepeat[0];
  // Ohne gespeicherte Liste gelten beim Start die einkompilierten Makros: ein Zurückschreiben wäre eine neue Überschreibung
  bool hadStored = false;
  if (preferences.begin("dactyl", true)) {
    hadStored = preferences.isKey("num_macros");
    preferences.end();
  }
  MacroStep oldSteps[MAX_MACRO_STEPS];
  for (int j = 0; j < oldLen; j++) oldSteps[j] = userMacros[0][j];
  macroLengths[0] = dm.length;
  for (int j = 0; j < dm.length; j++) userMacros[0][j] = dm.steps[j];
  userMacroRepeat[0] = false;  // ein gespeichertes Makro 0 läuft nie wiederholt; ein alter Wiederholen-Schalter entfällt
  if (numMacros < 1) numMacros = 1;
  const bool ok = saveMacrosToNVS();
  if (!ok) {
    numMacros = oldNum;
    macroLengths[0] = oldLen;
    for (int j = 0; j < oldLen; j++) userMacros[0][j] = oldSteps[j];
    userMacroRepeat[0] = oldRepeat;
    if (hadStored) saveMacrosToNVS();  // schreibt den Altstand zurück: saveMacrosToNVS entfernt num_macros zuerst
  }
  char line[80];
  snprintf(line, sizeof(line), "DM_SAVE:{\"slot\":0,\"steps\":%d,\"overwrote\":%d,\"ok\":%d}", dm.length, overwrote ? 1 : 0, ok ? 1 : 0);
  Serial.println(line);
  return ok;
}
#endif

// Dynamisches Makro (DM_REC, DM_PLAY): nur der Master hat den Slot. Auf der linken Hälfte tun beide Aktionen nichts.
// DM_REC schaltet die Aufnahme um; DM_PLAY beendet eine laufende Aufnahme (ohne abzuspielen, damit das Abspielen
// nicht in den Slot läuft) oder spielt den Slot ab. Während des Abspielens startet keine neue Aufnahme.
void dynamicMacroPress(uint16_t action, unsigned long now) {
#ifdef DACTYL_DYNAMIC_MACRO
  DynamicMacro &dm = bleKeyboard.dynMacro;
  if (isConfigMode || !bleKeyboard.isConnected()) return;
  if (action == ACT_DM_REC) {
    if (dm.recording) dm.stopRecording();
    else if (!macroRun.active) dm.startRecording();  // ein laufendes Makro würde sonst mit aufgenommen
  } else if (action == ACT_DM_SAVE) {
    dynamicMacroSave();
  } else if (action == ACT_DM_PLAY) {
    if (dm.recording) {
      dm.stopRecording();
    } else if (dm.length > 0 && !macroRun.active) {
      macroRun = {};
      macroRun.active = true;
      macroRun.index = DM_SLOT_INDEX;
      macroRun.stepTime = now;
      macroTick(now);
    }
  }
#else
  (void)action;
  (void)now;
#endif
}

// Slot und Aufnahme verwerfen (Config Mode, Neustart); ein laufendes Abspielen endet vorher mit stopMacro
// Stand beim nächsten Durchlauf erneut melden (GET_INFO): eine App, die sich während der Aufnahme verbindet, sieht sie
void dynamicMacroResend() {
#ifdef DACTYL_DYNAMIC_MACRO
  bleKeyboard.dynMacro.reported = -1;
#endif
}

void dynamicMacroReset() {
#ifdef DACTYL_DYNAMIC_MACRO
  bleKeyboard.dynMacro.clear();
#endif
}

// BLE-Host-Slot (ACT_HOST_1 .. ACT_HOST_3, nur Master): aktiver Slot 1..3 (NVS "ble_host", Standard 1).
// Der Wechsel gibt zuerst alle Tasten frei und meldet den Wunsch; dactyl_right.ino speichert den Slot und startet BLE
// mit der Adresse des Slots neu. Im Config Mode und ohne Mac passiert nichts (wie bei den anderen Host-Aktionen).
void resetMouseMove();
uint8_t bleHostSlot = BLE_HOST_DEFAULT;
volatile uint8_t bleHostSwitchRequested = 0;   // 0 = keiner, sonst der Zielslot

void bleHostSwitchPress(uint16_t action) {
#ifdef DACTYL_BLE_HOST
  // Auch ohne Mac-Verbindung: ein verlorener Host darf den Wechsel zu einem anderen nicht sperren
  if (isConfigMode || !isBleHostAction(action)) return;
  uint8_t slot = (uint8_t)(action - ACT_HOST_BASE + 1);
  Serial.printf("BLE-Host-Slot %u angefordert (aktiv: %u)\n", slot, bleHostSlot);
  stopMacro(false);
  dynamicMacroReset();
  resetMouseMove();
  oslClearAll();
  bleKeyboard.releaseAll();
  if (slot == bleHostSlot) return;                // gleicher Slot: nur freigeben, kein Neustart
  bleHostSwitchRequested = slot;
#else
  (void)action;   // die linke Hälfte hat keinen Host-Slot
#endif
}

bool saveBleHostToNVS(uint8_t slot) {
  if (!isValidBleHostSlot(slot)) return false;
  if (!preferences.begin("dactyl", false)) return false;
  bool ok = preferences.putUChar("ble_host", slot) > 0;
  preferences.end();
  if (ok) bleHostSlot = slot;
  else sendConfigNotification("ERR NVS BLE_HOST");
  Serial.printf("NVS: BLE-Host-Slot %s: %u\n", ok ? "gespeichert" : "FEHLER", slot);
  return ok;
}

// Liest den Slot beim Start; fehlender oder ungültiger Wert = Slot 1
void loadBleHostFromNVS() {
  bleHostSlot = BLE_HOST_DEFAULT;
  if (!preferences.begin("dactyl", false)) return;
  if (preferences.isKey("ble_host")) {
    uint8_t v = preferences.getUChar("ble_host", BLE_HOST_DEFAULT);
    if (isValidBleHostSlot(v)) bleHostSlot = v;
  }
  preferences.end();
}

// Im Hauptdurchlauf: neue Zeile "DM_REC:0|1" auf USB-Serial (nie über BLE), wenn sich der Aufnahmestand ändert
void dynamicMacroService() {
#ifdef DACTYL_DYNAMIC_MACRO
  // Ohne Mac oder im Config Mode erreicht keine Taste den HID-Pfad: die Aufnahme endet, statt veraltet zu bleiben
  if (bleKeyboard.dynMacro.recording && (isConfigMode || !bleKeyboard.isConnected())) bleKeyboard.dynMacro.stopRecording();
  char line[16];
  if (dynamicMacroTakeLine(bleKeyboard.dynMacro, line, sizeof(line))) Serial.println(line);
#endif
}

// Höchstens ein HID-Ereignis pro Aufruf; Wartezeiten blockieren loop() nicht
void macroTick(unsigned long now) {
  if (!macroRun.active) return;
  // Wie bei allen Tasten: ohne Host sendet die Hälfte nichts, auch kein Loslassen
  if (isConfigMode || !bleKeyboard.isConnected()) {
    macroRun = {};
    return;
  }
  // Taste losgelassen: das Makro endet sofort, mit DOWN gedrückte Codes und ein offener TAP werden losgelassen
  if (macroRun.repeat && !keyState[macroRun.repeatR][macroRun.repeatC]) {
    stopMacro(true);
    return;
  }
  if ((unsigned long)(now - macroRun.stepTime) < macroRun.waitMs) return;
  if (!MACRO_OUTPUT_READY()) return;
  // Ein laufendes Makro gilt als Aktivität: Standby (langsamer Scan) darf seine Schritte nicht verzögern
  lastActivityTime = now;
  macroRun.stepTime = now;
  macroRun.waitMs = MACRO_STEP_GAP_MS;
  bool pausing = false;
  if (macroRun.tapCode) {
    macroReleaseCode(macroRun.tapCode);
    macroRun.tapCode = 0;
  } else if (macroRun.step >= macroLengthOf(macroRun.index)) {
    // Ende: mit DOWN gedrückte Codes in umgekehrter Reihenfolge loslassen, einen pro Aufruf
    if (macroRun.numHeld > 0) macroReleaseCode(macroRun.held[--macroRun.numHeld]);
  } else {
    pausing = macroRunStep(macroStepOf(macroRun.index, macroRun.step++));
  }
  // Nichts mehr offen: sofort beenden, damit ein neuer Druck das Makro ohne Verzögerung startet.
  // Eine Pause als letzter Schritt läuft erst ab; das Ende folgt im ersten Aufruf danach.
  if (!pausing && macroRun.step >= macroLengthOf(macroRun.index) && !macroRun.tapCode && macroRun.numHeld == 0) {
    if (macroRun.repeat && keyState[macroRun.repeatR][macroRun.repeatC]) {
      macroRun.loopOn = false;
      macroRun.step = 0;                  // Taste noch gehalten: nächster Durchlauf nach der Schrittpause
      macroRun.waitMs = MACRO_STEP_GAP_MS;
    } else {
      macroRun = {};
    }
  }
}

// Führt einen Schritt aus (höchstens ein HID-Ereignis). true = PAUSE, das Makro wartet jetzt.
bool macroRunStep(const MacroStep &st) {
  if (!isValidMacroStep(st.type, st.code, st.ms)) {
    // Ungültiger Schritt (z. B. aus einem fremden Codegen): überspringen
    macroRun.waitMs = 0;
    return false;
  }
  if (st.type == MACRO_STEP_REPEAT) {
    // Der Schritt wurde schon weitergezählt: pos = sein eigener Index. Er sendet nichts; der Sprung zurück spielt den
    // Ausschnitt count weitere Male. Ein ungültiger Ausschnitt (aus NVS oder fremdem Codegen) wird übersprungen.
    const int pos = macroRun.step - 1;
    if (macroRun.index == DM_SLOT_INDEX || !isValidMacroRepeatSlice(userMacros[macroRun.index], pos, st.code)) {
      macroRun.waitMs = 0;
      return false;
    }
    if (!macroRun.loopOn || macroRun.loopAt != pos) {
      macroRun.loopOn = true;
      macroRun.loopAt = (uint8_t)pos;
      macroRun.loopLeft = (uint8_t)st.ms;
    }
    if (macroRun.loopLeft > 0) {
      macroRun.loopLeft--;
      macroRun.step = (uint8_t)(pos - st.code);
    } else {
      macroRun.loopOn = false;
    }
    return false;
  }
  uint16_t code = macroStepCode(st);
  if (st.type == MACRO_STEP_TAP) {
    macroPressCode(code);
    macroRun.tapCode = code;
  } else if (st.type == MACRO_STEP_DOWN) {
    bool already = false;
    for (uint8_t i = 0; i < macroRun.numHeld; i++) already = already || macroRun.held[i] == code;
    macroPressCode(code);
    if (!already && macroRun.numHeld < MAX_MACRO_STEPS) macroRun.held[macroRun.numHeld++] = code;
  } else if (st.type == MACRO_STEP_UP) {
    macroReleaseCode(code);
    for (uint8_t i = 0; i < macroRun.numHeld; i++) {
      if (macroRun.held[i] != code) continue;
      for (uint8_t j = i + 1; j < macroRun.numHeld; j++) macroRun.held[j - 1] = macroRun.held[j];
      macroRun.numHeld--;
      break;
    }
  } else {
    macroRun.waitMs = st.ms;
    return true;
  }
  return false;
}

// DEBUG_MACRO_STEP: ein "down"-Schritt hält die Taste, bis RELEASE kommt. Bricht die App ab (Absturz, Kabel gezogen), gibt
// die Firmware die Tasten nach DEBUG_MACRO_HOLD_MS ohne weiteren Befehl frei; jeder Schritt startet die Frist neu.
#define DEBUG_MACRO_HOLD_MS 30000UL
uint16_t debugMacroHeldCodes[MAX_MACRO_STEPS];
uint8_t debugMacroHeldCount = 0;
unsigned long debugMacroLastMs = 0;

// Nach Ablauf lässt die Firmware nur die Codes los, die DEBUG_MACRO_STEP hält (nie Tasten, die der Nutzer hält), und meldet es
void debugMacroTick(unsigned long now) {
  if (debugMacroHeldCount == 0 || (unsigned long)(now - debugMacroLastMs) < DEBUG_MACRO_HOLD_MS) return;
  if (!isConfigMode && bleKeyboard.isConnected()) {
    while (debugMacroHeldCount > 0) macroReleaseCode(debugMacroHeldCodes[--debugMacroHeldCount]);
  }
  debugMacroHeldCount = 0;
  sendConfigNotification("DEBUG_MACRO_TIMEOUT");
}
