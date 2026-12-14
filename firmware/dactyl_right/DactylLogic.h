#pragma once
#include "DactylCommon.h"
#include "DactylLeader.h"
#include "DactylBleHost.h"

/*
 * =============================================================================
 * Dactyl Firmware — Gemeinsame Logik (Layer, Tap-Hold, Combos, Konfig-Befehle, NVS)
 * =============================================================================
 * Wird sowohl von dactyl_right.ino als auch von firmware/tests/test_logic_common.h
 * eingebunden, damit die Unit-Tests exakt den Produktionscode prüfen.
 *
 * Die einbindende Übersetzungseinheit muss VOR dem #include deklarieren:
 *   NUM_LAYERS, NUM_ROWS, NUM_COLS, MAX_COMBOS, CONFIG_MODE_MAGIC,
 *   KeyCombo, ComboRuntime, comboRuntime, comboPress, userCombos[], numCombos,
 *   KEYMAP[][][], HOLDMAP[][][], DTAPMAP[][][], TTAPMAP[][][], TAPTERMMAP[][][], HOLDFLAVORMAP[][][], QUICKTAPMAP[][][], layerNames[],
 *   MAX_KEY_PAIRS, ACT_KEY_PAIR_BASE, KeyPair, userKeyPairs[], numKeyPairs,
 *   nur Master (DACTYL_KEY_OVERRIDES): KeyOverride, userKeyOverrides[], numKeyOverrides (DactylKeyOverride.h),
 *   MAX_ALT_REPEATS, AltRepeatPair, userAltRepeats[], numAltRepeats (eigene Alternate-Repeat-Paare),
 *   MAX_LEADER_SEQS, LeaderSeq, userLeaderSeqs[], numLeaderSeqs, leaderTimeoutMs (Leader-Folgen, DactylLeader.h),
 *   MAX_MACROS, MAX_MACRO_STEPS, ACT_MACRO_BASE, MacroStep, userMacros[][], macroLengths[], userMacroRepeat[], numMacros,
 *   momentaryLayers[], toggleLayers[], keyState[][], pressedAction[][],
 *   (remoteMomentaryLayers definiert diese Datei: MO-Ebenen der anderen Hälfte)
 *   keyPressTime[][], keySentToHost[][],
 *   isConfigMode, enterConfigRequested, exitConfigRequested, lastActivityTime,
 *   configMutex, preferences, pConfigCharacteristic, bleKeyboard,
 *   triLayerRules[6], numTriLayers (Tri-Layer-Regeln, Settings-Block),
 *   capsLedEnabled (Setting: Onboard-LED zeigt Caps Lock; nur der Master wertet es aus),
 *   deviceName, debounceMs, debounceMode, comboTimeoutMs, tappingTermMs, quickTapMs, requirePriorIdleMs, chordalHold, chordalHoldExclusions, retroTap, numWordLayer, bootLayer, autoShift, autoShiftMs, oneShotTimeoutMs, layerTimeoutMs, layerLockTimeoutMinutes, autoMouseLayer, mouseTimeoutMs, mouseMaxStep, mouseAccelMs, standbyTimeoutMinutes, deepSleepTimeoutMinutes,
 *   void handleConfigCommand(String, bool = false);
 *   void sendConfigNotification(String, bool = false);
 */

#include "DactylMatrixConstants.h"

// Physische Config-Mode-Combo (500 ms halten). Rechts: R0C0 + R4C5; links gespiegelt: R0C5 + R4C0
#ifndef CONFIG_COMBO_R1
#define CONFIG_COMBO_R1 RIGHT_CONFIG_COMBO_R1
#define CONFIG_COMBO_C1 RIGHT_CONFIG_COMBO_C1
#define CONFIG_COMBO_R2 RIGHT_CONFIG_COMBO_R2
#define CONFIG_COMBO_C2 RIGHT_CONFIG_COMBO_C2
#endif

// Gerätename ohne NVS-Eintrag und BLE-Name im Config Mode
#ifndef DEFAULT_DEVICE_NAME
#define DEFAULT_DEVICE_NAME "Dactyl Keyboard"
#endif
#ifndef CONFIG_BLE_NAME
#define CONFIG_BLE_NAME "Dactyl Config"
#endif
// Hälfte in DEVICE_INFO ("R" oder "L"): App und Server erkennen damit das Board am Port
#ifndef DEVICE_SIDE
#define DEVICE_SIDE "R"
#endif
// Firmwarestand in DEVICE_INFO ("fw"). Der Master definiert DEVICE_INFO_LEFT_FW() vor dem #include
// (splitLeftFwStatus: > 0 Stand, 0 unbekannt, -1 linke Firmware ohne Version); nur dann enthält DEVICE_INFO
// "left_fw".
#include "DactylVersion.h"
#include "DactylHostLeds.h"
#include "DactylBleRssi.h"
#include "DactylDebounce.h"
#ifdef ARDUINO
#include <Update.h>
#include <esp_ota_ops.h>
#endif
#include "DactylOtaVerify.h"

#if __has_include("DactylOtaKey.h")
#include "DactylOtaKey.h"
#elif __has_include("../dactyl_right/DactylOtaKey.h")
#include "../dactyl_right/DactylOtaKey.h"
#endif

#ifndef DACTYL_OTA_KEY_PRESENT
#ifdef ARDUINO
#error "DactylOtaKey.h fehlt. Erzeuge die Datei mit: python3 scripts/generate-ota-key.py --if-missing"
#else
#define DACTYL_OTA_KEY_PRESENT 1
static const uint8_t DACTYL_OTA_PUBLIC_KEY[32] = {
  0xe7,0xe4,0x4f,0xa1,0xd0,0x29,0xc1,0x28,0x4d,0xd8,0xf4,0x08,0xee,0xd0,0x2a,0xa9,
  0x66,0x8f,0xe3,0x38,0x5e,0xe5,0x4f,0xc1,0x47,0xf9,0x20,0x07,0xd3,0x16,0xf6,0x73
};
#endif
#endif

// -----------------------------------------------------------------------------
// BLE OTA Firmware Update
// -----------------------------------------------------------------------------
static bool otaInProgress = false;
static size_t otaExpectedSize = 0;
static size_t otaWrittenBytes = 0;
static uint16_t otaNextSeq = 0;
static uint8_t otaExpectedSig[64] = {0};
static unsigned long lastOtaChunkTime = 0;
static DactylOtaVerifier otaVerifier;

void resetOtaState() {
  if (otaInProgress) {
    Update.abort();
  }
  otaInProgress = false;
  otaExpectedSize = 0;
  otaWrittenBytes = 0;
  otaNextSeq = 0;
  memset(otaExpectedSig, 0, sizeof(otaExpectedSig));
  lastOtaChunkTime = 0;
}

void handleOtaChunk(const uint8_t *data, size_t len) {
  if (!otaInProgress) {
    sendConfigNotification("OTA_ERR:NOT_IN_PROGRESS");
    return;
  }
  if (len < 2) {
    sendConfigNotification("OTA_ERR:CHUNK_TOO_SHORT");
    return;
  }
  uint16_t seq = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
  if (seq != otaNextSeq) {
    Update.abort();
    otaInProgress = false;
    sendConfigNotification("OTA_ERR:SEQ_MISMATCH " + String(seq) + " expected " + String(otaNextSeq));
    return;
  }
  size_t payloadLen = len - 2;
  if (otaWrittenBytes + payloadLen > otaExpectedSize) {
    Update.abort();
    otaInProgress = false;
    sendConfigNotification("OTA_ERR:SIZE_EXCEEDED");
    return;
  }
  if (payloadLen > 0) {
    size_t written = Update.write(const_cast<uint8_t*>(data + 2), payloadLen);
    if (written != payloadLen) {
      Update.abort();
      otaInProgress = false;
      sendConfigNotification("OTA_ERR:WRITE_FAILED");
      return;
    }
    otaVerifier.update(data + 2, payloadLen);
    otaWrittenBytes += payloadLen;
  }
  otaNextSeq++;
  lastOtaChunkTime = millis();
  lastActivityTime = millis();

  if ((otaNextSeq % 16 == 0) || (otaWrittenBytes == otaExpectedSize)) {
    sendConfigNotification("OTA_ACK:" + String(seq) + ":" + String(otaWrittenBytes));
  }
}

void processOtaTimeout() {
  if (otaInProgress) {
    if (millis() - lastOtaChunkTime >= 15000) {
      Update.abort();
      otaInProgress = false;
      sendConfigNotification("OTA_ERR:TIMEOUT");
    }
  }
}

