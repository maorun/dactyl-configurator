# Umsetzungsplan: Split-Link über BLE statt ESP-NOW

Dieses Dokument beschreibt den Umbau der Verbindung zwischen linker und rechter Hälfte von ESP-NOW auf Bluetooth Low Energy (BLE). Das Ziel ist ein geringerer Stromverbrauch auf beiden Hälften.

Der Plan ist für kleinere Modelle geschrieben. Jede Phase ist ein eigener Pull Request mit klaren Dateien, Schritten und Abnahmekriterien. Arbeiten Sie die Phasen streng in Reihenfolge ab.

> [!IMPORTANT]
> Lesen Sie vor jeder Phase `AGENTS.md` und den genannten Abschnitt in `FEATURES.md`. `AGENTS.md` hat Vorrang vor diesem Plan.

---

## 1. Ausgangslage

### 1.1 Heutiger Aufbau

- Die rechte Hälfte (Master) ist das einzige HID-Gerät am Mac (`DactylBleComposite.h`).
- Die linke Hälfte sendet `SplitHidEvent`s per ESP-NOW an den Master (`DactylSplitKeyboard.h`, `DactylLeftLogic.h`).
- Links → Master: `SplitWirePacket` (12 Byte: Event, Zähler, SipHash-Tag). Der Master prüft mit `parseSplitHidPacket()`.
- Master → links: `SplitHidEvent` (4 Byte). Die linke Hälfte prüft mit `parseSplitMasterPacket()`.
- ESP-NOW ist mit CCMP verschlüsselt (`DactylSplitCrypto.h`, PMK und LMK aus `DactylSplitKey.h`).

### 1.2 Warum ESP-NOW viel Strom braucht

- `SPLIT_ESPNOW_WAKE_WINDOW_ACTIVE_MS` (100 ms) ist gleich `SPLIT_ESPNOW_WAKE_INTERVAL_MS` (100 ms). Der Wi-Fi-Empfänger läuft beim Tippen also dauerhaft.
- Der Wi-Fi-Empfang braucht allein etwa 80–100 mA. Eine Hälfte braucht aktiv etwa 100–130 mA (Datenblatt-Schätzung, nicht gemessen).
- Die linke Hälfte darf den CPU-Takt bei laufendem Wi-Fi nicht ändern (Hardware-Befund in `AGENTS.md`).

### 1.3 Ziel

| Zustand, aktiv | Strom pro Hälfte (Schätzung) | Laufzeit 2000 mAh bei 8 h/Tag |
|---|---|---|
| Heute (ESP-NOW + BLE, 240 MHz) | ~100–130 mA | ~2 Tage |
| BLE-Split, 80 MHz | ~25–35 mA | ~6–8 Tage |

> [!NOTE]
> Automatischer Light Sleep ist mit dem Arduino-Core nicht verfügbar. Die vorkompilierten Bibliotheken (`esp32-libs/3.3.12/sdkconfig`, ESP-IDF 5.5.5) haben `# CONFIG_PM_ENABLE is not set`. BT Modem Sleep ist aktiv (`CONFIG_BTDM_CTRL_MODEM_SLEEP=y`, Takt `MAIN_XTAL`). Light Sleep ist deshalb nicht Teil dieses Plans.

### 1.4 Relevante Fakten aus dem Arduino-Core

Diese Werte stehen in `~/Library/Arduino15/packages/esp32/tools/esp32-libs/3.3.12/sdkconfig`:

- `CONFIG_BT_BLUEDROID_ENABLED=y` (Bluedroid, nicht NimBLE)
- `CONFIG_BT_GATTS_ENABLE=y` und `CONFIG_BT_GATTC_ENABLE=y` (Server und Client verfügbar)
- `CONFIG_BTDM_CTRL_BLE_MAX_CONN=3` (Mac + linke Hälfte passen)
- `CONFIG_BT_BLE_SMP_ENABLE=y` (Bonding verfügbar)

---

## 2. Architekturentscheidungen

Diese Entscheidungen gelten für alle Phasen. Ändern Sie sie nicht ohne Rückfrage beim Benutzer.

| # | Entscheidung | Begründung |
|---|---|---|
| E1 | Die linke Hälfte ist **BLE-Peripheral** (GATT-Server). Die rechte Hälfte ist **BLE-Central** (GATT-Client) zur linken Hälfte und bleibt Peripheral zum Mac. | Die linke Hälfte spart am meisten Strom als Peripheral (Slave-Latenz). Der Master braucht keine Werbung (Advertising) für die linke Hälfte. |
| E2 | Die linke Hälfte hat **keinen HID-Service**. Sie bietet nur den eigenen Split-Service an. | Der Mac sieht weiter nur eine Tastatur. |
| E3 | Das **Split-Protokoll bleibt unverändert**: `SplitHidEvent`, `SplitWirePacket`, alle `SPLIT_OP_*`, `parseSplitHidPacket()`, `parseSplitMasterPacket()`. | Nur der Transport ändert sich. Alle Host-Tests der Protokolllogik bleiben gültig. |
| E4 | Die Hälften koppeln mit **LE Secure Connections, Just Works, Bonding**. Die Characteristics verlangen eine verschlüsselte Verbindung. | Gleiche Sicherheitsstufe wie die Verbindung zum Mac (ebenfalls Just Works). Die SipHash-Authentifizierung links → Master bleibt als zweite Schutzschicht. |
| E5 | Der Master öffnet die Verbindung mit seiner **öffentlichen BT-Adresse**, nicht mit der Adresse des Host-Slots. | Ein Wechsel des Host-Slots (`DactylBleHost.h`) darf das Bonding mit der linken Hälfte nicht brechen. |
| E6 | Der Master benutzt die **rohe Bluedroid-GATTC-API** (`esp_ble_gattc_*`), nicht `BLEClient`. | `BLEClient::connect()` blockiert. `loop()` darf nicht blockieren. `esp_ble_gattc_enh_open()` erlaubt die eigene Adressart (E5). |
| E7 | Ein Build-Schalter `SPLIT_TRANSPORT` wählt den Transport. ESP-NOW bleibt bis Phase 7 der Standard. | Jede Phase bleibt flashbar und rückrollbar. |
| E8 | Die Verbindungsparameter der Split-Verbindung bleiben **konstant 15 ms**. Nur die Slave-Latenz wechselt zwischen aktiv (0) und Standby. | Ein Update der Parameter dauert mehrere Intervalle. Konstante Intervalle vermeiden Kollisionen mit der Mac-Verbindung. |

