// Layout-Diff vor dem Sync (ohne DOM): lokale Belegung gegen GET_CONFIG des Geräts.

import * as Dactyl from "./dactyl.js";
import { ACT_KEY_PAIR_BASE, ACT_MACRO_BASE, actionCodeToNumeric, applyMatrixData, DEFAULT_LAYER_NAMES, findDefinitionByCode, isValidIndex, KEY_OVERRIDE_MOD_LABELS, KEY_OVERRIDE_MODS, keyHoldFlavor, keyQuickTap, keyTapTerm, keyToNumericActions, keyTtapCode, LEADER_MAX_KEYS, MACRO_REPEAT_MAX_COUNT, MACRO_STEP_TYPES, MAX_ALT_REPEATS, MAX_KEY_OVERRIDES, MAX_KEY_PAIRS, MAX_LEADER_SEQS, MAX_MACRO_STEPS, MAX_MACROS, QUICK_TAP_KEY_OFF } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { COMBO_ALL_LAYERS, COMBO_BEHAVIORS, COMBO_NO_KEY, COMBO_WINDOW_MAX, comboIsBilateral, comboLayerMask, comboMaskLayers, comboSideFlag, comboThirdKey, comboWindowMs, isValidComboLayerMask, orderedCombos } from "./combo-model.js";
import { isPhysicalKey, MAX_COMBOS } from "./config-limits.js";
import { normalizeConfig, validateConfigShape } from "./config-model.js";
import { chordalExHas, chordalExNormalize, KEY_OVERRIDE_STRICT_BIT, keyOverrideLayerMask, keyOverrideModsByte, leaderKeyNumbers, sanitizeCommandText } from "./key-model.js";
import { transparentLayer } from "./layer-ops.js";
import { isValidMacro, isValidMacroRepeatSlice, macroStepTuple, macroTupleActionNumber, normalizeMacroStep } from "./macro-model.js";

export function createDeviceSnapshot() {
  return {
    names: null, tap: [], hold: [], dtap: [], ttap: [], term: [], flavor: [], qtap: [],
    chordalEx: null, // CHORDAL_EX-Zeile (Firmware vor Stand 53 sendet keine): 16-stelliger Hex-String oder null
    counts: { combos: null, pairs: null, macros: null, overrides: null, leader: null, altrep: null }, combos: [], pairs: [], macros: [], overrides: [], leader: [], altrep: [], macroLens: [], macroRep: [], listsBroken: false,
    // DEVICE_INFO der Hälfte (nur beim Laden der kompletten Config gelesen), sonst null
    info: null
  };
}

const COMBO_BEHAVIOR_CODES = { KEY_PRESS: 0, MODIFIER_HOLD: 1, LAYER_TOGGLE: 2 };

const LIST_COUNT_MAX = { "COMBO_COUNT:": MAX_COMBOS, "PAIR_COUNT:": MAX_KEY_PAIRS, "MACRO_COUNT:": MAX_MACROS, "OVERRIDE_COUNT:": MAX_KEY_OVERRIDES, "LEADER_COUNT:": MAX_LEADER_SEQS, "ALTREP_COUNT:": MAX_ALT_REPEATS };

const LIST_DATA_PREFIXES = ["COMBO_DATA:", "PAIR_DATA:", "MACRO_DATA:", "OVERRIDE_DATA:", "LEADER_DATA:", "ALTREP_DATA:"];

// Übernimmt die Zeile "CHORDAL_EX:<hex>" in den Snapshot. Gibt true zurück, wenn die Zeile diese Art ist (auch bei
// ungültigem Inhalt: verbraucht, der Wert bleibt dann null = nicht verglichen).
export function captureChordalExLine(snapshot, line) {
  if (!line.startsWith("CHORDAL_EX:")) return false;
  const body = line.substring(11).trim();
  snapshot.chordalEx = /^[0-9a-fA-F]{1,16}$/.test(body) ? chordalExNormalize(body) : null;
  return true;
}

