#pragma once
/*
 * DactylSplitHid.h — ESP-NOW-Protokoll zwischen linker Hälfte (Sender) und rechter Hälfte (Master).
 *
 * Sammel-Include: beide Sketches und die Host-Tests binden nur diese Datei ein. Die Teile liegen nach Thema in
 * eigenen Headern (Reihenfolge = Abhängigkeit):
 *   DactylSplitOps.h     Ops, Ereignisformat, Paketprüfung, Layer-Abgleich
 *   DactylSplitAuth.h    Paket-Authentifizierung links -> Master
 *   DactylSplitLink.h    Link-Zustand, One-Shot-Layer, Mausgeschwindigkeit, Repeat, Link-Meldung
 *   DactylSplitArbiter.h HID-Senke, Ereignisausführung, gemeinsamer HID-Report (SplitArbitratedKeyboard)
 *   DactylSplitRx.h      Zurückhaltung (Doppel-Tipp, Mod-Tap), Empfangsring, splitProcessRx
 *
 * Keine Arduino- oder ESP-IDF-Abhängigkeit.
 */
#include "DactylSplitOps.h"
#include "DactylSplitAuth.h"
#include "DactylSplitLink.h"
#include "DactylSplitArbiter.h"
#include "DactylSplitRx.h"
