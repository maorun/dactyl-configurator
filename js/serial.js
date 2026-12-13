// =============================================================================
// WebSerial Communication (Re-engineered: No stream locking bugs!)
// =============================================================================

import * as Dactyl from "./dactyl.js";
import { clearPendingSync, configFor, forgetConfigCountdown, matrixTestFor, saveConfigToServer, setConfigCountdown, showToast, typingStatsFor, updateConfigModeUI } from "../app.js";
import { connectedSide, connectionState, rejectAllPendingAcks, resolveAcksForLine, resolveBleInfoWaiters, sendBleCommand } from "./ble.js";
import { buildSupportReport } from "./config-io.js";
import { SIDE_PROFILES } from "./config-limits.js";
import { isValidIndex, NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./config-model.js";
import { applyMatrixRaw, markMatrixKeyTested, parseConfigLeftLine, parseMatrixLine, parseMatrixRawLine, recordMatrixBounce, resetMatrixBounceState } from "./device-lines.js";
import { clampSetting, normalizeTriLayers, sanitizeCommandText } from "./key-model.js";
import { deviceNameFromInfo } from "./layout-diff.js";
import { recordKeyPress } from "./typing-stats.js";
import { abortDeviceSnapshotReadIfDisconnected, captureDeviceSnapshotLine, checkStaleLayout, deviceLoadSide, deviceSnapshotRead, hideStaleLayoutBanner } from "./config-sync.js";
import { feedComboStagger, forgetBleRssi, matrixRawState, noteBleRssi, renderMatrixRaw, stopComboStagger, stopMatrixRawTest } from "./diagnostics-ui.js";
import { applyTriLayersToInputs, feedKeyCapture, feedTimingAssistant, stopKeyCapture } from "./editor-events.js";
import { refreshFirmwareMarks, renderLayerButtons, renderMatrix, updateInspector, updateLayerNameInput } from "./editor.js";
import { onTypingStatsChanged } from "./heatmap.js";
import { DEFAULT_LAYER_NAMES, MATRIX_DATA_FIELDS, applyMatrixData } from "./keycodes.js";
import { renderLayoutLint } from "./layout-lint-ui.js";
import { pressedKeyRole, triggerVisualKeyPress, triggerVisualKeyRelease } from "./live-monitor.js";
import { stopMacroDebug } from "./macros-ui.js";
import { renderMatrixTest } from "./matrix-test.js";
import { practiceHandleKeyPress } from "./practice-ui.js";
import { activeLayerIndex, bleConfigChar, editSide, isAutoSyncing, isConfigModeActive, selectedKey, serialPort, serialSide, setActiveLayerIndex, setSerialPort, setSerialSide } from "./state.js";

let serialReader = null;
let serialReadPromise = null;
let keepReading = true;
// Bricht die GET_INFO-Wiederholung nach dem Öffnen des USB-Ports ab
let stopSerialInfoRetry = null;

function onSerialPortDisconnected(event) {
  if (serialPort && event && event.target === serialPort) {
    showToast("🔌 USB-Verbindung zum ESP32 getrennt.");
    disconnectSerial();
  }
}

let serialTransition = Promise.resolve();

// connectSerial/disconnectSerial laufen nacheinander, damit ein Verbinden nie in ein laufendes Trennen fällt
export function connectSerial(options = {}) {
  const run = () => connectSerialNow(options);
  serialTransition = serialTransition.then(run, run);
  return serialTransition;
}

export function disconnectSerial() {
  const run = () => disconnectSerialNow();
  serialTransition = serialTransition.then(run, run);
  return serialTransition;
}

async function connectSerialNow(options = {}) {
  if (!("serial" in navigator)) {
    alert("WebSerial wird von deinem Browser nicht unterstützt. Bitte benutze Google Chrome, Microsoft Edge, Arc oder Opera.");
    return;
  }
  if (serialPort) return; // bereits verbunden

  let port = null;
  let portAlreadyOpen = false;
  try {
    if (typeof navigator.serial.getPorts === "function") {
      const granted = await navigator.serial.getPorts();
      if (options.reuseGrantedPort) {
        port = granted[0] || null;
        if (!port) throw new Error("Kein bereits freigegebener USB-Port gefunden. Bitte manuell verbinden.");
      } else if (granted && granted.length > 0) {
        for (const candidate of granted) {
          try {
            await candidate.open({ baudRate: 115200 });
            port = candidate;
            portAlreadyOpen = true;
            break;
          } catch (_) {
            // Port nicht erreichbar; nächster Port oder requestPort()
          }
        }
      }
    }
    if (!port) {
      port = await navigator.serial.requestPort();
    }
    if (!portAlreadyOpen) {
      await port.open({ baudRate: 115200 });
    }
    // Erst nach erfolgreichem open() als aktive Verbindung übernehmen; Hälfte folgt aus DEVICE_INFO
    setSerialPort(port);
    setSerialSide(null);
    serialPort.addEventListener("disconnect", onSerialPortDisconnected);

    keepReading = true;
    updateConnectionUI(true, "ESP32 (USB 115200 Baud)");
    showToast("Erfolgreich mit ESP32 verbunden!");

    // Start read loop
    serialReadPromise = startSerialReadLoop(port);

    // Hälfte abfragen: das Öffnen startet das Board neu, eine einzelne Anfrage ginge dann verloren.
    // GET_INFO alle 500 ms wiederholen, bis DEVICE_INFO die Hälfte meldet (höchstens 5 s).
    if (stopSerialInfoRetry) stopSerialInfoRetry();
    setTimeout(() => {
      if (serialPort !== port) return;
      stopSerialInfoRetry = Dactyl.retryUntil(() => serialPort !== port || serialSide !== null,
        () => sendSerialCommand("GET_INFO"), 500, 5000);
    }, 300);

  } catch (err) {
    console.error("Serial connection error:", err && (err.message || err.toString()));
    if (port && port !== serialPort) {
      try { await port.close(); } catch (_) {}
    }
    setSerialPort(null);
    updateConnectionUI(false, "Verbindung fehlgeschlagen");
    showToast("Verbindung abgebrochen oder Fehler: " + (err && err.message ? err.message : err));
  }
}

async function disconnectSerialNow() {
  if (!serialPort && !serialReadPromise) return;
  stopKeyCapture();
  // Der Port ist hier noch offen: die Firmware bekommt TEST_MATRIX 0. Bei gezogenem Kabel schlägt das Senden still fehl.
  // Die Firmware erkennt den Verlust des USB-Hosts nicht selbst; der Test endet dann erst mit Schlaf, Config Mode oder Neustart.
  await stopMatrixRawTest(true);
  stopComboStagger();
  // Gehaltene Tasten des schrittweisen Makro-Tests loslassen, solange der Port noch offen ist
  // Höchstens 1 s warten: ein Schreibvorgang auf einen toten Port darf das Trennen nicht blockieren
  await Promise.race([stopMacroDebug(true), new Promise(resolve => setTimeout(resolve, 1000))]);
  keepReading = false;
  if (serialReader) {
    try {
      await serialReader.cancel();
    } catch(e) {}
  }
  if (serialReadPromise) {
    try {
      await serialReadPromise;
    } catch(e) {}
    serialReadPromise = null;
  }
  if (serialPort) {
    const port = serialPort;
    setSerialPort(null);
    port.removeEventListener("disconnect", onSerialPortDisconnected);
    try {
      await port.close();
    } catch(e) {
      console.warn("Serial close warning:", e);
    }
  }
  if (stopSerialInfoRetry) {
    stopSerialInfoRetry();
    stopSerialInfoRetry = null;
  }
  // Ein laufender BLE-Sync derselben Hälfte bleibt bestehen (js/side-routing.js)
  const scope = Dactyl.usbDisconnectAckScope({ ...connectionState(), serialUp: false });
  if (scope.reject) rejectAllPendingAcks("USB-Verbindung getrennt", scope.side);
  if (serialSide) hideStaleLayoutBanner(serialSide, true);
  setSerialSide(null);
  serialReader = null;
  forgetSplitLink();
  forgetHostLeds();
  forgetBleRssi();
  forgetDmRec();
  forgetModeState();
  abortDeviceSnapshotReadIfDisconnected();
  // Die USB-Hälfte meldet keine Restzeit mehr; ohne BLE-Konfig-Verbindung endet die Anzeige
  forgetConfigCountdown("usb");
  if (!bleConfigChar && isConfigModeActive) updateConfigModeUI(false, false);
  updateConnectionUI(false, "Nicht verbunden");
  showToast("ESP32 getrennt.");
}

function updateBatteryUI(battery, voltage) {
  // Akkumessung deaktiviert (LOLIN32 Lite besitzt keinen internen Spannungsteiler)
}

export function resetBatteryUI() {
  // Akkumessung deaktiviert
}

function updateConnectionUI(connected, text) {
  const btnConnect = document.getElementById("btnConnect");
  const btnRead = document.getElementById("btnReadConfig");
  const btnWrite = document.getElementById("btnWriteConfig");
  const btPill = document.getElementById("btStatusPill");
  const nameText = document.getElementById("btDeviceNameText");

  if (btnConnect) {
    btnConnect.innerHTML = connected
      ? `<span class="btn-icon">🔌</span> USB Verbunden (Trennen)`
      : `<span class="btn-icon">🔌</span> USB Live-Monitor`;
  }

  if (connected) {
    if (btPill) btPill.className = "bluetooth-status-pill connected";
    if (nameText) nameText.textContent = text || "ESP32 (USB)";
  } else if (!bleConfigChar) {
    if (btPill) btPill.className = "bluetooth-status-pill disconnected";
    if (nameText) nameText.textContent = "Nicht verbunden";
    resetBatteryUI();
  }

  const isOnline = connected || !!bleConfigChar;
  if (btnRead) btnRead.disabled = !isOnline;
  if (btnWrite) btnWrite.disabled = !isOnline;
}

// Serielle Schreibvorgänge werden serialisiert (nur ein Writer-Lock gleichzeitig). Rückgabe: true bei Erfolg.
let serialWriteQueue = Promise.resolve();
export function sendSerialCommand(cmd) {
  const run = async () => {
    if (!serialPort || !serialPort.writable) return false;
    let writer = null;
    try {
      writer = serialPort.writable.getWriter();
      await writer.write(new TextEncoder().encode(cmd + "\n"));
      return true;
    } catch (e) {
      console.warn("Failed to send command to ESP32:", cmd, e);
      return false;
    } finally {
      // Lock immer freigeben, sonst schlagen alle späteren Schreibvorgänge fehl
      if (writer) {
        try { writer.releaseLock(); } catch (_) {}
      }
    }
  };
  const p = serialWriteQueue.then(run, run);
  serialWriteQueue = p.then(() => {}, () => {});
  return p;
}

// Der Read-Loop ist an "seinen" Port gebunden: ein späteres connectSerial() kann ihn nicht wiederbeleben,
// und sein finally gibt nur den eigenen Reader frei.
async function startSerialReadLoop(port) {
  const decoder = new TextDecoder();
  let buffer = "";
  let reader = null;

  try {
    reader = port.readable.getReader();
    serialReader = reader;
    while (serialPort === port && keepReading) {
      const { value, done } = await reader.read();
      if (done) break;
      if (value) {
        buffer += decoder.decode(value, { stream: true });
        const lines = buffer.split("\n");
        buffer = lines.pop(); // unvollständige Zeile behalten
        for (const line of lines) {
          const trimmed = line.trim();
          if (trimmed) {
            console.log("[ESP32 SERIAL RECV]", trimmed);
            handleSerialLine(trimmed, serialSide, "usb");
          }
        }
      }
    }
  } catch (err) {
    if (keepReading && serialPort === port) {
      console.warn("Serial read loop error:", err);
    }
  } finally {
    if (reader) {
      try { reader.releaseLock(); } catch(e) {}
    }
    if (serialReader === reader) serialReader = null;
  }
}

// Firmwarestand beider Hälften (DEVICE_INFO.fw, left_fw, SPLIT_FW); abweichend: Hinweis "Beide Hälften flashen"
export const firmwareVersions = Dactyl.createFirmwareVersions();
export function updateFirmwareVersionUI() {
  // Neuer Firmware-Stand: Aktionen im Select und Layout-Prüfung (action-needs-flash) neu bewerten
  refreshFirmwareMarks();
  renderLayoutLint();
  const pill = document.getElementById("fwMismatchPill");
  if (!pill) return;
  const { mismatch, versions } = firmwareVersions.status();
  const label = v => (v === null ? "unbekannt" : v === 0 ? "ohne Versionsangabe" : `Version ${v}`);
  pill.hidden = !mismatch;
  pill.title = "Die Firmware der Hälften ist unterschiedlich. Flashe beide Hälften mit \"Auf Dactyl flashen\". " +
    Dactyl.SIDE_IDS.map(id => `${SIDE_PROFILES[id].label}: ${label(versions[id])}`).join(", ");
}

// Diagnose (GET_DIAG): letzter Stand je Hälfte, Panel "Diagnose" in index.html
const diagByRole = {};
const gitHashFresh = {}; // GIT_INFO seit dem letzten DEVICE_INFO der Hälfte eingetroffen (ältere Firmware sendet sie nie)
const gitHashByRole = {}; // Git-Kurzhash der Firmware je Hälfte (GIT_INFO), für Diagnosepanel und Bericht
const deviceInfoByRole = {}; // letzte DEVICE_INFO je Hälfte mit Empfangszeit, nur für den Diagnosebericht
function updateDiagUI() {
  const panel = document.getElementById("diagPanel");
  const list = document.getElementById("diagList");
  const summary = document.getElementById("diagSummary");
  if (!panel || !list || !summary) return;
  const sides = Dactyl.SIDE_IDS.filter(id => diagByRole[id]);
  if (!sides.length) return;
  const hashText = id => (gitHashByRole[id] ? `Firmware-Commit ${gitHashByRole[id]}, ` : "");
  list.textContent = "";
  for (const id of sides) {
    const view = Dactyl.describeDiag(diagByRole[id]);
    const li = document.createElement("li");
    li.textContent = `${SIDE_PROFILES[id].label}: ${hashText(id)}Reset-Grund ${view.reset}, Laufzeit ${view.uptime}, ` +
      `Heap frei ${view.heapFree} (Minimum ${view.heapMin}), längster loop() ${view.loopMax}` +
      (view.nvs ? `, NVS ${view.nvs}` : "") +
      (view.sendQueue ? `, Sendewarteschlange ${view.sendQueue}` : "") +
      (view.sendFailures ? `, Sendefehler ${view.sendFailures}` : "") +
      ` (Stand ${new Date(diagByRole[id].at).toLocaleTimeString()})`;
    if (view.abnormal) {
      const flag = document.createElement("span");
      flag.className = "diag-flag";
      flag.textContent = " Unerwarteter Neustart";
      li.appendChild(flag);
    }
    list.appendChild(li);
  }
  const sum = Dactyl.summarizeDiag(sides.map(id => diagByRole[id]));
  panel.classList.toggle("diag-abnormal", sum.abnormal);
  summary.textContent = sum.summary;
}
// Diagnosebericht als JSON-Datei (buildSupportReport, js/config-io.js): ohne Keymap, Makros und Tastendaten
export function saveSupportReport() {
  const devices = {};
  for (const id of Dactyl.SIDE_IDS) {
    if (deviceInfoByRole[id] || diagByRole[id] || gitHashByRole[id]) devices[id] = {
      info: deviceInfoByRole[id] && deviceInfoByRole[id].info, infoAt: deviceInfoByRole[id] && deviceInfoByRole[id].at,
      githash: gitHashByRole[id], diag: diagByRole[id], diagAt: diagByRole[id] && diagByRole[id].at
    };
  }
  if (!Object.keys(devices).length) {
    showToast("Noch keine Werte. Verbinde die Tastatur und frage die Diagnose ab.");
    return;
  }
  const report = buildSupportReport({ devices });
  const url = URL.createObjectURL(new Blob([JSON.stringify(report, null, 2)], { type: "application/json" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = `dactyl_diagnose_${new Date().toISOString().slice(0, 10)}.json`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
// Nach einem Flash meldet die Hälfte einen neuen Stand: den alten Hash verwerfen
export function forgetGitHash(side) {
  delete gitHashByRole[side];
  gitHashFresh[side] = false;
  updateDiagUI();
}
// Wartende Abfragen vor dem Sync (checkNvsHeadroom): Hälfte -> Auflösungsfunktionen
const diagWaiters = [];
// answered: true = DIAG-Zeile, false = ERR auf GET_DIAG (ältere Firmware, BLE im Tastaturmodus): die Abfrage endet sofort
function noteDiagArrived(side, answered = true) {
  for (let i = diagWaiters.length - 1; i >= 0; i--) {
    if (diagWaiters[i].side === side) diagWaiters.splice(i, 1)[0].resolve(answered);
  }
}
// Jede DIAG-Zeile der Hälfte zählt als Antwort, auch die einer Abfrage kurz zuvor (Knopf "Diagnose abfragen"); der Stand ist dann ebenfalls frisch.
// Fragt GET_DIAG der Hälfte ab und wartet auf die DIAG-Zeile. Rückgabe: true = Antwort, false = keine Antwort (Zeitgrenze, Fehler)
function requestDiagAndWait(side, timeoutMs = 1500) {
  return new Promise(resolve => {
    // requestDiag fragt die Hälfte der aktiven Verbindung: bei einer anderen Hälfte gäbe es nur die Zeitgrenze
    if (connectedSide() !== side) { resolve(false); return; }
    const waiter = { side, resolve };
    const timer = setTimeout(() => {
      const i = diagWaiters.indexOf(waiter);
      if (i !== -1) diagWaiters.splice(i, 1);
      resolve(false);
    }, timeoutMs);
    waiter.resolve = v => { clearTimeout(timer); resolve(v); };
    diagWaiters.push(waiter);
    const fail = () => { const i = diagWaiters.indexOf(waiter); if (i !== -1) { diagWaiters.splice(i, 1); waiter.resolve(false); } };
    // Eine Prüfung ist nur ein Hinweis: ein Fehler beim Senden (auch ein synchroner) beendet sie, nie den Sync
    try { requestDiag().then(sent => { if (sent === false) fail(); }, fail); } catch (_) { fail(); }
  });
}
// Vor dem Sync: meldet die Hälfte weniger als NVS_FREE_WARN_ENTRIES freie Einträge, erscheint eine Warnung (der Sync läuft weiter)
export async function checkNvsHeadroom(side) {
  let answered = false;
  try { answered = await requestDiagAndWait(side); } catch (_) { answered = false; }
  if (!answered) return null;
  const text = Dactyl.nvsFillWarning(diagByRole[side], SIDE_PROFILES[side].label);
  if (text) showToast(`⚠️ ${text}`, 10000);
  return text;   // der Aufrufer zeigt sie nach dem Sync erneut: die Erfolgsmeldung ersetzt den Toast
}
export function requestDiag() {
  const side = Dactyl.connectedSide(connectionState());
  const route = Dactyl.routeCommand(side, connectionState());
  if (route === "ble") return sendBleCommand("GET_DIAG");
  if (route === "usb") return sendSerialCommand("GET_DIAG");
  showToast("Keine Verbindung zur Tastatur.");
  return Promise.resolve(false);
}

// Funkverbindung zur Sender-Hälfte (SPLIT_LINK, DEVICE_INFO.left_link); nur der Master kennt sie
const splitLinkStatus = Dactyl.createSplitLinkStatus();
function updateSplitLinkUI() {
  const pill = document.getElementById("splitLinkPill");
  const text = document.getElementById("splitLinkText");
  if (!pill || !text) return;
  const senderSide = Dactyl.getSplitSenderSide();
  const view = senderSide
    ? Dactyl.describeSplitLink(splitLinkStatus.status(), SIDE_PROFILES[senderSide].label,
        ms => new Date(ms).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", second: "2-digit" }))
    : null;
  pill.hidden = !view;
  pill.classList.toggle("link-up", !!view && view.state === "up");
  pill.classList.toggle("link-down", !!view && view.state === "down");
  pill.classList.toggle("link-weak", !!view && view.weak === true);
  if (view) {
    text.textContent = view.text;
    pill.title = view.title;
  }
}
// Der Stand stammt nur aus USB zum Master (SPLIT_LINK und DEVICE_INFO.left_link; BLE liefert nur einen
// Schnappschuss und wird nicht übernommen). Endet diese Verbindung, zeigte der Stand "verbunden", obwohl
// niemand ihn aktualisiert: vergessen. Eine andere Verbindung (BLE, USB zur Sender-Hälfte) liefert ihn nie.
export function forgetSplitLink() {
  if (Dactyl.splitLinkStaysValid(connectionState())) return;
  splitLinkStatus.forget();
  updateSplitLinkUI();
}

// Aktiver BLE-Host-Slot (Zeile BLE_HOST:<n>): nur der Master meldet ihn; Firmware ohne Host-Slots meldet nichts
function updateBleHostUI(slot) {
  const pill = document.getElementById("bleHostPill");
  const text = document.getElementById("bleHostText");
  if (!pill || !text) return;
  const valid = Number.isInteger(slot) && slot >= 1 && slot <= 3;
  pill.hidden = !valid;
  if (valid) text.textContent = `Host ${slot}`;
}

// LED-Zustand des Hosts: Pill "Caps Lock" im Kopf, sichtbar nur bei aktivem Caps Lock.
// Der Stand stammt vom Master (HOST_LEDS, DEVICE_INFO.host_leds) und nur über USB; endet die Verbindung, gilt er nicht mehr.
let hostLedsState = null;
function noteHostLeds(leds) {
  if (!leds) return;
  hostLedsState = leds;
  updateHostLedsUI();
}
function updateHostLedsUI() {
  const pill = document.getElementById("capsLockPill");
  if (!pill) return;
  const view = Dactyl.describeHostLeds(hostLedsState);
  pill.hidden = !view.capsOn;
  pill.title = view.title;
}
// Aufnahmestand des dynamischen Makros (DM_REC:0|1): Pill "Makro REC", sichtbar nur während der Aufnahme.
// Die Zeile kommt nur vom Master und nur über USB; endet die Verbindung, gilt der Stand nicht mehr.
let dmRecording = false;
function noteDmRec(recording) {
  if (recording === undefined) return;
  dmRecording = recording;
  updateDmRecUI();
}
function updateDmRecUI() {
  const pill = document.getElementById("dmRecPill");
  if (pill) pill.hidden = !dmRecording;
}
export function forgetDmRec() {
  if (Dactyl.splitLinkStaysValid(connectionState())) return;
  dmRecording = false;
  updateDmRecUI();
}

// Aktive Modi des Masters (MODE_STATE): Pills im Kopf. Die Zeile kommt nur vom Master und nur über USB;
// endet die Verbindung, gelten die Modi nicht mehr.
let modeState = null;
function noteModeState(modes) {
  if (!modes) return;
  modeState = modes;
  updateModeStateUI();
}
function updateModeStateUI() {
  const box = document.getElementById("modeStatePills");
  if (!box) return;
  const active = Dactyl.describeModeState(modeState);
  box.hidden = active.length === 0;
  for (const el of box.querySelectorAll("[data-mode]")) {
    const m = active.find(a => a.key === el.dataset.mode);
    el.hidden = !m;
    if (m && el.dataset.mode === "ll") el.firstElementChild.textContent = m.label;
  }
}
export function forgetModeState() {
  if (Dactyl.splitLinkStaysValid(connectionState())) return;
  modeState = null;
  updateModeStateUI();
}

export function forgetHostLeds() {
  // Der Stand kommt nur über USB vom Master: er bleibt gültig, solange diese Verbindung besteht
  if (Dactyl.splitLinkStaysValid(connectionState())) return;
  hostLedsState = null;
  updateHostLedsUI();
  updateBleHostUI(null);
}

// Gedrückte SPLIT_KEY-Tasten; ein verlorenes Release löst die Taste nach Dactyl.SPLIT_KEY_STALE_MS
const splitKeyTracker = Dactyl.createSplitKeyTracker(id => {
  const [side, r, c] = id.split("_");
  triggerVisualKeyRelease(Number(r), Number(c), side);
});

// side: Hälfte, von der die Zeile kommt (BLE: aus dem Config-Namen, USB: aus DEVICE_INFO; null = noch unbekannt).
// Rechts ist der Standard, damit ältere Firmware ohne "side" weiter funktioniert.
export function handleSerialLine(line, side = null, transport = "ble") {
  if (!line) return;

  // Die Hälfte am USB-Port steht erst nach DEVICE_INFO fest: zuerst erkennen, dann die Zeile zuordnen
  if (line.startsWith("DEVICE_INFO:")) {
    try {
      const detected = Dactyl.sideFromDeviceInfo(JSON.parse(line.substring(12)));
      if (detected) {
        if (transport === "usb") {
          const firstDetection = serialSide === null;
          setSerialSide(detected);
          if (firstDetection) setTimeout(() => checkStaleLayout(detected), 500);
        }
        else resolveBleInfoWaiters(detected);
        side = detected;
      }
    } catch (_) {}
  }
  const lineSide = side || Dactyl.getMasterSide();
  const isEditSide = lineSide === editSide;
  const cfg = configFor(lineSide);

  // Neue Verbindung, Moduswechsel und Neustart der Tastatur: millis() beginnt neu, gemerkte Loslass-Zeiten des
  // Prell-Tests gelten nicht mehr (die gezählten Treffer bleiben)
  if (line.startsWith("DEVICE_INFO:") || line.startsWith("MODE:")) resetMatrixBounceState(matrixTestFor(lineSide));

  // Bestätigungen/Fehler zuerst an wartende Sync-Schritte weiterreichen
  resolveAcksForLine(line, side);
  // GET_CONFIG für den Layout-Diff: Gerätedaten nicht in die lokale Config übernehmen (js/config-sync.js).
  // Aufgelöste Hälfte übergeben: dieselbe, deren Config die Zeile sonst ändern würde.
  if (captureDeviceSnapshotLine(line, lineSide)) return;
  // Matrix-Test: ältere Firmware (ERR UNKNOWN), Bluetooth (ERR FORBIDDEN) oder ein Reset der Firmware beenden den Test
  if (line.startsWith("ERR UNKNOWN TEST_MATRIX") || line.startsWith("ERR FORBIDDEN TEST_MATRIX") ||
      (line === "MATRIX_TEST:OFF" && transport === "usb")) {
    if (matrixRawState.active) {
      matrixRawState.active = false;
      renderMatrixRaw();
      showToast(line === "MATRIX_TEST:OFF" ? "Matrix-Test von der Tastatur beendet." : "Die Firmware kennt den Matrix-Test nicht. Flashe beide Hälften (Firmware 52).");
    }
    return;
  }
  // Die Firmware hat die gehaltenen Tasten des schrittweisen Makro-Tests nach 30 s selbst losgelassen
  if (line === "DEBUG_MACRO_TIMEOUT") {
    stopMacroDebug(false, "Schrittweise testen beendet: die Firmware hat die gehaltenen Tasten nach 30 s losgelassen.");
    return;
  }
  if (line.startsWith("ERR ")) {
    console.warn("[ESP32 ERR]", line);
    // Die Firmware kennt GET_DIAG nicht oder lehnt es ab: der Sync wartet nicht auf eine DIAG-Zeile
    if (line.includes("GET_DIAG")) noteDiagArrived(lineSide, false);
    if (!isAutoSyncing) showToast(`⚠️ Tastatur meldet Fehler: ${line}`, 6000);
    return;
  }

  // 0. Konfig-Modus Status-Events
  if (line === "MODE:CONFIG" || line.startsWith("OK ENTER_CONFIG")) {
    updateConfigModeUI(true, isAutoSyncing);
    showToast("⚡ Tastatur ist jetzt im KONFIG-MODUS ('Dactyl Config')!");
    return;
  }
  if (line === "MODE:KEYBOARD" || line.startsWith("OK EXIT_CONFIG")) {
    updateConfigModeUI(false, false);
    showToast("⌨️ Tastaturmodus aktiv! Verbunden mit macOS.");
    return;
  }
  if (line.startsWith("CONFIG_LEFT:")) {
    const left = parseConfigLeftLine(line);
    if (left !== null && isConfigModeActive) setConfigCountdown(left, transport === "usb" ? "usb" : "ble");
    return;
  }
  if (line.startsWith("STATUS:")) {
    if (line.includes("ConfigMode=1")) {
      updateConfigModeUI(true, isAutoSyncing);
    } else if (line.includes("ConfigMode=0") && !bleConfigChar) {
      updateConfigModeUI(false, false);
    }
    return;
  }

  // 0. Aktiver BLE-Host-Slot ("BLE_HOST:<n>", nur vom Master, kommt vor DEVICE_INFO)
  if (line.startsWith("BLE_HOST:")) {
    updateBleHostUI(Number(line.substring(9)));
    return;
  }

  // 0b. Auto-Mouse-Einstellung ("AUTO_MOUSE:{aml,amt}", eigene Zeile: DEVICE_INFO hat kaum Reserve unter dem BLE-Limit)
  if (line.startsWith("AUTO_MOUSE:")) {
    try {
      const am = JSON.parse(line.substring(11));
      // Wie bei DEVICE_INFO: während "Vom ESP32 laden" bleiben Felder und Config unverändert
      const hold = (deviceLoadSide === lineSide) ||
        (!!deviceSnapshotRead && deviceSnapshotRead.withInfo && deviceSnapshotRead.side === lineSide);
      const target = hold ? null : cfg.settings;
      const setField = (id, v) => { if (!isEditSide || hold) return; const el = document.getElementById(id); if (el) el.value = String(v); };
      if (Number.isInteger(am.aml)) {
        const layer = clampSetting("autoMouseLayer", am.aml);
        setField("autoMouseLayerSelect", layer);
        if (target) target.autoMouseLayer = layer;
      }
      if (Number.isInteger(am.llt)) {
        const min = clampSetting("layerLockTimeoutMinutes", am.llt);
        setField("layerLockTimeoutInput", min);
        if (target) target.layerLockTimeoutMinutes = min;
      }
      if (Number.isInteger(am.dm)) {
        const mode = clampSetting("debounceMode", am.dm);
        setField("debounceModeSelect", mode);
        if (target) target.debounceMode = mode;
      }
      if (Number.isInteger(am.mms)) {
        const step = clampSetting("mouseMaxStep", am.mms);
        setField("mouseMaxStepInput", step);
        if (target) target.mouseMaxStep = step;
      }
      if (Number.isInteger(am.mac)) {
        const ms = clampSetting("mouseAccelMs", am.mac);
        setField("mouseAccelInput", ms);
        if (target) target.mouseAccelMs = ms;
      }
      if (Number.isInteger(am.amt)) {
        const ms = clampSetting("mouseTimeoutMs", am.amt);
        setField("mouseTimeoutInput", ms);
        if (target) target.mouseTimeoutMs = ms;
      }
    } catch (e) {
      console.warn("AUTO_MOUSE konnte nicht gelesen werden:", e);
    }
    return;
  }

  // 1. Device Info (Bluetooth Name, MAC, etc.)
  if (line.startsWith("DEVICE_INFO:")) {
    try {
      const info = JSON.parse(line.substring(12));
      const pill = document.getElementById("btStatusPill");
      const nameText = document.getElementById("btDeviceNameText");
      const statusText = document.getElementById("statusText");

      deviceInfoByRole[lineSide] = { info, at: Date.now() };
      // GIT_INFO kommt vor DEVICE_INFO: ohne frische Zeile (Firmware vor Stand 58) gilt ein früherer Hash nicht mehr
      if (!gitHashFresh[lineSide]) delete gitHashByRole[lineSide];
      gitHashFresh[lineSide] = false;
      firmwareVersions.noteDeviceInfo(lineSide, info);
      updateFirmwareVersionUI();
      // Nur USB hält den Stand aktuell (SPLIT_LINK); eine BLE-Momentaufnahme veraltete ohne Nachschub
      if (transport === "usb") {
        splitLinkStatus.noteDeviceInfo(lineSide, info);
        updateSplitLinkUI();
      }
      const devName = info.name || SIDE_PROFILES[lineSide].deviceName;
      const sideLabel = SIDE_PROFILES[lineSide].label;
      if (pill) {
        pill.classList.remove("disconnected");
        pill.classList.add("connected");
      }
      if (nameText) nameText.textContent = `${devName} (${sideLabel})`;
      if (statusText) statusText.textContent = `Verbunden: ${devName} (${sideLabel})`;
      // Felder zeigen immer die bearbeitete Hälfte: Werte der anderen Hälfte nur in deren Config übernehmen
      // "Vom ESP32 laden" (bis zum Schließen des Dialogs): die Einstellungen (Felder und Config) ändern sich erst nach der Bestätigung
      // Auch eine abgelaufene Abfrage hält die Einstellungen zurück, solange sie späte Zeilen verwirft (deviceSnapshotRead)
      const holdSettings = (deviceLoadSide === lineSide) ||
        (!!deviceSnapshotRead && deviceSnapshotRead.withInfo && deviceSnapshotRead.side === lineSide);
      const settingsTarget = holdSettings ? null : cfg.settings;
      const setInput = (id, v) => { if (!isEditSide || holdSettings) return; const el = document.getElementById(id); if (el) el.value = String(v); };

      if (info.config_mode !== undefined) {
        updateConfigModeUI(!!info.config_mode, isAutoSyncing);
      }
      if (info.battery !== undefined) {
        updateBatteryUI(info.battery, info.voltage);
      }
      if (info.standby_timeout !== undefined) {
        setInput("standbyTimeoutSelect", info.standby_timeout);
        if (settingsTarget) settingsTarget.standbyTimeoutMinutes = info.standby_timeout;
      }
      if (info.sleep_timeout !== undefined) {
        setInput("sleepTimeoutSelect", info.sleep_timeout);
        if (settingsTarget) settingsTarget.sleepTimeoutMinutes = info.sleep_timeout;
      }
      if (info.debounce_ms !== undefined) {
        setInput("debounceInput", info.debounce_ms);
        if (settingsTarget) settingsTarget.debounceMs = info.debounce_ms;
      }
      if (info.combo_timeout_ms !== undefined) {
        setInput("comboTimeoutInput", info.combo_timeout_ms);
        if (settingsTarget) settingsTarget.comboTimeoutMs = info.combo_timeout_ms;
      }
      if (info.tapping_term_ms !== undefined) {
        setInput("tappingTermInput", info.tapping_term_ms);
        if (settingsTarget) settingsTarget.tappingTermMs = info.tapping_term_ms;
      }
      if (info.hold_tap_mode !== undefined) {
        setInput("holdTapModeSelect", info.hold_tap_mode);
        if (settingsTarget) settingsTarget.holdTapMode = info.hold_tap_mode;
      }
      if (info.qt !== undefined && info.quick_tap_ms === undefined) info.quick_tap_ms = info.qt;
      if (info.quick_tap_ms !== undefined) {
        setInput("quickTapInput", info.quick_tap_ms);
        if (settingsTarget) settingsTarget.quickTapMs = info.quick_tap_ms;
      }
      // Firmware ab Version 41 meldet "ld", ältere "leader_timeout_ms"
      const leaderTimeout = info.ld !== undefined ? info.ld : info.leader_timeout_ms;
      if (leaderTimeout !== undefined) {
        setInput("leaderTimeoutInput", leaderTimeout);
        if (settingsTarget) settingsTarget.leaderTimeoutMs = leaderTimeout;
      }
      if (info.lt !== undefined) {
        setInput("layerTimeoutInput", info.lt);
        if (settingsTarget) settingsTarget.layerTimeoutMs = info.lt;
      }
      if (info.ot !== undefined) {
        setInput("oneShotTimeoutInput", info.ot);
        if (settingsTarget) settingsTarget.oneShotTimeoutMs = info.ot;
      }
      // Firmware ab Version 31 meldet "pi", ältere "require_prior_idle_ms"
      const priorIdle = info.pi !== undefined ? info.pi : info.require_prior_idle_ms;
      if (priorIdle !== undefined) {
        setInput("priorIdleInput", priorIdle);
        if (settingsTarget) settingsTarget.requirePriorIdleMs = priorIdle;
      }
      if (info.chordal_hold !== undefined) {
        setInput("chordalHoldSelect", info.chordal_hold);
        if (settingsTarget) settingsTarget.chordalHold = info.chordal_hold;
      }
      if (info.rt !== undefined) {
        setInput("retroTapSelect", info.rt);
        if (settingsTarget) settingsTarget.retroTap = info.rt;
      }
      if (info.nwl !== undefined) {
        setInput("numWordLayerSelect", info.nwl);
        if (settingsTarget) settingsTarget.numWordLayer = info.nwl;
      }
      if (info.bl !== undefined) {
        setInput("bootLayerSelect", info.bl);
        if (settingsTarget) settingsTarget.bootLayer = info.bl;
      }
      if (info.as !== undefined) {
        setInput("autoShiftSelect", info.as);
        if (settingsTarget) settingsTarget.autoShift = info.as;
      }
      if (info.at !== undefined) {
        setInput("autoShiftTermInput", info.at);
        if (settingsTarget) settingsTarget.autoShiftMs = info.at;
      }
      if (Array.isArray(info.tri_layer)) {
        const rules = normalizeTriLayers(info.tri_layer.map(r => Array.isArray(r) ? { a: r[0], b: r[1], target: r[2] } : null));
        if (isEditSide && !holdSettings) applyTriLayersToInputs(rules);
        if (settingsTarget) settingsTarget.triLayers = rules;
      }
      if (info.caps_led === 0 || info.caps_led === 1) {
        if (isEditSide && !holdSettings) { const el = document.getElementById("capsLedCheckbox"); if (el) el.checked = info.caps_led === 1; }
        if (settingsTarget) settingsTarget.capsLed = info.caps_led;
      }
      if (info.host_leds !== undefined && transport === "usb" && lineSide === Dactyl.getMasterSide()) noteHostLeds(Dactyl.parseHostLeds(info.host_leds));
      const infoName = deviceNameFromInfo(info);
      if (infoName) {
        setInput("deviceNameInput", infoName);
        if (settingsTarget) settingsTarget.deviceName = infoName;
      }
      showToast(`Tastatur erkannt: ${devName} (${sideLabel})`);
    } catch (e) {
      console.warn("Failed to parse DEVICE_INFO:", e, line);
    }
  }

  // 2. Taste gedrückt (Key Press Event)
  else if (line.startsWith("KEY_PRESS:")) {
    try {
      const evt = JSON.parse(line.substring(10));
      if (!isValidIndex(evt.r, NUM_ROWS) || !isValidIndex(evt.c, NUM_COLS)) return;
      const pressedLayer = isValidIndex(evt.layer, NUM_LAYERS) ? evt.layer : undefined;
      // Beide Hälften teilen die aktive Ebene (Layer-Abgleich der Firmware): die Anzeige folgt jeder Hälfte
      if (isValidIndex(evt.target_layer, NUM_LAYERS) && evt.target_layer !== activeLayerIndex) {
        switchLayerUI(evt.target_layer);
      }
      feedKeyCapture(lineSide, evt.r, evt.c, true);
      triggerVisualKeyPress(evt.r, evt.c, typeof evt.key === "string" ? evt.key : "", lineSide, pressedLayer);
      if (recordKeyPress(typingStatsFor(lineSide), evt.r, evt.c, Date.now(), pressedLayer, pressedKeyRole(lineSide, evt.r, evt.c, pressedLayer))) onTypingStatsChanged(lineSide);
      if (markMatrixKeyTested(matrixTestFor(lineSide), evt.r, evt.c) && isEditSide) renderMatrixTest();
      practiceHandleKeyPress(lineSide, evt.r, evt.c, pressedLayer);
    } catch (e) {
      console.warn("Failed to parse KEY_PRESS:", e, line);
    }
  }

  // 2. Matrix-Diagnose (TEST_MATRIX 1): rohe Schalteränderung beider Hälften, die Seite steht in der Zeile
  else if (line.startsWith("MATRIX_RAW:")) {
    const evt = parseMatrixRawLine(line);
    // Die Firmware sendet MATRIX_RAW nie über BLE: nur USB-Zeilen zählen
    if (transport === "usb" && evt && matrixRawState.active && applyMatrixRaw(matrixRawState, evt)) renderMatrixRaw();
  }

  // 2. Reines Matrix-Ereignis (auch Tasten ohne Aktion): nur für den Matrix-Test
  else if (line.startsWith("MATRIX:")) {
    const evt = parseMatrixLine(line);
    if (evt) {
      const matrixTest = matrixTestFor(lineSide);
      // Prellen braucht die Scan-Zeit der Firmware (t); ohne sie bleibt es bei der Tastenerkennung
      const bounced = evt.t !== undefined && recordMatrixBounce(matrixTest, evt.r, evt.c, evt.pressed, evt.t);
      // Ein geprellter Druck ist kein neuer Tastendruck: die Tastenaufnahme übergeht ihn
      if (!bounced) feedKeyCapture(lineSide, evt.r, evt.c, evt.pressed);
      feedTimingAssistant(lineSide, evt);
      feedComboStagger(lineSide, evt, bounced, transport);
      const marked = evt.pressed && markMatrixKeyTested(matrixTest, evt.r, evt.c);
      if ((marked || bounced) && isEditSide) renderMatrixTest();
    }
  }

  // 2a. Git-Stand der Firmware (GIT_INFO, Antwort auf GET_INFO)
  else if (line.startsWith("GIT_INFO:")) {
    const githash = Dactyl.parseGitInfoLine(line);
    if (githash) {
      gitHashByRole[lineSide] = githash;
      gitHashFresh[lineSide] = true;
      updateDiagUI();
    } else {
      console.warn("Failed to parse GIT_INFO:", line);
    }
  }

  // 2a''. Diagnose (Antwort auf GET_DIAG)
  else if (line.startsWith("DIAG:")) {
    const diag = Dactyl.parseDiagLine(line);
    if (diag) {
      diagByRole[lineSide] = { ...diag, at: Date.now() };
      updateDiagUI();
      noteDiagArrived(lineSide);
    } else {
      console.warn("Failed to parse DIAG:", line);
    }
  }

  // 2a. Firmwarestand der Sender-Hälfte, vom Master gemeldet (SPLIT_FW, nur USB)
  else if (line.startsWith("SPLIT_FW:")) {
    firmwareVersions.noteSenderFw(Dactyl.parseSplitFwLine(line, lineSide));
    updateFirmwareVersionUI();
  }

  // 2a''. LED-Zustand des Hosts (Num/Caps/Scroll Lock), nur vom Master und nur über USB-Serial
  else if (line.startsWith("HOST_LEDS:")) {
    if (transport === "usb") noteHostLeds(Dactyl.parseHostLedsLine(line, lineSide));
  }

  // 2a-3. Signalstärke der Mac-Verbindung (BLE_RSSI:<dBm>), nur vom Master und nur über USB-Serial
  else if (line.startsWith("BLE_RSSI:")) {
    if (transport === "usb") noteBleRssi(Dactyl.parseBleRssiLine(line, lineSide));
  }

  // 2a-4. Aktive Modi (MODE_STATE), nur vom Master und nur über USB-Serial
  else if (line.startsWith("MODE_STATE:")) {
    if (transport === "usb") noteModeState(Dactyl.parseModeStateLine(line, lineSide));
  }

  // 2a'''. Aufnahmestand des dynamischen Makros (DM_REC:0|1), nur vom Master und nur über USB-Serial
  else if (line.startsWith("DM_REC:")) {
    if (transport === "usb") noteDmRec(Dactyl.parseDmRecLine(line, lineSide));
  }

  // 2a'. Funkverbindung zur Sender-Hälfte, vom Master gemeldet (SPLIT_LINK, nur USB)
  else if (line.startsWith("SPLIT_LINK:")) {
    splitLinkStatus.note(Dactyl.parseSplitLinkLine(line, lineSide));
    updateSplitLinkUI();
  }

  // 2b. Taste der Sender-Hälfte, vom Master über ESP-NOW empfangen (SPLIT_KEY)
  else if (line.startsWith("SPLIT_KEY:")) {
    const evt = Dactyl.parseSplitKeyLine(line, lineSide);
    if (!evt) return;
    // Ist die Sender-Hälfte selbst verbunden, meldet sie ihre Tasten direkt (KEY_PRESS): nicht doppelt zählen
    if (Dactyl.routeCommand(evt.side, connectionState())) return;
    const id = `${evt.side}_${evt.r}_${evt.c}`;
    feedKeyCapture(evt.side, evt.r, evt.c, evt.pressed);
    if (!evt.pressed) {
      splitKeyTracker.release(id);
      triggerVisualKeyRelease(evt.r, evt.c, evt.side);
      return;
    }
    splitKeyTracker.press(id);
    triggerVisualKeyPress(evt.r, evt.c, "", evt.side, evt.layer);
    if (recordKeyPress(typingStatsFor(evt.side), evt.r, evt.c, Date.now(), evt.layer, pressedKeyRole(evt.side, evt.r, evt.c, evt.layer))) onTypingStatsChanged(evt.side);
    if (markMatrixKeyTested(matrixTestFor(evt.side), evt.r, evt.c) && evt.side === editSide) renderMatrixTest();
    practiceHandleKeyPress(evt.side, evt.r, evt.c, evt.layer);
  }

  // 3. Taste losgelassen (Key Release Event)
  else if (line.startsWith("KEY_RELEASE:")) {
    try {
      const evt = JSON.parse(line.substring(12));
      if (!isValidIndex(evt.r, NUM_ROWS) || !isValidIndex(evt.c, NUM_COLS)) return;
      feedKeyCapture(lineSide, evt.r, evt.c, false);
      triggerVisualKeyRelease(evt.r, evt.c, lineSide);
    } catch (e) {
      console.warn("Failed to parse KEY_RELEASE:", e, line);
    }
  }

  // 4. Layer Umschaltung aus Firmware (beide Hälften teilen die aktive Ebene, auch "LAYER: SPLIT")
  else if (line.startsWith("LAYER:")) {
    const match = line.match(/Layer\s*(\d+)/i);
    if (match) {
      const l = parseInt(match[1], 10);
      switchLayerUI(l);
    }
  }

  // 5. Layer-Daten (Tastenbelegung) von Firmware synchronisieren (GET_CONFIG)
  else if (line.startsWith("LAYER_DATA:") || line.startsWith("HOLD_DATA:") || line.startsWith("DTAP_DATA:") || line.startsWith("TTAP_DATA:") || line.startsWith("TERM_DATA:") || line.startsWith("FLAVOR_DATA:") || line.startsWith("QTAP_DATA:")) {
    const prefix = line.substring(0, line.indexOf(":") + 1);
    try {
      const data = JSON.parse(line.substring(prefix.length));
      if (applyMatrixData(cfg.layers, MATRIX_DATA_FIELDS[prefix], data)) renderMatrix();
    } catch (e) {
      console.warn("Failed to parse LAYER_DATA/HOLD_DATA/DTAP_DATA:", e, line);
    }
  } else if (line.startsWith("CONFIG_SYNC_DONE")) {
    clearPendingSync(lineSide);
    saveConfigToServer(lineSide);
    showToast(`✅ Tastaturbelegung der ${SIDE_PROFILES[lineSide].label} vollständig synchronisiert!`);
  }

  // 6. Layer-Namen von Firmware synchronisieren
  else if (line.startsWith("LAYER_NAMES:")) {
    try {
      const names = JSON.parse(line.substring(12));
      if (Array.isArray(names) && names.length > 0) {
        cfg.layerNames = DEFAULT_LAYER_NAMES.map((def, i) => sanitizeCommandText(names[i], def));
        if (isEditSide) renderLayerButtons();
        saveConfigToServer(lineSide);
        showToast("Ebenen-Namen von Tastatur synchronisiert!");
      }
    } catch (e) {
      console.warn("Failed to parse LAYER_NAMES:", e, line);
    }
  }

  // 7. Bestätigung von Konfigurations-Befehlen
  // Ausstehende Änderungen werden NICHT hier verworfen, sondern erst nach vollständig bestätigtem Sync
  // (writeConfigToESP32), damit ein Fehler in der Combo-Phase den Änderungsverlauf nicht löscht.
  else if (line.startsWith("OK SET_KEY")) {
    if (!isAutoSyncing) showToast("✅ Taste im ESP32 NVS gespeichert!");
  } else if (line.startsWith("OK SAVE_NVS")) {
    if (!isAutoSyncing) showToast("✅ Tastenbelegung dauerhaft im ESP32 NVS gespeichert!");
  } else if (line.startsWith("OK SET_NAME")) {
    showToast("✅ Ebenen-Name im ESP32 NVS gespeichert!");
  } else if (line.startsWith("OK SET_STANDBY")) {
    const parts = line.split(" ");
    const mins = parts[2] || "5";
    showToast(`✅ Standby-Timeout im ESP32 NVS auf ${mins} Min gesetzt!`);
  } else if (line.startsWith("OK SET_SLEEP")) {
    const parts = line.split(" ");
    const mins = parts[2] || "60";
    showToast(`✅ Deep-Sleep-Timeout im ESP32 NVS auf ${mins} Min gesetzt!`);
  } else if (line.startsWith("SLEEP_STARTING")) {
    showToast("💤 Tastatur geht in Deep Sleep (Stromsparmodus)... Beliebige Taste drücken zum Aufwecken!", 6000);
    resetBatteryUI();
    const btPill = document.getElementById("btStatusPill");
    const nameText = document.getElementById("btDeviceNameText");
    if (btPill) btPill.className = "bluetooth-status-pill disconnected";
    if (nameText) nameText.textContent = "Deep Sleep (Standby)";
  }
}

function switchLayerUI(layerIdx) {
  if (!isValidIndex(layerIdx, NUM_LAYERS) || layerIdx === activeLayerIndex) return;
  document.querySelectorAll(".layer-btn").forEach(b => {
    if (parseInt(b.dataset.layer, 10) === layerIdx) {
      b.classList.add("active");
    } else {
      b.classList.remove("active");
    }
  });
  setActiveLayerIndex(layerIdx);
  updateLayerNameInput();
  renderMatrix();
  if (selectedKey) updateInspector(selectedKey.r, selectedKey.c);
}
