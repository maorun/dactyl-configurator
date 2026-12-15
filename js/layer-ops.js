// @ts-check
// Ebenen-Operationen (ohne DOM): Ebene löschen, tauschen, verschieben und auf die andere Hälfte spiegeln.

import { actionIsMasterOnly } from "./actions.js";
import { actionCodeToNumeric, DEFAULT_LAYER_NAMES, findDefinitionByCode, isValidIndex, macroIndexFromCode, pairIndexFromCode } from "./keycodes.js";
import { NUM_COLS, NUM_LAYERS, NUM_ROWS } from "./side-profiles.js";
import { isValidComboLayerMask } from "./combo-model.js";
import { isPhysicalKey } from "./config-limits.js";
import { normalizeKeyCell } from "./key-model.js";

// Ebenen-Werkzeuge: Kopieren, Tauschen und Leeren ganzer Ebenen (liefert neue Ebenen-Liste, ändert nichts in-place)
export function transparentLayer() {
  return Array.from({ length: NUM_ROWS }, () =>
    Array.from({ length: NUM_COLS }, () => ({ label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" })));
}

export function applyLayerOperation(layers, op, source, target) {
  if (!Array.isArray(layers) || !isValidIndex(source, NUM_LAYERS)) return null;
  const next = JSON.parse(JSON.stringify(layers));
  while (next.length < NUM_LAYERS) next.push(transparentLayer());
  if (op === "clear") {
    next[source] = transparentLayer();
    return next;
  }
  if (!isValidIndex(target, NUM_LAYERS) || target === source) return null;
  if (op === "copy") {
    next[target] = JSON.parse(JSON.stringify(next[source]));
  } else if (op === "swap") {
    [next[source], next[target]] = [next[target], next[source]];
  } else {
    return null;
  }
  return next;
}

// Tauscht Bit a und Bit b einer Ebenenmaske
function swapMaskBits(mask, a, b) {
  if (!Number.isInteger(mask) || ((mask >> a) & 1) === ((mask >> b) & 1)) return mask;
  return mask ^ ((1 << a) | (1 << b));
}

// Tauscht zwei Ebenen samt aller Verweise: Tasten (tap, hold, dtap: MO_n, TG_n, OSL_n, auch mit Präfix ACT_),
// Combo-Aktionen und -Masken, Masken der Überschreibungen, triLayers, bootLayer, numWordLayer und layerNames.
// Tri-Layer-Regeln, die auf Ebene 0 fielen, entfallen. Gibt eine neue Konfiguration zurück; null bei ungültigen Ebenen. Die Eingabe bleibt unverändert.
export function swapLayersWithRefs(config, layerA, layerB) {
  if (!config || typeof config !== "object" || !isValidIndex(layerA, NUM_LAYERS) ||
      !isValidIndex(layerB, NUM_LAYERS) || layerA === layerB) return null;
  const layers = applyLayerOperation(config.layers, "swap", layerA, layerB);
  if (!layers) return null;
  const mapLayer = n => (n === layerA ? layerB : n === layerB ? layerA : n);
  const mapAction = code => {
    if (typeof code !== "string") return code;
    const m = /^(ACT_)?(MO|TG|OSL|TT)_([0-7])$/.exec(code);
    return m ? `${m[1] || ""}${m[2]}_${mapLayer(Number(m[3]))}` : code;
  };
  const out = JSON.parse(JSON.stringify(config));
  out.layers = layers.map(layer => (Array.isArray(layer) ? layer.map(row => (Array.isArray(row) ? row.map(cell => {
    if (typeof cell === "string") return mapAction(cell);
    if (!cell || typeof cell !== "object") return cell;
    const next = { ...cell };
    for (const f of ["tap", "hold", "dtap", "ttap"]) if (f in next) next[f] = mapAction(next[f]);
    return next;
  }) : row)) : layer));
  if (Array.isArray(config.layerNames)) {
    const names = Array.from({ length: NUM_LAYERS }, (_, i) => (typeof config.layerNames[i] === "string" ? config.layerNames[i] : DEFAULT_LAYER_NAMES[i]));
    [names[layerA], names[layerB]] = [names[layerB], names[layerA]];
    out.layerNames = names;
  }
  if (Array.isArray(out.combos)) {
    out.combos = out.combos.map(cb => {
      if (!cb || typeof cb !== "object") return cb;
      const next = { ...cb, action: mapAction(cb.action) };
      if (isValidComboLayerMask(cb.layerMask)) next.layerMask = swapMaskBits(cb.layerMask, layerA, layerB);
      return next;
    });
  }
  if (Array.isArray(out.keyOverrides)) {
    out.keyOverrides = out.keyOverrides.map(o => (o && isValidComboLayerMask(o.layerMask)
      ? { ...o, layerMask: swapMaskBits(o.layerMask, layerA, layerB) } : o));
  }
  if (out.settings && typeof out.settings === "object") {
    const st = out.settings;
    for (const f of ["bootLayer", "numWordLayer"]) if (Number.isInteger(st[f])) st[f] = mapLayer(st[f]);
    // Auto-Mouse-Ebene: 255 (aus) und 0 (ohne Wirkung) bleiben; nur die Ebenen 1..7 wandern mit
    if (Number.isInteger(st.autoMouseLayer) && st.autoMouseLayer >= 1 && st.autoMouseLayer <= 7) st.autoMouseLayer = mapLayer(st.autoMouseLayer);
    if (Array.isArray(st.triLayers)) {
      // Eine Regel, die durch den Tausch auf Ebene 0 fiele, ist ungültig (Ebenen 1..7) und entfällt
      st.triLayers = st.triLayers.map(r => (r && typeof r === "object"
        ? { ...r, a: mapLayer(r.a), b: mapLayer(r.b), target: mapLayer(r.target) } : r))
        .filter(r => !r || typeof r !== "object" || [r.a, r.b, r.target].every(n => !Number.isInteger(n) || n >= 1));
    }
  }
  return out;
}

// Tauscht zwei Zellen einer Ebene (Ziehen einer Taste auf eine andere). Gibt eine neue Ebene zurück;
// null bei ungültigen Koordinaten oder gleicher Zelle. Die Eingabe bleibt unverändert.
export function swapLayerKeys(layer, r1, c1, r2, c2) {
  if (!Array.isArray(layer)) return null;
  if (!isValidIndex(r1, NUM_ROWS) || !isValidIndex(r2, NUM_ROWS)) return null;
  if (!isValidIndex(c1, NUM_COLS) || !isValidIndex(c2, NUM_COLS)) return null;
  if (r1 === r2 && c1 === c2) return null;
  const next = JSON.parse(JSON.stringify(layer));
  while (next.length < NUM_ROWS) next.push([]);
  for (const r of [r1, r2]) {
    while (next[r].length < NUM_COLS) next[r].push({ label: "---", tap: "NONE", hold: "NONE", dtap: "NONE" });
  }
  [next[r1][c1], next[r2][c2]] = [next[r2][c2], next[r1][c1]];
  return next;
}

// Nutzlast eines Tasten-Ziehens ("<Hälfte>:<Zeile>:<Spalte>"); null bei jedem anderen Text
export function parseKeyDragPayload(text) {
  const m = /^([A-Za-z]+):(\d+):(\d+)$/.exec(String(text || ""));
  return m ? { side: m[1], r: Number(m[2]), c: Number(m[3]) } : null;
}

// Neue Position einer Auswahl, nachdem zwei Zellen getauscht wurden: nur die beiden Zellen wandern
export function swappedSelectionPosition(pos, r1, c1, r2, c2) {
  if (!pos) return pos;
  if (pos.r === r1 && pos.c === c1) return { ...pos, r: r2, c: c2 };
  if (pos.r === r2 && pos.c === c2) return { ...pos, r: r1, c: c1 };
  return pos;
}

// Links/rechts-Paare, die beim Spiegeln einer Ebene die Seite wechseln
const MIRROR_CODE_PAIRS = [
  ["KEY_LEFT_CTRL", "KEY_RIGHT_CTRL"], ["KEY_LEFT_SHIFT", "KEY_RIGHT_SHIFT"],
  ["KEY_LEFT_ALT", "KEY_RIGHT_ALT"], ["KEY_LEFT_GUI", "KEY_RIGHT_GUI"],
  ["KEY_LEFT_ARROW", "KEY_RIGHT_ARROW"], ["KEY_LEFT_BRACKET", "KEY_RIGHT_BRACKET"],
  ["OSM_LCTRL", "OSM_RCTRL"], ["OSM_LSHIFT", "OSM_RSHIFT"], ["OSM_LALT", "OSM_RALT"], ["OSM_LGUI", "OSM_RGUI"],
  ["MOUSE_LEFT_MOVE", "MOUSE_RIGHT_MOVE"], ["MOUSE_WHEEL_LEFT", "MOUSE_WHEEL_RIGHT"]
];

const MIRROR_CODE_MAP = (() => {
  const map = {};
  for (const [a, b] of MIRROR_CODE_PAIRS) { map[a] = b; map[b] = a; }
  return map;
})();

function mirrorActionCode(code) {
  return typeof code === "string" && Object.prototype.hasOwnProperty.call(MIRROR_CODE_MAP, code) ? MIRROR_CODE_MAP[code] : code;
}

// Gespiegelte Position einer Taste: Finger-Spalte c -> 5 - c, Daumentasten nach Raster (thumbDefs, Spalte g -> 4 - g)
function mirrorKeyPosition(r, c, srcProfile, dstProfile) {
  if (r < 5) return c < 6 ? { r, c: 5 - c } : null;
  const src = srcProfile.thumbDefs.find(t => t.r === r && t.c === c);
  if (!src) return null;
  const dst = dstProfile.thumbDefs.find(t => t.row === src.row && Number(t.col) === 4 - Number(src.col));
  return dst ? { r: dst.r, c: dst.c } : null;
}

// Spiegelt eine Ebene der Hälfte srcProfile auf die andere Hälfte dstProfile. Gibt eine neue Ebene zurück
// (nicht belegte Zielpositionen transparent); fehlende Tasten beider Hälften werden übersprungen. PAIR_n und MACRO_n
// entfallen (Listen je Hälfte), ebenso Master-Aktionen (HOST_n, DM_REC, DM_PLAY, DM_SAVE) auf einer Zielhälfte ohne Master.
export function mirrorLayerAcrossSides(layer, srcProfile, dstProfile) {
  if (!Array.isArray(layer) || !srcProfile || !dstProfile || srcProfile === dstProfile) return null;
  const next = transparentLayer();
  for (let r = 0; r < NUM_ROWS; r++) {
    for (let c = 0; c < NUM_COLS; c++) {
      if (!isPhysicalKey(r, c, srcProfile)) continue;
      const pos = mirrorKeyPosition(r, c, srcProfile, dstProfile);
      if (!pos || !isPhysicalKey(pos.r, pos.c, dstProfile)) continue;
      const cell = layer[r] && layer[r][c];
      if (!cell || typeof cell !== "object") continue;
      const out = JSON.parse(JSON.stringify(normalizeKeyCell(cell)));
      const originalTap = out.tap;
      for (const field of ["tap", "hold", "dtap", "ttap"]) {
        if (!(field in out)) continue;
        out[field] = mirrorActionCode(out[field]);
        // Tastenpaare und Makros sind Listen je Hälfte: der Index würde auf der Zielhälfte etwas anderes meinen
        if (pairIndexFromCode(out[field]) >= 0 || macroIndexFromCode(out[field]) >= 0) out[field] = "NONE";
        // Host-Slots und dynamische Makros hat nur der Master; die andere Hälfte lehnt sie ab
        if (!dstProfile.master && actionIsMasterOnly(out[field])) out[field] = "NONE";
      }
      if (out.tap !== originalTap) {
        const def = findDefinitionByCode(actionCodeToNumeric(out.tap));
        out.label = (def && def.tap !== "NONE" ? def.label : out.tap.replace("KEY_", "")).slice(0, 16);
      }
      next[pos.r][pos.c] = out;
    }
  }
  return next;
}

// Ein Snapshot (Preset, Import, Ebenen-Werkzeug) ersetzt ganze Bereiche: ältere Änderungen davor und der
// Snapshot selbst (falls nicht der jüngste) dürfen nicht einzeln rückgängig gemacht werden.
export function isUndoBlocked(changes, idx) {
  if (!Array.isArray(changes) || !isValidIndex(idx, changes.length)) return true;
  return changes.slice(idx + 1).some(c => c && c.snapshot) || (!!changes[idx].snapshot && idx !== changes.length - 1);
}
