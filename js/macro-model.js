// @ts-check
// Makro-Modell (ohne DOM): Schritte, Text zu Schritten, Vorlagen, Export und Import, Löschen mit Ebenen-Verweisen.

import { actionCodeToNumeric, isValidIndex, KEYCODES, MACRO_MAX_PAUSE_MS, MACRO_REPEAT_MAX_COUNT, MACRO_STEP_TYPES, macroIndexFromCode, MAX_LEADER_SEQS, MAX_MACRO_STEPS, MAX_MACROS, pairIndexFromCode } from "./keycodes.js";
import { isConsumerActionNumber, isLeaderActionUsed, isStandardKeyOrModifier, remapLeaderSequences, sanitizeCommandText } from "./key-model.js";

// Makro-Schritt wie in server.py/Firmware: tap/down/up mit Tastatur-Code 1..255 oder einer Consumer-Taste (Media, Globe,
// Systemtasten), pause mit ms 1..MACRO_MAX_PAUSE_MS
export function isValidMacroStep(step) {
  if (!step || typeof step !== "object" || !Object.prototype.hasOwnProperty.call(MACRO_STEP_TYPES, step.type)) return false;
  if (step.type === "pause") return Number.isInteger(step.ms) && step.ms >= 1 && step.ms <= MACRO_MAX_PAUSE_MS;
  if (step.type === "repeat") {
    return Number.isInteger(step.count) && step.count >= 1 && step.count <= MACRO_REPEAT_MAX_COUNT &&
      Number.isInteger(step.stepsBack) && step.stepsBack >= 1 && step.stepsBack <= MAX_MACRO_STEPS - 1;
  }
  return isStandardKeyOrModifier(step.code) || isMacroConsumerCode(step.code);
}

// Eine Consumer-Taste als Makro-Schritt (kein Pair-, Makro- oder Layer-Code)
export function isMacroConsumerCode(code) {
  if (typeof code !== "string" || pairIndexFromCode(code) >= 0 || macroIndexFromCode(code) >= 0) return false;
  return isConsumerActionNumber(actionCodeToNumeric(code));
}

// Firmware-Triple [typ, code, ms] eines tap/down/up-Schritts: eine Consumer-Taste steht als code 0 mit der Aktion in ms
export function macroStepTuple(step) {
  if (step.type === "pause") return [MACRO_STEP_TYPES.pause, 0, step.ms];
  if (step.type === "repeat") return [MACRO_STEP_TYPES.repeat, step.stepsBack, step.count];
  const n = actionCodeToNumeric(step.code);
  return isConsumerActionNumber(n) ? [MACRO_STEP_TYPES[step.type], 0, n] : [MACRO_STEP_TYPES[step.type], n, 0];
}

// USB-Befehl für einen einzelnen Schritt (schrittweiser Test im Makro-Editor): DEBUG_MACRO_STEP <typ> <code> <ms>
export function macroStepCommand(step) {
  // REPEAT sendet nichts: der Test spielt seinen Ausschnitt Schritt für Schritt aus (macroDebugPlan)
  if (step.type === "repeat") throw new Error("DEBUG_MACRO_STEP führt keinen repeat-Schritt aus.");
  return `DEBUG_MACRO_STEP ${macroStepTuple(step).join(" ")}`;
}

// Der Aktionscode eines Triples aus dem Gerät (Umkehrung von macroStepTuple)
export function macroTupleActionNumber(st) {
  return st[1] === 0 ? st[2] : st[1];
}

export function isValidMacro(macro) {
  return !!macro && typeof macro === "object" && Array.isArray(macro.steps) &&
    macro.steps.length <= MAX_MACRO_STEPS && macro.steps.every(isValidMacroStep) && hasValidMacroRepeats(macro.steps);
}

// Ein repeat-Schritt wiederholt höchstens die Schritte vor ihm (stepsBack <= Position) und keinen weiteren repeat
// (keine Schachtelung), wie isValidMacroRepeatSlice in der Firmware. Setzt gültige Einzelschritte voraus.
export function isValidMacroRepeatSlice(steps, pos, stepsBack) {
  return stepsBack >= 1 && stepsBack <= pos && !steps.slice(pos - stepsBack, pos).some(prev => prev.type === "repeat");
}

