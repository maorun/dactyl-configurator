/*
 * =============================================================================
 * Dactyl True-Wireless Split Keyboard — Linke Hand (Firmware)
 * Board: WEMOS LOLIN32 Lite (esp32:esp32:lolin32-lite, PartitionScheme=min_spiffs)
 * =============================================================================
 * Eigenständige Tastatur-Logik (DactylLogic.h): 8 Layer, Tap/Hold/Double-Tap, Combos, Key-Pairs, NVS.
 * Die aufgelösten HID-Operationen gehen per ESP-NOW an die rechte Hälfte (Master), die sie über ihre
 * BLE-HID-Verbindung an den Mac weitergibt. Ein Bluetooth-Gerät am Mac.
 *
 * Config Mode: R0C5 + R4C0 (500 ms) oder USB-Serial ENTER_CONFIG. Isolierter BLE-Server
 * "Dactyl Config L" ohne HID; Rückkehr per ESP.restart() oder nach 3 Min Inaktivität.
 */
#include "../dactyl_right/DactylKeycodes.h"
#include <esp_mac.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <nvs_flash.h>
#include <Preferences.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <BLESecurity.h>
#include "../dactyl_right/DactylHidDescriptor.h" // MOUSE_BUTTON_* (Masken wie am Master)
#include <esp_system.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <driver/gpio.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_ota_ops.h>

#define CONFIG_SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CONFIG_CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define CONFIG_MODE_MAGIC          0xDAC7CF60UL

#include "../dactyl_right/DactylMatrixConstants.h"

// DactylLogic.h definiert diese Funktionen erst nach ihrem ersten Aufruf in dieser Datei
bool matrixTestEnd();
void autoMouseStop();

// Gespiegelte Config-Combo: innen oben (R0C5) + außen unten (R4C0) aus DactylMatrixConstants.h
#define CONFIG_COMBO_R1 LEFT_CONFIG_COMBO_R1
#define CONFIG_COMBO_C1 LEFT_CONFIG_COMBO_C1
#define CONFIG_COMBO_R2 LEFT_CONFIG_COMBO_R2
#define CONFIG_COMBO_C2 LEFT_CONFIG_COMBO_C2
#define SWAP_THUMB_MIRROR SWAP_THUMB_MIRROR_LEFT
#define DEFAULT_DEVICE_NAME "Dactyl Links"
#define CONFIG_BLE_NAME "Dactyl Config L"
#define DEVICE_SIDE "L"

#include "../dactyl_right/DactylCommon.h"
#include "DactylLeftLogic.h"
#include "../dactyl_right/DactylSplitCrypto.h"
#include "DactylSplitKeyboard.h"

// Überlebt ESP.restart() im RTC-Slow-Memory, wird aber beim Kaltstart ignoriert
RTC_NOINIT_ATTR uint32_t rtcConfigModeMagic;
// Zähler der Board-Neustarts nach fehlgeschlagenem ESP-NOW-Start (espNowBootRetryAllowed)
RTC_NOINIT_ATTR uint32_t rtcEspNowBootRetry;

void handleConfigCommand(String cmd, bool fromBle = false);
void sendConfigNotification(String msg, bool addDelay = false);
BLECharacteristic *pConfigCharacteristic = nullptr;
BLECharacteristic *pOtaCharacteristic = nullptr;
volatile bool isConfigMode = false;
volatile bool isBleTransitioning = false;
volatile bool exitConfigRequested = false;
volatile bool enterConfigRequested = false;

#include "../dactyl_right/DactylConfigBleCallbacks.h"

// Sendewarteschlange zum Master und HID-Proxy mit der Schnittstelle von DactylBleComposite
static SplitSendQueue sendQueue;
DactylSplitKeyboard bleKeyboard(sendQueue);

// [[[START_SETTINGS]]]
String deviceName = DEFAULT_DEVICE_NAME;
uint8_t debounceMs = 5;
uint8_t debounceMode = 0;
uint16_t comboTimeoutMs = 40;
uint16_t tappingTermMs = 200;
uint16_t quickTapMs = 0;
uint16_t requirePriorIdleMs = 0;
uint8_t chordalHold = 0;
uint64_t chordalHoldExclusions = 0x0000000000000000ULL; // Bit (r * NUM_COLS + c): Taste von chordalHold ausgenommen (NVS "chordal_ex")
uint8_t retroTap = 0;
uint8_t numWordLayer = 1;
uint8_t bootLayer = 0;
uint8_t autoShift = 0;
uint16_t autoShiftMs = 175;
uint16_t leaderTimeoutMs = 1000;
uint16_t oneShotTimeoutMs = 0;
uint16_t layerTimeoutMs = 0;
uint8_t layerLockTimeoutMinutes = 0;
uint8_t autoMouseLayer = 255;
uint16_t mouseTimeoutMs = 500;
uint8_t mouseMaxStep = 16;
uint16_t mouseAccelMs = 80;
uint8_t holdTapMode = 0;
uint8_t triLayerRules[6] = { 0, 0, 0, 0, 0, 0 };
uint8_t numTriLayers = 0;
uint8_t capsLedEnabled = 0;
uint32_t standbyTimeoutMinutes = 5;    // Stufe 1: 5 Min bis Standby (gedrosselter Scan, CPU bleibt 240 MHz)
uint32_t deepSleepTimeoutMinutes = 60; // Stufe 2: 60 Min (1h) bis Deep Sleep (~10 µA)
// [[[END_SETTINGS]]]

// [[[START_COMBOS]]]
uint8_t numCombos = 0;
KeyCombo userCombos[MAX_COMBOS] = {
  { 0, 0, 0, 0, 0, 0 }
};
// [[[END_COMBOS]]]

// [[[START_KEY_PAIRS]]]
uint8_t numKeyPairs = 0;
KeyPair userKeyPairs[MAX_KEY_PAIRS] = {
  { 0, 0 }
};
// [[[END_KEY_PAIRS]]]

// Eigene Alternate-Repeat-Paare (ACT_ALT_REPEAT): key -> alt vor der festen Tabelle
// [[[START_ALT_REPEATS]]]
uint8_t numAltRepeats = 0;
AltRepeatPair userAltRepeats[MAX_ALT_REPEATS] = {
  { 0, 0 }
};
// [[[END_ALT_REPEATS]]]

// Leader-Folgen (ACT_LEADER): bis zu vier Tasten dieser Hälfte führen eine Aktion aus (DactylLeader.h)
// [[[START_LEADER]]]
uint8_t numLeaderSeqs = 0;
LeaderSeq userLeaderSeqs[MAX_LEADER_SEQS] = {
  { {0, 0, 0, 0}, 0 }
};
// [[[END_LEADER]]]

// [[[START_MACROS]]]
uint8_t numMacros = 0;
uint8_t macroLengths[MAX_MACROS] = { 0 };
bool userMacroRepeat[MAX_MACROS] = { false };
MacroStep userMacros[MAX_MACROS][MAX_MACRO_STEPS] = {
  { { 0, 0, 0 } }
};
// [[[END_MACROS]]]

unsigned long lastActivityTime = 0;
bool isStandby = false;

void exitConfigMode();
void enterConfigMode();
void checkUserCombos();
void serviceSendQueue();
void flushSendQueue(unsigned long maxMs);
void stopMacro(bool releaseKeys);
void resetMouseMove();
void oslClearAll();
void numWordReset();
void ttReset();
void deepSleepClear();
void comboRemoteClear();
void swapClearAll();
static void queueSplitLayerRelease();

// Im Gegensatz zur rechten Hälfte gibt es keinen macOS-HID-Bond: Config Mode startet per Soft-Reboot
// in einem isolierten BLE-Stack, Keyboard Mode nutzt kein BLE (nur ESP-NOW).
void enterConfigMode() {
  if (isConfigMode) return;
  isBleTransitioning = true;
  enterConfigRequested = false;

  stopMacro(false);
  resetMouseMove();
  oslClearAll();
  matrixTestEnd();
  bleKeyboard.releaseAll();
  queueSplitLayerRelease();
  Serial.println("\n=============================================");
  Serial.println("  [CONFIG MODE] AKTIVIERT -> Starte Config-BLE...");
  Serial.println("=============================================");
  sendConfigNotification("MODE:CONFIG");
  // RELEASE_ALL noch an den Master übertragen, bevor ESP-NOW mit dem Neustart endet
  flushSendQueue(300);

  rtcConfigModeMagic = CONFIG_MODE_MAGIC;
  Serial.println("[BLE] Starte isolierten Config-Mode-Stack...");
  Serial.flush();
  ESP.restart();
}