// Standardwert des Tapping-Terms (Mod-Tap und Tap-Dance) ohne NVS-Eintrag; zur Laufzeit gilt tappingTermMs
#ifndef TAPPING_TERM_MS
#define TAPPING_TERM_MS 200
#endif
#define TAPPING_TERM_MIN_MS 100
#define TAPPING_TERM_MAX_MS 500
// Quick-Tap-Term (Mod-Tap): 0 = aus; sonst gilt ein erneuter Druck derselben Mod-Tap-Taste innerhalb dieser Zeit
// nach ihrem Tipp sofort als gehaltener Tipp (der Host wiederholt das Zeichen)
#define QUICK_TAP_MAX_MS 500
// Eigener Quick-Tap-Term je Taste (QUICKTAPMAP, je Ebene): 0 = quickTapMs der Hälfte, 1 = aus für diese Taste,
// QUICK_TAP_KEY_MIN_MS..QUICK_TAP_MAX_MS = eigener Wert in ms
#define QUICK_TAP_KEY_OFF 1
#define QUICK_TAP_KEY_MIN_MS 10
// Hold nur nach einer Tipp-Pause (requirePriorIdleMs): 0 = aus; sonst gilt eine Mod-Tap-Taste, die weniger als diese Zeit
// nach dem letzten Tastendruck gedrückt wird, sofort als Tipp. Layer-Tap mit MO_n ist ausgenommen.
#define PRIOR_IDLE_MAX_MS 500
// Opposite-Hand-Regel (chordalHold): 0 = aus, 1 = an. Die Daumenreihe (letzte Matrixzeile) ist ausgenommen.
#define CHORDAL_THUMB_ROW (NUM_ROWS - 1)
// Auto Shift (autoShift): 0 = aus, 1 = alle Zeichentasten, 2 = Ziffern und Symbole, 3 = nur Buchstaben, 4 = nur Symbole. Eine Zeichentaste ohne Halte-Aktion sendet das umgeschaltete Zeichen, wenn sie
// länger als autoShiftMs gehalten wird. Standardwert des Zeitlimits ohne NVS-Eintrag: AUTO_SHIFT_DEFAULT_MS.
#define AUTO_SHIFT_MAX_MODE 4
#define AUTO_SHIFT_MIN_MS 50
#define AUTO_SHIFT_MAX_MS 500
#define AUTO_SHIFT_DEFAULT_MS 175
// Eigene Hold-Tap-Variante je Taste (HOLDFLAVORMAP, je Ebene): 0 = holdTapMode der Hälfte, 1..3 = fester Modus
// (1 = HOLD_MODE_OTHER_KEY_PRESS, 2 = HOLD_MODE_PERMISSIVE, 3 = HOLD_MODE_TAP_PREFERRED, also Modus + 1)
#define HOLD_FLAVOR_MAX (HOLD_MODE_TAP_PREFERRED + 1)
// Eigener Tapping-Term je Taste (TAPTERMMAP, je Ebene): 0 = Wert der Hälfte (tappingTermMs)

// -----------------------------------------------------------------------------
// Layer-Auflösung
// -----------------------------------------------------------------------------
// Von der anderen Hälfte gehaltene MO-Ebenen (Bit i = Ebene i, SPLIT_OP_LAYER_STATE). Ein MO auf einer
// Hälfte aktiviert die Ebene auf beiden; die TG-Ebenen gleichen die Hälften direkt in toggleLayers[] ab.
uint8_t remoteMomentaryLayers = 0;

// One-Shot-Ebenen (ACT_OSL_BASE + n). Bit n = Ebene n.
// oslArmed: von dieser Hälfte vorgemerkt; remoteOslArmed: von der anderen Hälfte vorgemerkt (SPLIT_OP_OSL).
// oslHeld: OSL-Tasten dieser Hälfte, die gerade gehalten werden; oslUsed: davon die Tasten, während deren Halten
// eine andere Taste dieser Hälfte kam (Halten statt Tippen, kein Vormerken beim Loslassen).
// oslUsedToSend: von dieser Hälfte verbrauchte Vormerkungen der anderen Hälfte, die noch zu melden sind.
uint8_t oslArmed = 0;
uint8_t remoteOslArmed = 0;
uint8_t oslHeld = 0;
uint8_t oslUsed = 0;
uint8_t oslUsedToSend = 0;
uint8_t remoteOslIgnore = 0;
unsigned long remoteOslIgnoreMs = 0;
unsigned long oslPressTime[NUM_LAYERS] = {};
unsigned long oslTapEndMs[NUM_LAYERS] = {};   // Loslassen des Tipps, der die Ebene vormerkte (Fenster für den Doppel-Tipp)
uint16_t oslTerm[NUM_LAYERS] = {};
unsigned long remoteOslRxMs = 0;
uint8_t oslSeenArmed = 0;     // oslArmed beim letzten oslExpireLocal(): ein anderer Wert startet die Frist neu
unsigned long oslArmedMs = 0;

// Tri-Layer: bis zu TRI_LAYER_MAX_RULES Regeln {a, b, target} (je drei Bytes in triLayerRules[]).
// Sind die Ebenen a und b aktiv (MO lokal, MO der anderen Hälfte oder TG), gilt auch die Ebene target.
#define TRI_LAYER_MAX_RULES 2
#define TRI_LAYER_RULE_BYTES 3

// Eine Regel ist gültig, wenn a, b und target Ebenen 1..7 sind, a != b und target weder a noch b ist
bool isValidTriLayerRule(int a, int b, int t) {
  if (a < 1 || b < 1 || t < 1 || a >= NUM_LAYERS || b >= NUM_LAYERS || t >= NUM_LAYERS) return false;
  if (a > 7 || b > 7 || t > 7) return false;
  return a != b && t != a && t != b;
}

// -----------------------------------------------------------------------------
// Auto-Mouse-Ebene (autoMouseLayer, mouseTimeoutMs)
// -----------------------------------------------------------------------------
// Jede Mausaktion (Bewegung, Präzision, Rad, Pan, Klick, auch von der linken Hälfte) rastet die Ebene autoMouseLayer
// (0xFF = aus) vorübergehend ein und startet die Frist neu. Ohne Mausaktion für mouseTimeoutMs fällt die Ebene zurück
// (autoMouseExpire); gehaltene Bewegungs- und Radtasten halten sie offen. Der Zustand liegt nur im RAM.
bool autoMouseOn = false;
unsigned long autoMouseLastMs = 0;

// Master: true, solange die linke Hälfte einen Maus-Button hält (Ziehen mit der linken Hälfte); setup() setzt den Hook
bool (*autoMouseRemoteHeldHook)() = nullptr;

bool autoMouseConfigured() { return autoMouseLayer > 0 && autoMouseLayer < NUM_LAYERS && autoMouseLayer < 8; }

uint8_t getActiveLayer();

void autoMouseNote(unsigned long now) {
  if (!autoMouseConfigured() || isConfigMode) return;
  autoMouseLastMs = now;
  if (autoMouseOn) return;
  uint8_t before = getActiveLayer();
  autoMouseOn = true;
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: AUTO_MOUSE an -> Layer %d\n", after);
}

void autoMouseStop() {
  if (!autoMouseOn) return;
  uint8_t before = getActiveLayer();
  autoMouseOn = false;
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: AUTO_MOUSE aus -> Layer %d\n", after);
}

uint8_t getActiveLayer() {
  // Momentary Layer 0 zwingt temporär Base-Layer, auch von der anderen Hälfte
  // Vorgemerkte und gehaltene One-Shot-Ebenen gelten wie MO-Ebenen (oslHeld getrennt von momentaryLayers: eine gehaltene
  // MO_n auf derselben Ebene bleibt beim Loslassen der OSL-Taste erhalten)
  uint8_t armed = (uint8_t)(oslArmed | remoteOslArmed | oslHeld);
  if (momentaryLayers[0] || (remoteMomentaryLayers & 1) || (armed & 1)) return 0;
  uint8_t active = 0;
  for (int l = 1; l < NUM_LAYERS && l < 8; l++) {
    if (momentaryLayers[l] || toggleLayers[l] || (remoteMomentaryLayers & (1u << l)) || (armed & (1u << l)) || (autoMouseOn && l == autoMouseLayer)) active |= (uint8_t)(1u << l);
  }
  // Tri-Layer-Regeln einmal auswerten (keine Kaskade): das Ziel gilt zusätzlich zu a und b
  uint8_t withTri = active;
  for (int i = 0; i < numTriLayers && i < TRI_LAYER_MAX_RULES; i++) {
    uint8_t a = triLayerRules[i * TRI_LAYER_RULE_BYTES], b = triLayerRules[i * TRI_LAYER_RULE_BYTES + 1];
    uint8_t t = triLayerRules[i * TRI_LAYER_RULE_BYTES + 2];
    if (isValidTriLayerRule(a, b, t) && (active & (1u << a)) && (active & (1u << b))) withTri |= (uint8_t)(1u << t);
  }
  for (int l = NUM_LAYERS - 1; l > 0; l--) {
    if (l < 8 && (withTri & (1u << l))) return l;
  }
  return 0;
}

// Ebene, auf der eine Taste gedrückt wurde (Combo-Ebenenmaske), als Ebene + 1; 0 = kein Druck vermerkt, dann gilt
// die aktive Ebene. Der Wert bleibt vom Druck bis zum Ende der Loslass-Behandlung stehen, damit eine Ebene, die
// zwischen Druck und Loslassen wechselt, die Puffer-Entscheidung (gesendet oder Combo-Kandidat) nicht ändert.
#define COMBO_NVS_VERSION       2
// Version 3: der Blob enthält mindestens eine Hälften-Combo. Ältere Firmware lehnt ihn ab (Version unbekannt) und liest die Combo nie
// als normale Combo auf den falschen Tasten; ohne Hälften-Combo bleibt Version 2.
#define COMBO_NVS_VERSION_SIDE  3
#define COMBO_NVS_RECORD_BYTES  12
#define COMBO_NVS_LEGACY_BYTES  8
// Hälften-Combo im NVS: Byte 8 (r3) = COMBO_NVS_SIDE_MARK (liegt außerhalb der Matrix, ältere Firmware liest "keine dritte Taste"),
// Byte 9 (c3) = sideFlags. Die Satzlänge bleibt 12.
#define COMBO_NVS_SIDE_MARK     0xFE

// true, wenn die Combo i auf der Ebene gilt (Bit der Ebene in layerMask)
bool comboAppliesOnLayer(uint8_t i, uint8_t layer) {
  return layer < 8 && ((userCombos[i].layerMask >> layer) & 1);
}

// true, wenn die Combo eine dritte Taste hat
bool comboHasThirdKey(uint8_t i) {
  return userCombos[i].r3 != COMBO_NO_KEY && userCombos[i].c3 != COMBO_NO_KEY;
}

