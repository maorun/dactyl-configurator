// =============================================================================
// Web Bluetooth Permission Management & Live-Sync Flow
// =============================================================================

import * as Dactyl from "./dactyl.js";
import { activeProfile, dropBleConfigMode, knownBleDevices, pendingFor, renderPendingSyncUI, setPendingFor, showToast, updateConfigModeUI, watchedBleDevices } from "../app.js";
import { SIDE_PROFILES } from "./config-limits.js";
import { abortDeviceSnapshotReadIfDisconnected, checkStaleLayout, hideStaleLayoutBanner, runAutoSync } from "./config-sync.js";
import { forgetBleRssi } from "./diagnostics-ui.js";
import { stopKeyCapture } from "./editor-events.js";
import { openFlashLogDialog, readFlashStream } from "./flash-log.js";
import { CONFIG_CHARACTERISTIC_UUID, CONFIG_SERVICE_UUID, OTA_CHAR_UUID } from "./keycodes.js";
import { logLayoutLintToFlashLog } from "./layout-lint-ui.js";
import { firmwareVersions, forgetDmRec, forgetGitHash, forgetHostLeds, forgetModeState, forgetSplitLink, handleSerialLine, resetBatteryUI, sendSerialCommand, updateFirmwareVersionUI } from "./serial.js";
import { bleConfigChar, bleSide, currentConfig, editSide, isAutoSyncing, isConfigModeActive, isConnectingBle, pendingChanges, serialPort, serialSide, setBleConfigChar, setBleSide, setIsAutoSyncing, setIsConnectingBle } from "./state.js";

// Web Bluetooth & Auto-Sync State
let bleDevice = null;
let bleServer = null;
let bleAutoPollTimer = null;
let lastBleDisconnectTime = 0;
let bleWriteQueue = Promise.resolve();

let bleOtaChar = null;
let otaNotificationListeners = [];

function addOtaNotificationListener(listener) {
  otaNotificationListeners.push(listener);
  return () => {
    otaNotificationListeners = otaNotificationListeners.filter(l => l !== listener);
  };
}

function waitForOtaMessage(predicate, timeoutMs = 10000) {
  return new Promise((resolve, reject) => {
    let timer = null;
    const unsub = addOtaNotificationListener((line) => {
      if (predicate(line)) {
        clearTimeout(timer);
        unsub();
        resolve(line);
      } else if (line.startsWith("OTA_ERR:")) {
        clearTimeout(timer);
        unsub();
        reject(new Error(line));
      }
    });
    timer = setTimeout(() => {
      unsub();
      reject(new Error("Timeout beim Warten auf Firmware-Antwort"));
    }, timeoutMs);
  });
}

export function isBtPermissionVerified() {
  return localStorage.getItem("dactyl_bt_permission_verified") === "true";
}

export function setBtPermissionUIState(state) {
  // state: 'unverified' | 'denied' | 'granted'
  const btnCheck = document.getElementById("btnCheckBtPermission");
  const btnConfig = document.getElementById("btnOpenBtSettings");
  const btnSync = document.getElementById("btnConnectBle");

  if (state === "granted") {
    if (btnCheck) btnCheck.style.display = "none";
    if (btnConfig) btnConfig.style.display = "none";
    if (btnSync) btnSync.style.display = "inline-flex";
  } else if (state === "denied") {
    if (btnCheck) {
      btnCheck.style.display = "inline-flex";
      btnCheck.innerHTML = `<span class="btn-icon">🔄</span> Erneut prüfen`;
      btnCheck.title = "Klicke hier, nachdem du 'Dactyl Configurator' in den macOS Systemeinstellungen aktiviert hast";
    }
    if (btnConfig) btnConfig.style.display = "inline-flex";
    if (btnSync) btnSync.style.display = "none";
  } else {
    // unverified (default)
    if (btnCheck) {
      btnCheck.style.display = "inline-flex";
      btnCheck.innerHTML = `<span class="btn-icon">🔒</span> Bluetooth prüfen`;
      btnCheck.title = "Prüft die macOS Bluetooth-Berechtigung für diese App und schaltet den Live-Sync-Button frei";
    }
    if (btnConfig) btnConfig.style.display = "none";
    if (btnSync) btnSync.style.display = "none";
  }
}

