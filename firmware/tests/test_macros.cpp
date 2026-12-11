#include "test_logic_common.h"


TEST(test_macro_plays_steps_without_blocking) {
  resetState();
  addCopyPasteMacro();
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;

  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  // Der Druck sendet nur den ersten Schritt sofort; der Rest folgt aus processDeferredKeys()
  std::vector<int> expected = { 131 };
  assert(bleKeyboard.keyEvents == expected);
  assert(macroRun.active);

  runTicks(1004);
  assert(bleKeyboard.keyEvents == expected);           // MACRO_STEP_GAP_MS zwischen zwei Ereignissen
  runTicks(1005);
  expected = { 131, 'c' };
  assert(bleKeyboard.keyEvents == expected);
  runTicks(1015);
  expected = { 131, 'c', -'c', -131 };
  assert(bleKeyboard.keyEvents == expected);
  // Pause: 100 ms nach dem PAUSE-Schritt kommt 'v'
  runTicks(1100);
  assert(bleKeyboard.keyEvents == expected);
  runTicks(1125);
  expected = { 131, 'c', -'c', -131, 'v', -'v' };
  assert(bleKeyboard.keyEvents == expected);
  assert(!macroRun.active);
  assert(bleKeyboard.pressedKeys.empty());

  // Das Loslassen der Taste sendet nichts
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1200);
  assert(bleKeyboard.keyEvents == expected);
}

TEST(test_debug_macro_step_runs_one_step_over_usb_only) {
  resetState();
  // tap: drücken und loslassen; down hält; up lässt los; pause sendet nichts
  handleConfigCommand("DEBUG_MACRO_STEP 1 99 0", false);
  std::vector<int> expected = { 'c', -'c' };
  assert(bleKeyboard.keyEvents == expected && mockChar.value == "OK DEBUG_MACRO_STEP 1 99 0");
  handleConfigCommand("DEBUG_MACRO_STEP 2 131 0", false);
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 131);
  handleConfigCommand("DEBUG_MACRO_STEP 3 131 0", false);
  assert(bleKeyboard.pressedKeys.empty());
  size_t before = bleKeyboard.keyEvents.size();
  handleConfigCommand("DEBUG_MACRO_STEP 4 0 100", false);
  assert(bleKeyboard.keyEvents.size() == before && mockChar.value == "OK DEBUG_MACRO_STEP 4 0 100");
  // RELEASE lässt gehaltene Tasten los
  handleConfigCommand("DEBUG_MACRO_STEP 2 131 0", false);
  handleConfigCommand("DEBUG_MACRO_STEP RELEASE", false);
  assert(bleKeyboard.pressedKeys.empty() && mockChar.value == "OK DEBUG_MACRO_RELEASE");
  // Ungültige Schritte und BLE werden abgelehnt
  before = bleKeyboard.keyEvents.size();
  handleConfigCommand("DEBUG_MACRO_STEP 9 99 0", false);
  assert(mockChar.value == "ERR ARGS DEBUG_MACRO_STEP 9 99 0");
  handleConfigCommand("DEBUG_MACRO_STEP 1 99", false);
  assert(mockChar.value == "ERR ARGS DEBUG_MACRO_STEP 1 99");
  isConfigMode = true;
  handleConfigCommand("DEBUG_MACRO_STEP 1 99 0", true);
  assert(mockChar.value == "ERR FORBIDDEN DEBUG_MACRO_STEP");
  handleConfigCommand("DEBUG_MACRO_STEP 1 99 0", false);
  assert(mockChar.value == "ERR NOHOST DEBUG_MACRO_STEP");
  assert(bleKeyboard.keyEvents.size() == before);
  // RELEASE ist ebenfalls nur über USB erlaubt
  handleConfigCommand("DEBUG_MACRO_STEP RELEASE", true);
  assert(mockChar.value == "ERR FORBIDDEN DEBUG_MACRO_STEP");
  isConfigMode = false;
  // Läuft ein Makro, startet kein Schritt; RELEASE beendet das Makro
  addCopyPasteMacro();
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(macroRun.active);
  handleConfigCommand("DEBUG_MACRO_STEP 1 99 0", false);
  assert(mockChar.value == "ERR BUSY DEBUG_MACRO_STEP");
  handleConfigCommand("DEBUG_MACRO_STEP RELEASE", false);
  assert(!macroRun.active && bleKeyboard.pressedKeys.empty() && mockChar.value == "OK DEBUG_MACRO_RELEASE");
}