void exitConfigMode() {
  if (!isConfigMode) return;
  isBleTransitioning = true;
  isConfigMode = false;
  exitConfigRequested = false;
  rtcConfigModeMagic = 0;

  Serial.println("\n=============================================");
  Serial.println("  [CONFIG MODE] BEENDET -> Starte Tastatur neu");
  Serial.println("=============================================");
  sendConfigNotification("MODE:KEYBOARD");
  delay(120);

  BLEServer *pServer = BLEDevice::getServer();
  if (pServer) {
    pServer->getAdvertising()->stop();
    std::vector<uint16_t> peers;
    for (auto const& peer : pServer->getPeerDevices(false)) {
      peers.push_back(peer.first);
    }
    for (uint16_t id : peers) {
      pServer->disconnect(id);
    }
    for (int i = 0; i < 25 && pServer->getConnectedCount() > 0; i++) {
      delay(10);
    }
    delay(50);
  }
  Serial.println("[BLE] Starte Tastaturmodus neu...");
  Serial.flush();
  ESP.restart();
}

void applyLeftWakeWindow(bool standby);

// Der Standby drosselt nur den Matrix-Scan. Kein setCpuFrequencyMhz(): ein Taktwechsel bei laufendem
// Wi-Fi ließ jeden ESP-NOW-Versand scheitern, bis ESPNOW_RESTART griff (Tasten nach dem Aufwachen verloren).
void exitStandby() {
  if (isStandby) {
    isStandby = false;
    applyLeftWakeWindow(false);
    Serial.println("[POWER] Standby beendet -> normaler Matrix-Scan");
  }
}

void enterStandby() {
  if (!isStandby) {
    isStandby = true;
    swapClearAll();
    numWordReset();
    ttReset();         // Standby löst die Tapping-Term-Tasten
    deepSleepClear();  // Standby verwirft eine vorgemerkte Deep-sleep-Anforderung
    comboRemoteClear();  // Standby verwirft die gemeldeten Tasten der Hälften-Combos
    autoMouseStop();
    applyLeftWakeWindow(true);
    Serial.println("[POWER] Inaktivität erreicht -> Standby aktiv (gedrosselter Matrix-Scan, CPU bleibt 240 MHz)");
  }
}

void enterDeepSleep() {
  Serial.println("\n[POWER] Deep Sleep wird eingeleitet (Timeout, Partnerverlust, Master-Signal oder Deep-sleep-Taste)...");
  Serial.flush();
  matrixTestSet(false);

  // Alles lösen, was die linke Hälfte am Master gedrückt hält, und kurz auf die Zustellung warten
  stopMacro(false);
  oslClearAll();
  bleKeyboard.releaseAll();
  queueSplitLayerRelease();
  flushSendQueue(300);
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);

  // 1. Zeilen als OUTPUT HIGH halten (3.3V) - RTC-fähig per RTC-Driver, Nicht-RTC per digital pad hold
  for (int r = 0; r < NUM_ROWS; r++) {
    gpio_num_t pin = (gpio_num_t)LEFT_ROW_PINS[r];
    if (rtc_gpio_is_valid_gpio(pin)) {
      rtc_gpio_init(pin);
      rtc_gpio_set_direction(pin, RTC_GPIO_MODE_OUTPUT_ONLY);
      rtc_gpio_set_level(pin, 1);
      rtc_gpio_hold_en(pin);
    } else {
      pinMode(LEFT_ROW_PINS[r], OUTPUT);
      digitalWrite(LEFT_ROW_PINS[r], HIGH);
      gpio_hold_en(pin);
    }
  }
  gpio_deep_sleep_hold_en();

  // 2. Spalten als RTC-Eingänge mit PULLDOWN (0V). Tastendruck: Zeile HIGH -> Schalter -> Diode -> Spalte HIGH
  uint64_t ext1_mask = 0;
  for (int c = 0; c < NUM_COLS; c++) {
    gpio_num_t pin = (gpio_num_t)LEFT_COL_PINS[c];
    rtc_gpio_init(pin);
    rtc_gpio_set_direction(pin, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_en(pin);
    rtc_gpio_pullup_dis(pin);
    rtc_gpio_hold_en(pin);
    ext1_mask |= (1ULL << pin);
  }

  // 3. Ext1 Wakeup aktivieren (ANY_HIGH)
  esp_sleep_enable_ext1_wakeup(ext1_mask, ESP_EXT1_WAKEUP_ANY_HIGH);

  Serial.println("[POWER] Deep Sleep aktiv. Drücke eine beliebige Taste zum Aufwachen!");
  Serial.flush();

  esp_deep_sleep_start();
}

SemaphoreHandle_t configMutex = nullptr;

Preferences preferences;
// [[[START_LAYER_NAMES]]]
String layerNames[NUM_LAYERS] = {
  "Base", "Nav & Pfeile", "Symbole", "Numpad",
  "Function", "Media", "Shortcuts", "Custom"
};
// [[[END_LAYER_NAMES]]]

// QWERTZ-Basis-Belegung für die linke Hand. Spalten außen (C0) -> innen (C5), C6 nur Daumen.
// Wie rechts sind die Codes US-ASCII; macOS mit deutschem Layout bildet z. B. 'y' auf Z, 'z' auf Y ab.
// R4C5 existiert physisch nicht. Daumen (Row 5): C3 ganz links, C6 oben rechts, C5 oben mittig,
//   C4 rechts mittig, C1 unten rechts, C2 unten mittig; R5C0 existiert nicht.
// [[[START_KEYMAP]]]
uint16_t KEYMAP[NUM_LAYERS][6][7] = {
  // Layer 0 (Base)
  {
    { KEY_ESC         , '1'             , '2'             , '3'             , '4'             , '5'             , 0                },
    { KEY_TAB         , 'q'             , 'w'             , 'e'             , 'r'             , 't'             , 0                },
    { KEY_CAPS_LOCK   , 'a'             , 's'             , 'd'             , 'f'             , 'g'             , 0                },
    { KEY_LEFT_SHIFT  , 'y'             , 'x'             , 'c'             , 'v'             , 'b'             , 0                },
    { KEY_LEFT_CTRL   , '`'             , KEY_LEFT_ALT    , KEY_LEFT_GUI    , ACT_MO_1        , 0               , 0                },
    { 0               , KEY_BACKSPACE   , KEY_DELETE      , KEY_LEFT_CTRL   , ' '             , KEY_LEFT_GUI    , KEY_LEFT_ALT     }
  },

  // Layer 1 (Nav & Pfeile)
  {
    { ACT_TG_0        , KEY_F1          , KEY_F2          , KEY_F3          , KEY_F4          , KEY_F5          , 0                },
    { 0               , 0               , 0               , 0               , 0               , 0               , 0                },
    { 0               , 0               , 0               , 0               , 0               , 0               , 0                },
    { 0               , 0               , 0               , 0               , 0               , 0               , 0                },
    { 0               , 0               , 0               , 0               , 0               , 0               , 0                },
    { 0               , 0               , 0               , 0               , 0               , 0               , 0                }
  },

  // Layer 2..7: transparent (Fallback auf Layer 0)
  {}, {}, {}, {}, {}, {}
};
// [[[END_KEYMAP]]]

// Halte-Aktionen (Mod-Tap / Layer-Tap): 0 = keine, sonst Aktion beim Halten
// [[[START_HOLDMAP]]]
uint16_t HOLDMAP[NUM_LAYERS][6][7] = {};
// [[[END_HOLDMAP]]]

// Eigener Tapping-Term je Taste in ms (0 = Wert der Hälfte, sonst 100..500)
// [[[START_TAPTERMMAP]]]
uint16_t TAPTERMMAP[NUM_LAYERS][6][7] = {};
// [[[END_TAPTERMMAP]]]
// [[[START_HOLDFLAVORMAP]]]
uint16_t HOLDFLAVORMAP[NUM_LAYERS][6][7] = {};
// [[[END_HOLDFLAVORMAP]]]
// [[[START_QUICKTAPMAP]]]
uint16_t QUICKTAPMAP[NUM_LAYERS][6][7] = {};
// [[[END_QUICKTAPMAP]]]

