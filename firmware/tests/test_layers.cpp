#include "test_logic_common.h"


// -----------------------------------------------------------------------------
// Test 1: Layer Resolution & Navigation
// -----------------------------------------------------------------------------
TEST(test_layer_resolution_and_navigation) {
  resetState();

  // 1. Base layer is 0 by default
  assert(getActiveLayer() == 0);

  // 2. Momentary layer activation
  momentaryLayers[1] = true;
  assert(getActiveLayer() == 1);
  momentaryLayers[2] = true;
  assert(getActiveLayer() == 2); // highest active momentary wins
  momentaryLayers[2] = false;
  assert(getActiveLayer() == 1);
  momentaryLayers[1] = false;
  assert(getActiveLayer() == 0);

  // 3. Toggle layers
  toggleLayers[3] = true;
  assert(getActiveLayer() == 3);
  momentaryLayers[2] = true;
  assert(getActiveLayer() == 3); // Höchste aktive Ebene gewinnt (Toggle 3 > Momentary 2)
  momentaryLayers[5] = true;
  assert(getActiveLayer() == 5); // Höhere Momentary-Ebene überdeckt Toggle 3
  momentaryLayers[5] = false;
  momentaryLayers[2] = false;
  assert(getActiveLayer() == 3);

  // MO_0 erzwingt temporär Layer 0, auch wenn Ebenen getoggelt sind
  momentaryLayers[0] = true;
  assert(getActiveLayer() == 0);
  momentaryLayers[0] = false;
  assert(getActiveLayer() == 3);

  // 4. TG_0 resets all toggles
  for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
  assert(getActiveLayer() == 0);

  // 5. LAYER_DOWN wrap 0 -> 7 (Produktions-Dispatch)
  dispatchPress(0, 0, ACT_LAYER_DOWN, getActiveLayer());
  assert(getActiveLayer() == 7);

  // 6. LAYER_UP wrap 7 -> 0
  dispatchPress(0, 0, ACT_LAYER_UP, getActiveLayer());
  assert(getActiveLayer() == 0);
}

// -----------------------------------------------------------------------------
// Test 3b: Layer-Abgleich beider Hälften (MO und TG der anderen Hälfte)
// -----------------------------------------------------------------------------
TEST(test_remote_momentary_layer_activates_layer_here) {
  resetState();
  KEYMAP[0][2][1] = 'j';
  KEYMAP[1][2][1] = KEY_LEFT_ARROW;
  // MO_1 der anderen Hälfte: eine Taste dieser Hälfte sendet die Belegung von Ebene 1
  assert(applyRemoteLayerState(0x02, false, 0));
  assert(getActiveLayer() == 1);
  assert(countOutput("LAYER: SPLIT -> Layer 1\n") == 1);
  bleKeyboard.pressHistory.clear();
  keyState[2][1] = true;
  onMatrixKeyChange(2, 1, true);
  assert(!bleKeyboard.pressHistory.empty() && bleKeyboard.pressHistory.back() == KEY_LEFT_ARROW);
  keyState[2][1] = false;
  onMatrixKeyChange(2, 1, false);
  // Loslassen der anderen Hälfte: zurück auf Ebene 0
  assert(applyRemoteLayerState(0, false, 0));
  assert(getActiveLayer() == 0);
  // Gleicher Zustand meldet keinen Wechsel
  Serial.clear();
  assert(!applyRemoteLayerState(0, false, 0));
  assert(!hasOutputPrefix("LAYER:"));
  // Entferntes MO_0 erzwingt Ebene 0 wie ein eigenes
  toggleLayers[3] = true;
  applyRemoteLayerState(0x01, false, 0);
  assert(getActiveLayer() == 0);
  applyRemoteLayerState(0, false, 0);
  assert(getActiveLayer() == 3);
}

TEST(test_remote_toggle_state_replaces_local_toggles) {
  resetState();
  toggleLayers[2] = true;
  // SET der anderen Hälfte: Ebene 3 eingerastet, Ebene 2 nicht mehr; Bit 0 (Ebene 0) rastet nie ein
  assert(applyRemoteLayerState(0, true, (1 << 3) | 1));
  assert(!toggleLayers[0] && !toggleLayers[2] && toggleLayers[3]);
  assert(getActiveLayer() == 3);
  assert(toggleLayerMask() == (1 << 3));
  // Ohne SET bleiben die Toggles unverändert
  applyRemoteLayerState(0, false, 0);
  assert(toggleLayers[3]);
}

TEST(test_local_layer_masks_follow_mo_and_tg_keys) {
  resetState();
  KEYMAP[0][5][0] = ACT_MO_2;
  KEYMAP[0][5][1] = ACT_TG_1;
  keyState[5][0] = true;
  onMatrixKeyChange(5, 0, true);
  assert(localMomentaryLayerMask() == (1 << 2));
  keyState[5][1] = true;
  onMatrixKeyChange(5, 1, true);
  keyState[5][1] = false;
  onMatrixKeyChange(5, 1, false);
  // TG_1 auf Ebene 0 gedrückt, aber Ebene 2 ist aktiv: Taste ist dort transparent (Ebene 0)
  assert(toggleLayerMask() == (1 << 1));
  keyState[5][0] = false;
  onMatrixKeyChange(5, 0, false);
  assert(localMomentaryLayerMask() == 0);
  // Entfernte MO-Ebenen zählen nicht als eigene (kein Echo an die andere Hälfte)
  applyRemoteLayerState(0x08, false, 0);
  assert(localMomentaryLayerMask() == 0);
}

TEST(test_layer_lock_locks_held_mo_layer_and_second_press_releases) {
  resetState();
  KEYMAP[0][5][0] = ACT_MO_3;
  KEYMAP[3][5][1] = ACT_LAYER_LOCK;
  pressKey(5, 0, true);
  assert(getActiveLayer() == 3);
  pressKey(5, 1, true);
  pressKey(5, 1, false);
  pressKey(5, 0, false);
  // MO_3 ist gelöst, die Ebene bleibt eingerastet und geht in den Abgleich
  assert(getActiveLayer() == 3 && toggleLayers[3] && toggleLayerMask() == (1 << 3));
  // Zweiter Druck ohne gehaltene MO-Ebene gibt die Ebene frei
  pressKey(5, 1, true);
  pressKey(5, 1, false);
  assert(getActiveLayer() == 0 && toggleLayerMask() == 0);
}

TEST(test_layer_lock_without_mo_clears_locked_layers_and_locks_highest_mo) {
  resetState();
  toggleLayers[2] = true;
  momentaryLayers[1] = true;
  momentaryLayers[4] = true;
  dispatchPress(0, 0, ACT_LAYER_LOCK, getActiveLayer());
  // Höchste gehaltene MO-Ebene (4) rastet ein, Ebene 2 bleibt
  assert(toggleLayers[4] && toggleLayers[2] && !toggleLayers[1]);
  momentaryLayers[1] = momentaryLayers[4] = false;
  dispatchPress(0, 0, ACT_LAYER_LOCK, getActiveLayer());
  assert(toggleLayerMask() == 0 && getActiveLayer() == 0);
}

TEST(test_layer_lock_uses_mo_layer_of_other_half) {
  resetState();
  applyRemoteLayerState(1 << 2, false, 0);
  dispatchPress(0, 0, ACT_LAYER_LOCK, getActiveLayer());
  applyRemoteLayerState(0, false, 0);
  assert(toggleLayerMask() == (1 << 2) && getActiveLayer() == 2);
}

TEST(test_layer_lock_is_not_repeatable) {
  assert(!isRepeatableAction(ACT_LAYER_LOCK));
}

TEST(test_layer_up_steps_from_shared_layer_with_remote_mo) {
  resetState();
  KEYMAP[2][5][0] = ACT_LAYER_UP;
  // Die andere Hälfte hält MO_2: LAYER_UP dieser Hälfte schaltet von der gemeinsamen Ebene 2 auf 3
  applyRemoteLayerState(1 << 2, false, 0);
  assert(getActiveLayer() == 2);
  keyState[5][0] = true;
  onMatrixKeyChange(5, 0, true);
  keyState[5][0] = false;
  onMatrixKeyChange(5, 0, false);
  assert(toggleLayerMask() == (1 << 3) && getActiveLayer() == 3);
  // Loslassen der anderen Hälfte: die eingerastete Ebene 3 bleibt
  applyRemoteLayerState(0, false, 0);
  assert(getActiveLayer() == 3);
}

