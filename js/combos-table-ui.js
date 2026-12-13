// Combo-Tabelle im Editor: Zeilen, Ebenen- und Fenster-Spalte, Löschen.

import { renderAltRepeats } from "./alt-repeats-ui.js";
import { COMBO_ALL_LAYERS, comboLayerMask, comboMaskLayers, comboThirdKey, comboWindowMs } from "./combo-model.js";
import { comboKeyBadgeText } from "./combos-ui.js";
import { deleteCombo } from "./editor-events.js";
import { renderActionSearch } from "./editor.js";
import { renderKeyOverrides } from "./key-overrides-ui.js";
import { renderKeyPairs } from "./key-pairs-ui.js";
import { renderLeaderSequences } from "./leader-ui.js";
import { renderMacros } from "./macros-ui.js";
import { currentConfig } from "./state.js";

// Spalte "Ebenen" der Combo-Tabelle: "Alle" oder die Liste der Ebenen der Maske
function comboLayersText(combo) {
  const mask = comboLayerMask(combo);
  return mask === COMBO_ALL_LAYERS ? "Alle" : comboMaskLayers(mask).join(", ");
}

// Spalte "Fenster" der Combo-Tabelle: das eigene Fenster in ms oder "Global" (comboTimeoutMs)
function comboWindowText(combo) {
  const ms = comboWindowMs(combo);
  return ms ? `${ms} ms` : "Global";
}

export function renderCombosTable() {
  // Tastenpaare, Überschreibungen und Makros liegen im selben Tab und ändern sich bei Laden, Import und Undo zusammen mit den Combos
  renderKeyPairs();
  renderKeyOverrides();
  renderLeaderSequences();
  renderAltRepeats();
  renderMacros();
  renderActionSearch();
  const tbody = document.getElementById("combosTableBody");
  const emptyState = document.getElementById("emptyCombosState");
  tbody.innerHTML = "";

  if (currentConfig.combos.length === 0) {
    emptyState.style.display = "block";
    return;
  }
  emptyState.style.display = "none";

  currentConfig.combos.forEach((combo, comboIndex) => {
    const tr = document.createElement("tr");
    tr.dataset.comboIndex = String(comboIndex);

    const behaviorName = {
      "MODIFIER_HOLD": "Modifier Hold (z.B. Strg/Alt halten)",
      "KEY_PRESS": "Einzeltaste senden (z.B. Escape/Enter)",
      "LAYER_TOGGLE": "Layer Umschalten"
    }[combo.behavior] || combo.behavior || "";

    const td1 = document.createElement("td");
    const badge1 = document.createElement("span");
    badge1.className = "combo-key-badge";
    badge1.textContent = comboKeyBadgeText(combo, 0, (combo.key1 && combo.key1.label) || `R${combo.key1?.r ?? 0}C${combo.key1?.c ?? 0}`);
    td1.appendChild(badge1);

    const tdPlus = document.createElement("td");
    const plusStrong = document.createElement("strong");
    plusStrong.textContent = "+";
    tdPlus.appendChild(plusStrong);

    const td2 = document.createElement("td");
    const badge2 = document.createElement("span");
    badge2.className = "combo-key-badge";
    badge2.textContent = comboKeyBadgeText(combo, 1, (combo.key2 && combo.key2.label) || `R${combo.key2?.r ?? 0}C${combo.key2?.c ?? 0}`);
    td2.appendChild(badge2);
    // Dritte Taste: "+ Taste 3" in derselben Zelle
    const third = comboThirdKey(combo);
    if (third) {
      const plus3 = document.createElement("strong");
      plus3.textContent = " + ";
      const badge3 = document.createElement("span");
      badge3.className = "combo-key-badge";
      badge3.textContent = third.label || `R${third.r}C${third.c}`;
      td2.appendChild(plus3);
      td2.appendChild(badge3);
    }

    const tdAction = document.createElement("td");
    const actStrong = document.createElement("strong");
    actStrong.textContent = combo.actionLabel || combo.action || "";
    tdAction.appendChild(actStrong);

    const tdBehavior = document.createElement("td");
    const behSpan = document.createElement("span");
    behSpan.style.color = "#94a3b8";
    behSpan.style.fontSize = "0.85rem";
    behSpan.textContent = String(behaviorName);
    tdBehavior.appendChild(behSpan);

    const tdLayers = document.createElement("td");
    tdLayers.className = "combo-layers-cell";
    tdLayers.textContent = comboLayersText(combo);

    const tdWindow = document.createElement("td");
    tdWindow.className = "combo-window-cell";
    tdWindow.textContent = comboWindowText(combo);

    const tdDel = document.createElement("td");
    const delBtn = document.createElement("button");
    delBtn.className = "btn btn-danger btn-sm";
    delBtn.textContent = "Löschen";
    delBtn.addEventListener("click", () => deleteCombo(combo.id));
    tdDel.appendChild(delBtn);

    tr.appendChild(td1);
    tr.appendChild(tdPlus);
    tr.appendChild(td2);
    tr.appendChild(tdAction);
    tr.appendChild(tdBehavior);
    tr.appendChild(tdLayers);
    tr.appendChild(tdWindow);
    tr.appendChild(tdDel);
    tbody.appendChild(tr);
  });
}
