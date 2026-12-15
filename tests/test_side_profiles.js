// Unit-Tests für js/side-profiles.js, js/side-right.js, js/side-left.js und js/side-state.js:
// Profile gegen die Firmware-Quellen prüfen.
// Ausführen: node tests/test_side_profiles.js
const assert = require("assert");
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const root = path.join(__dirname, "..");
const { readModule, installSetters, reachableModules } = require("./module_loader");
const readRaw = rel => fs.readFileSync(path.join(root, rel), "utf8");
// js/*.js ist ES-Modul; readModule macht daraus vm-Skripte (tests/module_loader.js)
const read = rel => readModule(rel, readRaw);
// server.py und seine Domänenmodule server_*.py (die Logik liegt in den Modulen)
const readServerSources = () => fs.readdirSync(path.join(__dirname, "..")).filter(n => /^server(_[a-z0-9_]+)?\.py$/.test(n)).sort().map(n => fs.readFileSync(path.join(__dirname, "..", n), "utf8")).join("\n");
installSetters(vm, readRaw);

// Die Logik liegt in DactylLogic.h; der Befehlsparser (Tabelle und Handler) in DactylConfigCommands.h
// Die aus DactylLogic.h herausgelösten Funktionsgruppen zählen zur Logik (siehe FEATURES.md, "Split of DactylLogic.h")
const LOGIC_PARTS = ["DactylLogic", "DactylComboCheck", "DactylConfigNotify", "DactylDispatch", "DactylMacros", "DactylMatrixEvents", "DactylMouse", "DactylNvsLoad", "DactylNvsSettings", "DactylTapHoldLogic", "DactylConfigCommands"];
const readLogicSources = () => LOGIC_PARTS.map(n => read("firmware/dactyl_right/" + n + ".h")).join("\n");

// DactylSplitHid.h ist der Sammel-Include; die Teile liegen in den Split-Headern (siehe FEATURES.md, "Split of DactylSplitHid.h")
const SPLIT_PARTS = ["DactylSplitHid", "DactylSplitOps", "DactylSplitAuth", "DactylSplitLink", "DactylSplitArbiter", "DactylSplitRx"];
const readSplitSources = () => SPLIT_PARTS.map(n => read("firmware/dactyl_right/" + n + ".h")).join("\n");

const ctx = {};
vm.createContext(ctx);
vm.runInContext(read("js/matrix-constants.js"), ctx);
vm.runInContext(read("js/side-profiles.js"), ctx);
vm.runInContext(read("js/side-right.js"), ctx);
vm.runInContext(read("js/side-left.js"), ctx);
vm.runInContext(read("js/side-state.js"), ctx);
vm.runInContext(read("js/side-routing.js"), ctx);
const D = ctx.Dactyl;
const { L, R } = D.SIDE_PROFILES;

const matrixHeader = read("firmware/dactyl_right/DactylMatrixConstants.h");
const leftIno = read("firmware/dactyl_left/dactyl_left.ino");
const leftLogic = read("firmware/dactyl_left/DactylLeftLogic.h");
const rightIno = read("firmware/dactyl_right/dactyl_right.ino");
const logic = readLogicSources();

// Tests laufen nacheinander; async-Tests werden abgewartet, ein Fehler beendet den Lauf mit Exit-Code 1
let passed = 0;
const queue = [];
function test(name, fn) {
  queue.push({ name, fn });
}
test("DactylSplitHid.h ist nur der Sammel-Include; Doku nennt für ein Symbol den Header, der es enthält", () => {
  const umbrella = readRaw("firmware/dactyl_right/DactylSplitHid.h").split("\n")
    .filter(l => l.trim() && !/^\s*(\/\*|\*|\/\/)/.test(l) && !/^\s*\*\//.test(l));
  assert.deepStrictEqual(umbrella.filter(l => !/^#(pragma once|include "DactylSplit\w+\.h")$/.test(l.trim())), [],
    "DactylSplitHid.h enthält Code: lege ihn in den Header seines Themas");
  const parts = {};
  for (const n of SPLIT_PARTS) parts[n + ".h"] = read("firmware/dactyl_right/" + n + ".h");
  // "`DactylSplitXxx.h` (`symbol`" in Doku und Roadmap: das Symbol muss in dieser Datei stehen
  let checked = 0;
  for (const doc of ["FEATURES.md", "ROADMAP.md", "AGENTS.md"]) {
    for (const m of readRaw(doc).split("\n").filter(l => !l.startsWith("#")).join("\n").matchAll(/`(?:firmware\/dactyl_right\/)?(DactylSplit\w+\.h)` \(`(\w+)`/g)) {
      const [, file, sym] = m;
      if (file === "DactylSplitHid.h") assert.fail(doc + ": `" + sym + "` steht nicht in DactylSplitHid.h (Sammel-Include)");
      assert.ok(parts[file], doc + ": unbekannter Header " + file);
      assert.ok(new RegExp("\\b" + sym + "\\b").test(parts[file]), doc + ": `" + sym + "` steht nicht in " + file);
      checked++;
    }
  }
  assert.ok(checked >= 3, "zu wenige Verweise geprüft: " + checked);
});

async function runAll() {
  for (const { name, fn } of queue) {
    await fn();
    passed++;
    console.log(`[       OK ] ${name}`);
  }
  console.log(`\n${passed} Seitenprofil-Tests bestanden.`);
}

const define = (src, name) => {
  const m = src.match(new RegExp(`#define ${name}\\s+(.+)`));
  assert.ok(m, `#define ${name} fehlt`);
  const val = m[1].trim().replace(/^"(.*)"$/, "$1");
  if (/^[A-Za-z_][A-Za-z0-9_]*$/.test(val)) {
    const resolved = matrixHeader.match(new RegExp(`#define ${val}\\s+(.+)`));
    if (resolved) return resolved[1].trim().replace(/^"(.*)"$/, "$1");
  }
  return val;
};
const pins = (src, name) => {
  const m = src.match(new RegExp(name + "\\s*\\[[^\\]]*\\]\\s*=\\s*([A-Za-z0-9_{} ,]+);"))
         || matrixHeader.match(new RegExp(name + "\\s*\\[[^\\]]*\\]\\s*=\\s*([A-Za-z0-9_{} ,]+);"));
  assert.ok(m, `${name} fehlt`);
  const val = m[1].trim();
  const raw = val.startsWith("{") ? val : matrixHeader.match(new RegExp(`#define\\s+${val}\\s*\\{([^}]*)\\}`))[1];
  return raw.replace(/[{}]/g, "").split(",").map(v => Number(v.trim()));
};

test("MODE_STATE: Parser nur für den Master, Anzeige und Firmware nur über USB", () => {
  const D = ctx.Dactyl;
  const plain = v => JSON.parse(JSON.stringify(v));
  const line = '{"cw":1,"nw":0,"sc":1,"sh":0,"ka":0}';
  assert.deepStrictEqual(plain(D.parseModeStateLine("MODE_STATE:" + line, "R")), { cw: true, nw: false, sc: true, sh: false, ka: false, ll: false, lli: 0, ld: 0 });
  assert.deepStrictEqual(plain(D.parseModeStateLine('MODE_STATE:{"cw":0,"nw":0,"sc":0,"sh":0,"ka":0,"ll":1,"lli":3}', "R")), { cw: false, nw: false, sc: false, sh: false, ka: false, ll: true, lli: 3, ld: 0 });
  for (const bad of ['{"cw":0,"nw":0,"sc":0,"sh":0,"ka":0,"ll":1,"lli":8}', '{"cw":0,"nw":0,"sc":0,"sh":0,"ka":0,"ll":2,"lli":0}', '{"cw":0,"nw":0,"sc":0,"sh":0,"ka":0,"ll":1,"lli":0}']) assert.strictEqual(D.parseModeStateLine("MODE_STATE:" + bad, "R"), undefined, bad);
  assert.deepStrictEqual(plain(D.describeModeState({ cw: false, ll: true, lli: 3 })).map(m => m.label), ["Layer Lock (Ebene 3)"]);
  assert.strictEqual(D.parseModeStateLine("MODE_STATE:" + line, "L"), undefined);
  for (const bad of ['{"cw":1}', '{"cw":1,"nw":0,"sc":1,"sh":0,"ka":2}', "kaputt", "null", ""]) assert.strictEqual(D.parseModeStateLine("MODE_STATE:" + bad, "R"), undefined, bad);
  assert.strictEqual(D.parseModeStateLine("HOST_LEDS:" + line, "R"), undefined);
  assert.deepStrictEqual(plain(D.describeModeState({ cw: true, nw: false, sc: false, sh: false, ka: true })).map(m => m.key), ["cw", "ka"]);
  assert.strictEqual(D.parseModeStateLine("MODE_STATE:" + line, "R").ld, 0);   // ohne ld (ältere Firmware): Leader aus
  assert.strictEqual(D.parseModeStateLine('MODE_STATE:{"cw":0,"nw":0,"sc":0,"sh":0,"ka":0,"ll":0,"lli":0,"ld":3}', "R").ld, 3);
  for (const bad of ['"ld":5', '"ld":-1', '"ld":1.5', '"ld":"1"']) assert.strictEqual(D.parseModeStateLine('MODE_STATE:{"cw":0,"nw":0,"sc":0,"sh":0,"ka":0,"ll":0,"lli":0,' + bad + '}', "R"), undefined, bad);
  assert.deepStrictEqual(plain(D.describeModeState({ ld: 2 })), [{ key: "ld", label: "Leader…" }]);
  assert.deepStrictEqual(plain(D.describeModeState({ ld: 0 })), []);
  assert.deepStrictEqual(plain(D.describeModeState(null)), []);
  // Firmware: nur auf dem Master, nur über Serial
  const svc = logic.slice(logic.indexOf("inline void modeStateService"), logic.indexOf("inline void modeStateService") + 200);
  assert.ok(svc.includes("Serial.println(line)") && !svc.includes("sendConfigNotification"));
  assert.ok(rightIno.includes("modeStateService();"));
  assert.ok(logic.includes("if (!fromBle) modeStateReported = -1;"));
  // Nur der Master meldet Modi: die linke Hälfte hat weder den Aufruf noch das Makro
  assert.ok(!leftIno.includes("modeStateService") && !leftIno.includes("DEVICE_INFO_HOST_LEDS_BITS"));
});

test("Links: Config-Combo, BLE-Name, Gerätename und Hälfte entsprechen dactyl_left.ino", () => {
  const combo = [
    { r: Number(define(leftIno, "CONFIG_COMBO_R1")), c: Number(define(leftIno, "CONFIG_COMBO_C1")) },
    { r: Number(define(leftIno, "CONFIG_COMBO_R2")), c: Number(define(leftIno, "CONFIG_COMBO_C2")) }
  ];
  assert.deepStrictEqual(JSON.parse(JSON.stringify(L.configCombo)), combo);
  assert.strictEqual(L.bleName, define(leftIno, "CONFIG_BLE_NAME"));
  assert.strictEqual(L.deviceName, define(leftIno, "DEFAULT_DEVICE_NAME"));
  assert.strictEqual(define(leftIno, "DEVICE_SIDE"), "L");
});

test("Einstellung autoShift: beide Sketche deklarieren sie, DactylLogic.h kennt Befehle und Server rendert sie", () => {
  for (const [name, src] of [["rechts", read("firmware/dactyl_right/dactyl_right.ino")], ["links", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t autoShift = 0;$/m.test(src), `${name}: autoShift fehlt im Sketch`);
    assert.ok(/^uint16_t autoShiftMs = 175;$/m.test(src), `${name}: autoShiftMs fehlt im Sketch`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('{"SET_AUTO_SHIFT ", CFG_MATCH_PREFIX, cfgCmd_SET_AUTO_SHIFT,') && logic.includes('{"SET_AUTO_SHIFT_TERM ", CFG_MATCH_PREFIX, cfgCmd_SET_AUTO_SHIFT_TERM,'), "SET_AUTO_SHIFT fehlt");
  assert.ok(logic.includes('\\"as\\":%u,\\"at\\":%u'), "GET_INFO meldet as/at nicht");
  const server = readServerSources();
  assert.ok(server.includes('uint8_t autoShift = {values["autoShift"]};') && server.includes('uint16_t autoShiftMs = {values["autoShiftMs"]};'), "server.py rendert Auto Shift nicht");
});

test("Einstellung layerLockTimeoutMinutes: beide Sketche deklarieren sie und rufen den Ablauf in loop() auf", () => {
  for (const name of ["firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"]) {
    assert.ok(/^uint8_t layerLockTimeoutMinutes = 0;$/m.test(read(name)), `${name}: layerLockTimeoutMinutes fehlt im Sketch`);
  }
  for (const name of ["firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"]) {
    assert.ok(read(name).includes("layerLockTimeoutExpire(millis());"), `${name}: layerLockTimeoutExpire fehlt in loop()`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('{"SET_LAYER_LOCK_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_LAYER_LOCK_TIMEOUT,') && logic.includes('"ll_to_min"') && logic.includes('\\"llt\\":%u'), "Befehl, NVS-Schlüssel oder llt-Feld fehlt");
});

test("Einstellung layerTimeoutMs: beide Sketche deklarieren sie und rufen den Ablauf in loop() auf", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint16_t layerTimeoutMs = 0;$/m.test(src), `${name}: layerTimeoutMs fehlt im Sketch`);
  }
  // Nur der Master läuft den Ablauf: die Layer-Lock-Ebenen (layerLockedMask) kennt nur er
  assert.ok(read("firmware/dactyl_right/dactyl_right.ino").includes("layerTimeoutExpire(millis());"), "layerTimeoutExpire fehlt in loop()");
  assert.ok(!read("firmware/dactyl_left/dactyl_left.ino").includes("layerTimeoutExpire(millis());"), "die linke Hälfte darf layerTimeoutExpire nicht aufrufen");
  const masterLoop = read("firmware/dactyl_right/dactyl_right.ino").split("void loop() {")[1];
  const firstReturn = masterLoop.indexOf("return;");
  assert.ok(masterLoop.indexOf("layerTimeoutExpire(millis());") < (firstReturn < 0 ? Infinity : firstReturn), "layerTimeoutExpire muss in loop() vor dem ersten return stehen");
  const logic = readLogicSources();
  assert.ok(logic.includes('\\"lt\\":%u') && logic.includes('{"SET_LAYER_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_LAYER_TIMEOUT,') && logic.includes('"layer_to"'), "GET_INFO, Befehl oder NVS-Schlüssel fehlt");
});

test("Einstellung oneShotTimeoutMs: beide Sketche deklarieren sie und rufen den Ablauf in loop() auf", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint16_t oneShotTimeoutMs = 0;$/m.test(src), `${name}: oneShotTimeoutMs fehlt im Sketch`);
    assert.ok(src.includes("oslExpireLocal(millis());"), `${name}: oslExpireLocal fehlt in loop()`);
  }
  assert.ok(read("firmware/dactyl_right/dactyl_right.ino").includes("oneShotExpire(bleKeyboard.oneShot, millis(), oneShotTimeoutMs);"), "oneShotExpire fehlt in loop()");
  const logic = readLogicSources();
  assert.ok(logic.includes('\\"ot\\":%u') && logic.includes('{"SET_ONESHOT_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_ONESHOT_TIMEOUT,') && logic.includes('"osm_to"'), "GET_INFO, Befehl oder NVS-Schlüssel fehlt");
});