TEST(test_debug_macro_step_guards_and_hold_timeout) {
  resetState();
  // Zusätzliches Argument und fehlender Host
  handleConfigCommand("DEBUG_MACRO_STEP 1 99 0 5", false);
  assert(mockChar.value == "ERR ARGS DEBUG_MACRO_STEP 1 99 0 5");
  bleKeyboard.connected = false;
  handleConfigCommand("DEBUG_MACRO_STEP 1 99 0", false);
  assert(mockChar.value == "ERR NOHOST DEBUG_MACRO_STEP" && bleKeyboard.keyEvents.empty());
  bleKeyboard.connected = true;
  // Pause im Config-Modus sendet nichts und antwortet OK
  isConfigMode = true;
  handleConfigCommand("DEBUG_MACRO_STEP 4 0 50", false);
  assert(mockChar.value == "OK DEBUG_MACRO_STEP 4 0 50");
  isConfigMode = false;
  // Eine gehaltene Taste endet nach DEBUG_MACRO_HOLD_MS ohne weiteren Befehl; jeder Schritt startet die Frist neu
  setMillis(1000);
  handleConfigCommand("DEBUG_MACRO_STEP 2 131 0", false);
  assert(bleKeyboard.pressedKeys.size() == 1);
  setMillis(1000 + DEBUG_MACRO_HOLD_MS - 1);
  debugMacroTick(millis());
  assert(bleKeyboard.pressedKeys.size() == 1);
  handleConfigCommand("DEBUG_MACRO_STEP 4 0 50", false);
  setMillis(1000 + DEBUG_MACRO_HOLD_MS + 100);
  debugMacroTick(millis());
  assert(bleKeyboard.pressedKeys.size() == 1);
  setMillis(1000 + 2 * DEBUG_MACRO_HOLD_MS);
  debugMacroTick(millis());
  assert(bleKeyboard.pressedKeys.empty() && debugMacroHeldCount == 0 && mockChar.value == "DEBUG_MACRO_TIMEOUT");
  // Nach "up" gibt es nichts mehr zu lösen: eine vom Nutzer gehaltene Taste bleibt, die Frist meldet nichts
  mockChar.value = "";
  handleConfigCommand("DEBUG_MACRO_STEP 2 131 0", false);
  handleConfigCommand("DEBUG_MACRO_STEP 3 131 0", false);
  bleKeyboard.press((uint8_t)'x');                       // vom Nutzer gehalten
  mockChar.value = "";
  setMillis(millis() + 2 * DEBUG_MACRO_HOLD_MS);
  debugMacroTick(millis());
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'x' && mockChar.value.empty());
  // Nach "down" und Ablauf bleibt eine andere gehaltene Taste ebenfalls gedrückt
  handleConfigCommand("DEBUG_MACRO_STEP 2 131 0", false);
  setMillis(millis() + 2 * DEBUG_MACRO_HOLD_MS);
  debugMacroTick(millis());
  assert(bleKeyboard.pressedKeys.size() == 1 && bleKeyboard.pressedKeys[0] == 'x');
}

TEST(test_macro_step_repeat_replays_slice) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);   // TAP a
  handleConfigCommand("ADD_MACRO_STEP 1 98 0", false);   // TAP b
  handleConfigCommand("ADD_MACRO_STEP 1 99 0", false);   // TAP c
  handleConfigCommand("ADD_MACRO_STEP 5 3 2", false);    // REPEAT stepsBack 3, count 2
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 3");
  assert(macroLengths[0] == 4);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  unsigned long t = 1000;
  runMacroToEnd(t);
  assert(!macroRun.active);
  int presses = 0;
  std::string seq;
  for (int e : bleKeyboard.keyEvents) if (e > 0) { presses++; seq += (char)e; }
  assert(presses == 9);
  assert(seq == "abcabcabc");
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_macro_step_repeat_partial_slice_and_down_up) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);  // TAP x (nicht wiederholt)
  handleConfigCommand("ADD_MACRO_STEP 2 131 0", false);  // DOWN Cmd
  handleConfigCommand("ADD_MACRO_STEP 1 99 0", false);   // TAP c
  handleConfigCommand("ADD_MACRO_STEP 3 131 0", false);  // UP Cmd
  handleConfigCommand("ADD_MACRO_STEP 5 3 1", false);    // die letzten 3 Schritte einmal mehr
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  unsigned long t = 1000;
  runMacroToEnd(t);
  std::vector<int> expected = { 'x', -'x', 131, 'c', -'c', -131, 131, 'c', -'c', -131 };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_macro_step_repeat_validation) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  // Am Anfang gibt es nichts zu wiederholen
  handleConfigCommand("ADD_MACRO_STEP 5 1 1", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 5 1 1");
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  handleConfigCommand("ADD_MACRO_STEP 1 98 0", false);
  const char* bad[] = { "ADD_MACRO_STEP 5 3 1", "ADD_MACRO_STEP 5 0 1", "ADD_MACRO_STEP 5 32 1", "ADD_MACRO_STEP 5 1 0",
                        "ADD_MACRO_STEP 5 1 11", "ADD_MACRO_STEP 5 1 1 9" };
  for (const char* cmd : bad) {
    handleConfigCommand(cmd, false);
    assert(mockChar.value == std::string("ERR ARGS ") + cmd);
  }
  assert(macroLengths[0] == 2);
  handleConfigCommand("ADD_MACRO_STEP 5 2 10", false);
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 2");
  // Keine Schachtelung: der Ausschnitt darf keinen REPEAT enthalten
  handleConfigCommand("ADD_MACRO_STEP 5 1 2", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 5 1 2");
  handleConfigCommand("ADD_MACRO_STEP 5 3 2", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 5 3 2");
  assert(macroLengths[0] == 3);
  // DEBUG_MACRO_STEP führt REPEAT nicht aus
  handleConfigCommand("DEBUG_MACRO_STEP 5 1 1", false);
  assert(mockChar.value == "ERR ARGS DEBUG_MACRO_STEP 5 1 1");
}

TEST(test_macro_step_repeat_loop_restarts_with_held_key_repeat) {
  resetState();
  handleConfigCommand("ADD_MACRO 1", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);   // a
  handleConfigCommand("ADD_MACRO_STEP 1 98 0", false);   // b
  handleConfigCommand("ADD_MACRO_STEP 5 1 1", false);    // b noch einmal: jeder Durchlauf sendet "abb"
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  unsigned long t = 1000;
  for (int i = 0; i < 80; i++) { t += 5; runTicks(t); }
  std::string seq;
  for (int e : bleKeyboard.keyEvents) if (e > 0) seq += (char)e;
  // Der zweite Durchlauf beginnt mit dem Zähler neu: "abb" "abb" (ohne REPEAT-Schritt käme "abab")
  assert(seq.size() >= 6);
  assert(seq.substr(0, 6) == "abbabb");
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  for (int i = 0; i < 40; i++) { t += 5; runTicks(t); }
  assert(!macroRun.active && bleKeyboard.pressedKeys.empty());
}

TEST(test_macro_step_repeat_persists_in_nvs) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  handleConfigCommand("ADD_MACRO_STEP 5 1 3", false);
  handleConfigCommand("SAVE_MACROS", false);
  assert(mockChar.value == "OK SAVE_MACROS");
  // RAM leeren und aus dem NVS laden: der REPEAT-Schritt kommt unverändert zurück und läuft
  numMacros = 0;
  memset(macroLengths, 0, sizeof(macroLengths));
  memset(userMacros, 0, sizeof(userMacros));
  loadKeymapFromNVS();
  assert(numMacros == 1 && macroLengths[0] == 2);
  assert(userMacros[0][1].type == MACRO_STEP_REPEAT && userMacros[0][1].code == 1 && userMacros[0][1].ms == 3);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  unsigned long t = 1000;
  runMacroToEnd(t);
  std::string seq;
  for (int e : bleKeyboard.keyEvents) if (e > 0) seq += (char)e;
  assert(seq == "aaaa");
}

TEST(test_macro_step_repeat_skips_invalid_slice_from_nvs_or_codegen) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  handleConfigCommand("ADD_MACRO_STEP 5 1 3", false);
  // Ein ungültiger Ausschnitt (REPEAT zeigt vor den Anfang) wird beim Lauf übersprungen
  userMacros[0][1] = { MACRO_STEP_REPEAT, 5, 2 };
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  unsigned long t = 1000;
  runMacroToEnd(t);
  int presses = 0;
  for (int e : bleKeyboard.keyEvents) if (e > 0) presses++;
  assert(presses == 1 && !macroRun.active);
}