// Doppel-Tipp-Aktionen (Tap-Dance): 0 = keine
// [[[START_DTAPMAP]]]
uint16_t DTAPMAP[NUM_LAYERS][6][7] = {};
// [[[END_DTAPMAP]]]
// [[[START_TTAPMAP]]]
uint16_t TTAPMAP[NUM_LAYERS][6][7] = {};
// [[[END_TTAPMAP]]]

// [[[START_DEFAULTS_ID]]]
#define KEYMAP_DEFAULTS_ID 0UL
// [[[END_DEFAULTS_ID]]]

bool keyState[6][7] = {false};
// Entprellter Zustand der Matrix. keyState folgt ihm erst, wenn die Änderung ausgeführt ist: Meldet der Master eine
// unentschiedene Mod-Tap-Taste (SPLIT_OP_HOLD_PENDING), hält leftDefer die Änderung kurz zurück.
bool rawKeyState[6][7] = {false};
uint16_t pressedAction[6][7] = {0};
unsigned long keyPressTime[6][7] = {0};
bool keySentToHost[6][7] = {false};
bool momentaryLayers[NUM_LAYERS] = {false};
bool toggleLayers[NUM_LAYERS] = {false};

// Makro-Schritte nur bei freiem Platz in der Sendewarteschlange (Reserve für die Tasten des Users)
#define MACRO_OUTPUT_READY() queueHasRoomForMacro(sendQueue)
// Repeat (auch ALT_REPEAT, code 4) über beide Hälften: die Repeat-Taste links meldet sich beim Master (SPLIT_OP_REPEAT), der entscheidet,
// welche Hälfte wiederholt. Der Master schickt die Wiederholung links als SPLIT_OP_REPEAT_RUN zurück.
bool leftRepeatRemotePress(uint8_t r, uint8_t c, bool alt);
void leftRepeatRemoteRelease(uint8_t r, uint8_t c);
void leftRepeatRecorded();
void leftRepeatReleaseHeldPairs();
#define REPEAT_REMOTE_PRESS(r, c, alt) leftRepeatRemotePress(r, c, alt)
#define REPEAT_REMOTE_RELEASE(r, c) leftRepeatRemoteRelease(r, c)
// Der Master muss wissen, dass links zuletzt eine Aktion aufgezeichnet hat (Repeat rechts)
#define REPEAT_RECORDED() leftRepeatRecorded()
#define REPEAT_RELEASE_HELD_PAIRS() leftRepeatReleaseHeldPairs()
// Doppel-Tipp-Zustand an den Master (SPLIT_OP_TAP_PENDING): TAP_PENDING 0 direkt hinter jedem nachgeholten Tipp
static SplitTapPendingReporter tapPendingReporter = {};
static void onDoubleTapFlushed();
#define DOUBLE_TAP_FLUSHED() onDoubleTapFlushed()
// Hälften-Combos: die linke Hälfte meldet dem Master ihre Taste (SPLIT_OP_COMBO_KEY) und erfährt den Treffer (SPLIT_OP_COMBO_CONSUMED)
#define DEVICE_IS_LEFT 1
static void queueComboKey(uint8_t r, uint8_t c, bool pressed, uint8_t layer, uint8_t refreshAge);
#define COMBO_REMOTE_KEY_SEND(r, c, pressed, layer, refreshAge) queueComboKey(r, c, pressed, layer, refreshAge)
// Diagnose (GET_DIAG): Füllstand und Verluste der Sendewarteschlange
#define DIAG_SEND_QUEUE_MAX() sendQueue.highWater
#define DIAG_SEND_QUEUE_DROPPED() sendQueue.dropped
#define DIAG_SEND_TX_FAIL() sendQueue.txFail
#define DIAG_SEND_TX_RETRY() sendQueue.txRetry
#define DIAG_SEND_TX_OK() sendQueue.txOk
// Diagnose (GET_DIAG): NVS-Füllstand in Einträgen à 32 Byte; false, wenn der Messwert fehlt
static bool diagNvsStats(uint32_t *used, uint32_t *freeEntries) {
  nvs_stats_t st = {};
  if (nvs_get_stats(NULL, &st) != ESP_OK) return false;
  *used = (uint32_t)st.used_entries;
  *freeEntries = (uint32_t)st.free_entries;
  return true;
}
#define DIAG_NVS_STATS(used, freeEntries) diagNvsStats(used, freeEntries)
#include "../dactyl_right/DactylLogic.h"

// COMBO_KEY gehört in die Reihenfolge der Warteschlange (kein Diagnose-Limit): ein verlorenes Loslassen hielte die Taste am Master
static void queueComboKey(uint8_t r, uint8_t c, bool pressed, uint8_t layer, uint8_t refreshAge) {
  if (isConfigMode || !bleKeyboard.isConnected()) return;
  SplitHidEvent ev = makeSplitHidEvent(SPLIT_OP_COMBO_KEY, splitComboKeyCode(r, c, pressed, layer, refreshAge));
  // Ein Loslassen geht nicht verloren: bei voller Warteschlange erst senden. Ein verlorener Druck kostet nur die Combo dieser Taste.
  if (pressed) queuePush(sendQueue, ev);
  else queuePushAfterDrain(sendQueue, ev, [] { flushSendQueue(150); });
}

static void onDoubleTapFlushed() {
  queueTapPendingIfChanged(sendQueue, tapPendingReporter, !isConfigMode && bleKeyboard.isConnected(),
                           anyDoubleTapWaiting());
}
#include "../dactyl_right/DactylConfigBle.h"

// -----------------------------------------------------------------------------
// ESP-NOW-Sender
// -----------------------------------------------------------------------------
static bool espNowReady = false;
static SplitWakeWindowState leftWakeWindow = {};

void applyLeftWakeWindow(bool standby) {
  splitWakeWindowUpdateIfNeeded(leftWakeWindow, espNowReady && !isConfigMode, standby, [](uint16_t windowMs) {
    return esp_now_set_wake_window(windowMs) == ESP_OK;
  });
}
static uint32_t droppedReported = 0;
// Von der Warteschlangen-Grenze verworfene Diagnose-Ereignisse (Live-Monitor am Master)
static uint32_t diagDropped = 0;
static uint32_t diagDroppedReported = 0;
// Empfangs-Callback für ACTIVITY registriert (STATUS-Feld ActivityRx)
static bool activityRxReady = false;
static EspNowRestartGuard restartGuard;
#define HEARTBEAT_INTERVAL_MS 1000
// Zähler für queueHeartbeat; setupEspNow setzt ihn zurück, damit der Stand gleich nach dem Start ankommt
static uint8_t heartbeatCounter = 0;

// Vom Sende-Callback (Wi-Fi-Task) geschrieben, in loop() gelesen. Der Callback schreibt zuerst
// den Status und danach die Nummer; loop() liest in umgekehrter Reihenfolge.
static volatile bool lastSendOk = false;
static volatile uint32_t callbackSeq = 0;

// Vom Empfangs-Callback (Wi-Fi-Task) gesetzt: Am Master wurde getippt (SPLIT_OP_ACTIVITY)
static volatile bool masterActivityReceived = false;
// Vom Empfangs-Callback gesetzt: Am Master wurde eine Mod-Tap-Taste gedrückt (HOLD_PENDING 1), Zeit des Pakets.
// Hold nur nach einer Tipp-Pause: das ist der einzige Druck des Masters, den die linke Hälfte sieht (ACTIVITY ist gedrosselt).
static MasterPriorPress masterPriorPress = {};
// Vom Empfangs-Callback gesetzt: Der Master geht in den Deep Sleep (SPLIT_OP_SLEEP)
static volatile bool masterSleepRequested = false;
static SplitDisconnectedSleep leftDisconnectedSleep = {};
// Vom Empfangs-Callback gesetzt: Der Master hält eine Taste zurück, bis der wartende Einzel-Tipp gesendet ist
// (SPLIT_OP_TAP_FLUSH); der Melder schickt danach TAP_PENDING 0
static volatile bool masterTapFlushRequested = false;
// Mod-Tap über beide Hälften (SPLIT_OP_HOLD_PENDING / SPLIT_OP_HOLD_RESOLVE): der Master meldet eine unentschiedene
// Mod-Tap-Taste (Empfangs-Callback), HOLD_RESOLVE des Masters entscheidet die offenen Tasten links als Halten
static MasterHoldState masterHold = {};
static volatile bool masterHoldResolveRequested = false;
// Eigene offene Mod-Tap-Tasten an den Master melden, links hält eigene Änderungen zurück, solange der Master wartet
static SplitHoldReporter holdReporter = {};
static SplitLocalDefer leftDefer = {};
// REPEAT_RUN des Masters in Reihenfolge (nicht "neuestes gewinnt" wie der Layer-Zustand): Drücken und Loslassen
// dürfen nicht verschwinden. Der Empfangs-Callback schreibt, loop() liest (SPSC-Ring).
static SplitRxQueue masterRepeatRing;
static SplitRepeatRun masterRepeatRun = {};
// COMBO_CONSUMED des Masters in Reihenfolge (Treffer einer Hälften-Combo); der Empfangs-Callback schreibt, loop() liest
static SplitRxQueue masterComboRing;
// Repeat-Taste links: Nummern je Taste und die Notiz an den Master (DactylLeftLogic.h, getestet)
static LeftRepeatLink leftRepeatLink = {};

