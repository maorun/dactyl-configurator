// =============================================================================
// Layout-Profile: mehrere benannte Layouts pro Hälfte lokal speichern und laden
// (GET/POST /api/profiles?side=L|R, Datei layout_profiles*.json im Datenverzeichnis).
// Darunter die automatischen Backups vor Sync und Flash (GET /api/backups?side=L|R).
// =============================================================================

import { activeProfile, applySettingsToInputs, markPendingSync, saveConfigToServer, showToast } from "../app.js";
import { SIDE_PROFILES } from "./config-limits.js";
import { normalizeConfig, validateConfigShape } from "./config-model.js";
import { diffConfigs } from "./layout-diff.js";
import { findLayoutProfileIndex, MAX_LAYOUT_PROFILES, removeLayoutProfile, sanitizeLayoutProfileName, upsertLayoutProfile } from "./layout-profiles.js";
import { diffFlowActive, setDiffFlowActive, showSyncDiffDialog } from "./config-sync.js";
import { renderLayerButtons, renderMatrix, updateInspector } from "./editor.js";
import { renderCombosTable } from "./combos-table-ui.js";
import { connectSerial, disconnectSerial } from "./serial.js";
import { currentConfig, editSide, selectedKey, serialPort, setCurrentConfig } from "./state.js";

// Profilliste der Hälfte, für die der Dialog offen ist (null = Dialog geschlossen oder Liste nicht geladen)
let layoutProfilesSide = null;
let layoutProfiles = null;
// Revision der Profildatei beim letzten Lesen oder Schreiben: der Server lehnt einen veralteten Stand mit 409 ab
let layoutProfilesRevision = 0;
// Zählt Schreibzugriffe je Hälfte: ein Lesen, das vor einem Schreibzugriff derselben Hälfte begann, darf dessen
// Ergebnis nicht überschreiben. Ein Schreibzugriff auf die andere Hälfte verwirft das Lesen nicht.
const layoutProfilesWriteSeq = {};
// Revision, für die die Meldung über übersprungene Profile schon erschien (je Hälfte): nur einmal pro Stand
const layoutProfilesSkippedShown = {};
// Jede Schreibaktion sendet die ganze Liste: während eine läuft, startet keine zweite auf veraltetem Stand
let layoutProfilesBusy = false;

// Automatische Backups der Hälfte, für die der Dialog offen ist (server.py legt sie vor Sync und Flash an)
let layoutBackups = null;
// Zählt das Öffnen des Dialogs: ein Lesen aus einem früheren Öffnen darf die Liste nicht überschreiben
let layoutBackupsSeq = 0;
const BACKUP_REASON_LABELS = { sync: "vor Sync", flash: "vor Flash" };

// NVS-Sicherungen der Hälfte, für die der Dialog offen ist (server.py sichert vor jedem Flash)
let nvsBackups = null;
let nvsBackupsSeq = 0;

function setLayoutProfilesBusy(busy, statusText = "Speichert …") {
  layoutProfilesBusy = busy;
  const modal = document.getElementById("layoutProfilesModal");
  if (modal) modal.querySelectorAll(".modal-body button").forEach(btn => { btn.disabled = busy; });
  if (busy) setLayoutProfilesStatus(statusText);
  else if (layoutProfiles) renderLayoutProfiles();
}

// Liefert { profiles, revision, skipped }; skipped nennt Profile, die der Server als ungültig übersprungen hat
async function fetchLayoutProfiles(side) {
  const res = await fetch(`/api/profiles?side=${side}`);
  let data = null;
  try { data = await res.json(); } catch (_) {}
  if (!res.ok) throw new Error((data && data.error) || `HTTP ${res.status}`);
  if (!data || !Array.isArray(data.profiles)) throw new Error("Antwort des Servers enthält keine Profilliste.");
  return {
    profiles: data.profiles,
    revision: Number.isInteger(data.revision) ? data.revision : 0,
    skipped: Array.isArray(data.skipped) ? data.skipped : []
  };
}

