// @ts-check
// Config-Modell (ohne DOM)
// Grenzen, Validierung und Normalisierung der Config. Weitere Bereiche: combo-model, device-lines, timing-advisor,
// macro-model, layer-ops, typing-stats, presets, layout-diff, layout-profiles, layout-lint, layer-overview, cheat-sheet,
// practice und config-io (je ein Modul in js/).

import * as Dactyl from "./dactyl.js";
import { actionComboDenyText, actionMasterOnlyText } from "./actions.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { DEFAULT_LAYER_NAMES, isOneShotOrCapsWordCode, isValidIndex, LEADER_MAX_KEYS, MACRO_MAX_PAUSE_MS, macroIndexFromCode, MAX_ALT_REPEATS, MAX_KEY_OVERRIDES, MAX_KEY_PAIRS, MAX_LEADER_SEQS, MAX_MACRO_STEPS, MAX_MACROS } from "./keycodes.js";
import { COMBO_ALL_LAYERS, COMBO_WINDOW_MAX, COMBO_WINDOW_MIN, isValidComboKey, isValidComboLayerMask, isValidComboWindow } from "./combo-model.js";
import { CONFIG_SCHEMA_VERSION, MAX_COMBOS } from "./config-limits.js";
import { isValidMacro, normalizeMacroStep } from "./macro-model.js";
import { chordalExNormalize, clampSetting, hasDuplicateAltRepeat, hasDuplicateLeaderSequence, isKeyPairMember, isValidAltRepeat, isValidKeyOverride, isValidLeaderSequence, normalizeAltRepeat, normalizeKeyCell, normalizeKeyOverride, normalizeLeaderSequence, normalizeTriLayers, sanitizeCommandText } from "./key-model.js";

// Matrix- und Firmware-Grenzen (identisch zu dactyl_right.ino / server.py)
export { NUM_LAYERS, NUM_ROWS, NUM_COLS, isValidIndex };
// Ältere Configs: Combos mit MODIFIER_HOLD und One-Shot- oder Caps-Word-Aktion sandten nie etwas. Sie werden
// zu KEY_PRESS (wie migrate_config in server.py), statt die ganze Config ungültig zu machen. Ändert cfg in-place.
function migrateConfig(cfg) {
  if (!cfg || typeof cfg !== "object" || !Array.isArray(cfg.combos)) return cfg;
  cfg.combos = cfg.combos.map(cb => (cb && cb.behavior === "MODIFIER_HOLD" && isOneShotOrCapsWordCode(cb.action))
    ? { ...cb, behavior: "KEY_PRESS" } : cb);
  return cfg;
}

