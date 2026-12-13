// =============================================================================
// Tasten-Heatmap & WPM-Anzeige
// =============================================================================

import * as Dactyl from "./dactyl.js";
import { activeProfile, configFor, showToast, sideStore, typingStatsFor } from "../app.js";
import { SIDE_PROFILES } from "./config-limits.js";
import { buildHeatmapCsv, computeLiveWpm, computeWpm, correctionShares, exportKeyPressStatsJson, FINGER_LABELS, fingerLoad, flushHistoryWindow, halfLoad, HEAT_LEVELS, heatLevel, heatmapCounts, maxKeyCount, resetKeyPressStats, serializeTypingStats, suggestCombos, suggestErgonomicSwaps, topCorrectedKeys, topSameFingerPairs, typingHistoryDays } from "./typing-stats.js";
import { openComboModal } from "./editor-events.js";
import { swapKeysByDrag } from "./editor.js";
import { activeLayerIndex, currentConfig, editSide, heatmapEnabled, setHeatmapEnabled } from "./state.js";

let heatmapPerLayer = false;
let heatmapErrors = false;
let heatmapSaveTimer = null;

export function loadStoredHeatmap(storageKey) {
  try {
    const raw = localStorage.getItem(storageKey);
    return raw ? JSON.parse(raw) : null;
  } catch (e) {
    return null;
  }
}

function saveHeatmapNow() {
  if (heatmapSaveTimer) {
    clearTimeout(heatmapSaveTimer);
    heatmapSaveTimer = null;
  }
  for (const side of Dactyl.SIDE_IDS) flushHistoryWindow(typingStatsFor(side), Date.now());
  try {
    for (const side of Dactyl.SIDE_IDS) {
      localStorage.setItem(SIDE_PROFILES[side].heatmapStorageKey, JSON.stringify(serializeTypingStats(typingStatsFor(side))));
    }
  } catch (e) {
    console.warn("Heatmap konnte nicht gespeichert werden:", e);
  }
}

function saveHeatmapSoon() {
  if (heatmapSaveTimer) return;
  heatmapSaveTimer = setTimeout(saveHeatmapNow, 1000);
}

// Ebene der Heatmap: null = alle Ebenen, sonst die angezeigte Ebene
function heatmapLayer() {
  return heatmapPerLayer ? activeLayerIndex : null;
}

function applyHeatClass(keyEl, counts, maxCount) {
  for (let i = 1; i <= HEAT_LEVELS; i++) keyEl.classList.remove(`heat-${i}`);
  const count = counts[`${keyEl.dataset.row}_${keyEl.dataset.col}`] || 0;
  const level = heatLevel(count, maxCount);
  if (heatmapEnabled && level) keyEl.classList.add(`heat-${level}`);
  if (heatmapEnabled && count > 0) keyEl.dataset.heatCount = String(count);
  else delete keyEl.dataset.heatCount;
}

// Stufe nach dem Anteil im Verhältnis zur Taste mit dem höchsten Anteil; die Zahl ist der Anteil in Prozent
function applyErrorClass(keyEl, shares, maxShare) {
  for (let i = 1; i <= HEAT_LEVELS; i++) keyEl.classList.remove(`heat-${i}`);
  const share = shares[`${keyEl.dataset.row}_${keyEl.dataset.col}`] || 0;
  const level = share > 0 ? heatLevel(share, maxShare) : 0;
  if (heatmapEnabled && level) keyEl.classList.add(`heat-${level}`);
  if (heatmapEnabled && share > 0) keyEl.dataset.heatCount = `${Math.round(share * 100)} %`;
  else delete keyEl.dataset.heatCount;
}

// Jede Hälfte färbt nach ihrer eigenen Statistik (alle Ebenen oder nur die angezeigte); im Modus
// Korrekturen nach dem Korrekturanteil (immer über alle Ebenen)
export function applyHeatmap() {
  const layer = heatmapLayer();
  for (const side of Dactyl.SIDE_IDS) {
    const stats = typingStatsFor(side);
    if (heatmapErrors) {
      const { shares, max } = correctionShares(stats);
      document.querySelectorAll(`.key-cap[data-side="${side}"]:not(.key-cap-spacer)`).forEach(el => applyErrorClass(el, shares, max));
      continue;
    }
    const counts = heatmapCounts(stats, layer);
    const maxCount = maxKeyCount(stats, layer);
    document.querySelectorAll(`.key-cap[data-side="${side}"]:not(.key-cap-spacer)`).forEach(el => applyHeatClass(el, counts, maxCount));
  }
}