// Tri-Layer: sind die Ebenen a und b aktiv, gilt die Ebene target
TEST(test_tri_layer_local_and_remote) {
  resetState();
  handleConfigCommand("SET_TRI_LAYER 1 2 3", false);
  assert(mockChar.value == "OK SET_TRI_LAYER 1");
  assert(numTriLayers == 1);
  // MO_1 rechts und MO_2 von der linken Hälfte -> Ebene 3
  momentaryLayers[1] = true;
  assert(getActiveLayer() == 1);
  assert(applyRemoteLayerState(0x04, false, 0));
  assert(getActiveLayer() == 3);
  // Beide lokal
  applyRemoteLayerState(0, false, 0);
  momentaryLayers[2] = true;
  assert(getActiveLayer() == 3);
  // Eine Ebene losgelassen -> Regel inaktiv
  momentaryLayers[1] = false;
  assert(getActiveLayer() == 2);
  momentaryLayers[2] = false;
  // Mit eingerasteter Ebene und MO der anderen Hälfte
  toggleLayers[1] = true;
  applyRemoteLayerState(0x04, false, 0);
  assert(getActiveLayer() == 3);
  toggleLayers[1] = false;
  applyRemoteLayerState(0, false, 0);
  // MO_0 zwingt weiterhin Ebene 0
  momentaryLayers[1] = momentaryLayers[2] = momentaryLayers[0] = true;
  assert(getActiveLayer() == 0);
  momentaryLayers[0] = momentaryLayers[1] = momentaryLayers[2] = false;
  // Ohne Regel bleibt es bei der höchsten Ebene
  handleConfigCommand("SET_TRI_LAYER -", false);
  assert(mockChar.value == "OK SET_TRI_LAYER 0");
  momentaryLayers[1] = momentaryLayers[2] = true;
  assert(getActiveLayer() == 2);
  momentaryLayers[1] = momentaryLayers[2] = false;
}

TEST(test_tri_layer_two_rules_and_no_cascade) {
  resetState();
  handleConfigCommand("SET_TRI_LAYER 1 2 3 4 5 6", false);
  assert(mockChar.value == "OK SET_TRI_LAYER 2");
  momentaryLayers[4] = momentaryLayers[5] = true;
  assert(getActiveLayer() == 6);
  momentaryLayers[4] = momentaryLayers[5] = false;
  // Keine Kaskade: Ziel 3 von Regel 1 löst Regel 2 (3 + 5) nicht aus
  handleConfigCommand("SET_TRI_LAYER 1 2 3 3 5 6", false);
  momentaryLayers[1] = momentaryLayers[2] = momentaryLayers[5] = true;
  assert(getActiveLayer() == 5);
  momentaryLayers[1] = momentaryLayers[2] = momentaryLayers[5] = false;
}

TEST(test_tri_layer_command_validation_and_nvs) {
  resetState();
  const char* bad[] = {"SET_TRI_LAYER 1 2", "SET_TRI_LAYER 1 1 3", "SET_TRI_LAYER 1 2 1",
                       "SET_TRI_LAYER 0 2 3", "SET_TRI_LAYER 1 2 8", "SET_TRI_LAYER 1 2 3 4 5 6 7 1 2",
                       "SET_TRI_LAYER a b c", "SET_TRI_LAYER 1 2 3 4"};
  for (const char* c : bad) {
    handleConfigCommand(c, false);
    assert(mockChar.value.rfind("ERR ARGS", 0) == 0);
    assert(numTriLayers == 0);
  }
  handleConfigCommand("SET_TRI_LAYER 1 2 3", false);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"tri_layer\":[[1,2,3]]") != std::string::npos);
  // Neustart: NVS-Werte werden geladen
  numTriLayers = 0;
  memset(triLayerRules, 0, sizeof(triLayerRules));
  loadKeymapFromNVS();
  assert(numTriLayers == 1 && triLayerRules[0] == 1 && triLayerRules[1] == 2 && triLayerRules[2] == 3);
  // Ungültige gespeicherte Regel wird ignoriert
  numTriLayers = 0;
  Preferences::uintStore["tri_n"] = 1;
  uint8_t badRule[3] = {2, 2, 3};
  preferences.putBytes("tri_data", badRule, 3);
  loadKeymapFromNVS();
  assert(numTriLayers == 0);
  // Gespeicherte leere Liste überschreibt die einkompilierte
  numTriLayers = 1;
  Preferences::uintStore["tri_n"] = 0;
  loadKeymapFromNVS();
  assert(numTriLayers == 0);
  // Schreibfehler: RAM bleibt unverändert
  Preferences::failBytesKey = "tri_data";
  handleConfigCommand("SET_TRI_LAYER 2 3 4", false);
  Preferences::failBytesKey = "";
  assert(mockChar.value == "ERR NVS SET_TRI_LAYER");
  assert(numTriLayers == 0);
  // Schlägt nur das Schreiben von tri_n fehl, bleibt der alte NVS-Stand gültig (kein stiller Rückfall)
  handleConfigCommand("SET_TRI_LAYER 1 2 3", false);
  assert(numTriLayers == 1);
  Preferences::failUCharKey = "tri_n";
  handleConfigCommand("SET_TRI_LAYER 4 5 6 1 2 3", false);
  Preferences::failUCharKey = "";
  assert(mockChar.value == "ERR NVS SET_TRI_LAYER");
  assert(numTriLayers == 1 && triLayerRules[0] == 1);
  numTriLayers = 0;
  memset(triLayerRules, 0, sizeof(triLayerRules));
  loadKeymapFromNVS();
  assert(numTriLayers == 1 && triLayerRules[0] == 1 && triLayerRules[1] == 2 && triLayerRules[2] == 3);
}

TEST(test_osl_tap_arms_layer_for_one_key_press_then_releases) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  tapOsl(5, 0);
  // Die Ebene ist vorgemerkt, die Taste selbst ist gelöst
  assert(oslArmed == (1 << 2) && oslHeld == 0 && !momentaryLayers[2] && getActiveLayer() == 2);
  // Der nächste Druck löst die Aktion der Ebene 2 aus und verbraucht die Vormerkung
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'x');
  assert(oslArmed == 0 && getActiveLayer() == 0);
  pressKey(2, 1, false);
  // Der übernächste Druck läuft wieder auf Ebene 0
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'a');
  pressKey(2, 1, false);
}

TEST(test_osl_slow_second_tap_still_disarms_and_does_not_lock) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  tapOslAt(5, 0, 1000);
  assert(oslArmed == (1 << 1));
  tapOslAt(5, 0, 1500);   // außerhalb des Tapping-Terms: nimmt zurück wie bisher
  assert(oslArmed == 0 && !toggleLayers[1] && layerLockedMask == 0 && getActiveLayer() == 0);
}

TEST(test_osl_key_press_between_two_taps_consumes_layer_and_does_not_lock) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[1][2][1] = 'x';
  tapOslAt(5, 0, 1000);
  setMillis(1050);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'x');
  pressKey(2, 1, false);
  assert(oslArmed == 0);
  tapOslAt(5, 0, 1100);   // der Druck dazwischen hat die Ebene verbraucht: dieser Tipp merkt neu vor
  assert(oslArmed == (1 << 1) && !toggleLayers[1] && layerLockedMask == 0);
}

TEST(test_osl_lock_reaches_the_other_half_through_the_toggle_state) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1100);
  assert(toggleLayerMask() == (1 << 1));   // dieses Feld trägt SPLIT_OP_LAYER_STATE zur anderen Hälfte
  tapOslAt(5, 0, 2000);
  assert(toggleLayerMask() == 0);
}

TEST(test_osl_lock_is_released_by_timeouts_and_clear_state) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 1;
  layerLockTimeoutMinutes = 1;
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1100);
  assert(getActiveLayer() == 1);
  layerLockTimeoutExpire(2000);            // stempelt
  layerLockTimeoutExpire(2000 + 60000);
  assert(getActiveLayer() == 0 && layerLockedMask == 0 && toggleLayerMask() == 0);
  layerLockTimeoutMinutes = 0;
  tapOslAt(5, 0, 100000);
  tapOslAt(5, 0, 100100);
  assert(getActiveLayer() == 1);
  clearStatePress();
  assert(getActiveLayer() == 0 && layerLockedMask == 0 && toggleLayerMask() == 0);
}

TEST(test_osl_0_never_locks) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE;
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1100);
  assert(oslArmed == 0 && layerLockedMask == 0 && !toggleLayers[0]);
}

TEST(test_osl_locked_layer_is_cleared_by_layer_lock_press) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  tapOslAt(5, 0, 1000);
  tapOslAt(5, 0, 1100);
  assert(getActiveLayer() == 2);
  applyLayerLock();   // ohne gehaltene MO-Ebene löst Layer lock alle eingerasteten Ebenen
  assert(getActiveLayer() == 0 && layerLockedMask == 0);
}

TEST(test_osl_expires_after_timeout_without_key) {
  resetState();
  oneShotTimeoutMs = 1500;
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  tapOsl(5, 0);
  oslExpireLocal(1100); // stempelt die Vormerkung
  assert(oslArmed == (1 << 2));
  oslExpireLocal(2599);
  assert(oslArmed == (1 << 2)); // 1500 ms noch nicht erreicht
  oslExpireLocal(2600);
  assert(oslArmed == 0 && getActiveLayer() == 0);
  setMillis(2800);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'a');
  pressKey(2, 1, false);
}

TEST(test_osl_never_expires_when_timeout_is_zero) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  tapOsl(5, 0);
  oslExpireLocal(1100);
  oslExpireLocal(900000);
  assert(oslArmed == (1 << 2) && getActiveLayer() == 2);
}

TEST(test_osl_timeout_survives_millis_wrap) {
  resetState();
  oneShotTimeoutMs = 1500;
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  tapOsl(5, 0);
  oslExpireLocal(0xFFFFFF00UL);  // stempelt kurz vor dem Überlauf
  oslExpireLocal(0xFFFFFF00UL + 1000UL);
  assert(oslArmed == (1 << 2));
  oslExpireLocal((unsigned long)(0xFFFFFF00UL + 1600UL));  // nach dem Überlauf
  assert(oslArmed == 0);
}

