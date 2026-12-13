// Layout-Prüfung (ohne DOM): Belegungen ohne Wirkung, Ebenen ohne Weg hinein oder hinaus.

import { actionCodeToNumeric, actionMinFw, actionNeedsFlash, charPairIndexFromCode, DE_MAC_CHARS, isValidIndex, macroIndexFromCode, normalizeHoldCode, pairIndexFromCode } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { comboAppliesOnLayer, comboIsBilateral, comboKeys, comboKeySide, comboKeysOnSide, comboLayerMask } from "./combo-model.js";
import { isWiredSwitch, SIDE_PROFILES } from "./config-limits.js";
import { isKeyPairUsed, isLeaderActionUsed, keyOverrideLabel, keyOverrideLayerMask, keyPairLabel, normalizeTriLayers } from "./key-model.js";
import { isMacroUsed } from "./macro-model.js";

// Tap, Halten und Doppel-Tipp einer Zelle; "NONE" steht für keine Aktion (auch "", "0" und fehlende Werte)
function lintCellActions(cell) {
  const norm = v => (typeof v === "string" && v !== "" && v !== "0") ? v : "NONE";
  if (typeof cell === "string") return { tap: norm(cell), hold: "NONE", dtap: "NONE", ttap: "NONE" };
  const c = cell && typeof cell === "object" ? cell : {};
  return { tap: norm(c.tap), hold: norm(c.hold), dtap: norm(c.dtap), ttap: norm(c.ttap) };
}

export function lintHasAction(a) {
  return a.tap !== "NONE" || a.hold !== "NONE" || a.dtap !== "NONE" || a.ttap !== "NONE";
}

export function lintCellAt(cfg, layer, r, c) {
  const row = cfg.layers && cfg.layers[layer] && cfg.layers[layer][r];
  return lintCellActions(row && row[c]);
}

// Tap, Halten und Doppel-Tipp einer Taste auf der aktiven Ebene. Wie resolveKeyActions in der Firmware:
// eine Taste ohne jede Aktion fällt auf Ebene 0 zurück, eine Halte-Aktion ohne Tap wirkt wie ein Tap,
// ein Doppel-Tipp ohne Tap bleibt ohne Wirkung.
function lintResolvedCell(cfg, layer, r, c) {
  let a = lintCellAt(cfg, layer, r, c);
  if (layer > 0 && !lintHasAction(a)) a = lintCellAt(cfg, 0, r, c);
  if (a.tap === "NONE") return { tap: a.hold, hold: "NONE", dtap: "NONE", ttap: "NONE" };
  // Wie die Firmware: ohne Doppel-Tipp-Aktion bleibt eine Dreifach-Tipp-Aktion ohne Wirkung
  if (a.dtap === "NONE" && a.ttap !== "NONE") return { ...a, ttap: "NONE" };
  return a;
}

// Sendet die Aktion den Tastencode key? Direkt, über ein Tastenpaar PAIR_n oder über einen Makro-Schritt
// Umlaut-Aktionen senden die tote Taste Alt + u (ß: Alt + s) und danach den Vokal
const LINT_UMLAUT_KEYS = {
  UMLAUT_AE: ["KEY_U", "KEY_A"], UMLAUT_OE: ["KEY_U", "KEY_O"], UMLAUT_UE: ["KEY_U", "KEY_U"],
  UMLAUT_AE_UPPER: ["KEY_U", "KEY_A"], UMLAUT_OE_UPPER: ["KEY_U", "KEY_O"], UMLAUT_UE_UPPER: ["KEY_U", "KEY_U"],
  UMLAUT_SZ: ["KEY_S"]
};

// Zwei Schreibweisen derselben Taste ("a" und KEY_A) gelten als gleich
function lintSameKey(a, b) {
  return typeof a === "string" && typeof b === "string" && (a === b || (actionCodeToNumeric(a) !== 0 && actionCodeToNumeric(a) === actionCodeToNumeric(b)));
}