TEST(test_macro_step_repeat_two_repeats_and_pause_in_slice) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);   // a
  handleConfigCommand("ADD_MACRO_STEP 4 0 20", false);   // Pause 20 ms
  handleConfigCommand("ADD_MACRO_STEP 1 98 0", false);   // b
  handleConfigCommand("ADD_MACRO_STEP 5 2 1", false);    // Pause + b noch einmal
  handleConfigCommand("ADD_MACRO_STEP 1 99 0", false);   // c
  handleConfigCommand("ADD_MACRO_STEP 5 1 2", false);    // c noch zweimal (zweiter REPEAT mit eigenem Zähler)
  assert(macroLengths[0] == 6);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  unsigned long t = 1000;
  unsigned long start = t;
  runMacroToEnd(t);
  std::string seq;
  for (int e : bleKeyboard.keyEvents) if (e > 0) seq += (char)e;
  assert(seq == "abbccc");
  // Die Pause im Ausschnitt läuft bei jedem Durchlauf: zwei Pausen zu 20 ms
  assert(t - start >= 40);
  assert(bleKeyboard.pressedKeys.empty());
}

// Die Fälle in tests/macro_repeat_cases.json prüfen JS, server.py und die Firmware gleich
TEST(test_macro_step_repeat_shared_slice_cases) {
  std::ifstream f(std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/../../tests/macro_repeat_cases.json");
  assert(f.good());
  std::string line;
  int cases = 0;
  while (std::getline(f, line)) {
    size_t sp = line.find("\"steps\":[");
    if (sp == std::string::npos) continue;
    size_t end = line.find(']', sp);
    std::string list = line.substr(sp + 9, end - (sp + 9));
    bool expectValid = line.find("\"valid\":true") != std::string::npos;
    resetState();
    handleConfigCommand("ADD_MACRO", false);
    bool allOk = true;
    size_t pos = 0;
    while ((pos = list.find('"', pos)) != std::string::npos) {
      size_t close = list.find('"', pos + 1);
      std::string tok = list.substr(pos + 1, close - pos - 1);
      pos = close + 1;
      std::string cmd = tok == "t" ? "ADD_MACRO_STEP 1 97 0" : tok == "p" ? "ADD_MACRO_STEP 4 0 10" : "ADD_MACRO_STEP 5 " + tok.substr(2, tok.rfind(':') - 2) + " " + tok.substr(tok.rfind(':') + 1);
      handleConfigCommand(cmd.c_str(), false);
      if (mockChar.value.rfind("OK ADD_MACRO_STEP", 0) != 0) { allOk = false; break; }
    }
    assert(allOk == expectValid);
    cases++;
  }
  assert(cases >= 11);
}

TEST(test_macro_releases_held_codes_at_end_and_ignores_restart) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 2 129 0", false);   // DOWN Shift, ohne UP
  handleConfigCommand("ADD_MACRO_STEP 4 0 200", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;

  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1050);
  // Zweiter Druck während des Laufs: wird ignoriert, das Makro startet nicht neu
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1400);
  std::vector<int> expected = { 129, 'a', -'a', -129 };
  assert(bleKeyboard.keyEvents == expected);           // Shift wird am Ende losgelassen, nur ein Lauf
  assert(!macroRun.active);
  assert(bleKeyboard.pressedKeys.empty());

  // Nach dem Ende startet ein neuer Druck das Makro wieder
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1800);
  assert(bleKeyboard.keyEvents.size() == 8);
}