test("Einstellung autoMouseLayer/mouseTimeoutMs: beide Sketche deklarieren sie, DactylLogic.h meldet, setzt und speichert sie, loop() läuft den Ablauf", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t autoMouseLayer = 255;$/m.test(src), `${name}: autoMouseLayer fehlt im Sketch`);
    assert.ok(/^uint16_t mouseTimeoutMs = 500;$/m.test(src), `${name}: mouseTimeoutMs fehlt im Sketch`);
    assert.ok(src.includes("autoMouseExpire(millis());"), `${name}: autoMouseExpire fehlt in loop()`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('{"SET_AUTO_MOUSE_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_AUTO_MOUSE_LAYER,') && logic.includes('"am_layer"'), "Befehl oder NVS-Schlüssel am_layer fehlt");
  assert.ok(logic.includes('{"SET_MOUSE_TIMEOUT ", CFG_MATCH_PREFIX, cfgCmd_SET_MOUSE_TIMEOUT,') && logic.includes('"am_to"'), "Befehl oder NVS-Schlüssel am_to fehlt");
  assert.ok(logic.includes('AUTO_MOUSE:{\\"aml\\":%u,\\"amt\\":%u,\\"llt\\":%u,\\"dm\\":%u,\\"mms\\":%u,\\"mac\\":%u}'), "AUTO_MOUSE-Zeile fehlt (DEVICE_INFO hat keine Reserve)");
  assert.ok(readServerSources().includes('uint8_t autoMouseLayer = {values["autoMouseLayer"]};') && readServerSources().includes('uint16_t mouseTimeoutMs = {values["mouseTimeoutMs"]};'), "server.py rendert die Einstellungen nicht");
});

test("Einstellung mouseMaxStep/mouseAccelMs: beide Sketche deklarieren sie, DactylLogic.h setzt und speichert sie, der Server rendert sie", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t mouseMaxStep = 16;$/m.test(src), `${name}: mouseMaxStep fehlt im Sketch`);
    assert.ok(/^uint16_t mouseAccelMs = 80;$/m.test(src), `${name}: mouseAccelMs fehlt im Sketch`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('{"SET_MOUSE_MAX_STEP ", CFG_MATCH_PREFIX, cfgCmd_SET_MOUSE_MAX_STEP,') && logic.includes('"mouse_max"'), "Befehl oder NVS-Schlüssel mouse_max fehlt");
  assert.ok(logic.includes('{"SET_MOUSE_ACCEL ", CFG_MATCH_PREFIX, cfgCmd_SET_MOUSE_ACCEL,') && logic.includes('"mouse_acc"'), "Befehl oder NVS-Schlüssel mouse_acc fehlt");
  assert.ok(readServerSources().includes('uint8_t mouseMaxStep = {values["mouseMaxStep"]};') && readServerSources().includes('uint16_t mouseAccelMs = {values["mouseAccelMs"]};'), "server.py rendert die Einstellungen nicht");
});

test("Einstellung debounceMode: beide Sketche deklarieren sie, DactylLogic.h setzt sie, der Server rendert sie", () => {
  for (const [name, src] of [["rechts", read("firmware/dactyl_right/dactyl_right.ino")], ["links", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t debounceMode = 0;$/m.test(src), `${name}: debounceMode fehlt im Sketch`);
  }
  assert.ok(readLogicSources().includes('{"SET_DEBOUNCE_MODE ", CFG_MATCH_PREFIX, cfgCmd_SET_DEBOUNCE_MODE,'), "SET_DEBOUNCE_MODE fehlt");
  assert.ok(read("firmware/dactyl_left/dactyl_left.ino").includes("updateLeftKey(r, c, raw, now, debounceMs, debounceMode)"), "links reicht debounceMode nicht durch");
  assert.ok(readServerSources().includes('uint8_t debounceMode = {values["debounceMode"]};'), "server.py rendert debounceMode nicht");
});

test("Einstellung retroTap: beide Sketche deklarieren sie, DactylLogic.h meldet und setzt sie, der Server rendert sie", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t retroTap = 0;$/m.test(src), `${name}: retroTap fehlt im Sketch`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('\\"rt\\":%u'), "GET_INFO meldet rt nicht");
  assert.ok(logic.includes('{"SET_RETRO_TAP ", CFG_MATCH_PREFIX, cfgCmd_SET_RETRO_TAP,'), "SET_RETRO_TAP fehlt");
  assert.ok(readServerSources().includes('uint8_t retroTap = {values["retroTap"]};'), "server.py rendert retroTap nicht");
});

test("Keep-awake: nur der Master-Sketch ruft keepAwakeTick auf und beendet den Zustand im Standby", () => {
  const right = read("firmware/dactyl_right/dactyl_right.ino");
  assert.ok(right.includes("keepAwakeTick(millis());"), "keepAwakeTick fehlt in loop()");
  const standby = right.slice(right.indexOf("void enterStandby()"), right.indexOf("void enterDeepSleep()"));
  assert.ok(standby.includes("keepAwakeStop();"), "enterStandby beendet Keep-awake nicht");
  assert.ok(right.includes("void keepAwakeStop();"), "Vorwärtsdeklaration von keepAwakeStop fehlt vor enterStandby");
  assert.ok(!read("firmware/dactyl_left/dactyl_left.ino").includes("keepAwakeTick"), "die linke Hälfte hat keine Maus");
});

test("Deep Sleep: beide Sketche prüfen deepSleepKeyDue in loop() und löschen die Anforderung im Config Mode", () => {
  const right = read("firmware/dactyl_right/dactyl_right.ino");
  const left = read("firmware/dactyl_left/dactyl_left.ino");
  assert.ok(right.includes("deepSleepKeyDue(isConfigMode, anyRightKeyHeld())"), "Master prüft die Deep-sleep-Taste nicht");
  assert.ok(left.includes("deepSleepKeyDue(isConfigMode, keyHeld)"), "linke Hälfte prüft die Deep-sleep-Taste nicht");
  for (const [name, src] of [["rechts", right], ["links", left]]) {
    const start = src.indexOf("void enterConfigMode() {");
    const cfgMode = src.slice(start, start + 700);
    // Der zentrale Pfad oslClearAll() ruft deepSleepClear() (DactylLogic.h); ein eigener Aufruf wäre doppelt
    assert.ok(cfgMode.includes("oslClearAll();"), `${name}: enterConfigMode löscht die Anforderung nicht (oslClearAll)`);
    assert.ok(!cfgMode.includes("deepSleepClear();"), `${name}: enterConfigMode ruft deepSleepClear doppelt zu oslClearAll`);
    const standbyStart = src.indexOf("void enterStandby() {");
    const standby = src.slice(standbyStart, src.indexOf("\n}", standbyStart));
    assert.ok(standby.includes("deepSleepClear();"), `${name}: enterStandby löscht die Deep-sleep-Anforderung nicht`);
    assert.ok(src.includes("void deepSleepClear();"), `${name}: Vorwärtsdeklaration fehlt`);
    assert.ok(standby.includes("comboRemoteClear();"), `${name}: enterStandby löscht die gemeldeten Combo-Tasten nicht`);
    assert.ok(!cfgMode.includes("comboRemoteClear();"), `${name}: enterConfigMode ruft comboRemoteClear doppelt zu oslClearAll`);
    assert.ok(src.includes("void comboRemoteClear();"), `${name}: Vorwärtsdeklaration comboRemoteClear fehlt`);
  }
  // Master: der Aufruf steht im Zweig außerhalb des Config Mode; links gibt der Aufruf isConfigMode selbst weiter
  const call = right.indexOf("deepSleepKeyDue(isConfigMode,");
  const configBranch = right.indexOf("} else {", right.indexOf("exitConfigMode();", right.indexOf("3UL * 60UL * 1000UL")));
  assert.ok(call > configBranch && configBranch > 0, "Master: deepSleepKeyDue steht nicht im Zweig außerhalb des Config Mode");
  assert.ok(left.indexOf("deepSleepKeyDue(isConfigMode, keyHeld)") > left.indexOf("bool keyHeld = anyLeftKeyHeld();"), "links: keyHeld wird vor dem Aufruf gebildet");
  const rightSleep = right.slice(right.indexOf("void enterDeepSleep()"));
  assert.ok(rightSleep.includes("sendSplitSleep();"), "enterDeepSleep sendet SPLIT_OP_SLEEP nicht");
});

test("Clear State: der Master-Sketch und die linke Hälfte führen die Aktion über DactylLogic.h und das Split-Protokoll aus", () => {
  const logic = readLogicSources();
  const split = readSplitSources();
  const leftKbd = read("firmware/dactyl_left/DactylSplitKeyboard.h");
  assert.ok(logic.includes("isClearStateAction(action)") && logic.includes("clearStatePress();"), "dispatchPress ruft clearStatePress nicht");
  assert.ok(/SPLIT_OP_CLEAR_STATE = 32/.test(split), "SPLIT_OP_CLEAR_STATE fehlt im Protokoll");
  assert.ok(split.includes("case SPLIT_OP_CLEAR_STATE:\n      sink.leftClearState();"), "der Master führt CLEAR_STATE nicht aus");
  assert.ok(leftKbd.includes("void clearState() { pushEvent(makeSplitHidEvent(SPLIT_OP_CLEAR_STATE)); }"), "die linke Hälfte sendet CLEAR_STATE nicht");
  assert.ok(!read("firmware/dactyl_left/dactyl_left.ino").includes("ACT_CLEAR_STATE"), "kein Sonderfall im linken Sketch");
  // Der Master räumt bei einem CLEAR_STATE der linken Hälfte auch seinen eigenen Zustand (Makro, Ebenen, Num Word ...)
  const right = read("firmware/dactyl_right/dactyl_right.ino");
  assert.ok(/static void runClearStateOnMaster\(\) \{[\s\S]*?clearStatePress\(\);/.test(right) && right.includes("runClearStateOnMaster();"), "runClearStateOnMaster ruft clearStatePress nicht");
  assert.ok(right.includes("onSplitMouseSpeed, onSplitClearState,\n                                     onSplitMatrixRaw, onSplitComboKey);"), "processSplitEvents übergibt den Haken nicht");
  assert.ok(split.includes("if (onClearState) onClearState(ev);"), "splitProcessRx ruft den Haken nicht");
  assert.ok(right.includes("if (clearStatePending) runClearStateOnMaster();"), "ein belegter Mutex wird nicht wiederholt");
});

test("Einstellung numWordLayer: beide Sketche deklarieren sie, DactylLogic.h meldet und setzt sie, der Server rendert sie", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t numWordLayer = 1;$/m.test(src), `${name}: numWordLayer fehlt im Sketch`);
    assert.ok(src.includes("numWordExpire(millis());"), `${name}: numWordExpire fehlt in loop()`);
    assert.ok(src.includes("ttExpire(millis());"), `${name}: ttExpire fehlt in loop()`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('\\"nwl\\":%u'), "GET_INFO meldet nwl nicht");
  assert.ok(logic.includes('{"SET_NUM_WORD_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_NUM_WORD_LAYER,'), "SET_NUM_WORD_LAYER fehlt");
  assert.ok(logic.includes('"nw_layer"'), "NVS-Schlüssel nw_layer fehlt");
  assert.ok(readServerSources().includes('uint8_t numWordLayer = {values["numWordLayer"]};'), "server.py rendert numWordLayer nicht");
});

test("Einstellung bootLayer: beide Sketche deklarieren sie und rufen applyBootLayer, DactylLogic.h meldet und setzt sie, der Server rendert sie", () => {
  for (const [name, src] of [["dactyl_right.ino", read("firmware/dactyl_right/dactyl_right.ino")], ["dactyl_left.ino", read("firmware/dactyl_left/dactyl_left.ino")]]) {
    assert.ok(/^uint8_t bootLayer = 0;$/m.test(src), `${name}: bootLayer fehlt im Sketch`);
    assert.ok(/loadKeymapFromNVS\(\);\n\s*applyBootLayer\(\);/.test(src), `${name}: applyBootLayer muss auf loadKeymapFromNVS folgen`);
  }
  const logic = readLogicSources();
  assert.ok(logic.includes('\\"bl\\":%u'), "GET_INFO meldet bl nicht");
  assert.ok(logic.includes('{"SET_BOOT_LAYER ", CFG_MATCH_PREFIX, cfgCmd_SET_BOOT_LAYER,'), "SET_BOOT_LAYER fehlt");
  assert.ok(logic.includes('"boot_layer"'), "NVS-Schlüssel boot_layer fehlt");
  assert.ok(readServerSources().includes('uint8_t bootLayer = {values["bootLayer"]};'), "server.py rendert bootLayer nicht");
});

