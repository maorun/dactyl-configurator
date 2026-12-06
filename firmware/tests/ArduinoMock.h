#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <algorithm>
#include <sstream>
#include <cctype>

// Basic Arduino Types & Constants
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

typedef uint8_t byte;
typedef bool boolean;
typedef void* SemaphoreHandle_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(ms) (ms)

inline SemaphoreHandle_t xSemaphoreCreateMutex() { return (void*)1; }
static bool _mock_mutex_busy = false;
inline int xSemaphoreTake(SemaphoreHandle_t, uint32_t) { return _mock_mutex_busy ? pdFALSE : pdTRUE; }
inline void xSemaphoreGive(SemaphoreHandle_t) {}

// Mock Time
static unsigned long _mock_millis = 1000;
inline unsigned long millis() { return _mock_millis; }
inline void advanceMillis(unsigned long ms) { _mock_millis += ms; }
inline void setMillis(unsigned long ms) { _mock_millis = ms; }
inline void delay(unsigned long ms) { _mock_millis += ms; }
inline void delayMicroseconds(unsigned int) {}

// Mock GPIO
static uint8_t _mock_pin_mode[40] = {0};
static uint8_t _mock_pin_state[40] = {HIGH};
inline void pinMode(uint8_t pin, uint8_t mode) { if (pin < 40) _mock_pin_mode[pin] = mode; }
inline void digitalWrite(uint8_t pin, uint8_t val) { if (pin < 40) _mock_pin_state[pin] = val; }
inline int digitalRead(uint8_t pin) { return (pin < 40) ? _mock_pin_state[pin] : HIGH; }

// Arduino String Class Mock
class String {
private:
  std::string s;
public:
  String() : s("") {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& str) : s(str) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned int v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  String(char c) : s(1, c) {}

  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.length(); }
  bool startsWith(const String& prefix) const {
    if (prefix.s.length() > s.length()) return false;
    return s.compare(0, prefix.s.length(), prefix.s) == 0;
  }
  bool endsWith(const String& suffix) const {
    if (suffix.s.length() > s.length()) return false;
    return s.compare(s.length() - suffix.s.length(), suffix.s.length(), suffix.s) == 0;
  }
  int indexOf(char ch, size_t fromIndex = 0) const {
    size_t pos = s.find(ch, fromIndex);
    return (pos == std::string::npos) ? -1 : (int)pos;
  }
  String substring(size_t from, size_t to = std::string::npos) const {
    if (from >= s.length()) return String("");
    if (to == std::string::npos) return String(s.substr(from));
    return String(s.substr(from, to - from));
  }
  void trim() {
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) { s = ""; return; }
    size_t last = s.find_last_not_of(" \t\r\n");
    s = s.substr(first, (last - first + 1));
  }
  void replace(const String& from, const String& to) {
    if (from.s.empty()) return;
    size_t pos = 0;
    while ((pos = s.find(from.s, pos)) != std::string::npos) {
      s.replace(pos, from.s.length(), to.s);
      pos += to.s.length();
    }
  }
  int toInt() const {
    try { return std::stoi(s); } catch (...) { return 0; }
  }
  char charAt(size_t idx) const { return (idx < s.length()) ? s[idx] : 0; }

  bool operator==(const String& o) const { return s == o.s; }
  bool operator!=(const String& o) const { return s != o.s; }
  String operator+(const String& o) const { return String(s + o.s); }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  bool operator<(const String& o) const { return s < o.s; }
};

inline String operator+(const char* a, const String& b) { return String(a) + b; }

// Mock Serial
class MockSerial {
public:
  std::vector<std::string> outputLines;
  std::string rxBuffer;

  void begin(unsigned long) {}
  void setRxBufferSize(size_t) {}
  void flush() {}

  void print(const String& s) { outputLines.push_back(s.c_str()); }
  void println(const String& s = "") { outputLines.push_back(s.c_str()); }
  void println(const char* s) { outputLines.push_back(s ? s : ""); }

  void printf(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    outputLines.push_back(buf);
  }

