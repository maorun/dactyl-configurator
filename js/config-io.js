// Config-Datei und Diagnosebericht (ohne DOM): Bündel beider Hälften, Import und Support-Bericht.

import { normalizeConfig, validateConfigShape } from "./config-model.js";

// Beide Hälften in einer Datei: { bundleVersion: 1, sides: { R: ..., L: ... } }. configs: Config je Hälfte;
// jede Hälfte der Profile muss vorhanden sein, sonst ein Fehler (kein halbes Bündel).
const DUAL_BUNDLE_VERSION = 1;

export function buildDualSideBundle(configs, profiles) {
  const sides = {};
  for (const side of Object.keys(profiles || {})) {
    if (!configs || !configs[side]) throw new Error(`Konfiguration der Hälfte ${side} fehlt.`);
    sides[side] = JSON.parse(JSON.stringify(configs[side]));
  }
  if (Object.keys(sides).length === 0) throw new Error("Keine Hälfte zum Exportieren.");
  return { bundleVersion: DUAL_BUNDLE_VERSION, sides };
}

// Liest eine importierte Datei (bereits geparstes JSON): Einzel-Config (für activeSide) oder Bündel beider Hälften.
// Prüft und normalisiert ALLE Hälften, bevor es etwas zurückgibt; ein Fehler in einer Hälfte wirft für den ganzen
// Import. Die Eingabe bleibt unverändert. Ergebnis: { kind: "single"|"bundle", configs: { <Hälfte>: normalisiert } }.
export function parseConfigImport(raw, profiles, activeSide) {
  if (!raw || typeof raw !== "object" || Array.isArray(raw)) throw new Error("Konfiguration muss ein Objekt sein.");
  const clone = () => JSON.parse(JSON.stringify(raw));
  const check = (cfg, side) => {
    const profile = profiles && profiles[side];
    if (!profile) throw new Error(`Unbekannte Hälfte: ${side}`);
    try {
      validateConfigShape(cfg, profile);
      return normalizeConfig(cfg, profile);
    } catch (e) {
      throw new Error(`Hälfte ${side}: ${e.message}`);
    }
  };
  if (raw.bundleVersion === undefined && raw.sides === undefined) {
    if (!profiles || !profiles[activeSide]) throw new Error(`Unbekannte Hälfte: ${activeSide}`);
    return { kind: "single", configs: { [activeSide]: check(clone(), activeSide) } };
  }
  if (raw.bundleVersion !== DUAL_BUNDLE_VERSION) throw new Error(`Unbekannte Bündel-Version: ${raw.bundleVersion}`);
  const sides = clone().sides;
  if (!sides || typeof sides !== "object" || Array.isArray(sides)) throw new Error("'sides' muss ein Objekt sein.");
  const expected = Object.keys(profiles || {});
  const extra = Object.keys(sides).filter(side => !expected.includes(side));
  if (extra.length) throw new Error(`Unbekannte Hälfte: ${extra[0]}`);
  const configs = {};
  for (const side of expected) {
    if (!sides[side]) throw new Error(`Hälfte ${side} fehlt im Bündel.`);
    configs[side] = check(sides[side], side);
  }
  return { kind: "bundle", configs };
}

// Diagnosebericht (Button "Diagnosebericht speichern"). Nur eine feste Liste von Feldern gelangt in den Bericht
// (Whitelist, kein Kopieren von DEVICE_INFO): kein Keymap, kein Makro, kein Key Pair, keine Combo- oder
// Leader-Folge und keine Tastendaten. Neue DEVICE_INFO-Felder bleiben draußen, bis sie hier stehen.
const APP_VERSION = "1.0.0"; // gleich package.json (Test)

const SUPPORT_REPORT_VERSION = 1;

const SUPPORT_INFO_NUMBERS = ["fw", "standby_timeout", "sleep_timeout", "debounce_ms", "combo_timeout_ms", "tapping_term_ms",
  "hold_tap_mode", "quick_tap_ms", "qt", "pi", "chordal_hold", "rt", "nwl", "bl", "as", "at", "ld", "ot", "lt"];

const SUPPORT_LINK_NUMBERS = ["up", "ms", "ever", "losses", "rx_dropped", "key_dropped", "rssi", "rssi_min"];

const SUPPORT_DIAG_NUMBERS = ["uptimeS", "heapFree", "heapMin", "loopMaxUs", "sqMax", "sqDrop", "txFail", "txRetry", "txOk"];

// devices: { <Hälfte>: { info, infoAt, diag, diagAt } } (DEVICE_INFO, bereinigtes GET_DIAG, Empfangszeit in ms); fehlende Angaben werden null
export function buildSupportReport({ appVersion = APP_VERSION, now = Date.now(), devices = {} } = {}) {
  const num = v => (typeof v === "number" && Number.isFinite(v) ? v : null);
  const pick = (src, keys) => {
    const out = {};
    for (const k of keys) out[k] = src && typeof src === "object" ? num(src[k]) : null;
    return out;
  };
  const halves = {};
  for (const side of Object.keys(devices)) {
    const { info, diag, infoAt, diagAt, githash } = devices[side] || {};
    const iso = ms => (Number.isFinite(ms) ? new Date(ms).toISOString() : null);
    const hasInfo = !!info && typeof info === "object";
    halves[side] = {
      side: hasInfo && (info.side === "R" || info.side === "L") ? info.side : null,
      device_info: { ...pick(info, SUPPORT_INFO_NUMBERS), config_mode: hasInfo && typeof info.config_mode === "boolean" ? info.config_mode : null },
      githash: typeof githash === "string" && /^([0-9a-f]{7,12}(-dirty)?|unknown)$/.test(githash) ? githash : null,
      device_info_at: iso(infoAt),
      diag_at: iso(diagAt),
      left_fw: hasInfo ? num(info.left_fw) : null,
      left_link: hasInfo && info.left_link && typeof info.left_link === "object" ? pick(info.left_link, SUPPORT_LINK_NUMBERS) : null,
      diag: diag && typeof diag === "object"
        ? { reset: typeof diag.reset === "string" && /^[a-z_]{1,24}$/.test(diag.reset) ? diag.reset : null, ...pick(diag, SUPPORT_DIAG_NUMBERS) }
        : null
    };
  }
  return { reportVersion: SUPPORT_REPORT_VERSION, appVersion: String(appVersion).slice(0, 32), createdAt: new Date(now).toISOString(), halves };
}
