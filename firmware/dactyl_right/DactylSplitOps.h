#pragma once
/*
 * DactylSplitOps.h — Ops, Ereignisformat, Wertebereiche und Paketprüfung des Split-Protokolls (ESP-NOW).
 *
 * Die linke Hälfte löst Layer, Tap-Hold, Combos und Key-Pairs selbst auf (DactylLogic.h) und sendet
 * nur fertige HID-Operationen. Der Master führt sie auf seiner BLE-HID-Verbindung zum Mac aus.
 * Enthält auch den Layer-Abgleich (SPLIT_OP_LAYER_STATE). Aus DactylSplitHid.h herausgelöst; die Sketches
 * und Tests binden DactylSplitHid.h ein. Keine Arduino- oder ESP-IDF-Abhängigkeit.
 */
#include <stdint.h>
#include <string.h>
#include "DactylKeycodes.h" // dactylAsciiToHid, KEY_LEFT_SHIFT (implizites Shift großer/gesetzter Zeichen)
#include "DactylOneShot.h"  // One-Shot-Modifier und Caps Word (Zustand auf dem Master)
#include "DactylKeyOverride.h" // Tasten-Überschreibungen (Modifier + Taste ergibt eine andere Taste)
#include "DactylDynamicMacro.h" // Aufnahme eines dynamischen Makros (ACT_DM_REC)
#include "DactylKeyLock.h"     // Key lock (ACT_KEY_LOCK)
#include "DactylCommon.h"      // HoldTapMode, Aktionscodes, KeyCombo, KeyPair
#include "DactylVersion.h"  // DACTYL_FW_VERSION (SPLIT_OP_FW_VERSION)

// Alternate repeat (ACT_ALT_REPEAT): gleiche Operationen wie Repeat, mit eigenem code fürs Drücken. Das Loslassen
// trägt dieselbe Nummer mit code 0. Die Nummer kennt die Taste; die Hälfte, die ausführt, bildet das Gegenteil.
#define SPLIT_REPEAT_CODE_ALT_PRESS 4      // SPLIT_OP_REPEAT: ALT_REPEAT-Taste links gedrückt
#define SPLIT_REPEAT_RUN_CODE_ALT_PRESS 2  // SPLIT_OP_REPEAT_RUN: Gegenteil der letzten Aktion links ausführen

#define SPLIT_ESPNOW_CHANNEL 1

// ESP-NOW Sendeleistung (0.25 dBm Einheiten, Bereich 8..84)
// 34 = 8.5 dBm (~7 mW, 0 Paketverlust bei ~20 cm Schreibtischabstand bei stark reduzierter Sendeleistung)
#define SPLIT_ESPNOW_TX_POWER 34

// ESP-NOW Stromsparen (Modem-Sleep zwischen periodischen Empfangsfenstern):
// Intervall 100 ms (Vielfaches von 100 ms für stabile Wi-Fi/BLE-Koexistenz am Master).
// Aktiv: volles Fenster (100 ms = 100 % wach, 0 ms Zusatzlatenz beim Tippen).
// Standby: kurzes Fenster (40 ms wach, 60 ms Schlaf pro Intervall; 30-ms-Retries treffen jedes Fenster).
#define SPLIT_ESPNOW_WAKE_INTERVAL_MS       100
#define SPLIT_ESPNOW_WAKE_WINDOW_ACTIVE_MS  100
#define SPLIT_ESPNOW_WAKE_WINDOW_STANDBY_MS 40

inline uint16_t splitEspNowWakeWindowMs(bool isStandby) {
  return isStandby ? (uint16_t)SPLIT_ESPNOW_WAKE_WINDOW_STANDBY_MS
                   : (uint16_t)SPLIT_ESPNOW_WAKE_WINDOW_ACTIVE_MS;
}

struct SplitWakeWindowState {
  uint16_t appliedWindowMs;
  bool initialized;
};

inline void splitWakeWindowReset(SplitWakeWindowState &s) {
  s.appliedWindowMs = 0;
  s.initialized = false;
}

template <class ApplyFn>
inline bool splitWakeWindowUpdateIfNeeded(SplitWakeWindowState &s, bool espNowReady, bool isStandby, ApplyFn apply) {
  if (!espNowReady) return false;
  uint16_t target = splitEspNowWakeWindowMs(isStandby);
  if (s.initialized && s.appliedWindowMs == target) return false;
  if (!apply(target)) return false;
  s.appliedWindowMs = target;
  s.initialized = true;
  return true;
}

// Wi-Fi-STA-MAC (= Basis-MAC) beider Hälften
static const uint8_t SPLIT_MASTER_MAC[6] = {0x2E, 0xBC, 0xBB, 0x81, 0x61, 0xA6};
static const uint8_t SPLIT_LEFT_MAC[6] = {0x2E, 0xBC, 0xBB, 0x81, 0x61, 0xB0};