### 2.1 GATT-Layout der linken Hälfte

| Element | UUID | Eigenschaften | Inhalt |
|---|---|---|---|
| Service „Dactyl Split“ | `4fafc202-1fb5-459e-8fcc-c5c9c331914b` | primär | — |
| Characteristic `L2M` (links → Master) | `4fafc203-1fb5-459e-8fcc-c5c9c331914b` | Notify, Lesen verschlüsselt | `SplitWirePacket` (12 Byte) |
| Characteristic `M2L` (Master → links) | `4fafc204-1fb5-459e-8fcc-c5c9c331914b` | Write Without Response, Schreiben verschlüsselt | `SplitHidEvent` (4 Byte) |

Die UUIDs unterscheiden sich vom Config-Service (`4fafc201-…`). Prüfen Sie vor Phase 3 mit `rg -n "4fafc20" firmware`, dass keine UUID schon belegt ist.

### 2.2 Adressen

- `esp_base_mac_addr_set()` setzt die Basis-MAC. Die BT-Adresse ist auf dem ESP32 die Basis-MAC + 2.
- Erwartete BT-Adressen: Master `2E:BC:BB:81:61:A8`, links `2E:BC:BB:81:61:B2`.
- Phase 1 prüft diese Werte auf der Hardware. Phase 3 legt sie als Konstanten `SPLIT_MASTER_BT_ADDR` und `SPLIT_LEFT_BT_ADDR` in `DactylSplitBle.h` ab.

### 2.3 Neue Dateien

| Datei | Inhalt | Abhängigkeiten |
|---|---|---|
| `firmware/dactyl_right/DactylSplitTransport.h` | Schalter `SPLIT_TRANSPORT`, Konstanten | keine |
| `firmware/dactyl_right/DactylSplitBle.h` | Reine Logik: UUIDs, Adressen, Link-Zustand, Reconnect-Plan, Parameterwahl | nur `<stdint.h>`, `<string.h>` |
| `firmware/dactyl_left/DactylSplitBlePeripheral.h` | Glue-Code GATT-Server links | Arduino BLE, ESP-IDF |
| `firmware/dactyl_right/DactylSplitBleCentral.h` | Glue-Code GATT-Client rechts | ESP-IDF Bluedroid |
| `firmware/tests/test_split_ble.cpp` | Host-Tests für `DactylSplitBle.h` | — |

Halten Sie jede ESP-IDF-Abhängigkeit aus `DactylSplitBle.h` heraus. Nur so laufen die Host-Tests.

---

## 3. Allgemeine Regeln für jede Phase

1. Lesen Sie die Pflicht-Skills laut globalen Regeln (`memory-routing`, nach der Umsetzung `ralph-review`).
2. Arbeiten Sie in einem eigenen Worktree. Prüfen Sie mit `git worktree list` und `git branch --show-current`.
3. Erstellen Sie pro Phase einen Pull Request mit genau einem Commit (Squash and Merge).
4. Führen Sie vor dem Pull Request diese Prüfungen aus:

   ```bash
   bash firmware/tests/run_tests.sh
   node tests/test_app_logic.js
   node tests/test_side_profiles.js
   python3 tests/test_server.py
   arduino-cli compile --fqbn esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs firmware/dactyl_right 2>&1 | tee /tmp/compile-right.txt
   arduino-cli compile --fqbn esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs firmware/dactyl_left 2>&1 | tee /tmp/compile-left.txt
   python3 scripts/check-firmware-size.py right=/tmp/compile-right.txt left=/tmp/compile-left.txt
   ```

5. Kompilieren Sie ab Phase 3 zusätzlich mit dem BLE-Schalter:

   ```bash
   arduino-cli compile --fqbn esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs \
     --build-property "compiler.cpp.extra_flags=-DSPLIT_TRANSPORT=2" firmware/dactyl_left
   arduino-cli compile --fqbn esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs \
     --build-property "compiler.cpp.extra_flags=-DSPLIT_TRANSPORT=2" firmware/dactyl_right
   ```