  int available() { return (int)rxBuffer.length(); }
  int read() {
    if (rxBuffer.empty()) return -1;
    char c = rxBuffer[0];
    rxBuffer.erase(0, 1);
    return (uint8_t)c;
  }
  void feed(const std::string& input) { rxBuffer += input; }
  void clear() { outputLines.clear(); rxBuffer.clear(); }
};
static MockSerial Serial;

// Mock Preferences (NVS)
class Preferences {
public:
  static std::map<std::string, std::string> strStore;
  static std::map<std::string, uint32_t> uintStore;
  static std::map<std::string, std::vector<uint8_t>> bytesStore;
  static bool failWrites; // Simuliert volle/defekte NVS-Partition
  static std::string failUIntKey;  // Simuliert einen fehlschlagenden putUInt für genau diesen Key
  static std::string failUCharKey; // Simuliert einen fehlschlagenden putUChar für genau diesen Key
  static std::string failRemoveKey; // Simuliert ein fehlschlagendes remove für genau diesen Key
  static std::string failBytesKey; // Simuliert einen fehlschlagenden putBytes für genau diesen Key
  static std::string failBytesKeyOnce; // Wie failBytesKey, aber nur der erste Aufruf schlägt fehl

  bool begin(const char*, bool) { return true; }
  void end() {}
  bool clear() {
    if (failWrites) return false;
    strStore.clear();
    uintStore.clear();
    bytesStore.clear();
    return true;
  }
  bool remove(const char* key) {
    if (failRemoveKey == key) return false;
    strStore.erase(key); uintStore.erase(key); bytesStore.erase(key);
    return true;
  }

  bool isKey(const char* key) {
    if (!key) return false;
    std::string k(key);
    return (strStore.count(k) > 0 || uintStore.count(k) > 0 || bytesStore.count(k) > 0);
  }

  size_t putString(const char* key, String val) { if (failWrites) return 0; strStore[key] = val.c_str(); return val.length(); }
  String getString(const char* key, String def = "") {
    if (strStore.count(key)) return String(strStore[key]);
    return def;
  }

  size_t putUInt(const char* key, uint32_t val) { if (failWrites || failUIntKey == key) return 0; uintStore[key] = val; return 4; }
  uint32_t getUInt(const char* key, uint32_t def = 0) {
    if (uintStore.count(key)) return uintStore[key];
    return def;
  }

  size_t putUChar(const char* key, uint8_t val) { if (failWrites || failUCharKey == key) return 0; uintStore[key] = val; return 1; }
  uint8_t getUChar(const char* key, uint8_t def = 0) {
    if (uintStore.count(key)) return (uint8_t)uintStore[key];
    return def;
  }

  size_t putUShort(const char* key, uint16_t val) { if (failWrites) return 0; uintStore[key] = val; return 2; }
  uint16_t getUShort(const char* key, uint16_t def = 0) {
    if (uintStore.count(key)) return (uint16_t)uintStore[key];
    return def;
  }

  size_t putBytes(const char* key, const void* buf, size_t len) {
    if (!failBytesKeyOnce.empty() && failBytesKeyOnce == key) { failBytesKeyOnce.clear(); return 0; }
    if (failWrites || failBytesKey == key) return 0;
    const uint8_t* p = (const uint8_t*)buf;
    bytesStore[key] = std::vector<uint8_t>(p, p + len);
    return len;
  }
  size_t getBytesLength(const char* key) {
    if (bytesStore.count(key)) return bytesStore[key].size();
    return 0;
  }
  size_t getBytes(const char* key, void* buf, size_t maxLen) {
    if (!bytesStore.count(key)) return 0;
    const auto& vec = bytesStore[key];
    size_t copyLen = std::min(maxLen, vec.size());
    memcpy(buf, vec.data(), copyLen);
    return copyLen;
  }
};
std::map<std::string, std::string> Preferences::strStore;
std::map<std::string, uint32_t> Preferences::uintStore;
std::map<std::string, std::vector<uint8_t>> Preferences::bytesStore;
bool Preferences::failWrites = false;
std::string Preferences::failUIntKey;
std::string Preferences::failBytesKey;
std::string Preferences::failBytesKeyOnce;
std::string Preferences::failRemoveKey;
std::string Preferences::failUCharKey;