test("Einstellung chordalHold: beide Sketche deklarieren sie, DactylLogic.h meldet sie und der Server rendert sie", () => {
  for (const [name, src] of [["rechts", rightIno], ["links", leftIno]]) {
    assert.ok(/^uint8_t chordalHold = 0;$/m.test(src), `${name}: chordalHold fehlt im Sketch`);
  }
  assert.ok(logic.includes('\\"chordal_hold\\":%u'), "GET_INFO meldet chordal_hold nicht");
  assert.ok(logic.includes('{"SET_CHORDAL_HOLD ", CFG_MATCH_PREFIX, cfgCmd_SET_CHORDAL_HOLD,'), "SET_CHORDAL_HOLD fehlt");
  assert.ok(readServerSources().includes('uint8_t chordalHold = {values["chordalHold"]};'), "server.py rendert chordalHold nicht");
});

test("Rechts: Standard-Makros in DactylLogic.h entsprechen dem Profil", () => {
  const block = logic.slice(logic.indexOf("#ifndef CONFIG_COMBO_R1"), logic.indexOf("#endif", logic.indexOf("#ifndef CONFIG_COMBO_R1")));
  const combo = [
    { r: Number(define(block, "CONFIG_COMBO_R1")), c: Number(define(block, "CONFIG_COMBO_C1")) },
    { r: Number(define(block, "CONFIG_COMBO_R2")), c: Number(define(block, "CONFIG_COMBO_C2")) }
  ];
  assert.deepStrictEqual(JSON.parse(JSON.stringify(R.configCombo)), combo);
  assert.strictEqual(R.bleName, define(logic, "CONFIG_BLE_NAME"));
  assert.strictEqual(R.deviceName, define(logic, "DEFAULT_DEVICE_NAME"));
  assert.strictEqual(define(logic, "DEVICE_SIDE"), "R");
});

test("Leitungen: GPIOs entsprechen den Pin-Tabellen beider Firmwares", () => {
  assert.deepStrictEqual([...L.rowWires.map(w => w.gpio)], pins(leftLogic, "LEFT_ROW_PINS"));
  assert.deepStrictEqual([...L.colWires.map(w => w.gpio)], pins(leftLogic, "LEFT_COL_PINS"));
  assert.deepStrictEqual([...R.rowWires.map(w => w.gpio)], pins(rightIno, "ROW_PINS"));
  assert.deepStrictEqual([...R.colWires.map(w => w.gpio)], pins(rightIno, "COL_PINS"));
});

test("Fehlende Tasten: rechts R4C0/R5C5, links R4C5/R5C0", () => {
  assert.ok(!D.isPhysicalKey(R, 4, 0) && !D.isPhysicalKey(R, 5, 5));
  assert.ok(D.isPhysicalKey(R, 4, 5) && D.isPhysicalKey(R, 5, 0));
  assert.ok(!D.isPhysicalKey(L, 4, 5) && !D.isPhysicalKey(L, 5, 0));
  assert.ok(D.isPhysicalKey(L, 4, 0) && D.isPhysicalKey(L, 5, 5));
  assert.ok(!D.isPhysicalKey(null, 0, 0));
});

test("Verlötete Schalter: Spalte 6 nur im Daumen, ungültige Werte abgelehnt", () => {
  for (const p of [L, R]) {
    assert.ok(!D.isWiredSwitch(p, 0, 6));
    assert.ok(D.isWiredSwitch(p, 5, 6));
    assert.ok(!D.isWiredSwitch(p, 6, 0));
    assert.ok(!D.isWiredSwitch(p, -1, 0));
    assert.ok(!D.isWiredSwitch(p, 0, -1));
    assert.ok(!D.isWiredSwitch(p, "1", 1));
  }
});

test("Fingerzuordnung: sechs Finger-Spalten mit gültigen Fingern, links gespiegelt zu rechts", () => {
  const ids = ["pinky", "ring", "middle", "index"];
  for (const p of [L, R]) {
    assert.strictEqual(p.fingerCols.length, D.NUM_COLS - 1);
    assert.ok(p.fingerCols.every(f => ids.includes(f)), p.id);
  }
  assert.deepStrictEqual([...L.fingerCols], [...R.fingerCols].reverse());
});

test("Daumen-Cluster: 6 Tasten in Zeile 5 ohne fehlende Position, jede einmal", () => {
  for (const p of [L, R]) {
    const ids = p.thumbDefs.map(d => `${d.r}_${d.c}`);
    assert.strictEqual(ids.length, 6);
    assert.strictEqual(new Set(ids).size, 6);
    for (const d of p.thumbDefs) {
      assert.strictEqual(d.r, 5);
      assert.ok(D.isPhysicalKey(p, d.r, d.c), `${p.id} R${d.r}C${d.c}`);
    }
  }
});

test("Config-Combo-Tasten existieren physisch", () => {
  for (const p of [L, R]) {
    for (const k of p.configCombo) {
      assert.ok(D.isPhysicalKey(p, k.r, k.c));
      assert.ok(D.isConfigComboKey(p, k.r, k.c));
    }
  }
  assert.ok(!D.isConfigComboKey(L, 0, 0));
  assert.ok(!D.isConfigComboKey(R, 0, 5));
});

test("Hälfte aus dem BLE-Namen: nur 'Dactyl Config L' ist links", () => {
  assert.strictEqual(D.sideFromBleName("Dactyl Config L"), "L");
  assert.strictEqual(D.sideFromBleName("Dactyl Config"), "R");
  assert.strictEqual(D.sideFromBleName("Dactyl Keyboard"), "R");
  assert.strictEqual(D.sideFromBleName(""), "R");
  assert.strictEqual(D.sideFromBleName("Dactyl Config LX"), "R");
});

test("Hälfte aus DEVICE_INFO: fehlendes Feld ist rechts, Unbekanntes ist null", () => {
  assert.strictEqual(D.sideFromDeviceInfo({ side: "L" }), "L");
  assert.strictEqual(D.sideFromDeviceInfo({ side: "R" }), "R");
  assert.strictEqual(D.sideFromDeviceInfo({ name: "Dactyl Keyboard" }), "R");
  assert.strictEqual(D.sideFromDeviceInfo({ side: "X" }), null);
  assert.strictEqual(D.sideFromDeviceInfo({ side: "__proto__" }), null);
  assert.strictEqual(D.sideFromDeviceInfo(null), null);
  assert.strictEqual(D.sideFromDeviceInfo("L"), null);
});

// Firmware-Codes der linken Standard-Belegung in App-Codes übersetzen
const FW_TO_APP = {
  KEY_ESC: "KEY_ESC", KEY_TAB: "KEY_TAB", KEY_CAPS_LOCK: "KEY_CAPS_LOCK", KEY_LEFT_SHIFT: "KEY_LEFT_SHIFT",
  KEY_LEFT_CTRL: "KEY_LEFT_CTRL", KEY_LEFT_ALT: "KEY_LEFT_ALT", KEY_LEFT_GUI: "KEY_LEFT_GUI",
  KEY_BACKSPACE: "KEY_BACKSPACE", KEY_DELETE: "KEY_DELETE", ACT_MO_1: "MO_1", ACT_TG_0: "TG_0",
  "' '": "KEY_SPACE", "'`'": "KEY_GRAVE", "0": "NONE"
};
const fwToApp = tok => {
  if (FW_TO_APP[tok]) return FW_TO_APP[tok];
  let m = /^'([a-z0-9])'$/.exec(tok);
  if (m) return `KEY_${m[1].toUpperCase()}`;
  m = /^KEY_F(\d+)$/.exec(tok);
  if (m) return tok;
  throw new Error(`Unbekannter Firmware-Code ${tok}`);
};

test("Linke Standard-Belegung entspricht KEYMAP in dactyl_left.ino", () => {
  const block = leftIno.slice(leftIno.indexOf("// [[[START_KEYMAP]]]"), leftIno.indexOf("// [[[END_KEYMAP]]]"));
  const rows = [...block.matchAll(/^\s*\{\s*([^{}]+?)\s*\},?\s*$/gm)].map(m => m[1].split(",").map(t => t.trim()));
  assert.strictEqual(rows.length, 12); // Layer 0 und 1 mit je 6 Zeilen, Layer 2..7 leer
  const layers = L.defaultConfig.layers;
  rows.forEach((row, i) => {
    const l = Math.floor(i / 6), r = i % 6;
    assert.deepStrictEqual([...layers[l][r].map(k => k.tap)], row.map(fwToApp), `Layer ${l} Zeile ${r}`);
  });
  for (let l = 2; l < 8; l++) assert.ok(layers[l].every(row => row.every(k => k.tap === "NONE")));
});

test("Linke Standard-Belegung: fehlende Tasten tragen keine Aktion", () => {
  for (const layer of L.defaultConfig.layers) {
    assert.strictEqual(layer[4][5].tap, "NONE");
    assert.strictEqual(layer[5][0].tap, "NONE");
  }
});

test("default_config_left.json entspricht der linken Standard-Belegung im Profil", () => {
  const file = JSON.parse(read("default_config_left.json"));
  assert.deepStrictEqual(file.layers, JSON.parse(JSON.stringify(L.defaultConfig.layers)));
  assert.strictEqual(file.settings.deviceName, L.deviceName);
});

test("Makros: Repository-Firmware beider Hälften hat leere Makros wie die Default-Configs", () => {
  for (const [ino, json] of [["firmware/dactyl_left/dactyl_left.ino", "default_config_left.json"],
                             ["firmware/dactyl_right/dactyl_right.ino", "default_config.json"]]) {
    const block = /\/\/ \[\[\[START_MACROS\]\]\]([\s\S]*?)\/\/ \[\[\[END_MACROS\]\]\]/.exec(read(ino));
    assert.ok(block, `${ino}: MACROS-Marker fehlen`);
    assert.match(block[1], /uint8_t numMacros = 0;/);
    assert.strictEqual((JSON.parse(read(json)).macros || []).length, 0, json);
  }
  assert.deepStrictEqual(JSON.parse(JSON.stringify(L.defaultConfig.macros)), []);
});

test("Fehlende Tasten: links verboten (wie server.py), rechts nur für Combos", () => {
  const layer = () => Array.from({ length: 6 }, () => Array.from({ length: 7 }, () => ({ tap: "NONE", hold: "NONE", dtap: "NONE" })));
  const l = layer();
  l[5][0] = { tap: "KEY_LEFT_GUI", hold: "NONE", dtap: "NONE" };
  assert.deepStrictEqual([...D.absentKeyViolations(L, { layers: [l] })], ["R5C0 (Ebene 0)"]);
  const h = layer();
  h[4][5] = { tap: "NONE", hold: "MO_1", dtap: "NONE" };
  assert.deepStrictEqual([...D.absentKeyViolations(L, { layers: [layer(), h] })], ["R4C5 (Ebene 1)"]);
  assert.deepStrictEqual([...D.absentKeyViolations(L, { layers: [[[], [], [], [], [], ["KEY_A"]]] })], ["R5C0 (Ebene 0)"]);
  // Rechte Vorlage: Aktion auf R5C5 bleibt erlaubt, wie validate_config für side=R
  const r = layer();
  r[5][5] = { tap: "KEY_BACKSPACE", hold: "NONE", dtap: "NONE" };
  assert.strictEqual(D.absentKeyViolations(R, { layers: [r] }).length, 0);
  const combo = (a, b) => ({ key1: a, key2: b });
  assert.deepStrictEqual([...D.absentKeyViolations(L, { layers: [], combos: [combo({ r: 0, c: 0 }, { r: 4, c: 5 })] })], ["Combo 1 (R4C5)"]);
  assert.deepStrictEqual([...D.absentKeyViolations(R, { layers: [], combos: [combo({ r: 4, c: 0 }, { r: 0, c: 0 })] })], ["Combo 1 (R4C0)"]);
  assert.strictEqual(D.absentKeyViolations(L, { layers: [], combos: [combo({ r: 4, c: 0 }, { r: 0, c: 0 })] }).length, 0);
  assert.strictEqual(D.absentKeyViolations(L, JSON.parse(read("default_config_left.json"))).length, 0);
  assert.strictEqual(D.absentKeyViolations(R, JSON.parse(read("default_config.json"))).length, 0);
  assert.strictEqual(D.absentKeyViolations(null, { layers: [l] }).length, 0);
});

test("Fehlende Tasten: gleiche Zellregeln wie cell_actions in server.py", () => {
  // Doppel-Tipp ohne Tap hat keine Wirkung (server.py: cell_actions gibt dann nur hold weiter)
  const at = cell => { const l = Array.from({ length: 6 }, () => Array(7).fill({ tap: "NONE" })); l[5] = [...l[5]]; l[5][0] = cell; return { layers: [l] }; };
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "NONE", hold: "NONE", dtap: "KEY_A" })).length, 0);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "", dtap: "KEY_A" })).length, 0);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "NONE", hold: "MO_1", dtap: "KEY_A" })).length, 1);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "KEY_A", hold: "NONE", dtap: "NONE" })).length, 1);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "KEY_A", dtap: 5 })).length, 1);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: 7, hold: "NONE" })).length, 0); // kein String = keine Aktion
  assert.strictEqual(D.absentKeyViolations(L, at("0")).length, 0);
  assert.strictEqual(D.absentKeyViolations(L, at("KEY_A")).length, 1);
  assert.strictEqual(D.absentKeyViolations(L, at(null)).length, 0);
  // Tap "0" ist in server.py ein Tap: dann zählen hold und dtap
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "0", dtap: "KEY_A" })).length, 1);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "0", hold: "MO_1" })).length, 1);
  assert.strictEqual(D.absentKeyViolations(L, at({ tap: "0" })).length, 0);
  assert.strictEqual(D.absentKeyViolations(L, at({ hold: "KEY_A" })).length, 1); // fehlender Tap = "NONE"
  // Gegenprobe gegen den Server-Test: dieselben Fälle in tests/test_server.py (test_absent_key_cell_rules_match_app)
  assert.ok(read("tests/test_server.py").includes("test_absent_key_cell_rules_match_app"));
});