TEST(test_macro_as_hold_and_double_tap_action) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);   // TAP 'x'
  KEYMAP[0][2][1] = 'j';
  HOLDMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1300);                                       // Tapping-Term abgelaufen: Halten startet das Makro
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1400);
  std::vector<int> expected = { 'x', -'x' };
  assert(bleKeyboard.keyEvents == expected);           // kein Tap 'j'

  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);
  KEYMAP[0][2][4] = 'l';
  DTAPMAP[0][2][4] = ACT_MACRO_BASE + 0;
  tapKeyAt(2, 4, 1000, 1050);
  setMillis(1100);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  keyState[2][4] = false; onMatrixKeyChange(2, 4, false);
  runTicks(1600);
  assert(bleKeyboard.keyEvents == expected);           // Doppel-Tipp startet das Makro, kein 'l'
}

TEST(test_macro_unknown_or_empty_index_sends_nothing) {
  resetState();
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 3;                 // nicht belegt
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1100);
  handleConfigCommand("ADD_MACRO", false);              // leeres Makro 0
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1200);
  assert(bleKeyboard.keyEvents.empty());
  assert(!macroRun.active);
}

TEST(test_macro_cancel_paths_release_codes) {
  // CLEAR_MACROS beendet ein laufendes Makro und lässt seine Codes los
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 2 130 0", false);   // DOWN Alt
  handleConfigCommand("ADD_MACRO_STEP 4 0 1000", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1100);
  handleConfigCommand("CLEAR_MACROS", false);
  assert(mockChar.value == "OK CLEAR_MACROS");
  assert(!macroRun.active && numMacros == 0);
  std::vector<int> expected = { 130, -130 };
  assert(bleKeyboard.keyEvents == expected);
  runTicks(2200);
  assert(bleKeyboard.keyEvents == expected);           // kein 'a' mehr

  // Verbindungsverlust: das Makro endet ohne weitere Ereignisse
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  handleConfigCommand("ADD_MACRO_STEP 4 0 500", false);
  handleConfigCommand("ADD_MACRO_STEP 1 98 0", false);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1100);
  bleKeyboard.connected = false;
  runTicks(1200);
  assert(!macroRun.active);
  bleKeyboard.connected = true;
  runTicks(1800);
  expected = { 'a', -'a' };
  assert(bleKeyboard.keyEvents == expected);

  // Eine ausgelöste Combo beendet das Makro (releaseAll löst seine Codes)
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 2 129 0", false);
  handleConfigCommand("ADD_MACRO_STEP 4 0 1000", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  KEYMAP[0][3][1] = ACT_MACRO_BASE + 0;
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177", false);
  setMillis(1000);
  keyState[3][1] = true; onMatrixKeyChange(3, 1, true);
  keyState[3][1] = false; onMatrixKeyChange(3, 1, false);
  runTicks(1100);
  assert(macroRun.active);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  checkUserCombos();
  assert(!macroRun.active);
  assert(bleKeyboard.pressedKeys.empty());
  runTicks(2500);
  assert(countPresses('a') == 0);
}

TEST(test_macro_commands_validate_arguments) {
  resetState();
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 1 97 0");  // kein Makro vorhanden
  handleConfigCommand("ADD_MACRO", false);
  const char* bad[] = {
    "ADD_MACRO_STEP 1 0 0", "ADD_MACRO_STEP 1 256 0", "ADD_MACRO_STEP 1 97 5",
    "ADD_MACRO_STEP 4 0 0", "ADD_MACRO_STEP 4 0 5001", "ADD_MACRO_STEP 4 97 100",
    "ADD_MACRO_STEP 5 97 0", "ADD_MACRO_STEP 0 97 0", "ADD_MACRO_STEP 1 97 0 9", "ADD_MACRO_STEP 1 97",
  };
  for (const char* cmd : bad) {
    handleConfigCommand(cmd, false);
    assert(mockChar.value == std::string("ERR ARGS ") + cmd);
  }
  assert(macroLengths[0] == 0);
  handleConfigCommand("ADD_MACRO_STEP 4 0 5000", false);
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 0");
  for (int i = 1; i < MAX_MACRO_STEPS; i++) handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  assert(macroLengths[0] == MAX_MACRO_STEPS);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 1 97 0");  // max. 32 Schritte

  for (int i = 1; i < MAX_MACROS; i++) handleConfigCommand("ADD_MACRO", false);
  assert(mockChar.value == "OK ADD_MACRO 15");
  handleConfigCommand("ADD_MACRO", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO");                // max. 16 Makros

  // Combos unterstützen keine Makros
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 368", false);
  assert(mockChar.value == "ERR ARGS ADD_COMBO 2 1 2 2 0 368");
  assert(numCombos == 0);
}

TEST(test_macros_persist_compact_in_nvs) {
  resetState();
  addCopyPasteMacro();
  handleConfigCommand("ADD_MACRO", false);              // leeres Makro 1
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false); // Makro 2
  handleConfigCommand("SAVE_MACROS", false);
  assert(mockChar.value == "OK SAVE_MACROS");
  // Nur die belegten Schritte: 6 Schritte à 4 Byte, nicht das volle Array
  assert(preferences.getBytesLength("macros_data") == 6 * sizeof(MacroStep));
  assert(preferences.getBytesLength("macro_lens") == 3);

  // Neustart: RAM leer, NVS lädt die Makros
  numMacros = 0;
  for (int i = 0; i < MAX_MACROS; i++) macroLengths[i] = 0;
  userMacros[2][0] = { 0, 0, 0 };
  loadKeymapFromNVS();
  assert(numMacros == 3);
  assert(macroLengths[0] == 5 && macroLengths[1] == 0 && macroLengths[2] == 1);
  assert(userMacros[0][3].type == MACRO_STEP_PAUSE && userMacros[0][3].ms == 100);
  assert(userMacros[2][0].type == MACRO_STEP_TAP && userMacros[2][0].code == 120);

  // Defekte Daten (Länge passt nicht): die einkompilierten Makros bleiben
  Preferences::bytesStore["macros_data"].resize(5 * sizeof(MacroStep));
  numMacros = 1;
  macroLengths[0] = 1;
  macroLengths[2] = 0;
  loadKeymapFromNVS();
  assert(numMacros == 1 && macroLengths[0] == 1);

  // Leere Liste gespeichert: überschreibt die einkompilierten Makros
  handleConfigCommand("CLEAR_MACROS", false);
  handleConfigCommand("SAVE_MACROS", false);
  assert(mockChar.value == "OK SAVE_MACROS");
  assert(!preferences.isKey("macros_data") && !preferences.isKey("macro_lens"));
  numMacros = 2;
  macroLengths[0] = 1;
  loadKeymapFromNVS();
  assert(numMacros == 0);
}

