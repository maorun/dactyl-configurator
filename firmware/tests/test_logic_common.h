#pragma once
// Shared mocks, state and helpers of the firmware logic tests (one binary per topic file).
// Test-only helpers may stay unused in a topic file.
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-variable"
#include "ArduinoMock.h"
#include <cassert>
#include <string>
#include <vector>
#include <iostream>
#include <fstream>
#include <iterator>

// Firmware-Definitionen, die DactylLogic.h von der einbindenden Übersetzungseinheit erwartet.
// Die getestete Logik selbst stammt unverändert aus firmware/dactyl_right/DactylLogic.h.
#define NUM_LAYERS 8
#define NUM_ROWS 6
#define NUM_COLS 7

#include "../dactyl_right/DactylCommon.h"
#include "../dactyl_right/DactylHostLeds.h"
#include "../dactyl_right/DactylBleRssi.h"

#define CONFIG_MODE_MAGIC 0xDAC7CF60UL
// Im Test änderbar, um einen Flash aus der App (ID != 0) zu simulieren
static uint32_t testDefaultsId = 0;
#define KEYMAP_DEFAULTS_ID testDefaultsId

static ComboRuntime comboRuntime[MAX_COMBOS];

static uint16_t KEYMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static uint16_t HOLDMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static uint16_t DTAPMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static uint16_t TAPTERMMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static uint16_t TTAPMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static uint16_t HOLDFLAVORMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static uint16_t QUICKTAPMAP[NUM_LAYERS][NUM_ROWS][NUM_COLS] = {{{0}}};
static String layerNames[NUM_LAYERS] = {
  "Base", "Nav & Pfeile", "Symbole", "Numpad",
  "Function", "Media", "Shortcuts", "Custom"
};
static bool momentaryLayers[NUM_LAYERS] = {false};
static bool toggleLayers[NUM_LAYERS] = {false};
static bool keyState[NUM_ROWS][NUM_COLS] = {{false}};
static uint16_t pressedAction[NUM_ROWS][NUM_COLS] = {{0}};
static unsigned long keyPressTime[NUM_ROWS][NUM_COLS] = {{0}};
static bool keySentToHost[NUM_ROWS][NUM_COLS] = {{false}};

static volatile bool isConfigMode = false;
static volatile bool enterConfigRequested = false;
static volatile bool exitConfigRequested = false;
static unsigned long lastActivityTime = 0;

static String deviceName = "Dactyl Keyboard";
static uint8_t debounceMs = 5;
static uint16_t comboTimeoutMs = 40;
static uint16_t tappingTermMs = 200;
static uint16_t quickTapMs = 0;
static uint16_t requirePriorIdleMs = 0;
static uint8_t chordalHold = 0;
static uint64_t chordalHoldExclusions = 0;
static uint8_t debounceMode = 0;
static uint8_t retroTap = 0;
static uint8_t numWordLayer = 1;
static uint8_t bootLayer = 0;
static uint8_t autoShift = 0;
static uint16_t autoShiftMs = 175;
static uint16_t leaderTimeoutMs = 1000;
static uint16_t oneShotTimeoutMs = 0;
static uint16_t layerTimeoutMs = 0;
static uint8_t layerLockTimeoutMinutes = 0;
static uint8_t autoMouseLayer = AUTO_MOUSE_LAYER_OFF;
static uint16_t mouseTimeoutMs = MOUSE_TIMEOUT_DEFAULT_MS;
static uint8_t mouseMaxStep = MOUSE_MAX_STEP_DEFAULT;
static uint16_t mouseAccelMs = MOUSE_ACCEL_DEFAULT_MS;
static uint8_t holdTapMode = 0;
static uint8_t triLayerRules[6] = {0, 0, 0, 0, 0, 0};
static uint8_t capsLedEnabled = 0;
static HostLedsState testHostLeds;
#define DEVICE_INFO_HOST_LEDS_BITS() testHostLeds.bits
static uint8_t numTriLayers = 0;
static uint32_t standbyTimeoutMinutes = 5;
static uint32_t deepSleepTimeoutMinutes = 60;

static uint8_t numCombos = 0;
static KeyCombo userCombos[MAX_COMBOS];

// Umlaut-Aktion (wie DactylCommon.h)
#define NUM_UMLAUT_ACTIONS   7
// One-Shot-Modifier und Caps Word (wie DactylCommon.h)
#define NUM_ONE_SHOT_ACTIONS 8

static uint8_t numKeyPairs = 0;
static uint8_t numAltRepeats = 0;
static AltRepeatPair userAltRepeats[MAX_ALT_REPEATS];
static KeyPair userKeyPairs[MAX_KEY_PAIRS];

static uint8_t numLeaderSeqs = 0;
static LeaderSeq userLeaderSeqs[MAX_LEADER_SEQS];

// Tasten-Überschreibungen (nur der Master, wie dactyl_right.ino)
#define DACTYL_KEY_OVERRIDES
// Dynamisches Makro (nur der Master, wie dactyl_right.ino)
#define DACTYL_DYNAMIC_MACRO
// BLE-Host-Slots (nur der Master, wie dactyl_right.ino)
#define DACTYL_BLE_HOST
#include "../dactyl_right/DactylKeyOverride.h"
static uint8_t numKeyOverrides = 0;
static KeyOverride userKeyOverrides[MAX_KEY_OVERRIDES];