6. Fügen Sie für jede neue reine Funktion einen Host-Test hinzu. Der Test muss ohne die Änderung fehlschlagen.
7. Erhöhen Sie `DACTYL_FW_VERSION` nur in den Phasen, die das ausdrücklich verlangen.
8. Flashen Sie nur mit `npm run flash -- L|R|both`. Rufen Sie `arduino-cli upload` nie direkt auf.

### 3.1 Verbote

- Nummerieren Sie keine `SPLIT_OP_*` um. Hängen Sie neue Ops nur an.
- Ändern Sie `SplitWirePacket`, `parseSplitHidPacket()` und `parseSplitMasterPacket()` nicht.
- Kopieren Sie keine Logik aus `DactylLogic.h` in eine `.ino`-Datei.
- Rufen Sie keine blockierende BLE-Funktion in `loop()` auf (`BLEClient::connect`, `delay` > 5 ms in Callbacks).
- Rufen Sie in BLE-Callbacks kein `Serial` und kein `bleKeyboard` auf. Reihen Sie Events nur ein (wie heute im Wi-Fi-Callback).
- Löschen Sie beim Wechsel des Host-Slots kein Bonding der linken Hälfte.
- Senden Sie `KEY_EVENT` und `SPLIT_KEY` nie über BLE zum Mac (Keylogger-Schutz, unverändert).
- Fügen Sie keine `"R"`/`"L"`-Literale in `app.js` oder andere App-Module ein.

---

## 4. Phasen

```mermaid
flowchart LR
  P0["Phase 0: Messung Ist-Zustand"] --> P1["Phase 1: Hardware-Spike"]
  P1 --> G{"Go?"}
  G -- ja --> P2["Phase 2: Transport-Naht"]
  G -- nein --> STOP["Plan stoppen"]
  P2 --> P3["Phase 3: Peripheral links"]
  P3 --> P4["Phase 4: Central rechts"]
  P4 --> P5["Phase 5: Power und Link-Status"]
  P5 --> P6["Phase 6: Hardware-Abnahme"]
  P6 --> P7["Phase 7: BLE als Standard"]
  P7 --> P8["Phase 8: ESP-NOW entfernen"]
```

---

### Phase 0: Ist-Verbrauch messen

**Ziel:** Echte Vergleichswerte statt Schätzungen.
**Ausführung:** Benutzer mit Messgerät. Kein Code.

1. Schalten Sie ein Messgerät zwischen Akku und Board (zum Beispiel INA219 oder ein Multimeter im mA-Bereich). Ein USB-Messgerät misst auch den Laderegler und ist ungenauer.
2. Messen Sie pro Hälfte diese Zustände je 60 s:
   - aktiv tippen (etwa 3 Tasten pro Sekunde)
   - aktiv ohne Tastendruck (unter 5 min nach dem letzten Tastendruck)
   - Standby
   - Deep Sleep
3. Messen Sie die Latenz einer linken Taste bis zum Mac. Benutzen Sie dafür `SPLIT_HID`-Zeilen auf USB-Serial des Masters oder eine Hochgeschwindigkeitskamera.
4. Prüfen Sie, ob die Taste, die die linke Hälfte aus dem Deep Sleep weckt, am Mac ankommt.
5. Tragen Sie die Werte in Abschnitt 6 dieses Dokuments ein.

**Abnahme:** Abschnitt 6 enthält alle Werte für beide Hälften.

---

### Phase 1: Hardware-Spike (Go/No-Go)

**Ziel:** Prüfen, ob der ESP32 mit Bluedroid gleichzeitig Peripheral zum Mac und Central zur linken Hälfte sein kann. Prüfen, ob der Strom sinkt.
**Ausführung:** Wegwerf-Branch `spike/ble-split`. Nicht mergen.

1. Erstellen Sie zwei minimale Sketches unter `spikes/ble_split_right/` und `spikes/ble_split_left/`:
   - Links: GATT-Server nach Abschnitt 2.1. Sendet jede Sekunde ein Notify mit einem Zähler.
   - Rechts: `DactylBleComposite` wie heute (HID zum Mac) plus GATT-Client mit `esp_ble_gattc_enh_open()` zur linken Hälfte.
2. Rufen Sie `esp_base_mac_addr_set()` wie in den echten Sketches auf. Geben Sie `esp_read_mac(..., ESP_MAC_BT)` auf Serial aus. Prüfen Sie die Adressen aus Abschnitt 2.2.
3. Koppeln Sie die Hälften mit Just Works und Bonding. Prüfen Sie nach einem Neustart beider Hälften, dass die Verbindung ohne neue Kopplung verschlüsselt startet.
4. Prüfen Sie die eigene Adresse des Masters auf der linken Seite (Connect-Event). Sie muss die öffentliche BT-Adresse sein (E5), auch mit Host-Slot 2.
5. Tippen Sie rechts 5 min. Prüfen Sie, dass die Mac-Verbindung stabil bleibt.
6. Messen Sie den Strom beider Spike-Sketches mit 80 MHz CPU-Takt (`setCpuFrequencyMhz(80)` vor `BLEDevice::init`).
7. Messen Sie die Laufzeit Notify links → Empfang rechts (Zeitstempel mit `esp_timer_get_time()` über einen GPIO-Puls, oder 1000 Pakete und Mittelwert).

**Go-Kriterien (alle müssen erfüllt sein):**