TEST(test_app_flash_discards_stored_macros) {
  resetState();
  addCopyPasteMacro();
  handleConfigCommand("SAVE_MACROS", false);
  loadKeymapFromNVS();                                  // Fingerprint der aktuellen Defaults speichern
  testDefaultsId = 0xBEEF;                              // Flash aus der App mit einkompiliertem Makro
  numMacros = 1;
  macroLengths[0] = 1;
  userMacros[0][0] = { MACRO_STEP_TAP, 'z', 0 };
  loadKeymapFromNVS();
  assert(numMacros == 1 && macroLengths[0] == 1 && userMacros[0][0].code == 'z');
  assert(!preferences.isKey("num_macros") && !preferences.isKey("macros_data"));
}


// -----------------------------------------------------------------------------
// LOW-Sammellauf: Makro-Grenzfälle, Caps Word als Combo-Kandidat, gehaltene One-Shot-Tasten
// -----------------------------------------------------------------------------
TEST(test_macro_pause_as_last_step_keeps_macro_running) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);    // TAP 'a'
  handleConfigCommand("ADD_MACRO_STEP 4 0 300", false);   // PAUSE 300 ms am Ende
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1100);
  // Die Pause läuft noch: das Makro ist aktiv, ein neuer Druck startet nichts
  assert(macroRun.active);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  std::vector<int> expected = { 'a', -'a' };
  assert(bleKeyboard.keyEvents == expected);
  runTicks(1320);
  assert(!macroRun.active);                              // Pause abgelaufen
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  assert(bleKeyboard.keyEvents.size() == 3);             // neuer Lauf beginnt mit 'a'
}

TEST(test_running_macro_counts_as_activity) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 4 0 5000", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  lastActivityTime = 0;
  runTicks(6010);
  // Der Schritt nach der Pause setzt den Inaktivitäts-Timer zurück
  assert(lastActivityTime >= 6000);
}

TEST(test_save_macros_writes_count_last) {
  resetState();
  addCopyPasteMacro();
  handleConfigCommand("SAVE_MACROS", false);
  assert(mockChar.value == "OK SAVE_MACROS");
  assert(preferences.getUChar("num_macros", 0) == 1);
  // Neue Liste mit gleicher Anzahl und Länge (5 Schritte), aber das Schreiben der Daten scheitert
  handleConfigCommand("CLEAR_MACROS", false);
  handleConfigCommand("ADD_MACRO", false);
  for (int i = 0; i < 5; i++) handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);
  Preferences::failBytesKey = "macros_data";
  handleConfigCommand("SAVE_MACROS", false);
  assert(mockChar.value == "ERR NVS SAVE_MACROS");
  // Ohne num_macros lädt der Start die einkompilierten Makros statt einer Mischung aus alt und neu
  assert(!preferences.isKey("num_macros"));
  Preferences::failBytesKey.clear();
  numMacros = 1;
  macroLengths[0] = 1;
  userMacros[0][0] = { MACRO_STEP_TAP, 'z', 0 };
  loadKeymapFromNVS();
  // Ohne die Reihenfolge lüde der Start die alten Daten (DOWN Cmd) unter der alten Anzahl
  assert(numMacros == 1 && macroLengths[0] == 1 && userMacros[0][0].code == 'z');
}

TEST(test_macro_live_edit_stops_running_macro) {
  for (int variant = 0; variant < 2; variant++) {
    resetState();
    handleConfigCommand("ADD_MACRO", false);
    handleConfigCommand("ADD_MACRO_STEP 2 129 0", false); // DOWN Shift
    handleConfigCommand("ADD_MACRO_STEP 4 0 1000", false);
    handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
    KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
    setMillis(1000);
    keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
    runTicks(1100);
    assert(macroRun.active);
    handleConfigCommand(variant == 0 ? "ADD_MACRO" : "ADD_MACRO_STEP 1 98 0", false);
    assert(!macroRun.active);
    std::vector<int> expected = { 129, -129 };            // Shift losgelassen, kein 'a' und kein 'b'
    runTicks(2500);
    assert(bleKeyboard.keyEvents == expected);
  }
}

