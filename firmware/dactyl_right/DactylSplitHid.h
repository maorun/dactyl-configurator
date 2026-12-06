#pragma once
/*
 * DactylSplitHid.h — ESP-NOW-Protokoll zwischen linker Hälfte (Sender) und rechter Hälfte (Master).
 *
 * Die linke Hälfte löst Layer, Tap-Hold, Combos und Key-Pairs selbst auf (DactylLogic.h) und sendet
 * nur fertige HID-Operationen. Der Master führt sie auf seiner BLE-HID-Verbindung zum Mac aus.
 *
 * Eingebunden von firmware/dactyl_left/dactyl_left.ino, firmware/dactyl_right/dactyl_right.ino und
 * den Host-Tests (firmware/tests/test_split_hid.cpp). Keine Arduino- oder ESP-IDF-Abhängigkeit.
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
// Authentifizierte Pakete links -> Master (splitPacketAuth)
// -----------------------------------------------------------------------------
// Auf dem Draht steht SplitWirePacket: das Ereignis, ein Zähler und ein 32-Bit-Tag (SipHash-2-4 über Ereignis, Zähler
// und Session, gekürzt). Die Session (24 Bit, nach jedem Start der linken Hälfte zufällig) geht nur im HEARTBEAT über
// den Draht (code + arg); alle anderen Pakete gelten für die Session des letzten gültigen HEARTBEAT, ihr Tag deckt
// sie ab. Der Master nimmt ein Paket nur mit gültigem Tag und einem Zähler über dem zuletzt angenommenen derselben
// Session an. Ein HEARTBEAT mit anderer, nicht kürzlich verlassener Session und gültigem Tag eröffnet eine neue Session (Zähler beginnt neu).
// Das 4-Byte-Format ohne Zähler und Tag nimmt der Master nicht mehr an. Der Schlüssel kommt aus DactylSplitKey.h
// (splitAuthKey() in DactylSplitCrypto.h). Rückrichtung Master -> links bleibt unverändert (4 Byte).
struct __attribute__((packed)) SplitWirePacket {
  SplitHidEvent ev;
  uint32_t counter;
  uint32_t tag;
};
static_assert(sizeof(SplitWirePacket) == 12, "SplitWirePacket muss 12 Byte groß sein");

#define SPLIT_AUTH_KEY_LEN 16
#define SPLIT_AUTH_SESSION_MASK 0xFFFFFFu
#define SPLIT_AUTH_ROTATE_AT 0xFFFF0000u // ab hier wechselt der nächste HEARTBEAT die Session (Zähler vor Überlauf)

inline uint64_t splitSipRotl(uint64_t x, int b) { return (x << b) | (x >> (64 - b)); }

// SipHash-2-4 (Aumasson/Bernstein), 128-Bit-Schlüssel, 64-Bit-Ausgabe
inline uint64_t splitSipHash24(const uint8_t key[SPLIT_AUTH_KEY_LEN], const uint8_t *m, size_t n) {
  uint64_t k0 = 0, k1 = 0;
  for (int i = 0; i < 8; i++) {
    k0 |= (uint64_t)key[i] << (8 * i);
    k1 |= (uint64_t)key[8 + i] << (8 * i);
  }
  uint64_t v0 = k0 ^ 0x736f6d6570736575ULL, v1 = k1 ^ 0x646f72616e646f6dULL;
  uint64_t v2 = k0 ^ 0x6c7967656e657261ULL, v3 = k1 ^ 0x7465646279746573ULL;
#define SPLIT_SIPROUND                                                                                      \
  v0 += v1; v1 = splitSipRotl(v1, 13); v1 ^= v0; v0 = splitSipRotl(v0, 32);                                  \
  v2 += v3; v3 = splitSipRotl(v3, 16); v3 ^= v2;                                                            \
  v0 += v3; v3 = splitSipRotl(v3, 21); v3 ^= v0;                                                            \
  v2 += v1; v1 = splitSipRotl(v1, 17); v1 ^= v2; v2 = splitSipRotl(v2, 32);
  size_t full = n & ~(size_t)7;
  for (size_t i = 0; i < full; i += 8) {
    uint64_t w = 0;
    for (int j = 0; j < 8; j++) w |= (uint64_t)m[i + j] << (8 * j);
    v3 ^= w;
    SPLIT_SIPROUND SPLIT_SIPROUND
    v0 ^= w;
  }
  uint64_t last = (uint64_t)n << 56;
  for (size_t j = 0; j < (n & 7); j++) last |= (uint64_t)m[full + j] << (8 * j);
  v3 ^= last;
  SPLIT_SIPROUND SPLIT_SIPROUND
  v0 ^= last;
  v2 ^= 0xff;
  SPLIT_SIPROUND SPLIT_SIPROUND SPLIT_SIPROUND SPLIT_SIPROUND
#undef SPLIT_SIPROUND
  return v0 ^ v1 ^ v2 ^ v3;
}

// Tag über Ereignis (4 Byte), Zähler (4 Byte), Session (3 Byte) und das Richtungsbyte 'L' (links -> Master)
inline uint32_t splitAuthTag(const uint8_t key[SPLIT_AUTH_KEY_LEN], const SplitHidEvent &ev, uint32_t counter,
                             uint32_t session) {
  uint8_t m[12];
  m[0] = ev.op;
  m[1] = (uint8_t)ev.arg;
  m[2] = (uint8_t)(ev.code & 0xFF);
  m[3] = (uint8_t)(ev.code >> 8);
  for (int i = 0; i < 4; i++) m[4 + i] = (uint8_t)(counter >> (8 * i));
  for (int i = 0; i < 3; i++) m[8 + i] = (uint8_t)(session >> (8 * i));
  m[11] = 'L';
  return (uint32_t)(splitSipHash24(key, m, sizeof(m)) & 0xFFFFFFFFu);
}

// Sender (linke Hälfte): Session und letzter vergebener Zähler
struct SplitAuthSender {
  uint32_t session;
  uint32_t counter;
};

inline uint32_t splitAuthNextSession(uint32_t session) {
  uint32_t next = (session + 1) & SPLIT_AUTH_SESSION_MASK;
  return next == 0 ? 1 : next;
}

// seed: Zufallswert beim Start (esp_random). Session 0 ist ungültig.
inline void splitAuthSenderReset(SplitAuthSender &s, uint32_t seed) {
  s.session = seed & SPLIT_AUTH_SESSION_MASK;
  if (s.session == 0) s.session = 1;
  s.counter = 0;
}

// Ereignis unverändert versiegeln (ein HEARTBEAT muss seine Session schon tragen). false: Zähler erschöpft.
inline bool splitAuthSeal(SplitAuthSender &s, const uint8_t key[SPLIT_AUTH_KEY_LEN], const SplitHidEvent &ev,
                          SplitWirePacket &out) {
  if (s.counter == 0xFFFFFFFFu) return false;
  s.counter++;
  out.ev = ev;
  out.counter = s.counter;
  out.tag = splitAuthTag(key, ev, s.counter, s.session);
  return true;
}

// Ereignis aus der Sendewarteschlange versiegeln: ein HEARTBEAT bekommt die Session (und wechselt sie vor einem
// Zählerüberlauf), jedes Senden und jede Wiederholung bekommt einen neuen Zähler.
inline bool splitAuthSealQueued(SplitAuthSender &s, const uint8_t key[SPLIT_AUTH_KEY_LEN], SplitHidEvent ev,
                                SplitWirePacket &out) {
  if (ev.op == SPLIT_OP_HEARTBEAT) {
    if (s.counter >= SPLIT_AUTH_ROTATE_AT) {
      s.session = splitAuthNextSession(s.session);
      s.counter = 0;
    }
    ev.code = (uint16_t)(s.session & 0xFFFF);
    ev.arg = (int8_t)(uint8_t)(s.session >> 16);
  }
  return splitAuthSeal(s, key, ev, out);
}

// Empfänger (Master): Session und letzter angenommener Zähler. Nur der Wi-Fi-Task berührt den Zustand.
// old[]: die zuletzt verlassenen Sessions. Ein HEARTBEAT einer dieser Sessions öffnet sie nie wieder, auch nicht mit
// gültigem Tag: ein aufgezeichneter alter HEARTBEAT spielt so keine alte Session mehr ein (Replay-Schutz ohne Uhr).
#define SPLIT_AUTH_OLD_SESSIONS 8
struct SplitAuthReceiver {
  bool haveSession;
  uint32_t session;
  uint32_t lastCounter;
  uint32_t old[SPLIT_AUTH_OLD_SESSIONS];
  uint8_t oldNext;
};

inline void splitAuthReceiverReset(SplitAuthReceiver &r) {
  memset(&r, 0, sizeof(r)); // Session 0 gibt es nie: ein leerer Eintrag von old[] trifft keine Session
}

inline bool splitAuthSessionIsOld(const SplitAuthReceiver &r, uint32_t session) {
  for (int i = 0; i < SPLIT_AUTH_OLD_SESSIONS; i++) if (r.old[i] == session) return true;
  return false;
}

inline bool splitAuthTagEqual(uint32_t a, uint32_t b) {
  uint32_t d = a ^ b; // ohne frühen Ausstieg
  return d == 0;
}

// Prüft Absender, Länge, Inhalt, Tag und Zähler eines empfangenen Pakets. Nur ein gültiges Paket landet in out und
// ändert den Zustand von rx.
inline bool parseSplitHidPacket(SplitAuthReceiver &rx, const uint8_t key[SPLIT_AUTH_KEY_LEN], const uint8_t *srcMac,
                                const uint8_t *data, int len, SplitHidEvent &out) {
  if (srcMac == nullptr || data == nullptr) return false;
  if (memcmp(srcMac, SPLIT_LEFT_MAC, sizeof(SPLIT_LEFT_MAC)) != 0) return false;
  if (len != (int)sizeof(SplitWirePacket)) return false;
  SplitWirePacket pkt;
  memcpy(&pkt, data, sizeof(pkt));
  if (!isValidSplitHidEvent(pkt.ev)) return false;
  if (pkt.counter == 0) return false;
  bool opensSession = false;
  uint32_t session;
  if (pkt.ev.op == SPLIT_OP_HEARTBEAT) {
    session = splitAuthSessionOf(pkt.ev);
    opensSession = !rx.haveSession || session != rx.session;
    if (opensSession && splitAuthSessionIsOld(rx, session)) return false; // Replay einer verlassenen Session
  } else {
    if (!rx.haveSession) return false;
    session = rx.session;
  }
  if (!splitAuthTagEqual(splitAuthTag(key, pkt.ev, pkt.counter, session), pkt.tag)) return false;
  if (!opensSession && pkt.counter <= rx.lastCounter) return false;
  if (opensSession && rx.haveSession) {
    rx.old[rx.oldNext] = rx.session;
    rx.oldNext = (uint8_t)((rx.oldNext + 1) % SPLIT_AUTH_OLD_SESSIONS);
  }
  rx.haveSession = true;
  rx.session = session;
  rx.lastCounter = pkt.counter;
  out = pkt.ev;
  return true;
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

// -----------------------------------------------------------------------------
// One-Shot-Ebenen beider Hälften (SPLIT_OP_OSL)
// -----------------------------------------------------------------------------
// Jede Hälfte meldet ihre vorgemerkten One-Shot-Ebenen (Bits 0..7) und die Vormerkungen der anderen Hälfte, die sie
// mit einem Tastendruck verbraucht hat (Bits 8..15). Der Besitzer löscht eine verbrauchte Vormerkung und meldet seinen
// neuen Stand; so gilt die Ebene nur für einen Tastendruck, auch wenn beide Hälften fast gleichzeitig tippen.
// Das Paket trägt den ganzen Zustand: das neueste gilt. Der Absender sendet bei jeder Änderung und, solange er
// etwas vormerkt oder meldet, jede Sekunde (der Empfänger lässt ein Spiegelbild nach SPLIT_LAYER_REMOTE_TIMEOUT_MS
// ohne Paket verfallen). Eine verbrauchte Vormerkung wird wiederholt, bis der Besitzer sie in seinem Stand gelöscht hat.
// Eine verbrauchte Vormerkung wird so lange wiederholt, bis der Besitzer sie gelöscht hat (verlorenes Paket)
#define SPLIT_OSL_USED_REPEAT_MS 100
struct SplitOslSync {
  uint8_t sentArmed;
  uint8_t sentUsed;
  unsigned long lastSentMs;
};

inline void splitOslReset(SplitOslSync &s) {
  memset(&s, 0, sizeof(s));
}

inline SplitHidEvent makeSplitOslEvent(uint8_t armed, uint8_t used) {
  return makeSplitHidEvent(SPLIT_OP_OSL, (uint16_t)(armed | ((uint16_t)used << 8)), 0);
}
inline uint8_t splitOslArmed(const SplitHidEvent &ev) { return (uint8_t)(ev.code & 0xFF); }
inline uint8_t splitOslUsed(const SplitHidEvent &ev) { return (uint8_t)(ev.code >> 8); }

// Eigenen Zustand senden, wenn fällig. send(ev) liefert true, wenn das Paket gesendet oder eingereiht ist; ein
// Fehlschlag stellt den Stand vor dem Versuch wieder her (der nächste Aufruf sendet neu).
template <class SendFn>
bool splitOslSendIfDue(SplitOslSync &s, uint8_t armed, uint8_t used, unsigned long nowMs, bool linkUp, SendFn send,
                       unsigned long refreshIntervalMs = SPLIT_LAYER_REFRESH_MS) {
  bool changed = armed != s.sentArmed || used != s.sentUsed;
  unsigned long interval = used != 0 ? (unsigned long)SPLIT_OSL_USED_REPEAT_MS : refreshIntervalMs;
  bool due = (armed | used) != 0 && linkUp && (unsigned long)(nowMs - s.lastSentMs) >= interval;
  if (!changed && !due) return false;
  if (!send(makeSplitOslEvent(armed, used))) return false;
  s.sentArmed = armed;
  s.sentUsed = used;
  s.lastSentMs = nowMs;
  return true;
}

// -----------------------------------------------------------------------------
// Mauspräzision beider Hälften (SPLIT_OP_MOUSE_SPEED)
// -----------------------------------------------------------------------------
// Jede Hälfte meldet ihre gehaltenen MOUSE_SLOW (Bit 0) und MOUSE_FAST (Bit 1). Das Paket trägt den ganzen Zustand:
// das neueste gilt. Der Absender sendet bei jeder Änderung und, solange er etwas hält, jede Sekunde; der Empfänger
// lässt das Spiegelbild nach MOUSE_SPEED_REMOTE_TIMEOUT_MS ohne Paket verfallen (kein hängendes Tempo bei Funkausfall).
// Nach einer Änderung folgt nach SPLIT_LAYER_REPEAT_MS eine zweite Kopie (gleicher Zustand, Duplikate sind harmlos),
// sonst hielte ein verlorenes Loslass-Paket das Tempo bis zum Verfall.
struct SplitMouseSpeedSync {
  uint8_t sentMask;
  bool copyPending;
  unsigned long lastSentMs;
};

inline void splitMouseSpeedReset(SplitMouseSpeedSync &s) {
  memset(&s, 0, sizeof(s));
}

inline SplitHidEvent makeSplitMouseSpeedEvent(uint8_t mask) {
  return makeSplitHidEvent(SPLIT_OP_MOUSE_SPEED, (uint16_t)(mask & 3), 0);
}

// Eigenen Zustand senden, wenn fällig. Ein Fehlschlag stellt den Stand vor dem Versuch wieder her.
template <class SendFn>
bool splitMouseSpeedSendIfDue(SplitMouseSpeedSync &s, uint8_t mask, unsigned long nowMs, bool linkUp, SendFn send,
                              unsigned long refreshIntervalMs = SPLIT_LAYER_REFRESH_MS) {
  bool changed = mask != s.sentMask;
  unsigned long since = (unsigned long)(nowMs - s.lastSentMs);
  bool due = (s.copyPending && since >= SPLIT_LAYER_REPEAT_MS) || (mask != 0 && linkUp && since >= refreshIntervalMs);
  if (!changed && !due) return false;
  if (!send(makeSplitMouseSpeedEvent(mask))) return false;
  s.copyPending = changed;
  s.sentMask = mask;
  s.lastSentMs = nowMs;
  return true;
}

// -----------------------------------------------------------------------------
// Master: Zustand der gehaltenen Eingaben je Hälfte
// -----------------------------------------------------------------------------
// Ein Retry der linken Seite kann ein Paket doppelt zustellen; ein Press setzt nur den Zustand, ein Release
// löst nur Gedrücktes. Bleiben die Pakete SPLIT_LINK_TIMEOUT_MS lang aus, löst der Master genau die linken
// Eingaben (keine hängende Taste bei Funkausfall). Im ruhigen Standby greift SPLIT_STANDBY_TIMEOUT_MS.
#ifndef SPLIT_LINK_TIMEOUT_MS
#define SPLIT_LINK_TIMEOUT_MS 3000
#endif

struct SplitHeldSet {
  uint8_t keys[32];     // Bitfeld für Tastatur-Codes 0..255
  uint32_t media;       // Media-Bitmaske (20 Bit)
  uint8_t mouse;        // Maus-Buttons
  uint8_t oneShot;      // gehaltene One-Shot-Modifier-Tasten (kein HID-Report, nur Zustand)
};

inline void splitSetClear(SplitHeldSet &s) {
  memset(&s, 0, sizeof(s));
}

inline bool splitSetHasKey(const SplitHeldSet &s, uint8_t code) {
  return (s.keys[code >> 3] >> (code & 7)) & 1;
}

inline void splitSetKey(SplitHeldSet &s, uint8_t code, bool held) {
  uint8_t bit = (uint8_t)(1u << (code & 7));
  if (held) s.keys[code >> 3] |= bit;
  else s.keys[code >> 3] &= (uint8_t)~bit;
}

inline bool splitSetAny(const SplitHeldSet &s) {
  for (uint8_t b : s.keys) if (b) return true;
  return s.media != 0 || s.mouse != 0 || s.oneShot != 0;
}

struct SplitLeftHeld {
  SplitHeldSet set;
  unsigned long lastRxMs;
  bool linkUp;
  // Firmwarestand der linken Hälfte aus SPLIT_OP_FW_VERSION; 0 = unbekannt (kein Paket seit dem Link-Aufbau)
  uint16_t fw;
  // Beginn des Links: Fenster für splitLeftFwStatus
  unsigned long fwSinceMs;
  // Link-Statistik für die App (SPLIT_LINK, DEVICE_INFO.left_link); splitHeldReset setzt sie zurück
  unsigned long linkChangedMs;   // letzter Wechsel des Links (auf/ab)
  bool everUp;                   // seit dem Start kam mindestens ein Paket
  uint32_t linkLosses;           // Link-Timeouts
  uint32_t rxDropped;            // verworfene Pakete bei vollem Empfangsring
  uint32_t keyDropped;           // KEY_EVENTs über SPLIT_KEY_EVENTS_PER_RX (nicht gemeldet)
  // Signalstärke der geprüften Pakete (dBm), nur vom Wi-Fi-Task geschrieben (splitNoteRssi): Durchschnitt in
  // 1/16 dBm und Minimum seit dem Start; rssiValid false = noch kein Paket
  bool rssiValid;
  int16_t rssiAvg16;
  int8_t rssiMin;
  // Wartender Einzel-Tipp links (SPLIT_OP_TAP_PENDING) und Empfangszeit der Meldung
  bool tapPending;
  unsigned long tapPendingMs;
  // Unentschiedene Mod-Tap-Taste links (SPLIT_OP_HOLD_PENDING) und Empfangszeit der Meldung
  bool holdPending;
  unsigned long holdPendingMs;
  // Die linke Hälfte hat zuletzt eine Aktion aufgezeichnet (Notiz SPLIT_OP_REPEAT code 2): Repeat rechts lässt
  // sie dann links wiederholen. Rechts löscht es beim Aufzeichnen einer eigenen Aktion; die linke Hälfte setzt es
  // mit code 3 zurück, wenn sie neu startet (ein Link-Ausfall allein ändert nichts: links behält ihre Aktion).
  bool repeatLastLeft;
  // Offene Repeat-Taste links (SPLIT_OP_REPEAT): wer die Wiederholung ausführt, ihre Nummer (REPEAT_RUN) und
  // die rechts ausgeführte Aktion
  uint8_t repeatReq;       // SPLIT_REPEAT_REQ_*
  uint8_t repeatReqSeq;    // Nummer des REPEAT_RUN, wenn links wiederholt
  uint8_t repeatKeySeq;    // Nummer der offenen Repeat-Taste links (SPLIT_OP_REPEAT arg)
  uint16_t repeatReqAction;
};

inline void splitCountAdd(uint32_t &counter, uint32_t n) {
  counter = (n > 0xFFFFFFFFu - counter) ? 0xFFFFFFFFu : counter + n;
}

inline void splitHeldReset(SplitLeftHeld &h) {
  memset(&h, 0, sizeof(h));
}

// Ein Paket der linken Hälfte, das Entschlüsselung und Formatprüfung bestanden hat (Wi-Fi-Task, einziger Schreiber).
// Gleitender Durchschnitt mit Gewicht 1/8; Werte außerhalb von -127..0 dBm sind keine Messung und zählen nicht.
#define SPLIT_RSSI_MIN_DBM (-127)
inline void splitNoteRssi(SplitLeftHeld &h, int rssi) {
  if (rssi < SPLIT_RSSI_MIN_DBM || rssi > 0) return;
  int avg16 = h.rssiValid ? h.rssiAvg16 : rssi * 16;
  avg16 += (rssi * 16 - avg16) / 8;
  h.rssiAvg16 = (int16_t)avg16;
  h.rssiMin = (!h.rssiValid || rssi < h.rssiMin) ? (int8_t)rssi : h.rssiMin;
  h.rssiValid = true;
}

// Durchschnitt in dBm, gerundet auf den nächsten ganzen Wert (nur mit rssiValid)
inline int splitRssiAvg(const SplitLeftHeld &h) {
  int a = h.rssiAvg16;
  return (a >= 0 ? a + 8 : a - 8) / 16;
}

inline bool splitHeldKey(const SplitLeftHeld &h, uint8_t code) {
  return splitSetHasKey(h.set, code);
}

inline bool splitHeldAny(const SplitLeftHeld &h) {
  return splitSetAny(h.set);
}

// -----------------------------------------------------------------------------
// Repeat über beide Hälften (SPLIT_OP_REPEAT, SPLIT_OP_REPEAT_RUN)
// -----------------------------------------------------------------------------
// Jede Hälfte zeichnet ihre letzte Aktion auf (DactylLogic.h) und führt eine Wiederholung selbst aus: nur sie
// kennt ihre Tastenpaare und Makros. Der Master merkt sich nur, welche Hälfte zuletzt eine Aktion aufgezeichnet
// hat: die linke Hälfte meldet es mit der Notiz SPLIT_OP_REPEAT code 2 (code 3 = nichts aufgezeichnet, beim Start
// von ESP-NOW), rechts löscht eine aufgezeichnete eigene Aktion das Merkmal (repeatLastLeft).
// - Repeat-Taste rechts, links war zuletzt: REPEAT_RUN an die linke Hälfte (Drücken und Loslassen, gleiche Nummer).
// - Repeat-Taste links: SPLIT_OP_REPEAT (code 1/0, arg = Nummer) an den Master. War rechts zuletzt, wiederholt der
//   Master seine Aktion; war links zuletzt, schickt er REPEAT_RUN zurück.
// Der Master hat keine Warteschlange mit Wiederholung. Er schickt jedes REPEAT_RUN nach SPLIT_REPEAT_COPY_MS und
// SPLIT_REPEAT_COPY2_MS noch einmal und frischt das offene Drücken jede SPLIT_REPEAT_REFRESH_MS auf. Die Nummer
// macht Kopien wirkungslos. Links beendet ein Lauf ohne Auffrischung nach SPLIT_REPEAT_RUN_TIMEOUT_MS: ein
// verlorenes Loslassen hält keine Taste dauerhaft.
#define SPLIT_REPEAT_COPY_MS 30
#define SPLIT_REPEAT_COPY2_MS 100
#define SPLIT_REPEAT_PENDING 8
#define SPLIT_REPEAT_REFRESH_MS 1000
#define SPLIT_REPEAT_RUN_TIMEOUT_MS 3000
// Nach so langer Ruhe gilt jede Nummer als neu (Master neu gestartet: seine Nummern beginnen zufällig)
#define SPLIT_REPEAT_STALE_MS 500

enum SplitRepeatReq : uint8_t {
  SPLIT_REPEAT_REQ_NONE = 0,
  SPLIT_REPEAT_REQ_RIGHT = 1, // der Master führt die Wiederholung aus
  SPLIT_REPEAT_REQ_LEFT = 2   // die linke Hälfte führt sie aus (REPEAT_RUN gesendet)
};

enum SplitRepeatStep : uint8_t {
  SPLIT_REPEAT_STEP_NONE = 0,
  SPLIT_REPEAT_STEP_LOCAL_PRESS,
  SPLIT_REPEAT_STEP_LOCAL_RELEASE,
  SPLIT_REPEAT_STEP_SEND
};

// Master: Absender der REPEAT_RUN-Pakete mit Nummer, Kopien und Auffrischung des offenen Drückens
struct SplitRepeatSender {
  SplitHidEvent pend[SPLIT_REPEAT_PENDING];
  unsigned long due[SPLIT_REPEAT_PENDING];
  uint8_t count;
  uint8_t seq;
  bool open;               // ein REPEAT_RUN-Drücken ist offen (Auffrischung läuft)
  bool openAlt;            // das offene Drücken ist ein ALT_REPEAT (die Auffrischung trägt das Flag)
  uint8_t openSeq;
  unsigned long refreshDue;
};

inline void splitRepeatSenderReset(SplitRepeatSender &s, uint8_t seed) {
  memset(&s, 0, sizeof(s));
  s.seq = (uint8_t)(seed % 127);
}

inline uint8_t splitRepeatNextSeq(SplitRepeatSender &s) {
  s.seq = (uint8_t)((s.seq % 127) + 1);
  return s.seq;
}

// Das Paket wurde gerade gesendet (auch bei einem Sendefehler): zwei Kopien vormerken
inline void splitRepeatSchedule(SplitRepeatSender &s, const SplitHidEvent &ev, unsigned long nowMs) {
  const unsigned long gaps[2] = {SPLIT_REPEAT_COPY_MS, SPLIT_REPEAT_COPY2_MS};
  for (unsigned long gap : gaps) {
    if (s.count >= SPLIT_REPEAT_PENDING) return;
    s.pend[s.count] = ev;
    s.due[s.count] = nowMs + gap;
    s.count++;
  }
}

inline bool splitRepeatDue(SplitRepeatSender &s, unsigned long nowMs, SplitHidEvent &out) {
  for (uint8_t i = 0; i < s.count; i++) {
    if ((long)(nowMs - s.due[i]) < 0) continue;
    out = s.pend[i];
    for (uint8_t j = i + 1; j < s.count; j++) {
      s.pend[j - 1] = s.pend[j];
      s.due[j - 1] = s.due[j];
    }
    s.count--;
    return true;
  }
  return false;
}

inline SplitHidEvent makeSplitRepeatRun(bool press, uint8_t seq, bool alt = false) {
  return makeSplitHidEvent(SPLIT_OP_REPEAT_RUN, press ? (alt ? SPLIT_REPEAT_RUN_CODE_ALT_PRESS : 1) : 0, (int8_t)seq);
}

// Offenes Drücken: die Auffrischung läuft, bis es endet oder ein neues Drücken es ersetzt (links gilt nur eines)
inline void splitRepeatOpen(SplitRepeatSender &s, uint8_t seq, unsigned long nowMs, bool alt = false) {
  s.open = true;
  s.openAlt = alt;
  s.openSeq = seq;
  s.refreshDue = nowMs + SPLIT_REPEAT_REFRESH_MS;
}

inline void splitRepeatClose(SplitRepeatSender &s, uint8_t seq) {
  if (s.open && s.openSeq == seq) s.open = false;
}

// Auffrischung des offenen Drückens (gleiche Nummer: links nur ein Lebenszeichen, kein neuer Druck)
inline bool splitRepeatRefresh(SplitRepeatSender &s, unsigned long nowMs, SplitHidEvent &out) {
  if (!s.open || (long)(nowMs - s.refreshDue) < 0) return false;
  s.refreshDue = nowMs + SPLIT_REPEAT_REFRESH_MS;
  out = makeSplitRepeatRun(true, s.openSeq, s.openAlt);
  return true;
}

// Master: Repeat-Taste rechts. true = die linke Hälfte führt aus; run ist das Paket zum Senden.
inline bool splitRepeatRightPress(const SplitLeftHeld &h, SplitRepeatSender &s, SplitHidEvent &run,
                                  unsigned long nowMs, bool alt = false) {
  if (!h.linkUp || !h.repeatLastLeft) return false;
  uint8_t seq = splitRepeatNextSeq(s);
  run = makeSplitRepeatRun(true, seq, alt);
  splitRepeatOpen(s, seq, nowMs, alt);
  return true;
}

// Master: Repeat-Taste rechts losgelassen, die linke Hälfte hat ausgeführt. Liefert das Loslassen.
inline SplitHidEvent splitRepeatRightRelease(SplitRepeatSender &s, uint8_t seq) {
  splitRepeatClose(s, seq);
  return makeSplitRepeatRun(false, seq);
}

// Eine offene Repeat-Taste links endet: was der Aufrufer jetzt tun muss
struct SplitRepeatEnd {
  uint16_t rightAction;  // rechts gehaltene Aktion lösen (0 = keine)
  bool sendRun;          // REPEAT_RUN-Loslassen an die linke Hälfte senden
  SplitHidEvent run;
};

// Master: die offene Repeat-Taste links endet ohne ihr Loslassen (RELEASE_ALL, Link-Ausfall, voller Ring,
// Mac getrennt, neues Drücken mit anderer Nummer).
inline SplitRepeatEnd splitRepeatLeftCancel(SplitLeftHeld &h, SplitRepeatSender &s) {
  SplitRepeatEnd e = {};
  if (h.repeatReq == SPLIT_REPEAT_REQ_RIGHT) {
    e.rightAction = h.repeatReqAction;
  } else if (h.repeatReq == SPLIT_REPEAT_REQ_LEFT) {
    e.sendRun = true;
    e.run = splitRepeatRightRelease(s, h.repeatReqSeq);
  }
  h.repeatReq = SPLIT_REPEAT_REQ_NONE;
  h.repeatReqAction = 0;
  return e;
}

// Master: Repeat-Taste links (SPLIT_OP_REPEAT). Ein Retry-Duplikat (gleiche Nummer) ändert nichts; ein Drücken mit
// anderer Nummer ersetzt eine offene Taste, deren Loslassen verloren ging (old beschreibt, was dann zu beenden ist).
inline SplitRepeatStep splitRepeatLeftKey(SplitLeftHeld &h, const SplitHidEvent &ev, SplitRepeatSender &s,
                                          SplitHidEvent &run, SplitRepeatEnd &old, unsigned long nowMs) {
  old = SplitRepeatEnd();
  if (ev.op != SPLIT_OP_REPEAT || (ev.code > 1 && ev.code != SPLIT_REPEAT_CODE_ALT_PRESS)) return SPLIT_REPEAT_STEP_NONE;
  uint8_t keySeq = (uint8_t)ev.arg;
  if (ev.code != 0) {
    if (h.repeatReq != SPLIT_REPEAT_REQ_NONE) {
      if (keySeq == h.repeatKeySeq) return SPLIT_REPEAT_STEP_NONE;
      old = splitRepeatLeftCancel(h, s);
    }
    h.repeatKeySeq = keySeq;
    if (h.repeatLastLeft && h.linkUp) {
      h.repeatReq = SPLIT_REPEAT_REQ_LEFT;
      h.repeatReqSeq = splitRepeatNextSeq(s);
      run = makeSplitRepeatRun(true, h.repeatReqSeq, ev.code == SPLIT_REPEAT_CODE_ALT_PRESS);
      splitRepeatOpen(s, h.repeatReqSeq, nowMs, ev.code == SPLIT_REPEAT_CODE_ALT_PRESS);
      return SPLIT_REPEAT_STEP_SEND;
    }
    h.repeatReq = SPLIT_REPEAT_REQ_RIGHT;
    return SPLIT_REPEAT_STEP_LOCAL_PRESS;
  }
  if (h.repeatReq == SPLIT_REPEAT_REQ_NONE || keySeq != h.repeatKeySeq) return SPLIT_REPEAT_STEP_NONE;
  if (h.repeatReq == SPLIT_REPEAT_REQ_RIGHT) {
    h.repeatReq = SPLIT_REPEAT_REQ_NONE;
    return SPLIT_REPEAT_STEP_LOCAL_RELEASE;
  }
  h.repeatReq = SPLIT_REPEAT_REQ_NONE;
  run = splitRepeatRightRelease(s, h.repeatReqSeq);
  return SPLIT_REPEAT_STEP_SEND;
}

// Master: ein Repeat-Ereignis der linken Hälfte ausführen (SPLIT_OP_REPEAT oder RELEASE_ALL). Env liefert die
// Ausführung: uint16_t lastAction(), uint16_t altAction(uint16_t) (eigene Paare vor der festen Tabelle), void localPress(uint16_t), void localRelease(uint16_t) und
// void sendRun(const SplitHidEvent &). Der Aufrufer hält den Mutex der Logik (DactylLogic.h).
template <class Env>
inline void splitRepeatApplyEnd(const SplitRepeatEnd &e, Env &env) {
  if (e.rightAction) env.localRelease(e.rightAction);
  if (e.sendRun) env.sendRun(e.run);
}

template <class Env>
inline void splitRepeatMasterEvent(SplitLeftHeld &h, SplitRepeatSender &s, const SplitHidEvent &ev,
                                   unsigned long nowMs, Env &env) {
  if (ev.op == SPLIT_OP_RELEASE_ALL) {
    splitRepeatApplyEnd(splitRepeatLeftCancel(h, s), env);
    return;
  }
  SplitHidEvent run = {};
  SplitRepeatEnd old = {};
  SplitRepeatStep step = splitRepeatLeftKey(h, ev, s, run, old, nowMs);
  splitRepeatApplyEnd(old, env);
  if (step == SPLIT_REPEAT_STEP_LOCAL_PRESS) {
    uint16_t a = env.lastAction();
    if (ev.code == SPLIT_REPEAT_CODE_ALT_PRESS) a = env.altAction(a);
    h.repeatReqAction = a;
    if (a) env.localPress(a);
  } else if (step == SPLIT_REPEAT_STEP_LOCAL_RELEASE) {
    uint16_t a = h.repeatReqAction;
    h.repeatReqAction = 0;
    if (a) env.localRelease(a);
  } else if (step == SPLIT_REPEAT_STEP_SEND) {
    env.sendRun(run);
  }
}

// Ein Ende (Loslassen, RELEASE_ALL) darf nicht verloren gehen, wenn der Mutex der Logik belegt ist: der Master
// merkt es sich und führt es beim nächsten Durchlauf aus. RELEASE_ALL beendet auch ein einzelnes Loslassen.
struct SplitRepeatDeferred {
  SplitHidEvent ev;
  bool valid;
};

inline bool splitRepeatDeferrable(const SplitHidEvent &ev) {
  return ev.op == SPLIT_OP_RELEASE_ALL || (ev.op == SPLIT_OP_REPEAT && ev.code == 0);
}

// Ein zweites Ende einer anderen Taste ersetzt das ältere nicht: beide zusammen beendet RELEASE_ALL
inline void splitRepeatDefer(SplitRepeatDeferred &d, const SplitHidEvent &ev) {
  if (!splitRepeatDeferrable(ev)) return;
  if (d.valid && d.ev.op == SPLIT_OP_RELEASE_ALL) return;
  if (d.valid && ev.op == SPLIT_OP_REPEAT && (d.ev.op != SPLIT_OP_REPEAT || d.ev.arg != ev.arg)) {
    d.ev = makeSplitHidEvent(SPLIT_OP_RELEASE_ALL);
    return;
  }
  d.ev = ev;
  d.valid = true;
}

// Ein vorgemerktes Ende ausführen. tryApply(ev) liefert false, wenn der Mutex der Logik belegt ist.
template <class Apply>
inline void splitRepeatServicePending(SplitRepeatDeferred &d, Apply tryApply) {
  if (d.valid && tryApply(d.ev)) d.valid = false;
}

// Ein Ereignis der linken Hälfte zustellen: ein älteres vorgemerktes Ende läuft zuerst (Reihenfolge). Gelingt es
// nicht, ist der Mutex belegt; das neue Ereignis wartet dann nicht noch einmal, sondern wird vorgemerkt (loop()
// bliebe sonst doppelt so lange stehen). Ein Drücken geht in diesem Fall verloren, ein Loslassen nicht.
// Rückgabe: true = zugestellt.
template <class Apply>
inline bool splitRepeatDeliver(SplitRepeatDeferred &d, const SplitHidEvent &ev, Apply tryApply) {
  splitRepeatServicePending(d, tryApply);
  if (!d.valid && tryApply(ev)) return true;
  splitRepeatDefer(d, ev);
  return false;
}

// Master: ein Tastenpaar, das die rechte Hälfte für eine linke Repeat-Taste hält, vor einer Änderung der
// Paar-Tabelle lösen. Liefert die zu lösende Aktion (0 = keine); die Aktion ist danach aus dem Zustand entfernt.
template <class IsPair>
inline uint16_t splitRepeatTakeHeldPair(SplitLeftHeld &h, IsPair isPair) {
  if (h.repeatReq != SPLIT_REPEAT_REQ_RIGHT || !h.repeatReqAction || !isPair(h.repeatReqAction)) return 0;
  uint16_t a = h.repeatReqAction;
  h.repeatReqAction = 0;
  return a;
}

// Links: Zustand eines vom Master gestarteten Repeat
struct SplitRepeatRun {
  uint8_t seq;          // Nummer des letzten Drückens
  bool active;
  uint16_t action;      // ausgeführte Aktion (0 = keine)
  unsigned long lastMs; // letztes Drücken oder Auffrischen
};

enum SplitRepeatRunResult : uint8_t {
  SPLIT_REPEAT_RUN_NONE = 0,
  SPLIT_REPEAT_RUN_PRESS,
  SPLIT_REPEAT_RUN_RELEASE
};

// a ist in der Reihenfolge 1..127 (mit Umlauf) neuer als b: Abstand 1..63
inline bool splitRepeatSeqNewer(uint8_t a, uint8_t b) {
  int d = ((int)a - (int)b + 127) % 127;
  return d >= 1 && d <= 63;
}

// Ein Duplikat (gleiche Nummer) frischt nur auf; ein Loslassen mit anderer Nummer ändert nichts. Ein Drücken mit
// neuerer Nummer ersetzt einen noch offenen Lauf (verlorenes Loslassen). Eine späte Kopie eines älteren Drückens
// (der Master sendet sie 30 und 100 ms später, ein neues Drücken kann dazwischen liegen) startet nichts. Nach
// SPLIT_REPEAT_STALE_MS Ruhe gilt jede Nummer als neu.
inline SplitRepeatRunResult splitRepeatRunStep(SplitRepeatRun &s, const SplitHidEvent &ev, unsigned long nowMs) {
  if (ev.op != SPLIT_OP_REPEAT_RUN) return SPLIT_REPEAT_RUN_NONE;
  if (ev.code != 0) {
    if ((uint8_t)ev.arg == s.seq) {
      if (s.active) s.lastMs = nowMs;
      return SPLIT_REPEAT_RUN_NONE;
    }
    bool fresh = s.seq == 0 || (!s.active && (unsigned long)(nowMs - s.lastMs) >= SPLIT_REPEAT_STALE_MS);
    if (!fresh && !splitRepeatSeqNewer((uint8_t)ev.arg, s.seq)) return SPLIT_REPEAT_RUN_NONE;
    s.seq = (uint8_t)ev.arg;
    s.active = true;
    s.lastMs = nowMs;
    return SPLIT_REPEAT_RUN_PRESS;
  }
  if (!s.active || (uint8_t)ev.arg != s.seq) return SPLIT_REPEAT_RUN_NONE;
  s.active = false;
  return SPLIT_REPEAT_RUN_RELEASE;
}

// Ohne Auffrischung endet der Lauf: das Loslassen des Masters ging verloren oder der Master ist weg
inline bool splitRepeatRunExpired(SplitRepeatRun &s, unsigned long nowMs) {
  if (!s.active || (unsigned long)(nowMs - s.lastMs) < SPLIT_REPEAT_RUN_TIMEOUT_MS) return false;
  s.active = false;
  return true;
}

// Links: ein REPEAT_RUN ausführen. Env: uint16_t lastAction(), uint16_t altAction(uint16_t), void press(uint16_t), void release(uint16_t).
template <class Env>
inline void splitRepeatLeftRunEvent(SplitRepeatRun &r, const SplitHidEvent &ev, unsigned long nowMs, Env &env) {
  bool wasActive = r.active;
  uint16_t oldAction = r.action;
  SplitRepeatRunResult res = splitRepeatRunStep(r, ev, nowMs);
  if (res == SPLIT_REPEAT_RUN_PRESS) {
    if (wasActive && oldAction) env.release(oldAction);
    r.action = env.lastAction();
    if (ev.code == SPLIT_REPEAT_RUN_CODE_ALT_PRESS) r.action = env.altAction(r.action);
    if (r.action) env.press(r.action);
  } else if (res == SPLIT_REPEAT_RUN_RELEASE) {
    if (r.action) env.release(r.action);
    r.action = 0;
  }
}

template <class Env>
inline void splitRepeatLeftRunTick(SplitRepeatRun &r, unsigned long nowMs, Env &env) {
  if (!splitRepeatRunExpired(r, nowMs)) return;
  if (r.action) env.release(r.action);
  r.action = 0;
}

// HID-Ausgabe, die der Master für jede Operation der linken Hälfte ausführt
struct SplitHidSink {
  virtual void leftKeyPress(uint8_t code) = 0;
  virtual void leftKeyRelease(uint8_t code) = 0;
  virtual void leftMediaPress(uint32_t bits) = 0;
  virtual void leftMediaRelease(uint32_t bits) = 0;
  virtual void leftMousePress(uint8_t buttons) = 0;
  virtual void leftMouseRelease(uint8_t buttons) = 0;
  virtual void leftMouseClick(uint8_t buttons) = 0;
  virtual void leftMouseScroll(int8_t steps) = 0;
  virtual void leftMousePan(int8_t steps) = 0;
  virtual void leftMouseMove(int8_t x, int8_t y) = 0;
  // arm = false: Loslassen durch RELEASE_ALL oder Link-Ausfall merkt nichts vor
  virtual void leftOneShotPress(uint8_t mask) = 0;
  virtual void leftOneShotRelease(uint8_t mask, bool arm) = 0;
  virtual void leftCapsWordToggle() = 0;
  virtual void leftSentenceCaseToggle() = 0;
  // CLEAR_STATE: One-Shot-Modifier, Caps Word und Satzanfang groß beenden
  virtual void leftClearState() {}
  // Key lock (DactylKeyLock.h). Ohne Überschreibung wirkt ein sperrbarer Druck wie ein gewöhnlicher.
  virtual void leftKeyPressLockable(uint8_t code) { leftKeyPress(code); }
  virtual void leftMousePressLockable(uint8_t buttons) { leftMousePress(buttons); }
  virtual void leftKeyLockArm() {}
  // RELEASE_ALL, Link-Ausfall und Überlauf des Empfangsrings lösen alle gesperrten Eingaben
  virtual void leftKeyLockRelease() {}
  virtual ~SplitHidSink() {}
};

// Löst alles, was die linke Hälfte gedrückt hält, und nur das
inline void splitReleaseHeld(SplitLeftHeld &h, SplitHidSink &sink) {
  sink.leftKeyLockRelease();
  SplitHeldSet held = h.set;
  splitSetClear(h.set);
  for (int code = 1; code < 256; code++) {
    if (splitSetHasKey(held, (uint8_t)code)) sink.leftKeyRelease((uint8_t)code);
  }
  for (int bit = 0; bit < 20; bit++) {
    if (held.media & (1u << bit)) sink.leftMediaRelease(1u << bit);
  }
  if (held.mouse) sink.leftMouseRelease(held.mouse);
  if (held.oneShot) sink.leftOneShotRelease(held.oneShot, false);
}

// Firmwarestand der linken Hälfte (SPLIT_OP_FW_VERSION). Die linke Hälfte sendet ihn mit dem ersten
// Lebenszeichen nach dem Start von ESP-NOW und danach mit jedem SPLIT_FW_VERSION_EVERY-ten
// (queueHeartbeat in DactylLeftLogic.h). Bleibt er SPLIT_FW_DETECT_MS nach dem Link-Aufbau aus, sendet die
// linke Hälfte keine Version: ihre Firmware ist älter als SPLIT_OP_FW_VERSION.
#define SPLIT_FW_VERSION_EVERY 5
// Länger als zwei Abstände im Standby (2 x 5 s): eine verlorene Meldung ergibt kein falsches "alt"
#define SPLIT_FW_DETECT_MS 28000UL

// Für jedes gültige Paket der linken Hälfte, vor der Auswertung: Link-Zustand und Firmwarestand.
// Ein neuer Link setzt den Stand zurück: Flashen der linken Hälfte dauert länger als SPLIT_LINK_TIMEOUT_MS.
// Ein neuer Link löscht auch einen gemeldeten wartenden Einzel-Tipp (Meldung aus der Zeit vor dem Ausfall).
inline void splitNoteLeftRx(SplitLeftHeld &h, const SplitHidEvent &ev, unsigned long nowMs) {
  if (!h.linkUp) {
    h.fw = 0;
    h.fwSinceMs = nowMs;
    h.linkChangedMs = nowMs;
    h.everUp = true;
    h.tapPending = false;
    h.holdPending = false;
  }
  if (ev.op == SPLIT_OP_REPEAT && (ev.code == 2 || ev.code == 3)) h.repeatLastLeft = ev.code == 2;
  if (ev.op == SPLIT_OP_FW_VERSION) h.fw = ev.code;
  if (ev.op == SPLIT_OP_TAP_PENDING) {
    h.tapPending = ev.code != 0;
    h.tapPendingMs = nowMs;
  }
  if (ev.op == SPLIT_OP_HOLD_PENDING) {
    h.holdPending = ev.code != 0;
    h.holdPendingMs = nowMs;
  }
  h.lastRxMs = nowMs;
  h.linkUp = true;
}

// Stand für DEVICE_INFO.left_fw und SPLIT_FW: > 0 = DACTYL_FW_VERSION links, 0 = unbekannt (kein Link oder
// Fenster läuft), -1 = Link ohne Version (linke Firmware älter als SPLIT_OP_FW_VERSION).
// GET_INFO über BLE ruft das im BLE-Task auf: nowMs kann vor einem fwSinceMs liegen, das loop() gerade schrieb.
inline int32_t splitLeftFwStatus(const SplitLeftHeld &h, unsigned long nowMs) {
  if (!h.linkUp) return 0;
  if (h.fw) return h.fw;
  long elapsed = (long)(nowMs - h.fwSinceMs);
  return elapsed >= (long)SPLIT_FW_DETECT_MS ? -1 : 0;
}

// Führt ein bereits geprüftes Ereignis aus. Liefert true, wenn eine HID-Ausgabe erfolgte.
// Der Zustand wird vor dem Aufruf der Senke aktualisiert, damit die Senke den neuen Besitz sieht.
// Mausaktivität der linken Hälfte (Bewegung, Rad, Pan, Klick, Präzision): der Master setzt hier autoMouseNote (DactylLogic.h)
inline void (*splitMouseActivityHook)(unsigned long) = nullptr;
inline void splitNoteMouseActivity(unsigned long nowMs) { if (splitMouseActivityHook) splitMouseActivityHook(nowMs); }

inline bool splitApplyHidEvent(SplitLeftHeld &h, const SplitHidEvent &ev, unsigned long nowMs, SplitHidSink &sink) {
  h.lastRxMs = nowMs;
  h.linkUp = true;
  SplitHeldSet &s = h.set;
  uint8_t code8 = (uint8_t)ev.code;
  switch (ev.op) {
    case SPLIT_OP_HEARTBEAT:
      return false;
    case SPLIT_OP_KEY_PRESS:
      if (splitSetHasKey(s, code8)) return false;
      splitSetKey(s, code8, true);
      if (ev.arg == 1) sink.leftKeyPressLockable(code8);
      else sink.leftKeyPress(code8);
      return true;
    case SPLIT_OP_KEY_RELEASE:
      if (!splitSetHasKey(s, code8)) return false;
      splitSetKey(s, code8, false);
      sink.leftKeyRelease(code8);
      return true;
    case SPLIT_OP_KEY_WRITE:
      // Ein bereits gehaltener Code wird nicht getippt, sonst löste das Release die gehaltene Taste
      if (splitSetHasKey(s, code8)) return false;
      sink.leftKeyPress(code8);
      sink.leftKeyRelease(code8);
      return true;
    case SPLIT_OP_RELEASE_ALL:
      if (!splitSetAny(s)) {
        sink.leftKeyLockRelease();   // gesperrte Eingaben löst auch ein RELEASE_ALL ohne gehaltene Eingabe
        return false;
      }
      splitReleaseHeld(h, sink);
      return true;
    case SPLIT_OP_MEDIA_PRESS: {
      uint32_t add = splitMediaEventBits(ev) & ~s.media;
      if (!add) return false;
      s.media |= add;
      sink.leftMediaPress(add);
      return true;
    }
    case SPLIT_OP_MEDIA_RELEASE: {
      uint32_t rel = splitMediaEventBits(ev) & s.media;
      if (!rel) return false;
      s.media &= ~rel;
      sink.leftMediaRelease(rel);
      return true;
    }
    case SPLIT_OP_MEDIA_WRITE:
      if (splitMediaEventBits(ev) & s.media) return false;
      sink.leftMediaPress(splitMediaEventBits(ev));
      sink.leftMediaRelease(splitMediaEventBits(ev));
      return true;
    case SPLIT_OP_MOUSE_PRESS: {
      uint8_t add = (uint8_t)(code8 & ~s.mouse);
      if (!add) return false;
      s.mouse |= add;
      splitNoteMouseActivity(nowMs);
      if (ev.arg == 1) sink.leftMousePressLockable(add);
      else sink.leftMousePress(add);
      return true;
    }
    case SPLIT_OP_MOUSE_RELEASE: {
      uint8_t rel = (uint8_t)(code8 & s.mouse);
      if (!rel) return false;
      s.mouse &= (uint8_t)~rel;
      sink.leftMouseRelease(rel);
      return true;
    }
    case SPLIT_OP_MOUSE_CLICK:
      if (code8 & s.mouse) return false;
      splitNoteMouseActivity(nowMs);
      sink.leftMouseClick(code8);
      return true;
    case SPLIT_OP_MOUSE_SCROLL:
      splitNoteMouseActivity(nowMs);
      if (ev.code == 1) sink.leftMousePan(ev.arg);
      else sink.leftMouseScroll(ev.arg);
      return true;
    case SPLIT_OP_MOUSE_MOVE:
      splitNoteMouseActivity(nowMs);
      sink.leftMouseMove(ev.arg, (int8_t)code8);
      return true;
    case SPLIT_OP_ONE_SHOT_PRESS: {
      uint8_t add = (uint8_t)(code8 & ~s.oneShot);
      if (!add) return false;
      s.oneShot |= add;
      sink.leftOneShotPress(add);
      return true;
    }
    case SPLIT_OP_ONE_SHOT_RELEASE: {
      uint8_t rel = (uint8_t)(code8 & s.oneShot);
      if (!rel) return false;
      s.oneShot &= (uint8_t)~rel;
      sink.leftOneShotRelease(rel, true);
      return true;
    }
    case SPLIT_OP_CAPS_WORD_TOGGLE:
      sink.leftCapsWordToggle();
      return true;
    case SPLIT_OP_SENTENCE_CASE_TOGGLE:
      sink.leftSentenceCaseToggle();
      return true;
    case SPLIT_OP_KEY_LOCK:
      sink.leftKeyLockArm();
      return true;
    case SPLIT_OP_CLEAR_STATE:
      sink.leftClearState();
      return true;
    default:
      return false;
  }
}

// Regelmäßig aus loop() aufrufen. Liefert true, wenn der Link gerade ausgefallen ist.
inline bool splitCheckLinkTimeout(SplitLeftHeld &h, unsigned long nowMs, SplitHidSink &sink,
                                 unsigned long timeoutMs = SPLIT_LINK_TIMEOUT_MS) {
  if (!h.linkUp || (nowMs - h.lastRxMs) < timeoutMs) return false;
  h.linkUp = false;
  h.linkChangedMs = h.lastRxMs; // der Link ist seit dem letzten Paket weg, nicht erst seit der Erkennung
  splitCountAdd(h.linkLosses, 1);
  h.tapPending = false;
  h.holdPending = false;
  splitReleaseHeld(h, sink); // eine offene Repeat-Taste links löst der Aufrufer (splitRepeatLeftCancel)
  return true;
}

// -----------------------------------------------------------------------------
// Doppel-Tipp über beide Hälften (SPLIT_OP_TAP_PENDING, SPLIT_OP_TAP_FLUSH)
// -----------------------------------------------------------------------------
// Eine Taste mit Doppel-Tipp-Aktion hält ihren Einzel-Tipp bis zum Ende des Tapping-Terms zurück
// (DactylLogic.h). Eine Taste derselben Hälfte sendet ihn vorher; eine Taste der anderen Hälfte auch:
// - Master: vor einem linken Druck ruft splitProcessRx onBeforeLeftPress (flushAllDoubleTaps).
// - Links: die linke Hälfte meldet TAP_PENDING 1, solange ein Einzel-Tipp wartet, und 0 danach. Der Master
//   hält eigene Matrix-Änderungen in dieser Zeit zurück (SplitLocalDefer), sendet einmal TAP_FLUSH und
//   führt sie aus, sobald links 0 meldet (nach dem Tipp in derselben Warteschlange) oder nach
//   SPLIT_TAP_FLUSH_TIMEOUT_MS. Eine Meldung gilt höchstens SPLIT_TAP_PENDING_MAX_MS (länger als der
//   größte Tapping-Term von 500 ms), damit eine verlorene 0 den Master nicht dauerhaft bremst.
// Eine linke Firmware ohne TAP_PENDING meldet nie 1: der Master hält nichts zurück (Verhalten wie zuvor).
#define SPLIT_TAP_PENDING_MAX_MS 600UL
#define SPLIT_TAP_FLUSH_TIMEOUT_MS 50UL
#define SPLIT_DEFER_SIZE 16

inline bool splitLeftTapPending(const SplitLeftHeld &h, unsigned long nowMs) {
  return h.linkUp && h.tapPending && (unsigned long)(nowMs - h.tapPendingMs) < SPLIT_TAP_PENDING_MAX_MS;
}

// -----------------------------------------------------------------------------
// Mod-Tap über beide Hälften (SPLIT_OP_HOLD_PENDING, SPLIT_OP_HOLD_RESOLVE)
// -----------------------------------------------------------------------------
// Eine Taste mit Halte-Aktion bleibt unentschieden (DactylLogic.h, tapHold[].pending), bis der Tapping-Term
// abläuft oder eine andere Taste drückt: dann gilt sie als Halten (resolvePendingTapHoldsAsHold). Dieselbe Regel gilt
// über beide Hälften. Beide Hälften sind gleichberechtigt; jede löst ihre Tasten mit ihrer eigenen Ebene auf:
// - Jede Hälfte meldet HOLD_PENDING 1, solange bei ihr eine Taste unentschieden ist, und 0 danach.
// - Die andere Hälfte hält ihre eigene Matrix-Änderung zurück (SplitLocalDefer), solange die Meldung 1 lautet, und
//   sendet einmal HOLD_RESOLVE. Der Absender entscheidet seine offenen Tasten als Halten, sendet die neue Ebene
//   (LAYER_STATE) und danach HOLD_PENDING 0. Dann führt die andere Hälfte die zurückgehaltene Änderung mit der neuen
//   Ebene aus, spätestens nach SPLIT_TAP_FLUSH_TIMEOUT_MS (50 ms).
// - Der Master entscheidet zusätzlich vor jedem linken Druck seine offenen Tasten als Halten (Druck der anderen Hälfte).
// Eine Firmware ohne diese Ops meldet nie 1 und beantwortet HOLD_RESOLVE nicht: die andere Hälfte hält nichts
// zurück (Verhalten wie zuvor). Eine Meldung gilt höchstens SPLIT_HOLD_PENDING_MAX_MS (länger als der größte
// Tapping-Term von 500 ms), damit eine verlorene 0 die Gegenseite nicht dauerhaft bremst.
#define SPLIT_HOLD_PENDING_MAX_MS 600UL

// Gilt eine Meldung noch? flag/sinceMs: Zustand und Empfangszeit (Master: SplitLeftHeld, links: Variablen aus dem
// Empfangs-Callback)
inline bool splitHoldPendingValid(bool flag, unsigned long sinceMs, unsigned long nowMs) {
  return flag && (unsigned long)(nowMs - sinceMs) < SPLIT_HOLD_PENDING_MAX_MS;
}

inline bool splitLeftHoldPending(const SplitLeftHeld &h, unsigned long nowMs) {
  return h.linkUp && splitHoldPendingValid(h.holdPending, h.holdPendingMs, nowMs);
}

// Linke Druck-Operationen: vor ihnen sendet der Master seine wartenden Einzel-Tipps (Zeichenreihenfolge)
inline bool splitIsPressOp(uint8_t op) {
  switch (op) {
    case SPLIT_OP_KEY_PRESS:
    case SPLIT_OP_KEY_WRITE:
    case SPLIT_OP_MEDIA_PRESS:
    case SPLIT_OP_MEDIA_WRITE:
    case SPLIT_OP_MOUSE_PRESS:
    case SPLIT_OP_MOUSE_CLICK:
    case SPLIT_OP_MOUSE_SCROLL:
    case SPLIT_OP_ONE_SHOT_PRESS:
    case SPLIT_OP_CAPS_WORD_TOGGLE:
    case SPLIT_OP_SENTENCE_CASE_TOGGLE:
    case SPLIT_OP_CLEAR_STATE:   // wartende Einzel-Tipps des Masters laufen vor dem Löschen, nicht danach
      return true;
    default:
      return false;
  }
}

// Zurückgehaltene Matrix-Änderungen des Masters in ihrer Reihenfolge
struct SplitDeferredKey {
  uint8_t r;
  uint8_t c;
  bool pressed;
  unsigned long atMs;  // Scan-Zeit der Änderung (Tapping-Term und Combo-Fenster beim Ausführen)
};

struct SplitLocalDefer {
  SplitDeferredKey items[SPLIT_DEFER_SIZE];
  uint8_t head;
  uint8_t count;
  unsigned long sinceMs;  // erste zurückgehaltene Änderung
  bool flushSent;         // TAP_FLUSH für diese Runde schon angefordert
  bool resolveSent;       // HOLD_RESOLVE für diese Runde schon angefordert
};

// true, wenn links etwas die eigene Matrix-Änderung zurückhält: ein wartender Einzel-Tipp (TAP_PENDING) oder eine
// unentschiedene Mod-Tap-Taste (HOLD_PENDING). Der Parameter leftTapPending der Defer-Funktionen trägt dieses
// Ergebnis: beide Gründe teilen sich Puffer, Zeitgrenze und Ablauf.
inline bool splitLeftHolds(const SplitLeftHeld &h, unsigned long nowMs) {
  return splitLeftTapPending(h, nowMs) || splitLeftHoldPending(h, nowMs);
}

inline void splitDeferReset(SplitLocalDefer &d) {
  memset(&d, 0, sizeof(d));
}

// true, wenn eine neue Matrix-Änderung zurückzuhalten ist: links wartet ein Einzel-Tipp, oder ältere
// Änderungen warten noch (sonst überholte die neue sie)
inline bool splitDeferShouldHold(const SplitLocalDefer &d, bool leftTapPending) {
  return d.count > 0 || leftTapPending;
}

// false bei vollem Puffer: der Aufrufer führt dann alle zurückgehaltenen Änderungen und diese sofort aus
inline bool splitDeferPush(SplitLocalDefer &d, uint8_t r, uint8_t c, bool pressed, unsigned long nowMs) {
  if (d.count >= SPLIT_DEFER_SIZE) return false;
  if (d.count == 0) {
    d.sinceMs = nowMs;
    d.flushSent = false;
    d.resolveSent = false;
  }
  d.items[(d.head + d.count) % SPLIT_DEFER_SIZE] = {r, c, pressed, nowMs};
  d.count++;
  return true;
}

// true genau einmal je Runde: jetzt TAP_FLUSH an die linke Hälfte senden (kein Retry, die Zeitgrenze greift)
inline bool splitDeferTakeFlushRequest(SplitLocalDefer &d) {
  if (d.count == 0 || d.flushSent) return false;
  d.flushSent = true;
  return true;
}

// true, wenn die zurückgehaltenen Änderungen jetzt auszuführen sind
inline bool splitDeferReplayDue(const SplitLocalDefer &d, bool leftTapPending, unsigned long nowMs) {
  return d.count > 0 && (!leftTapPending || (unsigned long)(nowMs - d.sinceMs) >= SPLIT_TAP_FLUSH_TIMEOUT_MS);
}

// true, wenn eine zurückgehaltene Änderung ein Drücken ist. Nur ein Drücken entscheidet eine offene Mod-Tap-Taste der
// anderen Hälfte als Halten (wie applyMatrixKeyChange bei der gleichen Hälfte); ein Loslassen (z. B. beim Überlappen
// zweier Tasten: a drücken, Mod-Tap drücken, a loslassen) lässt sie offen.
inline bool splitDeferHasPress(const SplitLocalDefer &d) {
  for (uint8_t i = 0; i < d.count; i++) {
    if (d.items[(d.head + i) % SPLIT_DEFER_SIZE].pressed) return true;
  }
  return false;
}

// true, wenn in den zurückgehaltenen Änderungen mindestens eine Taste sowohl gedrückt als auch wieder losgelassen wurde
inline bool splitDeferHasPressReleasePair(const SplitLocalDefer &d) {
  for (uint8_t i = 0; i < d.count; i++) {
    const SplitDeferredKey &k1 = d.items[(d.head + i) % SPLIT_DEFER_SIZE];
    if (k1.pressed) {
      for (uint8_t j = i + 1; j < d.count; j++) {
        const SplitDeferredKey &k2 = d.items[(d.head + j) % SPLIT_DEFER_SIZE];
        if (!k2.pressed && k2.r == k1.r && k2.c == k1.c) return true;
      }
    }
  }
  return false;
}

// Wie splitDeferTakeFlushRequest, aber für HOLD_RESOLVE:
// In HOLD_MODE_TAP_PREFERRED fordert keine andere Taste HOLD_RESOLVE an.
// In HOLD_MODE_PERMISSIVE fordert HOLD_RESOLVE erst ein vollständiges Press+Release-Paar an.
// In HOLD_MODE_OTHER_KEY_PRESS fordert jedes Drücken HOLD_RESOLVE an.
inline bool splitDeferTakeResolveRequest(SplitLocalDefer &d, uint8_t mode = HOLD_MODE_OTHER_KEY_PRESS) {
  if (d.count == 0 || d.resolveSent) return false;
  if (mode == HOLD_MODE_TAP_PREFERRED) return false;
  if (mode == HOLD_MODE_PERMISSIVE) {
    if (!splitDeferHasPressReleasePair(d)) return false;
  } else {
    if (!splitDeferHasPress(d)) return false;
  }
  d.resolveSent = true;
  return true;
}

inline bool splitDeferPop(SplitLocalDefer &d, SplitDeferredKey &out) {
  if (d.count == 0) return false;
  out = d.items[d.head];
  d.head = (uint8_t)((d.head + 1) % SPLIT_DEFER_SIZE);
  d.count--;
  return true;
}

// Alle zurückgehaltenen Änderungen in ihrer Reihenfolge ausführen. apply(r, c, pressed, atMs) setzt keyState und
// ruft onMatrixKeyChange mit der Scan-Zeit (dactyl_right.ino).
template <class ApplyFn>
void splitDeferReplay(SplitLocalDefer &d, ApplyFn apply) {
  SplitDeferredKey k;
  while (splitDeferPop(d, k)) apply(k.r, k.c, k.pressed, k.atMs);
}

// Ein Druck der anderen Hälfte entscheidet die offenen Mod-Tap-Tasten als Halten (resolve). Ein Loslassen, das diese
// Hälfte schon vor dem Druck hielt (a gedrückt, Mod-Tap gedrückt, Mod-Tap losgelassen), gehört vor die Entscheidung: die
// Taste war dann schon ein Tipp. Deshalb zuerst die zurückgehaltenen Änderungen bis zum ersten Drücken ausführen (nur
// Loslassen davor), danach entscheiden. Weiter hinten stehende Änderungen bleiben für den Aufrufer.
template <class ApplyFn, class ResolveFn>
void splitDeferReplayReleasesThenResolve(SplitLocalDefer &d, ApplyFn apply, ResolveFn resolve) {
  while (d.count > 0 && !d.items[d.head].pressed) {
    SplitDeferredKey k;
    splitDeferPop(d, k);
    apply(k.r, k.c, k.pressed, k.atMs);
  }
  resolve();
}

// Neue Matrix-Änderung des Masters: zurückhalten oder sofort ausführen. Ein voller Puffer führt erst die
// älteren Änderungen aus, dann diese.
template <class ApplyFn>
void splitDeferApplyOrHold(SplitLocalDefer &d, uint8_t r, uint8_t c, bool pressed, bool leftTapPending,
                           unsigned long nowMs, ApplyFn apply) {
  if (splitDeferShouldHold(d, leftTapPending)) {
    if (splitDeferPush(d, r, c, pressed, nowMs)) return;
    splitDeferReplay(d, apply);
  }
  apply(r, c, pressed, nowMs);
}

// Meldung "eine Mod-Tap-Taste ist unentschieden" (SPLIT_OP_HOLD_PENDING) an die andere Hälfte, nur bei einer
// Änderung. Beide Hälften nutzen dieselbe Logik: der Master sendet mit esp_now_send, links mit der Sendewarteschlange.
// send(ev) liefert true, wenn das Paket gesendet oder eingereiht ist; erst dann gilt der Stand als gemeldet, ein
// Fehlschlag meldet im nächsten Durchlauf erneut. Ohne Link gilt nichts als gemeldet: die andere Hälfte löscht die
// Meldung bei einem neuen Link, ein noch offener Zustand wird danach neu gemeldet.
struct SplitHoldReporter {
  bool reported;
};

template <class SendFn>
bool splitHoldReportIfChanged(SplitHoldReporter &rep, bool linkUp, bool pending, SendFn send) {
  if (!linkUp) {
    rep.reported = false;
    return false;
  }
  if (pending == rep.reported) return false;
  if (!send(makeSplitHidEvent(SPLIT_OP_HOLD_PENDING, pending ? 1 : 0))) return false;
  rep.reported = pending;
  return true;
}

// true, wenn der zuletzt erfolgreich gesendete Layer-Zustand dem aktuellen entspricht. splitLayerSendIfDue liefert
// auch false, wenn nichts zu senden war; nur dieser Vergleich unterscheidet "schon gesendet" von "Senden gescheitert"
// (ein Fehlschlag stellt den Stand vor dem Versuch wieder her).
inline bool splitLayerInSync(const SplitLayerSync &s, uint8_t momentary, uint8_t toggles) {
  return s.everSent && s.sentMomentary == momentary && s.sentToggles == (uint8_t)(toggles & 0xFE);
}

// Layer-Zustand und HOLD_PENDING-Meldung gemeinsam senden (Master). Die 0 ("entschieden") geht nur raus, wenn der
// Layer-Zustand dieser Entscheidung gesendet ist: kommt die 0 an, führt die linke Hälfte ihre Taste aus und braucht die
// neue Ebene. Ohne diese Bedingung gäbe es zwei unabhängige esp_now_send ohne Reihenfolge: ginge das Layer-Paket
// verloren und die 0 käme an, liefe die Taste auf der alten Ebene. Ein gesendeter Zustand geht nach SPLIT_LAYER_REPEAT_MS
// noch einmal raus (Duplikat, harmlos). Die Meldung 1 (offen) braucht keine Ebene und geht immer sofort raus.
template <class LayerSendFn, class HoldSendFn>
inline void splitSendLayerThenHold(SplitLayerSync &layer, SplitHoldReporter &rep, bool linkUp, bool pending,
                                   uint8_t momentary, uint8_t toggles, LayerSendFn sendLayer, HoldSendFn sendHold) {
  sendLayer();
  if (!pending && !splitLayerInSync(layer, momentary, toggles)) return;
  splitHoldReportIfChanged(rep, linkUp, pending, sendHold);
}

// Eine zurückgehaltene Änderung anfordern lassen, ohne dass TAP_FLUSH oder HOLD_RESOLVE gesendet wurden: der
// Aufrufer ruft das auf, wenn das Senden scheiterte (Warteschlange voll), damit die nächste Runde es erneut versucht.
inline void splitDeferRequestResolveAgain(SplitLocalDefer &d) {
  d.resolveSent = false;
}

// Vor einem linken Druck (onBeforeLeftPress). Meldet links noch einen wartenden Tipp, ist dieser Druck der
// nachgeholte linke Tipp: er kam vor den zurückgehaltenen Master-Tasten, sie bleiben zurück. Links reiht
// TAP_PENDING 0 direkt hinter jeden nachgeholten Tipp ein (DOUBLE_TAP_FLUSHED); jeder spätere linke Druck sieht
// deshalb leftTapPending false und lässt die zurückgehaltenen Master-Tasten zuerst laufen. Danach flush() für die
// wartenden Einzel-Tipps des Masters.
template <class ApplyFn, class FlushFn>
void splitBeforeLeftPress(SplitLocalDefer &d, bool leftTapPending, ApplyFn apply, FlushFn flush) {
  if (!leftTapPending) splitDeferReplay(d, apply);
  flush();
}

// Link-Meldung an die App (SPLIT_LINK-Zeile): ein Wechsel des Links sofort, geänderte Zähler höchstens alle
// SPLIT_LINK_REPORT_MS (eine Flut verworfener Pakete erzeugt keine Flut von Serial-Zeilen, jede kostet loop()
// etwa 4 ms bei 115200 Baud).
#define SPLIT_LINK_REPORT_MS 1000UL

struct SplitLinkReporter {
  bool reported;          // schon einmal gemeldet
  bool up;
  uint32_t losses, rxDropped, keyDropped;
  bool rssiValid;
  int rssi;
  int rssiMin;
  unsigned long lastMs;
};

// JSON für SPLIT_LINK und DEVICE_INFO.left_link; "ms" = Zeit seit dem letzten Wechsel (0 ohne Link-Historie).
// GET_INFO über BLE ruft das im BLE-Task auf: ein linkChangedMs, das loop() gerade schrieb, liegt nach nowMs
// (weniger als SPLIT_LINK_SKEW_MS) und ergibt 0 statt einer riesigen Zahl. Sonst gilt das Alter unsigned,
// auch über 24,8 Tage hinaus (millis() läuft nach 49,7 Tagen über).
#define SPLIT_LINK_SKEW_MS 256UL
inline int splitLeftLinkJson(char *buf, size_t size, const SplitLeftHeld &h, unsigned long nowMs) {
  unsigned long since = h.everUp ? (nowMs - h.linkChangedMs) : 0;
  if (since > 0xFFFFFFFFUL - SPLIT_LINK_SKEW_MS) since = 0;
  // rssi/rssi_min: dBm, null ohne geprüftes Paket; das Maximum ("-127") hält das Ganze unter 160 Bytes
  char rssi[32] = "null,\"rssi_min\":null";
  if (h.rssiValid) snprintf(rssi, sizeof(rssi), "%d,\"rssi_min\":%d", splitRssiAvg(h), (int)h.rssiMin);
  return snprintf(buf, size,
                  "{\"up\":%d,\"ms\":%lu,\"ever\":%d,\"losses\":%lu,\"rx_dropped\":%lu,\"key_dropped\":%lu,\"rssi\":%s}",
                  h.linkUp ? 1 : 0, (unsigned long)since, h.everUp ? 1 : 0, (unsigned long)h.linkLosses,
                  (unsigned long)h.rxDropped, (unsigned long)h.keyDropped, rssi);
}

inline bool splitLinkReportDue(SplitLinkReporter &r, const SplitLeftHeld &h, unsigned long nowMs) {
  bool changed = !r.reported || r.up != h.linkUp;
  bool counters = r.losses != h.linkLosses || r.rxDropped != h.rxDropped || r.keyDropped != h.keyDropped;
  // Signal: Beginn der Messung, neues Minimum oder Durchschnitt 3 dBm vom gemeldeten Wert (kein Bericht pro Paket)
  bool signal = h.rssiValid && (!r.rssiValid || h.rssiMin != r.rssiMin || (splitRssiAvg(h) - r.rssi >= 3 || r.rssi - splitRssiAvg(h) >= 3));
  if (!changed && !((counters || signal) && (nowMs - r.lastMs) >= SPLIT_LINK_REPORT_MS)) return false;
  r.reported = true;
  r.rssiValid = h.rssiValid;
  r.rssi = h.rssiValid ? splitRssiAvg(h) : 0;
  r.rssiMin = h.rssiValid ? h.rssiMin : 0;
  r.up = h.linkUp;
  r.losses = h.linkLosses;
  r.rxDropped = h.rxDropped;
  r.keyDropped = h.keyDropped;
  r.lastMs = nowMs;
  return true;
}

// -----------------------------------------------------------------------------
// Master: gemeinsamer HID-Report mit Besitz pro Hälfte
// -----------------------------------------------------------------------------
// Beide Hälften teilen sich einen HID-Report. Eine Eingabe wird dort erst gelöst, wenn keine Hälfte sie
// mehr hält; releaseAll() der rechten Seite lässt linke Eingaben gedrückt (ein Report, kein kurzes Loslassen).
//
// Hid ist die BLE-HID-Klasse (DactylBleComposite) oder ein Test-Double. Benötigt: press/release/write für
// uint8_t und const uint8_t[3], mousePress, mouseRelease, mouseClick, mouseScroll, mousePan, releaseAll,
// beginReportBatch und endReportBatch (Reports sammeln und einmal senden).
// Rechte Seite: DactylLogic.h ruft press/release/write/releaseAll/mouse* auf. Linke Seite: SplitHidSink.
template <class Hid>
class SplitArbitratedKeyboard : public Hid, public SplitHidSink {
public:
  using Hid::Hid;

  // Gehaltene Eingaben der linken Hälfte inkl. Link-Zustand (für splitApplyHidEvent)
  SplitLeftHeld splitLeft = {};

  // One-Shot-Modifier und Caps Word beider Hälften (DactylOneShot.h)
  OneShotState oneShot = {};

  // Dynamisches Makro: nimmt die Tastencodes beider Hälften auf, solange recording gilt (DactylDynamicMacro.h)
  DynamicMacro dynMacro = {};

  // Key lock: vorgemerkte und gesperrte Eingaben beider Hälften (DactylKeyLock.h)
  KeyLockState keyLock = {};

  // --- Rechte Hälfte (DactylLogic.h) ---
  size_t press(uint8_t k) {
    dynMacro.noteDown(k);
    const KeyOverride *o = overrideFor(k);
    // Ein erneuter Druck ohne Loslassen: die alte Ersatztaste lösen, oder die schon gedrückte Taste selbst,
    // wenn jetzt eine Überschreibung greift. Sonst bliebe eine von beiden im Report hängen.
    if (ovrRight[k].repl) overrideRelease(ovrRight, k);
    else if (o && splitSetHasKey(right, k) && !splitSetHasKey(splitLeft.set, k)) releaseKeepingShift(k, splitLeft.set);
    // One-Shot und Caps Word gelten für die gesendete Taste (bei einer Überschreibung die Ersatztaste)
    uint8_t mods = oneShotModsForKey(oneShot, heldOneShot(), o ? o->replacement : k, altInReport(), shiftInReport(), ctrlGuiInReport());
    if (o) {
      overridePress(ovrRight, k, o, mods);
      splitSetKey(right, k, true);
      return 1;
    }
    splitSetKey(right, k, true);
    return pressWithMods(k, mods);
  }
  size_t release(uint8_t k) {
    splitSetKey(right, k, false);
    // Eine gesperrte Taste bleibt im Report; ihr zweiter Druck hat sie schon gelöst
    if (klOnRelease(keyLock, k)) return 1;
    // Das Loslassen zählt erst, wenn auch die linke Hälfte den Code nicht mehr hält
    if (!splitSetHasKey(splitLeft.set, k)) dynMacro.noteUp(k);
    if (overrideRelease(ovrRight, k)) return 1;
    if (splitSetHasKey(splitLeft.set, k) || overrideReplacementActive(k)) return 1;
    return releaseKeepingShift(k, splitLeft.set);
  }
  size_t write(uint8_t k) {
    size_t p = press(k);
    release(k);
    return p;
  }
  size_t press(const uint8_t k[3]) {
    sentenceCaseCancel(oneShot);
    right.media |= splitMediaBits(k);
    return Hid::press(k);
  }
  size_t release(const uint8_t k[3]) {
    uint32_t bits = splitMediaBits(k);
    right.media &= ~bits;
    uint32_t rel = bits & ~splitLeft.set.media;
    if (!rel) return 1;
    uint8_t r[3];
    splitMediaReport(rel, r);
    return Hid::release(r);
  }
  size_t write(const uint8_t k[3]) {
    size_t p = press(k);
    release(k);
    return p;
  }
  void mousePress(uint8_t b) {
    sentenceCaseCancel(oneShot);
    uint8_t mods = oneShotModsForInput(oneShot, heldOneShot(), altInReport());
    right.mouse |= b;
    uint8_t added = beginMods(mods);
    Hid::mousePress(b);
    endMods(added);
  }
  void mouseRelease(uint8_t b) {
    right.mouse &= (uint8_t)~b;
    uint8_t rel = (uint8_t)(b & ~splitLeft.set.mouse & ~lockedMouseOnRelease(b));
    if (rel) Hid::mouseRelease(rel);
  }
  void mouseClick(uint8_t b) {
    // Ein Klick löste einen von der anderen Hälfte gehaltenen Button
    if (b & splitLeft.set.mouse) return;
    // Mit vorgemerktem KEY_LOCK sperrt auch ein schneller Klick den Button
    if (keyLock.armed) {
      mousePressLockable(b);
      mouseRelease(b);
      return;
    }
    sentenceCaseCancel(oneShot);
    uint8_t mods = oneShotModsForInput(oneShot, heldOneShot(), altInReport());
    uint8_t added = beginMods(mods);
    Hid::mouseClick(b);
    endMods(added);
  }
  void oneShotPress(uint8_t mask) {
    uint8_t add = (uint8_t)(mask & ~right.oneShot);
    right.oneShot |= add;
    if (add) oneShotKeyDown(oneShot, add);
  }
  void oneShotRelease(uint8_t mask) {
    uint8_t rel = (uint8_t)(mask & right.oneShot);
    right.oneShot &= (uint8_t)~rel;
    if (rel) oneShotKeyUp(oneShot, rel, true);
  }
  void capsWordToggle() { ::capsWordToggle(oneShot); }
  void sentenceCaseToggle() { ::sentenceCaseToggle(oneShot); }
  // Clear-state key: auch den Dauermodus (Satzanfang groß) beenden, anders als beim Host-Verlust
  void clearState() {
    right.oneShot = 0;   // eine noch gehaltene One-Shot-Taste löst später nichts mehr aus
    oneShotReset(oneShot);
  }

  // --- Key lock (DactylKeyLock.h) ---
  void keyLockArm() { klArm(keyLock); }
  // Druck einer Taste, die KEY_LOCK sperren darf. Der zweite Druck einer gesperrten Taste löst sie.
  size_t pressLockable(uint8_t k) {
    if (klOnPress(keyLock, k) != KL_PRESS_UNLOCK) return press(k);
    splitSetKey(right, k, true);
    if (!overrideRelease(ovrRight, k)) unlockKey(k, splitLeft.set);
    return 1;
  }
  void mousePressLockable(uint8_t b) {
    uint8_t unlocked = lockMouseBits(b);
    uint8_t normal = (uint8_t)(b & ~unlocked);
    if (unlocked) {
      right.mouse |= unlocked;
      uint8_t rel = (uint8_t)(unlocked & ~splitLeft.set.mouse);
      if (rel) Hid::mouseRelease(rel);
    }
    if (normal) mousePress(normal);
  }
  // Alle gesperrten Eingaben lösen (Standby, RELEASE_ALL, Link-Ausfall) und die Vormerkung löschen.
  // Physisch noch gehaltene Eingaben (KL_HELD) bleiben im Report; ihr Loslassen sendet dann normal.
  void keyLockReleaseAll() {
    uint8_t mouse = 0;
    uint8_t locked[32] = {};
    bool anyKey = false;
    for (int id = 0; id < KEY_LOCK_IDS; id++) {
      if (keyLock.slot[id] != KL_ON) continue;
      if (id >= KEY_LOCK_MOUSE_BASE) {
        mouse |= (uint8_t)(1u << (id - KEY_LOCK_MOUSE_BASE));
      } else {
        locked[id >> 3] |= (uint8_t)(1u << (id & 7));
        anyKey = true;
      }
    }
    klReset(keyLock);
    if (!anyKey && !mouse) return;
    for (int code = 1; code < 256; code++) {
      if (!((locked[code >> 3] >> (code & 7)) & 1)) continue;
      uint8_t k = (uint8_t)code;
      if (overrideRelease(ovrRight, k) || overrideRelease(ovrLeft, k)) continue;
      if (splitSetHasKey(right, k) || splitSetHasKey(splitLeft.set, k)) continue;
      dynMacro.noteUp(k);
      releaseKeepingShift(k, right);
    }
    uint8_t rel = (uint8_t)(mouse & ~right.mouse & ~splitLeft.set.mouse);
    if (rel) Hid::mouseRelease(rel);
  }

  void releaseAll() {
    klReset(keyLock);
    // Eine gehaltene One-Shot-Taste gilt danach als gelöst, ohne etwas vorzumerken (Combo hat sie verbraucht)
    if (right.oneShot) oneShotKeyUp(oneShot, right.oneShot, false);
    splitSetClear(right);
    overrideClear(ovrRight);
    dynMacro.noteReleaseAll([this](uint8_t k) { return splitSetHasKey(splitLeft.set, k); });
    if (!splitSetAny(splitLeft.set)) {
      Hid::releaseAll();
      return;
    }
    Hid::beginReportBatch();
    Hid::releaseAll();
    pressSet(splitLeft.set);
    Hid::endReportBatch();
  }

  // Ohne Host (Mac getrennt) alle Zustände und den Report leeren. Physisch gehaltene Tasten müssen danach
  // neu gedrückt werden; das verhindert hängende Tasten nach dem Wiederverbinden.
  void splitResetForHostLoss() {
    splitSetClear(right);
    splitSetClear(splitLeft.set);
    overrideClear(ovrRight);
    overrideClear(ovrLeft);
    dynMacro.noteReleaseAll([](uint8_t) { return false; });
    dynMacro.stopRecording();  // ohne Mac erreicht keine Taste mehr den Report
    bool keepSentenceCase = oneShot.sentenceCase;
    oneShotReset(oneShot);
    oneShot.sentenceCase = keepSentenceCase;  // Dauermodus: nur die Vormerkung fällt weg
    klReset(keyLock);
    Hid::releaseAll();
  }

  // Tabelle der Tasten-Überschreibungen (Master, gilt für beide Hälften). Der Zähler liegt beim Aufrufer,
  // damit CLEAR_OVERRIDES und ADD_OVERRIDE ihn ohne Umweg ändern.
  // layerFn liefert die aktive Ebene (getActiveLayer); ohne sie gilt Ebene 0.
  void setKeyOverrides(const KeyOverride *table, const uint8_t *count, uint8_t (*layerFn)() = nullptr) {
    overrideTable = table;
    overrideCount = count;
    overrideLayerFn = layerFn;
  }

  const SplitHeldSet &rightHeld() const { return right; }

  // --- Linke Hälfte (SplitHidSink, Zustand ist vorher aktualisiert) ---
  void leftKeyPress(uint8_t code) override {
    dynMacro.noteDown(code);
    const KeyOverride *o = overrideFor(code);
    uint8_t mods = oneShotModsForKey(oneShot, heldOneShot(), o ? o->replacement : code, altInReport(), shiftInReport(), ctrlGuiInReport());
    if (o) {
      overridePress(ovrLeft, code, o, mods);
      return;
    }
    pressWithMods(code, mods);
  }
  void leftKeyPressLockable(uint8_t code) override {
    if (klOnPress(keyLock, code) != KL_PRESS_UNLOCK) {
      leftKeyPress(code);
      return;
    }
    if (!overrideRelease(ovrLeft, code)) unlockKey(code, right);
  }
  void leftMousePressLockable(uint8_t b) override {
    uint8_t unlocked = lockMouseBits(b);
    uint8_t normal = (uint8_t)(b & ~unlocked);
    uint8_t rel = (uint8_t)(unlocked & ~right.mouse);
    if (rel) Hid::mouseRelease(rel);
    if (normal) leftMousePress(normal);
  }
  void leftKeyLockArm() override { klArm(keyLock); }
  void leftKeyLockRelease() override { keyLockReleaseAll(); }
  void leftKeyRelease(uint8_t code) override {
    if (klOnRelease(keyLock, code)) return;
    if (!splitSetHasKey(right, code)) dynMacro.noteUp(code);
    if (overrideRelease(ovrLeft, code)) return;
    if (!splitSetHasKey(right, code) && !overrideReplacementActive(code)) releaseKeepingShift(code, right);
  }
  void leftMediaPress(uint32_t bits) override {
    sentenceCaseCancel(oneShot);
    uint8_t r[3];
    splitMediaReport(bits, r);
    Hid::press(r);
  }
  void leftMediaRelease(uint32_t bits) override {
    uint32_t rel = bits & ~right.media;
    if (!rel) return;
    uint8_t r[3];
    splitMediaReport(rel, r);
    Hid::release(r);
  }
  void leftMousePress(uint8_t b) override {
    sentenceCaseCancel(oneShot);
    uint8_t added = beginMods(oneShotModsForInput(oneShot, heldOneShot(), altInReport()));
    Hid::mousePress(b);
    endMods(added);
  }
  void leftMouseRelease(uint8_t b) override {
    uint8_t rel = (uint8_t)(b & ~right.mouse & ~lockedMouseOnRelease(b));
    if (rel) Hid::mouseRelease(rel);
  }
  void leftMouseClick(uint8_t b) override {
    if (b & right.mouse) return;
    sentenceCaseCancel(oneShot);
    uint8_t added = beginMods(oneShotModsForInput(oneShot, heldOneShot(), altInReport()));
    Hid::mouseClick(b);
    endMods(added);
  }
  void leftMouseScroll(int8_t steps) override { Hid::mouseScroll(steps); }
  void leftMousePan(int8_t steps) override { Hid::mousePan(steps); }
  void leftMouseMove(int8_t x, int8_t y) override { Hid::mouseMove(x, y); }
  void leftOneShotPress(uint8_t mask) override { oneShotKeyDown(oneShot, mask); }
  void leftOneShotRelease(uint8_t mask, bool arm) override { oneShotKeyUp(oneShot, mask, arm); }
  void leftCapsWordToggle() override { ::capsWordToggle(oneShot); }
  void leftSentenceCaseToggle() override { ::sentenceCaseToggle(oneShot); }
  void leftClearState() override { clearState(); }

private:
  SplitHeldSet right = {};

  // Der zweite Druck einer gesperrten Taste: im Report lösen, außer die andere Hälfte hält denselben Code
  void unlockKey(uint8_t k, const SplitHeldSet &other) {
    if (splitSetHasKey(other, k)) return;
    dynMacro.noteUp(k);
    releaseKeepingShift(k, other);
  }
  // Maus-Buttons der Maske b: gesperrte lösen (zweiter Druck), sonst ggf. sperren. Liefert die gelösten Bits.
  uint8_t lockMouseBits(uint8_t b) {
    uint8_t unlocked = 0;
    for (uint8_t bit = 0; bit < 3; bit++) {
      if ((b & (1u << bit)) && klOnPress(keyLock, (uint16_t)(KEY_LOCK_MOUSE_BASE + bit)) == KL_PRESS_UNLOCK) {
        unlocked |= (uint8_t)(1u << bit);
      }
    }
    return unlocked;
  }
  // Maus-Buttons der Maske b, die beim Loslassen gesperrt bleiben
  uint8_t lockedMouseOnRelease(uint8_t b) {
    uint8_t locked = 0;
    for (uint8_t bit = 0; bit < 3; bit++) {
      if ((b & (1u << bit)) && klOnRelease(keyLock, (uint16_t)(KEY_LOCK_MOUSE_BASE + bit))) {
        locked |= (uint8_t)(1u << bit);
      }
    }
    return locked;
  }

  // Aktive Überschreibung je gedrückter Taste und Hälfte: gesendete Ersatztaste und die Modifier, die für sie
  // aus dem Report genommen wurden (Bit i = Code 0x80 + i). repl 0 = keine Überschreibung aktiv.
  struct OverrideActive {
    uint8_t repl;
    uint8_t suppressed;
  };
  OverrideActive ovrRight[256] = {};
  OverrideActive ovrLeft[256] = {};
  const KeyOverride *overrideTable = nullptr;
  const uint8_t *overrideCount = nullptr;
  uint8_t (*overrideLayerFn)() = nullptr;

  static void overrideClear(OverrideActive *a) { memset(a, 0, 256 * sizeof(OverrideActive)); }

  // Modifier-Tasten (Bit i = Code 0x80 + i), die eine Hälfte explizit hält. Das implizite Shift gesetzter
  // Zeichen ('!') zählt nicht: sonst überschriebe sich eine Taste mit ihrem eigenen Shift.
  uint8_t heldModifierCodes() const {
    uint8_t m = 0;
    for (uint8_t i = 0; i < 8; i++) {
      uint8_t code = (uint8_t)(KEY_LEFT_CTRL + i);
      if (splitSetHasKey(right, code) || splitSetHasKey(splitLeft.set, code)) m |= (uint8_t)(1u << i);
    }
    return m;
  }

  // Passende Überschreibung für k bei den gehaltenen Modifiern oder nullptr. Ohne Nebenwirkung.
  const KeyOverride *overrideFor(uint8_t k) const {
    if (!overrideTable || !overrideCount || *overrideCount == 0) return nullptr;
    return keyOverrideFind(overrideTable, *overrideCount, keyOverrideClassesOfCodes(heldModifierCodes()), k,
                           overrideLayerFn ? overrideLayerFn() : 0);
  }

  // true, wenn eine aktive Überschreibung (beider Hälften) die Ersatztaste code gerade hält
  bool overrideReplacementActive(uint8_t code) const {
    for (int i = 1; i < 256; i++) {
      if (ovrRight[i].repl == code || ovrLeft[i].repl == code) return true;
    }
    return false;
  }

  // Modifier, die eine aktive Überschreibung gerade aus dem Report genommen hat
  uint8_t overrideSuppressedMask() const {
    uint8_t m = 0;
    for (int i = 1; i < 256; i++) {
      if (ovrRight[i].repl) m |= ovrRight[i].suppressed;
      if (ovrLeft[i].repl) m |= ovrLeft[i].suppressed;
    }
    return m;
  }

  // Drückt die Ersatztaste o->replacement statt k: die Modifier der geforderten Klassen werden gelöst, mods
  // (One-Shot, Caps Word) kommen für diesen Druck dazu. Alles geht in einem Report, ein zweiter nimmt mods zurück.
  void overridePress(OverrideActive *active, uint8_t k, const KeyOverride *o, uint8_t mods) {
    uint8_t held = heldModifierCodes();
    uint8_t suppress = (uint8_t)(held & keyOverrideCodesOfClasses(o->mods));
    uint8_t added = (uint8_t)(mods & ~(held & ~suppress));
    Hid::beginReportBatch();
    for (uint8_t i = 0; i < 8; i++) {
      if (suppress & (1u << i)) Hid::release((uint8_t)(KEY_LEFT_CTRL + i));
      if (added & (1u << i)) Hid::press((uint8_t)(KEY_LEFT_CTRL + i));
    }
    Hid::press(o->replacement);
    Hid::endReportBatch();
    if (added) {
      Hid::beginReportBatch();
      for (uint8_t i = 0; i < 8; i++) {
        if (added & (1u << i)) Hid::release((uint8_t)(KEY_LEFT_CTRL + i));
      }
      Hid::endReportBatch();
    }
    active[k].repl = o->replacement;
    active[k].suppressed = suppress;
  }

  // Lässt die Ersatztaste los (außer sie hält noch eine andere Eingabe) und stellt gelöste Modifier wieder her,
  // die noch gehalten werden und keine andere Überschreibung braucht. Das Loslassen eines gesetzten Zeichens
  // ('A') löscht im Report das Shift-Bit: ein gehaltenes Shift kommt deshalb ebenfalls zurück. Liefert true,
  // wenn für k eine Überschreibung aktiv war.
  bool overrideRelease(OverrideActive *active, uint8_t k) {
    if (!active[k].repl) return false;
    uint8_t repl = active[k].repl;
    uint8_t restore = active[k].suppressed;
    active[k] = {};
    bool stillHeld = splitSetHasKey(right, repl) || splitSetHasKey(splitLeft.set, repl) || overrideReplacementActive(repl);
    if (!stillHeld && impliesShift(repl)) restore |= (uint8_t)(1u << (KEY_LEFT_SHIFT - KEY_LEFT_CTRL));
    restore = (uint8_t)(restore & heldModifierCodes() & ~overrideSuppressedMask());
    // Das Loslassen von 'A' löscht das Shift-Bit auch dann, wenn eine Hälfte ein gesetztes Zeichen ('!') hält
    if (!stillHeld && impliesShift(repl) && (needsShift(right) || needsShift(splitLeft.set))) {
      restore |= (uint8_t)(1u << (KEY_LEFT_SHIFT - KEY_LEFT_CTRL));
    }
    Hid::beginReportBatch();
    if (!stillHeld) Hid::release(repl);
    for (uint8_t i = 0; i < 8; i++) {
      if (restore & (1u << i)) Hid::press((uint8_t)(KEY_LEFT_CTRL + i));
    }
    Hid::endReportBatch();
    return true;
  }

  uint8_t heldOneShot() const { return (uint8_t)(right.oneShot | splitLeft.set.oneShot); }

  // Modifier, die eine Hälfte im Report hält (Modifier-Tasten, implizites Shift gesetzter Zeichen)
  uint8_t reportMods() const {
    uint8_t m = 0;
    for (uint8_t i = 0; i < 8; i++) {
      uint8_t code = (uint8_t)(KEY_LEFT_CTRL + i);
      if (splitSetHasKey(right, code) || splitSetHasKey(splitLeft.set, code)) m |= (uint8_t)(1u << i);
    }
    if (needsShift(right) || needsShift(splitLeft.set)) m |= ONE_SHOT_SHIFT_BIT;
    return m;
  }
  bool ctrlGuiInReport() const {
    const uint8_t m = (uint8_t)((1u << (KEY_LEFT_CTRL - KEY_LEFT_CTRL)) | (1u << (KEY_LEFT_GUI - KEY_LEFT_CTRL)) |
                                (1u << (KEY_RIGHT_CTRL - KEY_LEFT_CTRL)) | (1u << (KEY_RIGHT_GUI - KEY_LEFT_CTRL)));
    return (reportMods() & m) != 0;
  }
  bool shiftInReport() const { return (reportMods() & ONE_SHOT_SHIFT_BIT) != 0; }
  // Alt im Report: Tottaste einer Umlaut-Folge oder Tastenpaar mit Alt. Solche Drücke verbrauchen nichts.
  bool altInReport() const {
    return (reportMods() & (uint8_t)((1u << (KEY_LEFT_ALT - KEY_LEFT_CTRL)) | (1u << (KEY_RIGHT_ALT - KEY_LEFT_CTRL)))) != 0;
  }
  // Startet einen Report mit den One-Shot-Modifiern, die noch nicht im Report sind. Liefert diese Bits.
  uint8_t beginMods(uint8_t mods) {
    uint8_t added = (uint8_t)(mods & ~reportMods());
    if (!added) return 0;
    Hid::beginReportBatch();
    for (uint8_t i = 0; i < 8; i++) {
      if (added & (1u << i)) Hid::press((uint8_t)(KEY_LEFT_CTRL + i));
    }
    return added;
  }
  // Sendet den Report mit Modifier und Druck, danach einen Report ohne die Bits rel
  void endMods(uint8_t added, uint8_t rel) {
    if (!added) return;
    Hid::endReportBatch();
    if (!rel) return;
    Hid::beginReportBatch();
    for (uint8_t i = 0; i < 8; i++) {
      if (rel & (1u << i)) Hid::release((uint8_t)(KEY_LEFT_CTRL + i));
    }
    Hid::endReportBatch();
  }
  void endMods(uint8_t added) { endMods(added, added); }
  // Ein gesetztes Zeichen ('A') hält Shift selbst: sein eigenes Release löst es später
  size_t pressWithMods(uint8_t k, uint8_t mods) {
    uint8_t added = beginMods(mods);
    size_t n = Hid::press(k);
    endMods(added, (uint8_t)(added & ~(impliesShift(k) ? ONE_SHOT_SHIFT_BIT : 0)));
    return n;
  }

  // Große und gesetzte ASCII-Zeichen ('A', '!') drücken implizit Shift; ihr Release löscht im Report das
  // Shift-Bit (DactylBleComposite::release), auch wenn die andere Hälfte Shift noch braucht.
  static bool impliesShift(uint8_t code) {
    return code < 0x80 && (dactylAsciiToHid(code) & DACTYL_ASCII_SHIFT);
  }
  static bool needsShift(const SplitHeldSet &s) {
    if (splitSetHasKey(s, KEY_LEFT_SHIFT)) return true;
    for (int code = 1; code < 0x80; code++) {
      if (splitSetHasKey(s, (uint8_t)code) && impliesShift((uint8_t)code)) return true;
    }
    return false;
  }
  // Release, das ein von other gehaltenes Shift erhält: linkes Shift bleibt im Report, solange other ein
  // gesetztes Zeichen hält; ein gesetztes Zeichen stellt Shift in demselben Report wieder her.
  size_t releaseKeepingShift(uint8_t code, const SplitHeldSet &other) {
    if (code == KEY_LEFT_SHIFT && needsShift(other)) return 1;
    if (!impliesShift(code) || !needsShift(other)) return Hid::release(code);
    Hid::beginReportBatch();
    size_t n = Hid::release(code);
    Hid::press(KEY_LEFT_SHIFT);
    Hid::endReportBatch();
    return n;
  }

  void pressSet(const SplitHeldSet &s) {
    const bool isLeft = (&s == &splitLeft.set);
    for (int code = 1; code < 256; code++) {
      if (!splitSetHasKey(s, (uint8_t)code)) continue;
      if (isLeft && ovrLeft[code].repl) continue;
      Hid::press((uint8_t)code);
    }
    // Linke Tasten mit aktiver Überschreibung zuletzt: die Ersatztaste halten, ihre Modifier bleiben gelöst
    if (isLeft) {
      for (int code = 1; code < 256; code++) {
        if (!splitSetHasKey(s, (uint8_t)code) || !ovrLeft[code].repl) continue;
        for (uint8_t i = 0; i < 8; i++) {
          if (ovrLeft[code].suppressed & (1u << i)) Hid::release((uint8_t)(KEY_LEFT_CTRL + i));
        }
        Hid::press(ovrLeft[code].repl);
      }
    }
    if (s.media) {
      uint8_t r[3];
      splitMediaReport(s.media, r);
      Hid::press(r);
    }
    if (s.mouse) Hid::mousePress(s.mouse);
  }
};

// -----------------------------------------------------------------------------
// Empfangsring Wi-Fi-Task -> loop() (Single Producer, Single Consumer)
// -----------------------------------------------------------------------------
#define SPLIT_RX_QUEUE_SIZE 64 // Zweierpotenz, damit der Index-Überlauf korrekt bleibt

struct SplitRxQueue {
  SplitHidEvent items[SPLIT_RX_QUEUE_SIZE];
  volatile uint32_t head; // schreibt nur der Wi-Fi-Task
  volatile uint32_t tail; // schreibt nur loop()
  volatile uint32_t dropped;
};
static_assert((SPLIT_RX_QUEUE_SIZE & (SPLIT_RX_QUEUE_SIZE - 1)) == 0, "SPLIT_RX_QUEUE_SIZE muss eine Zweierpotenz sein");

inline void splitRxReset(SplitRxQueue &q) {
  q.head = 0;
  q.tail = 0;
  q.dropped = 0;
}

inline bool splitRxPush(SplitRxQueue &q, const SplitHidEvent &ev) {
  uint32_t head = q.head;
  if (head - q.tail >= SPLIT_RX_QUEUE_SIZE) {
    q.dropped = q.dropped + 1;
    return false;
  }
  q.items[head % SPLIT_RX_QUEUE_SIZE] = ev;
  __atomic_thread_fence(__ATOMIC_RELEASE);
  q.head = head + 1;
  return true;
}

inline bool splitRxPop(SplitRxQueue &q, SplitHidEvent &out) {
  uint32_t tail = q.tail;
  if (q.head == tail) return false;
  __atomic_thread_fence(__ATOMIC_ACQUIRE);
  out = q.items[tail % SPLIT_RX_QUEUE_SIZE];
  __atomic_thread_fence(__ATOMIC_RELEASE);
  q.tail = tail + 1;
  return true;
}

// -----------------------------------------------------------------------------
// Master: Empfangssteuerung (aus loop() aufgerufen)
// -----------------------------------------------------------------------------
struct SplitRxReport {
  uint8_t applied;      // ausgeführte Ereignisse (für Aktivität und Ausgabe)
  uint8_t keyEvents;    // empfangene KEY_EVENTs (Aktivität: auch eine linke Taste mit Aktion 0)
  uint8_t keyEventsDropped; // KEY_EVENTs über SPLIT_KEY_EVENTS_PER_RX, nicht gemeldet (eine Sammelzeile)
  bool linkLost;        // Link gerade ausgefallen, linke Eingaben gelöst
  bool overflow;        // Empfangsring war voll, linke Eingaben gelöst
  bool hostLost;        // Mac-Verbindung gerade verloren, alle Eingaben gelöst
};

// Ein Ereignis wird je ausgeführter HID-Operation gemeldet (Ausgabe/Aktivität in der Firmware)
typedef void (*SplitRxAppliedFn)(const SplitHidEvent &ev);

// Arbeitet den Empfangsring ab. hostReady = Mac verbunden und nicht im Config Mode.
// - Ohne Host wird nichts ausgeführt; der Link gilt trotzdem als lebendig. Beim Übergang
//   "Host bereit -> nicht bereit" werden alle Zustände geleert (keine hängende Taste nach Reconnect).
// - Ein neu verworfenes Paket (voller Ring) kann ein Release gewesen sein: alle linken Eingaben lösen.
// - KEY_EVENT ist reine Diagnose: onKeyEvent meldet es auch ohne Host, es zählt nicht als ausgeführt,
//   aber in keyEvents (Aktivität). Höchstens SPLIT_KEY_EVENTS_PER_RX pro Aufruf: Jede Serial-Zeile blockiert
//   loop() (etwa 4 ms bei 115200 Baud), eine Flut mit gefälschter linker MAC soll das Tippen am Master nicht
//   bremsen. Die linke Hälfte sendet ein Paket nach dem anderen; normales Tippen bleibt weit darunter.
#define SPLIT_KEY_EVENTS_PER_RX 4
// - LAYER_STATE hat keine HID-Wirkung: onLayer übernimmt es auch ohne Host. Es zählt nicht als Aktivität,
//   denn das Auffrischen jede Sekunde hielte den Master sonst immer wach. Das Paket trägt den ganzen Zustand:
//   onLayer erhält nur das neueste Paket eines Aufrufs, höchstens eines (eine Flut mit gefälschter linker MAC
//   erzeugt höchstens eine LAYER-Zeile je loop()). Ein SET in einem überholten Paket entfällt damit; die
//   linke Hälfte sendet es weiter, bis der Master seine Nummer zurückmeldet.
// - FW_VERSION hat keine HID-Wirkung: splitNoteLeftRx setzt splitLeft.fw auch ohne Host; es zählt nicht als
//   Aktivität. TAP_PENDING ebenso (splitLeft.tapPending).
// - onBeforeLeftPress läuft mit Host vor jeder linken Druck-Operation (splitIsPressOp), auch vor einem
//   Retry-Duplikat: der Master sendet dort seine wartenden Einzel-Tipps (Zeichenreihenfolge).
template <class Kbd>
SplitRxReport splitProcessRx(Kbd &kbd, SplitRxQueue &q, uint32_t &droppedSeen, bool &hostWasReady,
                             bool hostReady, unsigned long nowMs, SplitRxAppliedFn onApplied,
                             SplitRxAppliedFn onKeyEvent = nullptr, SplitRxAppliedFn onLayer = nullptr,
                             SplitRxAppliedFn onBeforeLeftPress = nullptr, SplitRxAppliedFn onRepeat = nullptr,
                             SplitRxAppliedFn onHoldResolve = nullptr,
                             unsigned long linkTimeoutMs = SPLIT_LINK_TIMEOUT_MS,
                             SplitRxAppliedFn onOsl = nullptr, SplitRxAppliedFn onMouseSpeed = nullptr,
                             SplitRxAppliedFn onClearState = nullptr, SplitRxAppliedFn onMatrixRaw = nullptr,
                             SplitRxAppliedFn onComboKey = nullptr) {
  SplitRxReport rep = {0, 0, 0, false, false, false};
  if (!hostReady && hostWasReady) {
    kbd.splitResetForHostLoss();
    rep.hostLost = true;
  }
  hostWasReady = hostReady;

  // Zählerstand vor dem Abarbeiten lesen. Gelöst wird erst danach: Ein PRESS, der vor dem verworfenen
  // Paket im Ring lag, liefe sonst nach dem Lösen und bliebe gedrückt.
  uint32_t dropped = q.dropped;

  SplitHidEvent ev;
  SplitHidEvent layerEv = {};
  bool haveLayer = false;
  SplitHidEvent oslEv = {};
  bool haveOsl = false;
  SplitHidEvent speedEv = {};
  bool haveSpeed = false;
  uint8_t keyEvents = 0;
  uint8_t matrixRawEvents = 0;
  while (splitRxPop(q, ev)) {
    splitNoteLeftRx(kbd.splitLeft, ev, nowMs);
    if (ev.op == SPLIT_OP_FW_VERSION || ev.op == SPLIT_OP_TAP_PENDING || ev.op == SPLIT_OP_HOLD_PENDING) continue;
    // COMBO_KEY (Taste einer Hälften-Combo links): nur Zustand für die Combo-Auswertung, ohne HID-Wirkung und auch ohne Host.
    // Wie KEY_EVENT hält es den Master wach (Tippen links), zählt aber nicht gegen das Diagnose-Budget.
    if (ev.op == SPLIT_OP_COMBO_KEY) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      if (rep.keyEvents < 255) rep.keyEvents++;
      if (onComboKey) onComboKey(ev);
      continue;
    }
    // Links wartet mit einer Taste auf die Entscheidung unserer Mod-Tap-Tasten: sie als Halten entscheiden, dann
    // meldet der Master die neue Ebene und den Stand (onHoldResolve). Ohne Mac-Verbindung gibt es nichts zu entscheiden.
    if (ev.op == SPLIT_OP_HOLD_RESOLVE) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      if (hostReady && onHoldResolve) onHoldResolve(ev);
      continue;
    }
    if (ev.op == SPLIT_OP_REPEAT && (ev.code == 2 || ev.code == 3)) continue; // Notiz: splitNoteLeftRx hat sie schon übernommen
    // MATRIX_RAW (Matrix-Test) wie KEY_EVENT: nur Diagnose, auch ohne Host, mit eigenem Budget je Aufruf
    if (ev.op == SPLIT_OP_MATRIX_RAW) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      if (rep.keyEvents < 255) rep.keyEvents++;
      if (onMatrixRaw && matrixRawEvents < SPLIT_KEY_EVENTS_PER_RX) {
        matrixRawEvents++;
        onMatrixRaw(ev);
      } else if (onMatrixRaw && rep.keyEventsDropped < 255) {
        rep.keyEventsDropped++;   // eine Sammelzeile SPLIT_KEY_RX_DROPPED: die Anzeige des Tests kann Drücke verpassen
        splitCountAdd(kbd.splitLeft.keyDropped, 1);
      }
      continue;
    }
    if (ev.op == SPLIT_OP_KEY_EVENT) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      if (rep.keyEvents < 255) rep.keyEvents++;
      if (onKeyEvent && keyEvents < SPLIT_KEY_EVENTS_PER_RX) {
        keyEvents++;
        onKeyEvent(ev);
      } else if (onKeyEvent && rep.keyEventsDropped < 255) {
        rep.keyEventsDropped++;
        splitCountAdd(kbd.splitLeft.keyDropped, 1);
      }
      continue;
    }
    if (ev.op == SPLIT_OP_LAYER_STATE) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      layerEv = ev;
      haveLayer = true;
      continue;
    }
    // OSL hat keine HID-Wirkung: der Zustand gilt auch ohne Host, zählt aber nicht als Aktivität (wie LAYER_STATE)
    if (ev.op == SPLIT_OP_OSL) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      oslEv = ev;
      haveOsl = true;
      continue;
    }
    // MOUSE_SPEED hat keine HID-Wirkung: das Tempo gilt auch ohne Host, zählt aber nicht als Aktivität (wie OSL)
    if (ev.op == SPLIT_OP_MOUSE_SPEED) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      speedEv = ev;
      haveSpeed = true;
      continue;
    }

    // CLEAR_STATE räumt auch den Zustand des Masters wie ein eigener Druck, also auch ohne Mac. Die Modi des
    // Masters (One-Shot, Caps Word, Satzanfang groß) bleiben ohne Host ohnehin leer; die Ereignisse gehen nicht an den Report.
    if (ev.op == SPLIT_OP_CLEAR_STATE) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      if (hostReady) splitApplyHidEvent(kbd.splitLeft, ev, nowMs, kbd);
      if (onClearState) onClearState(ev);
      if (hostReady) {
        if (rep.applied < 255) rep.applied++;
        if (onApplied) onApplied(ev);
      }
      continue;
    }

    if (!hostReady) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      continue;
    }
    // Repeat-Taste links: der Master entscheidet, wer wiederholt (onRepeat). Ein Druck gilt wie ein linker
    // Tastendruck (wartende eigene Einzel-Tipps zuerst). RELEASE_ALL beendet eine offene Repeat-Taste.
    // Ein Retry-Duplikat zählt nicht als Ausführung (splitRepeatLeftKey ignoriert es).
    if (ev.op == SPLIT_OP_REPEAT) {
      kbd.splitLeft.lastRxMs = nowMs;
      kbd.splitLeft.linkUp = true;
      if ((ev.code == 1 || ev.code == SPLIT_REPEAT_CODE_ALT_PRESS) && onBeforeLeftPress) onBeforeLeftPress(ev);
      if (onRepeat) onRepeat(ev);
      if (rep.applied < 255) rep.applied++;
      if (onApplied) onApplied(ev);
      continue;
    }
    if (ev.op == SPLIT_OP_RELEASE_ALL && onRepeat) onRepeat(ev);
    if (ev.op == SPLIT_OP_RELEASE_ALL && onComboKey) onComboKey(ev);
    // RELEASE_ALL der linken Hälfte löscht auch ihre vorgemerkten One-Shot-Ebenen (dort gelöscht, hier das Spiegelbild)
    if (ev.op == SPLIT_OP_RELEASE_ALL) {
      haveOsl = false;   // ein älteres OSL-Paket derselben Runde darf das Löschen nicht aufheben
      if (onOsl) onOsl(makeSplitOslEvent(0, 0));
      haveSpeed = false;
      if (onMouseSpeed) onMouseSpeed(makeSplitMouseSpeedEvent(0));
    }
    if (onBeforeLeftPress && splitIsPressOp(ev.op)) onBeforeLeftPress(ev);
    if (!splitApplyHidEvent(kbd.splitLeft, ev, nowMs, kbd)) continue;
    if (rep.applied < 255) rep.applied++;
    if (onApplied) onApplied(ev);
  }

  // Ein verworfenes Paket kann ein Release gewesen sein: Gedrücktes ist nicht mehr verlässlich
  if (dropped != droppedSeen) {
    splitCountAdd(kbd.splitLeft.rxDropped, dropped - droppedSeen);
    droppedSeen = dropped;
    rep.overflow = true;
    if (hostReady) splitReleaseHeld(kbd.splitLeft, kbd);
  }
  if (haveLayer && onLayer) onLayer(layerEv);
  if (haveOsl && onOsl) onOsl(oslEv);
  if (haveSpeed && onMouseSpeed) onMouseSpeed(speedEv);
  if (splitCheckLinkTimeout(kbd.splitLeft, nowMs, kbd, linkTimeoutMs)) rep.linkLost = true;
  // Link weg, Ring voll oder Mac getrennt: eine offene Repeat-Taste links endet ohne ihr Loslassen
  if (onRepeat && (rep.linkLost || rep.overflow || rep.hostLost)) onRepeat(makeSplitHidEvent(SPLIT_OP_RELEASE_ALL));
  // Link weg, Ring voll oder Mac getrennt: die vorgemerkten One-Shot-Ebenen der linken Hälfte gelten nicht mehr
  if (onOsl && (rep.linkLost || rep.overflow || rep.hostLost)) onOsl(makeSplitOslEvent(0, 0));
  if (onMouseSpeed && (rep.linkLost || rep.overflow || rep.hostLost)) onMouseSpeed(makeSplitMouseSpeedEvent(0));
  // Link weg, Ring voll oder Mac getrennt: die gemeldeten linken Tasten der Hälften-Combos gelten nicht mehr (Loslassen verloren)
  if (onComboKey && (rep.linkLost || rep.overflow || rep.hostLost)) onComboKey(makeSplitHidEvent(SPLIT_OP_RELEASE_ALL));
  return rep;
}