test("Layout-Presets in beiden Profilen, Scancode-Tabelle nur rechts", () => {
  assert.deepStrictEqual(Object.keys(R.presets), ["de_qwertz", "us_qwerty"]);
  assert.deepStrictEqual(Object.keys(L.presets), Object.keys(R.presets));
  for (const key of Object.keys(L.presets)) {
    assert.strictEqual(L.presets[key].layers.length, 1, key);
    assert.strictEqual(D.absentKeyViolations(L, { layers: L.presets[key].layers, combos: [] }).length, 0, `links ${key}`);
  }
  assert.deepStrictEqual(L.presets.de_qwertz.layers[0], L.defaultConfig.layers[0]);
  assert.strictEqual(L.presets.de_qwertz.layers[0][3][1].tap, "KEY_Y");
  assert.strictEqual(L.presets.us_qwerty.layers[0][3][1].tap, "KEY_Z");
  assert.strictEqual(R.scancodeMap.KeyJ.r, 2);
  assert.strictEqual(L.scancodeMap, null);
  // Die Preset-Auswahl in index.html bietet genau die Presets des Profils an
  const html = read("index.html");
  const start = html.indexOf('<select id="layoutPresetSelect"');
  assert.ok(start >= 0, "layoutPresetSelect fehlt in index.html");
  const select = html.slice(start, html.indexOf("</select>", start));
  const options = [...select.matchAll(/<option value="([^"]+)">/g)].map(m => m[1]);
  assert.deepStrictEqual(options, Object.keys(R.presets));
  assert.deepStrictEqual(options, Object.keys(L.presets));
});

test("Profile: Registrierung, Master, Ansicht und Export pro Hälfte", () => {
  assert.deepStrictEqual([...D.SIDE_IDS], ["R", "L"]);
  assert.strictEqual(D.getMasterSide(), "R");
  assert.strictEqual(R.master, true);
  assert.ok(!L.master);
  assert.deepStrictEqual([...D.sidesInDisplayOrder()], ["L", "R"]);
  assert.strictEqual(D.sideFromHandView("right"), "R");
  assert.strictEqual(D.sideFromHandView("left"), "L");
  assert.strictEqual(D.sideFromHandView("both"), null);
  // Knöpfe data-hand in index.html passen zu den Profilen
  const views = [...read("index.html").matchAll(/data-hand="([a-z]+)"/g)].map(m => m[1]);
  assert.deepStrictEqual(views.filter(v => v !== "both"), [R.handView, L.handView]);
  assert.deepStrictEqual([R.cssClass, L.cssClass], ["right-half", "left-half"]);
  assert.ok(read("style.css").includes(".right-half") && read("style.css").includes(".left-half"));
  assert.deepStrictEqual([R.exportPrefix, L.exportPrefix], ["", "left_"]);
  // Doppelte Hälfte und zweiter Master werden abgelehnt
  assert.throws(() => D.registerSideProfile({ id: "R" }), /doppeltes/);
  assert.throws(() => D.registerSideProfile({ id: "X", master: true }), /Master/);
  assert.ok(!D.SIDE_IDS.includes("X"));
});

test("Rechte Standard-Config: Preset Deutsch QWERTZ, zwei Combos, Name des Profils", () => {
  // Gleicher Inhalt, aber eigene Objekte: eine Änderung der Standard-Config ändert das Preset nicht
  assert.deepStrictEqual(R.defaultConfig.layers, R.presets.de_qwertz.layers);
  assert.notStrictEqual(R.defaultConfig.layers, R.presets.de_qwertz.layers);
  assert.notStrictEqual(R.defaultConfig.layers[0][0][0], R.presets.de_qwertz.layers[0][0][0]);
  assert.deepStrictEqual([...R.defaultConfig.combos.map(c => c.id)], ["combo-1", "combo-2"]);
  assert.strictEqual(R.defaultConfig.settings.deviceName, R.deviceName);
  assert.strictEqual(L.defaultConfig.settings.deviceName, L.deviceName);
});

test("chordalHoldExclusions: beide Hälften haben den Default und teilen kein Settings-Objekt", () => {
  assert.strictEqual(R.defaultConfig.settings.chordalHoldExclusions, "0000000000000000");
  assert.strictEqual(L.defaultConfig.settings.chordalHoldExclusions, "0000000000000000");
  assert.notStrictEqual(R.defaultConfig.settings, L.defaultConfig.settings);
  const before = L.defaultConfig.settings.chordalHoldExclusions;
  R.defaultConfig.settings.chordalHoldExclusions = "0000000000000006";
  try {
    assert.strictEqual(L.defaultConfig.settings.chordalHoldExclusions, before);
  } finally {
    R.defaultConfig.settings.chordalHoldExclusions = "0000000000000000";
  }
});

test("Zustand pro Hälfte: getrennte Configs und Änderungen, nur bekannte Felder", () => {
  const store = D.createSideStore(["R", "L"], side => ({ config: { side } }));
  assert.strictEqual(store.get("L").config.side, "L");
  store.get("L").pendingChanges.push({ id: "a" });
  assert.strictEqual(store.get("R").pendingChanges.length, 0);
  assert.notStrictEqual(store.get("R").pendingChanges, store.get("L").pendingChanges);
  store.save("R", { config: { v: 2 }, unknown: 1, side: "L" });
  assert.strictEqual(store.get("R").config.v, 2);
  assert.strictEqual(store.get("R").side, "R");
  assert.ok(!("unknown" in store.get("R")));
  assert.ok(store.has("L") && !store.has("X") && !store.has("__proto__"));
  assert.throws(() => store.get("X"), /Unbekannte Tastaturhälfte/);
});

// -----------------------------------------------------------------------------
// js/side-routing.js: Befehle und Bestätigungen gehören zu einer Hälfte
// -----------------------------------------------------------------------------
const conn = (o) => Object.assign({ bleUp: false, bleSide: null, serialUp: false, serialSide: null }, o);

test("Routing: Befehle gehen nur an eine Verbindung der passenden Hälfte, BLE zuerst", () => {
  assert.strictEqual(D.routeCommand("L", conn({ bleUp: true, bleSide: "L" })), "ble");
  assert.strictEqual(D.routeCommand("R", conn({ bleUp: true, bleSide: "L" })), null);
  assert.strictEqual(D.routeCommand("L", conn({ serialUp: true, serialSide: "L" })), "usb");
  assert.strictEqual(D.routeCommand("L", conn({ serialUp: true, serialSide: null })), null); // Hälfte unbekannt
  assert.strictEqual(D.routeCommand("R", conn({ bleUp: true, bleSide: "L", serialUp: true, serialSide: "R" })), "usb");
  assert.strictEqual(D.routeCommand("L", conn({ bleUp: true, bleSide: "L", serialUp: true, serialSide: "L" })), "ble");
  assert.strictEqual(D.routeCommand(null, conn({ bleUp: true, bleSide: "L" })), null);
  assert.strictEqual(D.routeCommand("L", conn({ serialUp: false, serialSide: "L" })), null);
});

test("Routing: verbundene Hälfte bevorzugt BLE", () => {
  assert.strictEqual(D.connectedSide(conn({})), null);
  assert.strictEqual(D.connectedSide(conn({ bleUp: true, bleSide: "L", serialUp: true, serialSide: "R" })), "L");
  assert.strictEqual(D.connectedSide(conn({ serialUp: true, serialSide: "R" })), "R");
  assert.strictEqual(D.connectedSide(conn({ serialUp: true })), null);
});

test("USB trennen: ein laufender BLE-Sync derselben Hälfte bleibt bestehen", () => {
  assert.deepStrictEqual({ ...D.usbDisconnectAckScope(conn({ serialSide: "L" })) }, { reject: true, side: "L" });
  assert.deepStrictEqual({ ...D.usbDisconnectAckScope(conn({ serialSide: null })) }, { reject: true, side: null });
  assert.deepStrictEqual({ ...D.usbDisconnectAckScope(conn({ bleUp: true, bleSide: "L", serialSide: "L" })) }, { reject: false });
  assert.deepStrictEqual({ ...D.usbDisconnectAckScope(conn({ bleUp: true, bleSide: "L", serialSide: null })) }, { reject: false });
  assert.deepStrictEqual({ ...D.usbDisconnectAckScope(conn({ bleUp: true, bleSide: "L", serialSide: "R" })) }, { reject: true, side: "R" });
});

// Steuerbare Timer für die Bestätigungen
function fakeTimers() {
  let id = 0;
  const pending = new Map();
  return {
    set: (fn, ms) => { pending.set(++id, fn); return id; },
    clear: (i) => { pending.delete(i); },
    fireAll: () => { const fns = [...pending.values()]; pending.clear(); fns.forEach(f => f()); },
    count: () => pending.size
  };
}

test("Bestätigungen: Antwort der anderen Hälfte bestätigt nichts", async () => {
  const t = fakeTimers();
  const acks = D.createAckRegistry(t);
  const left = acks.wait("SAVE_NVS", 1000, "L");
  acks.resolveLine("OK SAVE_NVS", "R");          // rechte Hälfte über USB
  assert.strictEqual(acks.size(), 1);
  acks.resolveLine("OK SAVE_NVS", "L");
  assert.strictEqual(await left, true);
  assert.strictEqual(t.count(), 0);
  const any = acks.wait("SET_NAME 3", 1000, null);
  acks.resolveLine("ERR NVS SET_NAME 3", "R");   // Bestätigung ohne Hälfte nimmt jede Antwort
  assert.strictEqual(await any, false);
  const unknownLine = acks.wait("ADD_PAIR", 1000, "L");
  acks.resolveLine("OK ADD_PAIR 0", null);       // Zeile ohne bekannte Hälfte (USB vor DEVICE_INFO)
  assert.strictEqual(await unknownLine, true);
  acks.resolveLine("STATUS: ok", "L");           // keine OK/ERR-Zeile
});

test("Bestätigungen: Verwerfen pro Hälfte und Timeout", async () => {
  const t = fakeTimers();
  const acks = D.createAckRegistry(t);
  const l = acks.wait("SAVE_NVS", 1000, "L");
  const r = acks.wait("SAVE_NVS", 1000, "R");
  const n = acks.wait("EXIT_CONFIG", 1000, null);
  acks.reject("USB getrennt", "R");
  assert.strictEqual(await r, false);
  assert.strictEqual(await n, false);            // ohne Hälfte: wird mit verworfen
  assert.strictEqual(acks.size(), 1);
  t.fireAll();
  assert.strictEqual(await l, null);             // Timeout
  assert.strictEqual(acks.size(), 0);
});

test("GET_INFO-Wiederholung: bis die Hälfte bekannt ist, höchstens bis zum Timeout", () => {
  const t = fakeTimers();
  let sent = 0;
  let side = null;
  D.retryUntil(() => side !== null, () => sent++, 500, 5000, t);
  assert.strictEqual(sent, 1);                   // erster Versuch sofort
  t.fireAll();
  t.fireAll();
  assert.strictEqual(sent, 3);
  side = "L";
  t.fireAll();
  assert.strictEqual(sent, 3);                   // DEVICE_INFO kam: keine weitere Anfrage
  assert.strictEqual(t.count(), 0);
  sent = 0;
  D.retryUntil(() => false, () => sent++, 500, 5000, t);
  for (let i = 0; i < 20; i++) t.fireAll();
  assert.strictEqual(sent, 11);                  // 0 .. 5000 ms in 500-ms-Schritten
  sent = 0;
  const stop = D.retryUntil(() => false, () => sent++, 500, 5000, t);
  stop();
  t.fireAll();
  assert.strictEqual(sent, 1);
  assert.strictEqual(t.count(), 0);
});

test("Split-Diagnose: SPLIT_KEY vom Master gehört zur linken Hälfte", () => {
  assert.strictEqual(D.getSplitSenderSide(), "L");
  const evt = D.parseSplitKeyLine('SPLIT_KEY:{"r":5,"c":6,"pressed":1,"layer":2}', "R");
  assert.deepStrictEqual(JSON.parse(JSON.stringify(evt)), { side: "L", r: 5, c: 6, pressed: true, layer: 2 });
  const up = D.parseSplitKeyLine('SPLIT_KEY:{"r":0,"c":5,"pressed":0,"layer":0}', "R");
  assert.strictEqual(up.pressed, false);
});

test("Split-Diagnose: SPLIT_KEY von der linken Hälfte, fehlende Tasten und ungültige Werte werden verworfen", () => {
  const ok = '{"r":1,"c":1,"pressed":1,"layer":0}';
  assert.strictEqual(D.parseSplitKeyLine(`SPLIT_KEY:${ok}`, "L"), null); // nur der Master empfängt ESP-NOW
  assert.strictEqual(D.parseSplitKeyLine(`KEY_PRESS:${ok}`, "R"), null);
  assert.strictEqual(D.parseSplitKeyLine('SPLIT_KEY:{"r":4,"c":5,"pressed":1,"layer":0}', "R"), null); // fehlt links
  assert.strictEqual(D.parseSplitKeyLine('SPLIT_KEY:{"r":5,"c":0,"pressed":1,"layer":0}', "R"), null); // fehlt links
  assert.strictEqual(D.parseSplitKeyLine('SPLIT_KEY:{"r":0,"c":6,"pressed":1,"layer":0}', "R"), null); // C6 nur Daumen
  assert.strictEqual(D.parseSplitKeyLine('SPLIT_KEY:{"r":1,"c":1,"pressed":1,"layer":8}', "R"), null);
  assert.strictEqual(D.parseSplitKeyLine('SPLIT_KEY:{"r":1,"c":1,"pressed":2,"layer":0}', "R"), null);
  assert.strictEqual(D.parseSplitKeyLine('SPLIT_KEY:{"r":1,"c":1}', "R"), null);
  assert.strictEqual(D.parseSplitKeyLine("SPLIT_KEY:kaputt", "R"), null);
  assert.strictEqual(D.parseSplitKeyLine("SPLIT_KEY:null", "R"), null);
});