// Gibt die neue Revision zurück. HTTP 409: ein anderes Fenster hat die Liste inzwischen geändert.
async function storeLayoutProfiles(side, profiles, revision) {
  const res = await fetch(`/api/profiles?side=${side}`, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ profiles, revision })
  });
  let data = null;
  try { data = await res.json(); } catch (_) {}
  layoutProfilesWriteSeq[side] = (layoutProfilesWriteSeq[side] || 0) + 1;
  if (!res.ok) {
    const err = new Error((data && data.error) || `HTTP ${res.status}`);
    err.conflict = res.status === 409;
    throw err;
  }
  return data && Number.isInteger(data.revision) ? data.revision : revision + 1;
}

function setLayoutProfilesStatus(text) {
  const el = document.getElementById("layoutProfilesStatus");
  if (el) el.textContent = text;
}

function renderLayoutProfiles() {
  const list = document.getElementById("layoutProfilesList");
  if (!list) return;
  list.replaceChildren();
  if (!layoutProfiles) {
    if (layoutProfilesBusy) setLayoutProfilesBusy(true);
    return;
  }
  if (layoutProfiles.length === 0) {
    setLayoutProfilesStatus(`Noch kein Profil für die ${SIDE_PROFILES[layoutProfilesSide].label} gespeichert.`);
    if (layoutProfilesBusy) setLayoutProfilesBusy(true);
    return;
  }
  setLayoutProfilesStatus(`${layoutProfiles.length} von ${MAX_LAYOUT_PROFILES} Profilen der ${SIDE_PROFILES[layoutProfilesSide].label}.`);
  layoutProfiles.forEach(entry => {
    const li = document.createElement("li");
    const name = document.createElement("strong");
    name.textContent = entry.name;
    const time = document.createElement("span");
    time.className = "layout-profile-time";
    const date = new Date(entry.savedAt);
    time.textContent = Number.isNaN(date.getTime()) ? "" : date.toLocaleString();
    const btnLoad = document.createElement("button");
    btnLoad.className = "btn btn-outline btn-sm";
    btnLoad.textContent = "Laden";
    btnLoad.addEventListener("click", () => loadLayoutProfile(entry.name));
    const btnDelete = document.createElement("button");
    btnDelete.className = "btn btn-danger btn-sm";
    btnDelete.textContent = "Löschen";
    btnDelete.addEventListener("click", () => deleteLayoutProfile(entry.name));
    li.append(name, time, btnLoad, btnDelete);
    list.appendChild(li);
  });
  // Neu gerenderte Knöpfe übernehmen eine laufende Sperre (Dialog während eines Schreibzugriffs neu geöffnet)
  if (layoutProfilesBusy) setLayoutProfilesBusy(true);
}

async function openLayoutProfilesDialog() {
  const modal = document.getElementById("layoutProfilesModal");
  if (!modal) return;
  const side = editSide;
  layoutProfilesSide = side;
  layoutProfiles = null;
  document.getElementById("layoutProfilesTitle").textContent = `Layout-Profile · ${activeProfile().label}`;
  document.getElementById("layoutProfileNameInput").value = "";
  renderLayoutProfiles();
  if (!layoutProfilesBusy) setLayoutProfilesStatus("Profile werden geladen …");
  modal.style.display = "flex";
  await Promise.all([reloadLayoutProfiles(side), reloadLayoutBackups(side), reloadNvsBackups(side)]);
}

// Liest die Liste der Hälfte (neu) vom Server, z. B. nach dem Öffnen oder nach einem Konflikt (HTTP 409)
async function reloadLayoutProfiles(side) {
  const seq = layoutProfilesWriteSeq[side] || 0;
  const stale = () => layoutProfilesSide !== side || seq !== (layoutProfilesWriteSeq[side] || 0);
  try {
    const loaded = await fetchLayoutProfiles(side);
    if (stale()) return;
    layoutProfiles = loaded.profiles;
    layoutProfilesRevision = loaded.revision;
    renderLayoutProfiles();
    const shownKey = `${loaded.revision}:${loaded.skipped.length}`;
    if (loaded.skipped.length && layoutProfilesSkippedShown[side] !== shownKey) {
      layoutProfilesSkippedShown[side] = shownKey;
      alert(`Ungültige Profile übersprungen (das nächste Speichern entfernt sie):\n${loaded.skipped.join("\n")}`);
    }
  } catch (e) {
    if (stale()) return;
    setLayoutProfilesStatus(`⚠️ Profile konnten nicht geladen werden: ${e.message}`);
  }
}