// Übernimmt eine Zeile ..._COUNT: oder ..._DATA: in den Snapshot. Gibt true zurück, wenn die Zeile eine dieser
// Arten ist (auch bei ungültigem Inhalt: verbraucht, der Snapshot gilt dann als unvollständig).
export function captureListLine(snapshot, line) {
  const prefix = line.substring(0, line.indexOf(":") + 1);
  if (!LIST_COUNT_MAX[prefix] && !LIST_DATA_PREFIXES.includes(prefix)) return false;
  const body = line.substring(prefix.length);
  const nums = (a, n, ok) => Array.isArray(a) && a.length === n && a.every(v => Number.isInteger(v) && v >= 0 && v <= 0xFFFF) && (!ok || ok(a));
  const fail = () => { snapshot.listsBroken = true; return true; };
  try {
    if (LIST_COUNT_MAX[prefix] !== undefined) {
      const n = /^\d{1,3}$/.test(body) ? Number(body) : -1;
      if (n < 0 || n > LIST_COUNT_MAX[prefix]) return fail();
      const kind = { "COMBO_COUNT:": "combos", "PAIR_COUNT:": "pairs", "MACRO_COUNT:": "macros", "OVERRIDE_COUNT:": "overrides", "LEADER_COUNT:": "leader", "ALTREP_COUNT:": "altrep" }[prefix];
      snapshot.counts[kind] = n;
      snapshot[kind] = [];
      if (kind === "macros") { snapshot.macroLens = []; snapshot.macroRep = []; }
      return true;
    }
    const data = JSON.parse(body);
    if (!data || typeof data !== "object") return fail();
    if (prefix === "MACRO_DATA:") {
      const count = snapshot.counts.macros;
      if (count === null || !isValidIndex(data.i, count) || !Number.isInteger(data.n) || data.n < 0 || data.n > MAX_MACRO_STEPS ||
          !Array.isArray(data.s) || !data.s.every(e => nums(e, 3, t => t[0] >= 1 && t[0] <= 5 && (t[0] !== MACRO_STEP_TYPES.repeat || (t[1] >= 1 && t[1] <= MAX_MACRO_STEPS - 1 && t[2] >= 1 && t[2] <= MACRO_REPEAT_MAX_COUNT)))) ||
          (data.r !== undefined && data.r !== 1)) return fail();
      if (snapshot.macroLens[data.i] === undefined) { snapshot.macroLens[data.i] = data.n; snapshot.macros[data.i] = []; snapshot.macroRep[data.i] = data.r === 1; }
      const steps = snapshot.macros[data.i];
      if (snapshot.macroLens[data.i] !== data.n || data.o !== steps.length || steps.length + data.s.length > data.n) return fail();
      // Ein repeat-Schritt mit ungültigem Ausschnitt (hinter den Anfang oder mit Schachtelung) bricht die Liste wie ein ungültiger Wert
      const merged = [...steps, ...data.s].map(t => t[0] === MACRO_STEP_TYPES.repeat ? { type: "repeat", stepsBack: t[1] } : { type: "other" });
      if (!merged.every((st, pos) => st.type !== "repeat" || isValidMacroRepeatSlice(merged, pos, st.stepsBack))) return fail();
      steps.push(...data.s);
      return true;
    }
    const isCombo = prefix === "COMBO_DATA:";
    const isOverride = prefix === "OVERRIDE_DATA:";
    const isLeader = prefix === "LEADER_DATA:";
    const isAltRepeat = prefix === "ALTREP_DATA:";
    const kind = isCombo ? "combos" : isOverride ? "overrides" : isLeader ? "leader" : isAltRepeat ? "altrep" : "pairs";
    const count = snapshot.counts[kind];
    const list = snapshot[kind];
    if (count === null || data.o !== list.length || !Array.isArray(data.e) || list.length + data.e.length > count ||
        !data.e.every(e => isCombo ? (nums(e, 6, t => t[4] <= 2) || nums(e, 7, t => t[4] <= 2 && isValidComboLayerMask(t[6])) ||
            nums(e, 10, t => t[4] <= 2 && isValidComboLayerMask(t[6]) && isDeviceComboThirdAndWindow(t)) ||
            nums(e, 12, t => t[4] <= 2 && isValidComboLayerMask(t[6]) && isDeviceComboThirdAndWindow(t) && t[10] <= 1 && t[11] <= 1 && t[10] !== t[11]))
          : isOverride ? (nums(e, 3, t => isDeviceOverrideMods(t[0])) || nums(e, 4, t => isDeviceOverrideMods(t[0]) && isValidComboLayerMask(t[3])))
          : isLeader ? nums(e, 5, isDeviceLeaderTuple) : isAltRepeat ? nums(e, 2, t => t[0] >= 1 && t[0] <= 0xFF && t[1] >= 1 && t[1] <= 0xFF) : nums(e, 2))) return fail();
    // Firmware vor der Ebenenmaske sendet 6 Werte je Combo (alle Ebenen), vor Stand 24 sieben (zwei Tasten, globales
    // Fenster). Alle Einträge werden auf zehn Werte ergänzt: ..., Maske, r3, c3, Fenster.
    list.push(...(isCombo ? data.e.map(e => [...e, ...[COMBO_ALL_LAYERS, COMBO_NO_KEY, COMBO_NO_KEY, 0].slice(e.length - 6)])
      : isOverride ? data.e.map(e => e.length === 3 ? [...e, COMBO_ALL_LAYERS] : e) : data.e));
  } catch (_) { return fail(); }
  return true;
}

// Leader-Eintrag vom Gerät: [Aktion, k1..k4]; Tasten 1..255 ohne Modifier, nach der ersten leeren Stelle nur Nullen
function isDeviceLeaderTuple(t) {
  const code = n => (n >= 0x80 && n <= 0x87) ? false : (n >= 1 && n <= 0xFF);
  const actionOk = code(t[0]) || (t[0] >= ACT_KEY_PAIR_BASE && t[0] < ACT_KEY_PAIR_BASE + MAX_KEY_PAIRS) ||
    (t[0] >= ACT_MACRO_BASE && t[0] < ACT_MACRO_BASE + MAX_MACROS);
  if (!actionOk || !code(t[1])) return false;
  let ended = false;
  for (let i = 2; i <= LEADER_MAX_KEYS; i++) {
    if (t[i] === 0) { ended = true; continue; }
    if (ended || !code(t[i])) return false;
  }
  return true;
}