// Hälften-Combo (sideFlags != 0): Taste 1 und Taste 2 liegen auf verschiedenen Hälften. Der Master löst sie aus; die
// linke Hälfte meldet ihre Taste (SPLIT_OP_COMBO_KEY) und erfährt den Treffer mit SPLIT_OP_COMBO_CONSUMED.
#ifndef DEVICE_IS_LEFT
#define DEVICE_IS_LEFT 0
#endif
// Zusätzliche Wartezeit eines Kandidaten einer Hälften-Combo: die Pakete brauchen einige ms, bevor der Treffer die linke Hälfte erreicht
#define COMBO_SPLIT_GRACE_MS 20
// Meldung der linken Taste an den Master (links: SPLIT_OP_COMBO_KEY) und des Treffers an die linke Hälfte (Master: SPLIT_OP_COMBO_CONSUMED)
#ifndef COMBO_REMOTE_KEY_SEND
#define COMBO_REMOTE_KEY_SEND(r, c, pressed, layer, refreshAge)
#endif
#ifndef COMBO_REMOTE_CONSUMED_SEND
#define COMBO_REMOTE_CONSUMED_SEND(r, c)
#endif

bool comboIsBilateral(uint8_t i) {
  return userCombos[i].sideFlags == COMBO_SIDE_KEY1_LEFT || userCombos[i].sideFlags == COMBO_SIDE_KEY2_LEFT;
}

// Anzahl der Tasten der Combo i (2 oder 3)
uint8_t comboKeyCount(uint8_t i) {
  return comboHasThirdKey(i) ? 3 : 2;
}

uint8_t comboKeyRow(uint8_t i, uint8_t k) {
  const KeyCombo &cb = userCombos[i];
  return k == 0 ? cb.r1 : (k == 1 ? cb.r2 : cb.r3);
}

uint8_t comboKeyCol(uint8_t i, uint8_t k) {
  const KeyCombo &cb = userCombos[i];
  return k == 0 ? cb.c1 : (k == 1 ? cb.c2 : cb.c3);
}

// true, wenn Taste k (0 = Taste 1, 1 = Taste 2, 2 = Taste 3) der Combo i an dieser Hälfte liegt
bool comboKeyIsLocal(uint8_t i, uint8_t k) {
  if (!comboIsBilateral(i)) return true;
  if (k > 1) return false;
  bool left = (userCombos[i].sideFlags & (k == 0 ? COMBO_SIDE_KEY1_LEFT : COMBO_SIDE_KEY2_LEFT)) != 0;
  return left == (DEVICE_IS_LEFT != 0);
}

#include "DactylCombos.h"

uint8_t comboLayerForKey(uint8_t r, uint8_t c) {
  if (comboPress.layer1[r][c] > 0) return (uint8_t)(comboPress.layer1[r][c] - 1);
  return getActiveLayer();
}

// true, wenn Taste k der Combo i gedrückt ist (lokal: Matrix, andere Hälfte: gemeldeter Zustand)
bool comboKeyPressed(uint8_t i, uint8_t k) {
  uint8_t r = comboKeyRow(i, k), c = comboKeyCol(i, k);
  return comboKeyIsLocal(i, k) ? keyState[r][c] : comboRemote.down[r][c];
}

unsigned long comboKeyTime(uint8_t i, uint8_t k) {
  uint8_t r = comboKeyRow(i, k), c = comboKeyCol(i, k);
  return comboKeyIsLocal(i, k) ? keyPressTime[r][c] : comboRemote.time[r][c];
}

// true, wenn (r, c) eine Taste dieser Hälfte in der Combo i ist (zwei oder drei Tasten; eine Taste der anderen Hälfte nie)
bool comboContainsKey(uint8_t i, uint8_t r, uint8_t c) {
  for (uint8_t k = 0; k < comboKeyCount(i); k++) {
    if (comboKeyIsLocal(i, k) && comboKeyRow(i, k) == r && comboKeyCol(i, k) == c) return true;
  }
  return false;
}

// Zeitfenster der Combo i in ms: eigenes Fenster oder das globale comboTimeoutMs (windowMs = 0)
unsigned long comboWindowMs(uint8_t i) {
  return userCombos[i].windowMs ? userCombos[i].windowMs : comboTimeoutMs;
}

// Wartezeit, bis eine gepufferte Taste (r, c) als Einzeltaste ausgeht: das größte Fenster der Combos, die auf der
// Ebene des Drucks gelten und die Taste enthalten. Ohne solche Combo gilt comboTimeoutMs. Eine Hälften-Combo wartet
// zusätzlich COMBO_SPLIT_GRACE_MS (Laufzeit der Pakete zwischen den Hälften), links zweimal (Hin- und Rückweg des Treffers).
unsigned long comboBufferMs(uint8_t r, uint8_t c) {
  uint8_t layer = comboLayerForKey(r, c);
  unsigned long ms = 0;
  for (uint8_t i = 0; i < numCombos; i++) {
    if (comboContainsKey(i, r, c) && comboAppliesOnLayer(i, layer)) {
      // Links zusätzlich der Rückweg des Treffers: ein Treffer am Fensterende erreicht die linke Taste erst nach COMBO_CONSUMED
      unsigned long w = comboWindowMs(i) + (comboIsBilateral(i) ? COMBO_SPLIT_GRACE_MS * (DEVICE_IS_LEFT ? 2 : 1) : 0);
      if (w > ms) ms = w;
    }
  }
  return ms ? ms : comboTimeoutMs;
}

// true, wenn zwei Druckzeitpunkte höchstens window ms auseinander liegen (Überlauf-sicher)
static inline bool comboTimesWithin(unsigned long t1, unsigned long t2, unsigned long window) {
  return (unsigned long)(t1 - t2) <= window || (unsigned long)(t2 - t1) <= window;
}

// true, wenn alle Tasten der Combo i gedrückt sind und paarweise im Fenster der Combo gedrückt wurden
bool comboKeysInWindow(uint8_t i) {
  // Der Master stempelt die linke Taste bei Ankunft: die Laufzeit der Pakete zählt zum Fenster einer Hälften-Combo
  unsigned long w = comboWindowMs(i) + (comboIsBilateral(i) ? COMBO_SPLIT_GRACE_MS : 0);
  unsigned long t1 = comboKeyTime(i, 0), t2 = comboKeyTime(i, 1);
  if (!comboTimesWithin(t1, t2, w)) return false;
  if (!comboHasThirdKey(i)) return true;
  unsigned long t3 = comboKeyTime(i, 2);
  return comboTimesWithin(t1, t3, w) && comboTimesWithin(t2, t3, w);
}

// true, wenn alle Tasten der Combo i gerade gedrückt sind (bei einer Hälften-Combo auch die gemeldete Taste der anderen Hälfte)
bool comboAllPressed(uint8_t i) {
  for (uint8_t k = 0; k < comboKeyCount(i); k++) {
    if (!comboKeyPressed(i, k)) return false;
  }
  return true;
}

// true, wenn alle Tasten der Combo i an dieser Hälfte gedrückt sind (die linke Hälfte kennt die Taste des Masters nicht)
bool comboLocalPressed(uint8_t i) {
  for (uint8_t k = 0; k < comboKeyCount(i); k++) {
    if (comboKeyIsLocal(i, k) && !keyState[comboKeyRow(i, k)][comboKeyCol(i, k)]) return false;
  }
  return true;
}

// true, wenn (r, c) eine lokale Taste einer Hälften-Combo ist, die auf der Ebene des Drucks gilt (layer < 8) bzw. auf irgendeiner (layer = 0xFF)
bool comboIsBilateralKey(uint8_t r, uint8_t c, uint8_t layer) {
  for (uint8_t i = 0; i < numCombos; i++) {
    if (comboIsBilateral(i) && comboContainsKey(i, r, c) && (layer == 0xFF || comboAppliesOnLayer(i, layer))) return true;
  }
  return false;
}

// Die linke Hälfte meldet Druck und Loslassen einer Taste, die zu einer Hälften-Combo gehört (der Master hat die Taste der anderen
// Seite nie gesehen). Der Master wertet beide Hälften aus. Ohne Combo auf der Ebene des Drucks sendet die Hälfte nichts.
void comboRemoteNoteKey(uint8_t r, uint8_t c, bool pressed, uint8_t layer) {
  if (!DEVICE_IS_LEFT) return;
  if (pressed) {
    if (!comboIsBilateralKey(r, c, layer)) return;
    comboReport.sent[r][c] = true;
    comboReport.refreshAt[r][c] = millis();
    COMBO_REMOTE_KEY_SEND(r, c, true, layer, 0);
  } else if (comboReport.sent[r][c]) {
    comboReport.sent[r][c] = false;
    COMBO_REMOTE_KEY_SEND(r, c, false, 0, 0);
  }
}

// Ebene des Drucks der Taste k der Combo i (gemeldete Ebene bei einer Taste der anderen Hälfte)
uint8_t comboKeyLayerOf(uint8_t i, uint8_t k) {
  uint8_t r = comboKeyRow(i, k), c = comboKeyCol(i, k);
  if (comboKeyIsLocal(i, k)) return comboLayerForKey(r, c);
  return comboRemote.layer1[r][c] > 0 ? (uint8_t)(comboRemote.layer1[r][c] - 1) : 0;
}

// true, wenn alle Tasten der Combo i auf einer Ebene der Maske gedrückt wurden: nur dann wurden sie gepuffert
bool comboOnMaskLayers(uint8_t i) {
  for (uint8_t k = 0; k < comboKeyCount(i); k++) {
    if (!comboAppliesOnLayer(i, comboKeyLayerOf(i, k))) return false;
  }
  return true;
}

// Eigene MO-Ebenen und eingerastete Ebenen als Bitmaske für den Layer-Abgleich
uint8_t localMomentaryLayerMask() {
  uint8_t m = 0;
  for (int l = 0; l < NUM_LAYERS && l < 8; l++) if (momentaryLayers[l]) m |= (uint8_t)(1u << l);
  if (autoMouseOn && autoMouseConfigured()) m |= (uint8_t)(1u << autoMouseLayer);   // die Auto-Mouse-Ebene gilt auf beiden Hälften
  return (uint8_t)(m | oslHeld);   // eine gehaltene OSL-Taste wirkt auf der anderen Hälfte wie MO_n
}
uint8_t toggleLayerMask() {
  uint8_t m = 0;
  for (int l = 1; l < NUM_LAYERS && l < 8; l++) if (toggleLayers[l]) m |= (uint8_t)(1u << l);
  return m;
}