- [ ] Mac-Verbindung und Split-Verbindung laufen 30 min gleichzeitig ohne Abbruch.
- [ ] Das Bonding übersteht einen Neustart beider Hälften und einen Wechsel des Host-Slots.
- [ ] Rechts aktiv < 50 mA, links aktiv < 40 mA.
- [ ] Laufzeit links → rechts im Mittel < 20 ms.

**Ergebnis:** Tragen Sie die Werte und Befunde in Abschnitt 6 ein. Committen Sie nur dieses Dokument. Bei No-Go: stoppen und den Benutzer fragen.

---

### Phase 2: Transport-Naht (ohne Verhaltensänderung)

**Ziel:** Jeder Versand und Empfang läuft über eine Funktion. Danach ändert Phase 3/4 nur diese Funktionen.
**Branch:** `refactor/split-transport-seam`
**Firmware-Version:** nicht ändern.

#### Schritte rechts (`firmware/dactyl_right/dactyl_right.ino`)

1. Legen Sie `firmware/dactyl_right/DactylSplitTransport.h` an:

   ```cpp
   #pragma once
   #define SPLIT_TRANSPORT_ESPNOW 1
   #define SPLIT_TRANSPORT_BLE    2
   #ifndef SPLIT_TRANSPORT
   #define SPLIT_TRANSPORT SPLIT_TRANSPORT_ESPNOW
   #endif
   #if SPLIT_TRANSPORT != SPLIT_TRANSPORT_ESPNOW && SPLIT_TRANSPORT != SPLIT_TRANSPORT_BLE
   #error "SPLIT_TRANSPORT muss 1 (ESP-NOW) oder 2 (BLE) sein"
   #endif
   ```

2. Fügen Sie in `dactyl_right.ino` eine Funktion ein:

   ```cpp
   // Einziger Versandweg Master -> links. true: Paket an den Funk übergeben.
   static bool splitSendToLeft(const SplitHidEvent &ev) {
     return esp_now_send(SPLIT_LEFT_MAC, (const uint8_t *)&ev, sizeof(ev)) == ESP_OK;
   }
   ```

3. Ersetzen Sie jeden Aufruf `esp_now_send(SPLIT_LEFT_MAC, ...)` durch `splitSendToLeft(ev)`. Finden Sie alle Stellen mit `rg -n "esp_now_send" firmware/dactyl_right`. Nach dem Umbau darf `rg` nur noch die Stelle in `splitSendToLeft` finden.
4. Benennen Sie `setupSplitReceiver()` nicht um. Verschieben Sie den ESP-NOW-Teil (ab `WiFi.mode`) in eine neue Funktion `splitTransportBegin()`. `setupSplitReceiver()` ruft sie auf.
5. Verschieben Sie den Inhalt von `onSplitDataRecv` nach `splitOnPacketFromLeft(const uint8_t *data, int len, int8_t rssi, bool rssiValid)`. `onSplitDataRecv` prüft nur `info` und ruft die neue Funktion mit `info->src_addr`-Prüfung auf.

#### Schritte links (`firmware/dactyl_left/dactyl_left.ino`)

1. Fügen Sie `static bool splitSendToMaster(const SplitWirePacket &pkt)` ein. Sie kapselt `esp_now_send(SPLIT_MASTER_MAC, ...)`.
2. Ersetzen Sie den Aufruf in `serviceSendQueue()` durch `splitSendToMaster(pkt)`.
3. Verschieben Sie den Inhalt von `onEspNowRecv` nach `splitOnPacketFromMaster(const uint8_t *data, int len)`.
4. Verschieben Sie den Inhalt von `onEspNowSent` nach `splitOnSendResult(bool ok)`.
5. Verschieben Sie den ESP-NOW-Teil von `setupEspNow()` nach `splitTransportBegin()`. Die Rückgabe bleibt `bool`.

**Abnahme:**

- [ ] Alle Prüfungen aus Abschnitt 3 laufen grün.
- [ ] `rg -n "esp_now_send" firmware` findet genau zwei Stellen (je eine pro Hälfte).
- [ ] Beide Hälften auf der Hardware: Tippen, Layer-Sync (`MO_1` rechts, Taste links), Deep Sleep und Aufwachen funktionieren wie vorher.

---

### Phase 3: BLE-Peripheral auf der linken Hälfte

**Ziel:** Die linke Hälfte bietet mit `SPLIT_TRANSPORT=2` den Split-Service an. ESP-NOW bleibt der Standard.
**Branch:** `feat/split-ble-peripheral`
**Firmware-Version:** nicht ändern (Standard-Build unverändert).

#### 3.1 Reine Logik (`firmware/dactyl_right/DactylSplitBle.h`)

Legen Sie diese Elemente an. Jedes Element bekommt Tests in `firmware/tests/test_split_ble.cpp`.

1. UUID-Strings aus Abschnitt 2.1 als `#define`.
2. `static const uint8_t SPLIT_MASTER_BT_ADDR[6]` und `SPLIT_LEFT_BT_ADDR[6]` mit den Werten aus Phase 1.
   - Test: Jede BT-Adresse ist die passende `SPLIT_*_MAC` + 2 im letzten Byte.