static uint8_t numMacros = 0;
static uint8_t macroLengths[MAX_MACROS] = {0};
static bool userMacroRepeat[MAX_MACROS] = {false};
static MacroStep userMacros[MAX_MACROS][MAX_MACRO_STEPS];

static SemaphoreHandle_t configMutex = xSemaphoreCreateMutex();
static Preferences preferences;
static BLECharacteristic mockChar;
static BLECharacteristic* pConfigCharacteristic = &mockChar;
[[maybe_unused]] static BLECharacteristic* pOtaCharacteristic = &mockChar;
static BleKeyboard bleKeyboard("Dactyl Keyboard", "Dactyl DIY", 100);

void handleConfigCommand(String cmd, bool fromBle = false);
void sendConfigNotification(String msg, bool addDelay = false);

// Wie dactyl_right.ino: DEVICE_INFO meldet den Stand der linken Hälfte (splitLeftFwStatus)
static long testLeftFw = 0;
#define DEVICE_INFO_LEFT_FW() testLeftFw
// ... und die Link-Statistik (splitLeftLinkJson; das Format prüft test_split_hid.cpp)
static const char *testLeftLink = "{\"up\":1,\"ms\":1234,\"ever\":1,\"losses\":2,\"rx_dropped\":3,\"key_dropped\":4,\"rssi\":-61,\"rssi_min\":-70}";
#define DEVICE_INFO_LEFT_LINK(buf, size) snprintf(buf, size, "%s", testLeftLink)

// Wie dactyl_left.ino: GET_DIAG meldet Füllstand und Verluste der Sendewarteschlange der linken Hälfte
static uint32_t testSqMax = 0, testSqDrop = 0;
#define DIAG_SEND_QUEUE_MAX() testSqMax
#define DIAG_SEND_QUEUE_DROPPED() testSqDrop
static uint32_t testTxFail = 0, testTxRetry = 0, testTxOk = 0;
#define DIAG_SEND_TX_FAIL() testTxFail
#define DIAG_SEND_TX_RETRY() testTxRetry
#define DIAG_SEND_TX_OK() testTxOk

// Wie die Sketche: GET_DIAG meldet den NVS-Füllstand (false = kein Messwert)
static bool testNvsOk = true;
static uint32_t testNvsUsed = 120, testNvsFree = 480;
static bool testDiagNvsStats(uint32_t *u, uint32_t *f) { if (!testNvsOk) return false; *u = testNvsUsed; *f = testNvsFree; return true; }
#define DIAG_NVS_STATS(u, f) testDiagNvsStats(u, f)

// Wie dactyl_right.ino: TEST_MATRIX wird an die linke Hälfte weitergegeben (SPLIT_OP_MATRIX_TEST)
static std::vector<int> testMatrixForwardCalls;
#define MATRIX_TEST_FORWARD(on) testMatrixForwardCalls.push_back((on) ? 1 : 0)

// Repeat über beide Hälften: die Hooks rufen den Test ein, damit der Pfad zur anderen Hälfte prüfbar ist
static bool testRemoteTakesRepeat = false;
static std::vector<std::string> testRemoteCalls;
static int testRecorded = 0;
static int testPairReleases = 0;
static bool testRemotePress(uint8_t r, uint8_t c, bool alt) {
  if (!testRemoteTakesRepeat) return false;
  testRemoteCalls.push_back(std::string(alt ? "alt" : "press") + std::to_string(r) + std::to_string(c));
  return true;
}
static void testRemoteRelease(uint8_t r, uint8_t c) {
  testRemoteCalls.push_back("release" + std::to_string(r) + std::to_string(c));
}
#define REPEAT_REMOTE_PRESS(r, c, alt) testRemotePress(r, c, alt)
#define REPEAT_REMOTE_RELEASE(r, c) testRemoteRelease(r, c)
#define REPEAT_RECORDED() (testRecorded++)
#define REPEAT_RELEASE_HELD_PAIRS() (testPairReleases++)
// Wie dactyl_right.ino: der Treffer einer Hälften-Combo geht mit der linken Taste an die linke Hälfte (SPLIT_OP_COMBO_CONSUMED)
static std::vector<std::pair<int, int>> testComboConsumed;
#define COMBO_REMOTE_CONSUMED_SEND(r, c) testComboConsumed.push_back({(int)(r), (int)(c)})
#include "../dactyl_right/DactylLogic.h"

// =============================================================================
// Test registry: each TEST() registers itself in a list; main() (test_logic_main.h) runs the list.
// A new test needs no change to main().
// =============================================================================
struct RegisteredTest { const char *name; void (*fn)(); };
static std::vector<RegisteredTest> &testRegistry() {
  static std::vector<RegisteredTest> list;
  return list;
}
struct TestRegistrar {
  TestRegistrar(const char *name, void (*fn)()) { testRegistry().push_back({name, fn}); }
};
#define TEST(name) void name(); \
  static TestRegistrar registrar_##name(#name, name); \
  void name()