// "absent": das Gerät sendet keine Listen (Firmware vor Stand 5). "complete": alle Listen vollständig gelesen.
// "incomplete": Listen begonnen, aber eine Zeile fehlt oder war ungültig.
// Dritte Taste und Fenster eines Combo-Eintrags vom Gerät: keine Taste (255, 255) oder eine Taste in der Matrix, Fenster 0..500
function isDeviceComboThirdAndWindow(t) {
  const none = t[7] === COMBO_NO_KEY && t[8] === COMBO_NO_KEY;
  return (none || (t[7] < NUM_ROWS && t[8] < NUM_COLS)) && t[9] <= COMBO_WINDOW_MAX;
}

function snapshotListsState(snapshot) {
  if (!snapshot) return "absent";
  const c = snapshot.counts;
  const none = c.combos === null && c.pairs === null && c.macros === null && c.overrides === null && c.leader === null && c.altrep === null;
  if (none && !snapshot.listsBroken) return "absent";
  if (snapshot.listsBroken || c.combos === null || c.pairs === null || c.macros === null) return "incomplete";
  if (snapshot.combos.length !== c.combos || snapshot.pairs.length !== c.pairs) return "incomplete";
  // Die Überschreibungen sendet nur der Master ab Stand 7: ohne Zähler gibt es nichts zu vergleichen,
  // ein begonnener Block muss vollständig sein
  if (c.overrides !== null && snapshot.overrides.length !== c.overrides) return "incomplete";
  // Die Leader-Sequenzen senden beide Hälften ab Stand 26; Firmware davor sendet keinen Zähler
  if (c.leader !== null && snapshot.leader.length !== c.leader) return "incomplete";
  // Die Alt-Repeat-Paare senden beide Hälften ab Stand 34
  if (c.altrep !== null && snapshot.altrep.length !== c.altrep) return "incomplete";
  for (let i = 0; i < c.macros; i++) {
    if (snapshot.macroLens[i] === undefined || snapshot.macros[i].length !== snapshot.macroLens[i]) return "incomplete";
  }
  return "complete";
}

function snapshotListsKnown(snapshot) {
  return snapshotListsState(snapshot) === "complete";
}

// Lokale Listen als Zahlen-Tupel, so wie die Firmware sie sendet
function localComboTuples(cfg) {
  return orderedCombos(cfg).slice(0, MAX_COMBOS).map(cb => {
    const third = comboThirdKey(cb);
    const tuple = [cb.key1.r, cb.key1.c, cb.key2.r, cb.key2.c, COMBO_BEHAVIOR_CODES[cb.behavior] ?? 0, actionCodeToNumeric(cb.action),
      comboLayerMask(cb), third ? third.r : COMBO_NO_KEY, third ? third.c : COMBO_NO_KEY, comboWindowMs(cb)];
    // Hälften-Combo: zwei Werte mehr (Taste 1 links, Taste 2 links); normale Combos behalten zehn Werte
    if (comboIsBilateral(cb)) tuple.push(comboSideFlag(cb.side1), comboSideFlag(cb.side2));
    return tuple;
  });
}

function localPairTuples(cfg) {
  return (cfg.keyPairs || []).slice(0, MAX_KEY_PAIRS).map(p => [actionCodeToNumeric(p.first), actionCodeToNumeric(p.second)]);
}

// mods-Byte des Geräts: Klassen 1..15, dazu optional das Strict-Bit
function isDeviceOverrideMods(v) {
  return Number.isInteger(v) && v >= 1 && v <= 31 && (v & 15) !== 0;
}

function localOverrideTuples(cfg) {
  return (cfg.keyOverrides || []).slice(0, MAX_KEY_OVERRIDES).map(o => [keyOverrideModsByte(o), actionCodeToNumeric(o.key), actionCodeToNumeric(o.replacement), keyOverrideLayerMask(o)]);
}

function localAltRepeatTuples(cfg) {
  return (cfg.altRepeats || []).slice(0, MAX_ALT_REPEATS).map(e => [actionCodeToNumeric(e.key), actionCodeToNumeric(e.alt)]);
}

function describeAltRepeatTuple(t) {
  return `${findDefinitionByCode(t[0]).label} → ${findDefinitionByCode(t[1]).label}`;
}

function localLeaderTuples(cfg) {
  return (cfg.leaderSequences || []).slice(0, MAX_LEADER_SEQS).map(q => [actionCodeToNumeric(q.action), ...leaderKeyNumbers(q.keys)]);
}

function localMacroSteps(cfg) {
  return (cfg.macros || []).slice(0, MAX_MACROS).map(m => m.steps.map(macroStepTuple));
}

const MACRO_STEP_NAMES = { 1: "Tippen", 2: "Drücken", 3: "Loslassen", 4: "Pause", 5: "Wiederholen" };