uint8_t layerLockedMask = 0;   // von LAYER_LOCK eingerastete Ebenen (Bit n = Ebene n): layerTimeoutMs lässt sie stehen

// Layer-Zustand der anderen Hälfte übernehmen: ihre MO-Ebenen, mit setToggles auch die TG-Ebenen.
// Meldet einen Wechsel der aktiven Ebene als LAYER-Zeile (die App folgt ihr). Liefert true bei Wechsel.
bool applyRemoteLayerState(uint8_t momentary, bool setToggles, uint8_t toggles) {
  uint8_t before = getActiveLayer();
  remoteMomentaryLayers = momentary;
  if (setToggles) {
    uint8_t changed = (uint8_t)(toggleLayerMask() ^ (toggles & 0xFE));
    layerLockedMask &= (uint8_t)~changed;   // die andere Hälfte hat die Ebene gewechselt: ein eigener Lock gilt nicht mehr
    for (int l = 1; l < NUM_LAYERS && l < 8; l++) toggleLayers[l] = (toggles >> l) & 1;
  }
  uint8_t after = getActiveLayer();
  if (after == before) return false;
  Serial.printf("LAYER: SPLIT -> Layer %d\n", after);
  return true;
}

#include "DactylNumWord.h"

// -----------------------------------------------------------------------------
// Tap-Toggle-Ebenen (ACT_TT_BASE + n)
// -----------------------------------------------------------------------------
// Halten aktiviert die Ebene wie MO_n. Ein kurzer Tipp (kürzer als der Tapping-Term) merkt sich das Loslassen; ein zweiter
// Druck innerhalb des Tapping-Terms ab diesem Loslassen schaltet die Ebene wie TG_n um. Der Zustand liegt nur im RAM.
bool tapToggleArmed[NUM_LAYERS] = {false};
unsigned long tapTogglePressMs[NUM_LAYERS] = {0};
unsigned long tapToggleReleaseMs[NUM_LAYERS] = {0};
bool tapToggleSecond[NUM_LAYERS] = {false};   // der laufende Druck war der zweite Tipp (Toggle ausgelöst)
bool tapToggleHeld[NUM_LAYERS] = {false};     // die Taste ist gedrückt; nach tapToggleReset ändert ihr spätes Loslassen nichts
// Eine Taste je Ebene: der Zustand gilt je Ebene, nicht je Taste

void tapToggleReset() {
  for (int l = 0; l < NUM_LAYERS; l++) tapToggleArmed[l] = tapToggleSecond[l] = tapToggleHeld[l] = false;
}

// Abstand zweier Matrix-Zeiten; eine Zeit vor dem Bezug (nachgespieltes Ereignis) zählt als 0
static inline unsigned long tapToggleDelta(unsigned long now, unsigned long since) {
  return (long)(now - since) < 0 ? 0 : (unsigned long)(now - since);
}

// Gibt true zurück, wenn dieser Druck die Ebene umschaltet
bool tapTogglePress(uint8_t l, unsigned long now) {
  if (l >= NUM_LAYERS) return false;
  momentaryLayers[l] = true;
  tapToggleHeld[l] = true;
  tapTogglePressMs[l] = now;
  bool second = tapToggleArmed[l] && tapToggleDelta(now, tapToggleReleaseMs[l]) < tappingTermMs;
  tapToggleArmed[l] = false;
  tapToggleSecond[l] = second;
  if (!second) return false;
  if (l == 0) {
    for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
  } else {
    toggleLayers[l] = !toggleLayers[l];
  }
  return true;
}

void tapToggleRelease(uint8_t l, unsigned long now) {
  if (l >= NUM_LAYERS) return;
  momentaryLayers[l] = false;
  if (!tapToggleHeld[l]) return;   // nach tapToggleReset (RELEASE_ALL) merkt das späte Loslassen keinen Tipp vor
  tapToggleHeld[l] = false;
  bool wasSecond = tapToggleSecond[l];
  tapToggleSecond[l] = false;
  if (wasSecond) return;
  tapToggleArmed[l] = tapToggleDelta(now, tapTogglePressMs[l]) < tappingTermMs;
  tapToggleReleaseMs[l] = now;
}

#include "DactylTappingTermTune.h"

#include "DactylKeepAwake.h"

#include "DactylDeepSleep.h"

// Matrix-Test beenden (Config Mode, BLE-Trennung): läuft er, erfährt die App es über USB-Serial (MATRIX_TEST:OFF).
// Schlaf und das Signal des Masters setzen nur das Flag zurück; dort ist die Serial-Verbindung ohnehin weg.
// Rückgabe: true, wenn ein Test lief.
bool matrixTestEnd() {
  if (!matrixTestMode) return false;
  matrixTestSet(false);
  Serial.println("MATRIX_TEST:OFF");
  return true;
}

// Aus einem Callback (BLE-Task): Test sofort beenden, die Meldung druckt loop() (matrixTestOffService). Zwei Tasks
// auf Serial würden eine MATRIX_RAW-Zeile durchmischen.
volatile bool matrixTestOffPending = false;
void matrixTestEndDeferred() {
  if (!matrixTestMode) return;
  matrixTestSet(false);
  matrixTestOffPending = true;
}
void matrixTestOffService() {
  if (!matrixTestOffPending) return;
  matrixTestOffPending = false;
  Serial.println("MATRIX_TEST:OFF");
}

// Matrix-Test: eine Schalteränderung als MATRIX_RAW-Zeile auf USB-Serial (nie über BLE, kein sendConfigNotification)
void matrixTestEmit(char side, uint8_t row, uint8_t col, bool down) {
  char line[32];
  matrixRawFormat(line, sizeof(line), side, row, col, down);
  Serial.println(line);
}


// -----------------------------------------------------------------------------
// Clear-state key (ACT_CLEAR_STATE)
// -----------------------------------------------------------------------------

// -----------------------------------------------------------------------------
// One-Shot-Ebene (OSL_0 .. OSL_7)
// -----------------------------------------------------------------------------
// Tippen merkt die Ebene für den nächsten Tastendruck beider Hälften vor; danach ist sie gelöst. Ein zweites Tippen
// nimmt die Vormerkung zurück. Halten (länger als der Tapping-Term oder mit einer Taste dazwischen) wirkt wie MO_n und
// merkt nichts vor. Jede Hälfte führt ihre eigenen Vormerkungen (oslArmed) und spiegelt die der anderen (remoteOslArmed,
// SPLIT_OP_OSL). Verbraucht diese Hälfte eine Vormerkung der anderen, meldet sie das (oslUsedToSend), damit die Ebene
// nur einmal gilt. Die Zeitgrenzen gelten für das Spiegelbild: es verfällt ohne Paket und ein verbrauchtes Bit bleibt
// bis zur Bestätigung (Bit 0 im Zustand des Besitzers) oder OSL_IGNORE_MS gesperrt, sonst setzte ein altes Auffrischen
// es wieder.
#ifndef OSL_REMOTE_TIMEOUT_MS
#define OSL_REMOTE_TIMEOUT_MS 3000
#endif
#define OSL_IGNORE_MS 500

inline uint8_t oslBit(uint16_t action) { return (uint8_t)(1u << (action - ACT_OSL_BASE)); }

void oslAnnounce(uint8_t before) {
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: OSL -> Layer %d\n", after);
}

// Taste mit OSL gedrückt: die Ebene gilt wie bei MO_n, solange die Taste gehalten wird
// pressTime: Zeitpunkt des physischen Drucks der Taste (0 = unbekannt, dann jetzt). Eine OSL-Aktion, die erst nach
// dem Tapping-Term als Halte-Aktion aufgelöst wird, gilt so beim Loslassen als gehalten und merkt nichts vor.
// term: Tapping-Term der Taste (effectiveTapTerm, TAPTERMMAP); der Aufrufer löst ihn auf.
void oslPress(uint16_t action, unsigned long pressTime, uint16_t term) {
  uint8_t n = (uint8_t)(action - ACT_OSL_BASE), bit = oslBit(action);
  oslHeld |= bit;
  oslUsed &= (uint8_t)~bit;
  oslPressTime[n] = pressTime ? pressTime : millis();
  oslTerm[n] = term;
}

// Taste mit OSL losgelassen: ein kurzes Tippen ohne Taste dazwischen merkt vor oder nimmt zurück
void oslRelease(uint16_t action) {
  uint8_t n = (uint8_t)(action - ACT_OSL_BASE), bit = oslBit(action);
  uint8_t before = getActiveLayer();
  oslHeld &= (uint8_t)~bit;
  bool used = (oslUsed & bit) != 0;
  oslUsed &= (uint8_t)~bit;
  if (used || (unsigned long)(millis() - oslPressTime[n]) >= oslTerm[n]) {
    oslAnnounce(before);
    return;
  }
  unsigned long now = millis();
  // OSL_DOUBLE_TAP_LOCK: ein zweiter Tipp innerhalb des Tapping-Terms nach dem ersten rastet die Ebene ein (TG-Ebene wie
  // LAYER_LOCK); ein weiterer Tipp auf die Taste löst sie. OSL_0 rastet nicht ein (Ebene 0 ist immer die Basis).
  if (n > 0 && (layerLockedMask & bit) && toggleLayers[n]) {
    toggleLayers[n] = false;
    layerLockedMask &= (uint8_t)~bit;
  } else if (n > 0 && (oslArmed & bit) && (unsigned long)(now - oslTapEndMs[n]) < oslTerm[n]) {
    oslArmed &= (uint8_t)~bit;
    toggleLayers[n] = true;
    layerLockedMask |= bit;
  } else {
    oslArmed ^= bit;
    oslTapEndMs[n] = now;
  }
  oslAnnounce(before);
}