test("Firmwarestand: DEVICE_INFO.fw beider Hälften, Abweichung erst mit beiden Ständen", () => {
  const fw = D.createFirmwareVersions();
  assert.strictEqual(fw.status().mismatch, false);
  fw.noteDeviceInfo("R", { side: "R", fw: 2 });
  assert.strictEqual(fw.status().mismatch, false);             // linker Stand unbekannt
  fw.noteDeviceInfo("L", { side: "L", fw: 2 });
  assert.strictEqual(fw.status().mismatch, false);
  fw.noteDeviceInfo("L", { side: "L", fw: 3 });
  assert.strictEqual(fw.status().mismatch, true);
  assert.deepStrictEqual(JSON.parse(JSON.stringify(fw.status().versions)), { R: 2, L: 3 });
  // Nach dem Flashen gilt der alte Stand nicht mehr
  fw.forget("L");
  assert.strictEqual(fw.status().mismatch, false);
  // Firmware vor dem Feld "fw" zählt als eigener Stand 0
  fw.noteDeviceInfo("L", { side: "L" });
  assert.strictEqual(fw.status().mismatch, true);
  fw.noteDeviceInfo("R", { name: "Dactyl Keyboard" });
  assert.strictEqual(fw.status().mismatch, false);              // beide ohne Feld: gleich alt
  fw.noteDeviceInfo("X", { fw: 9 });                            // unbekannte Hälfte: ignoriert
  fw.noteDeviceInfo("R", { fw: 0x10000 });                      // ungültig: wie ohne Feld
  assert.strictEqual(fw.status().versions.R, 0);
});

test("Firmwarestand: der Master meldet den Stand der linken Hälfte (left_fw, SPLIT_FW)", () => {
  const fw = D.createFirmwareVersions();
  fw.noteDeviceInfo("R", { side: "R", fw: 2, left_fw: 1 });
  assert.strictEqual(fw.status().mismatch, true);
  fw.noteDeviceInfo("R", { side: "R", fw: 2, left_fw: 0 });     // kein Link: Stand vom Master gilt nicht mehr
  assert.strictEqual(fw.status().versions.L, null);
  assert.strictEqual(fw.status().mismatch, false);
  // Ein Stand, den die linke Hälfte selbst gemeldet hat, bleibt bei "kein Link"
  fw.noteDeviceInfo("L", { side: "L", fw: 3 });
  fw.noteDeviceInfo("R", { side: "R", fw: 2, left_fw: 0 });
  fw.noteSenderFw(D.parseSplitFwLine('SPLIT_FW:{"fw":0}', "R"));
  assert.strictEqual(fw.status().versions.L, 3);
  fw.noteDeviceInfo("R", { side: "R", fw: 2 });                   // Master ohne left_fw: keine Aussage
  assert.strictEqual(fw.status().versions.L, 3);
  fw.noteSenderFw(D.parseSplitFwLine('SPLIT_FW:{"fw":2}', "R"));
  assert.strictEqual(fw.status().mismatch, false);
  fw.noteSenderFw(D.parseSplitFwLine('SPLIT_FW:{"fw":-1}', "R")); // linke Firmware ohne Versionsmeldung
  assert.strictEqual(fw.status().versions.L, 0);
  assert.strictEqual(fw.status().mismatch, true);
  // Nur der Master meldet die Sender-Hälfte; kaputte oder fremde Zeilen ändern nichts
  assert.strictEqual(D.parseSplitFwLine('SPLIT_FW:{"fw":2}', "L"), undefined);
  assert.strictEqual(D.parseSplitFwLine('SPLIT_FW:{"fw":0}', "R"), null);       // kein Link
  assert.strictEqual(D.parseSplitFwLine('SPLIT_FW:{"fw":-2}', "R"), undefined);
  assert.strictEqual(D.parseSplitFwLine('SPLIT_FW:{"fw":1.5}', "R"), undefined);
  assert.strictEqual(D.parseSplitFwLine("SPLIT_FW:kaputt", "R"), undefined);
  assert.strictEqual(D.parseSplitFwLine("SPLIT_FW:null", "R"), undefined);
  assert.strictEqual(D.parseSplitFwLine('SPLIT_KEY:{"fw":2}', "R"), undefined);
  fw.noteSenderFw(undefined);
  assert.strictEqual(fw.status().versions.L, 0);
  // Flash des Masters (forget): der vom Master gemeldete Stand links bleibt, bis der Master "kein Link" meldet
  fw.forget("R");
  assert.strictEqual(fw.status().versions.R, null);
  assert.strictEqual(fw.status().versions.L, 0);
  fw.noteSenderFw(null);
  assert.strictEqual(fw.status().versions.L, null);
  // Flash der linken Hälfte (forget): ein späteres "kein Link" ändert nichts mehr
  fw.noteSenderFw(2);
  fw.forget("L");
  fw.noteSenderFw(null);
  assert.strictEqual(fw.status().versions.L, null);
});

test("Firmwarestand: ein erfolgreicher Flash vergisst den Stand der geflashten Hälfte", () => {
  const src = read("js/editor-events.js");
  const ok = src.indexOf("if (res.ok && data.success) {");
  const fail = src.indexOf("} else {", ok);
  const body = src.slice(ok, fail);
  assert.ok(ok > 0 && /firmwareVersions\.forget\(side\);\s*updateFirmwareVersionUI\(\);/.test(body));
});

const LINK_LINE = 'SPLIT_LINK:{"up":0,"ms":5000,"ever":1,"losses":2,"rx_dropped":3,"key_dropped":4}';

test("Diagnose: GIT_INFO-Zeile liefert den Git-Kurzhash der Firmware", () => {
  assert.strictEqual(D.parseGitInfoLine('GIT_INFO:{"githash":"1aefdf7"}'), "1aefdf7");
  assert.strictEqual(D.parseGitInfoLine('GIT_INFO:{"githash":"1aefdf7-dirty"}'), "1aefdf7-dirty");
  assert.strictEqual(D.parseGitInfoLine('GIT_INFO:{"githash":"unknown"}'), "unknown");
  for (const bad of ['GIT_INFO:{"githash":"XYZ"}', 'GIT_INFO:{"githash":"<b>"}', 'GIT_INFO:{"githash":7}', 'GIT_INFO:{}', "GIT_INFO:nope", 'DIAG:{"githash":"1aefdf7"}']) {
    assert.strictEqual(D.parseGitInfoLine(bad), undefined, bad);
  }
  const serial = fs.readFileSync(path.join(__dirname, "..", "js", "serial.js"), "utf8");
  assert.ok(serial.includes('line.startsWith("GIT_INFO:")') && serial.includes("Firmware-Commit"), "Diagnosepanel zeigt den Commit nicht an");
});

test("Diagnose: der Git-Hash wird nach Flash und OTA verworfen und ohne frische GIT_INFO-Zeile nicht behalten", () => {
  const serial = read("js/serial.js");
  assert.ok(serial.includes("function forgetGitHash(side)") && serial.includes("delete gitHashByRole[side]"));
  assert.ok(read("js/editor-events.js").includes("updateFirmwareVersionUI();\n      forgetGitHash(side);"), "Flash vergisst den Hash nicht");
  assert.ok(read("js/ble.js").includes("updateFirmwareVersionUI();\n    forgetGitHash(side);"), "OTA vergisst den Hash nicht");
  // DEVICE_INFO ohne vorherige GIT_INFO-Zeile (Firmware vor Stand 58) löscht den alten Hash
  assert.ok(serial.includes("if (!gitHashFresh[lineSide]) delete gitHashByRole[lineSide];"));
});

test("Diagnose: DIAG-Zeile wird geprüft, Reset-Gründe außer Power-On, Deep-Sleep und Software sind markiert", () => {
  const line = reason => `DIAG:{"reset":"${reason}","uptime_s":3700,"heap_free":150000,"heap_min":120000,"loop_max_us":900}`;
  const ok = JSON.parse(JSON.stringify(D.parseDiagLine(line("task_wdt"))));
  assert.deepStrictEqual(ok, { reset: "task_wdt", uptimeS: 3700, heapFree: 150000, heapMin: 120000, loopMaxUs: 900, abnormal: true });
  for (const r of ["power_on", "deep_sleep", "software"]) assert.strictEqual(D.parseDiagLine(line(r)).abnormal, false, r);
  for (const r of ["panic", "brownout", "int_wdt", "wdt", "external", "unknown"]) assert.strictEqual(D.parseDiagLine(line(r)).abnormal, true, r);
  const view = D.describeDiag(D.parseDiagLine(line("panic")));
  assert.deepStrictEqual([view.uptime, view.heapFree, view.loopMax], ["1 h 1 min", "150000 B", "900 µs"]);
  // Sendewarteschlange der linken Hälfte: beide Felder oder keines
  const withQ = line("power_on").replace("}", ',"sq_max":64,"sq_drop":1}');
  const q = JSON.parse(JSON.stringify(D.parseDiagLine(withQ)));
  assert.strictEqual(q.sqMax, 64);
  assert.strictEqual(q.sqDrop, 1);
  assert.strictEqual(D.describeDiag(D.parseDiagLine(withQ)).sendQueue, "höchster Füllstand 64, verworfen 1");
  assert.strictEqual(D.parseDiagLine(line("power_on")).sqMax, undefined);
  assert.strictEqual(D.describeDiag(D.parseDiagLine(line("power_on"))).sendQueue, null);
  assert.strictEqual(D.parseDiagLine(line("power_on").replace("}", ',"sq_max":64}')).sqMax, undefined);
  assert.strictEqual(D.parseDiagLine(line("power_on").replace("}", ',"sq_max":-1,"sq_drop":1}')).sqMax, undefined);
  assert.strictEqual(D.parseDiagLine("DIAG:kaputt"), undefined);
  assert.strictEqual(D.parseDiagLine("DIAG:null"), undefined);
  assert.strictEqual(D.parseDiagLine('DEVICE_INFO:{}'), undefined);
  assert.strictEqual(D.parseDiagLine(line("<b>x</b>")), undefined);
  assert.strictEqual(D.parseDiagLine(line("panic").replace('"uptime_s":3700', '"uptime_s":-1')), undefined);
  assert.strictEqual(D.parseDiagLine(line("panic").replace('"heap_min":120000,', "")), undefined);
});

test("Diagnose: Panel in index.html, Parser in serial.js ohne Hälften-Literale", () => {
  const html = read("index.html");
  assert.ok(/<details[^>]*id="diagPanel"/.test(html) && html.includes('id="btnDiagRefresh"') && html.includes('id="diagList"'));
  const serial = read("js/serial.js");
  assert.ok(/line\.startsWith\("DIAG:"\)/.test(serial));
  const ui = serial.slice(serial.indexOf("const diagByRole"), serial.indexOf("// Funkverbindung zur Sender-Hälfte"));
  assert.ok(ui.includes("SIDE_PROFILES[id].label") && !/["'][RL]["']/.test(ui));
  assert.ok(read("js/editor-events.js").includes('getElementById("btnDiagRefresh")'));
  // Die Verdrahtung des Diagnose-Panels (editor-events.js) und der Diagnose-Teil (diagnostics-ui.js) laufen über import
  const reachable = reachableModules(readRaw);
  assert.ok(reachable.has("js/editor-events.js") && reachable.has("js/diagnostics-ui.js"));
  assert.match(readRaw("app.js"), /import \{[^}]*\binitDiagnosticsUI\b[^}]*\} from "\.\/js\/diagnostics-ui\.js"/);
});

test("Diagnose: Kopfzeile markiert nur unerwartete Resets", () => {
  const mk = r => D.parseDiagLine(`DIAG:{"reset":"${r}","uptime_s":1,"heap_free":1,"heap_min":1,"loop_max_us":1}`);
  const ok = D.summarizeDiag([mk("power_on"), mk("software")]);
  assert.deepStrictEqual([ok.abnormal, ok.summary], [false, "Diagnose"]);
  const bad = D.summarizeDiag([mk("power_on"), mk("panic")]);
  assert.deepStrictEqual([bad.abnormal, bad.summary], [true, "Diagnose (unerwarteter Neustart)"]);
  assert.ok(read("js/serial.js").includes("Dactyl.summarizeDiag("));
});

test("Diagnose: nur die linke Hälfte meldet sq_max und sq_drop", () => {
  assert.ok(leftIno.includes("#define DIAG_SEND_QUEUE_MAX() sendQueue.highWater"));
  assert.ok(leftIno.includes("#define DIAG_SEND_QUEUE_DROPPED() sendQueue.dropped"));
  assert.ok(!rightIno.includes("DIAG_SEND_QUEUE_"));
  assert.ok(leftIno.includes("#define DIAG_SEND_TX_FAIL() sendQueue.txFail"));
  assert.ok(leftIno.includes("#define DIAG_SEND_TX_RETRY() sendQueue.txRetry"));
  assert.ok(leftIno.includes("#define DIAG_SEND_TX_OK() sendQueue.txOk"));
  assert.ok(!rightIno.includes("DIAG_SEND_TX_"));
});

test("Diagnose: Firmware kennt GET_DIAG in beiden Bauarten und misst loop_max_us", () => {
  assert.ok(logic.includes('{"GET_DIAG", CFG_MATCH_EXACT, cfgCmd_GET_DIAG,'));
  for (const ino of [rightIno, leftIno]) {
    assert.ok(ino.includes("diagBootReason = resetReason;"));
    assert.ok(ino.includes("diagNoteLoopUs(micros() - diagLoopStartUs);"));
    // Kein frühes return in loop(): die Messung läuft in jedem Durchlauf
    const body = ino.slice(ino.indexOf("void loop() {"));
    assert.ok(!/\breturn;/.test(body.slice(0, body.indexOf("\n}\n"))));
  }
});

