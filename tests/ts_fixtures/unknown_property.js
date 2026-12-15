// @ts-check
// Absichtlich falsch: scripts/typecheck.sh erwartet, dass tsc diese Datei ablehnt (tests/ts_fixtures/tsconfig.json).
import { normalizeConfig } from "../../js/config-model.js";

const cfg = normalizeConfig({}, { deviceName: "x", master: true });
export const wrong = cfg.settings.tapTerm;
