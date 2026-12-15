#pragma once
/*
 * DactylSplitAuth.h — authentifizierte Pakete links -> Master (SipHash, Session, Zähler).
 *
 * Aus DactylSplitHid.h herausgelöst (Themenaufteilung). Nicht einzeln einbinden: die Sketches
 * und Tests binden DactylSplitHid.h ein. Verhalten und Drahtformat bleiben unverändert.
 */
#include "DactylSplitOps.h"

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