export async function openMacBluetoothSettings() {
  showToast("⚙️ Öffne macOS Systemeinstellungen...");
  try {
    const res = await fetch("/api/open_bluetooth_settings", { method: "POST" });
    if (res.ok) {
      showToast("⚙️ Systemeinstellungen geöffnet! Aktiviere 'Dactyl Configurator' unter Bluetooth und klicke anschließend auf 'Erneut prüfen'.", 8000);
      return;
    }
  } catch (e) {
    console.warn("Server open_bluetooth_settings failed, falling back to direct URL:", e);
  }
  window.open("x-apple.systempreferences:com.apple.preference.security?Privacy_Bluetooth");
  showToast("⚙️ Systemeinstellungen geöffnet! Aktiviere 'Dactyl Configurator' unter Bluetooth und klicke anschließend auf 'Erneut prüfen'.", 8000);
}

// Geräteauswahl für requestDevice: Config-Mode-Namen beider Hälften (links "Dactyl Config L") und Config-Dienst
function bleRequestFilters() {
  return [
    { name: SIDE_PROFILES.L.bleName },
    { name: SIDE_PROFILES.R.bleName },
    { namePrefix: "Dactyl Config" },
    { services: [CONFIG_SERVICE_UUID] },
    { name: "Dactyl Keyboard" },
    { namePrefix: "Dactyl" }
  ];
}

export async function checkBluetoothPermission() {
  if (!("bluetooth" in navigator)) {
    alert("Web Bluetooth wird von deinem Browser oder dieser Electron-App nicht unterstützt.");
    return;
  }

  const btnCheck = document.getElementById("btnCheckBtPermission");
  if (btnCheck) btnCheck.innerHTML = `<span class="btn-icon">⏳</span> Prüfe...`;

  showToast("🔍 Prüfe Bluetooth-Berechtigung (bitte eventuelle Systemabfrage erlauben)...");

  try {
    const dev = await navigator.bluetooth.requestDevice({
      filters: bleRequestFilters(),
      optionalServices: [CONFIG_SERVICE_UUID]
    });

    localStorage.setItem("dactyl_bt_permission_verified", "true");
    setBtPermissionUIState("granted");
    showToast(`✅ Bluetooth-Berechtigung erteilt! Verbinde direkt mit ${dev.name || "Dactyl Config"}...`);
    registerPermittedBleDevice(dev);
    await connectToBleDevice(dev, false);
  } catch (err) {
    console.warn("Bluetooth permission check result:", err);
    const msg = (err.message || "").toLowerCase();

    if (msg.includes("denied") || msg.includes("permission") || msg.includes("scan for bluetooth devices")) {
      // macOS OS-level TCC or user explicitly denied
      localStorage.removeItem("dactyl_bt_permission_verified");
      setBtPermissionUIState("denied");
      showToast("❌ macOS verwehrt Bluetooth-Zugriff! Klicke auf 'macOS Bluetooth-Freigabe öffnen'.", 7000);
    } else if (err.name === "NotFoundError") {
      // Scan lief (Berechtigung vorhanden), aber kein Gerät gewählt/gefunden
      localStorage.setItem("dactyl_bt_permission_verified", "true");
      setBtPermissionUIState("granted");
      showToast("✅ Bluetooth-Berechtigung aktiv! 'Bluetooth Live-Sync' ist jetzt bereit.", 4000);
    } else {
      // Adapter aus, nicht unterstützt o. ä.: Berechtigung NICHT als erteilt markieren
      setBtPermissionUIState("unverified");
      showToast("⚠️ Bluetooth nicht verfügbar: " + (err.message || err.name), 6000);
    }
  }
}