bool leftRepeatRemotePress(uint8_t r, uint8_t c, bool alt) {
  return leftRepeatPress(leftRepeatLink, sendQueue, r, c, alt);
}

void leftRepeatRemoteRelease(uint8_t r, uint8_t c) {
  leftRepeatRelease(leftRepeatLink, sendQueue, r, c, []() { flushSendQueue(50); });
}

// Notiz an den Master: links hat zuletzt eine Aktion aufgezeichnet. Sie wird vorgemerkt und gesendet, sobald die
// Warteschlange Platz hat (serviceRepeatNote in loop())
void leftRepeatRecorded() {
  leftRepeatNoteRecorded(leftRepeatLink);
}

// Layer-Abgleich mit dem Master (SPLIT_OP_LAYER_STATE): Briefkasten vom Empfangs-Callback, Sendezustand
// und die MO-Ebenen des Masters mit Verfall
static SplitLayerMailbox masterLayerMailbox = {};
static uint32_t masterLayerSeen = 0;
static SplitLayerSync splitLayerSync;
static SplitRemoteLayers splitRemoteLayers;
// One-Shot-Ebenen (SPLIT_OP_OSL): Briefkasten vom Empfangs-Callback (ein 16-Bit-Wert, das neueste Paket gilt) und Sendezustand
// Ein 32-Bit-Wort (Bit 16 = Paket wartet, Bits 0..15 = code): der Wi-Fi-Task schreibt, loop() holt es atomar
static uint32_t masterOslWord = 0;
static SplitOslSync splitOslSync;
// Mauspräzision (SPLIT_OP_MOUSE_SPEED): Briefkasten wie bei OSL (Bit 16 = Paket wartet, Bits 0..15 = code)
static uint32_t masterMouseSpeedWord = 0;
static SplitMouseSpeedSync splitMouseSpeedSync;

static void onEspNowSent(const esp_now_send_info_t *info, esp_now_send_status_t status) {
  (void)info;
  lastSendOk = (status == ESP_NOW_SEND_SUCCESS);
  callbackSeq = callbackSeq + 1;
}

// Läuft auf dem Wi-Fi-Task: nur prüfen und vormerken; loop() setzt den Inaktivitäts-Timer zurück
// und übernimmt den Layer-Zustand
static void onEspNowRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  SplitHidEvent ev;
  if (info == nullptr || !parseSplitMasterPacket(info->src_addr, data, len, ev)) return;
  if (ev.op == SPLIT_OP_COMBO_CONSUMED) { splitRxPush(masterComboRing, ev); return; }
  if (ev.op == SPLIT_OP_ACTIVITY) masterActivityReceived = true;
  else if (ev.op == SPLIT_OP_SLEEP) { masterSleepRequested = true; matrixTestSet(false); }
  else if (ev.op == SPLIT_OP_MATRIX_TEST) { if (!matrixTestUsb) matrixTestSet(ev.code != 0); }   // Master schaltet den Test; ein USB-Lauf an dieser Hälfte bleibt
  else if (ev.op == SPLIT_OP_MASTER_PRESS) masterPriorPressNote(masterPriorPress, millis());
  else if (ev.op == SPLIT_OP_TAP_FLUSH) masterTapFlushRequested = true;
  else if (ev.op == SPLIT_OP_HOLD_PENDING) {
    unsigned long nowMs = millis();
    if (ev.code != 0) masterPriorPressNote(masterPriorPress, nowMs);
    masterHoldNote(masterHold, ev.code != 0, nowMs);
  }
  else if (ev.op == SPLIT_OP_HOLD_RESOLVE) masterHoldResolveRequested = true;
  else if (ev.op == SPLIT_OP_REPEAT_RUN) splitRxPush(masterRepeatRing, ev);
  else if (ev.op == SPLIT_OP_OSL) __atomic_store_n(&masterOslWord, 0x10000u | ev.code, __ATOMIC_RELEASE);
  else if (ev.op == SPLIT_OP_MOUSE_SPEED) __atomic_store_n(&masterMouseSpeedWord, 0x10000u | ev.code, __ATOMIC_RELEASE);
  else splitLayerMailboxPut(masterLayerMailbox, ev);
}

// Vom Master gestartete Wiederholung der letzten Aktion dieser Hälfte. Läuft unter configMutex im Scan.
struct LeftRepeatEnv {
  uint16_t lastAction() { return lastRepeatAction; }
  uint16_t altAction(uint16_t a) { return altRepeatResolve(a); }
  void press(uint16_t a) { repeatPress(a); }
  void release(uint16_t a) { repeatRelease(a); }
};

static void processMasterRepeat() {
  LeftRepeatEnv env;
  unsigned long now = millis();
  SplitHidEvent ev;
  while (splitRxPop(masterRepeatRing, ev)) splitRepeatLeftRunEvent(masterRepeatRun, ev, now, env);
  // Ohne Auffrischung des Masters endet der Lauf (verlorenes Loslassen, Master aus)
  splitRepeatLeftRunTick(masterRepeatRun, now, env);
}

// Vor einer Änderung der Paar-Tabelle: ein Paar lösen, das eine Wiederholung des Masters hält
void leftRepeatReleaseHeldPairs() {
  if (masterRepeatRun.action && isKeyPairAction(masterRepeatRun.action)) {
    repeatRelease(masterRepeatRun.action);
    masterRepeatRun.action = 0;
    masterRepeatRun.active = false;
  }
}

// Eine Matrix-Änderung dieser Hälfte ausführen. Die Ebene vor der Aktion steht im Live-Monitor-Ereignis: ein MO/TG
// auf dieser Taste wechselt sie erst. now = Scan-Zeit (Tapping-Term und Combo-Fenster beim Ausführen).
static void applyLeftKeyChange(uint8_t r, uint8_t c, bool pressed, unsigned long atMs) {
  keyState[r][c] = pressed;
  uint8_t layer = getActiveLayer();
  onMatrixKeyChange(r, c, pressed, atMs);
  // Matrix-Position für den Live-Monitor am Master, nach den HID-Ereignissen dieser Taste
  queueKeyEventDiagnostic(sendQueue, bleKeyboard.isConnected(), makeSplitHidEvent(SPLIT_OP_KEY_EVENT,
    splitKeyEventCode(r, c, pressed, layer)), diagDropped);
}

// Der Master hält eine Mod-Tap-Taste unentschieden: die eigene Änderung wartet auf seine Entscheidung
static bool masterHoldNow() {
  return !isConfigMode && bleKeyboard.isConnected() && masterHoldPending(masterHold, millis());
}