function updateHeatmapLayerButton(btn) {
  btn.classList.toggle("active", heatmapPerLayer);
  btn.textContent = heatmapPerLayer ? "Aktuelle Ebene" : "Alle Ebenen";
}

// Live-WPM-Pille: gleitendes 10-s-Fenster über beide Hälften (computeLiveWpm), grau ohne Anschläge im Fenster
function updateLiveWpmPill(nowMs = Date.now()) {
  const textEl = document.getElementById("liveWpmText");
  const pill = document.getElementById("liveWpmPill");
  if (!textEl) return;
  const wpm = computeLiveWpm(Dactyl.SIDE_IDS.map(typingStatsFor), nowMs);
  textEl.textContent = String(wpm);
  if (pill) pill.classList.toggle("is-idle", wpm === 0);
}

// WPM und Anschläge der bearbeiteten Hälfte
export function updateTypingStatsUI() {
  // Ein abgelaufenes Tippfenster zählt auch ohne weiteren Anschlag; danach speichern
  if (Dactyl.SIDE_IDS.map(side => flushHistoryWindow(typingStatsFor(side), Date.now())).some(Boolean)) saveHeatmapSoon();
  const stats = typingStatsFor(editSide);
  const wpmEl = document.getElementById("liveWpm");
  const totalEl = document.getElementById("liveKeyTotal");
  if (wpmEl) wpmEl.textContent = String(computeWpm(stats, Date.now()));
  if (totalEl) totalEl.textContent = String(stats.total);
  updateLiveWpmPill();
  updateFingerLoadUI();
  updateTypingHistoryChart();
}

// Balkendiagramm der Anschläge je Tag der bearbeiteten Hälfte (typingHistory); Tooltip: Backspace und Median-WPM
function updateTypingHistoryChart() {
  const chart = document.getElementById("typingHistoryChart");
  if (!chart) return;
  const days = typingHistoryDays(typingStatsFor(editSide));
  const signature = JSON.stringify(days);
  if (chart.dataset.signature === signature) return; // unverändert: kein Neuaufbau
  chart.dataset.signature = signature;
  const max = days.reduce((m, d) => Math.max(m, d.keys), 0);
  chart.textContent = "";
  for (const d of days) {
    const bar = document.createElement("span");
    bar.className = "history-bar";
    bar.style.setProperty("--history-share", String(max ? Math.max(4, Math.round(d.keys / max * 100)) : 0));
    bar.title = `${d.day}: ${d.keys} Anschläge, ${d.backspaces} Backspace, Median ${d.medianWpm === null ? "-" : d.medianWpm + " WPM"}`;
    chart.appendChild(bar);
  }
}

function formatShare(share) {
  return `${(share * 100).toFixed(share > 0 && share < 0.1 ? 1 : 0)} %`;
}

function keyPositionLabel(id) {
  const [r, c] = id.split("_");
  return `R${r}C${c}`;
}

// Anteil je Hälfte und je Finger der bearbeiteten Hälfte, dazu die häufigsten Folgen eines Fingers
function updateFingerLoadUI() {
  const halvesEl = document.getElementById("fingerLoadHalves");
  const barsEl = document.getElementById("fingerLoadBars");
  const totalEl = document.getElementById("sameFingerTotal");
  const pairsEl = document.getElementById("sameFingerPairs");
  if (!halvesEl || !barsEl || !totalEl || !pairsEl) return;
  const sides = Dactyl.sidesInDisplayOrder();
  halvesEl.textContent = halfLoad(sides.map(side => ({ side, stats: typingStatsFor(side) })))
    .map(h => `${SIDE_PROFILES[h.side].label}: ${formatShare(h.share)}`).join(" · ");
  const stats = typingStatsFor(editSide);
  barsEl.textContent = "";
  for (const f of fingerLoad(stats)) {
    const row = document.createElement("span");
    row.className = "finger-load-row";
    row.title = `${FINGER_LABELS[f.finger]}: ${f.count} Anschläge`;
    row.textContent = `${FINGER_LABELS[f.finger]} ${formatShare(f.share)}`;
    row.style.setProperty("--finger-share", String(Math.round(f.share * 100)));
    barsEl.appendChild(row);
  }
  totalEl.textContent = String(stats.sameFingerTotal);
  pairsEl.textContent = topSameFingerPairs(stats)
    .map(p => `${keyPositionLabel(p.a)} ↔ ${keyPositionLabel(p.b)}: ${p.count}`).join(" · ");
  const topEl = document.getElementById("topCorrectedKeys");
  if (topEl) {
    topEl.textContent = topCorrectedKeys(stats)
      .map(k => `${keyPositionLabel(k.id)}: ${formatShare(k.share)} (${k.corrections}/${k.presses})`).join(" · ");
  }
  updateErgonomicSwapsUI(stats);
  updateComboSuggestionsUI(stats);
}