// =============================================================================
// Web Bluetooth Live-Sync & Modern Auto-Sync (getDevices + watchAdvertisements)
// =============================================================================

export async function initModernBleAutoSync() {
  if (!("bluetooth" in navigator) || typeof navigator.bluetooth.getDevices !== "function") {
    console.log("[BLE Auto-Sync] navigator.bluetooth.getDevices() nicht verfügbar.");
    return;
  }

  try {
    const devices = await navigator.bluetooth.getDevices();
    for (const dev of devices) {
      registerPermittedBleDevice(dev);
    }
    if (devices.length > 0) {
      console.log(`[BLE Auto-Sync] ${devices.length} autorisierte(s) Bluetooth-Gerät(e) überwacht.`);
    }
  } catch (e) {
    console.warn("[BLE Auto-Sync] Fehler bei getDevices():", e);
  }

  if (!bleAutoPollTimer) {
    bleAutoPollTimer = setInterval(async () => {
      if (bleConfigChar || isConnectingBle || isAutoSyncing || knownBleDevices.length === 0) return;
      for (const dev of knownBleDevices) {
        // Nur die Config-Profile beider Hälften ("Dactyl Config", "Dactyl Config L") im Hintergrund prüfen
        if (dev.name && !dev.name.includes("Config") && knownBleDevices.length > 1) continue;
        try {
          if (typeof dev.watchAdvertisements === "function" && !dev.watchingAdvertisements) {
            await dev.watchAdvertisements();
          }
        } catch (err) {
          // Ignorieren, falls bereits aktiv oder nicht unterstützt
        }
      }
    }, 3000);
  }
}

function registerPermittedBleDevice(dev) {
  if (!dev) return;
  if (!knownBleDevices.some(d => d.id === dev.id)) {
    knownBleDevices.push(dev);
  }
  if (watchedBleDevices.has(dev.id)) return;
  watchedBleDevices.add(dev.id);

  dev.addEventListener("advertisementreceived", async (event) => {
    const eventName = event.name || "";
    const hasConfigUuid = Array.isArray(event.uuids) && event.uuids.some(u => u.toLowerCase() === CONFIG_SERVICE_UUID.toLowerCase());
    const isConfigAdv = eventName.includes("Config") || hasConfigUuid;
    if (!isConfigAdv) return;
    if (Date.now() - lastBleDisconnectTime < 2500) return;
    console.log(`[BLE Auto-Sync] Advertisement empfangen (Name: '${eventName}', RSSI: ${event.rssi})`);
    if (bleConfigChar || isConnectingBle) return;
    await connectToBleDevice(dev, true, eventName);
  });

  if (typeof dev.watchAdvertisements === "function") {
    dev.watchAdvertisements().then(() => {
      console.log(`[BLE Auto-Sync] watchAdvertisements() aktiv für '${dev.name || dev.id}'`);
    }).catch((err) => {
      console.warn(`[BLE Auto-Sync] watchAdvertisements() Hinweis für '${dev.name || dev.id}':`, err.message);
    });
  }
}