TEST(test_osl_consumed_before_timeout_stays_consumed) {
  resetState();
  oneShotTimeoutMs = 1500;
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  tapOsl(5, 0);
  oslExpireLocal(1100);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'x' && oslArmed == 0);
  pressKey(2, 1, false);
  oslExpireLocal(5000);
  assert(oslArmed == 0 && getActiveLayer() == 0);
}

TEST(test_osl_layer_holds_for_the_whole_key_press_even_after_consumption) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 3;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[3][2][1] = 'y';
  tapOsl(5, 0);
  pressKey(2, 1, true);
  // Loslassen nach dem Verbrauch löst genau die Aktion, die gedrückt wurde (Ebene 3), nicht die der Ebene 0
  pressKey(2, 1, false);
  assert(pressedAction[2][1] == 0 && getActiveLayer() == 0);
}

TEST(test_osl_second_tap_disarms_the_layer) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  tapOslAt(5, 0, 1000);
  assert(oslArmed == (1 << 2));
  tapOslAt(5, 0, 1500);   // nach dem Tapping-Term: ein schneller zweiter Tipp rastet ein (OSL_DOUBLE_TAP_LOCK)
  assert(oslArmed == 0 && getActiveLayer() == 0);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'a');
  pressKey(2, 1, false);
}

TEST(test_osl_armed_layer_is_used_by_a_key_of_the_other_half) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  // Die andere Hälfte merkt Ebene 2 vor: diese Hälfte spiegelt sie und löst die Aktion der Ebene aus
  applyRemoteOslState(1 << 2, millis());
  assert(getActiveLayer() == 2);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'x');
  // Die Vormerkung der anderen Hälfte ist verbraucht und wird gemeldet (Bits 8..15 im Paket)
  assert(remoteOslArmed == 0 && oslUsedToSend == (1 << 2) && getActiveLayer() == 0);
  pressKey(2, 1, false);
  // Ein spätes Auffrischen der anderen Hälfte setzt die verbrauchte Ebene nicht wieder
  applyRemoteOslState(1 << 2, millis() + 10);
  assert(remoteOslArmed == 0 && getActiveLayer() == 0);
  // Nach der Bestätigung (Bit weg im Stand der anderen Hälfte) ist die Sperre aufgehoben
  applyRemoteOslState(0, millis() + 20);
  assert(oslUsedToSend == 0);
  applyRemoteOslState(1 << 2, millis() + 30);
  assert(getActiveLayer() == 2);
}

TEST(test_osl_local_armed_layer_is_consumed_by_the_other_half_report) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  tapOsl(5, 0);
  assert(oslArmed == (1 << 2));
  // Die andere Hälfte meldet, dass ihr Tastendruck die Ebene verbraucht hat: die Vormerkung ist weg
  applyRemoteOslUsed(1 << 2);
  assert(oslArmed == 0 && getActiveLayer() == 0);
}

TEST(test_osl_osl_key_press_does_not_consume_and_other_osl_stacks) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][5][1] = ACT_OSL_BASE + 3;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[3][2][1] = 'z';
  tapOsl(5, 0);
  tapOsl(5, 1);
  // Beide Ebenen sind vorgemerkt, die höhere gewinnt
  assert(oslArmed == ((1 << 2) | (1 << 3)) && getActiveLayer() == 3);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'z' && oslArmed == 0);
  pressKey(2, 1, false);
}

TEST(test_osl_osl_0_forces_the_base_layer) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 0;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[2][2][1] = 'x';
  toggleLayers[2] = true;
  assert(getActiveLayer() == 2);
  tapOsl(5, 0);
  assert(getActiveLayer() == 0);
  pressKey(2, 1, true);
  assert(pressedAction[2][1] == 'a');
  pressKey(2, 1, false);
  assert(getActiveLayer() == 2);   // die Einrastung bleibt
}

TEST(test_osl_clear_after_link_timeout_and_release_all) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  // Vormerkung der anderen Hälfte verfällt ohne Paket
  applyRemoteOslState(1 << 2, 1000);
  assert(getActiveLayer() == 2);
  oslExpireRemote(1000 + OSL_REMOTE_TIMEOUT_MS - 1);
  assert(getActiveLayer() == 2);
  oslExpireRemote(1000 + OSL_REMOTE_TIMEOUT_MS);
  assert(remoteOslArmed == 0 && getActiveLayer() == 0);
  // Eigene Vormerkung und die gespiegelte fallen bei Link-Verlust, RELEASE_ALL und Host-Verlust (oslClearAll)
  tapOsl(5, 0);
  applyRemoteOslState(1 << 4, millis());
  assert(oslArmed == (1 << 2) && remoteOslArmed == (1 << 4));
  oslClearAll();
  assert(oslArmed == 0 && remoteOslArmed == 0 && getActiveLayer() == 0);
  // Die verlorene Vormerkung der anderen Hälfte wird als verbraucht gemeldet, damit sie dort auch fällt
  assert(oslUsedToSend == (1 << 4));
  // Ihr Auffrischen vor der Bestätigung setzt sie nicht wieder
  applyRemoteOslState(1 << 4, millis() + 5);
  assert(getActiveLayer() == 0);
}

TEST(test_osl_release_keeps_a_held_mo_on_the_same_layer) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  KEYMAP[0][5][1] = ACT_MO_2;
  setMillis(1000);
  pressKey(5, 1, true);
  pressKey(5, 0, true);
  setMillis(1400);
  pressKey(5, 0, false);
  // Die OSL-Taste war lange gehalten (kein Vormerken); MO_2 hält die Ebene weiter
  assert(oslArmed == 0 && momentaryLayers[2] && getActiveLayer() == 2);
  pressKey(5, 1, false);
  assert(getActiveLayer() == 0);
}

TEST(test_osl_held_key_counts_as_layer_lock_mo_layer) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 3;
  setMillis(1000);
  pressKey(5, 0, true);
  dispatchPress(0, 0, ACT_LAYER_LOCK, getActiveLayer());
  assert(toggleLayers[3]);
  pressKey(5, 0, false);
}

TEST(test_osl_chord_with_a_key_of_the_other_half_arms_nothing) {
  resetState();
  KEYMAP[0][5][0] = ACT_OSL_BASE + 2;
  setMillis(1000);
  pressKey(5, 0, true);
  // Die andere Hälfte tippt innerhalb des Tapping-Terms und meldet die Ebene als benutzt
  applyRemoteOslUsed(1 << 2);
  setMillis(1060);
  pressKey(5, 0, false);
  assert(oslArmed == 0 && getActiveLayer() == 0);
}

TEST(test_osl_key_press_reports_layers_held_by_the_other_half_as_used) {
  resetState();
  KEYMAP[0][2][1] = 'a';
  applyRemoteLayerState(1 << 3, false, 0);   // die andere Hälfte hält Ebene 3 (MO oder OSL)
  pressKey(2, 1, true);
  assert(oslUsedToSend == (1 << 3));
  pressKey(2, 1, false);
}

TEST(test_osl_action_range_is_distinct_from_other_ranges) {
  assert(ACT_OSL_BASE == 0x180 && NUM_OSL_ACTIONS == 8);
  assert(isOslAction(0x180) && isOslAction(0x187) && !isOslAction(0x188) && !isOslAction(0x17F));
  assert(ACT_OSL_BASE > ACT_MACRO_BASE + MAX_MACROS - 1);
}

TEST(test_layer_timeout_clears_toggled_layer_after_idle_time) {
  resetState();
  layerTimeoutMs = 2000;
  toggleLayers[2] = true;
  layerTimeoutExpire(1000);                       // stempelt
  layerTimeoutExpire(2999);
  assert(getActiveLayer() == 2);
  layerTimeoutExpire(3000);
  assert(getActiveLayer() == 0 && toggleLayerMask() == 0);
}

TEST(test_layer_timeout_restarts_on_key_press_of_either_half) {
  resetState();
  layerTimeoutMs = 2000;
  toggleLayers[2] = true;
  layerTimeoutExpire(1000);
  notePriorKeyPress(2500);                        // Druck einer Hälfte
  layerTimeoutExpire(2500);                       // stempelt neu
  layerTimeoutExpire(4499);
  assert(getActiveLayer() == 2);
  layerTimeoutExpire(4500);
  assert(getActiveLayer() == 0);
}

TEST(test_layer_timeout_off_and_lock_and_mo_unaffected) {
  resetState();
  toggleLayers[2] = true;                         // layerTimeoutMs == 0: aus
  layerTimeoutExpire(0);
  layerTimeoutExpire(900000);
  assert(getActiveLayer() == 2);
  resetState();
  layerTimeoutMs = 1000;
  KEYMAP[0][5][0] = ACT_MO_3;
  KEYMAP[3][5][1] = ACT_LAYER_LOCK;
  pressKey(5, 0, true);
  pressKey(5, 1, true);
  pressKey(5, 1, false);
  pressKey(5, 0, false);
  assert(toggleLayers[3] && layerLockedMask == (1 << 3));
  layerTimeoutExpire(10000);
  layerTimeoutExpire(50000);
  assert(getActiveLayer() == 3);                  // Layer lock bleibt
  resetState();
  layerTimeoutMs = 1000;
  momentaryLayers[2] = true;                      // MO_n bleibt
  layerTimeoutExpire(0);
  layerTimeoutExpire(50000);
  assert(getActiveLayer() == 2);
}