3. Link-Zustand:

   ```cpp
   struct SplitBleLink {
     bool connected;   // GAP-Verbindung steht
     bool encrypted;   // ESP_GAP_BLE_AUTH_CMPL_EVT mit success
     bool subscribed;  // CCCD von L2M auf Notify gesetzt (nur links relevant)
     uint16_t connId;
   };
   inline void splitBleLinkReset(SplitBleLink &l);
   inline bool splitBleLinkUsable(const SplitBleLink &l, bool needSubscribe);
   ```

   - Tests: Nur `connected && encrypted` (und `subscribed`, wenn verlangt) ergibt `true`. Ein Reset löscht alles.
4. Ergebnis eines Notify in das Format der Sendewarteschlange umsetzen:

   ```cpp
   enum SplitBleSendStatus : uint8_t { SPLIT_BLE_SENT, SPLIT_BLE_NO_CLIENT, SPLIT_BLE_CONGESTED, SPLIT_BLE_ERROR };
   inline bool splitBleSendOk(SplitBleSendStatus s) { return s == SPLIT_BLE_SENT; }
   ```

5. Slave-Latenz der Split-Verbindung:

   ```cpp
   #define SPLIT_BLE_CONN_INT          12   // 15 ms (12 * 1.25 ms), min = max
   #define SPLIT_BLE_LATENCY_ACTIVE    0
   #define SPLIT_BLE_LATENCY_STANDBY   10   // links darf bis 165 ms schweigen
   #define SPLIT_BLE_SUPERVISION_10MS  200  // 2 s, passt zu SPLIT_LINK_DOWN_MS
   inline uint16_t splitBleLatencyFor(bool standby);
   ```

   - Test: Die Supervision-Zeit erfüllt die BLE-Regel `timeout > (1 + latency) * interval * 2` für beide Latenzen.

6. Tragen Sie `test_split_ble.cpp` in `firmware/tests/run_tests.sh` ein (eigenes Binary, wie `test_split_hid`).

#### 3.2 Glue-Code links (`firmware/dactyl_left/DactylSplitBlePeripheral.h`)

1. Initialisieren Sie BLE mit `BLEDevice::init("Dactyl Split L")`.
2. Setzen Sie die Sicherheit wie am Master: `ESP_IO_CAP_NONE`, Bonding, Secure Connections (`setAuthenticationMode(true, false, true)`).
3. Legen Sie Service und Characteristics nach Abschnitt 2.1 an:
   - `L2M`: `PROPERTY_NOTIFY | PROPERTY_READ`, Zugriff `ESP_GATT_PERM_READ_ENCRYPTED`, mit `BLE2902`.
   - `M2L`: `PROPERTY_WRITE_NR`, Zugriff `ESP_GATT_PERM_WRITE_ENCRYPTED`.
4. `M2L::onWrite`: Rufen Sie `splitOnPacketFromMaster(data, len)` auf. Prüfen Sie vorher, dass die Verbindung `encrypted` ist.
5. `L2M::onStatus`: Setzen Sie `SUCCESS_NOTIFY` auf `splitOnSendResult(true)`, jeden anderen Status auf `splitOnSendResult(false)`.
6. Advertising:
   - Ohne Bonding: offen, Intervall 20–30 ms, nur der Split-Service im Advertising.
   - Mit Bonding: Whitelist mit der Identitätsadresse des gebondeten Masters (`esp_ble_get_bond_device_list`, `esp_ble_gap_update_whitelist`). Filter `ADV_FILTER_ALLOW_SCAN_ANY_CON_WLST`.
   - In den ersten 30 s nach Start oder Verbindungsverlust: 20–30 ms. Danach: 100–150 ms.
   - Kein `setAppearance(HID_KEYBOARD)`, kein HID-Service.
7. TX-Leistung: `ESP_PWR_LVL_N0` (wie `BLE_HID_TX_POWER`).
8. `splitSendToMaster()` mit `SPLIT_TRANSPORT_BLE`: Ist der Link nicht nutzbar, geben Sie `false` zurück. Sonst `setValue` + `notify()`. Das Ergebnis kommt asynchron über `onStatus`. Die Sendewarteschlange (`queueMarkSent`, `callbackSeq`) wartet darauf wie bei ESP-NOW.
9. `splitTransportBegin()` mit `SPLIT_TRANSPORT_BLE`: Kein `WiFi.mode`, kein `esp_now_*`. Nur der Peripheral-Start.
10. Umschließen Sie jeden ESP-NOW- und Wi-Fi-Code in `dactyl_left.ino` mit `#if SPLIT_TRANSPORT == SPLIT_TRANSPORT_ESPNOW`. Das gilt auch für `applyLeftWakeWindow`, `restartEspNow` und `#include <WiFi.h>`.

> [!WARNING]
> Der Config Mode der linken Hälfte startet einen eigenen BLE-Server (`DactylConfigBle.h`) nach einem Neustart. Starten Sie den Split-Peripheral im Config Mode nicht. Prüfen Sie `isConfigMode` vor `splitTransportBegin()`.

**Abnahme:**

- [ ] Alle Prüfungen aus Abschnitt 3 laufen grün, auch der Build mit `-DSPLIT_TRANSPORT=2` (links).
- [ ] Der Standard-Build links ist byte-gleich im Verhalten: Phase-2-Hardwaretest besteht.
- [ ] Mit `-DSPLIT_TRANSPORT=2`: Ein Smartphone mit „nRF Connect“ sieht den Split-Service, aber keinen HID-Service. Ohne Bonding lehnt die linke Hälfte das Lesen von `L2M` ab.