// Reset mock state before tests
void resetState() {
  comboRemoteClear();
  testComboConsumed.clear();
  swapClearAll();
  tapToggleReset();
  remoteMomentaryLayers = 0;
  oslArmed = remoteOslArmed = oslHeld = oslUsed = oslUsedToSend = remoteOslIgnore = 0;
  for (int l = 0; l < NUM_LAYERS; l++) { oslTerm[l] = 0; oslPressTime[l] = 0; oslTapEndMs[l] = 0; }
  remoteOslIgnoreMs = remoteOslRxMs = 0;
  for (int l = 0; l < NUM_LAYERS; l++) {
    momentaryLayers[l] = false;
    toggleLayers[l] = false;
    for (int r = 0; r < NUM_ROWS; r++) {
      for (int c = 0; c < NUM_COLS; c++) {
        KEYMAP[l][r][c] = 0;
        keyState[r][c] = false;
        pressedAction[r][c] = 0;
        keyPressTime[r][c] = 0;
        keySentToHost[r][c] = false;
      }
    }
  }
  for (int i = 0; i < MAX_COMBOS; i++) {
    comboRuntime[i].active = false;
    comboRuntime[i].lastReleaseTime = 0;
  }
  for (int l = 0; l < NUM_LAYERS; l++)
    for (int r = 0; r < NUM_ROWS; r++)
      for (int c = 0; c < NUM_COLS; c++) { HOLDMAP[l][r][c] = 0; DTAPMAP[l][r][c] = 0; TTAPMAP[l][r][c] = 0; TAPTERMMAP[l][r][c] = 0; HOLDFLAVORMAP[l][r][c] = 0; QUICKTAPMAP[l][r][c] = 0; }
  resetTapHold();
  resetMouseMove();
  resetDoubleTap();
  for (int r = 0; r < NUM_ROWS; r++) for (int c = 0; c < NUM_COLS; c++) capsWordBuffered[r][c] = false;
  numCombos = 0;
  for (int r = 0; r < NUM_ROWS; r++) for (int c = 0; c < NUM_COLS; c++) comboPressLayer1[r][c] = 0;
  numKeyPairs = 0;
  for (int i = 0; i < MAX_KEY_PAIRS; i++) userKeyPairs[i] = { 0, 0 };
  numAltRepeats = 0;
  for (int i = 0; i < MAX_ALT_REPEATS; i++) userAltRepeats[i] = { 0, 0 };
  numLeaderSeqs = 0;
  for (int i = 0; i < MAX_LEADER_SEQS; i++) userLeaderSeqs[i] = { { 0, 0, 0, 0 }, 0 };
  leaderTimeoutMs = 1000;
  oneShotTimeoutMs = 0;
  layerTimeoutMs = 0;
  layerLockTimeoutMinutes = 0;
  layerLockSeenSeq = 0;
  layerLockSeenMask = 0;
  layerLockStampMs = 0;
  autoMouseLayer = AUTO_MOUSE_LAYER_OFF;
  mouseTimeoutMs = MOUSE_TIMEOUT_DEFAULT_MS;
  mouseMaxStep = MOUSE_MAX_STEP_DEFAULT;
  mouseAccelMs = MOUSE_ACCEL_DEFAULT_MS;
  autoMouseOn = false;
  autoMouseLastMs = 0;
  autoMouseRemoteHeldHook = nullptr;
  layerLockedMask = 0;
  layerTimeoutSeenSeq = retroPressSeq;
  layerTimeoutSeenMask = 0;
  layerTimeoutStampMs = 0;
  oslSeenArmed = 0;
  oslArmedMs = 0;
  leaderReset();
  for (int r = 0; r < NUM_ROWS; r++) for (int c = 0; c < NUM_COLS; c++) leaderConsumed[r][c] = leaderBuffered[r][c] = false;
  numKeyOverrides = 0;
  for (int i = 0; i < MAX_KEY_OVERRIDES; i++) userKeyOverrides[i] = { 0, 0, 0, KEY_OVERRIDE_ALL_LAYERS };
  numMacros = 0;
  for (int i = 0; i < MAX_MACROS; i++) { macroLengths[i] = 0; userMacroRepeat[i] = false; }
  macroRun = {};
  debugMacroHeldCount = 0;
  bleKeyboard.dynMacro = DynamicMacro();
  lastRepeatAction = 0;
  testRemoteTakesRepeat = false;
  testRemoteCalls.clear();
  testRecorded = 0;
  testPairReleases = 0;
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++) { repeatResolved[r][c] = 0; repeatRemote[r][c] = false; }
  // Globale Settings und NVS-Mock zurücksetzen, damit Tests unabhängig von ihrer Reihenfolge sind
  comboTimeoutMs = 40;
  tappingTermMs = 200;
  quickTapMs = 0;
  requirePriorIdleMs = 0;
  chordalHold = 0;
  chordalHoldExclusions = 0;
  debounceMode = 0;
  retroTap = 0;
  numWordLayer = 1;
  bootLayer = 0;
  numWordActive = false;
  ttReset();
  autoShift = 0;
  autoShiftMs = 175;
  tapTermsCompiledIn = false;
  holdFlavorsCompiledIn = false;
  quickTapsCompiledIn = false;
  holdTapMode = 0;
  numTriLayers = 0;
  memset(triLayerRules, 0, sizeof(triLayerRules));
  capsLedEnabled = 0;
  testHostLeds = HostLedsState();
  debounceMs = 5;
  resetMatrixDebounce();
  standbyTimeoutMinutes = 5;
  deepSleepTimeoutMinutes = 60;
  deviceName = "Dactyl Keyboard";
  {
    const String defaultNames[NUM_LAYERS] = { "Base", "Nav & Pfeile", "Symbole", "Numpad", "Function", "Media", "Shortcuts", "Custom" };
    for (int l = 0; l < NUM_LAYERS; l++) layerNames[l] = defaultNames[l];
  }
  Preferences::strStore.clear();
  Preferences::uintStore.clear();
  Preferences::bytesStore.clear();
  testDefaultsId = 0;
  Preferences::failWrites = false;
  Preferences::failBytesKey.clear();
  Preferences::failBytesKeyOnce.clear();
  Preferences::failRemoveKey.clear();
  Preferences::failUCharKey.clear();
  _mock_mutex_busy = false;
  bleKeyboard.connected = true;
  bleKeyboard.writtenKeys.clear();
  bleKeyboard.pressHistory.clear();
  bleKeyboard.keyEvents.clear();
  bleKeyboard.oneShotEvents.clear();
  isConfigMode = false;
  enterConfigRequested = false;
  exitConfigRequested = false;
  mockChar.notifications.clear();
  Serial.clear();
  bleKeyboard.releaseAll();
  resetOtaState();
}