export function hasValidMacroRepeats(steps) {
  return steps.every((st, pos) => st.type !== "repeat" || isValidMacroRepeatSlice(steps, pos, st.stepsBack));
}

// Abspielfolge des schrittweisen Tests: die Indizes der Entwurfsschritte, die etwas senden, mit ausgerollten repeat-Schritten.
// Ein repeat sendet selbst nichts; sein Ausschnitt kommt count weitere Male. Ein ungültiger Ausschnitt wird übersprungen wie in der Firmware.
export function macroDebugPlan(steps) {
  const plan = [];
  steps.forEach((st, pos) => {
    if (st.type !== "repeat") { plan.push(pos); return; }
    if (!isValidMacroRepeatSlice(steps, pos, st.stepsBack)) return;
    const slice = plan.filter(i => i >= pos - st.stepsBack && i < pos);
    for (let n = 0; n < st.count; n++) plan.push(...slice);
  });
  return plan;
}

// Text als Makro: Zeichen -> Schritte für das macOS-Layout "U.S." (reine Funktion, ohne DOM).
// Kleinbuchstaben, Ziffern und unverschobene Zeichen sind ein tap; Großbuchstaben und Shift-Zeichen setzen Shift
// per down/up (aufeinanderfolgende Shift-Zeichen teilen sich ein Paar). Umlaute und ß senden die Dead-Key-Folge
// Alt + u (ß: Alt + s), danach den Vokal. Option-Zeichen (° € ´) und alle anderen Zeichen sind nicht konvertierbar.
const MACRO_TEXT_SHIFT_CHARS = {
  "!": "KEY_1", "@": "KEY_2", "#": "KEY_3", "$": "KEY_4", "%": "KEY_5", "^": "KEY_6", "&": "KEY_7", "*": "KEY_8",
  "(": "KEY_9", ")": "KEY_0", "_": "KEY_MINUS", "+": "KEY_EQUAL", "{": "KEY_LEFT_BRACKET", "}": "KEY_RIGHT_BRACKET",
  "|": "KEY_BACKSLASH", ":": "KEY_SEMICOLON", "\"": "KEY_QUOTE", "~": "KEY_GRAVE", "<": "KEY_COMMA", ">": "KEY_PERIOD",
  "?": "KEY_SLASH"
};

const MACRO_TEXT_UMLAUTS = { "ä": "a", "ö": "o", "ü": "u", "Ä": "A", "Ö": "O", "Ü": "U" };

function macroTextKeyFor(ch) {
  // Zeichen -> { code, shift } oder null
  if (Object.prototype.hasOwnProperty.call(MACRO_TEXT_SHIFT_CHARS, ch)) return { code: MACRO_TEXT_SHIFT_CHARS[ch], shift: true };
  if (ch >= "A" && ch <= "Z") return { code: `KEY_${ch}`, shift: true };
  for (const group of KEYCODES) {
    const key = group.keys.find(k => k.char === ch && k.char !== "" && /^KEY_/.test(k.code));
    if (key) return { code: key.code, shift: false };
  }
  return null;
}