function describeComboTuple(t) {
  const behavior = ["", " (Modifier halten)", " (Ebene umschalten)"][t[4]] || "";
  const mask = t[6] === undefined ? COMBO_ALL_LAYERS : t[6];
  const layers = mask === COMBO_ALL_LAYERS ? "" : ` (${comboMaskLayers(mask).length === 1 ? "Ebene" : "Ebenen"} ${comboMaskLayers(mask).join(", ")})`;
  const third = t[7] !== undefined && t[7] !== COMBO_NO_KEY && t[8] !== COMBO_NO_KEY ? ` + R${t[7]}C${t[8]}` : "";
  const window = t[9] ? ` (Fenster ${t[9]} ms)` : "";
  // Hälften-Combo: die Hälfte jeder Taste (Wert 1 = links)
  const half = v => (v ? "L" : "R");
  const k1 = t.length === 12 ? `${half(t[10])}:R${t[0]}C${t[1]}` : `R${t[0]}C${t[1]}`;
  const k2 = t.length === 12 ? `${half(t[11])}:R${t[2]}C${t[3]}` : `R${t[2]}C${t[3]}`;
  return `${k1} + ${k2}${third} → ${findDefinitionByCode(t[5]).label}${behavior}${layers}${window}`;
}

function describePairTuple(t) {
  return `${findDefinitionByCode(t[0]).label} + ${findDefinitionByCode(t[1]).label}`;
}

function describeOverrideTuple(t) {
  const mods = Object.keys(KEY_OVERRIDE_MODS).filter(m => t[0] & KEY_OVERRIDE_MODS[m]).map(m => KEY_OVERRIDE_MOD_LABELS[m]).join(" + ") +
    (t[0] & KEY_OVERRIDE_STRICT_BIT ? " (nur diese)" : "");
  return `${mods} + ${findDefinitionByCode(t[1]).label} → ${findDefinitionByCode(t[2]).label}${keyOverrideLayerSuffix(t[3])}`;
}

function describeLeaderTuple(t) {
  const keys = t.slice(1).filter(n => n > 0).map(n => findDefinitionByCode(n).label).join(", ");
  return `${keys} → ${findDefinitionByCode(t[0]).label}`;
}

function describeMacroSteps(steps) {
  if (!steps) return "—";
  if (steps.length === 0) return "leer";
  return steps.map(st => st[0] === 4 ? `Pause ${st[2]} ms` : st[0] === 5 ? `Wiederholen ${st[2]}× die letzten ${st[1]}` : `${MACRO_STEP_NAMES[st[0]] || "?"} ${findDefinitionByCode(st[1]).label}`).join(", ");
}

// Speichert eine Matrix aus GET_CONFIG als Zahlencodes. Gibt true zurück, wenn übernommen.
export function captureMatrixData(snapshot, field, data) {
  if (!snapshot || !["tap", "hold", "dtap", "ttap", "term", "flavor", "qtap"].includes(field)) return false;
  if (!data || !isValidIndex(data.l, NUM_LAYERS) || !Array.isArray(data.k)) return false;
  const matrix = [];
  for (let r = 0; r < NUM_ROWS; r++) {
    const row = Array.isArray(data.k[r]) ? data.k[r] : [];
    matrix.push([]);
    for (let c = 0; c < NUM_COLS; c++) {
      const code = row[c];
      matrix[r].push(Number.isInteger(code) && code >= 0 && code <= 0xFFFF ? code : 0);
    }
  }
  snapshot[field][data.l] = matrix;
  return true;
}

export function isDeviceSnapshotComplete(snapshot) {
  if (!snapshot || !Array.isArray(snapshot.names)) return false;
  for (let l = 0; l < NUM_LAYERS; l++) {
    if (!snapshot.tap[l] || !snapshot.hold[l] || !snapshot.dtap[l]) return false;
  }
  return true;
}

// Gleiche Regel wie keyToNumericActions: Halten ohne Tap wirkt als Tap, Doppel-Tipp braucht einen Tap
function normalizeDeviceActions(tapCode, holdCode, dtapCode) {
  if (!tapCode) return { tapCode: holdCode || 0, holdCode: 0, dtapCode: 0 };
  return { tapCode, holdCode: holdCode || 0, dtapCode: dtapCode || 0 };
}