test("Split-Link: SPLIT_LINK kommt nur vom Master und wird auf Feldtypen geprüft", () => {
  // JSON-Vergleich: die Module laufen in einem eigenen Kontext, deepStrictEqual prüft den Prototyp
  assert.deepStrictEqual(JSON.parse(JSON.stringify(D.parseSplitLinkLine(LINK_LINE, "R"))),
    { up: false, ever: true, ms: 5000, losses: 2, rxDropped: 3, keyDropped: 4, rssi: null, rssiMin: null });
  assert.strictEqual(D.parseSplitLinkLine(LINK_LINE, "L"), undefined);   // nur der Master kennt den Link
  assert.strictEqual(D.parseSplitLinkLine("SPLIT_LINK:kaputt", "R"), undefined);
  assert.strictEqual(D.parseSplitLinkLine("SPLIT_LINK:null", "R"), undefined);
  assert.strictEqual(D.parseSplitLinkLine('SPLIT_FW:{"fw":2}', "R"), undefined);
  assert.strictEqual(D.parseSplitLinkLine(LINK_LINE.replace('"up":0', '"up":2'), "R"), undefined);
  assert.strictEqual(D.parseSplitLinkLine(LINK_LINE.replace('"ms":5000', '"ms":-1'), "R"), undefined);
  assert.strictEqual(D.parseSplitLinkLine(LINK_LINE.replace('"losses":2', '"losses":1.5'), "R"), undefined);
  assert.strictEqual(D.parseSplitLinkLine(LINK_LINE.replace('"rx_dropped":3,', ""), "R"), undefined);
});

test("Split-Link: Stand aus Zeile und DEVICE_INFO, Zeitpunkt des Wechsels, Vergessen", () => {
  let t = 100000;
  const link = D.createSplitLinkStatus(() => t);
  assert.strictEqual(link.status(), null);
  link.note(D.parseSplitLinkLine(LINK_LINE, "R"));
  assert.strictEqual(link.status().since, 95000);                         // Empfang - ms
  assert.strictEqual(link.status().up, false);
  // DEVICE_INFO des Masters trägt left_link; die linke Hälfte kennt den Link nicht
  t = 200000;
  link.noteDeviceInfo("L", { left_link: { up: 1, ms: 10, ever: 1, losses: 0, rx_dropped: 0, key_dropped: 0 } });
  assert.strictEqual(link.status().up, false);
  link.noteDeviceInfo("R", { left_link: { up: 1, ms: 10, ever: 1, losses: 0, rx_dropped: 0, key_dropped: 0 } });
  assert.strictEqual(link.status().up, true);
  assert.strictEqual(link.status().since, 199990);
  // Ungültiges left_link und Firmware ohne left_link ändern nichts
  link.noteDeviceInfo("R", { left_link: { up: 5 } });
  link.noteDeviceInfo("R", { fw: 3 });
  assert.strictEqual(link.status().up, true);
  // Nie verbunden: kein Zeitpunkt
  link.note(D.parseSplitLinkLine('SPLIT_LINK:{"up":0,"ms":0,"ever":0,"losses":0,"rx_dropped":0,"key_dropped":0}', "R"));
  assert.strictEqual(link.status().since, null);
  link.note(undefined);                                                    // ungültige Zeile
  assert.strictEqual(link.status().ever, false);
  link.forget();
  assert.strictEqual(link.status(), null);
});

test("Split-Link: left_link null (Config Mode) löscht den Stand; USB hält ihn gültig, BLE allein nicht", () => {
  const link = D.createSplitLinkStatus(() => 1000);
  link.note(D.parseSplitLinkLine(LINK_LINE, "R"));
  link.noteDeviceInfo("R", { left_link: null });           // Master im Config Mode: kein Empfang
  assert.strictEqual(link.status(), null);
  link.note(D.parseSplitLinkLine(LINK_LINE, "R"));
  link.noteDeviceInfo("R", { left_link: "kaputt" });       // ungültig: Stand bleibt
  assert.notStrictEqual(link.status(), null);
  const conn = o => ({ bleUp: false, bleSide: null, serialUp: false, serialSide: null, ...o });
  assert.strictEqual(D.splitLinkStaysValid(conn({ serialUp: true, serialSide: "R" })), true);
  assert.strictEqual(D.splitLinkStaysValid(conn({ serialUp: true, serialSide: "L" })), false);   // nur der Master kennt den Link
  assert.strictEqual(D.splitLinkStaysValid(conn({ serialUp: true, serialSide: null })), false);  // Hälfte noch unbekannt
  assert.strictEqual(D.splitLinkStaysValid(conn({ bleUp: true, bleSide: "R" })), false);         // BLE: kein Nachschub
  assert.strictEqual(D.splitLinkStaysValid(conn({})), false);
});

test("Split-Link: Anzeige verbunden, getrennt seit, nie verbunden und unbekannt", () => {
  const fmt = ms => `T${ms}`;
  const st = o => ({ up: false, ever: true, since: 7, losses: 2, rxDropped: 3, keyDropped: 4, ...o });
  assert.strictEqual(D.describeSplitLink(null, "Links", fmt), null);
  const up = D.describeSplitLink(st({ up: true }), "Links", fmt);
  assert.deepStrictEqual([up.state, up.text], ["up", "Links: verbunden"]);
  const down = D.describeSplitLink(st({}), "Links", fmt);
  assert.deepStrictEqual([down.state, down.text], ["down", "Links: getrennt seit T7"]);
  const never = D.describeSplitLink(st({ ever: false, since: null }), "Links", fmt);
  assert.deepStrictEqual([never.state, never.text], ["never", "Links: nie verbunden"]);
  assert.ok(down.title.includes("Verbindungsabbrüche: 2") && down.title.includes("Empfangspuffer): 3") &&
    down.title.includes("Tastenmeldungen: 4"));
});

test("Split-Link: Signalstärke wird nur für geprüfte Pakete gelesen und steht im JSON", () => {
  const ino = read("firmware/dactyl_right/dactyl_right.ino");
  const recv = ino.slice(ino.indexOf("static void onSplitDataRecv"), ino.indexOf("void setupSplitReceiver"));
  // Erst die Prüfung (Absender, Länge, Wertebereich), dann der RSSI-Wert: ein gefälschtes Paket ändert ihn nicht
  assert.ok(recv.indexOf("parseSplitHidPacket") >= 0 && recv.indexOf("parseSplitHidPacket") < recv.indexOf("splitNoteRssi"));
  assert.ok(recv.includes("info->rx_ctrl->rssi"));
  const hdr = readSplitSources();
  assert.ok(hdr.includes('\\"rssi\\":%s') && hdr.includes('\\"rssi_min\\":'));
});