TEST(test_macros_invalid_nvs_shapes_are_ignored) {
  resetState();
  // macro_lens hat eine falsche Länge
  Preferences::uintStore["num_macros"] = 2;
  Preferences::bytesStore["macro_lens"] = { 1 };
  Preferences::bytesStore["macros_data"] = std::vector<uint8_t>(sizeof(MacroStep), 0);
  numMacros = 1; macroLengths[0] = 1; userMacros[0][0] = { MACRO_STEP_TAP, 'z', 0 };
  loadKeymapFromNVS();
  assert(numMacros == 1 && macroLengths[0] == 1 && userMacros[0][0].code == 'z');
  // Eine Länge über MAX_MACRO_STEPS
  Preferences::uintStore["num_macros"] = 1;
  Preferences::bytesStore["macro_lens"] = { MAX_MACRO_STEPS + 1 };
  Preferences::bytesStore["macros_data"] = std::vector<uint8_t>((MAX_MACRO_STEPS + 1) * sizeof(MacroStep), 0);
  loadKeymapFromNVS();
  assert(numMacros == 1 && macroLengths[0] == 1 && userMacros[0][0].code == 'z');
  // Mehr Makros als MAX_MACROS
  Preferences::uintStore["num_macros"] = MAX_MACROS + 1;
  loadKeymapFromNVS();
  assert(numMacros == 1);
}

// Dokumentierte Grenze: ein UP-Schritt löst den Modifier am Host, auch wenn der Nutzer ihn physisch hält
TEST(test_macro_up_releases_physically_held_modifier) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 3 129 0", false);   // UP Shift
  KEYMAP[0][3][0] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[3][0] = true; onMatrixKeyChange(3, 0, true);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  std::vector<int> expected = { KEY_LEFT_SHIFT, -KEY_LEFT_SHIFT };
  assert(bleKeyboard.keyEvents == expected);
  assert(bleKeyboard.pressedKeys.empty());
  assert(keySentToHost[3][0]);                            // die Taste gilt weiter als gehalten
}

TEST(test_macro_repeat_runs_multiple_passes_while_held) {
  resetState();
  addRepeatTapMacro(1);
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 0");
  assert(userMacroRepeat[0]);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1200);
  assert(macroRun.active && macroRun.repeat);
  assert(countEvents('x') >= 5);                          // mehrere Durchläufe
  assert(countEvents('x') == countEvents(-'x') || countEvents('x') == countEvents(-'x') + 1);
}

TEST(test_macro_repeat_stops_cleanly_on_release) {
  resetState();
  handleConfigCommand("ADD_MACRO 1", false);
  handleConfigCommand("ADD_MACRO_STEP 2 131 0", false);   // DOWN Cmd
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);   // TAP 'x'
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1008);                                         // Cmd gedrückt, 'x' offen
  assert(macroRun.active);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1010);
  assert(!macroRun.active);
  assert(bleKeyboard.pressedKeys.empty());                // alle Codes losgelassen
  size_t n = bleKeyboard.keyEvents.size();
  runTicks(1300);
  assert(bleKeyboard.keyEvents.size() == n);              // danach läuft nichts mehr
}

TEST(test_macro_without_repeat_flag_plays_single_pass) {
  resetState();
  addRepeatTapMacro(0);
  assert(!userMacroRepeat[0]);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1300);                                         // Taste bleibt gehalten
  assert(!macroRun.active);
  assert(countEvents('x') == 1 && countEvents(-'x') == 1);
  // ADD_MACRO ohne Argument = ein Durchlauf
  handleConfigCommand("ADD_MACRO", false);
  assert(!userMacroRepeat[1]);
}

TEST(test_macro_repeat_as_tap_of_hold_and_double_tap_key_plays_once) {
  // Mod-Tap: der Tipp löst erst beim Loslassen aus; die Taste ist dann nicht mehr gehalten, das Makro läuft einmal
  resetState();
  addRepeatTapMacro(1);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  HOLDMAP[0][2][1] = KEY_LEFT_SHIFT;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  advanceMillis(50);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1400);
  assert(!macroRun.active);
  assert(countEvents('x') == 1 && countEvents(-'x') == 1);

  // Doppel-Tipp: dieselbe Regel
  resetState();
  addRepeatTapMacro(1);
  KEYMAP[0][2][4] = 'l';
  DTAPMAP[0][2][4] = ACT_MACRO_BASE + 0;
  tapKeyAt(2, 4, 1000, 1050);
  setMillis(1100);
  keyState[2][4] = true; onMatrixKeyChange(2, 4, true);
  keyState[2][4] = false; onMatrixKeyChange(2, 4, false);
  runTicks(1600);
  assert(!macroRun.active);
  assert(countEvents('x') == 1 && countEvents(-'x') == 1);
}