// -----------------------------------------------------------------------------
// Befehlstabelle (DactylConfigCommands.h): eindeutige Namen, BLE-Quellregel
// -----------------------------------------------------------------------------
// Vollständiger Befehlstext eines Tabelleneintrags: Präfix-Namen bekommen ein Argument.
static String configCommandTextForTest(const ConfigCommandEntry &e) {
  String text = e.name;
  if (e.match == CFG_MATCH_PREFIX && text.length() > 0 && text.charAt(text.length() - 1) == ' ') text += "0";
  return text;
}

// Config-Mode-Countdown: "CONFIG_LEFT:<s>" nur im Config-Modus (Eintritt, alle 15 s, nach OK-Antwort)
static int countCountdownLines(const std::vector<std::string> &n, std::string *last = nullptr) {
  int c = 0;
  for (const auto &m : n) if (m.rfind("CONFIG_LEFT:", 0) == 0) { c++; if (last) *last = m; }
  return c;
}

// -----------------------------------------------------------------------------
// Test 3a: Reines Matrix-Ereignis auch für Tasten ohne Aktion (Matrix-Test)
// -----------------------------------------------------------------------------
static size_t countOutput(const std::string& line) {
  size_t n = 0;
  for (const auto& l : Serial.outputLines) if (l == line) n++;
  return n;
}

static bool hasOutputPrefix(const std::string& prefix) {
  for (const auto& l : Serial.outputLines) if (l.rfind(prefix, 0) == 0) return true;
  return false;
}

static void pressKey(int r, int c, bool down) {
  keyState[r][c] = down;
  onMatrixKeyChange(r, c, down);
}

// -----------------------------------------------------------------------------
// Test 18: Keyboard-Report-Descriptor deckt alle gesendeten Usages ab (inkl. F13..F24)
// -----------------------------------------------------------------------------
// Liefert den Data-Wert des n-ten Vorkommens eines 1-Byte-Items im Keyboard-Collection-Abschnitt
// Liefert den Data-Wert des ersten 1-Byte-Items `prefix` im Key-Array der Keyboard-Collection.
// Das Key-Array beginnt semantisch mit REPORT_COUNT(6) (6 Scancodes) und endet mit dem INPUT-Item.
static int keyArrayDescriptorItem(uint8_t prefix) {
  bool inKeyArray = false;
  for (size_t i = 0; i + 1 < sizeof(_compositeReportDescriptor); i++) {
    uint8_t b = _compositeReportDescriptor[i];
    uint8_t data = _compositeReportDescriptor[i + 1];
    if (b == END_COLLECTION(0)) break; // Ende der Keyboard-Collection
    if (b == REPORT_COUNT(1) && data == 0x06) inKeyArray = true;
    else if (inKeyArray && b == prefix) return data;
    else if (inKeyArray && b == HIDINPUT(1)) break;
    if ((b & 0x03) == 1) i++; // 1-Byte-Item: Datenbyte überspringen
  }
  return -1;
}

// -----------------------------------------------------------------------------
// Doppel-Tipp (Tap-Dance): Hilfsfunktionen
// -----------------------------------------------------------------------------
static void tapKeyAt(uint8_t r, uint8_t c, unsigned long downAt, unsigned long upAt) {
  setMillis(downAt);
  keyState[r][c] = true;
  onMatrixKeyChange(r, c, true);
  setMillis(upAt);
  keyState[r][c] = false;
  onMatrixKeyChange(r, c, false);
}