// Baut aus einer Config einen Geräte-Snapshot, als hätte ein Gerät mit genau dieser Belegung GET_CONFIG gesendet.
// So vergleicht diffKeymap zwei Configs (Profil laden). Die Regeln für Tapping-Term, Variante, Quick-Tap und
// Dreifach-Tipp spiegeln die Normalisierung von diffKeymap auf der Geräteseite.
function snapshotFromConfig(cfg) {
  const snap = createDeviceSnapshot();
  snap.names = Array.from({ length: NUM_LAYERS }, (_, l) => sanitizeCommandText(cfg.layerNames && cfg.layerNames[l], DEFAULT_LAYER_NAMES[l]));
  const grid = () => Array.from({ length: NUM_ROWS }, () => Array(NUM_COLS).fill(0));
  for (const f of ["tap", "hold", "dtap", "ttap", "term", "flavor", "qtap"]) snap[f] = Array.from({ length: NUM_LAYERS }, grid);
  for (let l = 0; l < NUM_LAYERS; l++) {
    const layer = (cfg.layers && cfg.layers[l]) || [];
    for (let r = 0; r < NUM_ROWS; r++) {
      for (let c = 0; c < NUM_COLS; c++) {
        const key = (layer[r] || [])[c];
        const a = keyToNumericActions(key);
        snap.tap[l][r][c] = a.tapCode;
        snap.hold[l][r][c] = a.holdCode;
        snap.dtap[l][r][c] = a.dtapCode;
        snap.ttap[l][r][c] = a.tapCode && a.dtapCode ? keyTtapCode(key) : 0;
        snap.term[l][r][c] = a.holdCode || a.dtapCode ? keyTapTerm(key) : 0;
        snap.flavor[l][r][c] = a.holdCode || a.dtapCode ? keyHoldFlavor(key) : 0;
        snap.qtap[l][r][c] = a.holdCode && !a.dtapCode ? keyQuickTap(key) : 0;
      }
    }
  }
  snap.chordalEx = chordalExNormalize(cfg.settings && cfg.settings.chordalHoldExclusions);
  snap.combos = localComboTuples(cfg);
  snap.pairs = localPairTuples(cfg);
  snap.overrides = localOverrideTuples(cfg);
  snap.leader = localLeaderTuples(cfg);
  snap.altrep = localAltRepeatTuples(cfg);
  snap.macros = localMacroSteps(cfg);
  snap.macroLens = snap.macros.map(steps => steps.length);
  snap.macroRep = (cfg.macros || []).slice(0, MAX_MACROS).map(m => m.repeat === true);
  snap.counts = { combos: snap.combos.length, pairs: snap.pairs.length, macros: snap.macros.length, overrides: snap.overrides.length, leader: snap.leader.length, altrep: snap.altrep.length };
  return snap;
}

// Diff für "Profil laden": lokale Belegung (cfg) gegen die Belegung des Profils (target, schon normalisiert).
// Im Ergebnis steht das Profil in den Feldern "device" (die Seite, die beim Laden gilt), cfg in "local".
export function diffConfigs(cfg, target, profile) {
  const diff = diffKeymap(cfg, snapshotFromConfig(target), profile);
  return { diff, settingsRows: diffSettings(target.settings, cfg.settings) };
}

// Unterschiede pro physischer Taste und pro Ebenen-Name. device/local = { tapCode, holdCode, dtapCode }.
export function diffKeymap(cfg, snapshot, profile) {
  const keys = [];
  const names = [];
  for (let l = 0; l < NUM_LAYERS; l++) {
    const layer = (cfg.layers && cfg.layers[l]) || [];
    for (let r = 0; r < NUM_ROWS; r++) {
      for (let c = 0; c < NUM_COLS; c++) {
        if (!isPhysicalKey(r, c, profile)) continue;
        const local = keyToNumericActions((layer[r] || [])[c]);
        const device = normalizeDeviceActions(snapshot.tap[l][r][c], snapshot.hold[l][r][c], snapshot.dtap[l][r][c]);
        // Dreifach-Tipp-Aktion: nur vergleichen, wenn das Gerät TTAP_DATA meldet (Firmware davor kennt sie nicht);
        // sie wirkt nur mit Tap- und Doppel-Tipp-Aktion
        if (snapshot.ttap && snapshot.ttap[l]) {
          local.ttapCode = keyTtapCode((layer[r] || [])[c]);
          device.ttapCode = device.tapCode && device.dtapCode ? (snapshot.ttap[l][r][c] || 0) : 0;
        }
        // Eigener Tapping-Term: nur vergleichen, wenn das Gerät TERM_DATA meldet (Firmware davor kennt ihn nicht)
        if (snapshot.term && snapshot.term[l]) {
          local.tapTerm = keyTapTerm((layer[r] || [])[c]);
          device.tapTerm = device.holdCode || device.dtapCode ? (snapshot.term[l][r][c] || 0) : 0;
        }
        // Eigene Hold-Tap-Variante: ebenso nur mit FLAVOR_DATA (Firmware davor kennt sie nicht)
        if (snapshot.flavor && snapshot.flavor[l]) {
          local.holdFlavor = keyHoldFlavor((layer[r] || [])[c]);
          device.holdFlavor = device.holdCode || device.dtapCode ? (snapshot.flavor[l][r][c] || 0) : 0;
        }
        // Eigener Quick-Tap-Term: ebenso nur mit QTAP_DATA; wirkt nur mit Halte-Aktion ohne Doppel-Tipp-Aktion
        if (snapshot.qtap && snapshot.qtap[l]) {
          local.quickTap = keyQuickTap((layer[r] || [])[c]);
          device.quickTap = device.holdCode && !device.dtapCode ? (snapshot.qtap[l][r][c] || 0) : 0;
        }
        if (local.tapCode !== device.tapCode || local.holdCode !== device.holdCode || local.dtapCode !== device.dtapCode ||
            (local.ttapCode || 0) !== (device.ttapCode || 0) || (local.tapTerm || 0) !== (device.tapTerm || 0) || (local.holdFlavor || 0) !== (device.holdFlavor || 0) || (local.quickTap || 0) !== (device.quickTap || 0)) {
          keys.push({ l, r, c, device, local });
        }
      }
    }
    const localName = sanitizeCommandText(cfg.layerNames && cfg.layerNames[l], DEFAULT_LAYER_NAMES[l]);
    const deviceName = sanitizeCommandText(snapshot.names[l], DEFAULT_LAYER_NAMES[l]);
    if (localName !== deviceName) names.push({ l, device: deviceName, local: localName });
  }
  // Chordal-Hold-Ausnahmen: nur vergleichen, wenn das Gerät CHORDAL_EX meldet (Firmware vor Stand 53 nicht)
  const chordal = [];
  if (snapshot.chordalEx) {
    const local = chordalExNormalize(cfg.settings && cfg.settings.chordalHoldExclusions);
    for (let r = 0; r < NUM_ROWS; r++) {
      for (let c = 0; c < NUM_COLS; c++) {
        if (!isPhysicalKey(r, c, profile)) continue;
        if (chordalExHas(snapshot.chordalEx, r, c) !== chordalExHas(local, r, c)) {
          chordal.push({ where: `Chordal-Hold-Ausnahme R${r}C${c}:`, device: chordalExHas(snapshot.chordalEx, r, c) ? "ja" : "nein", local: chordalExHas(local, r, c) ? "ja" : "nein" });
        }
      }
    }
  }
  return { keys, names, chordal, lists: diffLists(cfg, snapshot) };
}