---

### Phase 4: BLE-Central auf der rechten Hälfte

**Ziel:** Der Master verbindet sich mit `SPLIT_TRANSPORT=2` zur linken Hälfte und verarbeitet ihre Pakete.
**Branch:** `feat/split-ble-central`
**Firmware-Version:** nicht ändern.

#### 4.1 Reine Logik (Ergänzung in `DactylSplitBle.h`)

1. Reconnect-Plan:

   ```cpp
   struct SplitBleReconnect { unsigned long lostAtMs; unsigned long nextTryMs; bool everConnected; };
   // Liefert true, wenn jetzt ein neuer esp_ble_gattc_enh_open fällig ist
   inline bool splitBleReconnectDue(SplitBleReconnect &r, unsigned long now, bool openPending);
   // Scan-Fenster des Verbindungsaufbaus: schnell in den ersten 30 s nach Verlust, danach sparsam
   inline void splitBleScanParams(const SplitBleReconnect &r, unsigned long now, uint16_t &interval, uint16_t &window);
   ```

   - Schnell: Intervall 48 (30 ms), Fenster 48 (30 ms).
   - Sparsam: Intervall 480 (300 ms), Fenster 48 (30 ms).
   - Tests: Grenzen bei 30 s, kein neuer Versuch bei `openPending`, `millis()`-Überlauf.

#### 4.2 Glue-Code rechts (`firmware/dactyl_right/DactylSplitBleCentral.h`)

1. Registrieren Sie eine eigene GATTC-App: `esp_ble_gattc_app_register(SPLIT_BLE_GATTC_APP_ID)`. Empfangen Sie die Events über `BLEDevice::setCustomGattcHandler`.
   - Prüfen Sie zuerst, dass `DactylBleComposite.h` keinen eigenen GATTC-Handler setzt (`rg -n "setCustomGattcHandler" firmware`).
2. GAP-Events kommen heute schon in `DactylBleComposite::onGapEvent` an (nur ein Custom-GAP-Handler erlaubt). Leiten Sie dort `ESP_GAP_BLE_AUTH_CMPL_EVT` für die Adresse `SPLIT_LEFT_BT_ADDR` an den Central weiter. Fügen Sie keinen zweiten `setCustomGapHandler()` ein.
3. Verbindungsaufbau mit `esp_ble_gattc_enh_open()`:
   - Ziel: `SPLIT_LEFT_BT_ADDR`, Adressart nach Phase-1-Befund.
   - Eigene Adresse: `BLE_ADDR_TYPE_PUBLIC` (E5).
   - Scan-Parameter aus `splitBleScanParams()`.
   - Verbindungsparameter: Intervall `SPLIT_BLE_CONN_INT` (min = max), Latenz `SPLIT_BLE_LATENCY_ACTIVE`, Supervision `SPLIT_BLE_SUPERVISION_10MS`.
4. Nach `ESP_GATTC_OPEN_EVT`: Rufen Sie `esp_ble_set_encryption(addr, ESP_BLE_SEC_ENCRYPT_NO_MITM)` auf.
5. Nach erfolgreicher Verschlüsselung: Service suchen (`esp_ble_gattc_search_service`), Handles von `L2M` und `M2L` lesen, Notify für `L2M` anmelden (`esp_ble_gattc_register_for_notify` und CCCD schreiben).
6. `ESP_GATTC_NOTIFY_EVT`: Rufen Sie `splitOnPacketFromLeft(data, len, ...)` auf. Übergeben Sie als Absender `SPLIT_LEFT_MAC`, weil `parseSplitHidPacket()` die MAC prüft und unverändert bleibt (E3). Akzeptieren Sie das Paket nur von der `connId` des Split-Links.
7. RSSI: Lesen Sie den Wert alle 5 s mit `esp_ble_gap_read_rssi(SPLIT_LEFT_BT_ADDR)`. Leiten Sie das Ergebnis an `splitNoteRssi()` weiter. Nutzen Sie dafür den Weg aus `DactylBleRssi.h`.
8. `splitSendToLeft()` mit `SPLIT_TRANSPORT_BLE`: `esp_ble_gattc_write_char(..., ESP_GATT_WRITE_TYPE_NO_RSP, ESP_GATT_AUTH_REQ_NONE)`. Geben Sie `false` zurück, wenn der Link nicht nutzbar ist oder der Aufruf scheitert.
9. `ESP_GATTC_DISCONNECT_EVT`: `splitBleLinkReset()`, Reconnect-Plan starten. Die bestehende Logik `SPLIT_LINK_TIMEOUT_MS` (Freigabe gehaltener linker Tasten) bleibt unverändert.
10. Rufen Sie `splitBleReconnectDue()` in `loop()` auf. Starten Sie `esp_ble_gattc_enh_open()` nur dann.
11. Umschließen Sie jeden ESP-NOW- und Wi-Fi-Code in `dactyl_right.ino` mit `#if SPLIT_TRANSPORT == SPLIT_TRANSPORT_ESPNOW`.

> [!CAUTION]
> Der Code für Host-Slots und das Zurücksetzen der Kopplung darf das Bonding mit `SPLIT_LEFT_BT_ADDR` nicht löschen. Prüfen Sie jeden Aufruf von `esp_ble_remove_bond_device` und jede NVS-Löschung von Bonding-Daten. Fügen Sie einen Schutz hinzu, falls nötig.