TEST(test_layer_timeout_waits_while_a_key_is_held) {
  resetState();
  layerTimeoutMs = 1000;
  toggleLayers[2] = true;
  layerTimeoutExpire(0);
  keyState[0][0] = true;                          // gehaltene Taste
  layerTimeoutExpire(5000);
  layerTimeoutExpire(50000);
  assert(getActiveLayer() == 2);
  keyState[0][0] = false;
  layerTimeoutExpire(50100);                      // Frist zählt vom letzten Tick mit gehaltener Taste (50000)
  layerTimeoutExpire(50999);
  assert(getActiveLayer() == 2);
  layerTimeoutExpire(51000);
  assert(getActiveLayer() == 0);
}

TEST(test_layer_timeout_enabling_counts_from_the_change) {
  resetState();
  toggleLayers[2] = true;
  layerTimeoutExpire(1000);                       // Einstellung aus: stempelt nur
  layerTimeoutExpire(900000);
  handleConfigCommand("SET_LAYER_TIMEOUT 2000", false);
  layerTimeoutExpire(900100);                     // stempelt neu
  layerTimeoutExpire(901000);
  assert(getActiveLayer() == 2);                  // lange Ruhe vor dem Einschalten löst nichts sofort
  layerTimeoutExpire(902100);
  assert(getActiveLayer() == 0);
}

TEST(test_layer_timeout_command_nvs_and_device_info) {
  resetState();
  handleConfigCommand("SET_LAYER_TIMEOUT 5000", false);
  assert(mockChar.value == "OK SET_LAYER_TIMEOUT 5000" && layerTimeoutMs == 5000);
  handleConfigCommand("GET_INFO", false);
  assert(mockChar.value.find("\"lt\":5000") != std::string::npos);
  layerTimeoutMs = 0;
  loadKeymapFromNVS();
  assert(layerTimeoutMs == 5000);
  handleConfigCommand("SET_LAYER_TIMEOUT 0", false);
  assert(mockChar.value == "OK SET_LAYER_TIMEOUT 0" && layerTimeoutMs == 0);
  handleConfigCommand("SET_LAYER_TIMEOUT 60000", false);
  assert(layerTimeoutMs == 60000);
  const char *bad[] = { "SET_LAYER_TIMEOUT 1", "SET_LAYER_TIMEOUT 999", "SET_LAYER_TIMEOUT 60001", "SET_LAYER_TIMEOUT x", "SET_LAYER_TIMEOUT -5", "SET_LAYER_TIMEOUT 123456" };
  for (const char *c : bad) {
    handleConfigCommand(c, false);
    assert(mockChar.value.rfind("ERR ARGS", 0) == 0 && layerTimeoutMs == 60000);
  }
  layerTimeoutMs = 7000;
  Preferences::uintStore["layer_to"] = 500;       // ungültig im NVS
  loadKeymapFromNVS();
  assert(layerTimeoutMs == 7000);
}

TEST(test_layer_lock_timeout_releases_locked_layer_after_idle_minutes) {
  resetState();
  layerLockTimeoutMinutes = 2;
  KEYMAP[0][5][0] = ACT_MO_3;
  KEYMAP[3][5][1] = ACT_LAYER_LOCK;
  pressKey(5, 0, true);
  pressKey(5, 1, true);
  pressKey(5, 1, false);
  pressKey(5, 0, false);
  assert(toggleLayers[3] && layerLockedMask == (1 << 3) && getActiveLayer() == 3);
  layerLockTimeoutExpire(1000);                   // stempelt
  layerLockTimeoutExpire(1000 + 119999);
  assert(getActiveLayer() == 3);
  layerLockTimeoutExpire(1000 + 120000);
  assert(getActiveLayer() == 0 && layerLockedMask == 0 && toggleLayerMask() == 0);
}

TEST(test_layer_lock_timeout_restarts_on_key_press_and_ignores_tg_and_boot_layer) {
  resetState();
  layerLockTimeoutMinutes = 1;
  layerLockedMask = (1 << 2);
  toggleLayers[2] = true;
  layerLockTimeoutExpire(0);
  notePriorKeyPress(50000);                       // Druck einer Hälfte
  layerLockTimeoutExpire(50000);                  // stempelt neu
  layerLockTimeoutExpire(109999);
  assert(getActiveLayer() == 2);
  layerLockTimeoutExpire(110000);
  assert(getActiveLayer() == 0);
  resetState();                                   // aus: bleibt stehen
  layerLockedMask = (1 << 2);
  toggleLayers[2] = true;
  layerLockTimeoutExpire(0);
  layerLockTimeoutExpire(9000000);
  assert(getActiveLayer() == 2);
  resetState();                                   // reine TG-Ebene und Start-Ebene bleiben
  layerLockTimeoutMinutes = 1;
  bootLayer = 4;
  applyBootLayer();
  toggleLayers[2] = true;
  layerLockTimeoutExpire(0);
  layerLockTimeoutExpire(9000000);
  assert(toggleLayers[2] && toggleLayers[4]);
  bootLayer = 0;
}

TEST(test_layer_lock_timeout_command_nvs_and_info_line) {
  resetState();
  handleConfigCommand("SET_LAYER_LOCK_TIMEOUT 15", false);
  assert(mockChar.value == "OK SET_LAYER_LOCK_TIMEOUT 15" && layerLockTimeoutMinutes == 15);
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);
  bool seenLlt = false;
  for (const std::string &n : mockChar.notifications) if (n == "AUTO_MOUSE:{\"aml\":255,\"amt\":500,\"llt\":15,\"dm\":0,\"mms\":16,\"mac\":80}") seenLlt = true;
  assert(seenLlt);
  layerLockTimeoutMinutes = 0;
  loadKeymapFromNVS();
  assert(layerLockTimeoutMinutes == 15);
  handleConfigCommand("SET_LAYER_LOCK_TIMEOUT 60", false);
  assert(layerLockTimeoutMinutes == 60);
  handleConfigCommand("SET_LAYER_LOCK_TIMEOUT 0", false);
  assert(mockChar.value == "OK SET_LAYER_LOCK_TIMEOUT 0" && layerLockTimeoutMinutes == 0);
  handleConfigCommand("SET_LAYER_LOCK_TIMEOUT 30", false);
  const char *bad[] = { "SET_LAYER_LOCK_TIMEOUT 61", "SET_LAYER_LOCK_TIMEOUT x", "SET_LAYER_LOCK_TIMEOUT -1", "SET_LAYER_LOCK_TIMEOUT 123" };
  for (const char *b : bad) {
    handleConfigCommand(b, false);
    assert(mockChar.value.rfind("ERR ARGS", 0) == 0 && layerLockTimeoutMinutes == 30);
  }
  Preferences::uintStore["ll_to_min"] = 61;       // ungültig im NVS
  loadKeymapFromNVS();
  assert(layerLockTimeoutMinutes == 30);
}

TEST(test_layer_lock_timeout_boundary_60_minutes_and_restamp_on_setting_change) {
  resetState();
  layerLockTimeoutMinutes = 60;
  layerLockedMask = (1 << 2);
  toggleLayers[2] = true;
  layerLockTimeoutExpire(0);
  layerLockTimeoutExpire(3599999UL);
  assert(getActiveLayer() == 2);
  layerLockTimeoutExpire(3600000UL);
  assert(getActiveLayer() == 0);
  resetState();                                   // Einschalten nach langer Ruhe löst nichts sofort
  layerLockedMask = (1 << 2);
  toggleLayers[2] = true;
  layerLockTimeoutExpire(0);
  layerLockTimeoutExpire(9000000);
  handleConfigCommand("SET_LAYER_LOCK_TIMEOUT 1", false);
  layerLockTimeoutExpire(9000100);                // stempelt neu
  layerLockTimeoutExpire(9000100 + 59999);
  assert(getActiveLayer() == 2);
  layerLockTimeoutExpire(9000100 + 60000);
  assert(getActiveLayer() == 0);
}

TEST(test_layer_lock_timeout_ignores_a_mirrored_toggle_and_drops_a_replaced_lock) {
  resetState();
  layerLockTimeoutMinutes = 1;
  applyRemoteLayerState(0, true, (uint8_t)(1 << 3));   // die andere Hälfte rastet Ebene 3 ein: kein eigener Lock
  assert(toggleLayers[3] && layerLockedMask == 0);
  layerLockTimeoutExpire(0);
  layerLockTimeoutExpire(9000000);
  assert(toggleLayers[3]);                              // kein Ablauf für fremde Locks
  resetState();
  layerLockTimeoutMinutes = 1;
  toggleLayers[2] = true;
  layerLockedMask = (1 << 2);                           // eigener Lock
  applyRemoteLayerState(0, true, 0);                    // die andere Hälfte löst und rastet neu ein (aus, dann an)
  applyRemoteLayerState(0, true, (uint8_t)(1 << 2));
  assert(toggleLayers[2] && layerLockedMask == 0);      // der alte Lock-Bit ist weg
  layerLockTimeoutExpire(0);
  layerLockTimeoutExpire(9000000);
  assert(toggleLayers[2]);
}

