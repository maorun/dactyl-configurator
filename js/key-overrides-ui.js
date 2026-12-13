// =============================================================================
// Tasten-Überschreibungen (Modifier + Taste ergibt eine andere Taste), nur auf dem Master
// =============================================================================

import { activeProfile, markPendingSync, saveConfigToServer, showToast } from "../app.js";
import { isKeyOverrideMember, isValidKeyOverride, keyOverrideLabel, normalizeKeyOverride } from "./config-model.js";
import { renderMatrix } from "./editor.js";
import { keycodeLabel } from "./key-pairs-ui.js";
import { KEYCODES, KEY_OVERRIDE_MODS, MAX_KEY_OVERRIDES } from "./keycodes.js";
import { currentConfig } from "./state.js";

// Karte nur für die Hälfte mit HID-Dienst: die andere Hälfte hat keine Liste
function keyOverridesAvailable() {
  return !!activeProfile().master;
}

function selectedOverrideMods() {
  return Object.keys(KEY_OVERRIDE_MODS).filter(m => {
    const box = document.getElementById(`keyOverrideMod_${m}`);
    return box && box.checked;
  });
}

function selectedOverrideLayerMask() {
  let mask = 0;
  document.querySelectorAll(".override-layer-check").forEach(cb => { if (cb.checked) mask |= 1 << parseInt(cb.value, 10); });
  return mask;
}

export function renderKeyOverrides() {
  const card = document.getElementById("keyOverridesSection");
  const tbody = document.getElementById("keyOverridesTableBody");
  const empty = document.getElementById("emptyKeyOverridesState");
  if (!card || !tbody || !empty) return;
  card.style.display = keyOverridesAvailable() ? "" : "none";
  tbody.innerHTML = "";
  const list = currentConfig.keyOverrides || [];
  empty.style.display = list.length ? "none" : "block";
  list.forEach((o, i) => {
    const tr = document.createElement("tr");
    tr.dataset.overrideIndex = String(i);
    [String(i), keyOverrideLabel(o, keycodeLabel)].forEach(text => {
      const td = document.createElement("td");
      td.textContent = text;
      tr.appendChild(td);
    });
    const tdDel = document.createElement("td");
    const delBtn = document.createElement("button");
    delBtn.className = "btn btn-danger btn-sm";
    delBtn.textContent = "Löschen";
    delBtn.addEventListener("click", () => deleteKeyOverride(i));
    tdDel.appendChild(delBtn);
    tr.appendChild(tdDel);
    tbody.appendChild(tr);
  });
}

function addKeyOverrideFromUI() {
  const override = {
    mods: selectedOverrideMods(),
    key: document.getElementById("keyOverrideKeySelect").value,
    replacement: document.getElementById("keyOverrideReplacementSelect").value
  };
  const strictBox = document.getElementById("keyOverrideStrict");
  if (strictBox && strictBox.checked) override.strict = true;
  const layerMask = selectedOverrideLayerMask();
  if (layerMask === 0) {
    showToast("Bitte mindestens eine Ebene wählen.");
    return;
  }
  override.layerMask = layerMask;
  if (!isValidKeyOverride(override)) {
    showToast("Bitte mindestens einen Modifier und zwei normale Tasten (keine Modifier) wählen.");
    return;
  }
  if (!currentConfig.keyOverrides) currentConfig.keyOverrides = [];
  if (currentConfig.keyOverrides.length >= MAX_KEY_OVERRIDES) {
    alert(`Maximal ${MAX_KEY_OVERRIDES} Überschreibungen werden von der Firmware unterstützt.`);
    return;
  }
  const entry = normalizeKeyOverride(override);
  currentConfig.keyOverrides.push(entry);
  if (strictBox) strictBox.checked = false;
  const idx = currentConfig.keyOverrides.length - 1;
  renderKeyOverrides();
  // Die Layout-Prüfung (override-key-unmapped) hängt von der Liste ab und zeichnet sich mit der Matrix neu
  renderMatrix();
  saveConfigToServer();
  markPendingSync({
    type: "key_override",
    title: `Überschreibung ${idx} hinzugefügt`,
    description: keyOverrideLabel(entry, keycodeLabel),
    revert: () => {
      if (currentConfig.keyOverrides.length === idx + 1) currentConfig.keyOverrides.pop();
      renderKeyOverrides();
      renderMatrix();
      saveConfigToServer();
    }
  });
}

function deleteKeyOverride(idx) {
  const list = currentConfig.keyOverrides || [];
  if (idx < 0 || idx >= list.length) return;
  const removed = list[idx];
  currentConfig.keyOverrides = list.filter((_, i) => i !== idx);
  renderKeyOverrides();
  // Die Layout-Prüfung (override-key-unmapped) hängt von der Liste ab und zeichnet sich mit der Matrix neu
  renderMatrix();
  saveConfigToServer();
  markPendingSync({
    type: "key_override",
    title: `Überschreibung ${idx} gelöscht`,
    description: keyOverrideLabel(removed, keycodeLabel),
    revert: () => {
      currentConfig.keyOverrides.splice(Math.min(idx, currentConfig.keyOverrides.length), 0, removed);
      renderKeyOverrides();
      renderMatrix();
      saveConfigToServer();
    }
  });
}

export function initKeyOverridesUI() {
  const keySel = document.getElementById("keyOverrideKeySelect");
  const replSel = document.getElementById("keyOverrideReplacementSelect");
  if (!keySel || !replSel) return;
  // Nur normale Tasten: keine Modifier, Layer-, Paar- oder Makro-Codes
  [keySel, replSel].forEach(select => {
    select.innerHTML = "";
    KEYCODES.forEach(group => {
      const optgroup = document.createElement("optgroup");
      optgroup.label = group.group;
      group.keys.filter(k => isKeyOverrideMember(k.code)).forEach(k => {
        const opt = document.createElement("option");
        opt.value = k.code;
        opt.textContent = `${k.label} (${k.code})`;
        optgroup.appendChild(opt);
      });
      if (optgroup.children.length) select.appendChild(optgroup);
    });
  });
  keySel.value = "KEY_BACKSPACE";
  replSel.value = "KEY_DELETE";
  document.getElementById("keyOverrideMod_shift").checked = true;
  document.getElementById("btnAddKeyOverride").addEventListener("click", addKeyOverrideFromUI);
  renderKeyOverrides();
}