// Liest die Backups der Hälfte vom Server (neueste zuerst)
async function reloadLayoutBackups(side) {
  const seq = ++layoutBackupsSeq;
  layoutBackups = null;
  renderLayoutBackups();
  setLayoutBackupsStatus("Backups werden geladen …");
  try {
    const res = await fetch(`/api/backups?side=${side}`);
    let data = null;
    try { data = await res.json(); } catch (_) {}
    if (!res.ok) throw new Error((data && data.error) || `HTTP ${res.status}`);
    if (!data || !Array.isArray(data.backups)) throw new Error("Antwort des Servers enthält keine Backup-Liste.");
    if (seq !== layoutBackupsSeq || layoutProfilesSide !== side) return;
    layoutBackups = data.backups;
    renderLayoutBackups(Number.isInteger(data.skipped) ? data.skipped : 0, data.pinsUnreadable === true);
  } catch (e) {
    if (seq !== layoutBackupsSeq || layoutProfilesSide !== side) return;
    setLayoutBackupsStatus(`⚠️ Backups konnten nicht geladen werden: ${e.message}`);
  }
}

function setLayoutBackupsStatus(text) {
  const el = document.getElementById("layoutBackupsStatus");
  if (el) el.textContent = text;
}

function renderLayoutBackups(skipped = 0, pinsUnreadable = false) {
  const list = document.getElementById("layoutBackupsList");
  if (!list) return;
  list.replaceChildren();
  if (!layoutBackups) return;
  const skippedText = skipped ? ` ${skipped} unlesbare übersprungen.` : "";
  if (layoutBackups.length === 0) {
    setLayoutBackupsStatus(`Noch kein Backup. Der nächste Sync oder Flash legt eines an.${skippedText}`);
    return;
  }
  setLayoutBackupsStatus(`${layoutBackups.length} Stände vor einem Sync oder Flash (angeheftete bleiben erhalten).${skippedText}${pinsUnreadable ? " ⚠️ Die Pin-Datei ist unlesbar: die Rotation ist angehalten, bis du ein Backup erneut anheftest." : ""}`);
  layoutBackups.forEach(entry => {
    const li = document.createElement("li");
    const name = document.createElement("strong");
    const date = new Date(entry.savedAt);
    name.textContent = Number.isNaN(date.getTime()) ? entry.id : date.toLocaleString();
    const reason = document.createElement("span");
    reason.className = "layout-profile-time";
    reason.textContent = BACKUP_REASON_LABELS[entry.reason] || "";
    const btnLoad = document.createElement("button");
    btnLoad.className = "btn btn-outline btn-sm";
    btnLoad.textContent = "Laden";
    btnLoad.addEventListener("click", () => loadLayoutBackup(entry.id));
    const btnPin = document.createElement("button");
    btnPin.className = "btn btn-outline btn-sm";
    btnPin.textContent = entry.pinned ? "📌 Lösen" : "📌 Anheften";
    btnPin.title = entry.pinned
      ? "Backup nicht mehr anheften: die Rotation darf es löschen."
      : "Backup anheften: die Rotation löscht es nie (höchstens 10 je Hälfte).";
    btnPin.addEventListener("click", () => toggleLayoutBackupPin(entry.id, !entry.pinned));
    li.append(name, reason, btnLoad, btnPin);
    list.appendChild(li);
  });
  if (layoutProfilesBusy) setLayoutProfilesBusy(true);
}

// Heftet ein Backup an oder löst es (POST /api/backups?side=..&pin=<id> | &unpin=<id>) und lädt die Liste neu
async function toggleLayoutBackupPin(id, pin) {
  const side = layoutProfilesSide;
  if (layoutProfilesBusy) return;
  try {
    const res = await fetch(`/api/backups?side=${side}&${pin ? "pin" : "unpin"}=${encodeURIComponent(id)}`, { method: "POST" });
    let data = null;
    try { data = await res.json(); } catch (_) {}
    if (!res.ok) throw new Error((data && data.error) || `HTTP ${res.status}`);
  } catch (e) {
    if (layoutProfilesSide === side) setLayoutBackupsStatus(`⚠️ Anheften fehlgeschlagen: ${e.message}`);
    return;
  }
  if (layoutProfilesSide === side) await reloadLayoutBackups(side);
}