// Ergebnis: { steps, count, unsupported (eindeutige Zeichen), tooLong (count > maxSteps) }
export function textToMacroSteps(text, maxSteps = MAX_MACRO_STEPS) {
  const steps = [];
  const unsupported = [];
  let shiftDown = false;
  const releaseShift = () => {
    if (shiftDown) steps.push({ type: "up", code: "KEY_LEFT_SHIFT" });
    shiftDown = false;
  };
  const tap = (code, shift) => {
    if (shift && !shiftDown) steps.push({ type: "down", code: "KEY_LEFT_SHIFT" });
    if (!shift) releaseShift();
    shiftDown = shift;
    steps.push({ type: "tap", code });
  };
  for (const ch of String(text == null ? "" : text).normalize("NFC")) {
    if (ch === "\n" || ch === "\r") {
      tap("KEY_RETURN", false);
      continue;
    }
    if (ch === "ß" || Object.prototype.hasOwnProperty.call(MACRO_TEXT_UMLAUTS, ch)) {
      releaseShift();
      steps.push({ type: "down", code: "KEY_LEFT_ALT" }, { type: "tap", code: ch === "ß" ? "KEY_S" : "KEY_U" },
        { type: "up", code: "KEY_LEFT_ALT" });
      if (ch !== "ß") {
        const vowel = MACRO_TEXT_UMLAUTS[ch];
        tap(`KEY_${vowel.toUpperCase()}`, vowel !== vowel.toLowerCase());
      }
      continue;
    }
    const key = macroTextKeyFor(ch);
    if (!key) {
      if (!unsupported.includes(ch)) unsupported.push(ch);
      continue;
    }
    tap(key.code, key.shift);
  }
  releaseShift();
  return { steps, count: steps.length, unsupported, tooLong: steps.length > maxSteps };
}

// Schritt in die gespeicherte Form bringen (nur die Felder seines Typs)
export function normalizeMacroStep(step) {
  if (step.type === "pause") return { type: "pause", ms: step.ms };
  if (step.type === "repeat") return { type: "repeat", count: step.count, stepsBack: step.stepsBack };
  return { type: step.type, code: step.code };
}

// Exportdatei eines einzelnen Makros: Name, Wiederholen-Flag und Schritte (ohne Slot, ohne Verweise von Tasten)
const MACRO_EXPORT_FORMAT = "dactyl-macro";

const MACRO_EXPORT_VERSION = 1;

export function buildMacroExport(macro) {
  const out = { format: MACRO_EXPORT_FORMAT, version: MACRO_EXPORT_VERSION, name: sanitizeCommandText(macro.name, "Makro"),
    steps: macro.steps.map(normalizeMacroStep) };
  if (macro.repeat === true) out.repeat = true;
  return out;
}

// Prüft eine Makro-Exportdatei und ordnet das Makro dem ersten freien Slot zu (ohne die Liste zu ändern).
// Ergebnis: { ok: true, index, macro } oder { ok: false, error }
export function parseMacroImport(jsonStr, existingMacros) {
  let data;
  try {
    data = JSON.parse(jsonStr);
  } catch (e) {
    return { ok: false, error: "Die Datei ist kein gültiges JSON." };
  }
  if (!data || typeof data !== "object" || Array.isArray(data) || data.format !== MACRO_EXPORT_FORMAT || data.version !== MACRO_EXPORT_VERSION) {
    return { ok: false, error: "Die Datei ist kein Makro-Export dieser App." };
  }
  if (!Array.isArray(data.steps) || !data.steps.length) return { ok: false, error: "Das Makro braucht mindestens einen Schritt." };
  if (data.steps.length > MAX_MACRO_STEPS) return { ok: false, error: `Ein Makro hat maximal ${MAX_MACRO_STEPS} Schritte (Datei: ${data.steps.length}).` };
  if (!data.steps.every(isValidMacroStep) || !hasValidMacroRepeats(data.steps)) {
    return { ok: false, error: `Das Makro enthält ungültige Schritte (tap/down/up mit normaler Taste, pause 1..${MACRO_MAX_PAUSE_MS} ms, repeat mit stepsBack 1..${MAX_MACRO_STEPS - 1} und count 1..${MACRO_REPEAT_MAX_COUNT} über vorhandene Schritte ohne Schachtelung).` };
  }
  const index = macroSaveIndex(existingMacros, -1);
  if (index === null) return { ok: false, error: `Alle ${MAX_MACROS} Makro-Plätze sind belegt.` };
  const macro = { name: sanitizeCommandText(data.name, `Makro ${index}`), steps: data.steps.map(normalizeMacroStep) };
  if (data.repeat === true) macro.repeat = true;
  return { ok: true, index, macro };
}