// Layer-Zustand des Masters übernehmen: seine MO-Ebenen immer, seine Toggles ohne offenes eigenes SET
// (DactylSplitHid.h). Ohne Paket verfallen seine MO-Ebenen.
static void processMasterLayerState(unsigned long timeoutMs = SPLIT_LAYER_REMOTE_TIMEOUT_MS) {
  unsigned long now = millis();
  SplitHidEvent ev;
  if (splitLayerMailboxTake(masterLayerMailbox, masterLayerSeen, ev)) {
    bool adopt = splitLayerLeftReceive(splitLayerSync, splitRemoteLayers, ev, now);
    applyRemoteLayerState(splitLayerMomentary(ev), adopt, splitLayerToggles(ev));
  }
  if (splitRemoteLayersExpire(splitRemoteLayers, now, timeoutMs)) applyRemoteLayerState(0, false, 0);
  // One-Shot-Ebenen des Masters: verbrauchte Vormerkungen dieser Hälfte zuerst, dann sein Stand; ohne Paket verfällt er
  uint32_t oslWord = __atomic_exchange_n(&masterOslWord, 0u, __ATOMIC_ACQUIRE);
  if (oslWord & 0x10000u) {
    SplitHidEvent oslEv = makeSplitHidEvent(SPLIT_OP_OSL, (uint16_t)(oslWord & 0xFFFFu));
    applyRemoteOslUsed(splitOslUsed(oslEv));
    applyRemoteOslState(splitOslArmed(oslEv), now);
  }
  oslExpireRemote(now);
  // Mauspräzision des Masters: das neueste Paket gilt, ohne Paket verfällt es in effectiveMouseSpeed
  uint32_t speedWord = __atomic_exchange_n(&masterMouseSpeedWord, 0u, __ATOMIC_ACQUIRE);
  if (speedWord & 0x10000u) applyRemoteMouseSpeed((uint8_t)(speedWord & 3u), now);
}

// Eigenen Layer-Zustand an den Master: Änderungen sofort, das Auffrischen nur bis zur halben Warteschlange
// (wie Diagnose-Ereignisse), damit es beim schnellen Tippen nicht ausbleibt und der Master eine gehaltene
// MO-Ebene nicht verfallen lässt. Eine volle Warteschlange stellt den Stand wieder her: der nächste
// Durchlauf sendet neu.
static void queueSplitLayerStateIfDue(unsigned long refreshIntervalMs = SPLIT_LAYER_REFRESH_MS) {
  splitLayerSendIfDue(splitLayerSync, localMomentaryLayerMask(), toggleLayerMask(), false, millis(),
                      sendQueue.count < SPLIT_DIAG_QUEUE_LIMIT,
                      [](const SplitHidEvent &ev) { return queuePush(sendQueue, ev); },
                      refreshIntervalMs);
  // Eigene vorgemerkte One-Shot-Ebenen und die verbrauchten des Masters
  splitOslSendIfDue(splitOslSync, oslArmed, oslUsedToSend, millis(), bleKeyboard.isConnected(),
                    [](const SplitHidEvent &ev) { return queuePush(sendQueue, ev); }, refreshIntervalMs);
  // Eigene gehaltene MOUSE_SLOW / MOUSE_FAST
  splitMouseSpeedSendIfDue(splitMouseSpeedSync, localMouseSpeedMask(), millis(), bleKeyboard.isConnected(),
                           [](const SplitHidEvent &ev) { return queuePush(sendQueue, ev); }, refreshIntervalMs);
}

// Vor Config Mode und Deep Sleep: eigene MO-Ebenen am Master lösen (sonst erst nach dem Verfall). Eine
// volle Warteschlange wird vorher geleert; gelingt auch das nicht, verfallen die Ebenen am Master nach 3 s.
static void queueSplitLayerRelease() {
  queuePushAfterDrain(sendQueue, splitLayerReleaseEvent(splitLayerSync, toggleLayerMask(), false),
                      [] { flushSendQueue(150); });
}

static bool anyLeftKeyHeld() {
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (keyState[r][c] || rawKeyState[r][c]) return true;
    }
  }
  return false;
}

static bool setupEspNow() {
  // Erst nach erfolgreicher Registrierung wieder true (auch nach restartEspNow)
  activityRxReady = false;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(SPLIT_ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_max_tx_power(SPLIT_ESPNOW_TX_POWER);
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
  esp_wifi_connectionless_module_set_wake_interval(SPLIT_ESPNOW_WAKE_INTERVAL_MS);

  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  Serial.printf("Wi-Fi-STA-MAC: %02X:%02X:%02X:%02X:%02X:%02X (Soll 2E:BC:BB:81:61:B0)\n",
    mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERR ESPNOW_INIT");
    return false;
  }
  // Vor der Registrierung des Empfangs-Callbacks: danach schreibt der Wi-Fi-Task in den Ring
  splitRxReset(masterRepeatRing);
  splitRxReset(masterComboRing);
  masterRepeatRun = {};
  esp_now_register_send_cb(onEspNowSent);
  // Layer-Zustand sofort neu melden. Nach restartEspNow bleibt ein offenes SET offen (eigener Toggle aus
  // dem Ausfall); nach Start und Aufwachen ist der Zustand leer (setup). Fremde MO-Ebenen gelten erst nach Empfang.
  splitLayerLeftRestart(splitLayerSync, splitRemoteLayers, masterLayerMailbox, masterLayerSeen, millis());
  // Nach einem Neustart des Funks gelten keine Vormerkungen mehr (die RELEASE_ALL-Bestätigung löscht sie am Master)
  __atomic_store_n(&masterOslWord, 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&masterMouseSpeedWord, 0u, __ATOMIC_RELEASE);
  oslClearAll();
  splitOslReset(splitOslSync);
  splitMouseSpeedReset(splitMouseSpeedSync);
  // Über applyRemoteLayerState, damit ein Ebenenwechsel als LAYER-Zeile die App erreicht
  applyRemoteLayerState(0, false, 0);
  // Ohne Empfang schläft links weiter nach eigener Inaktivität ein (Verhalten vor ACTIVITY).
  // Kein Setup-Fehler: das Senden funktioniert weiter. Die STATUS-Zeile meldet ActivityRx=0.
  activityRxReady = (esp_now_register_recv_cb(onEspNowRecv) == ESP_OK);
  if (!activityRxReady) Serial.println("ERR ESPNOW_RECV_CB");

  // Verschlüsselte Strecke (DactylSplitCrypto.h): der Master nimmt nur Pakete mit demselben LMK an
  if (esp_now_set_pmk(SPLIT_ESPNOW_PMK) != ESP_OK) {
    Serial.println("ERR ESPNOW_PMK");
    return false;
  }
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, SPLIT_MASTER_MAC, sizeof(SPLIT_MASTER_MAC));
  peer.channel = SPLIT_ESPNOW_CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  splitPeerSetEncryption(peer.encrypt, peer.lmk);
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("ERR ESPNOW_PEER");
    return false;
  }
  espNowReady = true;
  heartbeatCounter = 0;
  splitWakeWindowReset(leftWakeWindow);
  applyLeftWakeWindow(isStandby);
  // Der Master löscht die Meldung bei einem neuen Link; ein noch wartender Tipp wird neu gemeldet
  tapPendingReset(tapPendingReporter, masterTapFlushRequested);
  // Dasselbe für Mod-Tap: nichts gilt als gemeldet, eine alte Meldung und Anforderung des Masters entfallen,
  // zurückgehaltene Änderungen gehören zur Zeit vor dem Neustart des Funks
  holdReporter.reported = false;
  masterHoldReset(masterHold);
  masterHoldResolveRequested = false;
  splitDeferReset(leftDefer);
  // Der eingegangene Zustand folgt dem ausgeführten, sonst fehlte einer zurückgehaltenen Taste ihr Drücken und ihr
  // Loslassen liefe allein (wie beim Config-Combo-Zurücksetzen)
  for (int rr = 0; rr < NUM_ROWS; rr++) {
    for (int cc = 0; cc < NUM_COLS; cc++) rawKeyState[rr][cc] = keyState[rr][cc];
  }
  Serial.println("ESP-NOW bereit (Kanal 1, verschlüsselt, Ziel 2E:BC:BB:81:61:A6)");
  // Nach einem Neustart hält der Master evtl. noch Eingaben dieser Hälfte (kein Link-Timeout bei kurzem
  // Reboot). RELEASE_ALL löst sie; die Bestätigung meldet zugleich den Link, ohne auf den Heartbeat zu warten.
  // releaseAll() leert auch die gehaltenen Eingaben des Proxys (nach restartEspNow nicht leer).
  // Ein laufendes Makro endet: seine Codes löst dasselbe RELEASE_ALL.
  stopMacro(false);
  bleKeyboard.releaseAll();
  // Stand der letzten aufgezeichneten Aktion für Repeat rechts: nach einem Neustart ist links leer (code 3)
  leftRepeatLink.noteDue = false;
  leftRepeatLink.haveAction = lastRepeatAction != 0;
  leftRepeatLink.lastNoteMs = millis();
  queuePush(sendQueue, makeSplitHidEvent(SPLIT_OP_REPEAT, lastRepeatAction ? 2 : 3));
  return true;
}