// HID-Operationen. Neue Werte nur anhängen, damit gemischte Firmwarestände sich verstehen.
enum SplitHidOp : uint8_t {
  SPLIT_OP_HEARTBEAT = 0,     // Lebenszeichen (1 s) und Session der linken Hälfte (code = Bits 0..15, arg = Bits 16..23), ohne HID-Wirkung
  SPLIT_OP_KEY_PRESS = 1,     // code = Tastatur-Code 1..255 (ASCII, Modifier, Sondertaste)
  SPLIT_OP_KEY_RELEASE = 2,
  SPLIT_OP_KEY_WRITE = 3,     // press + release
  SPLIT_OP_RELEASE_ALL = 4,   // löst alles, was die linke Hälfte gedrückt hält
  SPLIT_OP_MEDIA_PRESS = 5,   // code = Bits 0..15 der Media-Bitmaske (MediaKeyReport [0], [1]), arg = Bits 16..19 ([2])
  SPLIT_OP_MEDIA_RELEASE = 6,
  SPLIT_OP_MEDIA_WRITE = 7,
  SPLIT_OP_MOUSE_PRESS = 8,   // code = Maus-Buttonmaske (1..7)
  SPLIT_OP_MOUSE_RELEASE = 9,
  SPLIT_OP_MOUSE_CLICK = 10,
  SPLIT_OP_MOUSE_SCROLL = 11, // arg = Scrollschritte (int8, ungleich 0); code 0 = Mausrad, code 1 = horizontal (AC Pan)
  SPLIT_OP_ACTIVITY = 12,     // nur Master -> links: Tippen am Master, setzt den Inaktivitäts-Timer links zurück
  SPLIT_OP_KEY_EVENT = 13,    // Diagnose: Matrix-Position links (splitKeyEventCode), ohne HID-Wirkung
  SPLIT_OP_ONE_SHOT_PRESS = 14,   // code = One-Shot-Modifier-Maske (1..255, Bit i = KEY_LEFT_CTRL + i)
  SPLIT_OP_ONE_SHOT_RELEASE = 15,
  SPLIT_OP_CAPS_WORD_TOGGLE = 16, // Caps Word umschalten, ohne Werte
  SPLIT_OP_LAYER_STATE = 17,  // beide Richtungen: Layer-Zustand des Absenders (makeSplitLayerEvent)
  SPLIT_OP_FW_VERSION = 18,   // links -> Master: code = DACTYL_FW_VERSION (1..65535), ohne HID-Wirkung
  SPLIT_OP_TAP_PENDING = 19,  // links -> Master: code 1 = ein Einzel-Tipp wartet auf den zweiten Tipp, 0 = keiner
  SPLIT_OP_TAP_FLUSH = 20,    // nur Master -> links: wartende Einzel-Tipps jetzt senden, ohne Werte
  SPLIT_OP_REPEAT = 21,       // links -> Master: Repeat-Taste (code 1/0, arg = Nummer) oder Notiz (code 2 = Aktion aufgezeichnet, 3 = keine)
  SPLIT_OP_REPEAT_RUN = 22,   // nur Master -> links: Repeat links ausführen, code 1/0 wie REPEAT, arg = Nummer 1..127
  SPLIT_OP_HOLD_PENDING = 23, // beide Richtungen: code 1 = eine Mod-Tap-Taste des Absenders ist noch unentschieden, 0 = keine
  SPLIT_OP_HOLD_RESOLVE = 24, // beide Richtungen: offene Mod-Tap-Tasten des Empfängers jetzt als Halten entscheiden, ohne Werte
  SPLIT_OP_MOUSE_MOVE = 25,   // arg = X-Schritt (int8), code = Y-Schritt (int8 in Bits 0..7); -128 und (0, 0) sind ungültig
  SPLIT_OP_SLEEP = 26,        // nur Master -> links: Master geht in Deep Sleep, linke Hälfte legt sich ebenfalls schlafen, ohne Werte
  SPLIT_OP_OSL = 27,          // beide Richtungen: One-Shot-Ebenen des Absenders (code Bits 0..7 = vorgemerkte Ebenen, Bits 8..15 = verbrauchte Vormerkungen des Empfängers), arg 0
  SPLIT_OP_KEY_LOCK = 28,     // links -> Master: KEY_LOCK vormerken (ohne Werte); KEY_PRESS und MOUSE_PRESS mit arg 1 sind sperrbar
  SPLIT_OP_MASTER_PRESS = 29, // nur Master -> links: eine Taste des Masters wurde gedrückt (retroTap, Tipp-Pause), ohne Werte
  SPLIT_OP_SENTENCE_CASE_TOGGLE = 30, // links -> Master: Satzanfang groß umschalten, ohne Werte
  SPLIT_OP_MOUSE_SPEED = 31,  // beide Richtungen: gehaltene Mauspräzisions-Tasten des Absenders (code Bit 0 = MOUSE_SLOW, Bit 1 = MOUSE_FAST), arg 0
  SPLIT_OP_CLEAR_STATE = 32,  // links -> Master: One-Shot-Modifier, Caps Word und Satzanfang groß beenden (CLEAR_STATE), ohne Werte
  SPLIT_OP_MATRIX_RAW = 33,   // links -> Master: Matrix-Test, Schalteränderung (splitKeyEventCode mit Ebene 0), nur USB-Serial am Master
  SPLIT_OP_MATRIX_TEST = 34,  // nur Master -> links: Matrix-Test ein (code 1) oder aus (code 0), arg 0
  SPLIT_OP_COMBO_KEY = 35,    // links -> Master: Taste einer Hälften-Combo gedrückt/losgelassen (splitKeyEventCode mit Ebene), ohne HID-Wirkung
  SPLIT_OP_COMBO_CONSUMED = 36, // nur Master -> links: die Hälften-Combo mit dieser linken Taste (splitKeyEventCode) hat ausgelöst, ohne HID-Wirkung
  SPLIT_OP_COUNT = 37
};

struct __attribute__((packed)) SplitHidEvent {
  uint8_t op;
  int8_t arg;
  uint16_t code;
};
static_assert(sizeof(SplitHidEvent) == 4, "SplitHidEvent muss 4 Byte groß sein");

inline SplitHidEvent makeSplitHidEvent(uint8_t op, uint16_t code = 0, int8_t arg = 0) {
  SplitHidEvent ev;
  ev.op = op;
  ev.arg = arg;
  ev.code = code;
  return ev;
}

// Consumer-Maske: 20 genutzte Bits (Report-Descriptor). Auf dem Draht trägt code die Bits 0..15, arg die Bits 16..19.
#define SPLIT_MEDIA_MASK 0xFFFFFu

inline uint32_t splitMediaBits(const uint8_t report[3]) {
  return ((uint32_t)report[0] | ((uint32_t)report[1] << 8) | ((uint32_t)report[2] << 16)) & SPLIT_MEDIA_MASK;
}

inline void splitMediaReport(uint32_t bits, uint8_t report[3]) {
  report[0] = (uint8_t)(bits & 0xFF);
  report[1] = (uint8_t)((bits >> 8) & 0xFF);
  report[2] = (uint8_t)((bits >> 16) & 0x0F);
}

inline uint32_t splitMediaEventBits(const SplitHidEvent &ev) {
  return (uint32_t)ev.code | ((uint32_t)(uint8_t)ev.arg << 16);
}

inline SplitHidEvent makeSplitMediaEvent(uint8_t op, uint32_t bits) {
  return makeSplitHidEvent(op, (uint16_t)(bits & 0xFFFF), (int8_t)((bits >> 16) & 0x0F));
}