// advName: Name aus dem Advertisement (aktueller als der zwischengespeicherte device.name)
async function connectToBleDevice(device, isAutoTriggered = false, advName = "") {
  if (!device || bleConfigChar || isConnectingBle) return;
  setIsConnectingBle(true);

  try {
    bleDevice = device;
    bleDevice.removeEventListener("gattserverdisconnected", onBleDisconnected);
    bleDevice.addEventListener("gattserverdisconnected", onBleDisconnected);
    // Vorläufig aus dem Namen; GET_INFO bestätigt die Hälfte unten über DEVICE_INFO.side
    setBleSide(Dactyl.sideFromBleName(advName || device.name || ""));
    const advLabel = advName || device.name || "Dactyl Config";

    if (isAutoTriggered) {
      showToast(`⚡ '${advLabel}' erkannt! Verbinde automatisch...`);
    } else {
      showToast("Verbinde mit Dactyl Bluetooth GATT Server...");
    }

    bleServer = await bleDevice.gatt.connect();
    const service = await bleServer.getPrimaryService(CONFIG_SERVICE_UUID);
    const char = await service.getCharacteristic(CONFIG_CHARACTERISTIC_UUID);

    await char.startNotifications();
    char.removeEventListener("characteristicvaluechanged", handleBleNotification);
    char.addEventListener("characteristicvaluechanged", handleBleNotification);
    setBleConfigChar(char);

    try {
      bleOtaChar = await service.getCharacteristic(OTA_CHAR_UUID);
      if (bleOtaChar && bleOtaChar.properties && bleOtaChar.properties.notify) {
        await bleOtaChar.startNotifications();
        bleOtaChar.addEventListener("characteristicvaluechanged", handleBleNotification);
      }
    } catch (_) {
      bleOtaChar = null;
    }

    // Hälfte über DEVICE_INFO bestätigen, bevor ein Sync die Config einer Hälfte sendet
    const infoSide = await requestBleDeviceSide(1500);
    if (infoSide) setBleSide(infoSide);
    if (!bleConfigChar) throw new Error("Verbindung während der Erkennung getrennt");

    updateBleUI(true, `${advLabel} (${SIDE_PROFILES[bleSide].label})`);
    updateConfigModeUI(true, false);

    const autoSyncChk = document.getElementById("chkAutoSyncOnCombo");
    const shouldOneShotAutoSync = autoSyncChk && autoSyncChk.checked;

    if (shouldOneShotAutoSync) {
      // One-Shot Auto-Sync: Konfiguration übertragen, danach automatisch trennen & zurück zur Mac-Tastatur!
      await new Promise(r => setTimeout(r, 120));
      await runAutoSync({ autoDisconnectAfter: true });
    } else {
      showToast("⚡ Konfig-Modus verbunden! Live-Remapping aktiv.");
      setTimeout(async () => {
        if (!bleConfigChar) return;
        if (pendingFor(bleSide).length > 0) {
          await runAutoSync({ autoDisconnectAfter: false });
        } else {
          await sendBleCommand("GET_NAMES");
          checkStaleLayout(bleSide);
        }
      }, 180);
    }
  } catch (err) {
    console.warn("BLE connection attempt failed:", err);
    setBleConfigChar(null);
    bleServer = null;
    setBleSide(null);
    if (bleDevice && bleDevice.gatt && bleDevice.gatt.connected) {
      try {
        bleDevice.gatt.disconnect();
      } catch (_) {}
    }
    updateBleUI(false);
    dropBleConfigMode();
    if (!isAutoTriggered) {
      showToast("Bluetooth-Fehler: " + err.message);
    }
  } finally {
    setIsConnectingBle(false);
  }
}

// Fragt GET_INFO über BLE ab und liefert DEVICE_INFO.side (null bei Timeout oder unbekanntem Wert)
let bleInfoWaiters = [];
function requestBleDeviceSide(timeoutMs) {
  return new Promise((resolve) => {
    const waiter = { resolve, timer: null };
    waiter.timer = setTimeout(() => {
      bleInfoWaiters = bleInfoWaiters.filter(w => w !== waiter);
      resolve(null);
    }, timeoutMs);
    bleInfoWaiters.push(waiter);
    sendBleCommand("GET_INFO").then(ok => {
      if (ok) return;
      clearTimeout(waiter.timer);
      bleInfoWaiters = bleInfoWaiters.filter(w => w !== waiter);
      resolve(null);
    });
  });
}

export function resolveBleInfoWaiters(side) {
  const waiters = bleInfoWaiters;
  bleInfoWaiters = [];
  for (const w of waiters) {
    clearTimeout(w.timer);
    w.resolve(side);
  }
}

