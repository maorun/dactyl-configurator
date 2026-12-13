// =============================================================================
// Gemeinsamer Zustand der App
// =============================================================================
// Alle Variablen, die mehrere Module lesen. Lesen: der importierte Name (Live-Binding). Schreiben: nur der
// Setter dieses Moduls, ein Import kann den Namen nicht zuweisen. Kein DOM.

import * as Dactyl from "./dactyl.js";

// Bearbeitete Hälfte ("R" oder "L"). currentConfig und pendingChanges gehören immer zu dieser Hälfte;
// der Zustand der anderen Hälfte liegt in sideStore (js/side-state.js).
export let editSide = Dactyl.getMasterSide();

// app.js setzt currentConfig, pendingChanges und activeHandView nach dem Aufbau von sideStore
export let currentConfig = null;

export let pendingChanges = [];

export let activeLayerIndex = 0;

export let activeHandView = "both";

export let selectedKey = null;

export let serialPort = null;

// Hälfte am USB-Port: kommt aus DEVICE_INFO.side (null bis zur ersten Antwort auf GET_INFO)
export let serialSide = null;

export let bleConfigChar = null;

// Hälfte der BLE-Verbindung: kommt aus dem Config-Mode-Namen ("Dactyl Config L" = links)
export let bleSide = null;

export let isConfigModeActive = false;

export let isAutoSyncing = false;

export let isConnectingBle = false;

// Heatmap & WPM: Zähler bleiben lokal in diesem Browser-Profil (ein Schlüssel pro Hälfte, siehe Profil).
// Annahme: genau ein App-Fenster (main.js); ein zweites Fenster überschreibt den gespeicherten Stand.
// Matrix-Test: pro Hälfte, nur für die laufende Sitzung, nicht gespeichert.
export let heatmapEnabled = false;

export function setEditSide(value) {
  editSide = value;
}

export function setCurrentConfig(value) {
  currentConfig = value;
}

export function setPendingChanges(value) {
  pendingChanges = value;
}

export function setActiveLayerIndex(value) {
  activeLayerIndex = value;
}

export function setActiveHandView(value) {
  activeHandView = value;
}

export function setSelectedKey(value) {
  selectedKey = value;
}

export function setSerialPort(value) {
  serialPort = value;
}

export function setSerialSide(value) {
  serialSide = value;
}

export function setBleConfigChar(value) {
  bleConfigChar = value;
}

export function setBleSide(value) {
  bleSide = value;
}

export function setIsConfigModeActive(value) {
  isConfigModeActive = value;
}

export function setIsAutoSyncing(value) {
  isAutoSyncing = value;
}

export function setIsConnectingBle(value) {
  isConnectingBle = value;
}

export function setHeatmapEnabled(value) {
  heatmapEnabled = value;
}