// Liste der Tausch-Vorschläge für Ebene 0; baut nur neu, wenn sich die Vorschläge ändern (der Timer ruft oft auf)
// Positionen getauschter Vorschläge je Hälfte: ihre Zähler gehören zur alten Taste, bis die Statistik zurückgesetzt wird
const ergonomicSwappedPositions = new Map();

function ergonomicSwappedFor(side) {
  if (!ergonomicSwappedPositions.has(side)) ergonomicSwappedPositions.set(side, new Set());
  return ergonomicSwappedPositions.get(side);
}

function updateErgonomicSwapsUI(stats) {
  const listEl = document.getElementById("ergonomicSwaps");
  if (!listEl) return;
  const posLabel = pos => keyPositionLabel(`${pos.r}_${pos.c}`);
  const actionLabel = pos => {
    const cell = currentConfig.layers[0][pos.r][pos.c];
    return (cell && cell.label) || "";
  };
  // Zeigt je Position die aktuelle Belegung (mit Anschlägen) und die Belegung nach dem Tausch, damit die
  // Auswirkung ohne weiteren Klick erkennbar ist: "Position: alt → neu (Anschläge)".
  const swaps = suggestErgonomicSwaps(stats, currentConfig, activeProfile(), undefined, ergonomicSwappedFor(editSide)).map(s => {
    const fromLabel = actionLabel(s.from);
    const toLabel = actionLabel(s.to);
    return {
      ...s,
      text: `${posLabel(s.from)}: ${fromLabel} → ${toLabel} (${s.fromCount}×)  ⇄  ${posLabel(s.to)}: ${toLabel} → ${fromLabel} (${s.toCount}×) · ${s.reason}`
    };
  });
  const signature = JSON.stringify(swaps);
  if (listEl.dataset.signature === signature) return;
  listEl.dataset.signature = signature;
  listEl.textContent = "";
  if (!swaps.length) {
    listEl.textContent = "Keine Vorschläge (zu wenige Anschläge oder keine freie Grundreihen-Taste).";
    return;
  }
  for (const s of swaps) {
    const row = document.createElement("div");
    row.className = "ergonomic-swap-row";
    const text = document.createElement("span");
    text.textContent = s.text;
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "hand-btn";
    btn.textContent = "Tauschen";
    btn.title = "Tauscht beide Tasten auf Ebene 0 (als ausstehende Änderung, mit Rückgängig)";
    btn.addEventListener("click", () => {
      const side = editSide;
      const ids = [`${s.from.r}_${s.from.c}`, `${s.to.r}_${s.to.c}`];
      const swapped = swapKeysByDrag(s.from.r, s.from.c, s.to.r, s.to.c, 0, () => {
        for (const id of ids) ergonomicSwappedFor(side).delete(id);
        updateFingerLoadUI();
      });
      if (!swapped) return;
      for (const id of ids) ergonomicSwappedFor(side).add(id);
      updateFingerLoadUI();
    });
    row.append(text, btn);
    listEl.appendChild(row);
  }
}

// Liste der Combo-Vorschläge aus den häufigsten Bigrammen; baut nur neu, wenn sich die Vorschläge ändern
function updateComboSuggestionsUI(stats) {
  const listEl = document.getElementById("comboSuggestions");
  if (!listEl) return;
  const cellLabel = pos => {
    const cell = currentConfig.layers[0][pos.r][pos.c];
    return `${keyPositionLabel(`${pos.r}_${pos.c}`)} ${(cell && cell.label) || ""}`.trim();
  };
  const suggestions = suggestCombos(stats, currentConfig, activeProfile()).map(s => ({
    ...s, text: `${cellLabel(s.a)} + ${cellLabel(s.b)} (${s.count}×) · Einzeltasten bleiben erhalten · Aktion wählst du im Dialog`
  }));
  const signature = JSON.stringify(suggestions);
  if (listEl.dataset.signature === signature) return;
  listEl.dataset.signature = signature;
  listEl.textContent = "";
  if (!suggestions.length) {
    listEl.textContent = "Keine Vorschläge (zu wenige Folgen oder alle Paare haben schon eine Combo).";
    return;
  }
  for (const s of suggestions) {
    const row = document.createElement("div");
    row.className = "ergonomic-swap-row";
    const text = document.createElement("span");
    text.textContent = s.text;
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "hand-btn";
    btn.textContent = "Combo anlegen";
    btn.title = "Öffnet den Combo-Dialog mit diesem Tastenpaar";
    btn.addEventListener("click", () => openComboModal({ a: s.a, b: s.b }));
    row.append(text, btn);
    listEl.appendChild(row);
  }
}