function lintActionSends(cfg, action, key) {
  if (lintSameKey(action, key)) return true;
  if (LINT_UMLAUT_KEYS[action]) return LINT_UMLAUT_KEYS[action].some(k => lintSameKey(k, key));
  const pairIdx = pairIndexFromCode(action);
  if (pairIdx >= 0) {
    const pair = Array.isArray(cfg.keyPairs) ? cfg.keyPairs[pairIdx] : null;
    return !!pair && (lintSameKey(pair.first, key) || lintSameKey(pair.second, key));
  }
  const macroIdx = macroIndexFromCode(action);
  if (macroIdx >= 0) {
    const macro = Array.isArray(cfg.macros) ? cfg.macros[macroIdx] : null;
    return !!macro && Array.isArray(macro.steps) && macro.steps.some(st => st && st.type !== "pause" && st.type !== "repeat" && lintSameKey(st.code, key));
  }
  return false;
}

// Eine Überschreibung (Liste des Masters, gilt für beide Hälften) kann nur auslösen, wenn auf einer Ebene ihrer
// Maske eine Taste einer Hälfte oder eine Combo den Code sendet: als Tap, Halten, Doppel-Tipp, Tastenpaar oder Makro
function lintOverrideKeyMapped(configs, sides, profiles, o) {
  const mask = keyOverrideLayerMask(o);
  for (const side of sides) {
    const cfg = configs[side];
    for (let l = 0; l < NUM_LAYERS; l++) {
      if (!((mask >> l) & 1)) continue;
      for (let r = 0; r < NUM_ROWS; r++) {
        for (let c = 0; c < NUM_COLS; c++) {
          if (isWiredSwitch(r, c, profiles[side]) && lintEffectiveActions(cfg, l, r, c).some(a => lintActionSends(cfg, a, o.key))) return true;
        }
      }
    }
    const combos = Array.isArray(cfg.combos) ? cfg.combos : [];
    if (combos.some(cb => lintComboCanFire(cb, profiles[side]) && (comboLayerMask(cb) & mask) !== 0 &&
      typeof cb.action === "string" && lintActionSends(cfg, cb.action, o.key))) return true;
    const seqs = Array.isArray(cfg.leaderSequences) ? cfg.leaderSequences : [];
    if (seqs.some(q => q && typeof q.action === "string" && lintActionSends(cfg, q.action, o.key))) return true;
  }
  return false;
}

// Alle Aktionen, die diese aufgelöste Taste auslösen kann
function lintEffectiveActions(cfg, layer, r, c) {
  const a = lintResolvedCell(cfg, layer, r, c);
  return [a.tap, a.hold, a.dtap, a.ttap].filter(x => x !== "NONE");
}

// MO_n / TG_n / OSL_n / TT_n / LAYER_UP / LAYER_DOWN / LAYER_LOCK (auch als Firmware-Name ACT_...); sonst null
export function lintLayerAction(code) {
  const name = String(code || "").replace(/^ACT_/, "");
  const m = /^(MO|TG|OSL|TT)_([0-7])$/.exec(name);
  if (m) return { kind: m[1], layer: Number(m[2]) };
  if (name === "LAYER_UP" || name === "LAYER_DOWN" || name === "LAYER_LOCK") return { kind: name };
  return null;
}

// Eine Combo kann nur auslösen, wenn beide Tasten an der Hälfte existieren
function lintComboCanFire(cb, profile) {
  // Hälften-Combo: jede Taste muss an ihrer eigenen Hälfte verlötet sein, nicht an der Hälfte der Config
  return !!cb && typeof cb === "object" && !!cb.key1 && !!cb.key2 &&
    comboKeys(cb).every((k, i) => {
      const keySide = comboKeySide(cb, i, null);
      return isWiredSwitch(k.r, k.c, keySide && SIDE_PROFILES[keySide] ? SIDE_PROFILES[keySide] : profile);
    });
}

function lintLayerName(layers) {
  return (layers.length === 1 ? "Ebene " : "Ebenen ") + layers.join(", ");
}

function lintOnLayers(layers) {
  return layers.length === NUM_LAYERS ? "auf allen Ebenen" : "auf " + lintLayerName(layers);
}

