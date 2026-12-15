// Typen der Config (nur für `npm run typecheck`; kein Laufzeitcode, kein Build-Schritt).
// Ein Feld, das hier fehlt, meldet tsc in jedem Modul mit `// @ts-check` als unbekannte Eigenschaft.

export interface KeyCell {
  label: string;
  tap: string;
  hold: string;
  dtap: string;
  ttap?: string;
  tapTerm?: number;
  holdFlavor?: number;
  quickTap?: number;
}

export interface Settings {
  deviceName: string;
  debounceMs: number;
  debounceMode: number;
  comboTimeoutMs: number;
  tappingTermMs: number;
  holdTapMode: number;
  quickTapMs: number;
  leaderTimeoutMs: number;
  oneShotTimeoutMs: number;
  layerTimeoutMs: number;
  layerLockTimeoutMinutes: number;
  autoMouseLayer: number;
  mouseTimeoutMs: number;
  mouseMaxStep: number;
  mouseAccelMs: number;
  requirePriorIdleMs: number;
  chordalHold: number;
  chordalHoldExclusions: string;
  retroTap: number;
  numWordLayer: number;
  bootLayer: number;
  autoShift: number;
  autoShiftMs: number;
  triLayers: { a: number; b: number; target: number }[];
  capsLed: number;
  standbyTimeoutMinutes: number;
  sleepTimeoutMinutes: number;
}

export interface Config {
  schemaVersion: number;
  layers: KeyCell[][][];
  combos: any[];
  keyPairs: { first: string; second: string }[];
  keyOverrides: any[];
  leaderSequences: any[];
  altRepeats: any[];
  macros: any[];
  layerNames: string[];
  settings: Settings;
}