TEST(test_layer_lock_timeout_clear_state_resets_the_mask) {
  resetState();
  layerLockTimeoutMinutes = 1;
  layerLockedMask = (1 << 2);
  toggleLayers[2] = true;
  layerLockTimeoutExpire(0);
  clearStatePress();
  assert(layerLockedMask == 0 && getActiveLayer() == 0);
  layerLockTimeoutExpire(100000);                 // nichts mehr einzurasten: kein Absturz, keine Wirkung
  assert(getActiveLayer() == 0);
}

TEST(test_swap_hands_mirror_is_an_involution) {
  assert(ACT_SWAP_HANDS > ACT_HOST_BASE + NUM_HOST_ACTIONS - 1 && ACT_SWAP_HANDS < 0x190);
  for (uint8_t r = 0; r < NUM_ROWS; r++)
    for (uint8_t c = 0; c < NUM_COLS; c++) assert(swapMirrorCol(r, swapMirrorCol(r, c)) == c);
  assert(swapMirrorCol(2, 0) == FINGER_COLS - 1 && swapMirrorCol(2, FINGER_COLS - 1) == 0);
  assert(swapMirrorCol(5, 0) == 3 && swapMirrorCol(5, 6) == 2);
}

TEST(test_swap_hands_tap_arms_one_shot_for_next_press_only) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][4] = 'b';
  shTap(5, 0, 1000);
  assert(swapArmed && !swapLocked);
  assert(bleKeyboard.pressedKeys.empty() && bleKeyboard.pressHistory.empty());   // der Tipp sendet nichts
  setMillis(2000);
  pressKey(2, 1);
  assert(pressedAction[2][1] == 'b' && !swapArmed);
  releaseKey(2, 1);
  pressKey(2, 1);                                  // verbraucht: wieder 'a'
  assert(pressedAction[2][1] == 'a');
  releaseKey(2, 1);
}

TEST(test_swap_hands_slow_second_tap_arms_again_instead_of_locking) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  shTap(5, 0, 1000);
  shTap(5, 0, 1000 + tappingTermMs + 500);
  assert(swapArmed && !swapLocked);
}

TEST(test_swap_hands_is_cleared_by_reset_triggers) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  // Einrastung und Vormerkung: oslClearAll() deckt Host-Verlust, Link-Ausfall, RELEASE_ALL und Config Mode ab
  shTap(5, 0, 1000);
  shTap(5, 0, 1070);
  assert(swapLocked);
  oslClearAll();
  assert(!swapActive());
  shTap(5, 0, 2000);
  assert(swapArmed);
  oslClearAll();
  assert(!swapActive());
  // Gehaltene SWAP_HANDS-Taste (Standby): swapClearAll()
  setMillis(3000);
  pressKey(5, 0);
  assert(swapActive());
  swapClearAll();
  assert(!swapActive());
  releaseKey(5, 0);                                // das Loslassen nach dem Löschen vormerkt nichts
  assert(!swapActive());
}

TEST(test_swap_hands_without_host_arms_nothing_in_config_mode) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  isConfigMode = true;
  shTap(5, 0, 1000);
  assert(!swapActive());
  isConfigMode = false;
}

TEST(test_swap_hands_left_thumb_table_is_an_involution_without_missing_key) {
  static const uint8_t left[7] = SWAP_THUMB_MIRROR_LEFT;
  static const uint8_t right[7] = SWAP_THUMB_MIRROR_RIGHT;
  for (int c = 0; c < 7; c++) { assert(left[left[c]] == c); assert(right[right[c]] == c); }
  assert(left[0] == 0);                            // links fehlt R5C0: es bleibt an seinem Platz
  assert(right[5] == 5);                           // rechts fehlt R5C5: es bleibt an seinem Platz
}

TEST(test_swap_hands_real_release_all_path_clears_state) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  shTap(5, 0, 1000);
  assert(swapArmed);
  // Host-Verlust und Config Mode rufen oslClearAll() (dactyl_right.ino); der Standby ruft swapClearAll()
  oslClearAll();
  assert(!swapActive());
  shTap(5, 0, 2000);
  shTap(5, 0, 2070);
  assert(swapLocked);
  swapClearAll();
  assert(!swapActive());
}

TEST(test_swap_hands_tap_key_tap_does_not_lock) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][4] = 'b';
  shTap(5, 0, 1000);
  shTap(2, 1, 1030);                               // verbraucht die Vormerkung
  assert(!swapArmed);
  shTap(5, 0, 1060);                               // innerhalb des Tapping-Terms nach dem ersten Tipp
  assert(!swapLocked && swapArmed);                // vormerken, nicht einrasten
}

TEST(test_swap_hands_mirrored_swap_key_still_consumes_armed_swap) {
  resetState();
  KEYMAP[0][5][0] = ACT_SWAP_HANDS;
  KEYMAP[0][2][4] = ACT_SWAP_HANDS;                // die gespiegelte Zelle der Taste R2C1 ist SWAP_HANDS
  KEYMAP[0][2][1] = 'a';
  shTap(5, 0, 1000);
  assert(swapArmed);
  setMillis(1500);
  pressKey(2, 1);                                  // gespiegelt = SWAP_HANDS (Spalte 4): verbraucht die Vormerkung
  assert(!swapArmed);
  releaseKey(2, 1);
}

TEST(test_num_word_digits_from_layer_space_from_layer_zero) {
  assert(ACT_NUM_WORD == 0x18D && ACT_NUM_WORD > ACT_SENTENCE_CASE);
  nwSetup();
  KEYMAP[0][3][3] = ' ';
  KEYMAP[1][3][3] = 'q';           // Ebene 1 belegt die Stelle mit einem Buchstaben: Space kommt trotzdem von Ebene 0
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(numWord.active && getActiveLayer() == 1);
  setMillis(1100); pressKey(2, 1, true); pressKey(2, 1, false);   // '1' von der Ebene (Ebene 0 hat 'a')
  setMillis(1200); pressKey(2, 2, true); pressKey(2, 2, false);   // '2' von der Ebene (Ebene 0 hat 'b')
  assert(countPresses('1') == 1 && countPresses('2') == 1 && countPresses('a') == 0 && countPresses('b') == 0);
  assert(numWord.active && getActiveLayer() == 1);
  setMillis(1300); pressKey(3, 3, true);                          // beendet Num Word und gilt auf Ebene 0
  assert(!numWord.active && getActiveLayer() == 0);
  assert(countPresses(' ') == 1 && countPresses('q') == 0 && pressedAction[3][3] == ' ');
  pressKey(3, 3, false);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_num_word_symbols_modifiers_and_layer_keys_keep_it_open) {
  nwSetup();
  KEYMAP[1][4][0] = ACT_MO_BASE + 2;
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  setMillis(1100); pressKey(3, 1, true); pressKey(3, 1, false);   // '.'
  assert(numWord.active);
  setMillis(1200); pressKey(2, 3, true);                          // Shift
  assert(numWord.active);
  pressKey(2, 3, false);
  setMillis(1300); pressKey(4, 0, true); pressKey(4, 0, false);   // Ebenen-Taste
  assert(numWord.active);
  for (char ch : {',', '-', '+', '*', '/', '='}) {
    nwSetup();
    KEYMAP[1][3][1] = (uint16_t)ch;
    setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
    setMillis(1100); pressKey(3, 1, true); pressKey(3, 1, false);
    assert(numWord.active);
  }
}

TEST(test_num_word_idle_timer_resets_and_expires) {
  nwSetup();
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  setMillis(5900); pressKey(2, 1, true); pressKey(2, 1, false);   // Ziffer startet die Frist neu
  setMillis(10800); numWordExpire(10800);
  assert(numWord.active);                                          // 4900 ms seit der Ziffer
  setMillis(10950); numWordExpire(10950);
  assert(!numWord.active && getActiveLayer() == 0);                // 5050 ms ohne Taste
}

TEST(test_num_word_second_tap_ends_and_layer_zero_setting_does_nothing) {
  nwSetup();
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(numWord.active);
  setMillis(1100); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(!numWord.active && getActiveLayer() == 0);
  numWordLayer = 0;
  setMillis(1200); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(!numWord.active && getActiveLayer() == 0);
  numWordLayer = 3;
  setMillis(1300); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(numWord.active && getActiveLayer() == 3);
}

TEST(test_num_word_stops_on_release_all_and_manual_layer_change) {
  nwSetup();
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  oslClearAll();
  assert(!numWord.active && getActiveLayer() == 0);
  setMillis(2000); pressKey(5, 0, true); pressKey(5, 0, false);
  toggleLayers[1] = false;                                        // Ebene von Hand gelöst
  setMillis(2100); pressKey(2, 1, true); pressKey(2, 1, false);
  assert(!numWord.active);
}

TEST(test_tt_keys_tap_changes_ram_and_reboot_restores_nvs) {
  assert(ACT_TT_UP == 0x18E && ACT_TT_DOWN == 0x18F && ACT_TT_UP > ACT_NUM_WORD);
  ttSetup();
  assert(saveTappingTermToNVS(200));
  setMillis(1000); pressKey(5, 0, true); setMillis(1050); pressKey(5, 0, false);
  setMillis(1100); pressKey(5, 0, true); setMillis(1150); pressKey(5, 0, false);
  assert(tappingTermMs == 220);
  setMillis(1200); pressKey(5, 1, true); setMillis(1250); pressKey(5, 1, false);
  assert(tappingTermMs == 210);
  assert(bleKeyboard.pressedKeys.empty());
  loadKeymapFromNVS();                              // Neustart ohne Speichern
  assert(tappingTermMs == 200);
}