// Neustart des Funk-Stacks, wenn jeder Versand scheitert (shouldRestartEspNow). Die Warteschlange wird
// geleert; setupEspNow() stellt Kanal und Peer her und reiht RELEASE_ALL ein. Eine während des Neustarts
// gehaltene Taste bleibt in DactylLogic.h gedrückt, ist am Master aber gelöst; erst ein neuer Druck sendet sie.
static void restartEspNow() {
  Serial.println("ESPNOW_RESTART");
  espNowReady = false;
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  delay(20);
  queueReset(sendQueue);
  restartGuardOnRestart(restartGuard, millis());
  if (!setupEspNow()) {
    // Ohne ESP-NOW sendet diese Hälfte nichts mehr; die Keymap liegt in NVS
    Serial.println("[ESPNOW] Neustart fehlgeschlagen -> Board-Neustart");
    Serial.flush();
    ESP.restart();
  }
}

// op: Op des abgeschlossenen Pakets (queueHeadOp vor queueOnSendResult)
static void reportOutcome(SendOutcome outcome, unsigned long nowMs, uint8_t op) {
  restartGuardOnOutcome(restartGuard, outcome, nowMs, op);
  if (outcome == SEND_RETRY) Serial.println("ESPNOW_RETRY");
  else if (outcome == SEND_DROPPED) Serial.println("ESPNOW_FAIL");
}

static SplitAuthSender splitAuth; // Session und Zähler der Pakete an den Master

// Ergebnis des laufenden Pakets auswerten und das nächste Paket senden
void serviceSendQueue() {
  if (!espNowReady) return;
  unsigned long now = millis();
  uint32_t seq = callbackSeq;
  bool ok = lastSendOk;
  if (queueCallbackIsCurrent(sendQueue, seq)) {
    bleKeyboard.onSendResult(ok, now);
    uint8_t op = queueHeadOp(sendQueue);
    reportOutcome(queueOnSendResult(sendQueue, ok, now), now, op);
  } else if (queueTimedOut(sendQueue, now)) {
    uint8_t op = queueHeadOp(sendQueue);
    reportOutcome(queueOnSendResult(sendQueue, false, now), now, op);
  }

  bleKeyboard.serviceResync();   // nach einem verlorenen Drücken oder Loslassen beide Seiten abgleichen

  SplitHidEvent ev;
  if (queueNextToSend(sendQueue, now, ev)) {
    uint32_t seqBeforeSend = callbackSeq;
    // Authentifiziertes Paket (DactylSplitHid.h): neuer Zähler und Tag bei jedem Senden, auch bei einer Wiederholung
    SplitWirePacket pkt;
    if (!splitAuthSealQueued(splitAuth, splitAuthKey(), ev, pkt)) {
      reportOutcome(queueOnSendResult(sendQueue, false, now), now, ev.op);
    } else if (esp_now_send(SPLIT_MASTER_MAC, (const uint8_t *)&pkt, sizeof(pkt)) == ESP_OK) {
      queueMarkSent(sendQueue, seqBeforeSend);
    } else {
      reportOutcome(queueOnSendResult(sendQueue, false, now), now, ev.op);
    }
  }

  uint32_t dropped = bleKeyboard.droppedEvents();
  if (dropped != droppedReported) {
    Serial.printf("ESPNOW_QUEUE_FULL (%lu verworfen)\n", (unsigned long)(dropped - droppedReported));
    droppedReported = dropped;
  }
  if (diagDropped != diagDroppedReported) {
    Serial.printf("SPLIT_KEY_DROPPED (%lu verworfen)\n", (unsigned long)(diagDropped - diagDroppedReported));
    diagDroppedReported = diagDropped;
  }
}

// Wartet höchstens maxMs, bis die Warteschlange leer ist. Ohne ESP-NOW gibt es nichts zu senden.
void flushSendQueue(unsigned long maxMs) {
  if (!espNowReady) return;
  unsigned long t = millis();
  while (sendQueue.count > 0 && millis() - t < maxMs) {
    serviceSendQueue();
    delay(5);
  }
}

// Lebenszeichen für den Master; auch die Grundlage für isConnected() ohne Tastendruck.
// Meldet regelmäßig den Firmwarestand (queueHeartbeat).
static void sendHeartbeatIfDue() {
  static unsigned long lastHeartbeatMs = 0;
  bool quiet = splitQuietStandby(isStandby, anyLeftKeyHeld(), localMomentaryLayerMask() | oslArmed | oslUsedToSend,
                                 splitRemoteLayers.momentary | remoteOslArmed);
  queueHeartbeatIfDue(sendQueue, heartbeatCounter, lastHeartbeatMs, millis(), splitRefreshIntervalMs(quiet));
}

void setup() {
  // RX-Puffer auf 4KB vergrößern für zuverlässige USB-Batch-Synchronisierung (SET_K x 336)
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  delay(200);

  esp_reset_reason_t resetReason = esp_reset_reason();
  diagBootReason = resetReason;
  bool bootIntoConfigMode = shouldBootIntoConfigMode(resetReason, rtcConfigModeMagic);
  rtcConfigModeMagic = 0;
  isConfigMode = bootIntoConfigMode;

  // Deep-Sleep-Holds aufheben & RTC-Pins zurücksetzen
  gpio_deep_sleep_hold_dis();
  for (int r = 0; r < NUM_ROWS; r++) {
    gpio_num_t pin = (gpio_num_t)LEFT_ROW_PINS[r];
    if (rtc_gpio_is_valid_gpio(pin)) {
      rtc_gpio_hold_dis(pin);
      rtc_gpio_deinit(pin);
    } else {
      gpio_hold_dis(pin);
    }
  }
  for (int c = 0; c < NUM_COLS; c++) {
    gpio_num_t pin = (gpio_num_t)LEFT_COL_PINS[c];
    rtc_gpio_hold_dis(pin);
    rtc_gpio_deinit(pin);
  }

  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {
    Serial.println("[POWER] Aufgewacht aus Deep Sleep durch Tastendruck!");
  }

  configMutex = xSemaphoreCreateMutex();
  lastActivityTime = millis();
  configCountdownReset(lastActivityTime);
  queueReset(sendQueue);
  // Neue Session nach jedem Start; das erste Paket meldet sie dem Master (HEARTBEAT), bevor eine Taste folgt
  splitAuthKey(); // Schlüssel einmal im Hauptkontext ableiten
  splitAuthSenderReset(splitAuth, esp_random());
  queuePush(sendQueue, makeSplitHidEvent(SPLIT_OP_HEARTBEAT));
  restartGuardReset(restartGuard);
  splitLayerReset(splitLayerSync, esp_random());
  splitOslReset(splitOslSync);
  splitMouseSpeedReset(splitMouseSpeedSync);
  resetLeftKeys();

  Serial.println("\n=============================================");
  Serial.println("  Dactyl True-Wireless (Linke Hand)");
  Serial.printf("  Modus: %s\n", isConfigMode ? "CONFIG MODE ('" CONFIG_BLE_NAME "')" : "KEYBOARD MODE (ESP-NOW -> Master)");
  Serial.println("=============================================");

  // 1. Feste Basis-MAC vor dem Wi-Fi-/BLE-Start (Wi-Fi-STA = Basis, BT = Basis + 2)
  esp_ota_mark_app_valid_cancel_rollback();
  esp_base_mac_addr_set(LEFT_BASE_MAC);

  // 2. NVS initialisieren
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    Serial.println("[NVS] WARN: NVS partition full or new version found, erasing...");
    nvs_flash_erase();
    nvs_flash_init();
  }
  loadKeymapFromNVS();
  applyBootLayer();   // bootLayer: Start und Aufwachen aus dem Deep Sleep

  // 3. Zeilen lesen mit Pull-up; Spalten hochohmig, bis sie im Scan auf LOW gehen
  for (int r = 0; r < NUM_ROWS; r++) {
    pinMode(LEFT_ROW_PINS[r], INPUT_PULLUP);
  }
  for (int c = 0; c < NUM_COLS; c++) {
    pinMode(LEFT_COL_PINS[c], INPUT);
  }

  // 4. Config Mode: isolierter BLE-Server. Keyboard Mode: nur ESP-NOW zum Master
  if (isConfigMode) {
    // Der Software-Reset in den Config Mode und zurück ist kein ESP-NOW-Neustartversuch
    rtcEspNowBootRetry = 0;
    startConfigModeBle();
  } else {
    // Ohne ESP-NOW sendet diese Hälfte nichts: einige Neustarts versuchen es erneut, danach läuft sie ohne Funk
    if (setupEspNow()) {
      rtcEspNowBootRetry = 0;
    } else if (espNowBootRetryAllowed(rtcEspNowBootRetry, resetReason == ESP_RST_SW)) {
      Serial.println("[ESPNOW] Start fehlgeschlagen -> Board-Neustart");
      Serial.flush();
      delay(1000);
      ESP.restart();
    } else {
      Serial.println("[ESPNOW] Start wiederholt fehlgeschlagen -> ohne ESP-NOW (Schlüssel prüfen, neu flashen)");
    }
    Serial.println("MODE:KEYBOARD");
  }
}