// Makro-Vorlagen: fertige Schrittfolgen für das macOS-Layout "U.S." (Text über textToMacroSteps, danach Cursor-Tasten).
// build() liefert frische Schritte (höchstens MAX_MACRO_STEPS), damit keine Vorlage geteilt oder verändert wird.
function macroPresetSteps(text, cursorKeys = []) {
  return [...textToMacroSteps(text).steps, ...cursorKeys.map(code => ({ type: "tap", code }))];
}

export const MACRO_PRESETS = {
  git_status: { name: "git status", build: () => macroPresetSteps("git status") },
  git_commit: { name: "git commit", build: () => macroPresetSteps("git commit -m \"\"", ["KEY_LEFT_ARROW"]) },
  git_push: { name: "git push", build: () => macroPresetSteps("git push") },
  arrow_function: { name: "Arrow function", build: () => macroPresetSteps("() => {}", ["KEY_LEFT_ARROW"]) },
  markdown_link: { name: "Markdown-Link", build: () => macroPresetSteps("[]()", ["KEY_LEFT_ARROW", "KEY_LEFT_ARROW", "KEY_LEFT_ARROW"]) },
  code_block: { name: "Codeblock", build: () => macroPresetSteps("```\n\n```", ["KEY_UP_ARROW"]) },
  console_log: { name: "console.log", build: () => macroPresetSteps("console.log()", ["KEY_LEFT_ARROW"]) }
};

// Setzt die Vorlage in Slot slotIndex (0..macros.length; macros.length hängt ein neues Makro an, höchstens MAX_MACROS).
// Ändert nichts in-place; liefert die neue Makro-Liste oder null bei ungültiger Vorlage, ungültigem Slot oder ungültiger Liste.
// Ein vorhandenes Makro behält Name und Wiederholen-Flag nicht: die Vorlage ersetzt es ganz.
export function applyMacroPreset(presetKey, slotIndex, macros) {
  if (typeof presetKey !== "string" || !Object.prototype.hasOwnProperty.call(MACRO_PRESETS, presetKey)) return null;
  if (!Array.isArray(macros) || !Number.isInteger(slotIndex) || slotIndex < 0 || slotIndex > macros.length || slotIndex >= MAX_MACROS) return null;
  const preset = MACRO_PRESETS[presetKey];
  const macro = { name: sanitizeCommandText(preset.name, `Makro ${slotIndex}`), steps: preset.build() };
  if (!isValidMacro(macro) || !macro.steps.length) return null;
  const next = JSON.parse(JSON.stringify(macros));
  next[slotIndex] = macro;
  return next;
}

// Firmware-Befehle eines Makros: ADD_MACRO [1], dann je Schritt ADD_MACRO_STEP <typ> <code> <ms>.
// Das Argument 1 (Wiederholen, solange die Taste gehalten wird) steht nur bei gesetztem Flag: ältere Firmware kennt es nicht.
export function macroCommands(macro) {
  return [macro.repeat === true ? "ADD_MACRO 1" : "ADD_MACRO", ...macro.steps.map(st => `ADD_MACRO_STEP ${macroStepTuple(st).join(" ")}`)];
}

// Zielindex beim Speichern aus dem Makro-Editor: -1 = neues Makro (wird angehängt), sonst ein vorhandener Index.
// null = Speichern nicht erlaubt (Liste voll, oder der Index gehört nicht mehr zur Liste, z. B. nach einem Wechsel
// der Hälfte). Verhindert, dass ein Entwurf ein falsches Makro überschreibt oder Lücken in der Liste erzeugt.
export function macroSaveIndex(macros, editIndex) {
  const list = Array.isArray(macros) ? macros : [];
  if (editIndex === -1) return list.length < MAX_MACROS ? list.length : null;
  return isValidIndex(editIndex, list.length) ? editIndex : null;
}

