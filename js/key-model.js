// @ts-check
// Tasten-Modell (ohne DOM): Namen, Tri-Layer-Regeln, Einstellungen, Tastenzellen, Tastenpaare, Überschreibungen, Alt-Repeat und Leader.

import { actionCodeToNumeric, HOLD_FLAVOR_MAX, isValidIndex, KEY_OVERRIDE_MOD_LABELS, KEY_OVERRIDE_MODS, LEADER_MAX_KEYS, macroIndexFromCode, pairIndexFromCode } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { COMBO_ALL_LAYERS, isValidComboLayerMask } from "./combo-model.js";
import { MAX_NAME_LENGTH, SETTINGS_RANGES } from "./config-limits.js";

// Entfernt Steuerzeichen (z. B. Zeilenumbrüche = Befehlsinjektion über Serial), Quotes & Backslashes
export function sanitizeCommandText(value, fallback = "") {
  const cleaned = String(value ?? "")
    .replace(/[\u0000-\u001f\u007f"\\]/g, "")
    .trim()
    .slice(0, MAX_NAME_LENGTH);
  return cleaned || fallback;
}

// Tri-Layer-Regeln bereinigen (wie server.py validate_tri_layers): höchstens 2, Ebenen 1..7, a != b, Ziel weder a noch b
export const MAX_TRI_LAYER_RULES = 2;

export function normalizeTriLayers(value) {
  if (!Array.isArray(value)) return [];
  const out = [];
  for (const rule of value) {
    if (out.length >= MAX_TRI_LAYER_RULES) break;
    if (!rule || typeof rule !== "object") continue;
    const { a, b, target } = rule;
    if (![a, b, target].every(n => Number.isInteger(n) && n >= 1 && n < NUM_LAYERS)) continue;
    if (a === b || target === a || target === b) continue;
    out.push({ a, b, target });
  }
  return out;
}

export function clampSetting(field, value) {
  const [lo, hi, def] = SETTINGS_RANGES[field];
  const n = Number(value);
  if (!Number.isInteger(n)) return def;
  if (field === "oneShotTimeoutMs" && n > 0 && n < 500) return 500;
  if (field === "layerTimeoutMs" && n > 0 && n < 1000) return 1000;
  if (field === "autoMouseLayer" && n > 7) return def;
  return Math.min(hi, Math.max(lo, n));
}

// Chordal-Hold-Ausnahmen (Firmware chordalHoldExclusions): Bit (r * NUM_COLS + c) = Taste ausgenommen. Die Config hält die
// Maske als 16-stelligen Hex-String (positionsbasiert, gilt für alle Ebenen); Bits außerhalb der Matrix entfallen.
export function chordalExNormalize(value) {
  const text = typeof value === "string" ? value.trim() : "";
  if (!/^[0-9a-fA-F]{1,16}$/.test(text)) return "0000000000000000";
  const valid = (1n << BigInt(NUM_ROWS * NUM_COLS)) - 1n;
  return (BigInt("0x" + text) & valid).toString(16).toUpperCase().padStart(16, "0");
}

export function chordalExHas(value, r, c) {
  if (!Number.isInteger(r) || !Number.isInteger(c) || r < 0 || r >= NUM_ROWS || c < 0 || c >= NUM_COLS) return false;
  return (BigInt("0x" + chordalExNormalize(value)) >> BigInt(r * NUM_COLS + c) & 1n) === 1n;
}

export function chordalExSet(value, r, c, on) {
  if (!Number.isInteger(r) || !Number.isInteger(c) || r < 0 || r >= NUM_ROWS || c < 0 || c >= NUM_COLS) return chordalExNormalize(value);
  const bit = 1n << BigInt(r * NUM_COLS + c);
  const mask = BigInt("0x" + chordalExNormalize(value));
  return (on ? mask | bit : mask & ~bit).toString(16).toUpperCase().padStart(16, "0");
}

// Positionen "R<r>C<c>" aller gesetzten Bits, für Diff-Texte
function chordalExList(value) {
  const out = [];
  for (let r = 0; r < NUM_ROWS; r++) for (let c = 0; c < NUM_COLS; c++) if (chordalExHas(value, r, c)) out.push(`R${r}C${c}`);
  return out;
}

/** @param {any} cell @returns {import("../types/config").KeyCell} */
export function normalizeKeyCell(cell) {
  if (!cell || typeof cell !== "object") return { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
  return {
    label: typeof cell.label === "string" ? cell.label.slice(0, 16) : "",
    tap: typeof cell.tap === "string" ? cell.tap : "NONE",
    hold: typeof cell.hold === "string" ? cell.hold : "NONE",
    dtap: typeof cell.dtap === "string" ? cell.dtap : "NONE",
    // Dreifach-Tipp-Aktion (TTAPMAP): fehlt das Feld, gilt keine Aktion
    ...(typeof cell.ttap === "string" && cell.ttap !== "" && cell.ttap !== "NONE" ? { ttap: cell.ttap } : {}),
    // Eigener Tapping-Term in ms (100..500); ohne gültigen Wert fehlt das Feld (= Wert der Hälfte)
    ...(Number.isInteger(cell.tapTerm) && cell.tapTerm >= 100 && cell.tapTerm <= 500 ? { tapTerm: cell.tapTerm } : {}),
    // Eigene Hold-Tap-Variante (1..3 = Modus + 1); ohne gültigen Wert fehlt das Feld (= holdTapMode der Hälfte)
    ...(Number.isInteger(cell.holdFlavor) && cell.holdFlavor >= 1 && cell.holdFlavor <= HOLD_FLAVOR_MAX ? { holdFlavor: cell.holdFlavor } : {}),
    // Eigener Quick-Tap-Term: 0 = aus, 10..500 ms; ohne gültigen Wert fehlt das Feld (= quickTapMs der Hälfte)
    ...(cell.quickTap === 0 || (Number.isInteger(cell.quickTap) && cell.quickTap >= 10 && cell.quickTap <= 500) ? { quickTap: cell.quickTap } : {})
  };
}

// Consumer-Aktion (Media, Globe, Helligkeit, Mission Control, Launchpad): Aktionscode 0x120..0x12B
export function isConsumerActionNumber(n) {
  return Number.isInteger(n) && n >= 0x120 && n <= 0x12B;
}

// Ein Tastenpaar-Mitglied ist eine normale Taste, ein Modifier, eine Consumer-Taste (Media, Globe, Systemtasten)
// oder eine Mausaktion (Klick, Rad, Pan)
export function isKeyPairMember(code) {
  if (typeof code !== "string" || pairIndexFromCode(code) >= 0 || macroIndexFromCode(code) >= 0) return false;
  const n = actionCodeToNumeric(code);
  return (n >= 1 && n <= 0xFF) || isConsumerActionNumber(n) || (n >= 0x130 && n <= 0x134) || n === 0x139 || n === 0x13A;
}

// Eine Standard-Taste oder ein Modifier (Code 1..255, für Makro-Schritte und Überschreibungen)
export function isStandardKeyOrModifier(code) {
  if (typeof code !== "string" || pairIndexFromCode(code) >= 0 || macroIndexFromCode(code) >= 0) return false;
  const n = actionCodeToNumeric(code);
  return n >= 1 && n <= 0xFF;
}

// Eine Überschreibung braucht mindestens einen Modifier (ctrl, shift, alt, gui) ohne Wiederholung sowie eine Taste und
// einen Ersatz, die weder Modifier noch Layer-, Paar- oder Makro-Codes sind (wie server.py und die Firmware)
export function isModifierKeyCode(code) {
  const n = actionCodeToNumeric(code);
  return n >= 0x80 && n <= 0x87;
}

export function isKeyOverrideMember(code) {
  return isStandardKeyOrModifier(code) && !isModifierKeyCode(code);
}

export function isValidKeyOverride(o) {
  return !!o && typeof o === "object" && Array.isArray(o.mods) && o.mods.length > 0 &&
    o.mods.every(m => typeof m === "string" && Object.prototype.hasOwnProperty.call(KEY_OVERRIDE_MODS, m)) &&
    new Set(o.mods).size === o.mods.length && isKeyOverrideMember(o.key) && isKeyOverrideMember(o.replacement) &&
    (o.layerMask === undefined || o.layerMask === null || isValidComboLayerMask(o.layerMask)) &&
    (o.strict === undefined || typeof o.strict === "boolean");
}

// Bit 4 im mods-Byte von ADD_OVERRIDE und OVERRIDE_DATA (KEY_OVERRIDE_STRICT in DactylKeyOverride.h)
export const KEY_OVERRIDE_STRICT_BIT = 16;

// Wert des mods-Bytes: Modifier-Klassen plus Strict-Bit
export function keyOverrideModsByte(o) {
  return keyOverrideModsValue(o.mods) | (o.strict === true ? KEY_OVERRIDE_STRICT_BIT : 0);
}

// Modifier einer Überschreibung als Bitmaske (1..15) und in fester Reihenfolge
function keyOverrideModsValue(mods) {
  return (mods || []).reduce((v, m) => v | (KEY_OVERRIDE_MODS[m] || 0), 0);
}

export function normalizeKeyOverride(o) {
  const value = keyOverrideModsValue(o.mods);
  const out = {
    mods: Object.keys(KEY_OVERRIDE_MODS).filter(m => value & KEY_OVERRIDE_MODS[m]),
    key: o.key,
    replacement: o.replacement
  };
  // Die Maske für alle Ebenen steht nicht in der Datei (Standard)
  if (isValidComboLayerMask(o.layerMask) && o.layerMask !== COMBO_ALL_LAYERS) out.layerMask = o.layerMask;
  // Strikt steht nur in der Datei, wenn es gesetzt ist (Standard: aus)
  if (o.strict === true) out.strict = true;
  return out;
}

// Maske einer Überschreibung (fehlend oder ungültig = alle Ebenen)
export function keyOverrideLayerMask(o) {
  return o && isValidComboLayerMask(o.layerMask) ? o.layerMask : COMBO_ALL_LAYERS;
}

// "Ebene 0, 2" oder "" bei allen Ebenen
function keyOverrideLayerSuffix(mask) {
  if (mask === COMBO_ALL_LAYERS) return "";
  const layers = [];
  for (let i = 0; i < 8; i++) if (mask & (1 << i)) layers.push(i);
  return ` (Ebene ${layers.join(", ")})`;
}

// Anzeigename, z. B. "Shift + Bksp → Entf"
export function keyOverrideLabel(o, labelFor) {
  if (!o) return "?";
  return `${o.mods.map(m => KEY_OVERRIDE_MOD_LABELS[m]).join(" + ")}${o.strict === true ? " (nur diese)" : ""} + ${labelFor(o.key)} → ${labelFor(o.replacement)}${keyOverrideLayerSuffix(keyOverrideLayerMask(o))}`;
}

// Leader-Sequenz { keys: [1..4 Tasten], action }: Tasten 1..255 ohne Modifier; Aktion eine solche Taste, ein Tastenpaar
// (PAIR_n) oder ein Makro (MACRO_n). Wie server.py und die Firmware.
export function isLeaderKey(code) {
  return isStandardKeyOrModifier(code) && !isModifierKeyCode(code);
}

function isLeaderAction(code) {
  return isLeaderKey(code) || pairIndexFromCode(code) >= 0 || macroIndexFromCode(code) >= 0;
}

// Alternate-Repeat-Paar { key, alt }: Tastaturcodes 1..255 (Modifier erlaubt), gerichtet, key != alt (wie Firmware und server.py)
export function isValidAltRepeat(e) {
  return !!e && typeof e === "object" && isStandardKeyOrModifier(e.key) && isStandardKeyOrModifier(e.alt) &&
    actionCodeToNumeric(e.key) !== actionCodeToNumeric(e.alt);
}

// true, wenn zwei Paare der Liste denselben Auslöser haben
export function hasDuplicateAltRepeat(list) {
  const seen = new Set();
  for (const e of list) {
    const id = actionCodeToNumeric(e.key);
    if (seen.has(id)) return true;
    seen.add(id);
  }
  return false;
}

export function normalizeAltRepeat(e) {
  return { key: e.key, alt: e.alt };
}

export function isValidLeaderSequence(q) {
  return !!q && typeof q === "object" && Array.isArray(q.keys) && q.keys.length >= 1 && q.keys.length <= LEADER_MAX_KEYS &&
    q.keys.every(isLeaderKey) && isLeaderAction(q.action);
}

// Tasten einer Sequenz als vier Zahlen, ungenutzte Plätze 0 (wie die Firmware)
export function leaderKeyNumbers(keys) {
  const out = (keys || []).slice(0, LEADER_MAX_KEYS).map(actionCodeToNumeric);
  while (out.length < LEADER_MAX_KEYS) out.push(0);
  return out;
}

// true, wenn zwei Sequenzen der Liste dieselben Tasten haben
export function hasDuplicateLeaderSequence(list) {
  const seen = new Set();
  for (const q of list) {
    const id = leaderKeyNumbers(q.keys).join(",");
    if (seen.has(id)) return true;
    seen.add(id);
  }
  return false;
}

export function normalizeLeaderSequence(q) {
  return { keys: q.keys.slice(0, LEADER_MAX_KEYS), action: q.action };
}

// Anzeigename, z. B. "A, B → Makro 0"
export function leaderSequenceLabel(q, labelFor) {
  if (!q) return "?";
  return `${q.keys.map(labelFor).join(", ")} → ${labelFor(q.action)}`;
}

// true, wenn eine Leader-Sequenz die Aktion code (z. B. PAIR_2, MACRO_1) ausführt
export function isLeaderActionUsed(sequences, code) {
  return (sequences || []).some(q => q && q.action === code);
}

// Leader-Aktionen nach dem Löschen von Paar oder Makro idx (prefix "PAIR_" oder "MACRO_"): Sequenzen auf idx entfallen,
// höhere Verweise rücken auf. Liefert { sequences, removed: [{ index, seq }] } (Kopie, ändert nichts in-place).
export function remapLeaderSequences(sequences, prefix, idx) {
  const re = new RegExp(`^${prefix}(\\d{1,2})$`);
  const out = [];
  const removed = [];
  (sequences || []).forEach((q, index) => {
    const m = q && typeof q.action === "string" ? re.exec(q.action) : null;
    const n = m ? Number(m[1]) : -1;
    if (n === idx) { removed.push({ index, seq: JSON.parse(JSON.stringify(q)) }); return; }
    out.push(n > idx ? { ...q, keys: q.keys.slice(), action: `${prefix}${n - 1}` } : JSON.parse(JSON.stringify(q)));
  });
  return { sequences: out, removed };
}

// true, wenn eine Taste einer Ebene PAIR_<idx> als Tap, Halten oder Doppel-Tipp nutzt.
// Alte Zellen im String-Format ("PAIR_2") zählen als Tap-Aktion.
export function isKeyPairUsed(layers, idx) {
  const code = `PAIR_${idx}`;
  const uses = k => (typeof k === "string" ? k === code : !!k && (k.tap === code || k.hold === code || k.dtap === code || k.ttap === code));
  return (layers || []).some(layer => (layer || []).some(row => (row || []).some(uses)));
}

// Löschen eines Tastenpaars als reine Funktion: used = Tasten oder Combos nutzen das Paar (Nachfrage),
// next = neuer Zustand (removeKeyPairAt), old = Kopie des alten Zustands für den Revert. null = ungültiger Index.
export function planKeyPairDeletion(config, idx) {
  const next = removeKeyPairAt(config, idx);
  if (!next) return null;
  const code = `PAIR_${idx}`;
  const used = isKeyPairUsed(config.layers, idx) || (config.combos || []).some(cb => cb && cb.action === code) ||
    isLeaderActionUsed(config.leaderSequences, code);
  const old = JSON.parse(JSON.stringify({ keyPairs: config.keyPairs, layers: config.layers || [], combos: config.combos || [],
    leaderSequences: config.leaderSequences || [] }));
  return { used, next, old, removed: { ...config.keyPairs[idx] }, shiftsFollowing: idx < config.keyPairs.length - 1 };
}

// Entfernt das Tastenpaar idx und nummeriert die Verweise neu: PAIR_idx wird "NONE", PAIR_n mit n > idx
// wird PAIR_(n-1). Gilt für Tap, Halten und Doppel-Tipp aller Ebenen sowie für Combo-Aktionen.
// Leader-Sequenzen mit dem gelöschten Paar entfallen, höhere Verweise rücken auf.
// Ändert nichts in-place; liefert { keyPairs, layers, combos, leaderSequences } oder null bei ungültigem Index.
function removeKeyPairAt(config, idx) {
  const pairs = (config && config.keyPairs) || [];
  if (!isValidIndex(idx, pairs.length)) return null;
  const remap = code => {
    const n = pairIndexFromCode(code);
    if (n < 0 || n < idx) return code;
    return n === idx ? "NONE" : `PAIR_${n - 1}`;
  };
  const layers = JSON.parse(JSON.stringify(config.layers || []));
  layers.forEach(layer => (layer || []).forEach(row => (row || []).forEach((k, c) => {
    if (typeof k === "string") row[c] = remap(k);
    else if (k && typeof k === "object") ["tap", "hold", "dtap", "ttap"].forEach(f => { if (f in k) k[f] = remap(k[f]); });
  })));
  const combos = JSON.parse(JSON.stringify(config.combos || [])).map(cb => (cb && "action" in cb ? { ...cb, action: remap(cb.action) } : cb));
  const leaderSequences = remapLeaderSequences(config.leaderSequences, "PAIR_", idx).sequences;
  return { keyPairs: pairs.filter((_, i) => i !== idx).map(p => ({ ...p })), layers, combos, leaderSequences };
}

// Hängt die beim Übernehmen neu angelegten Paare an pairs an; liefert den Index des ersten neuen Paars
export function appendResolvedPairs(pairs, added) {
  const firstIdx = pairs.length;
  added.forEach(pair => pairs.push({ ...pair }));
  return firstIdx;
}

// Revert einer Tastenänderung: entfernt die mitangelegten Paare, solange sie am Ende stehen und keine
// Taste sie nutzt (layers enthält die Taste bereits im alten Zustand). Liefert die Anzahl entfernter Paare.
// sequences: Leader-Sequenzen; ein Paar, das eine Sequenz ausführt, bleibt ebenfalls stehen.
export function revertResolvedPairs(pairs, layers, firstIdx, count, sequences) {
  let removed = 0;
  for (let i = firstIdx + count - 1; i >= firstIdx; i--) {
    if (pairs.length !== i + 1 || isKeyPairUsed(layers, i) || isLeaderActionUsed(sequences, `PAIR_${i}`)) break;
    pairs.pop();
    removed++;
  }
  return removed;
}

// Anzeigename eines Tastenpaars, z. B. "Umschalt (Links) + ."
export function keyPairLabel(pair, labelFor) {
  if (!pair) return "?";
  return `${labelFor(pair.first)} + ${labelFor(pair.second)}`;
}