// Ersetzt die Belegung der Hälfte durch ein Backup (wie ein Profil)
function loadLayoutBackup(id) {
  const side = layoutProfilesSide;
  if (!layoutBackups || layoutProfilesBusy || side !== editSide) return;
  const entry = layoutBackups.find(b => b.id === id);
  if (!entry) return;
  const date = new Date(entry.savedAt);
  const label = Number.isNaN(date.getTime()) ? entry.id : date.toLocaleString();
  return applyLayoutSnapshot(entry.config, `Backup vom ${label}`, {
    type: "backup_load", title: "Backup geladen", description: label
  });
}

// Liest die NVS-Sicherungen der Hälfte vom Server (neueste zuerst)
async function reloadNvsBackups(side) {
  const seq = ++nvsBackupsSeq;
  nvsBackups = null;
  renderNvsBackups();
  setNvsBackupsStatus("NVS-Sicherungen werden geladen …");
  try {
    const res = await fetch(`/api/nvs_backups?side=${side}`);
    let data = null;
    try { data = await res.json(); } catch (_) {}
    if (!res.ok) throw new Error((data && data.error) || `HTTP ${res.status}`);
    if (!data || !Array.isArray(data.backups)) throw new Error("Antwort des Servers enthält keine NVS-Backup-Liste.");
    if (seq !== nvsBackupsSeq || layoutProfilesSide !== side) return;
    nvsBackups = data.backups;
    renderNvsBackups();
  } catch (e) {
    if (seq !== nvsBackupsSeq || layoutProfilesSide !== side) return;
    setNvsBackupsStatus(`⚠️ NVS-Sicherungen konnten nicht geladen werden: ${e.message}`);
  }
}

function setNvsBackupsStatus(text) {
  const el = document.getElementById("nvsBackupsStatus");
  if (el) el.textContent = text;
}

function renderNvsBackups() {
  const list = document.getElementById("nvsBackupsList");
  if (!list) return;
  list.replaceChildren();
  if (!nvsBackups) return;
  if (nvsBackups.length === 0) {
    setNvsBackupsStatus("Noch keine NVS-Sicherung. Der nächste Flash legt eine an.");
    return;
  }
  setNvsBackupsStatus(`Die letzten ${nvsBackups.length} NVS-Sicherungen (Tastenbelegung & Bluetooth-Bond).`);
  nvsBackups.forEach(entry => {
    const li = document.createElement("li");
    const name = document.createElement("strong");
    const date = new Date(entry.savedAt);
    const hasValidDate = !Number.isNaN(date.getTime());
    name.textContent = hasValidDate ? date.toLocaleString() : entry.id;
    const meta = document.createElement("span");
    meta.className = "layout-profile-time";
    meta.textContent = hasValidDate ? entry.id : "";
    const btnRestore = document.createElement("button");
    btnRestore.className = "btn btn-outline btn-sm";
    btnRestore.textContent = "Zurückschreiben";
    btnRestore.addEventListener("click", () => restoreNvsBackup(entry.id));
    li.append(name, meta, btnRestore);
    list.appendChild(li);
  });
  if (layoutProfilesBusy) setLayoutProfilesBusy(true);
}