// Ein Tastendruck (a, b, c = Tipp-, Halte- und Doppel-Tipp-Aktion der Taste) verbraucht die Vormerkungen beider Hälften.
// Eine OSL-Taste verbraucht nichts. Der Aufrufer hat die Ebene der Taste schon aufgelöst.
void oslNoteKeyPress(uint16_t a, uint16_t b, uint16_t c) {
  if (isOslAction(a) || isOslAction(b) || isOslAction(c)) return;
  oslUsed |= oslHeld;
  // Hält die andere Hälfte eine Ebene (MO oder OSL), meldet dieser Druck sie ihr als benutzt: eine gehaltene OSL-Taste dort
  // merkt beim Loslassen nichts vor (schneller Akkord über beide Hälften innerhalb des Tapping-Terms)
  if (remoteMomentaryLayers) {
    oslUsedToSend |= remoteMomentaryLayers;
    remoteOslIgnoreMs = millis();
  }
  if (!(oslArmed | remoteOslArmed)) return;
  uint8_t before = getActiveLayer();
  oslArmed = 0;
  if (remoteOslArmed) {
    oslUsedToSend |= remoteOslArmed;
    remoteOslIgnore |= remoteOslArmed;
    remoteOslIgnoreMs = millis();
    remoteOslArmed = 0;
  }
  oslAnnounce(before);
}

// SPLIT_OP_OSL (Zustand): die Vormerkungen der anderen Hälfte
void applyRemoteOslState(uint8_t armed, unsigned long now) {
  uint8_t before = getActiveLayer();
  remoteOslIgnore &= armed;
  oslUsedToSend &= armed;
  remoteOslArmed = (uint8_t)(armed & ~remoteOslIgnore);
  remoteOslRxMs = now;
  oslAnnounce(before);
}

// SPLIT_OP_OSL (verbraucht): die andere Hälfte hat Vormerkungen dieser Hälfte verbraucht
void applyRemoteOslUsed(uint8_t mask) {
  uint8_t before = getActiveLayer();
  oslUsed |= (uint8_t)(mask & oslHeld);   // die andere Hälfte hat getippt, während die OSL-Taste hier gehalten wird
  oslArmed &= (uint8_t)~mask;
  oslAnnounce(before);
}

// Ohne Paket der anderen Hälfte verfällt ihr Spiegelbild (Hälfte aus, Deep Sleep oder Funkausfall)
void oslExpireRemote(unsigned long now) {
  if ((remoteOslIgnore || oslUsedToSend) && (unsigned long)(now - remoteOslIgnoreMs) >= OSL_IGNORE_MS) {
    remoteOslIgnore = 0;
    oslUsedToSend = 0;
  }
  if (remoteOslArmed && (unsigned long)(now - remoteOslRxMs) >= OSL_REMOTE_TIMEOUT_MS) {
    uint8_t before = getActiveLayer();
    remoteOslArmed = 0;
    oslAnnounce(before);
  }
}

// oneShotTimeoutMs (0 = aus): eine eigene Vormerkung ohne verbrauchenden Druck verfällt nach dieser Zeit. Jede Änderung von
// oslArmed startet die Frist neu. Das Spiegelbild der anderen Hälfte verfällt dort selbst und meldet das per SPLIT_OP_OSL.
void oslExpireLocal(unsigned long now) {
  if (oslArmed != oslSeenArmed) {
    oslSeenArmed = oslArmed;
    oslArmedMs = now;
    return;
  }
  if (oneShotTimeoutMs == 0 || oslArmed == 0 || (unsigned long)(now - oslArmedMs) < oneShotTimeoutMs) return;
  uint8_t before = getActiveLayer();
  oslArmed = oslSeenArmed = 0;
  oslAnnounce(before);
}

// Spiegelbild der anderen Hälfte löschen (Link-Ausfall, RELEASE_ALL der anderen Hälfte)
void oslClearRemote() {
  uint8_t before = getActiveLayer();
  remoteOslArmed = 0;
  remoteOslIgnore = 0;
  oslUsedToSend = 0;
  oslAnnounce(before);
}

// Leader (ACT_LEADER): laufende Erfassung und die Tasten, die sie verbraucht hat. Eine verbrauchte Taste sendet weder beim
// Drücken noch beim Loslassen etwas; ihr Merker gilt bis zum physischen Loslassen.
static LeaderState leaderState;
bool leaderConsumed[NUM_ROWS][NUM_COLS];
// Leader-Taste als Combo-Kandidat: die Erfassung beginnt erst, wenn keine Combo sie verbraucht (Loslassen oder Combo-Fenster)
bool leaderBuffered[NUM_ROWS][NUM_COLS];
// Key-Lock-Taste als Combo-Kandidat: die Vormerkung beginnt erst, wenn keine Combo sie verbraucht (Loslassen oder Combo-Fenster)
bool keyLockBuffered[NUM_ROWS][NUM_COLS];

void leaderReset() { leaderState.reset(); }

// Alle gesperrten Eingaben lösen und die Vormerkung löschen (Standby); RELEASE_ALL, Link-Ausfall, Host-Verlust
// und Config Mode erledigen das in SplitArbitratedKeyboard selbst
void keyLockReleaseAll() { bleKeyboard.keyLockReleaseAll(); }

// Swap hands (ACT_SWAP_HANDS): gehaltene Taste, Vormerkung für den nächsten Druck und Einrastung.
// swapMirrorCol() ist eine Involution: Fingerzeilen c -> FINGER_COLS - 1 - c, Daumenreihe nach Tabelle.
uint8_t swapHeldKeys = 0;
bool swapKeyDown[NUM_ROWS][NUM_COLS] = {};
bool swapArmed = false;
bool swapLocked = false;
bool swapUsedInHold = false;
unsigned long swapLastTapMs = 0;
bool swapLastTapValid = false;
// Zeit des Matrix-Ereignisses (Scan-Zeit, auch beim Nachspielen); 0 = keine, dann gilt millis()
unsigned long swapEventMs = 0;

// Ein Druck einer anderen Taste verbraucht die Vormerkung, unterbricht das Doppel-Tippen und macht das Halten zum Nicht-Tipp
inline void swapNoteKeyPress();

inline bool swapActive() { return swapHeldKeys > 0 || swapArmed || swapLocked; }

inline uint8_t swapMirrorCol(uint8_t r, uint8_t c) {
  static const uint8_t thumbMirror[7] = SWAP_THUMB_MIRROR;
  if (r >= FINGER_ROWS) return c < 7 ? thumbMirror[c] : c;
  return c < FINGER_COLS ? (uint8_t)(FINGER_COLS - 1 - c) : c;
}

inline void swapNoteKeyPress() {
  swapArmed = false;
  swapLastTapValid = false;
  if (swapHeldKeys > 0) swapUsedInHold = true;
}

void swapClearAll() {
  swapHeldKeys = 0;
  for (int r = 0; r < NUM_ROWS; r++)
    for (int c = 0; c < NUM_COLS; c++) swapKeyDown[r][c] = false;
  swapArmed = swapLocked = swapUsedInHold = swapLastTapValid = false;
  swapLastTapMs = 0;
  swapEventMs = 0;
}

// Alle Vormerkungen löschen (RELEASE_ALL, Link-Ausfall, Verlust des Hosts, Config Mode)
void oslClearAll() {
  swapClearAll();
  numWordReset();
  autoMouseStop();
  ttReset();
  tapToggleReset();
  keepAwakeStop();
  deepSleepClear();
  comboRemoteClear();
  // Die Leader-Erfassung endet an denselben Stellen
  leaderReset();
  uint8_t before = getActiveLayer();
  oslArmed = 0;
  // Die Vormerkungen der anderen Hälfte meldet diese Hälfte als verbraucht: sonst setzte deren Auffrischen sie wieder
  oslUsedToSend = remoteOslArmed;
  remoteOslIgnore = remoteOslArmed;
  remoteOslIgnoreMs = millis();
  remoteOslArmed = 0;
  oslAnnounce(before);
}

// Ermittelt Tap-, Halte- und Doppel-Tipp-Aktion einer Taste inkl. transparentem Fallback auf Layer 0.
// Transparent ist eine Taste nur, wenn alle drei Aktionen 0 sind. Eine Taste nur mit Halte-Aktion
// (Tap = 0) verhält sich wie eine normale Taste. Doppel-Tipp ohne Tap-Aktion bleibt ohne Wirkung.
// ttapAct (TTAPMAP): Dreifach-Tipp-Aktion. Sie wirkt nur mit einer Tap- und einer Doppel-Tipp-Aktion; sie erbt
// von Ebene 0 zusammen mit den anderen Aktionen.
void resolveKeyActions(uint8_t layer, uint8_t r, uint8_t c, uint16_t &tapAct, uint16_t &holdAct, uint16_t &dtapAct, uint16_t &ttapAct) {
  tapAct = KEYMAP[layer][r][c];
  holdAct = HOLDMAP[layer][r][c];
  dtapAct = DTAPMAP[layer][r][c];
  ttapAct = TTAPMAP[layer][r][c];
  if (tapAct == 0 && holdAct == 0 && dtapAct == 0) {
    tapAct = KEYMAP[0][r][c];
    holdAct = HOLDMAP[0][r][c];
    dtapAct = DTAPMAP[0][r][c];
    ttapAct = TTAPMAP[0][r][c];
  }
  if (tapAct == 0) dtapAct = 0;
  if (dtapAct == 0) ttapAct = 0;
  if (tapAct == 0 && holdAct != 0) {
    tapAct = holdAct;
    holdAct = 0;
  }
}