// Matrix-Ereignis der linken Hälfte für den Live-Monitor der App. code: Bit 15 = gedrückt,
// Bits 8..10 = aktive Ebene beim Ereignis, Bits 4..6 = Zeile, Bits 0..2 = Spalte; alle übrigen Bits 0.
#define SPLIT_KEY_EVENT_ROWS 6
#define SPLIT_KEY_EVENT_COLS 7
#define SPLIT_KEY_EVENT_MASK 0x8777
#define SPLIT_MATRIX_RAW_MASK 0x8077

inline uint16_t splitKeyEventCode(uint8_t row, uint8_t col, bool pressed, uint8_t layer) {
  return (uint16_t)((pressed ? 0x8000 : 0) | ((layer & 7) << 8) | ((row & 7) << 4) | (col & 7));
}
inline uint8_t splitKeyEventRow(uint16_t code) { return (uint8_t)((code >> 4) & 7); }
inline uint8_t splitKeyEventCol(uint16_t code) { return (uint8_t)(code & 7); }
inline uint8_t splitKeyEventLayer(uint16_t code) { return (uint8_t)((code >> 8) & 7); }
inline bool splitKeyEventPressed(uint16_t code) { return (code & 0x8000) != 0; }

// Nur COMBO_KEY: Bit 11 = Auffrischung einer gehaltenen Taste, Bits 12..14 = Alter des Drucks in 100-ms-Schritten (7 = 700 ms oder mehr).
// Ohne Bit 11 ist das Paket ein neuer Druck oder ein Loslassen. Der Master behält bei einer Auffrischung die Zeit des ersten Drucks.
#define SPLIT_COMBO_KEY_REFRESH_BIT 0x0800
#ifndef SPLIT_COMBO_KEY_AGE_MAX
#define SPLIT_COMBO_KEY_AGE_MAX 7
#endif
#define SPLIT_COMBO_KEY_MASK (SPLIT_KEY_EVENT_MASK | 0x7800)
inline uint16_t splitComboKeyCode(uint8_t row, uint8_t col, bool pressed, uint8_t layer, uint8_t refreshAge = 0) {
  // refreshAge: 0 = neuer Druck, sonst 1 + Alter in 100 ms (1..8)
  uint16_t code = splitKeyEventCode(row, col, pressed, layer);
  if (pressed && refreshAge >= 1) {
    uint8_t age = (uint8_t)(refreshAge - 1);
    if (age > SPLIT_COMBO_KEY_AGE_MAX) age = SPLIT_COMBO_KEY_AGE_MAX;
    code |= (uint16_t)(SPLIT_COMBO_KEY_REFRESH_BIT | (age << 12));
  }
  return code;
}
inline uint8_t splitComboKeyRefreshAge(uint16_t code) {  // 0 = kein Auffrischungspaket, sonst 1 + Alter in 100 ms
  return (code & SPLIT_COMBO_KEY_REFRESH_BIT) ? (uint8_t)(1 + ((code >> 12) & 7)) : 0;
}

// Layer-Abgleich (Format und Ablauf im Abschnitt "Layer-Abgleich beider Hälften"): code Bits 0..7 =
// gehaltene MO-Ebenen des Absenders, Bits 9..15 = eingerastete Ebenen 1..7. arg links: 0 = REPORT (nur MO,
// Toggle-Bits 0), 1..127 = SET mit Nummer. arg < 0: Master-Paket mit zurückgemeldeter Nummer.
inline bool isValidSplitLayerEvent(const SplitHidEvent &ev) {
  if (ev.arg == 0) return (ev.code >> 8) == 0;
  return ev.arg > 0 && (ev.code & 0x0100) == 0; // Ebene 0 rastet nie ein
}
inline bool isValidSplitMasterLayerEvent(const SplitHidEvent &ev) {
  return ev.op == SPLIT_OP_LAYER_STATE && ev.arg < 0 && (ev.code & 0x0100) == 0;
}

// Session eines HEARTBEAT (Abschnitt "Authentifizierte Pakete"): 24 Bit aus code und arg
inline uint32_t splitAuthSessionOf(const SplitHidEvent &ev) {
  return (uint32_t)ev.code | ((uint32_t)(uint8_t)ev.arg << 16);
}