static size_t countPresses(uint8_t key) {
  size_t n = 0;
  for (uint8_t k : bleKeyboard.pressHistory) if (k == key) n++;
  return n;
}

// -----------------------------------------------------------------------------
// Dreifach-Tipp-Aktion (TTAPMAP): drei schnelle Tipps senden nur die Dreifach-Tipp-Aktion
// -----------------------------------------------------------------------------
// J: Tap j, Doppel-Tipp Esc, Dreifach-Tipp Tab (SET_KTT wie SET_K ohne Bestätigung)
static void ttapSetup() {
  resetState();
  handleConfigCommand("SET_K 0 2 1 106 0 177", false);
  handleConfigCommand(("SET_KTT 0 2 1 " + std::to_string(KEY_TAB)).c_str(), false);
}

// -----------------------------------------------------------------------------
// Makros: nicht blockierende Folge aus TAP, DOWN, UP und PAUSE
// -----------------------------------------------------------------------------
// Ruft processDeferredKeys() in 1-ms-Schritten bis einschließlich untilMs auf (wie loop())
static void runTicks(unsigned long untilMs) {
  while (millis() < untilMs) {
    advanceMillis(1);
    processDeferredKeys(millis());
  }
}

// Makro 0 aus Befehlen: Cmd drücken, 'c' tippen, Cmd loslassen, 100 ms Pause, 'v' tippen
static void addCopyPasteMacro() {
  handleConfigCommand("ADD_MACRO", false);
  assert(mockChar.value == "OK ADD_MACRO 0");
  handleConfigCommand("ADD_MACRO_STEP 2 131 0", false);   // DOWN Cmd
  handleConfigCommand("ADD_MACRO_STEP 1 99 0", false);    // TAP 'c'
  handleConfigCommand("ADD_MACRO_STEP 3 131 0", false);   // UP Cmd
  handleConfigCommand("ADD_MACRO_STEP 4 0 100", false);   // PAUSE 100 ms
  handleConfigCommand("ADD_MACRO_STEP 1 118 0", false);   // TAP 'v'
  assert(mockChar.value == "OK ADD_MACRO_STEP 0 4");
  assert(numMacros == 1 && macroLengths[0] == 5);
}

// MACRO_STEP_REPEAT: ein Ausschnitt läuft count weitere Male, ohne zusätzliche Schritte im Speicher
static void runMacroToEnd(unsigned long &t) {
  for (int i = 0; i < 2000 && macroRun.active; i++) { t += 5; runTicks(t); }
}

// -----------------------------------------------------------------------------
// Makro wiederholen, solange die Taste gehalten wird (ADD_MACRO 1, userMacroRepeat)
// -----------------------------------------------------------------------------
static void addRepeatTapMacro(int repeat) {
  handleConfigCommand(repeat ? "ADD_MACRO 1" : "ADD_MACRO 0", false);
  handleConfigCommand("ADD_MACRO_STEP 1 120 0", false);   // TAP 'x'
  KEYMAP[0][2][1] = ACT_MACRO_BASE + 0;
}

static int countEvents(int ev) {
  int n = 0;
  for (int e : bleKeyboard.keyEvents) n += e == ev;
  return n;
}

// -----------------------------------------------------------------------------
// Repeat (ACT_REPEAT): die zuletzt ausgeführte Aktion noch einmal
// -----------------------------------------------------------------------------
static void pressKey(uint8_t r, uint8_t c) { keyState[r][c] = true; onMatrixKeyChange(r, c, true); }
static void releaseKey(uint8_t r, uint8_t c) { keyState[r][c] = false; onMatrixKeyChange(r, c, false); }


// Hold-Tap-Variante je Taste (HOLDFLAVORMAP, SET_KF): 0 = holdTapMode der Hälfte, 1..3 = fester Modus
// Rollen A down, B down, A up, B up: Modus 0 ergibt Ctrl + B, Permissive und Tap Preferred ergeben a, b.
static void holdFlavorRoll(uint8_t keyRow, uint8_t keyCol) {
  setMillis(1000);
  keyState[keyRow][keyCol] = true; onMatrixKeyChange(keyRow, keyCol, true, 1000);
  setMillis(1050);
  keyState[2][5] = true; onMatrixKeyChange(2, 5, true, 1050);
  setMillis(1080);
  keyState[keyRow][keyCol] = false; onMatrixKeyChange(keyRow, keyCol, false, 1080);
  setMillis(1120);
  keyState[2][5] = false; onMatrixKeyChange(2, 5, false, 1120);
}

// Quick-Tap-Term je Taste (QUICKTAPMAP, SET_KQ): 0 = Wert der Hälfte, 1 = aus, 10..500 = eigener Wert in ms
static void quickTapPerKeySetup() {
  resetState();
  quickTapMs = 150;
  KEYMAP[0][2][1] = ' ';  HOLDMAP[0][2][1] = KEY_LEFT_SHIFT;   // Space / Shift
  KEYMAP[0][2][2] = 'a';  HOLDMAP[0][2][2] = KEY_LEFT_CTRL;    // A / Ctrl
}

