#pragma once
/*
 * DactylSplitLink.h — Link-Zustand der linken Hälfte: One-Shot-Layer, Mausgeschwindigkeit, gehaltene Eingaben, Repeat, Link-Meldung.
 *
 * Aus DactylSplitHid.h herausgelöst (Themenaufteilung). Nicht einzeln einbinden: die Sketches
 * und Tests binden DactylSplitHid.h ein. Verhalten und Drahtformat bleiben unverändert.
 */
#include "DactylSplitOps.h"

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