export async function connectBle() {
  if (!("bluetooth" in navigator)) {
    alert("Web Bluetooth wird von deinem Browser nicht unterstützt oder ist nicht aktiviert.\n\nBitte benutze Google Chrome, Microsoft Edge, Arc oder Opera und stelle sicher, dass Bluetooth am Mac aktiviert ist.");
    return;
  }

  if (bleConfigChar) {
    disconnectBle();
    return;
  }

  try {
    // Falls die Tastatur per USB verbunden ist und noch nicht im Config-Modus ist, können wir sie direkt per ENTER_CONFIG umschalten
    const profile = activeProfile();
    if (serialPort && serialPort.writable && serialSide === editSide && !isConfigModeActive) {
      await sendSerialCommand("ENTER_CONFIG");
      await new Promise(r => setTimeout(r, 350));
    }

    showToast(`Suche nach '${profile.bleName}' (${profile.comboLabel} für 0.5s gedrückt halten)...`);
    const selectedDevice = await navigator.bluetooth.requestDevice({
      filters: bleRequestFilters(),
      optionalServices: [CONFIG_SERVICE_UUID]
    });

    registerPermittedBleDevice(selectedDevice);
    await connectToBleDevice(selectedDevice, false);

  } catch (err) {
    console.error("BLE requestDevice error:", err);
    updateBleUI(false);
    const msg = (err.message || "").toLowerCase();
    if (msg.includes("denied") || msg.includes("permission") || msg.includes("scan for bluetooth devices")) {
      localStorage.removeItem("dactyl_bt_permission_verified");
      setBtPermissionUIState("denied");
      showToast("❌ macOS verwehrt Bluetooth-Zugriff! Klicke auf 'macOS Bluetooth-Freigabe öffnen'.", 7000);
    } else if (err.name === "NotFoundError") {
      showToast(`⚠️ Kein '${activeProfile().bleName}' gefunden (${err.message || "Timeout"}). Halte ${activeProfile().comboLabel} für 0.5s auf der ${activeProfile().label} gedrückt!`);
    } else {
      showToast("Bluetooth-Fehler: " + err.message);
    }
  }
}

// Sendet EXIT_CONFIG und trennt. Rückgabe: true, wenn die Tastatur den Befehl bestätigt hat.
export async function disconnectBle() {
  lastBleDisconnectTime = Date.now();
  let exitConfirmed = false;
  if (bleConfigChar) {
    exitConfirmed = (await sendBleCommandAwait("EXIT_CONFIG", "EXIT_CONFIG", 1500)) === true;
  }
  const dev = bleDevice;
  if (dev && dev.gatt.connected) {
    dev.gatt.disconnect(); // löst gattserverdisconnected -> onBleDisconnected aus
  }
  onBleDisconnected();
  if (!exitConfirmed) {
    showToast("⚠️ EXIT_CONFIG nicht bestätigt: Die Tastatur kehrt spätestens nach 3 Min automatisch in den Tastaturmodus zurück.", 7000);
  }
  return exitConfirmed;
}

function onBleDisconnected() {
  lastBleDisconnectTime = Date.now();
  stopKeyCapture();
  if (bleSide) hideStaleLayoutBanner(bleSide, true);
  // Idempotent: manuelles Trennen und das gattserverdisconnected-Event rufen diese Funktion beide auf
  if (!bleDevice && !bleConfigChar && !bleServer) return;
  if (bleDevice) bleDevice.removeEventListener("gattserverdisconnected", onBleDisconnected);
  if (bleConfigChar) bleConfigChar.removeEventListener("characteristicvaluechanged", handleBleNotification);
  if (bleOtaChar) {
    try { bleOtaChar.removeEventListener("characteristicvaluechanged", handleBleNotification); } catch (_) {}
  }
  rejectAllPendingAcks("Bluetooth-Verbindung getrennt", bleSide);
  setBleConfigChar(null);
  bleOtaChar = null;
  bleServer = null;
  bleDevice = null;
  setBleSide(null);
  forgetSplitLink();
  forgetHostLeds();
  forgetBleRssi();
  forgetDmRec();
  forgetModeState();
  abortDeviceSnapshotReadIfDisconnected();
  updateBleUI(false);
  dropBleConfigMode();
  showToast("⌨️ Konfig-Modus beendet -> Tastatur wieder mit Mac verbunden.");
}

