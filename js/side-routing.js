// =============================================================================
// Zuordnung von Befehlen und Bestätigungen zur Tastaturhälfte
// =============================================================================
// Reine Funktionen ohne DOM und ohne Verbindungsobjekte. app.js übergibt den Verbindungszustand als
// { bleUp, bleSide, serialUp, serialSide }. Getestet in tests/test_side_profiles.js.
(function (root) {
  "use strict";

  const NUM_LAYERS = 8;

  // Hälfte der aktiven Verbindung (BLE bevorzugt), null ohne Verbindung oder bei unbekannter USB-Hälfte
  function connectedSide(conn) {
    if (conn.bleUp) return conn.bleSide || null;
    if (conn.serialUp) return conn.serialSide || null;
    return null;
  }

  // Weg für einen Befehl an side: "ble", "usb" oder null (keine Verbindung zu dieser Hälfte)
  function routeCommand(side, conn) {
    if (!side) return null;
    if (conn.bleUp && conn.bleSide === side) return "ble";
    if (conn.serialUp && conn.serialSide === side) return "usb";
    return null;
  }

  // Welche wartenden Bestätigungen ein Trennen von USB verwirft. Ohne BLE: alle der USB-Hälfte (alle, wenn die
  // Hälfte noch unbekannt ist). Mit BLE: nur die einer anderen Hälfte; ein laufender BLE-Sync bleibt unberührt.
  // Rückgabe: { reject: false } oder { reject: true, side }
  function usbDisconnectAckScope(conn) {
    if (!conn.bleUp) return { reject: true, side: conn.serialSide || null };
    if (conn.serialSide && conn.serialSide !== conn.bleSide) return { reject: true, side: conn.serialSide };
    return { reject: false };
  }

  // Wartende Firmware-Bestätigungen ("OK <CMD>" / "ERR ... <CMD>"). Jeder Eintrag trägt die Hälfte, von der die
  // Antwort kommen muss (null = jede). timers ersetzt setTimeout/clearTimeout in Tests.
  function createAckRegistry(timers) {
    const t = timers || { set: (fn, ms) => setTimeout(fn, ms), clear: id => clearTimeout(id) };
    const pending = [];

    // Löst mit true (OK), false (ERR oder verworfen) oder null (Timeout) auf.
    // unknownOk: "ERR UNKNOWN <cmd>" (Firmware kennt den Befehl nicht) löst mit "unknown" statt false auf.
    // unknownOk "args": auch "ERR ARGS <cmd>" (Firmware kennt den Wert nicht, z. B. einen neuen Auto-Shift-Modus) löst so auf.
    function wait(okPrefix, timeoutMs = 2500, side = null, unknownOk = false) {
      return new Promise((resolve) => {
        const entry = { okPrefix, resolve, timer: null, side, unknownOk };
        entry.timer = t.set(() => {
          const i = pending.indexOf(entry);
          if (i !== -1) pending.splice(i, 1);
          resolve(null);
        }, timeoutMs);
        pending.push(entry);
      });
    }

    // Ordnet eine Zeile der ältesten passenden Bestätigung zu. side = Hälfte der Zeile (null = unbekannt)
    function resolveLine(line, side = null) {
      if (!line.startsWith("OK ") && !line.startsWith("ERR ")) return;
      const isOk = line.startsWith("OK ");
      for (let i = 0; i < pending.length; i++) {
        const entry = pending[i];
        // Eine Antwort der anderen Hälfte (BLE und USB gleichzeitig) bestätigt keinen Befehl dieser Hälfte
        if (side && entry.side && entry.side !== side) continue;
        // OK <CMD> ... bzw. ERR <GRUND> <CMD>... (ERR BUSY/ARGS/NVS/UNKNOWN enthalten den Befehlsnamen)
        const matches = isOk ? line.startsWith(`OK ${entry.okPrefix}`) : line.includes(entry.okPrefix);
        if (matches) {
          t.clear(entry.timer);
          pending.splice(i, 1);
          const unknownLine = line.startsWith("ERR UNKNOWN ") || (entry.unknownOk === "args" && line.startsWith("ERR ARGS "));
          entry.resolve(isOk ? true : (entry.unknownOk && unknownLine ? "unknown" : false));
          return;
        }
      }
    }

    // Verwirft wartende Bestätigungen; mit side nur die dieser Hälfte (und die ohne Hälfte)
    function reject(reason, side = null) {
      for (let i = pending.length - 1; i >= 0; i--) {
        const entry = pending[i];
        if (side && entry.side && entry.side !== side) continue;
        pending.splice(i, 1);
        t.clear(entry.timer);
        console.warn("Bestätigung verworfen:", entry.okPrefix, reason);
        entry.resolve(false);
      }
    }

    return { wait, resolveLine, reject, size: () => pending.length };
  }

  // Wiederholt action alle intervalMs, bis done() true liefert oder timeoutMs vergangen sind (erster Versuch
  // sofort). Für GET_INFO nach dem Öffnen des USB-Ports: das Öffnen startet das Board neu, die erste Anfrage
  // geht dann verloren. Rückgabe: Funktion zum Abbrechen.
  function retryUntil(done, action, intervalMs, timeoutMs, timers) {
    const t = timers || { set: (fn, ms) => setTimeout(fn, ms), clear: id => clearTimeout(id) };
    let elapsed = 0;
    let timer = null;
    let stopped = false;
    const step = () => {
      if (stopped || done() || elapsed > timeoutMs) return;
      action();
      elapsed += intervalMs;
      timer = t.set(step, intervalMs);
    };
    step();
    return () => {
      stopped = true;
      if (timer !== null) t.clear(timer);
    };
  }

  // SPLIT_KEY-Zeile des Masters: Matrix-Ereignis der Sender-Hälfte, per ESP-NOW empfangen.
  // Nur eine Zeile vom Master zählt. Rückgabe { side, r, c, pressed, layer } oder null.
  function parseSplitKeyLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string" || !line.startsWith("SPLIT_KEY:")) return null;
    if (lineSide !== D.getMasterSide()) return null;
    const side = D.getSplitSenderSide();
    if (!side) return null;
    let evt;
    try {
      evt = JSON.parse(line.substring(10));
    } catch (_) {
      return null;
    }
    if (!evt || typeof evt !== "object") return null;
    const { r, c, layer } = evt;
    if (!D.isWiredSwitch(D.SIDE_PROFILES[side], r, c)) return null;
    if (!Number.isInteger(layer) || layer < 0 || layer >= NUM_LAYERS) return null;
    if (evt.pressed !== 0 && evt.pressed !== 1) return null;
    return { side, r, c, pressed: evt.pressed === 1, layer };
  }

  // SPLIT_KEY-Releases werden nicht wiederholt und können verloren gehen. Eine gedrückte Taste ohne Release
  // gilt nach staleMs als losgelassen (onStale), damit Live-Monitor und Combo-Anzeige nicht hängen bleiben.
  // Eine länger gehaltene Taste verliert dann nur ihre Hervorhebung. timers ersetzt setTimeout in Tests.
  const SPLIT_KEY_STALE_MS = 5000;
  function createSplitKeyTracker(onStale, staleMs = SPLIT_KEY_STALE_MS, timers) {
    const t = timers || { set: (fn, ms) => setTimeout(fn, ms), clear: id => clearTimeout(id) };
    const held = new Map();
    function release(id) {
      if (!held.has(id)) return false;
      t.clear(held.get(id));
      held.delete(id);
      return true;
    }
    function press(id) {
      release(id);
      held.set(id, t.set(() => {
        held.delete(id);
        onStale(id);
      }, staleMs));
    }
    return { press, release, size: () => held.size };
  }

  // Firmwarestand: DEVICE_INFO.fw (DACTYL_FW_VERSION in DactylVersion.h) jeder Hälfte. Der Master meldet
  // den Stand der Sender-Hälfte in DEVICE_INFO.left_fw und als SPLIT_FW-Zeile auf USB (splitLeftFwStatus):
  // > 0 = Stand, 0 = unbekannt (kein Link), -1 = Sender-Firmware ohne Versionsmeldung.
  // Gespeicherter Wert je Hälfte: null = unbekannt, 0 = Firmware vor dem Feld "fw", sonst der Stand.
  const isFwVersion = v => Number.isInteger(v) && v > 0 && v <= 0xFFFF;
  // Stand der Sender-Hälfte aus Sicht des Masters; null = kein Link (unbekannt), undefined = ungültiger Wert
  function senderFwFromMaster(v) {
    if (isFwVersion(v)) return v;
    if (v === -1) return 0;
    return v === 0 ? null : undefined;
  }

  // SPLIT_FW-Zeile des Masters. Rückgabe: Stand der Sender-Hälfte (wie senderFwFromMaster) oder undefined
  function parseSplitFwLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string" || !line.startsWith("SPLIT_FW:")) return undefined;
    if (lineSide !== D.getMasterSide() || !D.getSplitSenderSide()) return undefined;
    try {
      const evt = JSON.parse(line.substring(9));
      return evt && typeof evt === "object" ? senderFwFromMaster(evt.fw) : undefined;
    } catch (_) {
      return undefined;
    }
  }

  function createFirmwareVersions() {
    const D = root.Dactyl;
    const versions = {};
    // Hälften, deren Stand nur der Master gemeldet hat (left_fw, SPLIT_FW)
    const fromMaster = new Set();
    for (const id of D.SIDE_IDS) versions[id] = null;
    // DEVICE_INFO einer Hälfte: eigener Stand und, vom Master, der Stand der Sender-Hälfte
    function noteDeviceInfo(side, info) {
      if (!Object.prototype.hasOwnProperty.call(versions, side) || !info || typeof info !== "object") return;
      versions[side] = isFwVersion(info.fw) ? info.fw : 0;
      fromMaster.delete(side);
      if (side === D.getMasterSide() && info.left_fw !== undefined) noteSenderFw(senderFwFromMaster(info.left_fw));
    }
    // Kein Link (null): ein vom Master gemeldeter Stand gilt nicht mehr, die Hälfte kann inzwischen neu
    // geflasht sein. Ein Stand, den die Hälfte selbst gemeldet hat, bleibt.
    function noteSenderFw(fw) {
      const sender = D.getSplitSenderSide();
      if (!sender || fw === undefined) return;
      if (fw === null) {
        if (fromMaster.has(sender)) {
          versions[sender] = null;
          fromMaster.delete(sender);
        }
        return;
      }
      versions[sender] = fw;
      fromMaster.add(sender);
    }
    // Abweichung, sobald beide Stände bekannt sind; zwei Hälften ohne Feld "fw" gelten als gleich
    function status() {
      const known = D.SIDE_IDS.filter(id => versions[id] !== null);
      const mismatch = known.length === D.SIDE_IDS.length && new Set(known.map(id => versions[id])).size > 1;
      return { mismatch, versions: { ...versions } };
    }
    // Nach dem Flashen einer Hälfte gilt ihr alter Stand nicht mehr, bis sie sich wieder meldet
    function forget(side) {
      if (Object.prototype.hasOwnProperty.call(versions, side)) versions[side] = null;
      fromMaster.delete(side);
    }
    return { noteDeviceInfo, noteSenderFw, forget, status };
  }

  // Link zur Sender-Hälfte aus Sicht des Masters: SPLIT_LINK-Zeile (USB) und DEVICE_INFO.left_link.
  // Felder: up (0|1), ms (Zeit seit dem letzten Wechsel), ever (0|1, je ein Paket seit dem Start des Masters),
  // losses, rx_dropped, key_dropped (Zähler seit dem Start des Masters), rssi und rssi_min (dBm, null ohne Paket;
  // fehlen bei älterer Firmware). Ein ungültiger Wert verwirft die Zeile wie jedes andere Feld.
  const isDbm = v => Number.isInteger(v) && v >= -127 && v <= 0;
  const isCount = v => Number.isInteger(v) && v >= 0 && v <= 0xFFFFFFFF;
  const isFlag = v => v === 0 || v === 1;
  function sanitizeSplitLink(raw) {
    if (!raw || typeof raw !== "object") return undefined;
    if (!isFlag(raw.up) || !isFlag(raw.ever) || !isCount(raw.ms) || !isCount(raw.losses) ||
        !isCount(raw.rx_dropped) || !isCount(raw.key_dropped)) return undefined;
    const hasRssi = raw.rssi !== undefined || raw.rssi_min !== undefined;
    if (hasRssi && !((raw.rssi === null && raw.rssi_min === null) || (isDbm(raw.rssi) && isDbm(raw.rssi_min)))) return undefined;
    return {
      up: raw.up === 1, ever: raw.ever === 1, ms: raw.ms,
      losses: raw.losses, rxDropped: raw.rx_dropped, keyDropped: raw.key_dropped,
      rssi: hasRssi ? raw.rssi : null, rssiMin: hasRssi ? raw.rssi_min : null
    };
  }

  // SPLIT_LINK-Zeile des Masters. Rückgabe: bereinigter Link-Stand oder undefined
  function parseSplitLinkLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string" || !line.startsWith("SPLIT_LINK:")) return undefined;
    if (lineSide !== D.getMasterSide() || !D.getSplitSenderSide()) return undefined;
    try {
      return sanitizeSplitLink(JSON.parse(line.substring(11)));
    } catch (_) {
      return undefined;
    }
  }

  // Link-Stand mit dem Empfangszeitpunkt: since (Date-ms) = Empfang - ms. Nur der Master kennt den Link.
  function createSplitLinkStatus(now = Date.now) {
    const D = root.Dactyl;
    let state = null;
    function note(link) {
      if (!link) return;
      state = { ...link, since: link.ever ? now() - link.ms : null };
    }
    function noteDeviceInfo(side, info) {
      if (side !== D.getMasterSide() || !info || typeof info !== "object" || info.left_link === undefined) return;
      // null: der Master empfängt gerade nicht (Config Mode, ESP-NOW nicht gestartet): kein Stand anzeigen
      if (info.left_link === null) forget();
      else note(sanitizeSplitLink(info.left_link));
    }
    function forget() {
      state = null;
    }
    // null = unbekannt (kein Master verbunden oder Firmware ohne left_link)
    function status() {
      return state ? { ...state } : null;
    }
    return { note, noteDeviceInfo, forget, status };
  }

  // LED-Zustand des Hosts: {"num":0|1,"caps":0|1,"scroll":0|1}. Rückgabe: bereinigte Flags oder undefined.
  function parseHostLeds(raw) {
    if (!raw || typeof raw !== "object") return undefined;
    if (!isFlag(raw.num) || !isFlag(raw.caps) || !isFlag(raw.scroll)) return undefined;
    return { num: raw.num === 1, caps: raw.caps === 1, scroll: raw.scroll === 1 };
  }

  // HOST_LEDS-Zeile; nur der Master hat einen Host
  function parseHostLedsLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string" || !line.startsWith("HOST_LEDS:")) return undefined;
    if (lineSide !== D.getMasterSide()) return undefined;
    try {
      return parseHostLeds(JSON.parse(line.substring(10)));
    } catch (_) {
      return undefined;
    }
  }

  // DM_REC-Zeile ("DM_REC:0" oder "DM_REC:1"): Aufnahmestand des dynamischen Makros; nur der Master hat den Slot.
  // Rückgabe true/false oder undefined bei einer fremden oder ungültigen Zeile.
  function parseDmRecLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string") return undefined;
    const m = /^DM_REC:([01])\s*$/.exec(line);
    if (!m || lineSide !== D.getMasterSide()) return undefined;
    return m[1] === "1";
  }

  const MODE_STATE_KEYS = ["cw", "nw", "sc", "sh", "ka"];
  const MODE_STATE_LABELS = { cw: "Caps Word", nw: "Num Word", sc: "Satzanfang", sh: "Swap Hands", ka: "Keep Awake" };

  // MODE_STATE-Zeile {"cw":0|1,"nw":0|1,"sc":0|1,"sh":0|1,"ka":0|1,"ll":0|1,"lli":0..7,"ld":0..4}: aktive Modi des Masters.
  // ll und lli fehlen in Firmware vor Version 54: dann gilt Layer Lock als aus.
  // ld (Leader-Erfassung) fehlt in älterer Firmware: dann gilt sie als aus.
  // Rückgabe: Flags je Modus oder undefined bei einer fremden oder ungültigen Zeile.
  function parseModeStateLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string" || !line.startsWith("MODE_STATE:")) return undefined;
    if (lineSide !== D.getMasterSide()) return undefined;
    let raw;
    try {
      raw = JSON.parse(line.substring(11));
    } catch (_) {
      return undefined;
    }
    if (!raw || typeof raw !== "object") return undefined;
    const out = {};
    for (const k of MODE_STATE_KEYS) {
      if (!isFlag(raw[k])) return undefined;
      out[k] = raw[k] === 1;
    }
    const llPresent = raw.ll !== undefined || raw.lli !== undefined;
    if (llPresent && (!isFlag(raw.ll) || !Number.isInteger(raw.lli) || raw.lli < 0 || raw.lli > 7)) return undefined;
    if (raw.ll === 1 && raw.lli < 1) return undefined;   // Ebene 0 rastet nie ein
    out.ll = llPresent && raw.ll === 1;
    out.lli = out.ll ? raw.lli : 0;
    if (raw.ld !== undefined && (!Number.isInteger(raw.ld) || raw.ld < 0 || raw.ld > 4)) return undefined;
    out.ld = raw.ld | 0;
    return out;
  }

  // Aktive Modi als Liste {key, label}; null = keine Pill
  function describeModeState(modes) {
    if (!modes) return [];
    const list = MODE_STATE_KEYS.filter(k => modes[k] === true).map(k => ({ key: k, label: MODE_STATE_LABELS[k] }));
    if (modes.ll === true) list.push({ key: "ll", label: `Layer Lock (Ebene ${modes.lli | 0})` });
    if (modes.ld >= 1) list.push({ key: "ld", label: "Leader…" });
    return list;
  }

  // Anzeige: Pill nur bei aktivem Caps Lock
  function describeHostLeds(leds) {
    if (!leds) return { capsOn: false, title: "" };
    const on = [leds.num && "Num Lock", leds.caps && "Caps Lock", leds.scroll && "Scroll Lock"].filter(Boolean);
    return { capsOn: !!leds.caps, title: `LED-Zustand des Mac: ${on.length ? on.join(", ") : "alle aus"}` };
  }

  // BLE_RSSI-Zeile ("BLE_RSSI:-63"): Signalstärke der Mac-Verbindung des Masters in dBm; nur der Master hat einen Host.
  // Rückgabe die ganze Zahl, null für "none" (Verbindung beendet) oder undefined bei einer fremden oder ungültigen Zeile (Bereich -127..20).
  function parseBleRssiLine(line, lineSide) {
    const D = root.Dactyl;
    if (typeof line !== "string" || !line.startsWith("BLE_RSSI:")) return undefined;
    if (lineSide !== D.getMasterSide()) return undefined;
    const text = line.substring(9).trim();
    if (text === "none") return null;   // Verbindung beendet: kein Wert mehr
    if (!/^-?\d{1,3}$/.test(text)) return undefined;
    const dbm = parseInt(text, 10);
    return dbm >= -127 && dbm <= 20 ? dbm : undefined;
  }

  // Anzeige: 0..4 Balken (>= -60 dBm 4, >= -70 3, >= -80 2, >= -90 1, sonst 0); ohne Wert "none"
  function describeBleRssi(dbm) {
    if (!Number.isInteger(dbm)) return { bars: 0, level: "none", text: "Kein Wert", title: "Keine Signalstärke der Mac-Verbindung bekannt. Sie kommt nur über USB vom Master." };
    const bars = dbm >= -60 ? 4 : dbm >= -70 ? 3 : dbm >= -80 ? 2 : dbm >= -90 ? 1 : 0;
    const level = bars >= 3 ? "good" : bars === 2 ? "fair" : "weak";
    return { bars, level, text: `${dbm} dBm`, title: `Signalstärke der Mac-Verbindung: ${dbm} dBm (${bars} von 4 Balken)` };
  }

  // USB schiebt jede Änderung des Links nach (SPLIT_LINK), BLE liefert nur den Schnappschuss von GET_INFO.
  // Der Stand bleibt nur gültig, solange USB zum Master besteht.
  function splitLinkStaysValid(conn) {
    return !!(conn.serialUp && conn.serialSide && conn.serialSide === root.Dactyl.getMasterSide());
  }

  // Unter dieser Signalstärke (dBm, Durchschnitt) färbt sich die Pill gelb: Tastenverluste werden wahrscheinlich
  const SPLIT_RSSI_WEAK_DBM = -80;

  // Anzeige des Links: { state: "up" | "down" | "never", weak, text, title } oder null (nichts anzeigen)
  function describeSplitLink(status, label, formatTime) {
    if (!status) return null;
    const hasRssi = Number.isInteger(status.rssi) && Number.isInteger(status.rssiMin);
    const signal = hasRssi ? `Signal: ${status.rssi} dBm (Durchschnitt), schlechtester Wert: ${status.rssiMin} dBm. ` : "";
    const weak = hasRssi && status.up && status.rssi < SPLIT_RSSI_WEAK_DBM;
    const counters = signal + `Verbindungsabbrüche: ${status.losses}, verworfene Pakete (Empfangspuffer): ${status.rxDropped}, ` +
      `verworfene Tastenmeldungen: ${status.keyDropped} (seit dem Start der rechten Hälfte)`;
    if (status.up) return { state: "up", weak, text: `${label}: verbunden${weak ? " (schwaches Signal)" : ""}`, title: counters };
    if (!status.ever) return { state: "never", weak: false, text: `${label}: nie verbunden`, title: counters };
    return { state: "down", weak: false, text: `${label}: getrennt seit ${formatTime(status.since)}`, title: counters };
  }

  // Diagnose (GET_DIAG): DIAG:{"reset":"<Grund>","uptime_s":n,"heap_free":n,"heap_min":n,"loop_max_us":n[,"sq_max":n,"sq_drop":n[,"tx_fail":n,"tx_retry":n,"tx_ok":n]][,"nvs_used":n,"nvs_free":n]}
  // Reset-Gründe, die keine Störung zeigen (Firmware: resetReasonName in DactylLogic.h)
  const GIT_HASH_RE = /^([0-9a-f]{7,12}(-dirty)?|unknown)$/;
  const NORMAL_RESET_REASONS = ["power_on", "deep_sleep", "software"];
  // Rückgabe: bereinigte Werte oder undefined (kein DIAG, ungültiges JSON, Feld fehlt oder falscher Typ)
  function parseDiagLine(line) {
    if (typeof line !== "string" || !line.startsWith("DIAG:")) return undefined;
    let raw;
    try { raw = JSON.parse(line.substring(5)); } catch (_) { return undefined; }
    if (!raw || typeof raw !== "object") return undefined;
    if (typeof raw.reset !== "string" || !/^[a-z_]{1,24}$/.test(raw.reset)) return undefined;
    if (!isCount(raw.uptime_s) || !isCount(raw.heap_free) || !isCount(raw.heap_min) || !isCount(raw.loop_max_us)) return undefined;
    const out = {
      reset: raw.reset, uptimeS: raw.uptime_s, heapFree: raw.heap_free, heapMin: raw.heap_min, loopMaxUs: raw.loop_max_us,
      abnormal: !NORMAL_RESET_REASONS.includes(raw.reset)
    };
    // Sendewarteschlange (nur die linke Hälfte); ältere Firmware oder der Master senden sie nicht
    if (isCount(raw.sq_max) && isCount(raw.sq_drop)) { out.sqMax = raw.sq_max; out.sqDrop = raw.sq_drop; }
    // Sendeergebnisse (nur die linke Hälfte, Firmware 68); ältere Firmware sendet sie nicht
    if (isCount(raw.tx_fail) && isCount(raw.tx_retry) && isCount(raw.tx_ok)) { out.txFail = raw.tx_fail; out.txRetry = raw.tx_retry; out.txOk = raw.tx_ok; }
    // NVS-Füllstand in Einträgen à 32 Byte (beide Hälften); ältere Firmware sendet ihn nicht
    if (isCount(raw.nvs_used) && isCount(raw.nvs_free)) { out.nvsUsed = raw.nvs_used; out.nvsFree = raw.nvs_free; }
    return out;
  }

  // Warnschwelle vor dem Sync: weniger freie NVS-Einträge als dieser Wert (ein Eintrag = 32 Byte)
  const NVS_FREE_WARN_ENTRIES = 40;
  // Warntext oder null (Füllstand unbekannt oder genug frei)
  function nvsFillWarning(diag, label, threshold = NVS_FREE_WARN_ENTRIES) {
    if (!diag || typeof diag.nvsFree !== "number" || diag.nvsFree >= threshold) return null;
    return `Der NVS-Speicher der ${label} ist vor der Übertragung fast voll (${diag.nvsFree} Einträge frei). Die Übertragung kann mit "ERR NVS" scheitern. ` +
      "Lösche nicht benötigte Makros, Combos oder Tastenpaare.";
  }

  // GIT_INFO:{"githash":"<Kurzhash>[-dirty]"} (GET_INFO, eigene Zeile): Git-Stand der Firmware oder "unknown"; sonst undefined
  function parseGitInfoLine(line) {
    if (typeof line !== "string" || !line.startsWith("GIT_INFO:")) return undefined;
    let raw;
    try { raw = JSON.parse(line.substring(9)); } catch (_) { return undefined; }
    if (!raw || typeof raw.githash !== "string" || !GIT_HASH_RE.test(raw.githash)) return undefined;
    return raw.githash;
  }

  function formatUptime(s) {
    const d = Math.floor(s / 86400), h = Math.floor((s % 86400) / 3600), m = Math.floor((s % 3600) / 60);
    return d > 0 ? `${d} d ${h} h` : h > 0 ? `${h} h ${m} min` : m > 0 ? `${m} min ${s % 60} s` : `${s} s`;
  }

  // Fehlerrate je 100 Sendeversuche: fehlgeschlagene Sendeergebnisse / alle Sendeergebnisse (null ohne Ergebnis).
  // Jede Wiederholung ist ein eigener Versuch; ein Paket, das dreimal scheitert, zählt dreimal.
  function sendFailureRate(diag) {
    const total = diag.txFail + diag.txOk;
    return total > 0 ? Math.round((diag.txFail / total) * 1000) / 10 : null;
  }

  function describeSendFailures(diag) {
    const rate = sendFailureRate(diag);
    return `${diag.txFail} fehlgeschlagen, ${diag.txRetry} wiederholt, ${rate === null ? "noch keine Sendeversuche" : `${String(rate).replace(".", ",")} je 100 Sendeversuche`}`;
  }

  // Anzeigetexte einer Hälfte (Label kommt aus dem Profil)
  function describeDiag(diag) {
    return {
      reset: diag.reset,
      abnormal: diag.abnormal,
      uptime: formatUptime(diag.uptimeS),
      heapFree: `${diag.heapFree} B`,
      heapMin: `${diag.heapMin} B`,
      loopMax: `${diag.loopMaxUs} µs`,
      nvs: typeof diag.nvsUsed === "number" ? `${diag.nvsUsed} belegt, ${diag.nvsFree} frei (Einträge à 32 Byte)` : null,
      sendQueue: typeof diag.sqMax === "number" ? `höchster Füllstand ${diag.sqMax}, verworfen ${diag.sqDrop}` : null,
      sendFailures: typeof diag.txFail === "number" ? describeSendFailures(diag) : null
    };
  }

  // Kopfzeile des Panels: markiert, sobald eine Hälfte einen unerwarteten Reset meldet
  function summarizeDiag(diags) {
    const abnormal = diags.some(d => d && d.abnormal);
    return { abnormal, summary: abnormal ? "Diagnose (unerwarteter Neustart)" : "Diagnose" };
  }

  root.Dactyl = Object.assign(root.Dactyl || {}, {
    parseDiagLine, sendFailureRate, nvsFillWarning, NVS_FREE_WARN_ENTRIES, parseGitInfoLine, describeDiag, summarizeDiag, NORMAL_RESET_REASONS,
    parseSplitFwLine, createFirmwareVersions, parseHostLeds, parseHostLedsLine, parseBleRssiLine, describeBleRssi, parseDmRecLine, parseModeStateLine, describeModeState, describeHostLeds, parseSplitLinkLine, createSplitLinkStatus, describeSplitLink, splitLinkStaysValid,
    parseSplitKeyLine, createSplitKeyTracker, SPLIT_KEY_STALE_MS,
    connectedSide, routeCommand, usbDisconnectAckScope, createAckRegistry, retryUntil
  });
})(typeof window !== "undefined" ? window : globalThis);