// =============================================================================
// PLAN 4: BLE OTA UPDATE TESTS
// =============================================================================

static const uint8_t OTA_TEST_PUB[32] = {
  0xe7,0xe4,0x4f,0xa1,0xd0,0x29,0xc1,0x28,0x4d,0xd8,0xf4,0x08,0xee,0xd0,0x2a,0xa9,
  0x66,0x8f,0xe3,0x38,0x5e,0xe5,0x4f,0xc1,0x47,0xf9,0x20,0x07,0xd3,0x16,0xf6,0x73
};
static const uint8_t OTA_TEST_SIG[64] = {
  0x3c,0x68,0xef,0x0f,0x05,0xb5,0x5d,0x56,0x0e,0xc9,0x44,0xe4,0xef,0x33,0xfe,0x7e,
  0xf9,0xe9,0x8b,0x43,0x8c,0xeb,0xa5,0x5f,0x22,0x3a,0x2a,0x4f,0x8f,0x2c,0x91,0xd2,
  0x3e,0x07,0x1a,0xd6,0xbb,0xa0,0x9f,0xce,0x4d,0x24,0xe9,0xd1,0x48,0x0a,0xb1,0x3a,
  0x48,0x8f,0x8d,0x73,0x21,0x82,0x45,0x1c,0x0c,0xc2,0x2c,0x2a,0xbc,0xfc,0x2e,0x0e
};
static const uint8_t OTA_TEST_MSG[] = {
  0x48,0x65,0x6c,0x6c,0x6f,0x20,0x4f,0x54,0x41,0x20,0x77,0x6f,0x72,0x6c,0x64,0x21,
  0x20,0x54,0x68,0x69,0x73,0x20,0x69,0x73,0x20,0x61,0x20,0x74,0x65,0x73,0x74,0x20,
  0x66,0x69,0x72,0x6d,0x77,0x61,0x72,0x65,0x20,0x62,0x69,0x6e,0x61,0x72,0x79,0x20,
  0x73,0x74,0x72,0x65,0x61,0x6d,0x2e
};
static const size_t OTA_TEST_MSG_LEN = 55;

static std::string hexEncode(const uint8_t *data, size_t len) {
  static const char hexChars[] = "0123456789abcdef";
  std::string s;
  s.reserve(len * 2);
  for (size_t i = 0; i < len; i++) {
    s.push_back(hexChars[(data[i] >> 4) & 0x0f]);
    s.push_back(hexChars[data[i] & 0x0f]);
  }
  return s;
}

#include "../dactyl_right/DactylOtaVerify.h"

// =============================================================================
// Host-LEDs (Num/Caps/Scroll Lock) und Caps-Lock-LED
// =============================================================================
static void feedLedReport(uint8_t b) { hostLedsOnReport(testHostLeds, &b, 1); }

// =============================================================================
// BLE-RSSI (BLE_RSSI:<dBm>) nur bei Mac-Verbindung, nur über USB-Serial
// =============================================================================
static BleRssiState testRssi;
static int rssiRequests = 0;
static bool fakeRssiRequest() { rssiRequests++; return true; }
static bool failingRssiRequest() { rssiRequests++; return false; }

// Das GAP-Ergebnis trifft im BLE-Task ein, bevor request() zurückkehrt
static bool instantRssiRequest() {
  rssiRequests++;
  bleRssiOnResult(testRssi, 0, -58);
  return true;
}

// -----------------------------------------------------------------------------
// Combos mit dritter Taste und eigenem Fenster (ADD_COMBO, NVS, GET_CONFIG)
// -----------------------------------------------------------------------------
static void setUpThreeKeyKeymap() {
  KEYMAP[0][2][1] = 'j';
  KEYMAP[0][2][2] = 'k';
  KEYMAP[0][2][3] = 'l';
}

// -----------------------------------------------------------------------------
// One-Shot-Ebene (OSL_0 .. OSL_7)
// -----------------------------------------------------------------------------
static void tapOsl(int r, int c) {
  setMillis(1000);
  pressKey(r, c, true);
  setMillis(1050);
  pressKey(r, c, false);
}

static void tapOslAt(int r, int c, unsigned long t) {
  setMillis(t);
  pressKey(r, c, true);
  setMillis(t + 30);
  pressKey(r, c, false);
}

// -----------------------------------------------------------------------------
// Alternate repeat (ACT_ALT_REPEAT): das Gegenteil der letzten Aktion
// -----------------------------------------------------------------------------
struct DefaultAltPair { uint16_t a, b; };
static const DefaultAltPair ALT_REPEAT_TABLE[] = {
  {KEY_LEFT_ARROW, KEY_RIGHT_ARROW}, {KEY_UP_ARROW, KEY_DOWN_ARROW}, {KEY_PAGE_UP, KEY_PAGE_DOWN},
  {KEY_HOME, KEY_END}, {KEY_BACKSPACE, KEY_DELETE}, {0x133, 0x134}, {0x122, 0x123}, {0x124, 0x125},
};