test("Split-Link: Pill im Header, Anzeige wird beim Trennen des Masters vergessen", () => {
  const html = read("index.html");
  assert.ok(/id="splitLinkPill"[^>]*\bhidden\b/.test(html) && html.includes('id="splitLinkText"'));
  const serial = read("js/serial.js");
  assert.ok(/line\.startsWith\("SPLIT_LINK:"\)/.test(serial));
  // left_link aus DEVICE_INFO nur über USB: eine BLE-Momentaufnahme veraltete ohne Nachschub
  assert.ok(/if \(transport === "usb"\) \{\s*splitLinkStatus\.noteDeviceInfo\(lineSide, info\);\s*updateSplitLinkUI\(\);/.test(serial));
  const ble = read("js/ble.js");
  const disc = ble.slice(ble.indexOf("function onBleDisconnected"));
  assert.ok(/forgetSplitLink\(\);/.test(disc.slice(0, disc.indexOf("\n}\n"))));
  const ser = serial.slice(serial.indexOf("async function disconnectSerialNow"));
  assert.ok(/forgetSplitLink\(\);/.test(ser.slice(0, ser.indexOf("\n}\n"))));
  // Kein "R"/"L"-Literal: das Label der Sender-Hälfte kommt aus dem Profil
  const ui = serial.slice(serial.indexOf("function updateSplitLinkUI"), serial.indexOf("function forgetSplitLink"));
  assert.ok(ui.includes("getSplitSenderSide()") && !/["'][RL]["']/.test(ui));
});

test("Split-Link: Firmware meldet SPLIT_LINK und left_link aus derselben Funktion", () => {
  assert.ok(/DEVICE_INFO_LEFT_LINK\(buf, size\)\s+deviceInfoLeftLink\(buf, size\)/.test(rightIno));
  // Config Mode und fehlgeschlagener ESP-NOW-Start melden "null" statt "nie verbunden"
  const fn = rightIno.slice(rightIno.indexOf("int deviceInfoLeftLink(char *buf, size_t size) {"));
  assert.ok(/if \(isConfigMode \|\| !splitRxReady\) return snprintf\(buf, size, "null"\);/.test(fn.slice(0, fn.indexOf("\n}\n"))));
  assert.ok(fn.includes("splitLeftLinkJson(buf, size, bleKeyboard.splitLeft, millis())"));
  assert.ok(!leftIno.includes("DEVICE_INFO_LEFT_LINK"));
  assert.ok(rightIno.includes('Serial.printf("SPLIT_LINK:%s\\n"'));
  assert.ok(logic.includes('\\"left_link\\":'));
  // Gleiche Feldnamen in Firmware und App
  const split = readSplitSources();
  for (const f of ["up", "ms", "ever", "losses", "rx_dropped", "key_dropped"]) {
    assert.ok(split.includes(`\\"${f}\\":`), f);
  }
});

test("Firmwarestand: DactylVersion.h ist die einzige Quelle beider Hälften", () => {
  const version = read("firmware/dactyl_right/DactylVersion.h");
  const v = Number(define(version, "DACTYL_FW_VERSION"));
  assert.ok(Number.isInteger(v) && v >= 1 && v <= 0xFFFF);
  assert.ok(logic.includes('#include "DactylVersion.h"'));
  assert.ok(logic.includes('\\"fw\\":%u'));
  assert.ok(/DEVICE_INFO_LEFT_FW\(\)\s+splitLeftFwStatus/.test(rightIno));
  assert.ok(!leftIno.includes("DEVICE_INFO_LEFT_FW"));
  assert.ok(rightIno.includes('SPLIT_FW:{\\"fw\\":%ld}'));
});

test("Dynamisches Makro: Slot nur auf dem Master, nur im RAM, Zeile nur über USB", () => {
  const dm = read("firmware/dactyl_right/DactylDynamicMacro.h");
  const split = readSplitSources();
  // Der Master nimmt die Tasten beider Hälften im gemeinsamen HID-Pfad auf
  assert.ok(rightIno.includes("#define DACTYL_DYNAMIC_MACRO"));
  assert.ok(!leftIno.includes("DACTYL_DYNAMIC_MACRO") && !leftIno.includes("dynMacro"));
  for (const hook of ["dynMacro.noteDown(k)", "dynMacro.noteDown(code)", "dynMacro.noteUp(k)", "dynMacro.noteUp(code)"]) {
    assert.ok(split.includes(hook), hook);
  }
  // Nie im NVS, nie in GET_CONFIG
  assert.ok(!/Preferences|putBytes|putUChar|sendConfigNotification/.test(dm));
  assert.ok(!/dynMacro|DM_REC|DynamicMacro/.test(logic.slice(logic.indexOf("static void cfgCmd_GET_NAMES"), logic.indexOf("static void cfgCmd_GET_DIAG"))));
  // Zeile nur über USB-Serial, nie über BLE
  const svc = logic.slice(logic.indexOf("void dynamicMacroService()"), logic.indexOf("// Höchstens ein HID-Ereignis pro Aufruf"));
  assert.ok(svc.includes("Serial.println(line)") && !svc.includes("sendConfigNotification"));
  assert.ok(rightIno.includes("dynamicMacroService();"));
  // Config Mode leert den Slot
  assert.ok(/void enterConfigMode\(\) \{[\s\S]*?dynamicMacroReset\(\);/.test(rightIno));
  // Der Firmwarestand ist gestiegen (neue Aktionen und Serial-Zeile)
  assert.ok(Number(define(read("firmware/dactyl_right/DactylVersion.h"), "DACTYL_FW_VERSION")) >= 25);
});

test("Firmwarestand: links meldet ihn mit dem Lebenszeichen, gleich nach jedem Start von ESP-NOW", () => {
  const fnBody = (src, sig) => {
    const start = src.indexOf(sig);
    assert.ok(start >= 0, `${sig} fehlt`);
    return src.slice(start, src.indexOf("\n}\n", start));
  };
  const heartbeat = fnBody(leftIno, "static void sendHeartbeatIfDue()");
  assert.ok(heartbeat.includes("queueHeartbeat(sendQueue, heartbeatCounter") ||
            heartbeat.includes("queueHeartbeatIfDue(sendQueue, heartbeatCounter"));
  assert.ok(!heartbeat.includes("SPLIT_OP_HEARTBEAT"));
  // setupEspNow läuft beim Start, beim Aufwachen und in restartEspNow
  const setup = fnBody(leftIno, "static bool setupEspNow()");
  assert.ok(/espNowReady = true;\s*heartbeatCounter = 0;/.test(setup));
});

test("Split-Diagnose: eine Taste ohne SPLIT_KEY-Release gilt nach dem Timeout als losgelassen", () => {
  const pending = new Map();
  let nextId = 1;
  const timers = {
    set: (fn, ms) => { const id = nextId++; pending.set(id, { fn, ms }); return id; },
    clear: id => pending.delete(id)
  };
  const stale = [];
  const tr = D.createSplitKeyTracker(id => stale.push(id), 5000, timers);
  tr.press("L_1_1");
  tr.press("L_2_2");
  assert.strictEqual(tr.size(), 2);
  // Normales Release: kein Timeout mehr
  assert.strictEqual(tr.release("L_1_1"), true);
  assert.strictEqual(tr.release("L_1_1"), false);
  // Erneuter Druck ersetzt den alten Timer
  tr.press("L_2_2");
  assert.strictEqual(pending.size, 1);
  const [{ fn, ms }] = pending.values();
  assert.strictEqual(ms, 5000);
  fn();
  assert.deepStrictEqual(stale, ["L_2_2"]);
  assert.strictEqual(tr.size(), 0);
  assert.strictEqual(D.SPLIT_KEY_STALE_MS, 5000);
});

test("Split-Diagnose: Bitlayout von splitKeyEventCode und SPLIT_KEY-Ausgabe passen zur App", () => {
  const hid = readSplitSources();
  assert.match(hid, /SPLIT_OP_KEY_EVENT = 13,/);
  assert.match(hid, /#define SPLIT_KEY_EVENT_ROWS 6/);
  assert.match(hid, /#define SPLIT_KEY_EVENT_COLS 7/);
  assert.match(rightIno, /SPLIT_KEY:\{\\"r\\":%u,\\"c\\":%u,\\"pressed\\":%d,\\"layer\\":%u\}/);
  // Die Einreih-Bedingung (Link, Warteschlangen-Grenze, Zählung) liegt in queueKeyEventDiagnostic
  // (DactylLeftLogic.h, Host-Test test_key_event_diagnostic_needs_link_and_counts_drops)
  assert.match(leftIno, /queueKeyEventDiagnostic\(sendQueue, bleKeyboard\.isConnected\(\), makeSplitHidEvent\(SPLIT_OP_KEY_EVENT/);
});

test("Links: Standby ändert den CPU-Takt nicht (Taktwechsel bei laufendem Wi-Fi stört ESP-NOW)", () => {
  // Hardware-Befund: nach setCpuFrequencyMhz() scheiterte jeder Versand bis zum ESPNOW_RESTART,
  // die ersten Tasten nach dem Aufwachen gingen verloren
  for (const fn of ["enterStandby", "exitStandby"]) {
    const m = leftIno.match(new RegExp(`void ${fn}\\(\\) \\{([\\s\\S]*?)\\n\\}`));
    assert.ok(m, `${fn}() fehlt in dactyl_left.ino`);
    assert.doesNotMatch(m[1], /setCpuFrequencyMhz/, `${fn}() darf den CPU-Takt nicht ändern`);
  }
});

test("Standby-Hinweise: pro Hälfte passend zum CPU-Takt der Firmware", () => {
  // Rechts drosselt enterStandby() auf 80 MHz, links bleibt der Takt (Test oben)
  const rightStandby = rightIno.match(/void enterStandby\(\) \{([\s\S]*?)\n\}/);
  assert.ok(rightStandby && /setCpuFrequencyMhz\(80\)/.test(rightStandby[1]), "rechts: enterStandby() drosselt nicht auf 80 MHz");
  assert.match(R.standbyHint, /80 MHz/);
  // Die mA-Werte sind Datenblattwerte der CPU ohne Funk und tragen diesen Vorbehalt in App und README
  assert.match(R.standbyHint, /CPU ohne Funk/);
  assert.match(R.standbyHint, /nicht gemessen/);
  assert.match(read("README.md"), /Datenblattwerte gelten für die CPU \*\*ohne Funk\*\*/);
  assert.match(L.standbyHint, /240 MHz/);
  assert.doesNotMatch(L.standbyHint, /80 MHz|70\s?%/);
  // Kein fester Text für beide Hälften im HTML; updateSideLabels setzt den Hinweis aus dem Profil
  const html = read("index.html");
  const hint = html.match(/<small[^>]*id="standbyTimeoutHint"[^>]*>([^<]*)<\/small>/);
  assert.ok(hint, "standbyTimeoutHint fehlt");
  assert.doesNotMatch(hint[1], /80 MHz|70\s?%/);
  // updateSideLabels aus js/editor.js mit DOM-Stub ausführen: der Hinweis folgt der bearbeiteten Hälfte
  const editor = read("js/editor.js");
  const fn = editor.slice(editor.indexOf("function updateSideLabels"), editor.indexOf("function renderMatrix"));
  const els = {};
  const ui = { SIDE_PROFILES: D.SIDE_PROFILES, side: "R",
    document: { getElementById: id => (els[id] = els[id] || { textContent: "", title: "", disabled: false }) } };
  vm.createContext(ui);
  vm.runInContext(`function activeProfile() { return SIDE_PROFILES[side]; }\n${fn}\nthis.update = updateSideLabels;`, ui);
  ui.update();
  assert.strictEqual(els.standbyTimeoutHint.textContent, `${R.label}: ${R.standbyHint}`);
  ui.side = "L";
  ui.update();
  assert.strictEqual(els.standbyTimeoutHint.textContent, `${L.label}: ${L.standbyHint}`);
  // README und Diagramm nennen 80 MHz nur für die rechte Hälfte
  const readme = read("README.md");
  assert.doesNotMatch(readme, /Spart ca\. 70% Energie/);
  assert.doesNotMatch(readme, /weckt die CPU sofort wieder auf 240 MHz/);
  const svg = read("docs/lolin32_lite_wiring.svg");
  assert.doesNotMatch(svg, /80 MHz Standby/);
  assert.match(svg, /rechts 80 MHz, links 240 MHz/);
});

test("Split-Pakete: links versiegelt jedes Senden, der Master prüft Tag und Zähler vor dem Einreihen", () => {
  const send = leftIno.slice(leftIno.indexOf("void serviceSendQueue()"));
  assert.ok(send.indexOf("splitAuthSealQueued(splitAuth, splitAuthKey(), ev, pkt)") >= 0, "links: Paket nicht versiegelt");
  assert.ok(send.indexOf("esp_now_send(SPLIT_MASTER_MAC, (const uint8_t *)&pkt, sizeof(pkt))") >= 0, "links: sendet das Paket nicht im 12-Byte-Format");
  assert.doesNotMatch(leftIno, /esp_now_send\(SPLIT_MASTER_MAC, \(const uint8_t \*\)&ev/, "links: unversiegeltes Paket");
  const reset = leftIno.indexOf("splitAuthSenderReset(splitAuth, esp_random())");
  const hb = leftIno.indexOf("queuePush(sendQueue, makeSplitHidEvent(SPLIT_OP_HEARTBEAT))", reset);
  assert.ok(reset > 0 && hb > reset && hb < leftIno.indexOf("splitLayerReset(splitLayerSync", reset),
    "links: HEARTBEAT mit Session direkt nach dem Session-Reset fehlt");
  const recv = rightIno.slice(rightIno.indexOf("static void onSplitDataRecv"));
  assert.ok(recv.indexOf("parseSplitHidPacket(splitAuthRx, splitAuthKey()") >= 0 &&
    recv.indexOf("parseSplitHidPacket(splitAuthRx") < recv.indexOf("splitNoteRssi"), "rechts: Prüfung vor RSSI und Ring");
});

test("ESP-NOW: beide Hälften verschlüsseln die Strecke mit dem nicht versionierten Schlüssel", () => {
  for (const [label, ino, setup] of [["links", leftIno, "static bool setupEspNow()"],
                                     ["rechts", rightIno, "void setupSplitReceiver()"]]) {
    assert.match(ino, /#include "(\.\.\/dactyl_right\/)?DactylSplitCrypto\.h"/, `${label}: DactylSplitCrypto.h fehlt`);
    const start = ino.indexOf(setup);
    assert.ok(start >= 0, `${label}: ${setup} fehlt`);
    const body = ino.slice(start, ino.indexOf("\n}\n", start));
    assert.doesNotMatch(body, /\.encrypt\s*=\s*false/, `${label}: unverschlüsselter Peer`);
    const pmk = body.indexOf("esp_now_set_pmk(SPLIT_ESPNOW_PMK)");
    const enc = body.indexOf("splitPeerSetEncryption(peer.encrypt, peer.lmk)");
    const add = body.indexOf("esp_now_add_peer(&peer)");
    assert.ok(pmk >= 0 && enc >= 0 && add >= 0, `${label}: PMK, LMK oder Peer fehlt`);
    assert.ok(pmk < add && enc < add, `${label}: PMK und LMK müssen vor esp_now_add_peer gesetzt sein`);
  }
  // Ohne verschlüsselten Peer verarbeitet der Master keine Pakete von links
  const right = rightIno.slice(rightIno.indexOf("void setupSplitReceiver()"));
  assert.ok(right.indexOf("splitRxReady = true") > right.indexOf("esp_now_add_peer(&peer)"),
    "rechts: splitRxReady erst nach dem verschlüsselten Peer");
  const crypto = read("firmware/dactyl_right/DactylSplitCrypto.h");
  assert.match(crypto, /#error "ESP-NOW-Schlüssel fehlt/);
  // Das Muster deckt auch die Temp-Datei von generate-split-key.sh (DactylSplitKey.h.XXXXXX) ab
  assert.match(read(".gitignore"), /^firmware\/dactyl_right\/DactylSplitKey\.h\*$/m);
  assert.match(read("scripts/generate-split-key.sh"), /mktemp "\$KEY_FILE\.XXXXXX"/);
  // Ohne ESP-NOW beim Start sendet links nichts: begrenzte Board-Neustarts (espNowBootRetryAllowed, Host-Test
  // test_espnow_boot_retry_stops_after_limit), danach ohne Funk weiter
  const leftSetup = leftIno.slice(leftIno.indexOf("void setup()"));
  const boot = leftSetup.match(/if \(setupEspNow\(\)\) \{([\s\S]*?)\} else if \(espNowBootRetryAllowed\(rtcEspNowBootRetry, resetReason == ESP_RST_SW\)\) \{([\s\S]*?)\} else \{([\s\S]*?)\n    \}/);
  assert.ok(boot, "links: Rückgabe von setupEspNow() beim Start prüfen");
  assert.match(boot[1], /rtcEspNowBootRetry = 0;/, "links: Erfolg setzt den Zähler zurück");
  assert.match(boot[2], /ESP\.restart\(\);/, "links: begrenzter Neustart fehlt");
  assert.match(boot[3], /wiederholt fehlgeschlagen/);
  assert.doesNotMatch(boot[3], /ESP\.restart/, "links: nach der Grenze kein Neustart");
  // Config Mode (Software-Reset hinein und hinaus) verbraucht keinen Versuch
  assert.match(leftSetup, /if \(isConfigMode\) \{[^}]*rtcEspNowBootRetry = 0;[^}]*startConfigModeBle\(\);/,
    "links: Config Mode setzt den Neustart-Zähler zurück");
  // Rechts: jeder Fehler nach esp_now_init beendet ESP-NOW, damit kein Paket in den Ring kommt. Jeder Fehlerzweig
  // beginnt mit einer [SPLIT] ERR-Zeile und endet mit return.
  const rightBody = right.slice(0, right.indexOf("\n}\n"));
  // Ohne erfolgreiches esp_now_init gibt es nichts zu beenden: erst die Zweige danach prüfen
  const afterInit = rightBody.slice(rightBody.indexOf("ERR ESPNOW_INIT") + "ERR ESPNOW_INIT".length);
  const branches = [...afterInit.matchAll(/Serial\.println\("\[SPLIT\] (ERR [A-Z_]+)[^"]*"\);([\s\S]*?)return;/g)];
  assert.deepStrictEqual(branches.map(b => b[1]), ["ERR ESPNOW_RECV_CB", "ERR ESPNOW_PMK", "ERR ESPNOW_PEER"],
    "rechts: Fehlerzweige nach esp_now_init");
  for (const [, marker, body] of branches) {
    assert.match(body, /esp_now_deinit\(\);/, `rechts: ${marker} ohne esp_now_deinit`);
  }
  const ci = read(".github/workflows/tests.yml");
  assert.ok(ci.indexOf("bash scripts/generate-split-key.sh") >= 0
    && ci.indexOf("bash scripts/generate-split-key.sh") < ci.indexOf("arduino-cli compile"),
    "CI: Schlüssel vor dem Compile erzeugen");
});

test("README: Aktionscode-Tabelle nennt den Makro-Bereich", () => {
  const common = read("firmware/dactyl_right/DactylCommon.h");
  assert.match(common, /#define ACT_MACRO_BASE\s+0x170/);
  assert.match(read("README.md"), /\| `0x170` \.\. `0x17F` \| Makro \|/);
});

test("AGENTS.md: jeder Verweis auf FEATURES.md nennt eine vorhandene Überschrift", () => {
  const agents = read("AGENTS.md");
  const features = read("FEATURES.md");
  const headings = features
    .split("\n")
    .filter((l) => /^##+ /.test(l))
    .map((l) => l.replace(/^#+ /, ""));
  const refs = [...agents.matchAll(/`FEATURES\.md`, section "([^"]+)"/g)].map((m) => m[1]);
  assert.ok(refs.length > 10);
  for (const ref of refs) {
    assert.ok(
      headings.some((h) => h.startsWith(ref)),
      `FEATURES.md hat keine Überschrift "${ref}"`
    );
  }
  assert.doesNotMatch(agents, /^@FEATURES\.md/m);
});

test("AGENTS.md: Schutzregeln der verschobenen Abschnitte bleiben stehen", () => {
  const agents = read("AGENTS.md");
  assert.match(agents, /left half keeps 240 MHz in standby/i);
  assert.match(agents, /setCpuFrequencyMhz\(\)/);
  assert.match(agents, /without the key file the build stops with `#error`/i);
  assert.match(agents, /generate a new key and flash both halves/);
});

test("Funk-Sendeleistung und BLE-Latenz: Firmware drosselt BLE und ESP-NOW im Betrieb", () => {
  // ESP-NOW Sendeleistung (SPLIT_ESPNOW_TX_POWER in DactylSplitHid.h)
  const splitHid = readSplitSources();
  assert.match(splitHid, /#define\s+SPLIT_ESPNOW_TX_POWER\s+34\b/, "SPLIT_ESPNOW_TX_POWER fehlt in DactylSplitHid.h");

  // Beide Hälften rufen esp_wifi_set_max_tx_power(SPLIT_ESPNOW_TX_POWER) auf
  assert.match(rightIno, /esp_wifi_set_max_tx_power\(\s*SPLIT_ESPNOW_TX_POWER\s*\)/, "right: esp_wifi_set_max_tx_power fehlt");
  assert.match(leftIno, /esp_wifi_set_max_tx_power\(\s*SPLIT_ESPNOW_TX_POWER\s*\)/, "left: esp_wifi_set_max_tx_power fehlt");

  // BLE Sendeleistung und Latenz im Master
  const bleComposite = read("firmware/dactyl_right/DactylBleComposite.h");
  assert.match(bleComposite, /BLE_HID_TX_POWER\s+ESP_PWR_LVL_N0/, "BLE_HID_TX_POWER ESP_PWR_LVL_N0 fehlt");
  assert.match(bleComposite, /esp_ble_tx_power_set\(\s*ESP_BLE_PWR_TYPE_DEFAULT\s*,\s*BLE_HID_TX_POWER\s*\)/);
  assert.match(bleComposite, /esp_ble_gap_update_conn_params/, "esp_ble_gap_update_conn_params fehlt in DactylBleComposite.h");

  // Rechts: enterStandby() und exitStandby() steuern bleKeyboard.setStandbyMode()
  const rightEnterStandby = rightIno.match(/void enterStandby\(\) \{([\s\S]*?)\n\}/);
  assert.ok(rightEnterStandby && /bleKeyboard\.setStandbyMode\(true\)/.test(rightEnterStandby[1]), "rechts: enterStandby() ruft nicht bleKeyboard.setStandbyMode(true) auf");
  const rightExitStandby = rightIno.match(/void exitStandby\(\) \{([\s\S]*?)\n\}/);
  assert.ok(rightExitStandby && /bleKeyboard\.setStandbyMode\(false\)/.test(rightExitStandby[1]), "rechts: exitStandby() ruft nicht bleKeyboard.setStandbyMode(false) auf");

  // ESP-NOW Stromsparen: Modem-Sleep, Aufwachintervall und Wake-Window-Umschaltung
  assert.match(rightIno, /esp_wifi_set_ps\(\s*WIFI_PS_MIN_MODEM\s*\)/, "rechts: esp_wifi_set_ps fehlt");
  assert.match(leftIno, /esp_wifi_set_ps\(\s*WIFI_PS_MIN_MODEM\s*\)/, "links: esp_wifi_set_ps fehlt");
  assert.match(rightIno, /esp_wifi_connectionless_module_set_wake_interval\(\s*SPLIT_ESPNOW_WAKE_INTERVAL_MS\s*\)/);
  assert.match(leftIno, /esp_wifi_connectionless_module_set_wake_interval\(\s*SPLIT_ESPNOW_WAKE_INTERVAL_MS\s*\)/);
  assert.match(rightIno, /applySplitWakeWindow\(true\)/);
  assert.match(rightIno, /applySplitWakeWindow\(false\)/);
  assert.match(leftIno, /applyLeftWakeWindow\(true\)/);
  assert.match(leftIno, /applyLeftWakeWindow\(false\)/);
  const leftEnterStandby = leftIno.match(/void enterStandby\(\) \{([\s\S]*?)\n\}/);
  assert.ok(leftEnterStandby && !/setCpuFrequencyMhz/.test(leftEnterStandby[1]), "links: enterStandby() darf Takt nicht ändern");
});

test("Matrix-Scan und Deep Sleep: Matrix-Einschwingzeit als Konstante und RTC-Hold für RTC-fähige Pins", () => {
  const common = read("firmware/dactyl_right/DactylCommon.h");
  assert.match(common, /#define\s+MATRIX_SETTLE_US\s+(?:10|[5-9])\b/, "MATRIX_SETTLE_US fehlt in DactylCommon.h");

  // Beide Hälften müssen MATRIX_SETTLE_US nutzen und dürfen keine hardcodierten delayMicroseconds(30) mehr haben
  assert.doesNotMatch(rightIno, /delayMicroseconds\(\s*30\s*\)/, "rightIno enthält noch delayMicroseconds(30)");
  assert.doesNotMatch(leftIno, /delayMicroseconds\(\s*30\s*\)/, "leftIno enthält noch delayMicroseconds(30)");
  assert.match(rightIno, /delayMicroseconds\(\s*MATRIX_SETTLE_US\s*\)/, "rightIno nutzt MATRIX_SETTLE_US nicht");
  assert.match(leftIno, /delayMicroseconds\(\s*MATRIX_SETTLE_US\s*\)/, "leftIno nutzt MATRIX_SETTLE_US nicht");

  // Beide Hälften müssen in enterDeepSleep() und setup() rtc_gpio_is_valid_gpio prüfen
  assert.match(rightIno, /rtc_gpio_is_valid_gpio\(pin\)/);
  assert.match(leftIno, /rtc_gpio_is_valid_gpio\(pin\)/);
});

test("Gemeinsame Matrix-Definition: js/matrix-constants.js, DactylMatrixConstants.h, Firmwares, Profile und server.py driften nicht", () => {
  // 1. Gemeinsames JS-Modul matrix-constants.js existiert und exportiert die kanonischen Konstanten
  const matrixJsSrc = read("js/matrix-constants.js");
  const mCtx = {};
  vm.createContext(mCtx);
  vm.runInContext(matrixJsSrc, mCtx);
  const MC = mCtx.DACTYL_MATRIX_CONSTANTS || mCtx.Dactyl;
  assert.ok(MC, "DACTYL_MATRIX_CONSTANTS in js/matrix-constants.js fehlt");
  assert.strictEqual(MC.NUM_LAYERS, 8, "NUM_LAYERS muss 8 sein");
  assert.strictEqual(MC.NUM_ROWS, 6, "NUM_ROWS muss 6 sein");
  assert.strictEqual(MC.NUM_COLS, 7, "NUM_COLS muss 7 sein");

  const expectedRightRows = [13, 14, 27, 26, 33, 32];
  const expectedRightCols = [23, 19, 18, 17, 16, 4, 25];
  const expectedLeftRows = [23, 19, 18, 17, 16, 4];
  const expectedLeftCols = [13, 14, 27, 26, 33, 32, 25];

  assert.deepStrictEqual([...MC.RIGHT.rowPins], expectedRightRows);
  assert.deepStrictEqual([...MC.RIGHT.colPins], expectedRightCols);
  assert.deepStrictEqual([...MC.RIGHT.missingKeys], ["R4C0", "R5C5"]);
  assert.deepStrictEqual([...MC.LEFT.rowPins], expectedLeftRows);
  assert.deepStrictEqual([...MC.LEFT.colPins], expectedLeftCols);
  assert.deepStrictEqual([...MC.LEFT.missingKeys], ["R4C5", "R5C0"]);

  // 2. C++-Header firmware/dactyl_right/DactylMatrixConstants.h
  const matrixH = read("firmware/dactyl_right/DactylMatrixConstants.h");
  assert.strictEqual(Number(define(matrixH, "NUM_LAYERS")), 8);
  assert.strictEqual(Number(define(matrixH, "NUM_ROWS")), 6);
  assert.strictEqual(Number(define(matrixH, "NUM_COLS")), 7);

  const parsePinMacro = (src, macro) => {
    const m = src.match(new RegExp(`#define\\s+${macro}\\s+\\{([^}]*)\\}`));
    assert.ok(m, `#define ${macro} fehlt in Header`);
    return m[1].split(",").map(v => Number(v.trim()));
  };
  assert.deepStrictEqual(parsePinMacro(matrixH, "ROW_PINS_RIGHT"), expectedRightRows);
  assert.deepStrictEqual(parsePinMacro(matrixH, "COL_PINS_RIGHT"), expectedRightCols);
  assert.deepStrictEqual(parsePinMacro(matrixH, "ROW_PINS_LEFT"), expectedLeftRows);
  assert.deepStrictEqual(parsePinMacro(matrixH, "COL_PINS_LEFT"), expectedLeftCols);

  // Combos in DactylMatrixConstants.h
  assert.strictEqual(Number(define(matrixH, "RIGHT_CONFIG_COMBO_R1")), 0);
  assert.strictEqual(Number(define(matrixH, "RIGHT_CONFIG_COMBO_C1")), 0);
  assert.strictEqual(Number(define(matrixH, "RIGHT_CONFIG_COMBO_R2")), 4);
  assert.strictEqual(Number(define(matrixH, "RIGHT_CONFIG_COMBO_C2")), 5);
  assert.strictEqual(Number(define(matrixH, "LEFT_CONFIG_COMBO_R1")), 0);
  assert.strictEqual(Number(define(matrixH, "LEFT_CONFIG_COMBO_C1")), 5);
  assert.strictEqual(Number(define(matrixH, "LEFT_CONFIG_COMBO_R2")), 4);
  assert.strictEqual(Number(define(matrixH, "LEFT_CONFIG_COMBO_C2")), 0);

  // 3. Firmware-Quellen binden DactylMatrixConstants.h ein
  const commonH = read("firmware/dactyl_right/DactylCommon.h");
  assert.match(commonH, /#include\s+["<]DactylMatrixConstants\.h[">]/, "DactylCommon.h muss DactylMatrixConstants.h einbinden");
  assert.match(rightIno, /ROW_PINS_RIGHT/, "dactyl_right.ino muss ROW_PINS_RIGHT nutzen");
  assert.match(rightIno, /COL_PINS_RIGHT/, "dactyl_right.ino muss COL_PINS_RIGHT nutzen");
  assert.match(leftLogic, /DactylMatrixConstants\.h/, "DactylLeftLogic.h muss DactylMatrixConstants.h einbinden");

  // 4. server.py bezieht Dimensionen, APP_MODULES und fehlende Tasten aus matrix-constants.js
  const serverPy = readServerSources();
  assert.match(serverPy, /"matrix-constants"/, "server.py APP_MODULES muss matrix-constants enthalten");
  assert.match(serverPy, /matrix-constants\.js/, "server.py muss js/matrix-constants.js parsen oder laden");

  // 5. js/side-profiles.js importiert js/matrix-constants.js; app.js erreicht beide über import
  const reachable = reachableModules(readRaw);
  assert.ok(reachable.has("js/matrix-constants.js") && reachable.has("js/side-profiles.js"), "app.js muss beide Module über import erreichen");
  assert.match(readRaw("js/side-profiles.js"), /from "\.\/matrix-constants\.js"/, "js/side-profiles.js muss js/matrix-constants.js importieren");

  // 6. Seitenprofile js/side-right.js und js/side-left.js nutzen die gemeinsamen Konstanten
  const sideRightJs = read("js/side-right.js");
  const sideLeftJs = read("js/side-left.js");
  assert.match(sideRightJs, /DACTYL_MATRIX_CONSTANTS/, "js/side-right.js muss DACTYL_MATRIX_CONSTANTS nutzen");
  assert.match(sideLeftJs, /DACTYL_MATRIX_CONSTANTS/, "js/side-left.js muss DACTYL_MATRIX_CONSTANTS nutzen");
});

test("dactyl_right.ino meldet nur einen Tastendruck an die linke Hälfte (MASTER_PRESS)", () => {
  const ino = read("firmware/dactyl_right/dactyl_right.ino");
  assert.match(ino, /if \(isPressed\) sendSplitMasterPress\(\);/, "MASTER_PRESS nur beim Druck, nicht beim Loslassen");
  assert.equal((ino.match(/sendSplitMasterPress\(\)/g) || []).length, 2, "Definition und genau ein Aufruf");
});

test("enterStandby() beider Hälften ruft numWordReset() (zentraler Rücksetzpfad von Num Word)", () => {
  for (const name of ["firmware/dactyl_right/dactyl_right.ino", "firmware/dactyl_left/dactyl_left.ino"]) {
    const ino = read(name);
    const body = ino.slice(ino.indexOf("void enterStandby() {"), ino.indexOf("void enterDeepSleep() {"));
    assert.match(body, /numWordReset\(\);/, `${name}: enterStandby() muss numWordReset() rufen`);
  }
});

const MAX_MODULE_LINES = 1500;
// Zeilen einer Datei: ein fehlender Zeilenumbruch am Ende zählt die letzte Zeile mit
const countLines = text => text.split("\n").length - (text.endsWith("\n") ? 1 : 0);

test("Kein Modul in js/ hat mehr als 1500 Zeilen (configModelSplit: jede Domäne in einem eigenen Modul)", () => {
  const jsDir = path.join(root, "js");
  const tooLong = fs.readdirSync(jsDir).filter(n => n.endsWith(".js"))
    .map(n => ({ n, lines: countLines(readRaw("js/" + n)) }))
    .filter(m => m.lines > MAX_MODULE_LINES)
    .map(m => `js/${m.n}: ${m.lines} Zeilen`);
  assert.deepStrictEqual(tooLong, [], `Module über ${MAX_MODULE_LINES} Zeilen: teile sie nach Domäne (siehe FEATURES.md, "Split of the config model")`);
});

test("Kein Modul in js/ importiert dieselbe Quelle in zwei Zeilen", () => {
  const dups = [];
  for (const n of [...fs.readdirSync(path.join(root, "js")).map(x => "js/" + x), "app.js"].filter(x => x.endsWith(".js"))) {
    const seen = new Set();
    for (const m of readRaw(n).matchAll(/^import (?:\{[^}]*\}|\* as \w+) from "([^"]+)";/gm)) {
      if (seen.has(m[1])) dups.push(`${n}: ${m[1]}`);
      seen.add(m[1]);
    }
  }
  assert.deepStrictEqual(dups, []);
});

test("Dokumentation und Kommentare nennen für eine Funktion das Modul, das sie exportiert", () => {
  const owner = {};
  for (const n of fs.readdirSync(path.join(root, "js")).filter(x => x.endsWith(".js"))) {
    for (const m of readRaw("js/" + n).matchAll(/^(?:export )?(?:async )?(?:function|const) (\w+)/gm)) (owner[m[1]] = owner[m[1]] || []).push("js/" + n);
  }
  const wrong = [];
  const files = ["FEATURES.md", "AGENTS.md", "ROADMAP.md", "tests/test_app_logic.js", ...fs.readdirSync(path.join(root, "js")).map(x => "js/" + x)];
  for (const f of files) {
    const text = readRaw(f);
    for (const m of text.matchAll(/`?\b(\w+)(?:\([^`()]*\))?`? (?:in|from) `(js\/[\w-]+\.js)`|\(`?(\w+)`?, `?(js\/[\w-]+\.js)`?\)/g)) {
      const name = m[1] || m[3], file = m[2] || m[4];
      if (owner[name] && !owner[name].includes(file)) wrong.push(`${f}: ${name} steht in ${owner[name].join(", ")}, nicht in ${file}`);
    }
  }
  assert.deepStrictEqual(wrong, []);
});

runAll().catch((err) => {
  console.error(err);
  process.exit(1);
});