// Wertebereich je Operation prüfen. Ungültige Pakete führt der Master nie aus.
inline bool isValidSplitHidEvent(const SplitHidEvent &ev) {
  switch (ev.op) {
    case SPLIT_OP_HEARTBEAT:   // trägt die Session (code = Bits 0..15, arg = Bits 16..23), 0 ist ungültig
      return splitAuthSessionOf(ev) != 0;
    case SPLIT_OP_RELEASE_ALL:
      return ev.code == 0 && ev.arg == 0;
    case SPLIT_OP_KEY_PRESS:
      // arg 1 = Druck einer physischen Taste, den KEY_LOCK sperren darf (nicht aus Makro, Tastenpaar, Umlaut)
      return ev.code >= 1 && ev.code <= 0xFF && (ev.arg == 0 || ev.arg == 1);
    case SPLIT_OP_KEY_RELEASE:
    case SPLIT_OP_KEY_WRITE:
      return ev.code >= 1 && ev.code <= 0xFF && ev.arg == 0;
    case SPLIT_OP_MEDIA_PRESS:
    case SPLIT_OP_MEDIA_RELEASE:
    case SPLIT_OP_MEDIA_WRITE:
      return ev.arg >= 0 && ev.arg <= 0x0F && splitMediaEventBits(ev) != 0;
    case SPLIT_OP_MOUSE_PRESS:
      return ev.code >= 1 && ev.code <= 0x07 && (ev.arg == 0 || ev.arg == 1);
    case SPLIT_OP_MOUSE_RELEASE:
    case SPLIT_OP_MOUSE_CLICK:
      return ev.code >= 1 && ev.code <= 0x07 && ev.arg == 0;
    case SPLIT_OP_MOUSE_SCROLL:
      return ev.code <= 1 && ev.arg != 0;
    case SPLIT_OP_MOUSE_MOVE:
      return ev.code <= 0xFF && ev.arg != -128 && (int8_t)ev.code != -128 && (ev.arg != 0 || ev.code != 0);
    case SPLIT_OP_ONE_SHOT_PRESS:
    case SPLIT_OP_ONE_SHOT_RELEASE:
      return ev.code >= 1 && ev.code <= 0xFF && ev.arg == 0;
    case SPLIT_OP_CAPS_WORD_TOGGLE:
    case SPLIT_OP_SENTENCE_CASE_TOGGLE:
    case SPLIT_OP_KEY_LOCK:
    case SPLIT_OP_CLEAR_STATE:
      return ev.code == 0 && ev.arg == 0;
    case SPLIT_OP_LAYER_STATE:
      return isValidSplitLayerEvent(ev);
    case SPLIT_OP_FW_VERSION:
      return ev.code != 0 && ev.arg == 0;
    case SPLIT_OP_OSL:
      return ev.arg == 0;
    case SPLIT_OP_MOUSE_SPEED:
      return ev.code <= 3 && ev.arg == 0;
    case SPLIT_OP_TAP_PENDING:
    case SPLIT_OP_HOLD_PENDING:
      return ev.code <= 1 && ev.arg == 0;
    case SPLIT_OP_HOLD_RESOLVE:
      return ev.code == 0 && ev.arg == 0;
    case SPLIT_OP_REPEAT:
      // 0/1 = Repeat-Taste losgelassen/gedrückt, 4 = ALT_REPEAT-Taste gedrückt, arg = Nummer 1..127;
      // 2/3 = Notiz ohne Nummer
      return ((ev.code <= 1 || ev.code == SPLIT_REPEAT_CODE_ALT_PRESS) && ev.arg >= 1) || ((ev.code == 2 || ev.code == 3) && ev.arg == 0);
    case SPLIT_OP_KEY_EVENT:
      return ev.arg == 0 && (ev.code & (uint16_t)~SPLIT_KEY_EVENT_MASK) == 0 &&
             splitKeyEventRow(ev.code) < SPLIT_KEY_EVENT_ROWS && splitKeyEventCol(ev.code) < SPLIT_KEY_EVENT_COLS;
    case SPLIT_OP_COMBO_KEY:    // wie KEY_EVENT, dazu Auffrischung (Bit 11) und Alter (Bits 12..14), nur zusammen mit gedrückt
      return ev.arg == 0 && (ev.code & (uint16_t)~SPLIT_COMBO_KEY_MASK) == 0 &&
             ((ev.code & 0x7800) == 0 || ((ev.code & SPLIT_COMBO_KEY_REFRESH_BIT) && splitKeyEventPressed(ev.code))) &&
             splitKeyEventRow(ev.code) < SPLIT_KEY_EVENT_ROWS && splitKeyEventCol(ev.code) < SPLIT_KEY_EVENT_COLS;
    case SPLIT_OP_MATRIX_RAW:   // wie KEY_EVENT, aber ohne Ebene (Bits 8..10 bleiben 0)
      return ev.arg == 0 && (ev.code & (uint16_t)~SPLIT_MATRIX_RAW_MASK) == 0 &&
             splitKeyEventRow(ev.code) < SPLIT_KEY_EVENT_ROWS && splitKeyEventCol(ev.code) < SPLIT_KEY_EVENT_COLS;
    default:
      return false;
  }
}

// -----------------------------------------------------------------------------
// Rückrichtung Master -> links: Aktivität für synchronisierte Inaktivitäts-Timer
// -----------------------------------------------------------------------------
// Der Master meldet eigenes Tippen höchstens alle SPLIT_ACTIVITY_INTERVAL_MS. Links setzt ein gültiges
// ACTIVITY-Paket den Timer für Standby und Deep Sleep zurück, ohne HID-Wirkung. Kein Retry: Ein verlorenes
// Paket verschiebt das Einschlafen nur um ein Intervall.
#define SPLIT_ACTIVITY_INTERVAL_MS 10000

// Prüft ein Paket an die linke Hälfte: nur vom Master, ACTIVITY, TAP_FLUSH, HOLD_RESOLVE, SLEEP oder MASTER_PRESS ohne Werte, ein
// MATRIX_TEST (code 0/1),
// HOLD_PENDING (code 0/1), ein Master-LAYER_STATE (arg < 0, der Master führt die Toggles), ein OSL (arg 0) oder ein
// REPEAT_RUN (code 0/1/2, Nummer 1..127)
inline bool parseSplitMasterPacket(const uint8_t *srcMac, const uint8_t *data, int len, SplitHidEvent &out) {
  if (srcMac == nullptr || data == nullptr) return false;
  if (memcmp(srcMac, SPLIT_MASTER_MAC, sizeof(SPLIT_MASTER_MAC)) != 0) return false;
  if (len != (int)sizeof(SplitHidEvent)) return false;
  SplitHidEvent ev;
  memcpy(&ev, data, sizeof(ev));
  bool ok = ((ev.op == SPLIT_OP_ACTIVITY || ev.op == SPLIT_OP_TAP_FLUSH || ev.op == SPLIT_OP_HOLD_RESOLVE ||
              ev.op == SPLIT_OP_SLEEP || ev.op == SPLIT_OP_MASTER_PRESS) &&
             ev.code == 0 && ev.arg == 0) ||
            (ev.op == SPLIT_OP_HOLD_PENDING && ev.code <= 1 && ev.arg == 0) ||
            isValidSplitMasterLayerEvent(ev) ||
            (ev.op == SPLIT_OP_OSL && ev.arg == 0) ||
            (ev.op == SPLIT_OP_MOUSE_SPEED && ev.code <= 3 && ev.arg == 0) ||
            (ev.op == SPLIT_OP_MATRIX_TEST && ev.code <= 1 && ev.arg == 0) ||
            (ev.op == SPLIT_OP_COMBO_CONSUMED && ev.arg == 0 && (ev.code & (uint16_t)~SPLIT_KEY_EVENT_MASK) == 0 &&
             splitKeyEventRow(ev.code) < SPLIT_KEY_EVENT_ROWS && splitKeyEventCol(ev.code) < SPLIT_KEY_EVENT_COLS) ||
            (ev.op == SPLIT_OP_REPEAT_RUN && ev.code <= SPLIT_REPEAT_RUN_CODE_ALT_PRESS && ev.arg >= 1);
  if (!ok) return false;
  out = ev;
  return true;
}

// Drosselung auf dem Master. Eine Taste innerhalb des Intervalls bleibt vorgemerkt und geht nach seinem
// Ablauf raus, damit die letzte Aktivität die linke Hälfte erreicht.
struct SplitActivityThrottle {
  bool pending;
  bool sentOnce;
  unsigned long lastSentMs;
};