function updateBleUI(connected, devName) {
  const btn = document.getElementById("btnConnectBle");
  const btPill = document.getElementById("btStatusPill");
  const nameText = document.getElementById("btDeviceNameText");

  if (btn) {
    if (connected) {
      btn.innerHTML = `<span class="btn-icon">⚡</span> Verbunden (Trennen & Tastatur starten)`;
      btn.classList.add("btn-primary");
      btn.classList.remove("btn-outline");
      btn.style.borderColor = "#10b981";
      btn.style.color = "#ffffff";
      btn.title = "Drahtlosen Config-Modus beenden und Tastatur für macOS starten";
    } else {
      btn.innerHTML = `<span class="btn-icon">⚡</span> Bluetooth Live-Sync`;
      btn.classList.remove("btn-primary");
      btn.classList.add("btn-outline");
      btn.style.borderColor = "#3b82f6";
      btn.style.color = "#93c5fd";
      btn.title = "Einmalig koppeln oder manuell verbinden (R4C5 + R0C0 für 0.5s gedrückt halten)";
    }
  }

  if (btPill) {
    if (connected) {
      btPill.className = "bluetooth-status-pill connected";
      if (nameText) nameText.textContent = devName || "Dactyl Config";
    } else if (!serialPort || !serialPort.readable) {
      btPill.className = "bluetooth-status-pill disconnected";
      if (nameText) nameText.textContent = "Nicht verbunden";
      resetBatteryUI();
    }
  }

  const btnRead = document.getElementById("btnReadConfig");
  const btnWrite = document.getElementById("btnWriteConfig");
  const isOnline = connected || (!!serialPort && serialPort.writable);
  if (btnRead) btnRead.disabled = !isOnline;
  if (btnWrite) btnWrite.disabled = !isOnline;
}

export function sendBleCommand(cmd) {
  if (!bleConfigChar) return Promise.resolve(false);
  const runWrite = async () => {
    if (!bleConfigChar) return false;
    try {
      const encoder = new TextEncoder();
      const data = encoder.encode(cmd + "\n");
      if (bleConfigChar.writeValueWithResponse) {
        await bleConfigChar.writeValueWithResponse(data);
      } else {
        await bleConfigChar.writeValue(data);
      }
      console.log("[BLE SENT]", cmd);
      return true;
    } catch (e) {
      console.warn("BLE send error:", cmd, e);
      return false;
    }
  };
  const p = bleWriteQueue.then(runWrite, runWrite);
  bleWriteQueue = p.then(() => {}, () => {});
  return p;
}

// -----------------------------------------------------------------------------
// Firmware-Bestätigungen (OK <CMD> / ERR ...): Erfolg erst nach Antwort der Tastatur
// -----------------------------------------------------------------------------
// Wartende Bestätigungen tragen die Hälfte, von der die Antwort kommen muss (js/side-routing.js)
const ackRegistry = Dactyl.createAckRegistry();
// Löst mit true (OK), false (ERR) oder null (Timeout) auf. side: erwartete Hälfte (null = jede Hälfte).
export const waitForAck = (okPrefix, timeoutMs = 2500, side = null, unknownOk = false) =>
  ackRegistry.wait(okPrefix, timeoutMs, side, unknownOk);
export const resolveAcksForLine = (line, side = null) => ackRegistry.resolveLine(line, side);
export const rejectAllPendingAcks = (reason, side = null) => ackRegistry.reject(reason, side);

// Verbindungszustand für die reinen Routing-Funktionen in js/side-routing.js
export function connectionState() {
  return {
    bleUp: !!bleConfigChar, bleSide,
    serialUp: !!(serialPort && serialPort.writable), serialSide
  };
}

async function sendBleCommandAwait(cmd, okPrefix, timeoutMs) {
  const side = bleSide;
  const ack = waitForAck(okPrefix, timeoutMs, side);
  const sent = await sendBleCommand(cmd);
  if (!sent) {
    resolveAcksForLine(`ERR SEND ${okPrefix}`, side);
    return false;
  }
  return ack;
}