// Wie oft hat die Aktion den Host erreicht (Taste, Medientaste oder Scrollschritt)?
static size_t altRepeatOutputs(uint16_t a) {
  size_t n = 0;
  if (a == 0x133 || a == 0x134) {
    for (int8_t s : bleKeyboard.mouseScrolls) if (s == (a == 0x133 ? 1 : -1)) n++;
  } else if (a >= 0x120 && a <= 0x127) {
    static const MediaKeyReport *const MEDIA[] = {&KEY_MEDIA_PLAY_PAUSE, &KEY_MEDIA_MUTE, &KEY_MEDIA_VOLUME_UP,
      &KEY_MEDIA_VOLUME_DOWN, &KEY_MEDIA_NEXT_TRACK, &KEY_MEDIA_PREVIOUS_TRACK};
    uint16_t bits = mediaBits(*MEDIA[a - 0x120]);
    for (uint16_t m : bleKeyboard.writtenMediaKeys) if (m == bits) n++;
  } else {
    n = countPresses((uint8_t)a);
  }
  return n;
}


// -----------------------------------------------------------------------------
// Dynamisches Makro (DM_REC, DM_PLAY): Aufnahme im RAM des Masters
// -----------------------------------------------------------------------------
static void dmTap(uint8_t r, uint8_t c) { pressKey(r, c); releaseKey(r, c); }
static int dmSerialCount(const char *line) {
  int n = 0;
  for (const auto &l : Serial.outputLines) if (l == line) n++;
  return n;
}
static void dmMapKeys() {
  KEYMAP[0][0][0] = ACT_DM_REC;
  KEYMAP[0][0][1] = ACT_DM_PLAY;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
}


// -----------------------------------------------------------------------------
// Leader-Folgen (ACT_LEADER)
// -----------------------------------------------------------------------------
static void leaderMapKeys() {
  KEYMAP[0][0][0] = ACT_LEADER;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
  KEYMAP[0][2][3] = 'c';
}
static void leaderAddSeq(uint16_t action, std::initializer_list<uint8_t> keys) {
  LeaderSeq s = { { 0, 0, 0, 0 }, action };
  int i = 0;
  for (uint8_t k : keys) s.keys[i++] = k;
  userLeaderSeqs[numLeaderSeqs++] = s;
}
static int leaderWrites(uint8_t code) {
  return (int)std::count(bleKeyboard.writtenKeys.begin(), bleKeyboard.writtenKeys.end(), code);
}
static bool leaderNoOtherKeys() {
  return bleKeyboard.pressedKeys.empty() && bleKeyboard.pressHistory.empty();
}

// Auto Shift Zeichenklassen: Rückgabe = erstes gesendetes Zeichen nach langem Halten (0 = nichts)
static uint16_t autoShiftHeldChar(uint8_t mode, uint16_t key) {
  resetState();
  autoShift = mode;
  KEYMAP[0][2][1] = key;
  setMillis(1000);
  keyState[2][1] = true; onMatrixKeyChange(2, 1, true, 1000);
  setMillis(1200); processDeferredKeys(1200);
  uint16_t sent = bleKeyboard.pressHistory.empty() ? 0 : bleKeyboard.pressHistory[0];
  keyState[2][1] = false; onMatrixKeyChange(2, 1, false, 1300);
  return sent;
}


// -----------------------------------------------------------------------------
// HID-Reports: horizontales Scrollen (AC Pan) und macOS-Systemtasten (24-Bit-Consumer-Report)
// -----------------------------------------------------------------------------
// Liefert die Items ab dem Report-ID-Item `reportId` bis zum Ende der umgebenden Application-Collection
// (Mouse: einschließlich der Physical-Collection). Items werden mit Präfix und Datenbytes zurückgegeben.
static std::vector<uint8_t> descriptorSection(uint8_t reportId) {
  std::vector<uint8_t> out;
  const uint8_t *d = _compositeReportDescriptor;
  size_t n = sizeof(_compositeReportDescriptor);
  bool in = false;
  int depth = 0;
  for (size_t i = 0; i < n;) {
    uint8_t b = d[i];
    size_t len = (b & 0x03) == 3 ? 4 : (b & 0x03);
    if (b == REPORT_ID(1) && d[i + 1] == reportId) in = true;
    if (in && b == END_COLLECTION(0) && depth-- <= 0) break;
    if (b == COLLECTION(1) && in) depth++;
    if (in) out.insert(out.end(), d + i, d + i + 1 + len);
    i += 1 + len;
  }
  return out;
}

static bool containsBytes(const std::vector<uint8_t> &hay, std::initializer_list<uint8_t> needle) {
  return std::search(hay.begin(), hay.end(), needle.begin(), needle.end()) != hay.end();
}

// -----------------------------------------------------------------------------
// Key lock (ACT_KEY_LOCK)
// -----------------------------------------------------------------------------
static void klTap(uint8_t r, uint8_t c) { pressKey(r, c); releaseKey(r, c); }

// Swap hands (ACT_SWAP_HANDS): Halten spiegelt die Tastensuche, Tippen merkt vor, Doppel-Tippen rastet ein
static void shTap(uint8_t r, uint8_t c, unsigned long at) {
  setMillis(at);
  pressKey(r, c);
  setMillis(at + 20);
  releaseKey(r, c);
}