inline void splitActivityReset(SplitActivityThrottle &t) {
  memset(&t, 0, sizeof(t));
}

inline void splitActivityNote(SplitActivityThrottle &t) {
  t.pending = true;
}

// Liefert true, wenn jetzt ein ACTIVITY-Paket zu senden ist (und merkt den Versand vor)
inline bool splitActivityTake(SplitActivityThrottle &t, unsigned long nowMs) {
  if (!t.pending) return false;
  if (t.sentOnce && (nowMs - t.lastSentMs) < SPLIT_ACTIVITY_INTERVAL_MS) return false;
  t.pending = false;
  t.sentOnce = true;
  t.lastSentMs = nowMs;
  return true;
}

// Ergebnis von esp_now_send für ein genommenes ACTIVITY-Paket: bei einem Fehler bleibt die Vormerkung
// stehen, das Paket geht nach dem Intervall erneut raus (ohne neuen Tastendruck)
inline void splitActivitySendResult(SplitActivityThrottle &t, bool sent) {
  if (!sent) t.pending = true;
}

// Matrix-Wechsel am Master: eigene Aktivität (Inaktivitäts-Timer) und Vormerkung für die linke Hälfte
inline void splitNoteLocalKeyChange(SplitActivityThrottle &t, unsigned long nowMs, unsigned long &lastActivityMs) {
  lastActivityMs = nowMs;
  splitActivityNote(t);
}

// Schneller Deep Sleep ohne Host-Verbindung (Mac im Ruhezustand oder außer Reichweite, oder auf der linken Hälfte
// kein erreichbarer Master). Nach SPLIT_DISCONNECTED_DEEP_SLEEP_MS ohne Host und ohne Aktivität geht die Hälfte in
// den Deep Sleep, statt bis deepSleepTimeoutMinutes (Standard: 60 Min) mit laufendem Funk ~100 mA zu ziehen.
// Im Config Mode (hat einen eigenen 3-Min-Timeout mit Neustart), bei deaktiviertem Deep Sleep (0) und solange eine
// lokale Taste gehalten wird, greift der verkürzte Timeout nicht.
#define SPLIT_DISCONNECTED_DEEP_SLEEP_MS (3UL * 60UL * 1000UL)

struct SplitDisconnectedSleep {
  bool wasDisconnected;
  unsigned long disconnectedSinceMs;
};

inline void splitDisconnectedSleepReset(SplitDisconnectedSleep &s) {
  s.wasDisconnected = false;
  s.disconnectedSinceMs = 0;
}

inline bool splitDisconnectedDeepSleepDue(SplitDisconnectedSleep &s, bool configMode, bool hostConnected,
                                          bool anyKeyHeld, uint32_t deepSleepTimeoutMinutes,
                                          unsigned long lastActivityMs, unsigned long nowMs) {
  if (configMode || hostConnected || deepSleepTimeoutMinutes == 0) {
    s.wasDisconnected = false;
    return false;
  }
  if (!s.wasDisconnected) {
    s.wasDisconnected = true;
    s.disconnectedSinceMs = nowMs;
    return false;
  }
  if (anyKeyHeld) return false;
  unsigned long configuredMs = (unsigned long)deepSleepTimeoutMinutes * 60UL * 1000UL;
  unsigned long thresholdMs = configuredMs < SPLIT_DISCONNECTED_DEEP_SLEEP_MS ? configuredMs : SPLIT_DISCONNECTED_DEEP_SLEEP_MS;
  return (nowMs - lastActivityMs) > thresholdMs && (nowMs - s.disconnectedSinceMs) > thresholdMs;
}

// Scrollen hat keinen Zustand: ein doppelt zugestelltes Retry-Paket scrollte doppelt. Ein verlorener
// Scrollschritt ist harmloser, deshalb wiederholt die linke Hälfte MOUSE_SCROLL nicht. Ein doppeltes
// KEY_EVENT zählte in Heatmap und Statistik doppelt; ein verlorenes kostet nur eine Anzeige.
// MATRIX_RAW zählt im Matrix-Test jeden Druck: ein Duplikat zählte doppelt, ein verlorenes Paket fehlt in der Anzeige.
// MOUSE_MOVE bewegt den Zeiger bei jedem Paket: ein Duplikat sprang doppelt, ein verlorener Schritt fällt nicht auf.
// CAPS_WORD_TOGGLE und SENTENCE_CASE_TOGGLE schalten um: ein Duplikat nähme das Umschalten zurück, ein verlorenes Paket tippt man neu.
// CLEAR_STATE: ein verspätetes Duplikat löschte Caps Word oder Satzanfang groß, die der Nutzer danach wieder einschaltete.
// MASTER_PRESS geht nur Master -> links und nie durch diese Warteschlange.
inline bool splitEventRetryable(const SplitHidEvent &ev) {
  return ev.op != SPLIT_OP_MOUSE_SCROLL && ev.op != SPLIT_OP_MOUSE_MOVE && ev.op != SPLIT_OP_KEY_EVENT &&
         ev.op != SPLIT_OP_MATRIX_RAW && ev.op != SPLIT_OP_CAPS_WORD_TOGGLE && ev.op != SPLIT_OP_SENTENCE_CASE_TOGGLE && ev.op != SPLIT_OP_CLEAR_STATE;
}