// Hälfte der aktiven Verbindung (BLE bevorzugt), null ohne Verbindung oder bei unbekannter USB-Hälfte
export function connectedSide() {
  return Dactyl.connectedSide(connectionState());
}

// Sendet einen Befehl an eine Hälfte (BLE bevorzugt). Rückgabe: true bei erfolgreichem Senden.
// Ohne Verbindung zu dieser Hälfte wird nichts gesendet: die Änderung bleibt für deren nächsten Sync vorgemerkt.
export async function sendDeviceCommand(cmd, side = editSide) {
  const route = Dactyl.routeCommand(side, connectionState());
  if (route === "ble") return sendBleCommand(cmd);
  if (route === "usb") return sendSerialCommand(cmd);
  return false;
}

// Wartet, bis DEVICE_INFO die Hälfte am USB-Port gemeldet hat. Rückgabe: true, wenn es die erwartete Hälfte ist.
export async function waitForSerialSide(side, timeoutMs) {
  const start = Date.now();
  while (Date.now() - start < timeoutMs) {
    if (!serialPort) return false;
    if (serialSide) return serialSide === side;
    await new Promise(r => setTimeout(r, 50));
  }
  return serialSide === side;
}

function handleBleNotification(event) {
  const decoder = new TextDecoder();
  const raw = decoder.decode(event.target.value);
  const lines = raw.split("\n");
  for (const line of lines) {
    const trimmed = line.trim();
    if (trimmed) {
      console.log("[BLE RECV]", trimmed);
      for (const listener of otaNotificationListeners.slice()) {
        try { listener(trimmed); } catch (_) {}
      }
      handleSerialLine(trimmed, bleSide);
    }
  }
}