// Num Word (ACT_NUM_WORD): Tippen rastet numWordLayer ein; Ziffern, Zahlzeichen, Modifier und Ebenen-Tasten halten sie offen
static void nwSetup() {
  resetState();
  KEYMAP[0][5][0] = ACT_NUM_WORD;
  KEYMAP[1][2][1] = '1';
  KEYMAP[1][2][2] = '2';
  KEYMAP[1][2][3] = KEY_LEFT_SHIFT;
  KEYMAP[0][2][1] = 'a';
  KEYMAP[0][2][2] = 'b';
  KEYMAP[1][3][1] = '.';
}

// Tapping-Term-Tasten (ACT_TT_UP, ACT_TT_DOWN): Tipp ändert tappingTermMs im RAM, beide lange gehalten speichern im NVS
static void ttSetup() {
  resetState();
  KEYMAP[0][5][0] = ACT_TT_UP;
  KEYMAP[0][5][1] = ACT_TT_DOWN;
  tappingTermMs = 200;
}

// Keep-awake (ACT_KEEP_AWAKE): alle 60 s ein Mausschritt +1 / -1, Tastendruck startet die Frist neu, Standby und RELEASE_ALL beenden
static void keepAwakeSetup() {
  resetState();
  keepAwakeStop();
  KEYMAP[0][5][0] = ACT_KEEP_AWAKE;
  bleKeyboard.mouseMoves.clear();
}

static void keepAwakeToggleOn(unsigned long t) { setMillis(t); pressKey(5, 0, true); setMillis(t + 20); pressKey(5, 0, false); }

// Deep-sleep key (ACT_DEEP_SLEEP): Schlaf erst nach dem Loslassen aller Tasten, Config Mode verwirft die Anforderung
static bool anyHeldForTest() {
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++)
      if (keyState[r][c]) return true;
  return false;
}

// Aktive Modi (MODE_STATE): eine Zeile je Änderung, GET_INFO meldet erneut, nie über BLE
static int modeStateCount(const char *line) {
  int n = 0;
  for (const auto &l : Serial.outputLines) if (l == line) n++;
  return n;
}

static bool testRemoteMouseHeld = false;
static bool remoteMouseHeld() { return testRemoteMouseHeld; }

// -----------------------------------------------------------------------------
// Mausgeschwindigkeit je Hälfte: mouseMaxStep (4..64) und mouseAccelMs (20..300)
// -----------------------------------------------------------------------------
// Hält eine Bewegungstaste 200 ms und liefert den letzten gesendeten Schritt
static int mouseStepAfter200ms() {
  uint8_t keepMax = mouseMaxStep;
  uint16_t keepAccel = mouseAccelMs;
  resetState();
  mouseMaxStep = keepMax;
  mouseAccelMs = keepAccel;
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1200);
  assert(!bleKeyboard.mouseMoves.empty());
  return bleKeyboard.mouseMoves.back().first;
}


// -----------------------------------------------------------------------------
// Hälften-Combos (sideFlags, SPLIT_OP_COMBO_KEY): eine Taste links, eine Taste rechts
// -----------------------------------------------------------------------------
// Master: Taste 1 = linke Taste R2C1 ('a'), Taste 2 = eigene Taste R2C2 ('k'); beide Hälften speichern die Combo.
static void setUpBilateralMaster() {
  KEYMAP[0][2][2] = 'k';
  KEYMAP[0][3][3] = 'x';
  comboTimeoutMs = 40;
  handleConfigCommand("ADD_COMBO 2 1 2 2 0 177 255 255 255 0 1 0", false);   // links R2C1 + rechts R2C2 -> Esc
  assert(mockChar.value == "OK ADD_COMBO 0");
}

// -----------------------------------------------------------------------------
// Fuzz-Test (parserFuzz): zufällige Befehlszeilen im Config-Modus, feste Saat, ASan und UBSan über run_tests.sh
// -----------------------------------------------------------------------------
struct CfgFuzzRng {  // splitmix64
  uint64_t x;
  uint64_t next() {
    uint64_t z = (x += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
  }
  uint32_t below(uint32_t n) { return (uint32_t)(next() % n); }
};

static std::string cfgFuzzToken(CfgFuzzRng &r) {
  static const char *edge[] = {"0", "1", "2", "5", "6", "7", "8", "15", "16", "17", "31", "32", "33", "127", "128",
                               "255", "256", "1000", "65535", "65536", "-1", "-128", "-129", "2147483647",
                               "2147483648", "4294967295", "4294967296", "99999999999999999999", "", "x", "0x10",
                               "1e3", "+5", "--", "NaN", "\t", "%s%n", "[", "]", "{", "}", "\"", ",", ":"};
  switch (r.below(4)) {
    case 0: return edge[r.below(sizeof(edge) / sizeof(edge[0]))];
    case 1: return std::to_string((int)r.below(300) - 20);
    case 2: return std::to_string((long long)(int64_t)r.next());
    default: {
      std::string t;
      uint32_t n = r.below(12);
      for (uint32_t i = 0; i < n; i++) t += (char)(r.below(255) + 1); // alle Bytes außer NUL
      return t;
    }
  }
}