void resolveKeyActions(uint8_t layer, uint8_t r, uint8_t c, uint16_t &tapAct, uint16_t &holdAct, uint16_t &dtapAct) {
  uint16_t ttapAct;
  resolveKeyActions(layer, r, c, tapAct, holdAct, dtapAct, ttapAct);
}

void resolveKeyActions(uint8_t layer, uint8_t r, uint8_t c, uint16_t &tapAct, uint16_t &holdAct) {
  uint16_t dtapAct;
  resolveKeyActions(layer, r, c, tapAct, holdAct, dtapAct);
}

// Eigener Tapping-Term der Taste auf der aktiven Ebene (0 = Wert der Hälfte). Gleiche Auflösung wie
// resolveKeyActions: eine Taste ohne jede Aktion auf der Ebene erbt Aktionen und Term von Ebene 0.
uint16_t resolveKeyTapTerm(uint8_t layer, uint8_t r, uint8_t c) {
  if (layer > 0 && KEYMAP[layer][r][c] == 0 && HOLDMAP[layer][r][c] == 0 && DTAPMAP[layer][r][c] == 0) layer = 0;
  return TAPTERMMAP[layer][r][c];
}

// Gültiger Wert für TAPTERMMAP: 0 (Wert der Hälfte) oder TAPPING_TERM_MIN_MS..TAPPING_TERM_MAX_MS
bool isValidKeyTapTerm(int ms) {
  return ms == 0 || (ms >= TAPPING_TERM_MIN_MS && ms <= TAPPING_TERM_MAX_MS);
}

// Eigene Hold-Tap-Variante der Taste auf der aktiven Ebene (0 = holdTapMode der Hälfte). Gleiche Auflösung wie
// resolveKeyTapTerm: eine Taste ohne jede Aktion auf der Ebene erbt Aktionen und Variante von Ebene 0.
uint8_t resolveKeyHoldFlavor(uint8_t layer, uint8_t r, uint8_t c) {
  if (layer > 0 && KEYMAP[layer][r][c] == 0 && HOLDMAP[layer][r][c] == 0 && DTAPMAP[layer][r][c] == 0) layer = 0;
  return (uint8_t)HOLDFLAVORMAP[layer][r][c];
}

// Gültiger Wert für HOLDFLAVORMAP: 0 (Wert der Hälfte) oder 1..HOLD_FLAVOR_MAX
bool isValidKeyHoldFlavor(int f) {
  return f >= 0 && f <= HOLD_FLAVOR_MAX;
}

// Eigener Quick-Tap-Term der Taste auf der aktiven Ebene (0 = Wert der Hälfte, 1 = aus). Gleiche Auflösung wie
// resolveKeyTapTerm: eine Taste ohne jede Aktion auf der Ebene erbt Aktionen und Wert von Ebene 0.
uint16_t resolveKeyQuickTap(uint8_t layer, uint8_t r, uint8_t c) {
  if (layer > 0 && KEYMAP[layer][r][c] == 0 && HOLDMAP[layer][r][c] == 0 && DTAPMAP[layer][r][c] == 0) layer = 0;
  return QUICKTAPMAP[layer][r][c];
}

// Gültiger Wert für QUICKTAPMAP: 0 (Wert der Hälfte), 1 (aus) oder QUICK_TAP_KEY_MIN_MS..QUICK_TAP_MAX_MS
bool isValidKeyQuickTap(int v) {
  return v == 0 || v == QUICK_TAP_KEY_OFF || (v >= QUICK_TAP_KEY_MIN_MS && v <= QUICK_TAP_MAX_MS);
}

// Wirksames Quick-Tap-Fenster in ms (0 = aus): der eigene Wert der Taste, sonst quickTapMs der Hälfte
static inline uint16_t effectiveQuickTap(uint16_t keyValue) {
  if (keyValue == QUICK_TAP_KEY_OFF) return 0;
  return keyValue != 0 ? keyValue : quickTapMs;
}

// Eine der beiden Tasten der physischen Config-Combo (rechts R0C0/R4C5, links R0C5/R4C0)
bool isConfigComboKey(uint8_t r, uint8_t c) {
  return (r == CONFIG_COMBO_R1 && c == CONFIG_COMBO_C1) || (r == CONFIG_COMBO_R2 && c == CONFIG_COMBO_C2);
}

// Solange beide Config-Combo-Tasten gehalten werden, senden diese beiden Tasten nichts an den Host
bool isConfigComboSuppressed(uint8_t r, uint8_t c) {
  return keyState[CONFIG_COMBO_R1][CONFIG_COMBO_C1] && keyState[CONFIG_COMBO_R2][CONFIG_COMBO_C2] &&
    ((r == CONFIG_COMBO_R1 && c == CONFIG_COMBO_C1) || (r == CONFIG_COMBO_R2 && c == CONFIG_COMBO_C2));
}

bool isComboCandidateKey(uint8_t r, uint8_t c);
bool wasComboRecentlyActive(uint8_t r, uint8_t c);

// Consumer-Aktion (Media, Globe, Helligkeit, Mission Control, Launchpad) und Maus-Rad-Aktion
// isMediaAction, isMouseKeyAction, isWheelAction, isWheelPanAction: DactylActions.h

// Der Consumer-Report zur Aktion oder nullptr
const uint8_t *mediaKeyForAction(uint16_t a) {
  switch (a) {
    case ACT_MEDIA_PLAY_PAUSE: return KEY_MEDIA_PLAY_PAUSE;
    case ACT_MEDIA_MUTE: return KEY_MEDIA_MUTE;
    case ACT_MEDIA_VOLUME_UP: return KEY_MEDIA_VOLUME_UP;
    case ACT_MEDIA_VOLUME_DOWN: return KEY_MEDIA_VOLUME_DOWN;
    case ACT_MEDIA_NEXT_TRACK: return KEY_MEDIA_NEXT_TRACK;
    case ACT_MEDIA_PREVIOUS_TRACK: return KEY_MEDIA_PREVIOUS_TRACK;
    case ACT_MEDIA_STOP: return KEY_MEDIA_STOP;
    case ACT_MAC_GLOBE: return KEY_MEDIA_GLOBE;
    case ACT_MEDIA_BRIGHTNESS_UP: return KEY_MEDIA_BRIGHTNESS_UP;
    case ACT_MEDIA_BRIGHTNESS_DOWN: return KEY_MEDIA_BRIGHTNESS_DOWN;
    case ACT_MEDIA_MISSION_CONTROL: return KEY_MEDIA_MISSION_CONTROL;
    case ACT_MEDIA_LAUNCHPAD: return KEY_MEDIA_LAUNCHPAD;
    default: return nullptr;
  }
}

// Ein Schritt in Richtung der Rad-Aktion (Hoch/Rechts positiv)
void wheelSend(uint16_t a, int8_t step) {
  autoMouseNote(millis());
  if (a == ACT_MOUSE_WHEEL_UP) bleKeyboard.mouseScroll(step);
  else if (a == ACT_MOUSE_WHEEL_DOWN) bleKeyboard.mouseScroll(-step);
  else if (a == ACT_MOUSE_WHEEL_RIGHT) bleKeyboard.mousePan(step);
  else if (a == ACT_MOUSE_WHEEL_LEFT) bleKeyboard.mousePan(-step);
}

// -----------------------------------------------------------------------------
// Tastenpaare (ACT_KEY_PAIR_BASE + Index): eine Taste drückt zwei Tasten gleichzeitig
// -----------------------------------------------------------------------------
bool isValidKeyPairMemberCode(uint16_t code) {
  return (code >= 1 && code <= 0xFF) ||
         isMediaAction(code) || isMouseKeyAction(code);
}

// Liefert das Paar zur Aktion oder nullptr, wenn der Index nicht (mehr) belegt ist
const KeyPair* keyPairForAction(uint16_t action) {
  if (!isKeyPairAction(action)) return nullptr;
  uint8_t idx = action - ACT_KEY_PAIR_BASE;
  if (idx >= numKeyPairs || userKeyPairs[idx].first == 0 || userKeyPairs[idx].second == 0) return nullptr;
  return &userKeyPairs[idx];
}

void pressKeyPairMember(uint16_t code) {
  if (code >= 1 && code <= 0xFF) {
    bleKeyboard.press((uint8_t)code);
  } else if (const uint8_t *media = mediaKeyForAction(code)) {
    bleKeyboard.press(media);
  } else if (isMouseKeyAction(code)) {
    if (code == ACT_MOUSE_LEFT) bleKeyboard.mousePress(MOUSE_BUTTON_LEFT);
    else if (code == ACT_MOUSE_RIGHT) bleKeyboard.mousePress(MOUSE_BUTTON_RIGHT);
    else if (code == ACT_MOUSE_MIDDLE) bleKeyboard.mousePress(MOUSE_BUTTON_MIDDLE);
    else wheelSend(code, 1);
  }
}

void releaseKeyPairMember(uint16_t code) {
  if (code >= 1 && code <= 0xFF) {
    bleKeyboard.release((uint8_t)code);
  } else if (const uint8_t *media = mediaKeyForAction(code)) {
    bleKeyboard.release(media);
  } else if (code >= ACT_MOUSE_LEFT && code <= ACT_MOUSE_MIDDLE) {
    if (code == ACT_MOUSE_LEFT) bleKeyboard.mouseRelease(MOUSE_BUTTON_LEFT);
    else if (code == ACT_MOUSE_RIGHT) bleKeyboard.mouseRelease(MOUSE_BUTTON_RIGHT);
    else bleKeyboard.mouseRelease(MOUSE_BUTTON_MIDDLE);
  }
}

// Erste Taste zuerst drücken (z. B. Shift vor "."), dann die zweite
bool pressKeyPair(uint16_t action) {
  const KeyPair* p = keyPairForAction(action);
  if (!p) return false;
  pressKeyPairMember(p->first);
  pressKeyPairMember(p->second);
  return true;
}