export async function runBleOtaUpdate(side) {
  const profile = SIDE_PROFILES[side];
  const cfg = currentConfig;
  const syncedChangeIds = new Set(pendingChanges.map(c => c.id));
  setIsAutoSyncing(true);
  const dialog = openFlashLogDialog(profile, `Bluetooth-OTA-Flash: ${profile.label}`);
  logLayoutLintToFlashLog(dialog);

  dialog.onEvent({ type: "log", stage: "compile", line: `Kompiliere OTA-Firmware für ${profile.label} auf dem Server ...` });

  let result = null;
  try {
    const res = await fetch(`/api/compile_ota?side=${side}&stream=1`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(cfg)
    });

    if ((res.headers.get("Content-Type") || "").includes("application/x-ndjson") && res.body) {
      result = (await readFlashStream(res.body, dialog.onEvent)) || { success: false, error: "Verbindung zum Server vor dem Ergebnis beendet." };
    } else {
      try { result = await res.json(); } catch (_) {}
    }

    if (!res.ok || !result || !result.success) {
      const err = (result && result.error) || "Kompilierung auf dem Server fehlgeschlagen.";
      dialog.finish(false, err);
      showToast(`❌ OTA-Kompilierung fehlgeschlagen: ${err}`, 7000);
      return;
    }

    const { binary_b64, signature, size } = result;
    if (!binary_b64 || !signature || !size) {
      dialog.finish(false, "Ungültige OTA-Kompilierungsantwort vom Server.");
      return;
    }

    // Base64 decodieren
    const binaryStr = atob(binary_b64);
    const binaryData = new Uint8Array(binaryStr.length);
    for (let i = 0; i < binaryStr.length; i++) {
      binaryData[i] = binaryStr.charCodeAt(i);
    }

    dialog.onEvent({ type: "log", stage: "ota", line: `Firmware erfolgreich signiert (${size} Bytes). Starte Übertragung ...` });

    // OTA_BEGIN senden und auf OTA_READY warten
    const beginAck = waitForOtaMessage(line => line === "OTA_READY", 10000);
    const sentBegin = await sendBleCommand(`OTA_BEGIN ${size} ${signature}`);
    if (!sentBegin) {
      throw new Error("Konnte OTA_BEGIN nicht an die Tastatur senden.");
    }
    await beginAck;
    dialog.onEvent({ type: "log", stage: "ota", line: "Firmware-Partition vorbereitet (OTA_READY). Sende Datenpakete ..." });

    const CHUNK_PAYLOAD = 238; // 2 Bytes seq + 238 Bytes payload = 240 Bytes
    const totalChunks = Math.ceil(binaryData.length / CHUNK_PAYLOAD);
    let otaChar = bleOtaChar;
    if (!otaChar && bleServer) {
      try {
        const s = await bleServer.getPrimaryService(CONFIG_SERVICE_UUID);
        otaChar = await s.getCharacteristic(OTA_CHAR_UUID);
        bleOtaChar = otaChar;
      } catch (_) {}
    }

    if (!otaChar) {
      throw new Error("OTA-GATT-Characteristic nicht verfügbar. Bitte Firmware zuerst per USB flashen.");
    }

    let writtenBytes = 0;
    for (let seq = 0; seq < totalChunks; seq++) {
      if (!bleConfigChar) {
        throw new Error("Bluetooth-Verbindung während der Übertragung verloren.");
      }
      const start = seq * CHUNK_PAYLOAD;
      const end = Math.min(start + CHUNK_PAYLOAD, binaryData.length);
      const payload = binaryData.subarray(start, end);

      const packet = new Uint8Array(2 + payload.length);
      packet[0] = seq & 0xff;
      packet[1] = (seq >> 8) & 0xff;
      packet.set(payload, 2);

      const isLastChunk = (seq === totalChunks - 1);
      const shouldWaitAck = ((seq + 1) % 16 === 0) || isLastChunk;

      let ackPromise = null;
      if (shouldWaitAck) {
        ackPromise = waitForOtaMessage(line => line.startsWith(`OTA_ACK:${seq}:`), 8000);
      }

      if (otaChar.writeValueWithoutResponse) {
        await otaChar.writeValueWithoutResponse(packet);
      } else if (otaChar.writeValueWithResponse) {
        await otaChar.writeValueWithResponse(packet);
      } else {
        await otaChar.writeValue(packet);
      }

      writtenBytes += payload.length;

      if (ackPromise) {
        await ackPromise;
        const pct = Math.round((writtenBytes / size) * 100);
        dialog.onEvent({
          type: "log",
          stage: "ota",
          line: `Upload: ${pct}% (${writtenBytes}/${size} Bytes, Chunk ${seq + 1}/${totalChunks})`
        });
      }
    }

    dialog.onEvent({ type: "log", stage: "verify", line: "Alle Chunks gesendet. Prüfe Ed25519-Signatur auf dem Board ..." });
    const endAck = waitForOtaMessage(line => line === "OTA_OK", 15000);
    const sentEnd = await sendBleCommand("OTA_END");
    if (!sentEnd) {
      throw new Error("Konnte OTA_END nicht senden.");
    }
    await endAck;

    dialog.onEvent({ type: "log", stage: "verify", line: "✅ Ed25519-Signatur gültig! Firmware aktiviert. Das Board startet neu." });
    dialog.finish(true, "Firmware erfolgreich per Bluetooth aktualisiert!");
    showToast("✅ OTA-Update erfolgreich! Tastatur startet neu.", 6000);

    setPendingFor(side, pendingFor(side).filter(c => !syncedChangeIds.has(c.id)));
    if (side === editSide) renderPendingSyncUI();

    firmwareVersions.forget(side);
    updateFirmwareVersionUI();
    forgetGitHash(side);

  } catch (err) {
    console.error("BLE OTA update error:", err);
    try {
      await sendBleCommand("OTA_ABORT");
    } catch (_) {}
    dialog.finish(false, err.message || "OTA-Update fehlgeschlagen.");
    showToast(`❌ OTA-Fehler: ${err.message}`, 8000);
  } finally {
    setIsAutoSyncing(false);
  }
}