// Werte wie im ESP-IDF (esp_system.h)
enum esp_reset_reason_t : int {  // fester Basistyp: Tests übergeben ungültige Werte (UBSan)
  ESP_RST_UNKNOWN = 0, ESP_RST_POWERON = 1, ESP_RST_EXT = 2, ESP_RST_SW = 3, ESP_RST_PANIC = 4,
  ESP_RST_INT_WDT = 5, ESP_RST_TASK_WDT = 6, ESP_RST_WDT = 7, ESP_RST_DEEPSLEEP = 8, ESP_RST_BROWNOUT = 9,
  ESP_RST_SDIO = 10, ESP_RST_USB = 11, ESP_RST_JTAG = 12, ESP_RST_EFUSE = 13, ESP_RST_PWR_GLITCH = 14,
  ESP_RST_CPU_LOCKUP = 15
};
// Diagnose (GET_DIAG): Laufzeit und Heap; Testwerte setzbar
static uint32_t _mock_heap_free = 123456, _mock_heap_min = 100000;
struct _MockEspClass {
  uint32_t getFreeHeap() { return _mock_heap_free; }
  uint32_t getMinFreeHeap() { return _mock_heap_min; }
};
static _MockEspClass ESP;
inline int64_t esp_timer_get_time() { return (int64_t)millis() * 1000; }

// Mock BLE
#define ESP_MAC_BT 2
#define ESP_MAC_BASE 0
typedef uint8_t esp_bd_addr_t[6];
inline void esp_read_mac(uint8_t* mac, int) {
  mac[0] = 0x2E; mac[1] = 0xBC; mac[2] = 0xBB;
  mac[3] = 0x81; mac[4] = 0x61; mac[5] = 0xA8;
}
inline int esp_ble_gap_set_rand_addr(esp_bd_addr_t) { return 0; }
inline int esp_ble_gap_set_device_name(const char*) { return 0; }

class BLECharacteristic {
public:
  std::string value;
  std::vector<std::string> notifications;
  // "CONFIG_LEFT:<s>" (Config-Mode-Countdown) folgt jeder OK-Antwort. Der Mock führt die Zeilen getrennt und lässt
  // value/notifications unberührt, damit die Prüfungen der Antworten den Countdown nicht sehen.
  std::vector<std::string> countdown;
  std::vector<std::string> order;  // jede Notification in der Reihenfolge des Sendens, auch CONFIG_LEFT
  std::string prevValue;
  void setValue(const char* v) { prevValue = value; value = v ? v : ""; }
  void setValue(const uint8_t* d, size_t len) { prevValue = value; value.assign((const char*)d, len); }
  void notify() {
    order.push_back(value);
    if (value.rfind("CONFIG_LEFT:", 0) == 0) { countdown.push_back(value); value = prevValue; return; }
    notifications.push_back(value);
  }
  const uint8_t* getData() const { return (const uint8_t*)value.data(); }
  size_t getLength() const { return value.size(); }
};

#define U_FLASH 0
class UpdateClass {
public:
  size_t _size = 0;
  size_t _written = 0;
  bool _inProgress = false;
  bool _aborted = false;
  bool _ended = false;
  bool failBegin = false;
  bool failWrite = false;
  bool failEnd = false;
  std::vector<uint8_t> writtenData;

  bool begin(size_t size, int /*cmd*/ = U_FLASH) {
    if (failBegin) return false;
    _size = size;
    _written = 0;
    _inProgress = true;
    _aborted = false;
    _ended = false;
    writtenData.clear();
    return true;
  }
  size_t write(const uint8_t *data, size_t len) {
    if (!_inProgress || failWrite) return 0;
    writtenData.insert(writtenData.end(), data, data + len);
    _written += len;
    return len;
  }
  bool end(bool /*evenIfRemaining*/ = false) {
    if (!_inProgress || failEnd) return false;
    _inProgress = false;
    _ended = true;
    return true;
  }
  void abort() {
    _inProgress = false;
    _aborted = true;
  }
  bool isFinished() const { return _ended; }
  bool hasError() const { return _aborted; }
  size_t size() const { return _size; }
  size_t progress() const { return _written; }
};
static UpdateClass Update;
inline int esp_ota_mark_app_valid_cancel_rollback() { return 0; }