// Eine Ebene hat eigene Belegung, wenn eine vorhandene Taste dort etwas anderes tut als auf Ebene 0
function lintLayerHasOwnContent(cfg, profile, layer) {
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      if (!isWiredSwitch(r, c, profile)) continue;
      const own = lintCellAt(cfg, layer, r, c);
      if (!lintHasAction(own)) continue;
      const base = lintCellAt(cfg, 0, r, c);
      if (own.tap !== base.tap || own.hold !== base.hold || own.dtap !== base.dtap || own.ttap !== base.ttap) return true;
    }
  }
  return false;
}

// Entfernt die Aktionen einer Taste, die es an der Hälfte nicht gibt, auf den genannten Ebenen (Knopf "Entfernen"
// in der Layout-Prüfung). Ändert cfg nicht. Rückgabe { layers: neue Ebenen, old: [{ l, cell }] mit den alten Zellen
// für das Rückgängig } oder null, wenn die Position doch existiert oder ungültig ist (kein Löschen einer echten Taste).
export function clearAbsentKeyActions(cfg, profile, r, c, layerList) {
  if (!cfg || !Array.isArray(cfg.layers) || !isValidIndex(r, NUM_ROWS) || !isValidIndex(c, NUM_COLS)) return null;
  if (isWiredSwitch(r, c, profile) || !Array.isArray(layerList)) return null;
  const layers = JSON.parse(JSON.stringify(cfg.layers));
  const old = [];
  for (const l of layerList) {
    if (!isValidIndex(l, layers.length) || !Array.isArray(layers[l]) || !Array.isArray(layers[l][r])) continue;
    const cell = layers[l][r][c];
    if (!lintHasAction(lintCellActions(cell))) continue;
    old.push({ l, cell: JSON.parse(JSON.stringify(cell)) });
    layers[l][r][c] = { label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" };
  }
  return old.length ? { layers, old } : null;
}

// Fundstellen einer Aktion in der Config einer Hälfte (reine Funktion, ohne DOM). Ein Treffer ist eine Taste
// (layer, r, c, slot tap/hold/dtap), eine Combo, ein Tastenpaar (member first/second), eine Überschreibung
// (role key/replacement) oder ein Makro-Schritt. Transparente Tasten ("NONE", "", "0") zählen nie.
// side wird unverändert in jeden Treffer übernommen (null = unbekannt).
function findActionUsages(config, code, side = null) {
  const hits = [];
  if (!config || typeof config !== "object" || typeof code !== "string" || code === "" || code === "0" || code === "NONE") return hits;
  const layers = Array.isArray(config.layers) ? config.layers : [];
  layers.forEach((layer, l) => (Array.isArray(layer) ? layer : []).forEach((row, r) => (Array.isArray(row) ? row : []).forEach((_, c) => {
    const a = lintCellActions(row[c]);
    for (const slot of ["tap", "hold", "dtap", "ttap"]) {
      // Alte Configs speichern Modifier-Aktionen für Halten und Doppel-Tipp als MOD_*; sie zählen wie die KEY_*-Modifier
      const value = slot !== "tap" ? normalizeHoldCode(a[slot]) : a[slot];
      if (value === code) hits.push({ kind: "key", side, layer: l, r, c, slot });
    }
  })));
  (Array.isArray(config.combos) ? config.combos : []).forEach((cb, index) => {
    if (cb && cb.action === code) hits.push({ kind: "combo", side, index, id: cb.id, name: cb.name || "" });
  });
  (Array.isArray(config.keyPairs) ? config.keyPairs : []).forEach((p, index) => {
    if (!p) return;
    for (const member of ["first", "second"]) {
      if (p[member] === code) hits.push({ kind: "pair", side, index, member });
    }
  });
  (Array.isArray(config.keyOverrides) ? config.keyOverrides : []).forEach((o, index) => {
    if (!o) return;
    for (const role of ["key", "replacement"]) {
      if (o[role] === code) hits.push({ kind: "override", side, index, role });
    }
  });
  (Array.isArray(config.leaderSequences) ? config.leaderSequences : []).forEach((q, index) => {
    if (!q) return;
    if (Array.isArray(q.keys) && q.keys.includes(code)) hits.push({ kind: "leader", side, index, role: "key" });
    if (q.action === code) hits.push({ kind: "leader", side, index, role: "action" });
  });
  (Array.isArray(config.macros) ? config.macros : []).forEach((m, macro) => {
    (m && Array.isArray(m.steps) ? m.steps : []).forEach((st, step) => {
      if (st && st.type !== "pause" && st.type !== "repeat" && st.code === code) hits.push({ kind: "macro", side, macro, step, type: st.type });
    });
  });
  return hits;
}

// Wie findActionUsages für mehrere Hälften: configs = { [side]: config }; Treffer in der Reihenfolge von sides
// CHAR_PAIR_<i> (Zeichen mit Tastenpaar) steht in keiner Config: es wird je Hälfte zum gleichen gespeicherten
// Paar PAIR_<n> aufgelöst. Ohne gespeichertes Paar gibt es keinen Treffer.
export function findActionUsagesForSides(configs, code, sides = Object.keys(configs || {})) {
  const charIdx = charPairIndexFromCode(code);
  return sides.flatMap(side => {
    const config = configs && configs[side];
    if (charIdx < 0) return findActionUsages(config, code, side);
    // Dasselbe Paar kann mehrfach gespeichert sein: jeder Index zählt
    const target = actionCodeToNumeric(DE_MAC_CHARS[charIdx].pair.first) + "," + actionCodeToNumeric(DE_MAC_CHARS[charIdx].pair.second);
    return ((config && config.keyPairs) || []).flatMap((p, n) => (p && actionCodeToNumeric(p.first) + "," + actionCodeToNumeric(p.second) === target
      ? findActionUsages(config, `PAIR_${n}`, side) : []));
  });
}

// Prüft die Konfigurationen beider Hälften gemeinsam, weil sie die aktive Ebene teilen (Layer-Abgleich).
// configs: { [side]: config }, profiles: SIDE_PROFILES, labelFor: Anzeigename eines Tastencodes (für Tastenpaare),
// fwVersions: { [side]: Firmware-Version der Hälfte } (fehlt oder null = unbekannt: keine Prüfung auf neue Aktionen).
// Rückgabe: Liste { level: "warn" | "info", side: Hälfte oder null (beide), code, message }, Warnungen zuerst.
// Die Prüfung ändert nichts und blockiert nichts.
export function lintLayouts(configs, profiles, labelFor = code => code, fwVersions = {}) {
  const out = [];
  // extra: Zusatzfelder des Befunds (z. B. Position und Ebenen für den Knopf "Entfernen")
  const add = (level, side, code, message, extra) => out.push({ level, side, code, message, ...extra });
  const sides = Object.keys(configs || {}).filter(s => configs[s] && profiles && profiles[s]);

  // 1. Aktion auf einer Taste, die es an der Hälfte nicht gibt (auch außerhalb der Matrix, z. B. R2C6)
  for (const side of sides) {
    const found = new Map();
    for (let l = 0; l < NUM_LAYERS; l++) {
      for (let r = 0; r < NUM_ROWS; r++) {
        for (let c = 0; c < NUM_COLS; c++) {
          if (isWiredSwitch(r, c, profiles[side]) || !lintHasAction(lintCellAt(configs[side], l, r, c))) continue;
          const id = `R${r}C${c}`;
          if (!found.has(id)) found.set(id, { r, c, layers: [] });
          found.get(id).layers.push(l);
        }
      }
    }
    for (const [id, { r, c, layers }] of found) {
      // r, c und layers gehören zum Knopf "Entfernen" (clearAbsentKeyActions)
      add("warn", side, "absent-key-action",
        `Taste ${id} hat ${lintOnLayers(layers)} eine Aktion, aber diese Taste gibt es nicht. Die Aktion hat keine Wirkung.`,
        { r, c, layers });
    }
  }

  // 2. Ebenen-Graph: Ebenen-Aktionen je Ebene (beide Hälften), Einrast-Combos (Verhalten "Layer umschalten")
  const onLayer = Array.from({ length: NUM_LAYERS }, () => []);
  for (const side of sides) {
    for (let l = 0; l < NUM_LAYERS; l++) {
      for (let r = 0; r < NUM_ROWS; r++) {
        for (let c = 0; c < NUM_COLS; c++) {
          if (!isWiredSwitch(r, c, profiles[side])) continue;
          for (const code of lintEffectiveActions(configs[side], l, r, c)) {
            const a = lintLayerAction(code);
            if (a) onLayer[l].push(a);
          }
        }
      }
    }
  }
  // Wie die Firmware: Ebene = Aktionscode & 7 (0 löscht alle eingerasteten Ebenen). Eine Combo gilt nur auf den Ebenen
  // ihrer Maske (Standard: alle).
  const comboToggles = [];   // { target, mask }
  for (const side of sides) {
    for (const cb of Array.isArray(configs[side].combos) ? configs[side].combos : []) {
      // Eine Combo auf einer fehlenden Taste löst nie aus und ist kein Weg; ein Nicht-String als Aktion (Import) auch nicht
      if (cb && cb.behavior === "LAYER_TOGGLE" && typeof cb.action === "string" && lintComboCanFire(cb, profiles[side])) {
        // Auch die Firmware-Schreibweise ACT_TG_n (wie bei den Tasten); actionCodeToNumeric kennt sie nicht
        const toggle = lintLayerAction(cb.action);
        comboToggles.push({
          target: toggle && toggle.layer !== undefined ? toggle.layer : actionCodeToNumeric(cb.action) & 7,
          mask: comboLayerMask(cb)
        });
      }
    }
  }
  // Erreichbare Ebenen mit den Tri-Layer-Regeln aus triRules (jede Regel gilt nur auf der Hälfte, die sie hält)
  const computeReach = triRules => {
    const reach = new Set([0]);
    const lock = new Set();   // Ebenen, die sich einrasten lassen (TG, LAYER_UP/DOWN, Combo)
    for (let grew = true; grew;) {
      grew = false;
      for (const l of [...reach]) {
        // Einrast-Combos, die auf Ebene l gelten
        for (const { target, mask } of comboToggles) {
          if (target > 0 && ((mask >> l) & 1)) {
            lock.add(target);
            if (!reach.has(target)) { reach.add(target); grew = true; }
          }
        }
        for (const a of onLayer[l]) {
          let target = -1;
          let locks = false;
          // OSL wirkt wie MO_n, nur für den nächsten Tastendruck: die Ebene ist erreichbar, rastet aber nicht ein
          if (a.kind === "MO" || a.kind === "OSL") target = a.layer;
          else if (a.kind === "TG" || a.kind === "TT") { target = a.layer; locks = true; }
          else if (a.kind === "LAYER_UP") { target = (l + 1) % NUM_LAYERS; locks = true; }
          else if (a.kind === "LAYER_DOWN") { target = (l + NUM_LAYERS - 1) % NUM_LAYERS; locks = true; }
          // LAYER_LOCK auf Ebene l rastet die gehaltene MO-Ebene ein (Ebene l, wenn sie per MO aktiv ist)
          else if (a.kind === "LAYER_LOCK" && l > 0) { target = l; locks = true; }
          if (target < 0) continue;
          if (locks && target > 0) lock.add(target);
          if (!reach.has(target)) { reach.add(target); grew = true; }
        }
      }
      // Tri-Layer: das Ziel ist erreichbar, sobald a und b erreichbar sind (a und b dürfen auf verschiedenen Hälften liegen)
      for (const { a, b, target } of triRules) {
        if (reach.has(a) && reach.has(b) && !reach.has(target)) { reach.add(target); grew = true; }
      }
    }
    return { reach, lock };
  };
  const triOf = side => normalizeTriLayers(configs[side].settings && configs[side].settings.triLayers);
  const { reach: reachable, lock: lockable } = computeReach(sides.flatMap(triOf));
  // Die Firmware wertet nur die Regeln der eigenen Hälfte aus: eine Ebene mit Belegung auf einer Hälfte
  // braucht dort einen Weg hinein
  const reachableOn = new Map(sides.map(side => [side, computeReach(triOf(side)).reach]));

  const unreachable = [];
  for (let n = 1; n < NUM_LAYERS; n++) {
    if (!reachable.has(n) && sides.some(s => lintLayerHasOwnContent(configs[s], profiles[s], n))) unreachable.push(n);
  }
  // Tri-Layer-Ziel mit Belegung auf einer Hälfte, die die Regel nicht hält: dort wird das Ziel nie aktiv
  for (const side of sides) {
    const missing = [...new Set(sides.flatMap(triOf).map(r => r.target))]
      .filter(n => reachable.has(n) && !reachableOn.get(side).has(n) && lintLayerHasOwnContent(configs[side], profiles[side], n))
      .sort((a, b) => a - b);
    if (missing.length) {
      add("warn", side, "tri-layer-other-half",
        `${lintLayerName(missing)} wird nur durch eine Tri-Layer-Regel der anderen Hälfte erreicht. Setze dieselbe Regel auch an dieser Hälfte.`);
    }
  }
  if (unreachable.length) {
    add("warn", null, "layer-unreachable",
      `${lintLayerName(unreachable)} ${unreachable.length === 1 ? "hat" : "haben"} eigene Belegung, aber keine Taste und keine Combo führt dorthin.`);
  }

  // Einrastbare Ebene ohne Rückweg: TG der Ebene oder TG_0, LAYER_UP/DOWN auf der Ebene oder eine Einrast-Combo
  const trapped = [...lockable].sort((a, b) => a - b).filter(n =>
    // Rückweg per Combo: eine Combo auf Ebene n, die n oder alle Ebenen (0) umschaltet
    !comboToggles.some(t => (t.target === n || t.target === 0) && ((t.mask >> n) & 1)) &&
    !onLayer[n].some(a => ((a.kind === "TG" || a.kind === "TT") && (a.layer === n || a.layer === 0)) || a.kind === "LAYER_UP" || a.kind === "LAYER_DOWN" || a.kind === "LAYER_LOCK"));
  if (trapped.length) {
    add("warn", null, "layer-trap",
      `${lintLayerName(trapped)} ${trapped.length === 1 ? "lässt" : "lassen"} sich einrasten, aber dort gibt es keine Taste zurück ` +
      "(TG der Ebene, TG_0, LAYER_UP, LAYER_DOWN, LAYER_LOCK oder eine Combo \"Layer umschalten\").");
  }

  // 3. Je Hälfte: ungenutzte Tastenpaare und Makros, doppelte Combos, Combo-Tasten mit Halte- oder Doppel-Tipp-Aktion
  for (const side of sides) {
    const cfg = configs[side];
    const combos = Array.isArray(cfg.combos) ? cfg.combos : [];
    (Array.isArray(cfg.keyPairs) ? cfg.keyPairs : []).forEach((pair, i) => {
      if (isKeyPairUsed(cfg.layers, i) || combos.some(cb => cb && cb.action === `PAIR_${i}`) || isLeaderActionUsed(cfg.leaderSequences, `PAIR_${i}`)) return;
      add("info", side, "pair-unused", `Tastenpaar ${i} (${keyPairLabel(pair, labelFor)}) wird nirgends verwendet.`);
    });
    (Array.isArray(cfg.macros) ? cfg.macros : []).forEach((macro, i) => {
      if (isMacroUsed(cfg.layers, i, cfg.leaderSequences)) return;
      const name = macro && typeof macro.name === "string" && macro.name ? macro.name : "ohne Name";
      add("info", side, "macro-unused", `Makro ${i} (${name}) wird nirgends verwendet.`);
    });
    // Eine Leader-Sequenz mit einem nicht definierten Paar oder Makro sendet nichts
    (Array.isArray(cfg.leaderSequences) ? cfg.leaderSequences : []).forEach((q, i) => {
      if (!q || typeof q.action !== "string") return;
      const pairIdx = pairIndexFromCode(q.action);
      const macroIdx = macroIndexFromCode(q.action);
      const missing = pairIdx >= 0 ? pairIdx >= (cfg.keyPairs || []).length : macroIdx >= 0 && macroIdx >= (cfg.macros || []).length;
      if (missing) add("warn", side, "leader-undefined-target", `Leader-Sequenz ${i} führt ${q.action} aus, aber dieses ${pairIdx >= 0 ? "Tastenpaar" : "Makro"} gibt es nicht. Die Sequenz sendet nichts.`);
    });
    // Zwei Combos über dieselben Tasten sind nur ein Fehler, wenn ihre Ebenenmasken sich überlappen
    const seen = new Map();
    combos.forEach((cb, i) => {
      // Nur Combos, die auslösen können: Koordinaten als Text ("2") oder fehlende Tasten sind keine Dopplung
      if (!lintComboCanFire(cb, profiles[side])) return;
      const ids = comboKeys(cb).map((k, ki) => `${comboKeySide(cb, ki, side)}${k.r}_${k.c}`).sort().join("|");
      const earlier = (seen.get(ids) || []).find(e => (e.mask & comboLayerMask(cb)) !== 0);
      if (earlier) {
        add("warn", side, "combo-duplicate", `Combo ${earlier.index + 1} und Combo ${i + 1} nutzen dieselben ${comboKeys(cb).length === 3 ? "drei" : "zwei"} Tasten. Beide lösen gleichzeitig aus.`,
          { combo: i });
      } else {
        if (!seen.has(ids)) seen.set(ids, []);
        seen.get(ids).push({ index: i, mask: comboLayerMask(cb) });
      }
    });
    // Hälften-Combo ohne Gegenstück in der Config der anderen Hälfte: nur der Master löst sie aus, die andere Hälfte kennt ihre Taste
    // nicht und sendet sie allein (Profil, Import oder Backup nur einer Hälfte)
    combos.forEach((cb, i) => {
      if (!comboIsBilateral(cb) || !lintComboCanFire(cb, profiles[side])) return;
      const other = cb.side1 === side ? cb.side2 : cb.side1;
      const otherCombos = configs[other] && Array.isArray(configs[other].combos) ? configs[other].combos : null;
      if (!otherCombos || !profiles[other]) return;
      const mirrored = otherCombos.some(o => comboIsBilateral(o) && o.side1 === cb.side1 && o.side2 === cb.side2 &&
        o.key1.r === cb.key1.r && o.key1.c === cb.key1.c && o.key2.r === cb.key2.r && o.key2.c === cb.key2.c &&
        comboLayerMask(o) === comboLayerMask(cb));
      if (!mirrored) {
        add("warn", side, "combo-bilateral-unmirrored",
          `Combo ${i + 1} ist eine Hälften-Combo, steht aber nicht in der Config der anderen Hälfte. Die andere Taste wird allein gesendet.`,
          { combo: i });
      }
    });
    // Eine Combo mit zwei Tasten, die in einer Combo mit drei Tasten enthalten ist, löst vorab aus: beide Combos feuern
    combos.forEach((three, j) => {
      if (!lintComboCanFire(three, profiles[side]) || comboKeys(three).length !== 3) return;
      const ids3 = comboKeys(three).map(k => `${k.r}_${k.c}`);
      combos.forEach((two, i) => {
        if (i === j || comboIsBilateral(two) || !lintComboCanFire(two, profiles[side]) || comboKeys(two).length !== 2) return;
        if ((comboLayerMask(two) & comboLayerMask(three)) === 0) return;
        if (!comboKeys(two).every(k => ids3.includes(`${k.r}_${k.c}`))) return;
        add("warn", side, "combo-subset",
          `Combo ${i + 1} nutzt zwei Tasten von Combo ${j + 1}. Beide lösen aus, wenn alle drei Tasten im Fenster gedrückt werden.`,
          { combo: i });
      });
    });
    combos.forEach((cb, i) => {
      // Eine Taste, die es an der Hälfte nicht gibt, meldet schon "absent-key-action"; die Combo löst nie aus
      if (!lintComboCanFire(cb, profiles[side])) return;
      // Eine Taste der anderen Hälfte prüft die Config dieser Hälfte nicht (Hälften-Combo)
      for (const key of comboKeysOnSide(cb, side)) {
        const layers = [];
        const holdLayers = [];
        for (let l = 0; l < NUM_LAYERS; l++) {
          // Nur auf Ebenen der Maske hält die Combo die Taste zurück
          if (!comboAppliesOnLayer(cb, l)) continue;
          // Mit dem Rückfall auf Ebene 0 wie die Firmware: eine transparente Taste erbt dort Halten und Doppel-Tipp
          const a = lintResolvedCell(cfg, l, key.r, key.c);
          if (a.tap !== "NONE" && (a.hold !== "NONE" || a.dtap !== "NONE")) layers.push(l);
          if (a.tap !== "NONE" && a.hold !== "NONE") holdLayers.push(l);
        }
        if (layers.length) {
          // Eine Halte-Aktion (Mod-Tap) in einer Combo ist ein Fehler im Layout; nur ein Doppel-Tipp bleibt ein Hinweis
          add(holdLayers.length ? "warn" : "info", side, "combo-hold-cancelled",
            `Taste R${key.r}C${key.c} ist Teil von Combo ${i + 1} und hat ${lintOnLayers(layers)} eine Halte- oder Doppel-Tipp-Aktion. ` +
            "Löst die Combo aus, bricht sie diese Aktion ab.", { combo: i });
        }
      }
    });
    // Eine Überschreibung, deren Taste auf keiner Ebene der Maske von einer Hälfte gesendet wird, löst nie aus
    (Array.isArray(cfg.keyOverrides) ? cfg.keyOverrides : []).forEach((o, i) => {
      if (!o || typeof o.key !== "string" || lintOverrideKeyMapped(configs, sides, profiles, o)) return;
      add("warn", side, "override-key-unmapped",
        `Überschreibung ${i} (${keyOverrideLabel(o, labelFor)}): Keine Taste, kein Tastenpaar und kein Makro sendet ${labelFor(o.key)}${keyOverrideLayerSuffix(keyOverrideLayerMask(o)) || " auf einer Ebene"}. Die Überschreibung löst nie aus.`,
        { override: i });
    });
  }

  // Aktion, die die Firmware der Hälfte noch nicht kennt: sie ignoriert den Code, die Taste tut nichts.
  // Ohne bekannte Version (fwVersions[side] null, 0 oder fehlend) gibt es keinen Befund.
  for (const side of sides) {
    const fw = fwVersions && fwVersions[side];
    if (!Number.isInteger(fw) || fw <= 0) continue;
    const keys = new Map();   // "R<r>C<c>" -> { codes: Set, need: höchste Mindest-Version }
    for (let l = 0; l < NUM_LAYERS; l++) {
      for (let r = 0; r < NUM_ROWS; r++) {
        for (let c = 0; c < NUM_COLS; c++) {
          const cell = lintCellAt(configs[side], l, r, c);
          for (const code of [cell.tap, cell.hold, cell.dtap, cell.ttap]) {
            if (!actionNeedsFlash(code, fw)) continue;
            const id = `R${r}C${c}`;
            if (!keys.has(id)) keys.set(id, { codes: new Set(), need: 0 });
            const entry = keys.get(id);
            entry.codes.add(code);
            entry.need = Math.max(entry.need, actionMinFw(code));
          }
        }
      }
    }
    // Combo-Aktionen: die Firmware ignoriert auch eine unbekannte Combo-Aktion
    const comboIdx = [];
    (Array.isArray(configs[side].combos) ? configs[side].combos : []).forEach((cb, i) => {
      if (!cb || typeof cb.action !== "string" || !actionNeedsFlash(cb.action, fw)) return;
      comboIdx.push(i);
      keys.set(`Combo ${i + 1}`, { codes: new Set([cb.action]), need: actionMinFw(cb.action) });
    });
    if (!keys.size) continue;
    const need = Math.max(...[...keys.values()].map(k => k.need));
    const list = [...keys].map(([id, k]) => `${id} (${[...k.codes].map(code => labelFor(code)).join(", ")})`).join(", ");
    add("warn", side, "action-needs-flash",
      `${keys.size === 1 ? "Ein Eintrag nutzt" : `${keys.size} Einträge nutzen`} eine Aktion, die die Firmware (Version ${fw}) nicht kennt: ${list}. ` +
      `Die Aktion braucht Version ${need}. Hälfte flashen.`,
      // combo (Index der ersten Combo) gehört zum Knopf "Zum Eintrag"; nur gesetzt, wenn keine Taste betroffen ist
      { keys: [...keys.keys()], fw, needFw: need, combos: comboIdx,
        ...(comboIdx.length && comboIdx.length === keys.size ? { combo: comboIdx[0] } : {}) });
  }

  return [...out.filter(f => f.level === "warn"), ...out.filter(f => f.level !== "warn")];
}