export function onTypingStatsChanged(side = editSide) {
  saveHeatmapSoon();
  // Die Live-WPM-Pille zählt beide Hälften, auch einen Anschlag der nicht bearbeiteten Hälfte
  if (side === editSide) updateTypingStatsUI();
  else updateLiveWpmPill();
  if (heatmapEnabled) applyHeatmap();
}

// Lädt die Zähler beider Hälften als CSV herunter (nur Zähler, siehe buildHeatmapCsv)
function downloadHeatmapCsv() {
  const config = {};
  for (const side of Dactyl.SIDE_IDS) config[side] = configFor(side);
  const csv = buildHeatmapCsv(Dactyl.SIDE_IDS.map(side => ({ side, stats: typingStatsFor(side) })), config);
  if (!csv || csv.split("\r\n").length <= 2) {
    showToast("Keine Anschläge gezählt: Es gibt nichts zu speichern.");
    return;
  }
  // BOM, damit Excel die Umlaute der Labels als UTF-8 liest
  const url = URL.createObjectURL(new Blob(["\uFEFF", csv], { type: "text/csv;charset=utf-8" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = `dactyl_heatmap_${new Date().toISOString().slice(0, 10)}.csv`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

// Lädt die Zähler beider Hälften als JSON herunter (nur Zähler, siehe exportKeyPressStatsJson)
function downloadKeyPressStatsJson() {
  const json = exportKeyPressStatsJson(Dactyl.SIDE_IDS.map(side => ({ side, stats: typingStatsFor(side) })));
  if (!json || !JSON.parse(json).totals.length) {
    showToast("Keine Anschläge gezählt: Es gibt nichts zu speichern.");
    return;
  }
  const url = URL.createObjectURL(new Blob([json], { type: "application/json" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = `dactyl_keypress_stats_${new Date().toISOString().slice(0, 10)}.json`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function initHeatmapUI() {
  const toggle = document.getElementById("btnToggleHeatmap");
  const reset = document.getElementById("btnResetHeatmap");
  const layerBtn = document.getElementById("btnHeatmapLayer");
  if (layerBtn) {
    updateHeatmapLayerButton(layerBtn);
    layerBtn.addEventListener("click", () => {
      heatmapPerLayer = !heatmapPerLayer;
      updateHeatmapLayerButton(layerBtn);
      applyHeatmap();
    });
  }
  const errorsBtn = document.getElementById("btnHeatmapErrors");
  if (errorsBtn) {
    errorsBtn.addEventListener("click", () => {
      heatmapErrors = !heatmapErrors;
      errorsBtn.classList.toggle("active", heatmapErrors);
      if (layerBtn) layerBtn.disabled = heatmapErrors; // der Modus zählt immer über alle Ebenen
      applyHeatmap();
    });
  }
  const csvBtn = document.getElementById("btnHeatmapCsv");
  if (csvBtn) csvBtn.addEventListener("click", downloadHeatmapCsv);
  const jsonBtn = document.getElementById("btnKeyPressJson");
  if (jsonBtn) jsonBtn.addEventListener("click", downloadKeyPressStatsJson);
  if (toggle) {
    toggle.addEventListener("click", () => {
      setHeatmapEnabled(!heatmapEnabled);
      toggle.classList.toggle("active", heatmapEnabled);
      document.getElementById("matrixGrid").classList.toggle("heatmap-on", heatmapEnabled);
      applyHeatmap();
    });
  }
  if (reset) {
    reset.addEventListener("click", () => {
      const profile = activeProfile();
      if (!confirm(`Tasten-Statistik (Heatmap, Anschläge und Verlauf der letzten 60 Tage) der ${profile.label} zurücksetzen?`)) return;
      ergonomicSwappedFor(editSide).clear();
      sideStore.save(editSide, { typingStats: resetKeyPressStats(typingStatsFor(editSide)) });
      if (heatmapSaveTimer) saveHeatmapNow();
      try { localStorage.removeItem(profile.heatmapStorageKey); } catch (e) {}
      updateTypingStatsUI();
      applyHeatmap();
    });
  }
  // Ausstehende Zähler beim Schließen der App sofort sichern
  window.addEventListener("beforeunload", () => {
    if (heatmapSaveTimer) saveHeatmapNow();
  });
  updateTypingStatsUI();
  // WPM fällt ohne neue Anschläge über das gleitende Fenster wieder ab
  setInterval(updateTypingStatsUI, 2000);
}