// -----------------------------------------------------------------------------
// Layer-Abgleich beider Hälften (SPLIT_OP_LAYER_STATE)
// -----------------------------------------------------------------------------
// Jede Hälfte sendet ihren Zustand bei jeder Änderung und spätestens alle SPLIT_LAYER_REFRESH_MS. Die
// MO-Ebenen gehören dem Absender; der Empfänger hält sie als entfernte MO-Ebenen (remoteMomentaryLayers in
// DactylLogic.h). Die TG-Ebenen führt der Master: jedes Master-Paket setzt sie links.
// Links sendet nach einer eigenen Toggle-Änderung ein SET mit einer neuen Nummer (1..127) und bleibt dabei
// (auch beim Auffrischen und nach restartEspNow), bis ein Master-Paket diese Nummer zurückmeldet oder
// SPLIT_LAYER_SET_TIMEOUT_MS vergangen sind. Der Master übernimmt das SET und meldet die Nummer in jedem
// eigenen Paket zurück. Bis zur Rückmeldung übernimmt links keine Master-Toggles: ein Paket, das der Master
// vor dem SET gesendet hat, nähme die Änderung sonst zurück. Die Nummer unterscheidet die Rückmeldung von
// einem älteren Paket mit zufällig gleichen Toggles. Die Frist begrenzt den Fall einer verlorenen
// Rückmeldung. Schalten beide Hälften gleichzeitig um, gilt danach auf beiden das SET der linken Hälfte.
// Links wiederholt die Sendewarteschlange ein Paket. Der Master hat keinen Retry: er sendet jede Änderung
// nach SPLIT_LAYER_REPEAT_MS ein zweites Mal (gleicher Zustand, Duplikate sind harmlos), sonst hielte ein
// verlorenes Paket eine entfernte MO-Ebene bis zum Auffrischen.
// Beide Hälften brauchen eine Firmware mit LAYER_STATE: eine ältere Gegenseite verwirft das Paket, und jede
// Hälfte behält ihre eigenen Ebenen (Verhalten vor dem Abgleich). Der Heartbeat bleibt deshalb unverändert.
#define SPLIT_LAYER_REFRESH_MS 1000
#define SPLIT_LAYER_REPEAT_MS 30
// Ruhiger Standby auf dem Split-Link: reduzierter Funkverkehr, wenn keine Tasten oder MO-Ebenen gehalten werden
#define SPLIT_STANDBY_REFRESH_MS 5000
#define SPLIT_STANDBY_TIMEOUT_MS 12000
// Ohne Layer-Paket so lange verfallen die entfernten MO-Ebenen (andere Hälfte aus oder im Deep Sleep)
#define SPLIT_LAYER_REMOTE_TIMEOUT_MS 3000
// Höchste Dauer eines offenen SET links. Deckt die Retries der Sendewarteschlange (4 x 200 ms Timeout) und
// ein Auffrischen ab. restartEspNow startet die Frist neu, damit ein Toggle aus dem Ausfall den Master erreicht.
#define SPLIT_LAYER_SET_TIMEOUT_MS 2000
// Nummern eines linken SET: 1..SPLIT_LAYER_SEQ_MAX (arg > 0). Master-Pakete tragen arg < 0 mit der
// zurückgemeldeten Nummer in den Bits 0..6 (0 = noch keine).
#define SPLIT_LAYER_SEQ_MAX 127

// Vorwärts-Deklaration von SPLIT_LINK_TIMEOUT_MS (Definiert unter Master-Zustand)
#define SPLIT_LINK_TIMEOUT_MS 3000

inline bool splitQuietStandby(bool isStandby, bool anyLocalKeyHeld, uint8_t localMomentaryMask,
                             uint8_t remoteMomentaryMask = 0) {
  return isStandby && !anyLocalKeyHeld && localMomentaryMask == 0 && remoteMomentaryMask == 0;
}

inline unsigned long splitRefreshIntervalMs(bool quietStandby) {
  return quietStandby ? (unsigned long)SPLIT_STANDBY_REFRESH_MS : (unsigned long)SPLIT_LAYER_REFRESH_MS;
}

inline unsigned long splitTimeoutIntervalMs(bool quietStandby) {
  return quietStandby ? (unsigned long)SPLIT_STANDBY_TIMEOUT_MS : (unsigned long)SPLIT_LINK_TIMEOUT_MS;
}

inline bool splitStandbyGraceActive(bool isStandby, unsigned long lastStandbyMs, unsigned long nowMs,
                                    unsigned long graceMs = SPLIT_LINK_TIMEOUT_MS) {
  return isStandby || (lastStandbyMs != 0 && (nowMs - lastStandbyMs) < graceMs);
}

struct SplitLayerSync {
  uint8_t sentMomentary;
  uint8_t sentToggles;
  bool everSent;
  bool forceSend;
  bool repeatPending;
  unsigned long lastSentMs;
  // Links: eigenes SET, das der Master noch nicht zurückgemeldet hat, seine Nummer und der Fristbeginn.
  // setUnsent: das SET ist offen, aber noch nie eingereiht (volle Warteschlange)
  bool setPending;
  bool setUnsent;
  uint8_t setSeq;
  uint8_t lastSeq;
  unsigned long setSinceMs;
  // Master: Nummer des zuletzt übernommenen linken SET (Rückmeldung) und die zuletzt gesendete
  uint8_t echoSeq;
  uint8_t sentEchoSeq;
};

// seed: Startwert der Nummern links (esp_random). Nach einem Neustart der linken Hälfte meldet der Master
// evtl. noch eine Nummer aus der Zeit davor zurück; ein zufälliger Start macht eine Verwechslung selten.
inline void splitLayerReset(SplitLayerSync &s, uint32_t seed = 0) {
  memset(&s, 0, sizeof(s));
  s.lastSeq = (uint8_t)(seed % SPLIT_LAYER_SEQ_MAX);
}

// Nächstes Paket sofort senden (Master: Link zur linken Hälfte gerade aufgebaut; links: restartEspNow).
// Ein offenes SET bleibt offen, seine Frist beginnt neu, und es geht mit dem nächsten Paket erneut raus.
inline void splitLayerForce(SplitLayerSync &s, unsigned long nowMs) {
  s.forceSend = true;
  s.setSinceMs = nowMs;
}

// Links: REPORT (arg 0) oder SET mit Nummer seq (1..127)
inline SplitHidEvent makeSplitLayerEvent(uint8_t momentary, uint8_t toggles, bool set, uint8_t seq = 1) {
  uint16_t code = set ? (uint16_t)(momentary | ((toggles & 0xFE) << 8)) : momentary;
  int8_t arg = set ? (int8_t)(seq & SPLIT_LAYER_SEQ_MAX) : (int8_t)0;
  return makeSplitHidEvent(SPLIT_OP_LAYER_STATE, code, arg);
}
// Master: immer mit Toggles, arg < 0 mit der zurückgemeldeten Nummer
inline SplitHidEvent makeSplitMasterLayerEvent(uint8_t momentary, uint8_t toggles, uint8_t echoSeq) {
  return makeSplitHidEvent(SPLIT_OP_LAYER_STATE, (uint16_t)(momentary | ((toggles & 0xFE) << 8)),
                           (int8_t)(0x80 | (echoSeq & SPLIT_LAYER_SEQ_MAX)));
}
inline uint8_t splitLayerMomentary(const SplitHidEvent &ev) { return (uint8_t)(ev.code & 0xFF); }
inline uint8_t splitLayerToggles(const SplitHidEvent &ev) { return (uint8_t)(ev.code >> 8); }
// Trägt das Paket Toggles, die der Empfänger übernimmt (linkes SET oder Master-Paket)
inline bool splitLayerIsSet(const SplitHidEvent &ev) { return ev.arg != 0; }
inline bool splitLayerFromMaster(const SplitHidEvent &ev) { return ev.arg < 0; }
inline uint8_t splitLayerSeq(const SplitHidEvent &ev) { return (uint8_t)(ev.arg & SPLIT_LAYER_SEQ_MAX); }

