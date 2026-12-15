#pragma once
/*
 * DactylSplitRx.h — Doppel-Tipp/Mod-Tap-Zurückhaltung, Empfangsring Wi-Fi-Task -> loop() und Empfangssteuerung.
 *
 * Aus DactylSplitHid.h herausgelöst (Themenaufteilung). Nicht einzeln einbinden: die Sketches
 * und Tests binden DactylSplitHid.h ein. Verhalten und Drahtformat bleiben unverändert.
 */
#include "DactylSplitOps.h"
#include "DactylSplitLink.h"
#include "DactylSplitArbiter.h"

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