// Report-IDs, Maus-Buttons & Report-Descriptor direkt aus der Firmware
// ("HIDTypes.h" wird zuerst im Testordner gefunden: Host-Ersatz ohne ESP32-Core)
#include "../dactyl_right/DactylHidDescriptor.h"

// Keycodes & Report-Typen direkt aus der Firmware (keine doppelte Pflege im Mock)
#include "../dactyl_right/DactylKeycodes.h"
#include "../dactyl_right/DactylDynamicMacro.h"
#include "../dactyl_right/DactylKeyLock.h"

// Media-Report als 16-Bit-Wert (Bitposition wie im Consumer-Report-Descriptor)
inline uint32_t mediaBits(const MediaKeyReport k) { return mediaReportBits(k); }

// BleKeyboard Mock
class BleKeyboard {
public:
  std::string name;
  std::string mfr;
  uint8_t batt;
  bool connected = true;
  std::vector<uint8_t> pressedKeys;
  std::vector<uint8_t> writtenKeys;
  std::vector<uint32_t> pressedMediaKeys;
  uint8_t mouseButtons = 0;
  std::vector<uint8_t> clickedMouseButtons;
  std::vector<int8_t> mouseScrolls;

  BleKeyboard(std::string n, std::string m, uint8_t b) : name(n), mfr(m), batt(b) {
    bleConnInitTracker(connTracker);
  }
  bool isConnected() { return connected; }
  BleConnParamTracker connTracker;
  std::vector<BleConnParams> connParamRequests;
  bool failConnUpdate = false;