TEST(test_macro_repeat_survives_layer_change_and_second_macro_key) {
  resetState();
  addRepeatTapMacro(1);
  handleConfigCommand("ADD_MACRO 0", false);
  handleConfigCommand("ADD_MACRO_STEP 1 121 0", false);   // Makro 1: TAP 'y'
  KEYMAP[0][2][2] = ACT_MACRO_BASE + 1;
  KEYMAP[0][3][0] = ACT_TG_BASE + 1;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1100);
  int before = countEvents('x');
  // Ebenenwechsel mitten im Lauf: die Taste bleibt gehalten, die Durchläufe gehen weiter
  keyState[3][0] = true; onMatrixKeyChange(3, 0, true);
  keyState[3][0] = false; onMatrixKeyChange(3, 0, false);
  // Zweite Makro-Taste während des Laufs: der Start entfällt, der Lauf bleibt ununterbrochen
  keyState[2][2] = true; onMatrixKeyChange(2, 2, true);
  keyState[2][2] = false; onMatrixKeyChange(2, 2, false);
  runTicks(1250);
  assert(macroRun.active && macroRun.repeat && macroRun.index == 0);
  assert(countEvents('x') > before && countEvents('y') == 0);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1260);
  assert(!macroRun.active && bleKeyboard.pressedKeys.empty());
}

TEST(test_macro_repeat_with_trailing_pause_restarts) {
  resetState();
  handleConfigCommand("ADD_MACRO 1", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);   // TAP 'x'
  handleConfigCommand("ADD_MACRO_STEP 4 0 20", false);    // PAUSE 20 ms als letzter Schritt
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1300);
  assert(macroRun.active && countEvents('x') >= 5);
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false);
  runTicks(1310);
  assert(!macroRun.active && bleKeyboard.pressedKeys.empty());
}

TEST(test_macro_repeat_stops_on_release_all_and_host_loss) {
  resetState();
  addRepeatTapMacro(1);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1050);
  assert(macroRun.active);
  stopMacro(false);                                       // RELEASE_ALL-Pfad
  bleKeyboard.releaseAll();
  size_t n = bleKeyboard.keyEvents.size();
  runTicks(1200);
  assert(!macroRun.active && bleKeyboard.keyEvents.size() == n);   // Taste noch gehalten, kein Neustart

  resetState();
  addRepeatTapMacro(1);
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  runTicks(1050);
  assert(macroRun.active);
  bleKeyboard.connected = false;                          // Host verloren
  runTicks(1060);
  assert(!macroRun.active);
}

TEST(test_macro_repeat_flag_args_and_nvs) {
  resetState();
  handleConfigCommand("ADD_MACRO 2", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO 2" && numMacros == 0);
  handleConfigCommand("ADD_MACRO 1 1", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO 1 1" && numMacros == 0);
  handleConfigCommand("ADD_MACRO 99999999999999999999", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO 99999999999999999999" && numMacros == 0);
  handleConfigCommand("ADD_MACRO 01", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO 01" && numMacros == 0);
  handleConfigCommand("ADD_MACRO 1", false);
  assert(mockChar.value == "OK ADD_MACRO 0");
  handleConfigCommand("ADD_MACRO 0", false);
  handleConfigCommand("ADD_MACRO 1", false);
  handleConfigCommand("SAVE_MACROS", false);
  assert(mockChar.value == "OK SAVE_MACROS");
  assert(preferences.getBytesLength("macro_rep") == 3);
  for (int i = 0; i < MAX_MACROS; i++) userMacroRepeat[i] = false;
  numMacros = 0;
  loadKeymapFromNVS();
  assert(numMacros == 3 && userMacroRepeat[0] && !userMacroRepeat[1] && userMacroRepeat[2]);
  // Ohne Schlüssel (älterer Stand): kein Makro wiederholt
  Preferences::bytesStore.erase("macro_rep");
  loadKeymapFromNVS();
  assert(numMacros == 3 && !userMacroRepeat[0] && !userMacroRepeat[2]);
  handleConfigCommand("CLEAR_MACROS", false);
  assert(!userMacroRepeat[0]);
}

TEST(test_invalid_macro_commands_keep_running_macro) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 4 0 1000", false);
  handleConfigCommand("ADD_MACRO_STEP 1 97 0", false);
  for (int i = 1; i < MAX_MACROS; i++) handleConfigCommand("ADD_MACRO", false);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true);
  assert(macroRun.active);
  handleConfigCommand("ADD_MACRO_STEP 1 0 0", false);     // ungültiger Code
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 1 0 0");
  handleConfigCommand("ADD_MACRO", false);                // Liste voll
  assert(mockChar.value == "ERR ARGS ADD_MACRO");
  assert(macroRun.active);
  runTicks(2100);
  assert(countPresses('a') == 1);                         // das Makro lief zu Ende
}

TEST(test_repeat_after_macro_plays_the_same_macro) {
  resetState();
  addCopyPasteMacro();
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  KEYMAP[0][2][2] = ACT_REPEAT;

  setMillis(1000);
  pressKey(2, 1);
  releaseKey(2, 1);
  runTicks(1200);
  std::vector<int> once = { 131, 'c', -'c', -131, 'v', -'v' };
  assert(bleKeyboard.keyEvents == once);

  bleKeyboard.keyEvents.clear();
  pressKey(2, 2);
  releaseKey(2, 2);
  runTicks(1400);
  assert(bleKeyboard.keyEvents == once);
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_leader_runs_key_pair_and_macro_actions) {
  resetState();
  leaderMapKeys();
  userKeyPairs[0] = { KEY_LEFT_SHIFT, '1' };
  numKeyPairs = 1;
  numMacros = 1;
  macroLengths[0] = 2;
  userMacros[0][0] = { MACRO_STEP_TAP, 'q', 0 };
  userMacros[0][1] = { MACRO_STEP_TAP, 'r', 0 };
  leaderAddSeq(ACT_KEY_PAIR_BASE + 0, { 'a' });
  leaderAddSeq(ACT_MACRO_BASE + 0, { 'b' });
  setMillis(1000);
  dmTap(0, 0);
  dmTap(2, 1);                                    // Paar: Shift + 1 als Tipp
  assert(std::count(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), '1') == 1);
  assert(bleKeyboard.pressedKeys.empty());
  bleKeyboard.pressHistory.clear();
  setMillis(1500);
  dmTap(0, 0);
  dmTap(2, 2);                                    // Makro q, r
  runTicks(1800);
  assert(std::count(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), 'q') == 1);
  assert(std::count(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), 'r') == 1);
  assert(std::count(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), 'a') == 0);
  assert(std::count(bleKeyboard.pressHistory.begin(), bleKeyboard.pressHistory.end(), 'b') == 0);
  assert(bleKeyboard.pressedKeys.empty() && !macroRun.active);
}

