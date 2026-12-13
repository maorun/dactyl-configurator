// On-Screen-Keyboard als Aktions-Auswahl: Dialog, Reiter, Tastenwahl (Tasten-Daten: js/editor.js).

import { ON_SCREEN_KEYBOARD_TABS, pickActionFromOnScreenKey } from "./editor.js";

// =============================================================================
// DOM-Steuerung für On-Screen-Keyboard Action-Picker
// =============================================================================

let activePickerTargetSelect = null;
let activePickerTab = "keyboard";

export function markActiveOnScreenKey(code) {
  if (typeof document === "undefined") return;
  const modal = document.getElementById("onScreenPickerModal");
  if (!modal) return;
  modal.querySelectorAll(".osk-key").forEach(k => {
    k.classList.toggle("active", k.dataset.code === code);
  });
}

export function openOnScreenPickerForSelect(selectEl) {
  if (!selectEl || typeof document === "undefined") return;
  activePickerTargetSelect = selectEl;
  const modal = document.getElementById("onScreenPickerModal");
  if (!modal) return;

  const currentVal = selectEl.value || "NONE";
  for (const [tabKey, tab] of Object.entries(ON_SCREEN_KEYBOARD_TABS)) {
    if (tab.rows.some(r => r.some(k => k.code === currentVal))) {
      activePickerTab = tabKey;
      break;
    }
  }

  renderOnScreenPicker(currentVal);
  modal.style.display = "flex";
}

function closeOnScreenPicker() {
  const modal = typeof document !== "undefined" && document.getElementById("onScreenPickerModal");
  if (modal) modal.style.display = "none";
  activePickerTargetSelect = null;
}

function renderOnScreenPicker(activeCode) {
  if (typeof document === "undefined") return;
  const tabsContainer = document.getElementById("oskTabs");
  const keyboardContainer = document.getElementById("onScreenKeyboardContainer");
  if (!tabsContainer || !keyboardContainer) return;

  tabsContainer.innerHTML = "";
  Object.entries(ON_SCREEN_KEYBOARD_TABS).forEach(([tabKey, tab]) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "osk-tab-btn" + (tabKey === activePickerTab ? " active" : "");
    btn.textContent = tab.label;
    btn.addEventListener("click", () => {
      activePickerTab = tabKey;
      renderOnScreenPicker(activeCode || (activePickerTargetSelect ? activePickerTargetSelect.value : ""));
    });
    tabsContainer.appendChild(btn);
  });

  keyboardContainer.innerHTML = "";
  const currentTab = ON_SCREEN_KEYBOARD_TABS[activePickerTab] || ON_SCREEN_KEYBOARD_TABS.keyboard;
  currentTab.rows.forEach(row => {
    const rowEl = document.createElement("div");
    rowEl.className = "osk-row";
    row.forEach(key => {
      const keyBtn = document.createElement("button");
      keyBtn.type = "button";
      keyBtn.className = "osk-key";
      if (key.width) {
        keyBtn.classList.add(`w-${String(key.width).replace(".", "-")}`);
      }
      if (activeCode && key.code === activeCode) {
        keyBtn.classList.add("active");
      }
      keyBtn.dataset.code = key.code;
      keyBtn.textContent = key.label;
      keyBtn.title = `${key.label} (${key.code})`;
      keyBtn.addEventListener("click", () => {
        if (activePickerTargetSelect) {
          pickActionFromOnScreenKey(activePickerTargetSelect, key.code);
        }
        closeOnScreenPicker();
      });
      rowEl.appendChild(keyBtn);
    });
    keyboardContainer.appendChild(rowEl);
  });
}

export function initOnScreenKeyboardPicker() {
  if (typeof document === "undefined") return;
  document.querySelectorAll(".action-picker-trigger").forEach(btn => {
    btn.addEventListener("click", () => {
      const targetId = btn.dataset.targetSelect;
      const target = targetId ? document.getElementById(targetId) : null;
      if (target) openOnScreenPickerForSelect(target);
    });
  });

  const btnClose = document.getElementById("btnCloseOnScreenPicker");
  const btnCancel = document.getElementById("btnCancelOnScreenPicker");
  const modal = document.getElementById("onScreenPickerModal");

  if (btnClose) btnClose.addEventListener("click", closeOnScreenPicker);
  if (btnCancel) btnCancel.addEventListener("click", closeOnScreenPicker);
  if (modal) {
    modal.addEventListener("click", ev => {
      if (ev.target === modal) closeOnScreenPicker();
    });
  }
}