// true, wenn eine Taste einer Ebene MACRO_<idx> als Tap, Halten oder Doppel-Tipp nutzt
export function isMacroUsed(layers, idx, sequences) {
  const code = `MACRO_${idx}`;
  if (isLeaderActionUsed(sequences, code)) return true;
  const uses = k => (typeof k === "string" ? k === code : !!k && (k.tap === code || k.hold === code || k.dtap === code || k.ttap === code));
  return (layers || []).some(layer => (layer || []).some(row => (row || []).some(uses)));
}

// Wendet remap(code, pos) auf jeden Aktions-Code aller Ebenen an (Kopie). pos = { l, r, c, field };
// field null = Zelle als reiner Code-String.
function remapLayerCodes(layers, remap) {
  const next = JSON.parse(JSON.stringify(layers || []));
  next.forEach((layer, l) => (layer || []).forEach((row, r) => (row || []).forEach((k, c) => {
    if (typeof k === "string") row[c] = remap(k, { l, r, c, field: null });
    else if (k && typeof k === "object") ["tap", "hold", "dtap", "ttap"].forEach(f => { if (f in k) k[f] = remap(k[f], { l, r, c, field: f }); });
  })));
  return next;
}

// Entfernt das Makro idx und nummeriert die Verweise neu (wie removeKeyPairAt). Combos nutzen keine Makros.
// Leader-Sequenzen mit dem Makro entfallen (leaderRemoved, für restoreMacroAt), höhere Verweise rücken auf.
// Ändert nichts in-place; liefert { macros, layers, cleared, leaderSequences, leaderRemoved } oder null bei ungültigem Index.
// cleared: Positionen, deren Verweis auf das Makro geleert wurde (für restoreMacroAt).
export function removeMacroAt(config, idx) {
  const macros = (config && config.macros) || [];
  if (!isValidIndex(idx, macros.length)) return null;
  const cleared = [];
  const layers = remapLayerCodes(config.layers, (code, pos) => {
    const n = macroIndexFromCode(code);
    if (n < 0 || n < idx) return code;
    if (n > idx) return `MACRO_${n - 1}`;
    cleared.push(pos);
    return "NONE";
  });
  const leader = remapLeaderSequences(config.leaderSequences, "MACRO_", idx);
  return { macros: JSON.parse(JSON.stringify(macros.filter((_, i) => i !== idx))), layers, cleared,
    leaderSequences: leader.sequences, leaderRemoved: leader.removed };
}

// Rückgängig zu removeMacroAt auf dem aktuellen Stand: fügt das Makro wieder bei idx ein, rückt höhere Verweise
// zurück und setzt nur die geleerten Positionen wieder, die noch leer sind. Spätere Tastenänderungen bleiben.
// leaderRemoved: die mit dem Makro entfallenen Leader-Sequenzen ({ index, seq }); sie kommen an ihre Stelle zurück.
export function restoreMacroAt(config, idx, macro, cleared, leaderRemoved) {
  const macros = JSON.parse(JSON.stringify((config && config.macros) || []));
  if (!Number.isInteger(idx) || idx < 0 || idx > macros.length || macros.length >= MAX_MACROS) return null;
  macros.splice(idx, 0, JSON.parse(JSON.stringify(macro)));
  const wasCleared = new Set((cleared || []).map(p => `${p.l},${p.r},${p.c},${p.field}`));
  const layers = remapLayerCodes(config.layers, (code, pos) => {
    const n = macroIndexFromCode(code);
    if (n >= idx) return `MACRO_${n + 1}`;
    if (n < 0 && (code === "NONE" || code === "") && wasCleared.has(`${pos.l},${pos.r},${pos.c},${pos.field}`)) return `MACRO_${idx}`;
    return code;
  });
  const sequences = JSON.parse(JSON.stringify((config && config.leaderSequences) || [])).map(q => {
    const n = macroIndexFromCode(q.action);
    return n >= idx ? { ...q, action: `MACRO_${n + 1}` } : q;
  });
  for (const { index, seq } of (leaderRemoved || [])) {
    if (sequences.length < MAX_LEADER_SEQS) sequences.splice(Math.min(index, sequences.length), 0, JSON.parse(JSON.stringify(seq)));
  }
  return { macros, layers, leaderSequences: sequences };
}