TEST(test_tt_keys_clamp_to_range) {
  ttSetup();
  tappingTermMs = 495;
  for (int i = 0; i < 3; i++) { setMillis(1000 + i * 100); pressKey(5, 0, true); pressKey(5, 0, false); }
  assert(tappingTermMs == 500);
  tappingTermMs = 105;
  for (int i = 0; i < 3; i++) { setMillis(2000 + i * 100); pressKey(5, 1, true); pressKey(5, 1, false); }
  assert(tappingTermMs == 100);
}

TEST(test_tt_keys_long_press_of_both_saves_to_nvs) {
  ttSetup();
  assert(saveTappingTermToNVS(200));
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 0, false);
  setMillis(1100); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(tappingTermMs == 220);
  setMillis(2000); pressKey(5, 0, true); pressKey(5, 1, true);
  setMillis(2900); ttExpire(2900);                  // noch nicht lange genug
  loadKeymapFromNVS();
  assert(tappingTermMs == 200);
  tappingTermMs = 220;
  setMillis(3050); ttExpire(3050);                  // 1050 ms: speichert
  tappingTermMs = 300;
  loadKeymapFromNVS();
  assert(tappingTermMs == 220);
  pressKey(5, 0, false); pressKey(5, 1, false);
  assert(tappingTermMs == 220);                     // Loslassen nach dem Doppeldruck ist kein Tipp
  setMillis(4000); pressKey(5, 1, true); pressKey(5, 1, false);
  assert(tappingTermMs == 210);
}

TEST(test_tt_keys_reset_on_release_all_and_abort_leader) {
  ttSetup();
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 1, true);
  assert(ttTune.chord && ttTune.upHeld && ttTune.downHeld);
  oslClearAll();                                    // RELEASE_ALL, Link- oder Host-Verlust
  assert(ttTune == TappingTermTuneState());
  setMillis(1100); pressKey(5, 0, false); pressKey(5, 1, false);
  assert(tappingTermMs == 200);                     // spätes Loslassen ändert nichts
  setMillis(3000); ttExpire(3000);
  // Leader-Erfassung endet an einer TT-Taste
  leaderMapKeys();
  KEYMAP[0][2][3] = ACT_TT_UP;
  setMillis(4000); dmTap(0, 0);
  assert(leaderState.active);
  setMillis(4100); dmTap(2, 3);
  assert(!leaderState.active && leaderNoOtherKeys());
}

TEST(test_tt_keys_repeated_chord_saves_again_while_one_key_stays_held) {
  ttSetup();
  assert(saveTappingTermToNVS(200));
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 1, true);
  setMillis(2100); ttExpire(2100);                  // erster Speichervorgang: 200
  setMillis(2200); pressKey(5, 1, false);           // Chord bleibt, solange eine Taste gehalten wird
  assert(tappingTermMs == 200);
  tappingTermMs = 240;
  setMillis(2300); pressKey(5, 1, true);            // zweiter Druck: neuer Chord
  setMillis(2400); ttExpire(2400);
  tappingTermMs = 300;
  loadKeymapFromNVS();
  assert(tappingTermMs == 200);                     // noch keine 1000 ms
  tappingTermMs = 240;
  setMillis(3400); ttExpire(3400);
  tappingTermMs = 300;
  loadKeymapFromNVS();
  assert(tappingTermMs == 240);
}

TEST(test_tt_keys_keep_num_word_open) {
  ttSetup();
  KEYMAP[0][2][3] = ACT_NUM_WORD;
  setMillis(1000); pressKey(2, 3, true); pressKey(2, 3, false);
  assert(numWord.active);
  KEYMAP[1][5][0] = ACT_TT_UP;
  setMillis(1100); pressKey(5, 0, true); pressKey(5, 0, false);
  assert(numWord.active && tappingTermMs == 210);
}

// Clear-state key (ACT_CLEAR_STATE): ein Druck setzt Ebenen und alle Modi zurück
TEST(test_clear_state_key_resets_layers_and_all_modes) {
  assert(ACT_CLEAR_STATE == 0x192 && ACT_CLEAR_STATE > ACT_DEEP_SLEEP && DACTYL_FW_VERSION >= 49);
  nwSetup();
  uint8_t mirror = swapMirrorCol(5, 4);
  KEYMAP[0][5][4] = ACT_CLEAR_STATE;
  KEYMAP[0][5][mirror] = ACT_CLEAR_STATE;          // Swap hands spiegelt die Suche: beide Stellen belegt
  setMillis(1000);
  toggleLayers[3] = true;                           // TG-Ebene
  toggleLayers[5] = true; layerLockedMask = (uint8_t)(1u << 5);   // LAYER_LOCK-Ebene
  numWordPress(1000);                               // Num Word rastet Ebene 1 ein
  swapLocked = true;
  oslArmed = 0x04;
  keepAwake.active = true;
  leaderState.start(1000);
  bleKeyboard.oneShotEvents.clear();
  macroRun.active = true;
  mouseMove.active[2][2] = true;
  assert(getActiveLayer() != 0);
  setMillis(2000); pressKey(5, 4, true); pressKey(5, 4, false);
  assert(getActiveLayer() == 0);
  for (int l = 1; l < NUM_LAYERS; l++) assert(!toggleLayers[l]);
  assert(layerLockedMask == 0 && !numWord.active && !swapLocked && !swapActive());
  assert(oslArmed == 0 && !keepAwake.active && !leaderState.active);
  assert(!macroRun.active && !mouseMove.active[2][2]);
  assert((bleKeyboard.oneShotEvents == std::vector<int>{BleKeyboard::CLEAR_STATE_EVENT}));
  assert(bleKeyboard.pressedKeys.empty() && bleKeyboard.writtenKeys.empty());
}

// logicHeaderSplit: der Zustand von Num Word (NumWordState) fällt über den zentralen Pfad oslClearAll()
// (RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode, Standby) auf den Ausgangswert
TEST(test_num_word_state_resets_through_central_reset) {
  nwSetup();
  assert(numWord == NumWordState());                // Ausgangswert
  setMillis(1000);
  numWordPress(1000);
  assert(numWord.active && numWord.on == 1 && numWord.lastMs == 1000 && toggleLayers[1]);
  oslClearAll();
  assert(numWord == NumWordState());
  assert(!toggleLayers[1] && getActiveLayer() == 0);   // die eingerastete Ebene ist gelöst
  // Zustand, den numWordStop() nicht anfasst, bleibt ohne reset() stehen
  numWord.on = 5;
  numWord.lastMs = 4242;
  oslClearAll();
  assert(numWord == NumWordState());
}

// logicHeaderSplit: der Zustand von Keep-awake (KeepAwakeState) fällt über den zentralen Pfad oslClearAll()
// (RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode) auf den Ausgangswert
TEST(test_keep_awake_state_resets_through_central_reset) {
  keepAwakeSetup();
  assert(keepAwake == KeepAwakeState());            // Ausgangswert
  keepAwakeToggleOn(1000);
  assert(keepAwake.active && keepAwake.lastMs == 1000);
  oslClearAll();
  assert(keepAwake == KeepAwakeState());
  // lastMs bleibt ohne reset() stehen, wenn nur active gelöscht wird
  keepAwake.active = true;
  keepAwake.lastMs = 4242;
  oslClearAll();
  assert(keepAwake == KeepAwakeState());
  keepAwake.lastMs = 99;
  keepAwakeStop();                                   // enterStandby() in dactyl_right.ino
  assert(keepAwake == KeepAwakeState());
}

// logicHeaderSplit: der Zustand der Tapping-Term-Tasten (TappingTermTuneState) fällt über den zentralen Pfad oslClearAll()
// (RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode) und über ttReset() im Standby auf den Ausgangswert
TEST(test_tapping_term_tune_state_resets_through_central_reset) {
  ttSetup();
  assert(ttTune == TappingTermTuneState());         // Ausgangswert
  setMillis(1000); pressKey(5, 0, true); pressKey(5, 1, true);
  assert(ttTune.upHeld && ttTune.downHeld && ttTune.chord && ttTune.chordMs == 1000);
  oslClearAll();
  assert(ttTune == TappingTermTuneState());
  // Zustand, den kein Loslassen löscht, bleibt ohne reset() stehen
  ttTune.saved = true;
  ttTune.chordMs = 4242;
  oslClearAll();
  assert(ttTune == TappingTermTuneState());
  ttTune.upHeld = true;
  ttTune.chordMs = 99;
  ttReset();                                        // enterStandby() in beiden Sketches
  assert(ttTune == TappingTermTuneState());
}

// logicHeaderSplit: der Zustand der Deep-sleep-Taste (DeepSleepKeyState) fällt über den zentralen Pfad oslClearAll()
// (RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode) und über deepSleepClear() im Standby auf den Ausgangswert
TEST(test_deep_sleep_key_state_resets_through_central_reset) {
  ttSetup();
  deepSleepClear();
  assert(deepSleepKey == DeepSleepKeyState());      // Ausgangswert
  deepSleepKey.requested = true;
  oslClearAll();
  assert(deepSleepKey == DeepSleepKeyState());
  deepSleepKey.requested = true;
  deepSleepClear();                                 // enterStandby() in beiden Sketches (der Aufruf dort: tests/test_side_profiles.js)
  assert(deepSleepKey == DeepSleepKeyState());
}