// Liefert true und das Paket, wenn sich der Zustand geändert hat, ein Senden erzwungen ist, die
// Wiederholung (Master) oder das Auffrischen fällig ist. refreshAllowed = false: kein Auffrischen.
inline bool splitLayerTake(SplitLayerSync &s, uint8_t momentary, uint8_t toggles, bool master,
                           unsigned long nowMs, bool refreshAllowed, SplitHidEvent &out,
                           unsigned long refreshIntervalMs = SPLIT_LAYER_REFRESH_MS) {
  toggles &= 0xFE;
  // Ein nie gesendetes SET, dessen Toggle-Änderung schon zurückgenommen ist, entfällt: es sendete sonst
  // den alten Stand als SET und nähme eine spätere Änderung des Masters zurück
  if (!master && s.setUnsent && toggles == s.sentToggles) {
    s.setPending = false;
    s.setUnsent = false;
  }
  bool togglesChanged = s.everSent && toggles != s.sentToggles;
  bool changed = !s.everSent || s.forceSend || momentary != s.sentMomentary || toggles != s.sentToggles ||
                 (master && s.echoSeq != s.sentEchoSeq);
  unsigned long since = nowMs - s.lastSentMs;
  bool due = (s.repeatPending && since >= SPLIT_LAYER_REPEAT_MS) ||
             (refreshAllowed && since >= refreshIntervalMs);
  if (!changed && !due) return false;
  if (master) {
    out = makeSplitMasterLayerEvent(momentary, toggles, s.echoSeq);
    s.sentEchoSeq = s.echoSeq;
  } else {
    // Links setzt nur eine eigene Toggle-Änderung, mit neuer Nummer; das erste Paket nach dem Start
    // meldet nur, damit links die Toggles des Masters übernimmt
    if (togglesChanged) {
      s.lastSeq = (uint8_t)(s.lastSeq % SPLIT_LAYER_SEQ_MAX + 1);
      s.setPending = true;
      s.setSeq = s.lastSeq;
      s.setSinceMs = nowMs;
    }
    out = makeSplitLayerEvent(momentary, toggles, s.setPending, s.setSeq);
  }
  s.repeatPending = master && changed;
  s.forceSend = false;
  s.sentMomentary = momentary;
  s.sentToggles = toggles;
  s.everSent = true;
  s.lastSentMs = nowMs;
  return true;
}

// Links: true, wenn die Toggles eines Master-Pakets jetzt gelten. Ein offenes SET sperrt sie, bis der Master
// seine Nummer zurückmeldet oder die Frist abläuft; beides schließt das SET ab.
inline bool splitLayerAcceptMasterToggles(SplitLayerSync &s, const SplitHidEvent &ev, unsigned long nowMs) {
  if (!s.setPending) return true;
  if (splitLayerSeq(ev) != s.setSeq && (nowMs - s.setSinceMs) < SPLIT_LAYER_SET_TIMEOUT_MS) return false;
  s.setPending = false;
  return true;
}

// Übernommene Toggles gelten als gesendet: die Hälfte meldet sie nicht als eigene Änderung zurück
inline void splitLayerNoteAdoptedToggles(SplitLayerSync &s, uint8_t toggles) {
  s.sentToggles = (uint8_t)(toggles & 0xFE);
}

// Eigenen Zustand senden, wenn fällig. send(ev) liefert true, wenn das Paket eingereiht oder gesendet ist.
// Ein Fehlschlag stellt den Stand vor splitLayerTake wieder her (der nächste Aufruf sendet neu); ein dabei
// geöffnetes SET bleibt offen, damit kein Master-Paket die eigene Toggle-Änderung vorher überschreibt. Der
// Nummernzähler geht zurück: der nächste Versuch vergibt dieselbe Nummer (sie war noch nie unterwegs).
template <class SendFn>
bool splitLayerSendIfDue(SplitLayerSync &s, uint8_t momentary, uint8_t toggles, bool master, unsigned long nowMs,
                         bool refreshAllowed, SendFn send, unsigned long refreshIntervalMs = SPLIT_LAYER_REFRESH_MS) {
  SplitLayerSync before = s;
  SplitHidEvent ev;
  if (!splitLayerTake(s, momentary, toggles, master, nowMs, refreshAllowed, ev, refreshIntervalMs)) return false;
  if (send(ev)) {
    s.setUnsent = false;
    return true;
  }
  SplitLayerSync taken = s;
  s = before;
  // War ein gesendetes SET ohne Rückmeldung offen, bleibt es unverändert offen: der Master kennt seine
  // Nummer, und seine Rückmeldung schließt es. Sonst bleibt ein neu geöffnetes SET offen (blockiert
  // Master-Toggles), gilt aber als nie gesendet und entfällt bei Rücknahme der Toggle-Änderung.
  if (!before.setPending || before.setUnsent) {
    s.setPending = taken.setPending;
    s.setSeq = taken.setSeq;
    s.setSinceMs = taken.setSinceMs;
    s.setUnsent = taken.setPending;
  }
  return false;
}

// Paket ohne eigene MO-Ebenen vor Config Mode und Deep Sleep. Der Master behält seine Toggles; links trägt
// ein offenes SET mit, damit ein eigener Toggle kurz vor dem Neustart den Master noch erreicht. Geht das
// Paket verloren, verfallen die Ebenen nach SPLIT_LAYER_REMOTE_TIMEOUT_MS.
inline SplitHidEvent splitLayerReleaseEvent(const SplitLayerSync &s, uint8_t toggles, bool master) {
  if (master) return makeSplitMasterLayerEvent(0, toggles, s.echoSeq);
  return makeSplitLayerEvent(0, toggles, s.setPending, s.setSeq);
}