// Schreibt eine NVS-Sicherung der Hälfte per USB zurück
async function restoreNvsBackup(id) {
  const side = layoutProfilesSide;
  if (!nvsBackups || layoutProfilesBusy || side !== editSide) return;
  const entry = nvsBackups.find(b => b.id === id);
  if (!entry) return;
  const date = new Date(entry.savedAt);
  const label = Number.isNaN(date.getTime()) ? entry.id : date.toLocaleString();
  const profile = SIDE_PROFILES[side];
  if (!confirm(`NVS-Sicherung vom ${label} auf die ${profile.label} zurückschreiben?\n\nDie Hälfte muss per USB angeschlossen sein. Der aktuelle Stand wird vor dem Schreiben gesichert.`)) {
    return;
  }
  const hadSerial = !!serialPort;
  if (hadSerial) {
    try {
      await disconnectSerial();
    } catch (_) {}
  }
  setLayoutProfilesBusy(true, "Schreibt NVS zurück …");
  setNvsBackupsStatus(`Schreibe Sicherung ${entry.id} auf ${profile.label} zurück …`);
  try {
    const res = await fetch(`/api/nvs_restore?side=${side}`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ id: entry.id })
    });
    let data = null;
    try { data = await res.json(); } catch (_) {}
    if (!res.ok || !data || !data.success) {
      throw new Error((data && data.error) || `HTTP ${res.status}`);
    }
    showToast(`✅ NVS-Sicherung auf die ${profile.label} zurückgeschrieben.`);
    alert(`✅ NVS-Sicherung erfolgreich auf die ${profile.label} zurückgeschrieben!\n\nDas Board wurde neu gestartet.`);
    if (layoutProfilesSide === side) await reloadNvsBackups(side);
  } catch (e) {
    alert(`NVS-Sicherung konnte nicht zurückgeschrieben werden:\n${e.message}`);
    if (layoutProfilesSide === side) setNvsBackupsStatus(`⚠️ Zurückschreiben fehlgeschlagen: ${e.message}`);
  } finally {
    setLayoutProfilesBusy(false);
    if (hadSerial) {
      try {
        await connectSerial({ reuseGrantedPort: true });
      } catch (err) {
        console.warn("Serial reconnect nach NVS-Restore fehlgeschlagen:", err);
      }
    }
  }
}

function closeLayoutProfilesDialog() {
  const modal = document.getElementById("layoutProfilesModal");
  if (modal) modal.style.display = "none";
  layoutProfilesSide = null;
  layoutProfiles = null;
  layoutBackups = null;
  nvsBackups = null;
}

// Speichert die aktuelle Config der Hälfte unter dem eingegebenen Namen (gleicher Name: Rückfrage, dann ersetzen)
async function saveLayoutProfileFromUI() {
  const side = layoutProfilesSide;
  if (!layoutProfiles || layoutProfilesBusy || side !== editSide) return;
  const input = document.getElementById("layoutProfileNameInput");
  let result;
  try {
    result = upsertLayoutProfile(layoutProfiles, input.value, currentConfig, new Date().toISOString());
  } catch (e) {
    alert(e.message);
    return;
  }
  const name = sanitizeLayoutProfileName(input.value);
  if (result.replaced && !confirm(`Profil "${name}" überschreiben?`)) return;
  setLayoutProfilesBusy(true);
  let revision;
  try {
    revision = await storeLayoutProfiles(side, result.profiles, layoutProfilesRevision);
    // Neue Liste vor dem Entsperren übernehmen: setLayoutProfilesBusy(false) rendert sonst die alte Liste
    if (layoutProfilesSide === side) {
      layoutProfiles = result.profiles;
      layoutProfilesRevision = revision;
    }
  } catch (e) {
    alert(`Profil konnte nicht gespeichert werden: ${e.message}`);
    // Konflikt, oder der Dialog wurde während des Schreibens neu geöffnet (sein Lesen wurde verworfen)
    if ((e.conflict || !layoutProfiles) && layoutProfilesSide === side) await reloadLayoutProfiles(side);
    return;
  } finally {
    setLayoutProfilesBusy(false);
  }
  if (layoutProfilesSide !== side) return;
  input.value = "";
  showToast(`💾 Profil "${name}" gespeichert.`);
}

// Ersetzt die Belegung der Hälfte durch das Profil. Wie ein Import: vorgemerkte Snapshot-Änderung mit Rückgängig.
function loadLayoutProfile(name) {
  const side = layoutProfilesSide;
  if (!layoutProfiles || layoutProfilesBusy || side !== editSide) return;
  const entry = layoutProfiles[findLayoutProfileIndex(layoutProfiles, name)];
  if (!entry) return;
  return applyLayoutSnapshot(entry.config, `Profil "${entry.name}"`, {
    type: "profile_load", title: "Layout-Profil geladen", description: entry.name
  });
}