// logicHeaderSplit: der Zustand der gemeldeten linken Combo-Tasten (ComboRemoteState) fällt über den zentralen Pfad
// oslClearAll() (RELEASE_ALL, CLEAR_STATE, Link-Ausfall, Host-Verlust, Config Mode) und über comboRemoteClear() im Standby
// auf den Ausgangswert
TEST(test_combo_remote_state_resets_through_central_reset) {
  ttSetup();
  comboRemoteClear();
  assert(comboRemote == ComboRemoteState());        // Ausgangswert
  comboRemoteKey(2, 1, true, 3, 1000);
  assert(comboRemote.down[2][1] && comboRemote.layer1[2][1] == 4 && comboRemote.time[2][1] == 1000);
  assert(!(comboRemote == ComboRemoteState()));
  oslClearAll();
  assert(comboRemote == ComboRemoteState());
  comboRemoteKey(4, 5, true, 0, 2000);
  comboRemoteClear();                               // enterStandby() in beiden Sketches (der Aufruf dort: tests/test_side_profiles.js)
  assert(comboRemote == ComboRemoteState());
}

// logicHeaderSplit: ein einziger Aufruf von oslClearAll() setzt den Zustand aller Funktionen zurück, die daran teilnehmen
// (Num Word, Keep-awake, Tapping-Term-Tasten, Deep-sleep-Taste, gemeldete linke Combo-Tasten, Leader). Eine neue Funktion
// mit eigenem Zustand gehört hier hinein.
TEST(test_central_reset_restores_every_participating_feature_state) {
  ttSetup();
  deepSleepClear();
  comboRemoteClear();
  numWord.on = 5; numWord.lastMs = 4242; numWord.active = true;
  keepAwake.active = true; keepAwake.lastMs = 99;
  ttTune.upHeld = true; ttTune.saved = true; ttTune.chordMs = 4242;
  deepSleepKey.requested = true;
  comboRemoteKey(2, 1, true, 3, 1000);
  leaderState.active = true; leaderState.count = 2; leaderState.lastAt = 77;
  assert(!(numWord == NumWordState()) && !(keepAwake == KeepAwakeState()) && !(ttTune == TappingTermTuneState()));
  assert(!(deepSleepKey == DeepSleepKeyState()) && !(comboRemote == ComboRemoteState()));
  oslClearAll();
  assert(numWord == NumWordState());
  assert(keepAwake == KeepAwakeState());
  assert(ttTune == TappingTermTuneState());
  assert(deepSleepKey == DeepSleepKeyState());
  assert(comboRemote == ComboRemoteState());
  assert(!leaderState.active && leaderState.count == 0 && leaderState.lastAt == 0);
}

// logicHeaderSplit: NvsCompiledInState fällt mit reset() auf den Ausgangswert. Er bleibt außerhalb von oslClearAll():
// der Zustand gehört zum Laden der Belegung (loadKeymapFromNVS setzt ihn am Anfang neu), nicht zu gehaltenen Eingaben.
TEST(test_nvs_compiled_in_state_reset_restores_the_default) {
  nvsCompiledIn.reset();
  assert(nvsCompiledIn == NvsCompiledInState());
  nvsCompiledIn.ttaps = nvsCompiledIn.tapTerms = nvsCompiledIn.holdFlavors = nvsCompiledIn.quickTaps = true;
  assert(!(nvsCompiledIn == NvsCompiledInState()));
  oslClearAll();
  assert(nvsCompiledIn.ttaps && nvsCompiledIn.quickTaps);   // oslClearAll() fasst ihn nicht an
  nvsCompiledIn.reset();
  assert(nvsCompiledIn == NvsCompiledInState());
}

// logicHeaderSplit: ComboReportState fällt mit reset() auf den Ausgangswert (kein Teil von oslClearAll, siehe DactylCombos.h)
TEST(test_combo_report_state_reset_restores_the_default) {
  comboReport.reset();
  assert(comboReport == ComboReportState());
  comboReport.sent[1][2] = true;
  comboReport.refreshAt[1][2] = 777;
  assert(!(comboReport == ComboReportState()));
  comboReport.reset();
  assert(comboReport == ComboReportState());
}

// logicHeaderSplit: ComboRuntimeState und ComboPressState fallen mit reset() auf den Ausgangswert.
// Beide bleiben bewusst außerhalb von oslClearAll(): eine gehaltene Combo und die Ebene einer gehaltenen Taste enden mit dem Loslassen.
TEST(test_combo_runtime_and_press_state_reset_restore_the_default) {
  comboRuntime.reset();
  comboPress.reset();
  assert(comboRuntime == ComboRuntimeState());
  assert(comboPress == ComboPressState());
  comboRuntime[3].active = true;
  comboRuntime[5].lastReleaseTime = 1234;
  comboPress.layer1[2][1] = 4;
  assert(!(comboRuntime == ComboRuntimeState()));
  assert(!(comboPress == ComboPressState()));
  oslClearAll();                                    // kein Teil des zentralen Rücksetzens
  assert(comboRuntime[3].active && comboRuntime[5].lastReleaseTime == 1234 && comboPress.layer1[2][1] == 4);
  comboRuntime.reset();
  comboPress.reset();
  assert(comboRuntime == ComboRuntimeState());
  assert(comboPress == ComboPressState());
}

// Eine von Hand gelöste Num-Word-Ebene (TG, Layer Lock, Timeout) beendet Num Word; der Zustand fällt dabei ganz auf den Ausgangswert
TEST(test_num_word_state_resets_when_the_layer_is_released_by_hand) {
  nwSetup();
  setMillis(1000);
  numWordPress(1000);
  toggleLayers[numWord.on] = false;
  numWordExpire(1100);
  assert(numWord == NumWordState());
  numWordPress(2000);
  toggleLayers[numWord.on] = false;
  assert(!numWordNoteKeyPress('a', 0, 0, 2100));
  assert(numWord == NumWordState());
}

TEST(test_mode_state_reports_caps_word_and_keep_awake_on_serial) {
  keepAwakeSetup();
  bleKeyboard.oneShot.capsWord = bleKeyboard.oneShot.sentenceCase = false;
  modeStateReported = 0;
  Serial.clear();
  modeStateService();
  assert(Serial.outputLines.empty());               // Ruhestand: keine Zeile beim Start
  bleKeyboard.capsWordToggle();
  modeStateService();
  modeStateService();
  assert(modeStateCount("MODE_STATE:{\"cw\":1,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}") == 1);   // eine Zeile je Änderung
  keepAwakeToggleOn(1000);
  modeStateService();
  assert(modeStateCount("MODE_STATE:{\"cw\":1,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":1,\"ll\":0,\"lli\":0,\"ld\":0}") == 1);
  keepAwakeToggleOn(2000);
  bleKeyboard.capsWordToggle();
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}");
  // Sentence Case, Swap Hands und Num Word
  bleKeyboard.sentenceCaseToggle();
  swapLocked = true;
  numWord.active = true;
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":1,\"sc\":1,\"sh\":1,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}");
  numWord.active = false;
  swapClearAll();
  bleKeyboard.sentenceCaseToggle();
}

TEST(test_mode_state_reports_layer_lock_and_locked_layer_index) {
  layerLockedMask = 0;
  for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
  bleKeyboard.oneShot.capsWord = bleKeyboard.oneShot.sentenceCase = false;
  modeStateReported = 0;
  Serial.clear();
  modeStateService();
  assert(Serial.outputLines.empty());
  momentaryLayers[2] = true;
  applyLayerLock();                                  // Ebene 2 rastet ein
  momentaryLayers[2] = false;
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":1,\"lli\":2,\"ld\":0}");
  momentaryLayers[3] = true;
  applyLayerLock();                                  // Ebene 3 kommt dazu: höchste Ebene zählt
  momentaryLayers[3] = false;
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":1,\"lli\":3,\"ld\":0}");
  applyLayerLock();                                  // ohne gehaltene Ebene: alle lösen
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}");
  momentaryLayers[2] = true;
  applyLayerLock();
  momentaryLayers[2] = false;
  modeStateService();
  assert(Serial.outputLines.back().find("\"ll\":1,\"lli\":2") != std::string::npos);
  clearStatePress();                                 // CLEAR_STATE löst Layer Lock
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}");
  assert(layerLockedMask == 0 && DACTYL_FW_VERSION >= 54);
  // Boot-Ebene gilt wie ein Lock und erscheint in der Zeile
  uint8_t savedBoot = bootLayer;
  bootLayer = 4;
  applyBootLayer();
  modeStateService();
  assert(Serial.outputLines.back() == "MODE_STATE:{\"cw\":0,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":1,\"lli\":4,\"ld\":0}");
  clearStatePress();
  modeStateService();
  bootLayer = savedBoot;
}