  void connectPeer(const uint8_t* bda = nullptr) {
    connected = true;
    uint8_t defaultBda[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    const uint8_t* addr = bda ? bda : defaultBda;
    BleConnParams p;
    if (bleConnTrackConnect(connTracker, addr, p)) {
      connParamRequests.push_back(p);
      bleConnTrackResult(connTracker, p, !failConnUpdate);
    }
  }

  void disconnectPeer() {
    connected = false;
    bleConnTrackDisconnect(connTracker);
  }

  void setStandbyMode(bool standby) {
    BleConnParams p;
    if (bleConnTrackStandby(connTracker, standby, p)) {
      connParamRequests.push_back(p);
      bleConnTrackResult(connTracker, p, !failConnUpdate);
    }
  }
  std::vector<uint8_t> pressHistory; // jeder press() an den Host, wird von releaseAll() nicht geleert
  std::vector<int> keyEvents;        // +code = press, -code = release, in Aufrufreihenfolge
  // Wie SplitArbitratedKeyboard: der Master nimmt die Tastencodes für DM_REC auf (DactylDynamicMacro.h)
  DynamicMacro dynMacro;
  void press(uint8_t k) { dynMacro.noteDown(k); pressedKeys.push_back(k); pressHistory.push_back(k); keyEvents.push_back(k); }
  // Key lock wie SplitArbitratedKeyboard (DactylKeyLock.h): eine gesperrte Taste bleibt nach dem Loslassen gedrückt
  KeyLockState keyLock = {};
  void pressLockable(uint8_t k) {
    if (klOnPress(keyLock, k) == KL_PRESS_UNLOCK) { releaseNow(k); return; }
    press(k);
  }
  void mousePressLockable(uint8_t b) {
    uint8_t unlocked = 0;
    for (uint8_t bit = 0; bit < 3; bit++)
      if ((b & (1u << bit)) && klOnPress(keyLock, KEY_LOCK_MOUSE_BASE + bit) == KL_PRESS_UNLOCK) unlocked |= (uint8_t)(1u << bit);
    mouseButtons &= (uint8_t)~unlocked;
    if (b & ~unlocked) mouseButtons |= (uint8_t)(b & ~unlocked);
  }
  void keyLockArm() { klArm(keyLock); keyLockArms++; }
  int keyLockArms = 0;
  void keyLockReleaseAll() {
    for (int id = 0; id < KEY_LOCK_IDS; id++) {
      if (keyLock.slot[id] != KL_ON) continue;
      if (id >= KEY_LOCK_MOUSE_BASE) mouseButtons &= (uint8_t)~(1u << (id - KEY_LOCK_MOUSE_BASE));
      else releaseNow((uint8_t)id);
    }
    klReset(keyLock);
  }
  void releaseNow(uint8_t k) {
    dynMacro.noteUp(k);
    keyEvents.push_back(-(int)k);
    auto it = std::find(pressedKeys.begin(), pressedKeys.end(), k);
    if (it != pressedKeys.end()) pressedKeys.erase(it);
  }
  void release(uint8_t k) {
    if (klOnRelease(keyLock, k)) return;
    dynMacro.noteUp(k);
    keyEvents.push_back(-(int)k);
    auto it = std::find(pressedKeys.begin(), pressedKeys.end(), k);
    if (it != pressedKeys.end()) pressedKeys.erase(it);
  }
  std::vector<uint32_t> writtenMediaKeys;
  void press(const MediaKeyReport k) { pressedMediaKeys.push_back(mediaBits(k)); }
  void release(const MediaKeyReport k) {
    auto it = std::find(pressedMediaKeys.begin(), pressedMediaKeys.end(), mediaBits(k));
    if (it != pressedMediaKeys.end()) pressedMediaKeys.erase(it);
  }
  void write(uint8_t k) { writtenKeys.push_back(k); }
  void write(const MediaKeyReport k) { writtenMediaKeys.push_back(mediaBits(k)); }

  void mousePress(uint8_t btn) { mouseButtons |= btn; }
  void mouseRelease(uint8_t btn) {
    for (uint8_t bit = 0; bit < 3; bit++)
      if ((btn & (1u << bit)) && klOnRelease(keyLock, KEY_LOCK_MOUSE_BASE + bit)) btn &= (uint8_t)~(1u << bit);
    mouseButtons &= ~btn;
  }
  void mouseClick(uint8_t btn) { clickedMouseButtons.push_back(btn); }
  void mouseScroll(int8_t wheel) { mouseScrolls.push_back(wheel); }
  std::vector<int8_t> mousePans;
  void mousePan(int8_t pan) { mousePans.push_back(pan); }
  std::vector<std::pair<int8_t, int8_t>> mouseMoves;
  void mouseMove(int8_t x, int8_t y) { mouseMoves.push_back({x, y}); }

  void releaseAll() {
    klReset(keyLock);
    dynMacro.noteReleaseAll([](uint8_t) { return false; });
    pressedKeys.clear();
    pressedMediaKeys.clear();
    writtenMediaKeys.clear();
    mouseButtons = 0;
    clickedMouseButtons.clear();
    mouseScrolls.clear();
    mousePans.clear();
    mouseMoves.clear();
  }
  void setDisconnected() { connected = false; }

  // One-Shot-Modifier und Caps Word: der Master führt den Zustand; der Mock protokolliert nur die Aufrufe
  static constexpr int SENTENCE_CASE_EVENT = 1000000; // Satzanfang groß umschalten
  static constexpr int CLEAR_STATE_EVENT = 1000001;   // Clear-state key: alle Modi beenden
  std::vector<int> oneShotEvents; // +mask = press, -mask = release, 0 = Caps Word umschalten, SENTENCE_CASE_EVENT = Satzanfang groß umschalten
  void oneShotPress(uint8_t mask) { oneShotEvents.push_back(mask); }
  void oneShotRelease(uint8_t mask) { oneShotEvents.push_back(-(int)mask); }
  struct { bool capsWord = false; bool sentenceCase = false; } oneShot;  // Zustand für MODE_STATE
  void capsWordToggle() { oneShot.capsWord = !oneShot.capsWord; oneShotEvents.push_back(0); }
  void sentenceCaseToggle() { oneShot.sentenceCase = !oneShot.sentenceCase; oneShotEvents.push_back(SENTENCE_CASE_EVENT); }
  void clearState() { oneShot.capsWord = oneShot.sentenceCase = false; oneShotEvents.push_back(CLEAR_STATE_EVENT); }
};