// Gemeinsam für Profil und Backup: prüfen, Diff zeigen, nach "Laden" ersetzen und als Snapshot-Änderung vormerken.
// "Abbrechen" ändert nichts und merkt nichts vor.
async function applyLayoutSnapshot(config, what, change) {
  // diffFlowActive sperrt den gemeinsamen Diff-Dialog: kein zweiter Ablauf (Speichern, Vom Gerät laden, Laden) gleichzeitig
  if (diffFlowActive) {
    showToast("Ein Vergleich läuft noch. Bitte danach erneut laden.");
    return;
  }
  const profile = activeProfile();
  const side = editSide;
  let target;
  try {
    validateConfigShape(config, profile);
    target = normalizeConfig(JSON.parse(JSON.stringify(config)), profile);
  } catch (e) {
    alert(`${what} ist ungültig: ${e.message}`);
    return;
  }
  const localBefore = JSON.stringify(currentConfig);
  let confirmed;
  setDiffFlowActive(true);
  try {
    const { diff, settingsRows } = diffConfigs(currentConfig, target, profile);
    confirmed = await showSyncDiffDialog(profile, diff, { mode: "load", settingsRows, subject: what });
  } catch (e) {
    // Die Klick-Handler warten nicht auf das Ergebnis: ein Fehler im Vergleich darf keine unbehandelte Rejection werden
    alert(`${what} konnte nicht verglichen werden: ${e.message} Nichts geladen.`);
    return;
  } finally {
    setDiffFlowActive(false);
  }
  if (!confirmed) {
    showToast("Laden abgebrochen. Die lokale Belegung bleibt unverändert.");
    return;
  }
  // Während des Dialogs kann die bearbeitete Hälfte wechseln oder sich die lokale Belegung ändern: dann nichts ersetzen
  if (side !== editSide || JSON.stringify(currentConfig) !== localBefore) {
    showToast("Die lokale Belegung hat sich während des Vergleichs geändert. Nichts geladen.", 6000);
    return;
  }
  const oldConfig = JSON.parse(JSON.stringify(currentConfig));
  const rerender = () => {
    applySettingsToInputs(currentConfig.settings);
    renderLayerButtons();
    renderMatrix();
    renderCombosTable();
    if (selectedKey) updateInspector(selectedKey.r, selectedKey.c);
    saveConfigToServer();
  };
  setCurrentConfig(target);
  rerender();
  markPendingSync({
    ...change,
    snapshot: true,
    pairs: true,
    macros: true,
    revert: () => {
      setCurrentConfig(oldConfig);
      rerender();
    }
  });
  closeLayoutProfilesDialog();
}

async function deleteLayoutProfile(name) {
  const side = layoutProfilesSide;
  if (!layoutProfiles || layoutProfilesBusy) return;
  if (!confirm(`Profil "${name}" löschen?`)) return;
  const profiles = removeLayoutProfile(layoutProfiles, name);
  setLayoutProfilesBusy(true);
  let revision;
  try {
    revision = await storeLayoutProfiles(side, profiles, layoutProfilesRevision);
    if (layoutProfilesSide === side) {
      layoutProfiles = profiles;
      layoutProfilesRevision = revision;
    }
  } catch (e) {
    alert(`Profil konnte nicht gelöscht werden: ${e.message}`);
    if ((e.conflict || !layoutProfiles) && layoutProfilesSide === side) await reloadLayoutProfiles(side);
    return;
  } finally {
    setLayoutProfilesBusy(false);
  }
}

export function initLayoutProfilesUI() {
  const btnOpen = document.getElementById("btnLayoutProfiles");
  if (!btnOpen) return;
  btnOpen.addEventListener("click", openLayoutProfilesDialog);
  document.getElementById("btnCloseLayoutProfiles").addEventListener("click", closeLayoutProfilesDialog);
  document.getElementById("btnSaveLayoutProfile").addEventListener("click", saveLayoutProfileFromUI);
  document.getElementById("layoutProfileNameInput").addEventListener("keydown", e => {
    if (e.key === "Enter") saveLayoutProfileFromUI();
  });
}