void loop() {
  // oneShotTimeoutMs: eine unverbrauchte One-Shot-Ebene verfällt (die Modifier führt der Master)
  oslExpireLocal(millis());
  numWordExpire(millis());   // Num Word endet ohne Tastendruck nach NUM_WORD_IDLE_MS
  autoMouseExpire(millis()); // Auto-Mouse-Ebene fällt nach mouseTimeoutMs ohne Mausaktion zurück
  ttExpire(millis());         // beide TT-Tasten lange gehalten: tappingTermMs im NVS speichern
  // layerTimeoutMs: kein Ablauf links. Die Layer-Lock-Ebenen führt der Master (layerLockedMask); er löscht die TG-Ebenen
  // und meldet sie der linken Hälfte mit LAYER_STATE.
  // layerLockTimeoutMinutes: jede Hälfte löst ihre eigenen LAYER_LOCK-Ebenen (layerLockedMask) und meldet sie mit LAYER_STATE.
  // Tastendrücke des Masters kommen mit MASTER_PRESS (notePriorKeyPress).
  layerLockTimeoutExpire(millis());
  // Diagnose (GET_DIAG): Dauer dieses Durchlaufs ohne das absichtliche delay() am Ende
  const uint32_t diagLoopStartUs = micros();
  static unsigned long lastHeartbeat = 0;
  if (millis() - lastHeartbeat > 2500) {
    lastHeartbeat = millis();
    int link = isConfigMode
      ? ((BLEDevice::getServer() && BLEDevice::getServer()->getConnectedCount() > 0) ? 1 : 0)
      : (bleKeyboard.isConnected() ? 1 : 0);
    nvs_stats_t nvsStats = {};
    nvs_get_stats(NULL, &nvsStats);
    Serial.printf("STATUS: %s=%d | ConfigMode=%d | Matrix aktiv | ActivityRx=%d | NvsUsed=%u NvsFree=%u\n",
      isConfigMode ? "BLE verbunden" : "Master erreichbar", link, isConfigMode ? 1 : 0, activityRxReady ? 1 : 0,
      (unsigned)nvsStats.used_entries, (unsigned)nvsStats.free_entries);
    Serial.flush();
  }

  // Matrix-Scan: Spalte auf LOW, Zeilen lesen (Dioden-Kathode zur Spalte)
  bool scanMutexTaken = false;
  if (configMutex) {
    scanMutexTaken = (xSemaphoreTake(configMutex, pdMS_TO_TICKS(20)) == pdTRUE);
  }

  if (scanMutexTaken) {
    unsigned long now = millis();
    processMasterRepeat();
    {
      SplitHidEvent comboEv;
      while (splitRxPop(masterComboRing, comboEv)) comboRemoteConsumed(splitKeyEventRow(comboEv.code), splitKeyEventCol(comboEv.code));
    }
    unsigned long masterPressMs;
    if (masterPriorPressTake(masterPriorPress, masterPressMs)) notePriorKeyPress(masterPressMs);
    // Zurückgehaltene Änderungen ausführen: der Master hat entschieden (HOLD_PENDING 0) oder die Zeitgrenze ist um.
    // Die neue Ebene des Masters wird vorher übernommen: der Empfangs-Callback legt sie nur in den Briefkasten, ohne
    // diesen Schritt liefe die Taste noch auf der alten Ebene (Reihenfolge: DactylLeftLogic.h, leftReplayHeld).
    leftReplayHeld(leftDefer, now, masterHoldNow, [] { if (!isConfigMode) processMasterLayerState(); }, applyLeftKeyChange);
    for (int c = 0; c < NUM_COLS; c++) {
      pinMode(LEFT_COL_PINS[c], OUTPUT);
      digitalWrite(LEFT_COL_PINS[c], LOW);
      delayMicroseconds(MATRIX_SETTLE_US);

      for (int r = 0; r < NUM_ROWS; r++) {
        bool raw = (digitalRead(LEFT_ROW_PINS[r]) == LOW);
        if (updateLeftKey(r, c, raw, now, debounceMs, debounceMode) && leftKeys[r][c].stable != rawKeyState[r][c]) {
          rawKeyState[r][c] = leftKeys[r][c].stable;
          // Matrix-Test: USB direkt an dieser Hälfte, sonst über ESP-NOW zum Master (nie über BLE)
          leftMatrixTestReport(matrixTestMode, matrixTestUsb, sendQueue, bleKeyboard.isConnected(), diagDropped,
                               r, c, rawKeyState[r][c], [](uint8_t rr, uint8_t cc, bool d) { matrixTestEmit('L', rr, cc, d); });
          lastActivityTime = millis();
          exitStandby();
          // Hinter einer unentschiedenen Mod-Tap-Taste am Master zurückhalten (Entscheidung zuerst, dann die Ebene)
          splitDeferApplyOrHold(leftDefer, r, c, rawKeyState[r][c], masterHoldNow(), millis(), applyLeftKeyChange);
        }
      }

      pinMode(LEFT_COL_PINS[c], INPUT);
    }

    // Eine Taste wurde zurückgehalten: dem Master einmal sagen, dass er seine offenen Mod-Tap-Tasten jetzt entscheiden
    // soll (kein Retry, nach SPLIT_TAP_FLUSH_TIMEOUT_MS führt links die Taste ohnehin aus)
    // Nur für ein Drücken: ein Loslassen entscheidet die offene Taste des Masters nicht (wie die gleiche Hälfte)
    if (splitDeferTakeResolveRequest(leftDefer, holdTapMode)) {
      if (!queuePush(sendQueue, makeSplitHidEvent(SPLIT_OP_HOLD_RESOLVE))) splitDeferRequestResolveAgain(leftDefer);
    }

    checkUserCombos();
    processDeferredKeys(millis());
    // Der Master wartet mit einer Taste: wartende Einzel-Tipps jetzt senden, danach TAP_PENDING 0
    serviceTapPending(sendQueue, tapPendingReporter, masterTapFlushRequested,
                      !isConfigMode && bleKeyboard.isConnected(), flushAllDoubleTaps, anyDoubleTapWaiting);
    // Der Master hat HOLD_RESOLVE gesendet: offene Mod-Tap-Tasten links als Halten entscheiden. Die neue Ebene geht mit
    // dem nächsten queueSplitLayerStateIfDue raus, vor dem HOLD_PENDING 0 darunter (gleiche Warteschlange, Reihenfolge)
    if (masterHoldResolveRequested) {
      masterHoldResolveRequested = false;
      // Ein Loslassen einer offenen Taste, das diese Hälfte schon hielt, läuft vor der Entscheidung (sie war ein Tipp)
      splitDeferReplayReleasesThenResolve(leftDefer, applyLeftKeyChange, resolveAllPendingTapHoldsAsHold);
    }
    queueSplitLayerStateIfDue();
    splitHoldReportIfChanged(holdReporter, !isConfigMode && bleKeyboard.isConnected(), anyTapHoldPending(),
                             [](const SplitHidEvent &ev) { return queuePush(sendQueue, ev); });

    // Config-Combo R0C5 + R4C0 (500 ms gehalten)
    static unsigned long comboStartTime = 0;
    if (keyState[CONFIG_COMBO_R1][CONFIG_COMBO_C1] && keyState[CONFIG_COMBO_R2][CONFIG_COMBO_C2]) {
      if (comboStartTime == 0) {
        comboStartTime = millis();
        stopMacro(false);
        oslClearAll();
        if (!isConfigMode && bleKeyboard.isConnected()) {
          bleKeyboard.releaseAll();
        }
      } else if (millis() - comboStartTime >= 500) {
        comboStartTime = 0;
        pressedAction[CONFIG_COMBO_R1][CONFIG_COMBO_C1] = 0;
        pressedAction[CONFIG_COMBO_R2][CONFIG_COMBO_C2] = 0;
        keyState[CONFIG_COMBO_R1][CONFIG_COMBO_C1] = false;
        keyState[CONFIG_COMBO_R2][CONFIG_COMBO_C2] = false;
        comboPress.layer1[CONFIG_COMBO_R1][CONFIG_COMBO_C1] = 0;
        comboPress.layer1[CONFIG_COMBO_R2][CONFIG_COMBO_C2] = 0;
        // Zurückgehaltene Änderungen gehören zur Zeit vor dem Moduswechsel (wie am Master). Der eingegangene Zustand
        // folgt dann dem ausgeführten, sonst fehlte einer zurückgehaltenen Taste ihr Drücken und ihr Loslassen liefe allein.
        splitDeferReset(leftDefer);
        for (int rr = 0; rr < NUM_ROWS; rr++) {
          for (int cc = 0; cc < NUM_COLS; cc++) rawKeyState[rr][cc] = keyState[rr][cc];
        }
        sendConfigNotification("KEY_RELEASE:{\"r\":" + String(CONFIG_COMBO_R1) + ",\"c\":" + String(CONFIG_COMBO_C1) + "}");
        sendConfigNotification("KEY_RELEASE:{\"r\":" + String(CONFIG_COMBO_R2) + ",\"c\":" + String(CONFIG_COMBO_C2) + "}");

        if (scanMutexTaken) {
          xSemaphoreGive(configMutex);
          scanMutexTaken = false;
        }

        // Bounded Release-Check (maximal 2000 ms)
        unsigned long releaseStart = millis();
        while (millis() - releaseStart < 2000) {
          bool p1, p2;
          pinMode(LEFT_COL_PINS[CONFIG_COMBO_C1], OUTPUT);
          digitalWrite(LEFT_COL_PINS[CONFIG_COMBO_C1], LOW);
          delayMicroseconds(MATRIX_SETTLE_US);
          p1 = (digitalRead(LEFT_ROW_PINS[CONFIG_COMBO_R1]) == LOW);
          pinMode(LEFT_COL_PINS[CONFIG_COMBO_C1], INPUT);

          pinMode(LEFT_COL_PINS[CONFIG_COMBO_C2], OUTPUT);
          digitalWrite(LEFT_COL_PINS[CONFIG_COMBO_C2], LOW);
          delayMicroseconds(MATRIX_SETTLE_US);
          p2 = (digitalRead(LEFT_ROW_PINS[CONFIG_COMBO_R2]) == LOW);
          pinMode(LEFT_COL_PINS[CONFIG_COMBO_C2], INPUT);

          if (!p1 && !p2) break;
          delay(20);
        }
        // Entprell-Zustand an die losgelassenen Tasten angleichen, damit kein Phantom-Release folgt
        resetLeftKeys();

        if (isConfigMode) {
          exitConfigRequested = true;
        } else {
          enterConfigRequested = true;
        }
      }
    } else {
      comboStartTime = 0;
    }

    if (scanMutexTaken) {
      xSemaphoreGive(configMutex);
      scanMutexTaken = false;
    }
  }

  // Der Master ist nicht mehr erreichbar (Link-Timeout, Mac getrennt): eine vorgemerkte One-Shot-Ebene gilt nicht mehr
  static bool masterWasConnected = false;
  bool masterConnected = bleKeyboard.isConnected();
  if (masterWasConnected && !masterConnected) {
    if (configMutex && xSemaphoreTake(configMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      oslClearAll();
      xSemaphoreGive(configMutex);
    }
  }
  masterWasConnected = masterConnected;

  if (!isConfigMode) {
    bool quiet = splitQuietStandby(isStandby, anyLeftKeyHeld(), localMomentaryLayerMask() | oslArmed | oslUsedToSend,
                                 splitRemoteLayers.momentary | remoteOslArmed);
    bleKeyboard.setQuietStandby(quiet);
    unsigned long refreshMs = splitRefreshIntervalMs(quiet);
    unsigned long timeoutMs = splitTimeoutIntervalMs(quiet);

    // Eigene Änderung zuerst einreihen: ihr SET startet das Schutzfenster, bevor ein Master-Paket aus
    // demselben Durchlauf die noch nicht gesendete Toggle-Änderung überschreibt
    queueSplitLayerStateIfDue(refreshMs);
    processMasterLayerState(timeoutMs);
    sendHeartbeatIfDue();
    leftRepeatServiceNote(leftRepeatLink, sendQueue, millis());
    serviceSendQueue();
    // Tippen am Master zählt als Aktivität: Standby beenden, Deep Sleep verschieben.
    // Im Config Mode läuft dieser Block nicht; ein dort gesetztes Flag ist ohne Folge, weil der
    // Config Mode mit ESP.restart() endet (ESP-NOW ist im Config Mode ohnehin aus).
    if (consumeMasterActivity(masterActivityReceived, millis(), lastActivityTime)) exitStandby();
  }

  // ESP-NOW-Neustart: das Gate sperrt Config Mode, fälligen Deep Sleep (beginnt unten in diesem Durchlauf)
  // und fehlendes ESP-NOW. Bewusst außerhalb des Blocks oben, damit das Gate selbst den Config Mode prüft.
  unsigned long nowSleep = millis();
  bool keyHeld = anyLeftKeyHeld();
  bool masterSleepDue = consumeMasterSleepRequest(masterSleepRequested, isConfigMode, keyHeld);
  bool disconnectedSleepDue = splitDisconnectedDeepSleepDue(leftDisconnectedSleep, isConfigMode,
    bleKeyboard.isConnected(), keyHeld, deepSleepTimeoutMinutes, lastActivityTime, nowSleep);
  bool timeoutSleepDue = !isConfigMode && deepSleepTimeoutMinutes > 0 &&
    (nowSleep - lastActivityTime > ((unsigned long)deepSleepTimeoutMinutes * 60UL * 1000UL));
  bool keySleepDue = deepSleepKeyDue(isConfigMode, keyHeld);   // Deep-sleep key: erst nach dem Loslassen aller Tasten
  bool deepSleepDue = masterSleepDue || disconnectedSleepDue || timeoutSleepDue || keySleepDue;
  if (shouldRestartEspNow(restartGuard, nowSleep, espNowRestartAllowed(isConfigMode, deepSleepDue, espNowReady))) {
    restartEspNow();
  }

  if (enterConfigRequested) {
    enterConfigRequested = false;
    enterConfigMode();
  }
  if (exitConfigRequested) {
    exitConfigRequested = false;
    exitConfigMode();
  }

  // Inaktivitäts-Timeouts für Standby (Stufe 1) und Deep Sleep (Stufe 2)
  if (isConfigMode) {
    processOtaTimeout();
    if (otaInProgress && (millis() - lastOtaChunkTime < 15000)) {
      lastActivityTime = millis();
    }
    configCountdownTick(millis());
    if (millis() - lastActivityTime > CONFIG_MODE_TIMEOUT_MS) {
      Serial.println("[CONFIG MODE] 3 Min Inaktivität -> Kehre automatisch in Tastaturmodus zurück.");
      exitConfigMode();
    }
  } else {
    if (standbyTimeoutMinutes > 0 && !isStandby) {
      if (millis() - lastActivityTime > ((unsigned long)standbyTimeoutMinutes * 60UL * 1000UL)) {
        enterStandby();
      }
    }
    if (deepSleepDue) {
      enterDeepSleep();
    }
  }

  static String serialRxBuf = "";
  while (Serial.available()) {
    feedSerialChar((char)Serial.read(), serialRxBuf);
  }

  diagNoteLoopUs(micros() - diagLoopStartUs);
  delay(leftLoopDelayMs(isStandby, sendQueue));
}