// Banner "Gerät weicht ab" nach dem Verbinden: zeigt sich nur ohne vorgemerkte Änderung der Hälfte und bei
// mindestens einem Unterschied (Taste, Ebenen-Name oder Liste). Rückgabe { show, count }; startet keinen Sync.
export function staleLayoutState(cfg, snapshot, profile, pendingCount) {
  if (pendingCount > 0 || !snapshot || !isDeviceSnapshotComplete(snapshot)) return { show: false, count: 0 };
  const diff = diffKeymap(cfg, snapshot, profile);
  const lists = diff.lists || {};
  const listCount = ["combos", "pairs", "overrides", "leader", "altrep", "macros"]
    .reduce((n, key) => n + (lists[key] || []).length, 0);
  const count = diff.keys.length + diff.names.length + diff.chordal.length + listCount;
  return { show: count > 0, count };
}

// Unterschiede bei Combos, Tastenpaaren und Makros, jeweils je Index in der Reihenfolge der Liste (die Firmware
// prüft Combos in dieser Reihenfolge). Zeilen { where, device, local }. state = "absent" oder "incomplete":
// nichts wird verglichen.
function diffLists(cfg, snapshot) {
  const state = snapshotListsState(snapshot);
  const out = { known: state === "complete", state, combos: [], pairs: [], overrides: [], leader: [], altrep: [], macros: [] };
  if (!out.known) return out;
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  const compare = (target, label, device, local, describe) => {
    for (let i = 0; i < Math.max(device.length, local.length); i++) {
      if (!same(device[i], local[i])) {
        target.push({ where: `${label} ${i}`, device: device[i] ? describe(device[i]) : "—", local: local[i] ? describe(local[i]) : "—" });
      }
    }
  };
  compare(out.combos, "Combo", snapshot.combos, localComboTuples(cfg), describeComboTuple);
  compare(out.pairs, "Paar", snapshot.pairs, localPairTuples(cfg), describePairTuple);
  // Nur wenn das Gerät Überschreibungen meldet (Master ab Stand 7); sonst gibt es nichts zu vergleichen
  if (snapshot.counts.overrides !== null) compare(out.overrides, "Überschreibung", snapshot.overrides, localOverrideTuples(cfg), describeOverrideTuple);
  // Nur wenn das Gerät Leader-Sequenzen meldet (ab Stand 26)
  if (snapshot.counts.leader !== null) compare(out.leader, "Leader", snapshot.leader, localLeaderTuples(cfg), describeLeaderTuple);
  // Nur wenn das Gerät Alt-Repeat-Paare meldet (ab Stand 34)
  if (snapshot.counts.altrep !== null) compare(out.altrep, "Alt-Repeat", snapshot.altrep, localAltRepeatTuples(cfg), describeAltRepeatTuple);
  // Schritte und Wiederholen-Flag zusammen vergleichen (Stand 39)
  const deviceMacros = Array.from({ length: snapshot.counts.macros }, (_, i) => snapshot.macros[i] && { steps: snapshot.macros[i], repeat: snapshot.macroRep[i] === true });
  const localMacros = localMacroSteps(cfg).map((steps, i) => ({ steps, repeat: cfg.macros[i].repeat === true }));
  compare(out.macros, "Makro", deviceMacros, localMacros, m => (m.repeat ? "↻ " : "") + describeMacroSteps(m.steps));
  return out;
}