**Abnahme:**

- [ ] Alle Prüfungen aus Abschnitt 3 laufen grün, auch beide Builds mit `-DSPLIT_TRANSPORT=2`.
- [ ] Hardware mit BLE auf beiden Hälften:
  - [ ] Der Mac zeigt in den Bluetooth-Einstellungen nur eine Tastatur.
  - [ ] Linke Tasten kommen am Mac an.
  - [ ] `MO_1` rechts + Taste links liefert die Taste von Ebene 1.
  - [ ] `MO_n` links + Taste rechts liefert die Taste von Ebene n.
  - [ ] Cross-Half-Combo, Double-Tap und Mod-Tap über beide Hälften funktionieren.
  - [ ] Linke Hälfte aus und wieder an: Der Master verbindet sich ohne neue Kopplung.
  - [ ] Host-Slot wechseln: Die Split-Verbindung bleibt gebondet.

---

### Phase 5: Stromsparen und Link-Status

**Ziel:** Die Stromsparfunktionen arbeiten mit dem BLE-Transport.
**Branch:** `feat/split-ble-power`
**Firmware-Version:** nicht ändern.

1. **CPU-Takt links:** Setzen Sie mit `SPLIT_TRANSPORT_BLE` `setCpuFrequencyMhz(80)` in `setup()` vor `BLEDevice::init`. Ohne Wi-Fi gilt das Verbot aus `AGENTS.md` nicht. Ändern Sie den Takt danach nicht mehr.
2. **CPU-Takt rechts:** Setzen Sie mit `SPLIT_TRANSPORT_BLE` den Takt dauerhaft auf 80 MHz. Entfernen Sie den Wechsel 240/80 MHz in `enterStandby()`/`exitStandby()` nur für diesen Build. Prüfen Sie `loop_max_us` mit `GET_DIAG` vor und nach der Änderung. `loop_max_us` muss unter 1000 µs bleiben.
3. **Slave-Latenz:** Die linke Hälfte fordert in `enterStandby()` `splitBleLatencyFor(true)` an (`esp_ble_gap_update_conn_params`). In `exitStandby()` fordert sie `splitBleLatencyFor(false)` an. Intervall und Supervision bleiben gleich (E8).
4. **Wake Window:** Entfernen Sie für den BLE-Build jeden Aufruf von `applySplitWakeWindow` und `applyLeftWakeWindow`. Die Funktionen bleiben für den ESP-NOW-Build.
5. **Link-Status links:** `DactylSplitKeyboard::isConnected()` bleibt bei der heutigen Regel (erfolgreicher Versand in `SPLIT_LINK_DOWN_MS`). Der Heartbeat jede Sekunde bleibt. Ein Disconnect setzt den Link sofort auf „nicht verbunden“.
6. **Deep Sleep:** Prüfen Sie `enterDeepSleep()` auf beiden Hälften. Trennen Sie die Split-Verbindung vor `esp_deep_sleep_start()` nicht extra. Der Master sendet `SPLIT_OP_SLEEP` wie heute über `splitSendToLeft()`.
7. **Aufwachen links:** Puffern Sie die Taste, die die linke Hälfte weckt, bis der Link nutzbar ist (höchstens 2 s). Vergleichen Sie das Verhalten mit dem Befund aus Phase 0. Das Verhalten darf nicht schlechter sein.
8. **Diagnose:** `GET_DIAG` links meldet `tx_fail`, `tx_retry` und `tx_ok` weiter. Die Werte kommen jetzt aus `splitOnSendResult`.

**Abnahme:**

- [ ] Alle Prüfungen aus Abschnitt 3 laufen grün.
- [ ] Standby und Deep Sleep funktionieren auf beiden Hälften mit BLE.
- [ ] `SPLIT_LINK` und `left_link` in `DEVICE_INFO` zeigen korrekte Werte.
- [ ] Strommessung wie Phase 0. Tragen Sie die Werte in Abschnitt 6 ein.

---

### Phase 6: Hardware-Abnahme

**Ziel:** Der BLE-Build ist im Alltag mindestens so gut wie ESP-NOW.
**Ausführung:** Benutzer mit Unterstützung des Agenten. Kein Merge.

1. Flashen Sie beide Hälften mit dem BLE-Build. Benutzen Sie dafür einen lokalen Patch, der `SPLIT_TRANSPORT` in `DactylSplitTransport.h` auf `SPLIT_TRANSPORT_BLE` setzt. Committen Sie diesen Patch nicht.
2. Benutzen Sie die Tastatur 3 Arbeitstage.
3. Prüfen Sie diese Punkte:
   - [ ] Keine verlorenen oder hängenden Tasten.
   - [ ] Kein spürbarer Unterschied der Latenz links und rechts.
   - [ ] Nach Deep Sleep kommt die Verbindung ohne Eingriff zurück.
   - [ ] Akkustand nach 3 Tagen im erwarteten Bereich (Abschnitt 1.3).
4. Tragen Sie die Befunde in Abschnitt 6 ein.

**Abnahme:** Der Benutzer bestätigt die Umstellung schriftlich.

---

### Phase 7: BLE als Standard

**Ziel:** BLE ist der Standard-Transport.
**Branch:** `feat/split-ble-default`
**Firmware-Version:** `DACTYL_FW_VERSION` um 1 erhöhen.