// Prüft eine importierte oder vom Server geladene Konfiguration und wirft bei ungültiger Struktur.
// profile: Hälfte, für die die Config bestimmt ist (fehlende Tasten und Combos, wie server.py)
export function validateConfigShape(cfg, profile) {
  if (!cfg || typeof cfg !== "object" || Array.isArray(cfg)) throw new Error("Konfiguration muss ein Objekt sein.");
  const version = cfg.schemaVersion;
  if (version !== undefined && (!Number.isInteger(version) || version < 0)) throw new Error("'schemaVersion' muss eine ganze Zahl ab 0 sein.");
  if (version > CONFIG_SCHEMA_VERSION) {
    throw new Error(`Die Konfiguration hat Schema-Version ${version}, diese App kennt nur bis ${CONFIG_SCHEMA_VERSION}. Bitte die App aktualisieren.`);
  }
  migrateConfig(cfg);
  if (!Array.isArray(cfg.layers) || cfg.layers.length === 0 || cfg.layers.length > NUM_LAYERS) {
    throw new Error(`'layers' muss 1..${NUM_LAYERS} Ebenen enthalten.`);
  }
  cfg.layers.forEach((layer, l) => {
    if (!Array.isArray(layer) || layer.length > NUM_ROWS || layer.some(row => !Array.isArray(row) || row.length > NUM_COLS)) {
      throw new Error(`Ebene ${l} hat keine gültige ${NUM_ROWS}x${NUM_COLS}-Matrix.`);
    }
  });
  if (cfg.combos !== undefined) {
    if (!Array.isArray(cfg.combos) || cfg.combos.length > MAX_COMBOS) throw new Error(`'combos' muss eine Liste mit maximal ${MAX_COMBOS} Einträgen sein.`);
    cfg.combos.forEach((cb, i) => {
      const ok = cb && typeof cb === "object" && cb.key1 && cb.key2 &&
        isValidIndex(cb.key1.r, NUM_ROWS) && isValidIndex(cb.key1.c, NUM_COLS) &&
        isValidIndex(cb.key2.r, NUM_ROWS) && isValidIndex(cb.key2.c, NUM_COLS);
      if (!ok) throw new Error(`Combo ${i + 1} hat ungültige Tasten (key1/key2).`);
      if (cb.layerMask !== undefined && cb.layerMask !== null && !isValidComboLayerMask(cb.layerMask)) {
        throw new Error(`Combo ${i + 1} hat eine ungültige Ebenenmaske (1..${COMBO_ALL_LAYERS} erwartet).`);
      }
      if ((cb.side1 !== undefined && cb.side1 !== null) || (cb.side2 !== undefined && cb.side2 !== null)) {
        if (!Dactyl.SIDE_IDS.includes(cb.side1) || !Dactyl.SIDE_IDS.includes(cb.side2) || cb.side1 === cb.side2) {
          throw new Error(`Combo ${i + 1}: side1 und side2 müssen zwei verschiedene Hälften nennen.`);
        }
        if (cb.key3 !== undefined && cb.key3 !== null) throw new Error(`Combo ${i + 1}: Eine Hälften-Combo hat keine dritte Taste.`);
      }
      if (cb.key3 !== undefined && cb.key3 !== null) {
        if (!isValidComboKey(cb.key3)) throw new Error(`Combo ${i + 1} hat eine ungültige dritte Taste (key3).`);
        const same = k => k.r === cb.key3.r && k.c === cb.key3.c;
        if (same(cb.key1) || same(cb.key2)) throw new Error(`Combo ${i + 1}: Die dritte Taste muss sich von den ersten beiden unterscheiden.`);
      }
      if (cb.windowMs !== undefined && cb.windowMs !== null && !isValidComboWindow(cb.windowMs)) {
        throw new Error(`Combo ${i + 1} hat ein ungültiges Zeitfenster (${COMBO_WINDOW_MIN}..${COMBO_WINDOW_MAX} ms erwartet).`);
      }
    });
  }
  if (cfg.keyPairs !== undefined) {
    if (!Array.isArray(cfg.keyPairs) || cfg.keyPairs.length > MAX_KEY_PAIRS) {
      throw new Error(`'keyPairs' muss eine Liste mit maximal ${MAX_KEY_PAIRS} Einträgen sein.`);
    }
    cfg.keyPairs.forEach((p, i) => {
      if (!p || typeof p !== "object" || !isKeyPairMember(p.first) || !isKeyPairMember(p.second)) {
        throw new Error(`Tastenpaar ${i} braucht zwei gültige Tasten (first/second).`);
      }
    });
  }
  if (cfg.keyOverrides !== undefined) {
    if (!Array.isArray(cfg.keyOverrides) || cfg.keyOverrides.length > MAX_KEY_OVERRIDES) {
      throw new Error(`'keyOverrides' muss eine Liste mit maximal ${MAX_KEY_OVERRIDES} Einträgen sein.`);
    }
    if (cfg.keyOverrides.length > 0 && profile && !profile.master) {
      throw new Error(`Tasten-Überschreibungen gelten nur für die ${Dactyl.SIDE_PROFILES[Dactyl.getMasterSide()].label} (Master).`);
    }
    cfg.keyOverrides.forEach((o, i) => {
      if (!isValidKeyOverride(o)) {
        throw new Error(`Tasten-Überschreibung ${i} braucht Modifier (ctrl, shift, alt, gui) und zwei normale Tasten (key, replacement).`);
      }
    });
  }
  if (cfg.leaderSequences !== undefined) {
    if (!Array.isArray(cfg.leaderSequences) || cfg.leaderSequences.length > MAX_LEADER_SEQS) {
      throw new Error(`'leaderSequences' muss eine Liste mit maximal ${MAX_LEADER_SEQS} Einträgen sein.`);
    }
    cfg.leaderSequences.forEach((q, i) => {
      if (!isValidLeaderSequence(q)) {
        throw new Error(`Leader-Sequenz ${i} braucht 1..${LEADER_MAX_KEYS} normale Tasten (keys) und eine Aktion (Taste, Tastenpaar oder Makro).`);
      }
    });
    if (hasDuplicateLeaderSequence(cfg.leaderSequences)) throw new Error("Zwei Leader-Sequenzen haben dieselben Tasten.");
  }
  if (cfg.altRepeats !== undefined) {
    if (!Array.isArray(cfg.altRepeats) || cfg.altRepeats.length > MAX_ALT_REPEATS) {
      throw new Error(`'altRepeats' muss eine Liste mit maximal ${MAX_ALT_REPEATS} Einträgen sein.`);
    }
    cfg.altRepeats.forEach((e, i) => {
      if (!isValidAltRepeat(e)) throw new Error(`Alt-Repeat-Paar ${i} braucht zwei Tasten (key, alt) mit Codes 1..255.`);
    });
    if (hasDuplicateAltRepeat(cfg.altRepeats)) throw new Error("Zwei Alt-Repeat-Paare haben dieselbe Taste.");
  }
  if (cfg.macros !== undefined) {
    if (!Array.isArray(cfg.macros) || cfg.macros.length > MAX_MACROS) {
      throw new Error(`'macros' muss eine Liste mit maximal ${MAX_MACROS} Einträgen sein.`);
    }
    cfg.macros.forEach((m, i) => {
      if (!isValidMacro(m)) {
        throw new Error(`Makro ${i} ist ungültig (max. ${MAX_MACRO_STEPS} Schritte; tap/down/up mit normaler Taste, pause 1..${MACRO_MAX_PAUSE_MS} ms, repeat nur über vorhandene Schritte ohne Schachtelung).`);
      }
    });
  }
  if ((cfg.combos || []).some(cb => cb && macroIndexFromCode(cb.action) >= 0)) throw new Error("Combos unterstützen keine Makros.");
  // Kein Combo-Ziel: Aktionen mit comboAllowed false in actions.json (js/actions.js); die Meldung kommt aus der Tabelle
  for (const cb of cfg.combos || []) {
    const deny = cb ? actionComboDenyText(cb.action) : "";
    if (deny) throw new Error(`Combos unterstützen ${deny}.`);
  }
  // Master-Aktionen (DM_*, HOST_n, KEEP_AWAKE; Flag masterOnly in actions.json) hat nur der Master (wie validate_config in server.py)
  if (profile && !profile.master && Array.isArray(cfg.layers)) {
    for (const layer of cfg.layers) {
      if (!Array.isArray(layer)) continue;
      for (const row of layer) {
        if (!Array.isArray(row)) continue;
        for (const cell of row) {
          const actions = typeof cell === "string" ? [cell] : (cell && typeof cell === "object" ? [cell.tap, cell.hold, cell.dtap, cell.ttap] : []);
          for (const a of actions) {
            const text = actionMasterOnlyText(a);
            if (text) throw new Error(`${text} nur für die ${Dactyl.SIDE_PROFILES[Dactyl.getMasterSide()].label} (Master).`);
          }
        }
      }
    }
  }
  if (cfg.layerNames !== undefined && !Array.isArray(cfg.layerNames)) throw new Error("'layerNames' muss eine Liste sein.");
  if (cfg.settings !== undefined && (typeof cfg.settings !== "object" || cfg.settings === null)) throw new Error("'settings' muss ein Objekt sein.");
  const absent = Dactyl.absentKeyViolations(profile, cfg);
  if (absent.length) throw new Error(`Diese Tasten gibt es auf der ${profile.label} nicht: ${absent.join(", ")}`);
}