// Briefkasten Empfangs-Callback (Wi-Fi-Task) -> loop() der linken Hälfte. Das Paket trägt den ganzen
// Zustand: das neueste gilt, ältere dürfen entfallen. Seqlock: der Callback setzt seq ungerade, schreibt und
// setzt seq gerade. loop() verwirft einen Lesevorgang bei ungeradem oder geändertem seq und liest neu.
struct SplitLayerMailbox {
  volatile uint16_t code;
  volatile int8_t arg;
  volatile uint32_t seq;
};

inline void splitLayerMailboxPut(SplitLayerMailbox &m, const SplitHidEvent &ev) {
  m.seq = m.seq + 1;
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  m.code = ev.code;
  m.arg = ev.arg;
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  m.seq = m.seq + 1;
}

// Liefert true und das neueste Paket, wenn seit seenSeq eines vollständig eingetroffen ist. Ein Schreiben
// während des Lesens liefert false; der nächste loop()-Durchlauf liest es.
inline bool splitLayerMailboxTake(SplitLayerMailbox &m, uint32_t &seenSeq, SplitHidEvent &out) {
  for (int attempt = 0; attempt < 4; attempt++) {
    uint32_t s1 = m.seq;
    if (s1 & 1) continue;
    if (s1 == seenSeq) return false;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    SplitHidEvent ev = makeSplitHidEvent(SPLIT_OP_LAYER_STATE, m.code, m.arg);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (m.seq != s1) continue;
    seenSeq = s1;
    out = ev;
    return true;
  }
  return false;
}

// Alles bisher Eingetroffene verwerfen (restartEspNow: ein Paket von davor gilt nicht mehr)
inline void splitLayerMailboxDiscard(SplitLayerMailbox &m, uint32_t &seenSeq) {
  seenSeq = m.seq & ~1u;
}

// Entfernte MO-Ebenen einer Hälfte mit Verfall (SPLIT_LAYER_REMOTE_TIMEOUT_MS ohne Layer-Paket)
struct SplitRemoteLayers {
  uint8_t momentary;
  unsigned long lastRxMs;
};

inline void splitRemoteLayersReset(SplitRemoteLayers &r) {
  memset(&r, 0, sizeof(r));
}

inline void splitRemoteLayersApply(SplitRemoteLayers &r, const SplitHidEvent &ev, unsigned long nowMs) {
  r.momentary = splitLayerMomentary(ev);
  r.lastRxMs = nowMs;
}

// Liefert true, wenn die entfernten MO-Ebenen gerade verfallen sind
inline bool splitRemoteLayersExpire(SplitRemoteLayers &r, unsigned long nowMs,
                                   unsigned long timeoutMs = SPLIT_LAYER_REMOTE_TIMEOUT_MS) {
  if (!r.momentary || (nowMs - r.lastRxMs) < timeoutMs) return false;
  r.momentary = 0;
  return true;
}

// Master nach splitProcessRx: bei Link-Aufbau sofort senden, bei Link-Ausfall die linken MO-Ebenen lösen,
// sonst nach dem Verfall. Liefert true, wenn sie jetzt 0 sind und die aktive Ebene neu zu bestimmen ist.
inline bool splitLayerMasterAfterRx(SplitLayerSync &s, SplitRemoteLayers &r, bool linkWasUp, bool linkUp,
                                    bool linkLost, unsigned long nowMs,
                                    unsigned long timeoutMs = SPLIT_LAYER_REMOTE_TIMEOUT_MS) {
  if (!linkWasUp && linkUp) splitLayerForce(s, nowMs);
  if (linkLost) {
    bool held = r.momentary != 0;
    splitRemoteLayersReset(r);
    return held;
  }
  return splitRemoteLayersExpire(r, nowMs, timeoutMs);
}

// Master: Paket der linken Hälfte auswerten. Ihre MO-Ebenen gelten immer. Ein SET mit neuer Nummer liefert
// true (der Aufrufer übernimmt die Toggles), und seine Nummer geht mit dem nächsten Master-Paket zurück. Ein
// SET mit der schon übernommenen Nummer (Retry, Auffrischen vor der Rückmeldung) ändert nichts: es nähme
// sonst eine spätere Toggle-Änderung des Masters zurück. Ein REPORT löscht die gemerkte Nummer: links ist
// dann kein SET offen (auch das erste Paket nach einem Neustart links ist ein REPORT), und ein späteres SET
// mit zufällig derselben Nummer gilt als neu. Die Sendewarteschlange links hält die Reihenfolge, deshalb
// kommt ein altes SET nie nach dem REPORT an.
inline bool splitLayerMasterReceive(SplitLayerSync &s, SplitRemoteLayers &r, const SplitHidEvent &ev,
                                    unsigned long nowMs) {
  splitRemoteLayersApply(r, ev, nowMs);
  if (!splitLayerIsSet(ev)) {
    s.echoSeq = 0;
    return false;
  }
  if (splitLayerSeq(ev) == s.echoSeq) return false;
  s.echoSeq = splitLayerSeq(ev);
  return true;
}

// Links: Paket des Masters auswerten. Seine MO-Ebenen gelten immer, seine Toggles nur ohne offenes eigenes
// SET (splitLayerAcceptMasterToggles). Liefert true, wenn seine Toggles gelten; der Aufrufer übernimmt sie.
inline bool splitLayerLeftReceive(SplitLayerSync &s, SplitRemoteLayers &r, const SplitHidEvent &ev, unsigned long nowMs) {
  splitRemoteLayersApply(r, ev, nowMs);
  bool adopt = splitLayerAcceptMasterToggles(s, ev, nowMs);
  if (adopt) splitLayerNoteAdoptedToggles(s, splitLayerToggles(ev));
  return adopt;
}

// Links nach (Neu-)Start von ESP-NOW: sofort senden (ein offenes SET bleibt offen, neue Frist), entfernte
// MO-Ebenen und ein Paket aus der Zeit davor verwerfen. Der Aufrufer setzt danach die aktive Ebene neu.
inline void splitLayerLeftRestart(SplitLayerSync &s, SplitRemoteLayers &r, SplitLayerMailbox &m, uint32_t &seenSeq,
                                  unsigned long nowMs) {
  splitLayerForce(s, nowMs);
  splitRemoteLayersReset(r);
  splitLayerMailboxDiscard(m, seenSeq);
}
