#pragma once
/*
 * DactylNumWord.h — Num Word (ACT_NUM_WORD): Zustand (NumWordState) und Logik.
 *
 * Kein eigenständiger Header: er braucht toggleLayers, getActiveLayer(), numWordLayer und Serial aus DactylLogic.h
 * und wird dort an der Stelle der früheren Num-Word-Logik eingebunden. Details: FEATURES.md, Abschnitt "Num Word".
 */

// -----------------------------------------------------------------------------
// Num Word (ACT_NUM_WORD)
// -----------------------------------------------------------------------------
// Tippen rastet die Ebene numWordLayer (1..7; 0 = Num Word ohne Wirkung) als TG-Ebene ein. Sie bleibt, solange die gedrückten
// Tasten dieser Hälfte Ziffern, Zahlzeichen (. , - + * / =), Modifier, Ziffernblock- oder Ebenen-Tasten sind; jeder solche
// Druck startet die Frist von NUM_WORD_IDLE_MS neu. Die erste andere Taste oder die Frist beendet Num Word. Die Ebene
// gleicht der Layer-Abgleich wie jede TG-Ebene mit der anderen Hälfte ab.
struct NumWordState {
  bool active = false;
  uint8_t on = 0;            // die von Num Word eingerastete Ebene (gilt nur bei active)
  unsigned long lastMs = 0;  // letzter Druck, der Num Word offen hielt

  // Nur der Zustand; die eingerastete Ebene löst numWordStop(), das numWordReset() zuerst ruft
  void reset() { *this = NumWordState(); }
  bool operator==(const NumWordState &o) const { return active == o.active && on == o.on && lastMs == o.lastMs; }
};
NumWordState numWord;

// true für Aktionen, die Num Word offen lassen
bool isNumWordKeepAction(uint16_t a) {
  if (a == 0) return true;   // transparent und leer
  if (a <= 0xFF) {
    if (a >= '0' && a <= '9') return true;
    if (a == '.' || a == ',' || a == '-' || a == '+' || a == '*' || a == '/' || a == '=') return true;
    if (a >= KEY_LEFT_CTRL && a <= KEY_RIGHT_GUI) return true;
    return a >= KEY_NUM_SLASH && a <= KEY_NUM_PERIOD;
  }
  if (a >= ACT_MO_BASE && a <= ACT_LAYER_DOWN) return true;   // MO_n, TG_n, LAYER_UP, LAYER_DOWN (auch die Lücke 0x108..0x10F)
  return actionNumWordKeeps(a);   // Ebenen-Tasten, Num Word und die Tasten ohne Eingabe: Flag numWordKeeps in actions.json
}

void numWordStop() {
  if (!numWord.active) return;
  uint8_t before = getActiveLayer();
  numWord.active = false;
  if (numWord.on > 0 && numWord.on < NUM_LAYERS) toggleLayers[numWord.on] = false;
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: NUM_WORD aus -> Layer %d\n", after);
}

// Druck von ACT_NUM_WORD: ein ruhender Zustand schaltet ein, ein aktiver aus
void numWordPress(unsigned long now) {
  if (numWord.active) {
    numWordStop();
    return;
  }
  if (numWordLayer == 0 || numWordLayer >= NUM_LAYERS) return;
  uint8_t before = getActiveLayer();
  numWord.on = numWordLayer;
  toggleLayers[numWord.on] = true;
  numWord.active = true;
  numWord.lastMs = now;
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: NUM_WORD an -> Layer %d\n", after);
}

// Ein Tastendruck dieser Hälfte (a, b, c = aufgelöste Tipp-, Halte- und Doppel-Tipp-Aktion). Der Aufrufer hat die Ebene der
// Taste schon aufgelöst; die Taste selbst läuft noch auf der Num-Word-Ebene.
// Liefert true, wenn dieser Druck Num Word beendet hat: der Aufrufer löst die Taste dann auf der neuen Ebene neu auf
bool numWordNoteKeyPress(uint16_t a, uint16_t b, uint16_t c, unsigned long now) {
  if (!numWord.active) return false;
  // Eine von Hand gelöste Ebene (TG, Layer Lock, layerTimeoutMs) beendet Num Word ohne weitere Wirkung
  if (!toggleLayers[numWord.on]) { numWord.reset(); return false; }
  if (a == ACT_NUM_WORD || b == ACT_NUM_WORD || c == ACT_NUM_WORD) return false;   // numWordPress entscheidet
  if (isNumWordKeepAction(a) && isNumWordKeepAction(b) && isNumWordKeepAction(c)) {
    numWord.lastMs = now;
    return false;
  }
  numWordStop();
  return true;
}

// Aufruf in loop(): ohne Tastendruck für NUM_WORD_IDLE_MS endet Num Word
void numWordExpire(unsigned long now) {
  if (!numWord.active) return;
  if (!toggleLayers[numWord.on]) { numWord.reset(); return; }
  if ((unsigned long)(now - numWord.lastMs) >= NUM_WORD_IDLE_MS) numWordStop();
}

// Zentraler Rücksetzpfad (oslClearAll: RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode; Standby beider Hälften):
// löst zuerst die eingerastete Ebene und setzt dann den ganzen Zustand zurück
void numWordReset() {
  numWordStop();
  numWord.reset();
}
