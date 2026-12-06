#pragma once
/*
 * DactylSplitCrypto.h — Verschlüsselung der ESP-NOW-Strecke zwischen beiden Hälften (CCMP mit PMK + LMK).
 *
 * Der Schlüssel liegt in DactylSplitKey.h neben dieser Datei. Die Datei ist nicht versioniert (.gitignore, Modus
 * 0600); scripts/generate-split-key.sh erzeugt sie. Ohne Schlüssel bricht der Build ab: eine Firmware ohne
 * Verschlüsselung entsteht nie still. Beide Hälften brauchen denselben Schlüssel.
 *
 * Eingebunden von beiden Sketches und den Host-Tests (firmware/tests/test_split_hid.cpp; sie definieren einen
 * Testschlüssel vor dem Include). Keine Arduino- oder ESP-IDF-Abhängigkeit: der Aufrufer übergibt die Peer-Felder
 * und setzt die PMK selbst.
 */
#include <stdint.h>
#include <string.h>
#include "DactylSplitHid.h" // splitSipHash24 (Paket-Tag, Abschnitt "Authentifizierte Pakete")

#ifndef DACTYL_SPLIT_KEY_PRESENT
#if __has_include("DactylSplitKey.h")
#include "DactylSplitKey.h"
#endif
#endif
#ifndef DACTYL_SPLIT_KEY_PRESENT
#error "ESP-NOW-Schlüssel fehlt: bash scripts/generate-split-key.sh ausführen, dann beide Hälften flashen."
#endif

#define SPLIT_ESPNOW_KEY_LEN 16
static_assert(sizeof(SPLIT_ESPNOW_PMK) == SPLIT_ESPNOW_KEY_LEN, "PMK muss 16 Byte lang sein");
static_assert(sizeof(SPLIT_ESPNOW_LMK) == SPLIT_ESPNOW_KEY_LEN, "LMK muss 16 Byte lang sein");

// Verschlüsselten Peer vorbereiten: encrypt und lmk eines esp_now_peer_info_t (Felder als Referenz und Zeiger,
// damit die Host-Tests ohne ESP-IDF laufen). Die PMK setzt der Aufrufer vorher mit esp_now_set_pmk(SPLIT_ESPNOW_PMK).
inline void splitPeerSetEncryption(bool &encrypt, uint8_t *lmk) {
  encrypt = true;
  memcpy(lmk, SPLIT_ESPNOW_LMK, SPLIT_ESPNOW_KEY_LEN);
}

// Schlüssel der Paket-Tags (splitPacketAuth): aus PMK und LMK abgeleitet, damit ein Schlüsselwechsel in
// DactylSplitKey.h ihn mitnimmt und er nicht dem CCMP-Schlüssel entspricht. Zwei SipHash-Läufe (PMK als Schlüssel)
// über LMK und je ein Beschriftungsbyte geben 16 Byte.
// Nicht threadsicher beim ersten Aufruf: beide Sketches rufen ihn einmal im Setup auf, bevor ESP-NOW startet.
inline const uint8_t *splitAuthKey() {
  static uint8_t key[SPLIT_AUTH_KEY_LEN];
  static bool ready = false;
  if (!ready) {
    uint8_t m[SPLIT_ESPNOW_KEY_LEN + 1];
    memcpy(m, SPLIT_ESPNOW_LMK, SPLIT_ESPNOW_KEY_LEN);
    for (int half = 0; half < 2; half++) {
      m[SPLIT_ESPNOW_KEY_LEN] = (uint8_t)('A' + half);
      uint64_t h = splitSipHash24(SPLIT_ESPNOW_PMK, m, sizeof(m));
      for (int i = 0; i < 8; i++) key[8 * half + i] = (uint8_t)(h >> (8 * i));
    }
    ready = true;
  }
  return key;
}
