// Prüft die Einzelinstanz-Sperre von main.js mit einem Mock des Moduls "electron".
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const Module = require('module');

const MAIN = path.join(__dirname, '..', 'main.js');
const tmpHome = fs.mkdtempSync(path.join(os.tmpdir(), 'dactyl-main-test-'));
process.env.HOME = tmpHome;

function loadMain(lockResult) {
  const state = { quitCalls: 0, windows: [], handlers: {}, whenReadyCalls: 0, lockCalls: 0 };
  class FakeWindow {
    constructor() {
      this.calls = [];
      this.handlers = {};
      this.minimized = false;
      this.webContents = { on() {}, setWindowOpenHandler() {}, session: fakeSession, getURL: () => '' };
      state.windows.push(this);
    }
    on(name, fn) { this.handlers[name] = fn; }
    loadURL() {}
    isMinimized() { return this.minimized; }
    restore() { this.calls.push('restore'); this.minimized = false; }
    show() { this.calls.push('show'); }
    focus() { this.calls.push('focus'); }
  }
  const fakeSession = {
    on() {}, setPermissionCheckHandler() {}, setDevicePermissionHandler() {}, setPermissionRequestHandler() {}
  };
  const electron = {
    app: {
      commandLine: { appendSwitch() {} },
      getPath: () => tmpHome,
      requestSingleInstanceLock() { state.lockCalls++; return lockResult; },
      quit() { state.quitCalls++; },
      on(name, fn) { state.handlers[name] = fn; },
      whenReady() { state.whenReadyCalls++; return Promise.resolve(); }
    },
    BrowserWindow: FakeWindow,
    session: fakeSession
  };
  // Ein laufender Server antwortet auf /api/status: main.js startet kein python3 und öffnet das Fenster
  const fakeHttp = {
    get(url, opts, cb) {
      const handlers = {};
      const res = {
        statusCode: 200,
        setEncoding() {},
        on(name, fn) { handlers[name] = fn; return res; }
      };
      setImmediate(() => {
        cb(res);
        handlers.data(JSON.stringify({ app: 'dactyl-configurator' }));
        handlers.end();
      });
      return { on() { return this; }, destroy() {} };
    }
  };
  state.ready = () => new Promise((resolve) => {
    const check = () => (state.windows.length ? resolve() : setTimeout(check, 5));
    check();
  });
  const origLoad = Module._load;
  Module._load = function (request, ...rest) {
    if (request === 'electron') return electron;
    if (request === 'http') return fakeHttp;
    return origLoad.call(this, request, ...rest);
  };
  try {
    delete require.cache[MAIN];
    require(MAIN);
  } finally {
    Module._load = origLoad;
  }
  return state;
}

process.on('exit', () => fs.rmSync(tmpHome, { recursive: true, force: true }));

// Ohne Sperre: sofort beenden, kein Fenster, kein Server-Start, kein Handler
{
  const state = loadMain(false);
  assert.strictEqual(state.lockCalls, 1, 'requestSingleInstanceLock wird einmal aufgerufen');
  assert.strictEqual(state.quitCalls, 1, 'zweiter Start ruft app.quit() auf');
  assert.strictEqual(state.windows.length, 0, 'zweiter Start erzeugt kein Fenster');
  assert.strictEqual(state.whenReadyCalls, 0, 'zweiter Start startet keinen Server');
  assert.strictEqual(state.handlers['second-instance'], undefined);
}

// Mit Sperre: kein Quit, second-instance fokussiert das vorhandene Fenster
(async () => {
  const state = loadMain(true);
  assert.strictEqual(state.quitCalls, 0, 'erster Start beendet sich nicht');
  assert.strictEqual(state.whenReadyCalls, 1, 'erster Start startet normal');
  assert.strictEqual(typeof state.handlers['second-instance'], 'function');
  // Vor dem ersten Fenster: kein Fehler
  state.handlers['second-instance']();
  assert.strictEqual(state.windows.length, 0);

  await state.ready();
  const win = state.windows[0];
  assert.strictEqual(state.windows.length, 1, 'bestehender Server wird weiterverwendet, ein Fenster');
  state.handlers['second-instance']();
  assert.deepStrictEqual(win.calls, ['show', 'focus']);
  win.minimized = true;
  state.handlers['second-instance']();
  assert.deepStrictEqual(win.calls.slice(2), ['restore', 'show', 'focus'], 'minimiertes Fenster wird zuerst wiederhergestellt');
  assert.strictEqual(state.windows.length, 1, 'second-instance erzeugt kein zweites Fenster');

  // Nach dem Schließen des Fensters (mainWindow = null) bleibt second-instance ohne Wirkung und ohne Fehler
  win.handlers.closed();
  const callsBefore = win.calls.length;
  state.handlers['second-instance']();
  assert.strictEqual(win.calls.length, callsBefore, 'geschlossenes Fenster wird nicht mehr angesprochen');

  console.log('test_main_single_instance: ok');
})().catch((e) => { console.error(e); process.exitCode = 1; })
  .finally(() => fs.rmSync(tmpHome, { recursive: true, force: true }));