TEST(test_mode_state_get_info_resends_on_usb_but_never_over_ble) {
  keepAwakeSetup();
  bleKeyboard.oneShot.capsWord = bleKeyboard.oneShot.sentenceCase = false;
  modeStateReported = 0;
  bleKeyboard.capsWordToggle();
  modeStateService();
  Serial.clear();
  mockChar.notifications.clear();
  handleConfigCommand("GET_INFO", false);           // USB
  modeStateService();
  assert(modeStateCount("MODE_STATE:{\"cw\":1,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}") == 1);
  Serial.clear();
  handleConfigCommand("GET_INFO", true);            // BLE: keine neue Meldung
  modeStateService();
  assert(modeStateCount("MODE_STATE:{\"cw\":1,\"nw\":0,\"sc\":0,\"sh\":0,\"ka\":0,\"ll\":0,\"lli\":0,\"ld\":0}") == 0);
  for (const auto &n : mockChar.notifications) assert(n.find("MODE_STATE") == std::string::npos);
  assert(mockChar.value.find("MODE_STATE") == std::string::npos);
  bleKeyboard.oneShot.capsWord = bleKeyboard.oneShot.sentenceCase = false;
}

TEST(test_tap_toggle_second_tap_too_late_does_not_latch) {
  resetState();
  KEYMAP[0][5][0] = ACT_TT_BASE + 2;
  tappingTermMs = 200;
  setMillis(1000); pressKey(5, 0, true); setMillis(1050); pressKey(5, 0, false);
  setMillis(1400); pressKey(5, 0, true);       // 350 ms nach dem Loslassen
  assert(!toggleLayers[2] && getActiveLayer() == 2);   // nur MO
  setMillis(1450); pressKey(5, 0, false);
  assert(getActiveLayer() == 0);
}

TEST(test_tap_toggle_boundary_reset_and_tt0) {
  resetState();
  KEYMAP[0][5][0] = ACT_TT_BASE + 1;
  KEYMAP[0][5][1] = ACT_TT_BASE;
  tappingTermMs = 200;
  // Abstand genau tappingTermMs rastet nicht ein
  setMillis(1000); pressKey(5, 0, true); setMillis(1050); pressKey(5, 0, false);
  setMillis(1250); pressKey(5, 0, true);
  assert(!toggleLayers[1]);
  setMillis(1300); pressKey(5, 0, false);
  // RELEASE_ALL zwischen den Tipps löscht die Vormerkung; das späte Loslassen ändert nichts
  setMillis(2000); pressKey(5, 0, true); setMillis(2050); pressKey(5, 0, false);
  oslClearAll();
  setMillis(2100); pressKey(5, 0, true);
  assert(!toggleLayers[1]);
  oslClearAll();
  setMillis(2120); pressKey(5, 0, false);
  assert(!momentaryLayers[1] && getActiveLayer() == 0);
  setMillis(2130); pressKey(5, 0, true);
  assert(!toggleLayers[1]);
  setMillis(2140); pressKey(5, 0, false);
  // TT_0 räumt alle eingerasteten Ebenen
  toggleLayers[1] = true;
  setMillis(3000); pressKey(5, 1, true); setMillis(3040); pressKey(5, 1, false);
  setMillis(3080); pressKey(5, 1, true); setMillis(3120); pressKey(5, 1, false);
  assert(!toggleLayers[1] && getActiveLayer() == 0);
}

// -----------------------------------------------------------------------------
// Auto-Mouse-Ebene (autoMouseLayer, mouseTimeoutMs)
// -----------------------------------------------------------------------------
TEST(test_auto_mouse_move_activates_layer_and_times_out) {
  resetState();
  autoMouseLayer = 2;
  mouseTimeoutMs = 500;
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  setMillis(1000);
  assert(getActiveLayer() == 0);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(autoMouseOn && getActiveLayer() == 2);
  // gehaltene Bewegungstaste hält die Ebene offen, auch über mouseTimeoutMs hinaus
  autoMouseExpire(1800);
  assert(getActiveLayer() == 2);
  autoMouseExpire(1900);                       // loop() läuft laufend: die Frist beginnt beim Loslassen
  applyMatrixKeyChange(2, 1, false, 1900);
  autoMouseExpire(2399);
  assert(getActiveLayer() == 2);
  autoMouseExpire(2400);
  assert(!autoMouseOn && getActiveLayer() == 0);
}

TEST(test_auto_mouse_click_and_wheel_activate_layer) {
  resetState();
  autoMouseLayer = 3;
  mouseTimeoutMs = 100;
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT;
  KEYMAP[0][2][2] = ACT_MOUSE_WHEEL_DOWN;
  KEYMAP[0][2][3] = ACT_MOUSE_WHEEL_LEFT;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(autoMouseOn && getActiveLayer() == 3);
  applyMatrixKeyChange(2, 1, false, 1010);
  autoMouseExpire(1099);
  assert(autoMouseOn);
  autoMouseExpire(1100);
  assert(!autoMouseOn);
  setMillis(2000);
  applyMatrixKeyChange(2, 2, true, 2000);
  assert(autoMouseOn);
  applyMatrixKeyChange(2, 2, false, 2010);
  autoMouseStop();
  setMillis(3000);
  applyMatrixKeyChange(2, 3, true, 3000);   // Pan
  assert(autoMouseOn && getActiveLayer() == 3);
}

TEST(test_auto_mouse_held_click_keeps_layer_and_release_uses_press_action) {
  resetState();
  autoMouseLayer = 2;
  mouseTimeoutMs = 100;
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT;
  KEYMAP[0][2][2] = 'a';
  KEYMAP[2][2][2] = 'b';
  setMillis(1000);
  applyMatrixKeyChange(2, 2, true, 1000);       // 'a' auf Ebene 0 gedrückt
  keyState[2][1] = true;                        // wie onMatrixKeyChange: keyState folgt dem Druck
  applyMatrixKeyChange(2, 1, true, 1010);       // Klick aktiviert die Ebene
  assert(autoMouseOn && getActiveLayer() == 2);
  applyMatrixKeyChange(2, 2, false, 1020);      // das Loslassen nutzt die Aktion des Drucks
  assert(!bleKeyboard.pressedKeys.empty() || !bleKeyboard.pressHistory.empty());
  assert(std::find(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), (uint8_t)'b') == bleKeyboard.pressHistory.end());
  autoMouseExpire(2000);                        // gehaltener Klick (Ziehen) hält die Ebene über das Zeitlimit hinaus
  assert(autoMouseOn);
  keyState[2][1] = false;
  applyMatrixKeyChange(2, 1, false, 2000);
  autoMouseExpire(2050);
  assert(autoMouseOn);
  autoMouseExpire(2100);
  assert(!autoMouseOn);
}

TEST(test_auto_mouse_held_click_of_other_half_keeps_layer) {
  resetState();
  autoMouseLayer = 2;
  mouseTimeoutMs = 100;
  autoMouseRemoteHeldHook = remoteMouseHeld;
  testRemoteMouseHeld = true;
  autoMouseNote(1000);
  autoMouseExpire(1500);                        // die andere Hälfte zieht mit gehaltenem Klick
  assert(autoMouseOn);
  testRemoteMouseHeld = false;
  autoMouseExpire(1550);
  assert(autoMouseOn);
  autoMouseExpire(1600);
  assert(!autoMouseOn);
  autoMouseRemoteHeldHook = nullptr;
}

TEST(test_auto_mouse_held_speed_key_of_other_half_keeps_layer) {
  resetState();
  autoMouseLayer = 2;
  mouseTimeoutMs = 100;
  autoMouseNote(1000);
  applyRemoteMouseSpeed(1, 1000);               // die andere Hälfte hält MOUSE_SLOW
  autoMouseExpire(1500);
  assert(autoMouseOn);
  autoMouseExpire(2900);                        // letzte Auffrischung bei 2900
  assert(autoMouseOn);
  autoMouseExpire(1000 + MOUSE_SPEED_REMOTE_TIMEOUT_MS + 1);   // ohne Paket verfällt die Präzision: die Frist gilt wieder
  assert(!autoMouseOn);
}

TEST(test_auto_mouse_disabled_never_activates) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_UP;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(autoMouseLayer == AUTO_MOUSE_LAYER_OFF && !autoMouseOn && getActiveLayer() == 0);
  autoMouseLayer = 0;                          // Ebene 0 gilt nicht als Ziel
  autoMouseNote(1000);
  assert(!autoMouseOn);
}

TEST(test_auto_mouse_cleared_by_clear_state_release_all_and_config_mode) {
  resetState();
  autoMouseLayer = 1;
  autoMouseNote(1000);
  assert(autoMouseOn && getActiveLayer() == 1);
  clearStatePress();
  assert(!autoMouseOn && getActiveLayer() == 0);
  autoMouseNote(1000);
  oslClearAll();                               // RELEASE_ALL, Link-Ausfall, Host-Verlust, Config Mode
  assert(!autoMouseOn);
  autoMouseNote(1000);
  resetMouseMove();                            // Config Mode und Host-Wechsel
  assert(!autoMouseOn);
  isConfigMode = true;
  autoMouseNote(1000);
  assert(!autoMouseOn);                        // im Config Mode aktiviert nichts die Ebene
  isConfigMode = false;
}

TEST(test_auto_mouse_layer_goes_to_other_half_as_momentary_layer) {
  resetState();
  autoMouseLayer = 4;
  assert((localMomentaryLayerMask() & (1u << 4)) == 0);
  autoMouseNote(1000);
  assert((localMomentaryLayerMask() & (1u << 4)) != 0);
}

#include "test_logic_main.h"