TEST(test_macros_accept_system_keys_as_steps) {
  resetState();
  // Consumer-Aktion: code 0, Aktion in ms
  assert(isValidMacroStep(MACRO_STEP_TAP, 0, ACT_MEDIA_MISSION_CONTROL));
  assert(isValidMacroStep(MACRO_STEP_DOWN, 0, ACT_MEDIA_BRIGHTNESS_UP));
  assert(isValidMacroStep(MACRO_STEP_UP, 0, ACT_MEDIA_LAUNCHPAD));
  assert(isValidMacroStep(MACRO_STEP_TAP, 0, ACT_MAC_GLOBE));
  assert(!isValidMacroStep(MACRO_STEP_TAP, 0, 0));
  assert(!isValidMacroStep(MACRO_STEP_TAP, 0, 0x12C));
  assert(!isValidMacroStep(MACRO_STEP_TAP, 0, ACT_MOUSE_LEFT));
  assert(!isValidMacroStep(MACRO_STEP_TAP, 97, ACT_MEDIA_LAUNCHPAD));  // Tastencode und Aktion nie zusammen
  assert(!isValidMacroStep(MACRO_STEP_PAUSE, 0, 0));
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 1 0 298", false); // TAP Mission Control
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 0");
  handleConfigCommand("ADD_MACRO_STEP 2 0 296", false); // DOWN Helligkeit +
  handleConfigCommand("ADD_MACRO_STEP 4 0 20", false);
  handleConfigCommand("ADD_MACRO_STEP 3 0 296", false); // UP Helligkeit +
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 3");
  handleConfigCommand("ADD_MACRO_STEP 1 0 300", false);
  assert(mockChar.value == "ERR ARGS ADD_MACRO_STEP 1 0 300");

  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  unsigned long t = 1000;
  for (int i = 0; i < 40; i++) { t += 10; setMillis(t); processDeferredKeys(t); }
  onMatrixKeyChange(2, 1, false);
  // TAP: Druck und Loslassen; DOWN/UP desgleichen; nichts bleibt gedrückt
  assert(bleKeyboard.pressedMediaKeys.empty());
  assert(bleKeyboard.pressedKeys.empty());
}

TEST(test_macro_stop_releases_held_system_key) {
  resetState();
  handleConfigCommand("ADD_MACRO", false);
  handleConfigCommand("ADD_MACRO_STEP 2 0 299", false); // DOWN Launchpad
  handleConfigCommand("ADD_MACRO_STEP 4 0 1000", false);
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(macroRun.active);
  assert(bleKeyboard.pressedMediaKeys.size() == 1 && bleKeyboard.pressedMediaKeys[0] == mediaBits(KEY_MEDIA_LAUNCHPAD));
  stopMacro(true);
  assert(bleKeyboard.pressedMediaKeys.empty());
}

TEST(test_key_lock_does_not_lock_layer_keys_itself_or_macros) {
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][1][0] = ACT_MO_1;
  KEYMAP[0][1][1] = ACT_KEY_LOCK;
  klTap(0, 0);
  pressKey(1, 0);                                         // Ebene: nicht gesperrt, die Vormerkung bleibt
  assert(getActiveLayer() == 1);
  releaseKey(1, 0);
  assert(getActiveLayer() == 0);                          // Ebene wieder gelöst
  klTap(1, 1);                                            // KEY_LOCK selbst sperrt sich nicht
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT;
  pressKey(2, 1);
  releaseKey(2, 1);
  assert(bleKeyboard.mouseButtons == MOUSE_BUTTON_LEFT);  // die Vormerkung galt noch für die nächste echte Eingabe
  // Makro: seine Schritte sind nicht gesperrt
  resetState();
  KEYMAP[0][0][0] = ACT_KEY_LOCK;
  KEYMAP[0][2][1] = ACT_MACRO_BASE;
  userMacros[0][0] = { MACRO_STEP_TAP, 'x', 0 };
  macroLengths[0] = 1;
  numMacros = 1;
  setMillis(1000);
  klTap(0, 0);
  pressKey(2, 1);
  releaseKey(2, 1);
  for (int i = 0; i < 6; i++) { setMillis(1000 + 50 * (i + 1)); macroTick(millis()); }
  assert(bleKeyboard.pressedKeys.empty());
}

#include "test_logic_main.h"