// Einstellungen aus DEVICE_INFO; fehlende Felder behalten den Wert aus base (Firmware ohne das Feld)
function settingsFromDeviceInfo(info, base) {
  const out = { ...(base || {}) };
  if (!info || typeof info !== "object") return out;
  const map = {
    standby_timeout: "standbyTimeoutMinutes", sleep_timeout: "sleepTimeoutMinutes", debounce_ms: "debounceMs", dm: "debounceMode",
    combo_timeout_ms: "comboTimeoutMs", tapping_term_ms: "tappingTermMs", hold_tap_mode: "holdTapMode",
    quick_tap_ms: "quickTapMs", qt: "quickTapMs", leader_timeout_ms: "leaderTimeoutMs", ld: "leaderTimeoutMs", lt: "layerTimeoutMs", require_prior_idle_ms: "requirePriorIdleMs", pi: "requirePriorIdleMs", chordal_hold: "chordalHold", rt: "retroTap", nwl: "numWordLayer", bl: "bootLayer", ot: "oneShotTimeoutMs", aml: "autoMouseLayer", amt: "mouseTimeoutMs", llt: "layerLockTimeoutMinutes", mms: "mouseMaxStep", mac: "mouseAccelMs",
    as: "autoShift", at: "autoShiftMs"
  };
  for (const [key, field] of Object.entries(map)) if (info[key] !== undefined) out[field] = info[key];
  if (Array.isArray(info.tri_layer)) {
    out.triLayers = info.tri_layer.map(r => Array.isArray(r) ? { a: r[0], b: r[1], target: r[2] } : null);
  }
  if (info.caps_led === 0 || info.caps_led === 1) out.capsLed = info.caps_led;
  const name = deviceNameFromInfo(info);
  if (name) out.deviceName = name;
  return out;
}

// Gerätename aus DEVICE_INFO; im Config-Modus meldet das Gerät den Config-Namen ("Dactyl Config"):
// config_mode entscheidet, sonst der Name. Leer, wenn kein echter Gerätename vorliegt.
export function deviceNameFromInfo(info) {
  if (!info || typeof info.name !== "string" || !info.name) return "";
  const inConfigMode = info.config_mode !== undefined ? !!info.config_mode : info.name.includes("Config");
  return inConfigMode ? "" : info.name;
}

// Unterschiede der Einstellungen (Gerät gegen lokal) als Zeilen { where, device, local } für den Diff-Dialog
export function diffSettings(deviceSettings, localSettings) {
  const rows = [];
  const text = v => typeof v === "object" && v !== null ? JSON.stringify(v) : String(v);
  const keys = new Set([...Object.keys(deviceSettings || {}), ...Object.keys(localSettings || {})]);
  for (const key of keys) {
    const d = (deviceSettings || {})[key];
    const l = (localSettings || {})[key];
    if (JSON.stringify(d) !== JSON.stringify(l)) rows.push({ where: `Einstellung ${key}:`, device: text(d), local: text(l) });
  }
  return rows;
}

