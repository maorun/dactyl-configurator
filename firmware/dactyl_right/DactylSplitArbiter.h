#pragma once
/*
 * DactylSplitArbiter.h — HID-Senke, Ereignisausführung, Link-Timeout und gemeinsamer HID-Report mit Besitz pro Hälfte.
 *
 * Aus DactylSplitHid.h herausgelöst (Themenaufteilung). Nicht einzeln einbinden: die Sketches
 * und Tests binden DactylSplitHid.h ein. Verhalten und Drahtformat bleiben unverändert.
 */
#include "DactylSplitOps.h"
#include "DactylSplitLink.h"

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