1. Setzen Sie den Standard in `DactylSplitTransport.h` auf `SPLIT_TRANSPORT_BLE`.
2. Passen Sie `.github/workflows/tests.yml` an: Kompilieren Sie zusätzlich beide Hälften mit `-DSPLIT_TRANSPORT=1`, solange ESP-NOW existiert.
3. Aktualisieren Sie die Dokumentation:
   - `AGENTS.md`: „Split HID protocol“ (Transport), „ESP-NOW encryption“, „Config mode, NVS, power“, „Left Half Firmware“ (Architektur).
   - `FEATURES.md`: Abschnitte „Split HID protocol“, „Config mode, NVS, power“, „Split link status“, „ESP-NOW encryption“. Fügen Sie einen Abschnitt „BLE split link“ hinzu.
   - `README.md`, falls dort ESP-NOW erwähnt ist (`rg -n -i "esp-now|espnow" README.md`).
4. Flashen Sie beide Hälften mit `npm run flash -- both`.

**Abnahme:**

- [ ] Alle Prüfungen aus Abschnitt 3 laufen grün.
- [ ] Die App zeigt keine `#fwMismatchPill`.
- [ ] Phase-4-Hardwaretests bestehen mit dem Standard-Build.

---

### Phase 8: ESP-NOW entfernen

**Ziel:** Weniger Code, kleinere Firmware.
**Branch:** `refactor/remove-espnow`
**Voraussetzung:** Phase 7 läuft mindestens 2 Wochen ohne Fehler.
**Firmware-Version:** `DACTYL_FW_VERSION` um 1 erhöhen.

1. Entfernen Sie jeden `#if SPLIT_TRANSPORT == SPLIT_TRANSPORT_ESPNOW`-Block und `DactylSplitTransport.h`.
2. Entfernen Sie `SPLIT_ESPNOW_*`, `splitWakeWindow*`, `restartEspNow`, `espNowRestartAllowed`, `espNowBootRetryAllowed` und ihre Tests.
3. Entfernen Sie PMK und LMK aus `DactylSplitCrypto.h`. Behalten Sie den SipHash-Schlüssel (`splitAuthKey()`) und `DactylSplitKey.h`.
4. Passen Sie `scripts/generate-split-key.sh` an, falls es PMK/LMK erzeugt. Der SipHash-Schlüssel bleibt.
5. Benennen Sie `ESPNOW_MAX_RETRIES` in `SPLIT_MAX_RETRIES` um. Passen Sie alle Stellen und Tests an.
6. Entfernen Sie die zusätzlichen CI-Builds aus Phase 7.
7. Aktualisieren Sie `AGENTS.md` und `FEATURES.md`. Entfernen Sie den Abschnitt „ESP-NOW encryption“.

**Abnahme:**

- [ ] Alle Prüfungen aus Abschnitt 3 laufen grün.
- [ ] `rg -n -i "esp_now|espnow|esp-now" firmware AGENTS.md FEATURES.md` findet nur historische Hinweise.
- [ ] Die Firmware beider Hälften ist kleiner als vor Phase 8 (`check-firmware-size.py`).

---

## 5. Risiken

| Risiko | Wirkung | Gegenmaßnahme |
|---|---|---|
| Bluedroid kollidiert bei zwei Verbindungen (Mac + links) | Abbrüche, höhere Latenz | Phase 1 prüft das. Gleiche Intervalle (15 ms) wählen. |
| Host-Slot ändert die eigene Adresse des Masters | Bonding mit links bricht | E5: öffentliche Adresse für die Split-Verbindung. Phase 1 und 4 prüfen das. |
| Ein Reset der Mac-Kopplung löscht auch das Split-Bonding | Linke Hälfte verbindet nicht mehr | Schutz in Phase 4 (CAUTION-Hinweis). |
| Taste beim Aufwachen geht verloren | Erster Tastendruck fehlt | Phase 5, Schritt 7. |
| Layer-Race (`MO_1` rechts, Taste links unter 15 ms) | Taste von Ebene 0 | Latenz aktiv 0. Messung in Phase 6. |
| Just Works ist beim ersten Koppeln anfällig für aktiven MITM | Mitlesen der Tasten | Gleiches Niveau wie die Mac-Verbindung. Erstes Koppeln an einem ruhigen Ort. SipHash schützt weiter vor eingeschleusten Paketen. |
| Firmware passt nicht in `min_spiffs` während Phase 3–7 | Build bricht | Wi-Fi-Code ist im BLE-Build per `#if` ausgeschlossen. `check-firmware-size.py` prüft das. |

---

## 6. Messwerte und Befunde

Tragen Sie die Werte hier ein. Notieren Sie Datum, Firmware-Version und Messgerät.

| Phase | Hälfte | aktiv tippen | aktiv ohne Taste | Standby | Deep Sleep | Latenz links → Mac | Datum / FW / Gerät |
|---|---|---|---|---|---|---|---|
| 0 | rechts | | | | | — | |
| 0 | links | | | | | | |
| 1 | rechts | | | — | — | — | |
| 1 | links | | | — | — | | |
| 5 | rechts | | | | | — | |
| 5 | links | | | | | | |

### Befunde

- Phase 0: …
- Phase 1: BT-Adressen Master/links: …, eigene Adresse des Masters bei Host-Slot 2: …
- Phase 6: …