// In umgekehrter Reihenfolge loslassen, damit kein Zeichen ohne Modifier ankommt
void releaseKeyPair(uint16_t action) {
  const KeyPair* p = keyPairForAction(action);
  if (!p) return;
  releaseKeyPairMember(p->second);
  releaseKeyPairMember(p->first);
}

void tapKeyPair(uint16_t action) {
  if (!pressKeyPair(action)) return;
  delay(5);
  releaseKeyPair(action);
}

void releaseHeldKeyPairs();

// -----------------------------------------------------------------------------
// Umlaute (ACT_UMLAUT_BASE + Index): Zeichenfolge für das macOS-Layout "U.S."
// -----------------------------------------------------------------------------
// true, wenn (r, c) zu einer aktiven Combo gehört: deren Tasten sind verbraucht (releaseAll), ihre
// pressedAction ist nicht am Host gedrückt
bool isActiveComboMember(uint8_t r, uint8_t c) {
  for (uint8_t i = 0; i < numCombos; i++) {
    if (!comboRuntime[i].active) continue;
    if (comboContainsKey(i, r, c)) return true;
  }
  return false;
}

// Bitmaske der Modifier (Bit i = Code 0x80 + i), die diese Hälfte gerade am Host hält: Tasten, Tastenpaare
// und Combos mit MODIFIER_HOLD. Große und gesetzte ASCII-Zeichen ('A', '!') halten implizit das linke Shift.
uint8_t heldModifierMask() {
  uint8_t mask = 0;
  auto add = [&mask](uint16_t code) {
    if (code >= KEY_LEFT_CTRL && code <= KEY_RIGHT_GUI) mask |= (uint8_t)(1 << (code - KEY_LEFT_CTRL));
    else if (code > 0 && code < 0x80 && (dactylAsciiToHid((uint8_t)code) & DACTYL_ASCII_SHIFT))
      mask |= (uint8_t)(1 << (KEY_LEFT_SHIFT - KEY_LEFT_CTRL));
  };
  for (int r = 0; r < NUM_ROWS; r++) {
    for (int c = 0; c < NUM_COLS; c++) {
      if (!keySentToHost[r][c] || isActiveComboMember(r, c) || leaderConsumed[r][c]) continue;   // eine verbrauchte Leader-Taste hält am Host nichts
      uint16_t act = pressedAction[r][c];
      const KeyPair* p = keyPairForAction(act);
      if (p) {
        add(p->first);
        add(p->second);
      } else {
        add(act);
      }
    }
  }
  for (uint8_t i = 0; i < numCombos; i++) {
    if (comboRuntime[i].active && userCombos[i].behavior == 1) add(userCombos[i].action);
  }
  return mask;
}

// Tottaste Alt + u, danach der Vokal; Großbuchstaben über das ASCII-Zeichen (Shift implizit). ß = Alt + s.
// Gehaltene Modifier (z. B. Shift) werden vorher gelöst und danach wiederhergestellt: sonst käme Alt + Shift + u
// an, und das Release der Folge löste ein gehaltenes Alt.
void sendUmlaut(uint16_t action) {
  static const char vowels[NUM_UMLAUT_ACTIONS] = { 'a', 'o', 'u', 'A', 'O', 'U', 0 };
  if (!isUmlautAction(action)) return;
  char vowel = vowels[action - ACT_UMLAUT_BASE];
  uint8_t held = heldModifierMask();
  for (uint8_t i = 0; i < 8; i++) {
    if (held & (1 << i)) bleKeyboard.release((uint8_t)(KEY_LEFT_CTRL + i));
  }
  bleKeyboard.press(KEY_LEFT_ALT);
  bleKeyboard.press(vowel ? 'u' : 's');
  delay(5);
  bleKeyboard.release(vowel ? 'u' : 's');
  bleKeyboard.release(KEY_LEFT_ALT);
  if (vowel) {
    delay(5);
    bleKeyboard.press(vowel);
    delay(5);
    bleKeyboard.release(vowel);
  }
  for (uint8_t i = 0; i < 8; i++) {
    if (held & (1 << i)) bleKeyboard.press((uint8_t)(KEY_LEFT_CTRL + i));
  }
}

// -----------------------------------------------------------------------------
// One-Shot-Modifier und Caps Word: den Zustand führt der Master (DactylOneShot.h, SplitArbitratedKeyboard)
// -----------------------------------------------------------------------------
// Caps Word als Combo-Kandidat: Druck mit Host gepuffert, Umschalten steht aus (Loslassen oder Combo-Fenster)
bool capsWordBuffered[NUM_ROWS][NUM_COLS] = {};

uint8_t oneShotMaskForAction(uint16_t action) {
  return isOneShotAction(action) ? (uint8_t)(1u << (action - ACT_ONE_SHOT_BASE)) : 0;
}

#include "DactylMacros.h"

#include "DactylMouse.h"

// -----------------------------------------------------------------------------
// Repeat (ACT_REPEAT): die zuletzt ausgeführte Aktion noch einmal
// -----------------------------------------------------------------------------
// Aufgezeichnet wird die aufgelöste Aktion (nicht die Matrix-Position): Zeichen, Medien, Maus, Tastenpaare,
// Umlaute, Makros, One-Shot, Caps Word und Combo-Aktionen. Nicht aufgezeichnet werden Layer-Aktionen, reine
// Modifier (sonst wiederholte "Shift halten" nur Shift) und REPEAT selbst.
uint16_t lastRepeatAction = 0;
// Je Taste: die beim Drücken aufgelöste Aktion und ob die andere Hälfte sie ausführt
uint16_t repeatResolved[NUM_ROWS][NUM_COLS] = {};
bool repeatRemote[NUM_ROWS][NUM_COLS] = {};

// Umschalter für Texthilfen im Master-Zustand: Caps Word und Satzanfang groß
void sendTextToggle(uint16_t a) {
  if (a == ACT_SENTENCE_CASE) bleKeyboard.sentenceCaseToggle();
  else bleKeyboard.capsWordToggle();
}

bool isRepeatableAction(uint16_t a) {
  if (a == 0 || isRepeatKeyAction(a)) return false;
  if (a <= 0xFF) return a < KEY_LEFT_CTRL || a > KEY_RIGHT_GUI;
  return actionRepeatable(a);
}

void recordRepeatAction(uint16_t a) {
  // Eine Aktion zählt nur, wenn sie den Host erreicht: ohne Mac oder im Config Mode ist nichts passiert
  if (isConfigMode || !bleKeyboard.isConnected()) return;
  if (!isRepeatableAction(a)) return;
  lastRepeatAction = a;
  REPEAT_RECORDED();
}

// Die Wiederholung drücken. Aufrufer prüfen Host und Config Mode nicht: hier wird beides geprüft.
void repeatPress(uint16_t a) {
  if (isConfigMode || !bleKeyboard.isConnected()) return;
  if (isMediaAction(a)) {
    if (a == ACT_MAC_GLOBE) bleKeyboard.press(KEY_MEDIA_GLOBE);
    else bleKeyboard.write(mediaKeyForAction(a));
  } else if (isMouseKeyAction(a)) {
    if (a == 0x130) bleKeyboard.mousePress(MOUSE_BUTTON_LEFT);
    else if (a == 0x131) bleKeyboard.mousePress(MOUSE_BUTTON_RIGHT);
    else if (a == 0x132) bleKeyboard.mousePress(MOUSE_BUTTON_MIDDLE);
    else wheelSend(a, 1);
  } else if (isKeyPairAction(a)) {
    pressKeyPair(a);
  } else if (isMacroAction(a)) {
    startMacro(a, millis());
  } else if (isUmlautAction(a)) {
    sendUmlaut(a);
  } else if (isOneShotAction(a)) {
    bleKeyboard.oneShotPress(oneShotMaskForAction(a));
  } else if (isTextToggleAction(a)) {
    sendTextToggle(a);
  } else if (a > 0 && a <= 0xFF) {
    bleKeyboard.press((uint8_t)a);
  }
}

// Die Wiederholung loslassen (Einmal-Aktionen wie Medien, Umlaute, Makros und Scrollen haben nichts zu lösen)
void repeatRelease(uint16_t a) {
  if (isConfigMode || !bleKeyboard.isConnected()) return;
  if (a == 0x127) {
    bleKeyboard.release(KEY_MEDIA_GLOBE);
  } else if (a >= 0x130 && a <= 0x132) {
    if (a == 0x130) bleKeyboard.mouseRelease(MOUSE_BUTTON_LEFT);
    else if (a == 0x131) bleKeyboard.mouseRelease(MOUSE_BUTTON_RIGHT);
    else bleKeyboard.mouseRelease(MOUSE_BUTTON_MIDDLE);
  } else if (isKeyPairAction(a)) {
    releaseKeyPair(a);
  } else if (isOneShotAction(a)) {
    bleKeyboard.oneShotRelease(oneShotMaskForAction(a));
  } else if (a > 0 && a <= 0xFF) {
    bleKeyboard.release((uint8_t)a);
  }
}

// Alternate repeat: eigene Paare zuerst, dann die feste Tabelle
inline uint16_t altRepeatResolve(uint16_t a) {
  uint16_t custom = altRepeatCustom(userAltRepeats, numAltRepeats, a);
  return custom ? custom : altRepeatAction(a);
}

// REPEAT-Taste (r, c) drückt: die andere Hälfte führt aus (Hook) oder diese Hälfte wiederholt ihre Aktion
// alt (ALT_REPEAT): das Gegenteil der letzten Aktion; ohne Gegenteil geschieht nichts
bool repeatStartAt(uint8_t r, uint8_t c, bool alt = false) {
  repeatResolved[r][c] = 0;
  repeatRemote[r][c] = false;
  if (REPEAT_REMOTE_PRESS(r, c, alt)) {
    repeatRemote[r][c] = true;
    return true;
  }
  uint16_t a = alt ? altRepeatResolve(lastRepeatAction) : lastRepeatAction;
  if (a == 0) return false;
  repeatResolved[r][c] = a;
  repeatPress(a);
  return true;
}