// Baut aus dem GET_CONFIG-Snapshot einer Hälfte eine vollständige Config (Tasten, Ebenen-Namen, Combos,
// Tastenpaare, Überschreibungen, Makros und Einstellungen aus DEVICE_INFO). baseCfg liefert nur Einstellungen,
// die das Gerät nicht meldet. Rückgabe: { config } oder { error }; bei jedem Fehler entsteht keine Config.
export function buildConfigFromSnapshot(snapshot, baseCfg, profile) {
  if (!isDeviceSnapshotComplete(snapshot)) return { error: "Die Belegung kam unvollständig an." };
  const state = snapshotListsState(snapshot);
  if (state === "absent") return { error: "Die Firmware dieser Hälfte sendet keine Combos, Tastenpaare und Makros: Hälfte flashen." };
  if (state !== "complete") return { error: "Combos, Tastenpaare oder Makros kamen unvollständig oder ungültig an." };
  if (!snapshot.info) return { error: "Die Geräte-Informationen (DEVICE_INFO) fehlen." };
  const tapOf = code => findDefinitionByCode(code).tap;
  const layers = Array.from({ length: NUM_LAYERS }, () => transparentLayer());
  for (let l = 0; l < NUM_LAYERS; l++) {
    for (const field of ["tap", "hold", "dtap", "ttap", "term", "flavor", "qtap"]) {
      if ((field === "ttap" || field === "term" || field === "flavor" || field === "qtap") && !snapshot[field][l]) continue;
      applyMatrixData(layers, field, { l, k: snapshot[field][l] });
    }
  }
  const stepNames = Object.fromEntries(Object.entries(MACRO_STEP_TYPES).map(([name, id]) => [id, name]));
  const layer0 = layers[0];
  const cellLabel = (r, c) => (layer0[r] && layer0[r][c] && layer0[r][c].label) || `R${r}C${c}`;
  const cfg = {
    layers,
    layerNames: snapshot.names.slice(0, NUM_LAYERS),
    combos: snapshot.combos.map((t, i) => {
      const action = tapOf(t[5]);
      const actionLabel = findDefinitionByCode(t[5]).label;
      const combo = {
        id: `combo-${i + 1}`,
        name: `${cellLabel(t[0], t[1])} + ${cellLabel(t[2], t[3])} -> ${actionLabel}`,
        key1: { r: t[0], c: t[1], label: cellLabel(t[0], t[1]) },
        key2: { r: t[2], c: t[3], label: cellLabel(t[2], t[3]) },
        behavior: COMBO_BEHAVIORS[t[4]],
        action,
        actionLabel
      };
      if (t[6] !== COMBO_ALL_LAYERS) combo.layerMask = t[6];
      if (t.length === 12) {
        // Hälften-Combo: die Flags nennen die Hälfte je Taste; Namen und Beschriftung der anderen Hälfte kennt das Gerät nicht
        const sideOf = v => Dactyl.SIDE_IDS.find(id => comboSideFlag(id) === v);
        combo.side1 = sideOf(t[10]);
        combo.side2 = sideOf(t[11]);
      }
      return combo;
    }),
    keyPairs: snapshot.pairs.map(t => ({ first: tapOf(t[0]), second: tapOf(t[1]) })),
    // Ohne OVERRIDE_COUNT (linke Hälfte oder Master vor Stand 7) kennt das Gerät keine Überschreibungen: die lokalen bleiben
    keyOverrides: snapshot.counts.overrides === null
      ? JSON.parse(JSON.stringify((baseCfg && baseCfg.keyOverrides) || []))
      : snapshot.overrides.map(t => ({
          mods: Object.keys(KEY_OVERRIDE_MODS).filter(m => t[0] & KEY_OVERRIDE_MODS[m]), key: tapOf(t[1]), replacement: tapOf(t[2]),
          ...(t[3] !== COMBO_ALL_LAYERS ? { layerMask: t[3] } : {}),
          ...(t[0] & KEY_OVERRIDE_STRICT_BIT ? { strict: true } : {})
        })),
    // Ohne LEADER_COUNT (Firmware vor Stand 26) bleiben die lokalen Sequenzen
    leaderSequences: snapshot.counts.leader === null
      ? JSON.parse(JSON.stringify((baseCfg && baseCfg.leaderSequences) || []))
      : snapshot.leader.map(t => ({ keys: t.slice(1).filter(n => n > 0).map(tapOf), action: tapOf(t[0]) })),
    // Ohne ALTREP_COUNT (Firmware vor Stand 34) bleiben die lokalen Paare
    altRepeats: snapshot.counts.altrep === null
      ? JSON.parse(JSON.stringify((baseCfg && baseCfg.altRepeats) || []))
      : snapshot.altrep.map(t => ({ key: tapOf(t[0]), alt: tapOf(t[1]) })),
    macros: Array.from({ length: snapshot.counts.macros }, (_, i) => ({
      name: `Makro ${i}`,
      ...(snapshot.macroRep[i] === true ? { repeat: true } : {}),
      steps: snapshot.macros[i].map(st => st[0] === MACRO_STEP_TYPES.pause
        ? { type: "pause", ms: st[2] }
        : st[0] === MACRO_STEP_TYPES.repeat
          ? { type: "repeat", count: st[2], stepsBack: st[1] }
          : { type: stepNames[st[0]], code: tapOf(macroTupleActionNumber(st)) })
    })),
    settings: settingsFromDeviceInfo(snapshot.info, baseCfg && baseCfg.settings)
  };
  // Ohne CHORDAL_EX (Firmware vor Stand 53) bleiben die lokalen Ausnahmen
  if (snapshot.chordalEx) cfg.settings.chordalHoldExclusions = snapshot.chordalEx;
  // Das Gerät speichert keine Combo-Namen: ein lokaler Combo mit gleichem Index und gleichen Werten behält Id und Namen
  const localCombos = baseCfg ? orderedCombos(baseCfg) : [];
  const localTuples = baseCfg ? localComboTuples(baseCfg) : [];
  cfg.combos.forEach((cb, i) => {
    const local = localCombos[i];
    if (local && JSON.stringify(localTuples[i]) === JSON.stringify(snapshot.combos[i])) {
      cb.id = local.id; cb.name = local.name; cb.key1 = { ...cb.key1, label: local.key1.label }; cb.key2 = { ...cb.key2, label: local.key2.label };
      if (local.actionLabel) cb.actionLabel = local.actionLabel;
    }
  });
  // Das Gerät speichert keine Makro-Namen: der lokale Name bleibt, wenn das lokale Makro mit gleichem Index dieselben Schritte hat
  const localMacros = (baseCfg && Array.isArray(baseCfg.macros)) ? baseCfg.macros : [];
  cfg.macros.forEach((m, i) => {
    const local = localMacros[i];
    if (local && isValidMacro(local) && JSON.stringify(local.steps.map(normalizeMacroStep)) === JSON.stringify(m.steps)) {
      m.name = local.name;
    }
  });
  try {
    validateConfigShape(cfg, profile);
    return { config: normalizeConfig(cfg, profile) };
  } catch (e) {
    return { error: `Die Gerätedaten sind ungültig: ${e.message}` };
  }
}

// Kurztext einer Tastenbelegung, z. B. "A · Halten: LEFT_CTRL · 2×: B"
export function describeKeyActions(actions) {
  if (!actions.tapCode) return "—";
  let text = findDefinitionByCode(actions.tapCode).label;
  if (actions.holdCode) text += ` · Halten: ${findDefinitionByCode(actions.holdCode).label}`;
  if (actions.dtapCode) text += ` · 2×: ${findDefinitionByCode(actions.dtapCode).label}`;
  if (actions.ttapCode) text += ` · 3×: ${findDefinitionByCode(actions.ttapCode).label}`;
  if (actions.tapTerm) text += ` · Term: ${actions.tapTerm} ms`;
  if (actions.quickTap) text += ` · Quick-Tap: ${actions.quickTap === QUICK_TAP_KEY_OFF ? "aus" : actions.quickTap + " ms"}`;
  if (actions.holdFlavor) text += ` · Variante: ${HOLD_FLAVOR_LABELS[actions.holdFlavor]}`;
  return text;
}