// Normalisiert importierte oder vom Server geladene Konfigurationen (nach validateConfigShape).
// profile liefert den Gerätenamen ohne Eintrag ("Dactyl Keyboard" rechts, "Dactyl Links" links).
/** @param {any} cfg @param {any} profile @returns {import("../types/config").Config} */
export function normalizeConfig(cfg, profile) {
  if (!cfg || typeof cfg !== "object") cfg = {};
  cfg.schemaVersion = CONFIG_SCHEMA_VERSION;
  cfg.layers = Array.isArray(cfg.layers)
    ? cfg.layers.slice(0, NUM_LAYERS).map(layer => Array.isArray(layer)
      ? layer.slice(0, NUM_ROWS).map(row => Array.isArray(row) ? row.slice(0, NUM_COLS).map(normalizeKeyCell) : [])
      : [])
    : [];
  cfg.combos = Array.isArray(cfg.combos)
    ? cfg.combos.filter(cb => cb && cb.key1 && cb.key2 &&
        isValidIndex(cb.key1.r, NUM_ROWS) && isValidIndex(cb.key1.c, NUM_COLS) &&
        isValidIndex(cb.key2.r, NUM_ROWS) && isValidIndex(cb.key2.c, NUM_COLS)).slice(0, MAX_COMBOS)
        // Eine ungültige Maske wird zu "alle Ebenen"; die Maske für alle Ebenen steht nicht in der Datei.
        // Eine ungültige oder doppelte dritte Taste und ein ungültiges Fenster entfallen (zwei Tasten, globales Fenster).
        .map(cb => {
          const { layerMask, key3, windowMs, side1, side2, ...rest } = cb;
          const out = isValidComboLayerMask(layerMask) && layerMask !== COMBO_ALL_LAYERS ? { ...rest, layerMask } : rest;
          // Eine Hälften-Combo braucht zwei bekannte, verschiedene Hälften und hat keine dritte Taste; sonst entfallen die Felder
          const bilateral = Dactyl.SIDE_IDS.includes(side1) && Dactyl.SIDE_IDS.includes(side2) && side1 !== side2;
          if (bilateral) { out.side1 = side1; out.side2 = side2; }
          const distinct = !bilateral && isValidComboKey(key3) && !(key3.r === cb.key1.r && key3.c === cb.key1.c) &&
            !(key3.r === cb.key2.r && key3.c === cb.key2.c);
          if (distinct) out.key3 = key3;
          if (isValidComboWindow(windowMs)) out.windowMs = windowMs;
          return out;
        })
    : [];
  cfg.keyPairs = Array.isArray(cfg.keyPairs)
    ? cfg.keyPairs.filter(p => p && isKeyPairMember(p.first) && isKeyPairMember(p.second))
        .slice(0, MAX_KEY_PAIRS).map(p => ({ first: p.first, second: p.second }))
    : [];
  // Nur der Master trägt Überschreibungen; die Liste der anderen Hälfte bleibt leer
  cfg.keyOverrides = Array.isArray(cfg.keyOverrides) && profile && profile.master
    ? cfg.keyOverrides.filter(isValidKeyOverride).slice(0, MAX_KEY_OVERRIDES).map(normalizeKeyOverride)
    : [];
  // Ungültige oder doppelte Sequenzen entfallen (der erste Eintrag mit denselben Tasten gewinnt)
  const leaderList = [];
  for (const q of Array.isArray(cfg.leaderSequences) ? cfg.leaderSequences : []) {
    if (!isValidLeaderSequence(q) || leaderList.length >= MAX_LEADER_SEQS) continue;
    if (!hasDuplicateLeaderSequence([...leaderList, q])) leaderList.push(normalizeLeaderSequence(q));
  }
  cfg.leaderSequences = leaderList;
  // Ungültige oder doppelte Alt-Repeat-Paare entfallen (das erste mit derselben Taste gewinnt)
  const altList = [];
  for (const e of Array.isArray(cfg.altRepeats) ? cfg.altRepeats : []) {
    if (!isValidAltRepeat(e) || altList.length >= MAX_ALT_REPEATS) continue;
    if (!hasDuplicateAltRepeat([...altList, e])) altList.push(normalizeAltRepeat(e));
  }
  cfg.altRepeats = altList;
  // Ein ungültiges Makro wird leer, nicht entfernt: MACRO_<n> verweist per Index, die Indizes bleiben gleich
  cfg.macros = Array.isArray(cfg.macros)
    ? cfg.macros.slice(0, MAX_MACROS).map((m, i) => ({
        name: sanitizeCommandText(m && m.name, `Makro ${i}`),
        steps: isValidMacro(m) ? m.steps.map(normalizeMacroStep) : [],
        // Das Feld steht nur bei gesetztem Flag: Makros ohne Wiederholung behalten ihre Form
        ...(isValidMacro(m) && m.repeat === true ? { repeat: true } : {})
      }))
    : [];
  const names = Array.isArray(cfg.layerNames) ? cfg.layerNames : [];
  cfg.layerNames = DEFAULT_LAYER_NAMES.map((def, i) => sanitizeCommandText(names[i], def));
  const s = (cfg.settings && typeof cfg.settings === "object") ? cfg.settings : {};
  cfg.settings = {
    deviceName: sanitizeCommandText(s.deviceName, profile.deviceName),
    debounceMs: clampSetting("debounceMs", s.debounceMs ?? 5),
    debounceMode: clampSetting("debounceMode", s.debounceMode ?? 0),
    comboTimeoutMs: clampSetting("comboTimeoutMs", s.comboTimeoutMs ?? 40),
    tappingTermMs: clampSetting("tappingTermMs", s.tappingTermMs ?? 200),
    holdTapMode: clampSetting("holdTapMode", s.holdTapMode ?? 0),
    quickTapMs: clampSetting("quickTapMs", s.quickTapMs ?? 0),
    leaderTimeoutMs: clampSetting("leaderTimeoutMs", s.leaderTimeoutMs ?? 1000),
    oneShotTimeoutMs: clampSetting("oneShotTimeoutMs", s.oneShotTimeoutMs ?? 0),
    layerTimeoutMs: clampSetting("layerTimeoutMs", s.layerTimeoutMs ?? 0),
    layerLockTimeoutMinutes: clampSetting("layerLockTimeoutMinutes", s.layerLockTimeoutMinutes ?? 0),
    autoMouseLayer: clampSetting("autoMouseLayer", s.autoMouseLayer ?? 255),
    mouseTimeoutMs: clampSetting("mouseTimeoutMs", s.mouseTimeoutMs ?? 500),
    mouseMaxStep: clampSetting("mouseMaxStep", s.mouseMaxStep ?? 16),
    mouseAccelMs: clampSetting("mouseAccelMs", s.mouseAccelMs ?? 80),
    requirePriorIdleMs: clampSetting("requirePriorIdleMs", s.requirePriorIdleMs ?? 0),
    chordalHold: clampSetting("chordalHold", s.chordalHold ?? 0),
    chordalHoldExclusions: chordalExNormalize(s.chordalHoldExclusions),
    retroTap: clampSetting("retroTap", s.retroTap ?? 0),
    numWordLayer: clampSetting("numWordLayer", s.numWordLayer ?? 1),
    bootLayer: clampSetting("bootLayer", s.bootLayer ?? 0),
    autoShift: clampSetting("autoShift", s.autoShift ?? 0),
    autoShiftMs: clampSetting("autoShiftMs", s.autoShiftMs ?? 175),
    triLayers: normalizeTriLayers(s.triLayers),
    capsLed: clampSetting("capsLed", s.capsLed ?? 0),
    standbyTimeoutMinutes: clampSetting("standbyTimeoutMinutes", s.standbyTimeoutMinutes ?? 5),
    sleepTimeoutMinutes: clampSetting("sleepTimeoutMinutes", s.sleepTimeoutMinutes ?? 60)
  };
  return cfg;
}