void repeatStopAt(uint8_t r, uint8_t c) {
  if (repeatRemote[r][c]) {
    repeatRemote[r][c] = false;
    REPEAT_REMOTE_RELEASE(r, c);
  } else if (repeatResolved[r][c]) {
    repeatRelease(repeatResolved[r][c]);
  }
  repeatResolved[r][c] = 0;
}

// -----------------------------------------------------------------------------
// Aktionen ausführen (Tastendruck / Loslassen einer aufgelösten Aktion)
// -----------------------------------------------------------------------------
// Layer lock (ACT_LAYER_LOCK): die höchste gehaltene MO-Ebene (lokal oder von der anderen Hälfte) wird zur
// TG-Ebene; ist sie schon eingerastet, löst der Druck sie. Ohne gehaltene MO-Ebene löst der Druck alle
// eingerasteten Ebenen. Gibt die neue aktive Ebene zurück. Die TG-Ebenen gleicht der Layer-Abgleich ab.
uint8_t applyLayerLock() {
  int held = 0;
  for (int l = NUM_LAYERS - 1; l > 0; l--) {
    if (l < 8 && (momentaryLayers[l] || (remoteMomentaryLayers & (1u << l)) || (oslHeld & (1u << l)))) { held = l; break; }
  }
  if (held > 0) {
    toggleLayers[held] = !toggleLayers[held];
    if (toggleLayers[held]) layerLockedMask |= (uint8_t)(1u << held);
    else layerLockedMask &= (uint8_t)~(1u << held);
  } else {
    for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
    layerLockedMask = 0;
  }
  return getActiveLayer();
}

// Druck von ACT_CLEAR_STATE: stoppt Makro und Mausbewegung, löst alle gehaltenen Tasten, rastet jede Ebene aus und beendet
// One-Shot-Ebenen, Num Word, Swap hands, Leader, Keep-awake sowie (über bleKeyboard.clearState) One-Shot-Modifier,
// Caps Word und Satzanfang groß. Die Tapping-Term-Tasten und eine Deep-sleep-Anforderung räumt oslClearAll.
void clearStatePress() {
  uint8_t before = getActiveLayer();
  stopMacro(false);
  resetMouseMove();
  oslClearAll();
  for (int i = 1; i < NUM_LAYERS; i++) toggleLayers[i] = false;
  layerLockedMask = 0;
  if (!isConfigMode && bleKeyboard.isConnected()) bleKeyboard.releaseAll();
  bleKeyboard.clearState();
  uint8_t after = getActiveLayer();
  if (after != before) Serial.printf("LAYER: CLEAR_STATE -> Layer %d\n", after);
}

// -----------------------------------------------------------------------------
// Leader-Folgen (ACT_LEADER): nach der Leader-Taste sammelt die Hälfte bis zu LEADER_MAX_KEYS Tasten
// -----------------------------------------------------------------------------
static inline unsigned long effectiveLeaderTimeout() {
  return leaderTimeoutMs != 0 ? leaderTimeoutMs : LEADER_TIMEOUT_DEFAULT_MS;
}

// Die Aktion einer passenden Folge ausführen: Tastencode (Tipp), Tastenpaar (Tipp) oder Makro
void leaderRunAction(uint16_t action) {
  if (isConfigMode || !bleKeyboard.isConnected()) return;
  if (isKeyPairAction(action)) tapKeyPair(action);
  else if (isMacroAction(action)) startMacro(action, millis());
  else if (leaderKeyCodeValid(action)) bleKeyboard.write((uint8_t)action);
}

// Zeit abgelaufen: eine Folge, die genau den erfassten Tasten entspricht (und länger weitergehen könnte), läuft jetzt;
// sonst passiert nichts. Die Erfassung endet in jedem Fall.
void leaderExpire(unsigned long now) {
  if (!leaderState.timedOut(now, effectiveLeaderTimeout())) return;
  int idx = leaderState.count > 0 ? leaderFindExact(userLeaderSeqs, numLeaderSeqs, leaderState.keys, leaderState.count) : -1;
  uint16_t act = idx >= 0 ? userLeaderSeqs[idx].action : 0;
  leaderState.reset();
  if (act != 0) leaderRunAction(act);
}

bool anyTapHoldPending();
bool anyDoubleTapWaiting();
bool deferredKeysWaiting();

// Solange eine Taste auf ihre Entscheidung wartet (Mod-Tap, Doppel-Tipp, Warteschlange), läuft die Erfassung nicht ab:
// die wartende Taste wurde rechtzeitig gedrückt und läuft später mit ihrer Anschlagzeit (leaderConsumeKey)
void leaderTick(unsigned long now) {
  if (leaderState.active && !anyTapHoldPending() && !anyDoubleTapWaiting() && !deferredKeysWaiting()) leaderExpire(now);
}

// true, wenn die Taste von der Erfassung verbraucht wurde: sie sendet nichts. Layer-, Medien- und Modifier-Tasten laufen
// durch und beenden die Erfassung nicht (z. B. eine Ebene halten, auf der die Folge liegt).
bool leaderConsumeKey(uint8_t r, uint8_t c, uint16_t action) {
  if (!leaderState.active) return false;
  // Zeit des Anschlags, nicht der Ausführung: eine zurückgehaltene Taste (Deferred Queue) läuft später, ihr Abstand gilt
  unsigned long now = keyPressTime[r][c];
  if ((long)(now - leaderState.lastAt) < 0) now = leaderState.lastAt;
  leaderExpire(now);
  if (!leaderState.active) return false;
  if (!leaderKeyCodeValid(action)) {
    // Aktionen mit eigener Ausgabe an den Host, eine weitere Leader-Taste und die Zustandstasten brechen die Erfassung ab
    // (Flag leaderAborts in actions.json); Ebenen-, Modifier-, Medien- und Maustasten laufen durch
    if (actionLeaderAborts(action)) {
      leaderState.reset();
    }
    return false;
  }
  int idx = -1;
  LeaderResult res = leaderCapture(leaderState, userLeaderSeqs, numLeaderSeqs, (uint8_t)action, now, idx);
  leaderConsumed[r][c] = true;
  keySentToHost[r][c] = true;   // ein Combo-Kandidat sendet die Taste nach dem Combo-Fenster nicht nachträglich
  if (res == LEADER_MATCH) {
    uint16_t act = userLeaderSeqs[idx].action;
    leaderState.reset();
    leaderRunAction(act);
  } else if (res == LEADER_ABORT) {
    leaderState.reset();
  }
  return true;
}

static inline uint16_t effectiveTapTerm(uint16_t keyTerm);
// Drücken: die Taste hält den Wechsel, solange sie gedrückt ist (Config Mode: wirkungslos)
void swapHandsPress(uint8_t r, uint8_t c) {
  if (isConfigMode || swapKeyDown[r][c]) return;
  swapKeyDown[r][c] = true;
  swapHeldKeys++;
  swapUsedInHold = false;
}

// Loslassen: ohne anderen Tastendruck dazwischen und innerhalb des Tapping-Terms ist es ein Tipp. Ein Tipp löst eine
// Einrastung, sonst merkt er den Wechsel für den nächsten Druck vor; ein zweiter Tipp im Tapping-Term rastet ihn ein.
void swapHandsRelease(uint8_t r, uint8_t c, unsigned long now) {
  if (!swapKeyDown[r][c]) return;
  // Eine Combo hat die Taste verbraucht oder sie gehört zur Config-Combo: kein Tipp
  bool consumed = wasComboRecentlyActive(r, c) || isConfigComboKey(r, c);
  swapKeyDown[r][c] = false;
  if (swapHeldKeys > 0) swapHeldKeys--;
  bool isTap = !consumed && !swapUsedInHold && swapHeldKeys == 0 && keyPressTime[r][c] != 0 &&
               (unsigned long)(now - keyPressTime[r][c]) < effectiveTapTerm(0);
  if (!isTap) return;
  if (swapLocked) {
    swapLocked = swapArmed = swapLastTapValid = false;
  } else if (swapLastTapValid && (unsigned long)(now - swapLastTapMs) < effectiveTapTerm(0)) {
    swapLocked = true;
    swapArmed = swapLastTapValid = false;
  } else {
    swapArmed = true;
    swapLastTapValid = true;
    swapLastTapMs = now;
  }
}

#include "DactylDispatch.h"

// -----------------------------------------------------------------------------
// Tap-Hold (Mod-Tap / Layer-Tap) & Event-Pufferung für Rolled / Permissive Typing
// -----------------------------------------------------------------------------
#include "DactylTapHold.h"
#include "DactylTapHoldLogic.h"

#include "DactylMatrixEvents.h"

// -----------------------------------------------------------------------------
// Boot-Modus & Serial
// -----------------------------------------------------------------------------
// Nur ein gezielter Soft-Reboot mit gesetztem RTC-Magic startet im isolierten Config-Modus
bool shouldBootIntoConfigMode(esp_reset_reason_t reason, uint32_t magic) {
  return reason == ESP_RST_SW && magic == CONFIG_MODE_MAGIC;
}

// Nicht-blockierender Zeilenpuffer für USB-Serial-Befehle
void feedSerialChar(char ch, String &buf) {
  if (ch == '\n') {
    handleConfigCommand(buf, false);
    buf = "";
  } else if (ch != '\r') {
    if (buf.length() < 256) {
      buf += ch;
    }
  }
}

// -----------------------------------------------------------------------------
// NVS-Persistenz (alle Schreibfunktionen melden Erfolg zurück)
// -----------------------------------------------------------------------------
#include "DactylNvs.h"

#include "DactylNvsLoad.h"
#include "DactylNvsSettings.h"

#include "DactylConfigNotify.h"

#include "DactylConfigCommands.h"

#include "DactylComboCheck.h"
