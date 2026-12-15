# AGENTS.md — Developer & Contributor Guide for Dactyl Configurator

## Project Overview

This repository versions the firmware, web-based configurator, macOS desktop app, wiring documentation, and operational tooling for the **Dactyl True-Wireless Split Ergonomic Mechanical Keyboard** (specifically the right-hand master unit).

### Components

1. **Firmware (`firmware/dactyl_right/dactyl_right.ino`):**
   - Target Board: WEMOS LOLIN32 Lite (`esp32:esp32:lolin32-lite`, `ESP32-D0WDQ6-V3`).
   - Core Features: Composite BLE HID Keyboard (own implementation in `DactylBleComposite.h` and `DactylKeycodes.h`; no external `ESP32-BLE-Keyboard` library, which does not build against ESP32 Arduino Core 3.x), custom BLE GATT Configuration Service (`4fafc201-1fb5-459e-8fcc-c5c9c331914b`), persistent Non-Volatile Storage (NVS) via ESP32 `Preferences`, two-stage power management (Standby + Deep Sleep), and real-time USB Serial monitor/command interface (`115200` baud).
   - Split receiver: executes the `SplitHidEvent`s of the left half (ESP-NOW, `DactylSplitHid.h`) on its BLE HID connection; see "Left Half Firmware".
   - Matrix scanning: 6 Rows (`ROW_PINS = {13, 14, 27, 26, 33, 32}`) x 7 Columns (`COL_PINS = {23, 19, 18, 17, 16, 4, 25}`). Hand-wired matrix using 1N4148 diodes (Cathode/black ring to Row wire, Anode to switch pin 1, Columns soldered directly to switch pin 2 on active-low `INPUT_PULLUP`).

2. **Web Configurator (`index.html`, `style.css`, `app.js`, `js/`):**
   - Vanilla JavaScript SPA with zero external runtime dependencies.
   - ES modules with explicit `import` and `export`. `index.html` loads only `app.js` with `<script type="module">`; it imports the other files of `js/` and starts the app on `DOMContentLoaded`. A new module needs an `import` from a module that `app.js` reaches and an entry in `APP_MODULES` (`server_http.py`). Details: `FEATURES.md`, section "ES modules for the web app". Read it only before you change this feature.
   - The shared state lives in `js/state.js`: read the imported name, write only with its setter (`setEditSide(...)`). A file in `js/` never writes a property of `window` or `globalThis` (a test checks it). `js/dactyl.js` is the namespace `Dactyl` of the side modules.
   - Modules: `js/actions.js` (generated from `firmware/dactyl_right/actions.json`: action flags and group helpers; loaded before `js/keycodes.js`), `js/keycodes.js` (keycodes, action codes, key pair and special character helpers), `js/config-model.js` (validation and normalization; no DOM), the DOM-free domain modules `js/config-limits.js`, `js/combo-model.js`, `js/key-model.js`, `js/macro-model.js`, `js/device-lines.js`, `js/timing-advisor.js`, `js/layer-ops.js`, `js/layout-lint.js`, `js/typing-stats.js`, `js/presets.js`, `js/layout-diff.js`, `js/layout-profiles.js`, `js/layer-overview.js`, `js/cheat-sheet.js`, `js/practice.js` and `js/config-io.js` (see `FEATURES.md`, section "Split of the config model"; no module in `js/` has more than 1500 lines, a test checks it), `js/editor.js` (layer tools, keycode selects and search, matrix, inspector) with `js/layer-overview-ui.js`, `js/combos-table-ui.js` and `js/on-screen-picker-ui.js`, `js/key-pairs-ui.js`, `js/key-overrides-ui.js` (card for key overrides, master only), `js/macros-ui.js` (macro list and step editor), `js/layout-profiles-ui.js` (dialog "Profile": save, load and delete named layouts of the edited half, load automatic backups and restore NVS backups; layout loading is a snapshot pending change with the flags `pairs` and `macros`, like an import), `js/flash-log.js` (NDJSON reader and live dialog of the flash output), `js/editor-events.js` (event listeners, combo deletion, flash), `js/ble.js`, `js/serial.js` (incl. `handleSerialLine`), `js/live-monitor.js`, `js/heatmap.js`, `js/matrix-test.js`, `js/diagnostics-ui.js` (matrix test "Löttester" in the diagnostics panel: `TEST_MATRIX 1|0`, `MATRIX_RAW` grid), `js/layout-lint-ui.js` (layout check list, diff dialog and flash log warnings; the check itself is `lintLayouts` in `js/layout-lint.js`), `js/keyboard-hooks.js`, `js/config-sync.js` (`writeConfigToESP32`, `readConfigFromESP32`). `app.js` keeps the global state, the initialization, the config mode indicator, pending changes and the server save.
   - Real-time communication via Web Bluetooth API (`navigator.bluetooth`, including modern `getDevices()` + `watchAdvertisements()` auto-sync) and Web Serial API (`navigator.serial`).
   - Dynamic 8-layer editor (Layer 0 Base to Layer 7 Custom), layer renaming, staged offline configuration (`markPendingSync`), One-Shot Auto-Sync on hardware combo (`R4C5 + R0C0`), Config Mode status indicator (`#configModeStatusPill`), and visual keypress feedback filtered by the active hardware layer.

3. **Desktop Application (`Dactyl Configurator.app`):**
   - Native macOS app launcher in the project directory (`Dactyl Configurator.app/Contents/MacOS/Dactyl Configurator`) and `~/Applications/`. The installed Electron bundle contains `server.py`, the web UI and the firmware sources; see "3a. Rebuild the Desktop App".
   - Automatically checks and starts the local Python backend server (`server.py`) upon launch and opens Chrome in `--app=http://localhost:8088` mode with `--enable-features=WebBluetoothNewPermissionsBackend` and `--enable-experimental-web-platform-features` so `navigator.bluetooth.getDevices()` and `device.watchAdvertisements()` work out-of-the-box.

4. **Local REST Server (`server.py` and `server_*.py`):**
   - `server.py` is the thin entry point and the public interface (`import server`). The logic lives in domain modules next to it: `server_paths.py` (paths, data directory, side paths, atomic file helpers), `server_cpp.py` (key codes, cell helpers, matrix generators), `server_ino.py` (combo, pair, override, leader, macro and settings generators, `.ino` rendering), `server_config.py` (config and profile validation and saving), `server_backups.py` (config and NVS backups), `server_device.py` (serial ports, esptool, `arduino-cli`, flash, OTA build), `server_http.py` (`ConfiguratorHandler`, routing, static allowlist), `server_main.py` (`main`). No `server*.py` file has more than 1000 lines (`ServerModuleLayoutTests` checks it). Details: `FEATURES.md`, section "Split of `server.py`". Read it only before you change this feature.
   - Python HTTP server bound strictly to `127.0.0.1:8088`. The env variable `DACTYL_PORT` (1..65535) changes the port and the `Host`/`Origin` allowlist; only `tests/test_ui_smoke.py` sets it, and `main.js` removes it from the server environment. Every request requires an exact `Host` header (`localhost:8088` / `127.0.0.1:8088`, DNS-rebinding protection); POST requests with a foreign `Origin` are rejected. Static serving is limited to an allowlist (`index.html`, `app.js`, `style.css`, the `js/side-*.js` files, including `js/side-right.js` and `js/side-left.js`, and the app modules in `APP_MODULES`).
   - Configs are validated (each layer at most 6 rows x 7 keys, key cells object or code string, combo coordinates, firmware setting ranges; JSON `null` bodies return HTTP 400) and the `.ino` is rendered in memory before `current_config.json` and `dactyl_right.ino` are written atomically.
   - Ensures Homebrew paths (`/opt/homebrew/bin`, `/usr/local/bin`) are in `PATH` even when launched from macOS Finder/Dock.
   - Serves configurator web assets with no-cache headers.
   - Provides `/api/save_and_flash?side=L|R` to compile C++ defaults into the `.ino` of that half (`dactyl_right.ino` / `dactyl_left.ino`) and flash it via `arduino-cli` (`FIRMWARE_FQBN` with `PartitionScheme=min_spiffs`) at `upload.speed=115200`. The upload port is the `usbserial` port whose board answers `GET_INFO` with the matching `DEVICE_INFO.side`; without a match nothing is compiled or flashed.
   - `/api/save_and_flash` streams NDJSON with `&stream=1`. Details: `FEATURES.md`, section "Flash log stream".
   - Provides `/api/config?side=L|R` to read and write the config of a half: `current_config.json` / `current_config_left.json` (fallback `default_config.json` / `default_config_left.json`). Without `side` the right half applies; another value returns HTTP 400. On the left half, the missing keys `R4C5` / `R5C0` must not carry an action, and combos must not use them.
   - `/api/backups?side=L|R` keeps automatic backups of a half. Details: `FEATURES.md`, section "Automatic backups".
   - `/api/profiles?side=L|R` keeps named layout profiles of a half. Details: `FEATURES.md`, section "Layout profiles".
   - Each flash reads the NVS partition (`0x9000`, 20 KB) before the upload and stores it next to the config backups; `/api/nvs_restore?side=L|R` writes it back. Details: `FEATURES.md`, section "NVS backup during flash".

5. **Wiring Diagrams (`docs/lolin32_lite_wiring.svg`, `docs/lolin32_lite_wiring.png`):**
   - The PNG is a manual render of the SVG (1600 x 1020, for example with headless Chrome `--screenshot`, window size 1600,1020). No test compares them, because file times are unreliable in a checkout. After each SVG change, render the PNG again.
   - Physical Left-Side (Pins 1–13) and Right-Side (Pins 1–13) board pinout and wire color assignment for the WEMOS LOLIN32 Lite.

---

## Physical Pinout & Wire Colors (WEMOS LOLIN32 Lite)

### Left Header Row (Top to Bottom, Pins 1 to 13)
- **Pin 1 (`GND`)**: Ground — ⚫ **Schwarz**.
- **Pin 2 (`3V3`)**: 3.3V Logic Power — 🔴 **Rot**.
- **Pin 3 (`IO0`)** / **Pin 4 (`IO2`)**: Unused (boot-strapping pins).
- **Pin 5 (`IO4` / `GPIO 4`)**: **Col 5** (Spalte 5 ganz rechts — `ß`, `Ü`, `Ä`, `Shift`, `Alt` / `R4C5`) — 🟣 **Lila**.
- **Pin 6 (`IO5`)** / **Pin 7 (`IO12`)**: Unused.
- **Pin 8 (`IO13` / `GPIO 13`)**: **Row 0** (Zahlenreihe ganz oben — `6`, `7`, `8`, `9`, `0`, `ß` / `R0C0`) — 🟡 **Gelb**.
- **Pin 9 (`IO14` / `GPIO 14`)**: **Row 1** (Obere Buchstabenreihe — `Z`, `U`, `I`, `O`, `P`, `Ü`) — 🟠 **Orange**.
- **Pin 10 (`IO15`)**: Unused.
- **Pin 11 (`IO16` / `GPIO 16`)**: **Col 4** (5. Spalte von links — `0`, `P`, `Ö`, `-`, `→`, Thumb `R5C4`) — 🔵 **Blau**.
- **Pin 12 (`IO17` / `GPIO 17`)**: **Col 3** (4. Spalte von links — `9`, `O`, `L`, `.`, `↑`, Thumb `R5C3` 2U) — 🟤 **Braun**.
- **Pin 13 (`IO18` / `GPIO 18`)**: **Col 2** (3. Spalte von links — `8`, `I`, `K`, `,`, `↓`, Thumb `R5C2` 2U) — 🟢 **Grün**.

### Right Header Row (Top to Bottom, Pins 1 to 13)
- **Pin 1 (`IO19` / `GPIO 19`)**: **Col 1** (2. Spalte von links — `7`, `U`, `J`, `M`, `←`, Thumb `R5C1`) — 🟠 **Orange**.
- **Pin 2 (`IO22` / `GPIO 22`)**: Internal onboard blue status LED (unused by matrix).
- **Pin 3 (`IO23` / `GPIO 23`)**: **Col 0** (Spalte ganz links innen — `6`, `Z`, `H`, `N`, Thumb `R5C0`) — 🟡 **Gelb**.
- **Pin 4 (`IO25` / `GPIO 25`)**: **Col 6** (Daumen-Spalte oben links für `R5C6` / `Esc`) — 🔴 **Rot**.
- **Pin 5 (`IO26` / `GPIO 26`)**: **Row 3** (Untere Buchstabenreihe — `N`, `M`, `,`, `.`, `-`, `Shift`) — 🟤 **Braun**.
- **Pin 6 (`IO27` / `GPIO 27`)**: **Row 2** (Home Row Grundreihe — `H`, `J`, `K`, `L`, `Ö`, `Ä`) — 🟢 **Grün**.
- **Pin 7 (`IO32` / `GPIO 32`)**: **Row 5** (Daumen-Cluster — gemeinsame Zeile aller 6 Daumentasten) — 🟣 **Lila**.
- **Pin 8 (`IO33` / `GPIO 33`)**: **Row 4** (Unterste Finger-Reihe — `←`, `↓`, `↑`, `→`, `R4C5`) — 🔵 **Blau**.
- **Pin 9 (`EN`)**: Chip Enable / Reset.
- **Pin 10 (`IO34` / `GPI34`)**: Unused (input-only).
- **Pin 11 (`IO35` / `GPI35`)**: **BAT_SENSE** (12-bit ADC LiPo voltage measurement directly on LiPo `+`) — ⚪ **Grau / Weiß**.
- **Pin 12 (`IO36` / `VP`)** / **Pin 13 (`IO39` / `VN`)**: Unused (input-only).

---

## Hardware Matrix & Key Layout (Right Hand)

### Finger Matrix
- 5 Rows (Rows 0 to 4) x 6 Columns (Cols 0 to 5).
- Row 4 Column 0 (`R4C0`) does physically not exist (rendered as an invisible spacer in the UI).

### Thumb Cluster (6 Physical Keys)
- Dedicated 6-key custom Dactyl Manuform thumb cluster, physically all wired to **Row 5 (`GPIO 32`, Purple Wire)**:
  - `R5C6`: Top-Left (Col 6 = `GPIO 25` Red Wire, Default: `Esc`)
  - `R5C0`: Top-Center above `R5C3` (Col 0 = `GPIO 23`, Default: `Cmd`)
  - `R5C1`: Mid-Left below `R5C6` (Col 1 = `GPIO 19`, Default: `Alt`)
  - `R5C4`: Bottom-Left below `R5C1` (Col 4 = `GPIO 16`, Default: `Tab`)
  - `R5C3`: Mid 2U Tall (Col 3 = `GPIO 17`, Default: `Space`)
  - `R5C2`: Right 2U Tall (Col 2 = `GPIO 18`, Default: `Enter`)
- Note: `R5C5` does not physically exist on the 6-key thumb cluster and must not be rendered in `thumbDefs`.
- In the UI, the thumb cluster is ergonomically positioned **to the left** of the finger cluster for the right hand.

---

## Left Half Firmware (`firmware/dactyl_left/`)

### Architecture
- The left half is a standalone keyboard brain: own 8-layer keymap (tap/hold/double-tap), combos, key pairs, NVS and config mode. It runs the **same** `firmware/dactyl_right/DactylLogic.h` (included via `../dactyl_right/`; `arduino-cli` resolves relative includes). Never copy logic into `dactyl_left.ino`.
- Layer activation spans both halves (`SPLIT_OP_LAYER_STATE`, see "Layer sync"). A combo spans both halves only as a cross-half combo (one key per half, fired by the master); see `FEATURES.md`, section "Cross-half combos".
- The left half has no HID service. `DactylSplitKeyboard` (`firmware/dactyl_left/DactylSplitKeyboard.h`) is its `bleKeyboard`: it offers the methods `DactylLogic.h` calls and queues each call as a `SplitHidEvent` to the master. The master executes it on its BLE HID connection. macOS sees one keyboard.
- `isConnected()` on the left is true only if a send callback succeeded within `SPLIT_LINK_DOWN_MS` (2 s). The left half sends `SPLIT_OP_HEARTBEAT` every second, so the link state stays current without key presses. Like a disconnected Mac, a missing master makes `DactylLogic.h` send nothing, also no releases. The master releases left inputs only after `SPLIT_LINK_TIMEOUT_MS` (3 s); when the link returns inside that gap, `DactylSplitKeyboard::onSendResult` queues `RELEASE_ALL` so no released key stays held.
- Shared headers in `firmware/dactyl_right/`: `DactylCommon.h` (action codes, `KeyCombo`, `KeyPair`), `DactylConfigBleCallbacks.h` + `DactylConfigBle.h` (isolated config-mode BLE server, name from `CONFIG_BLE_NAME`), `DactylSplitHid.h` (protocol; include only this file, the parts are `DactylSplitOps.h`, `DactylSplitAuth.h`, `DactylSplitLink.h`, `DactylSplitArbiter.h` and `DactylSplitRx.h`, each at most 800 lines; see `FEATURES.md`, section "Split of `DactylSplitHid.h`"). `DactylLogic.h` takes `CONFIG_COMBO_R1/C1/R2/C2`, `DEFAULT_DEVICE_NAME` and `CONFIG_BLE_NAME` as overridable macros; the right half uses the defaults.

### Split HID protocol (`DactylSplitHid.h`)
- `SplitHidEvent { uint8_t op; int8_t arg; uint16_t code; }`, 4 bytes, packed, little endian. Left -> master it travels in `SplitWirePacket` (12 bytes: event, counter, SipHash tag; session in `SPLIT_OP_HEARTBEAT`; see `FEATURES.md`, section "Authenticated split packets"). Master -> left stays 4 bytes. ESP-NOW channel 1, encrypted (CCMP, see "ESP-NOW encryption"), left `2E:BC:BB:81:61:B0` -> master `2E:BC:BB:81:61:A6`.
- Ops: `HEARTBEAT`, `KEY_PRESS/RELEASE/WRITE` (code 1..255), `RELEASE_ALL`, `MEDIA_PRESS/RELEASE/WRITE` (16-bit media mask, `MediaKeyReport` low = `[0]`), `MOUSE_PRESS/RELEASE/CLICK` (mask 1..7), `MOUSE_SCROLL` (`arg` != 0), `ACTIVITY` (master -> left only, see "Config mode, NVS, power"), `KEY_EVENT` (diagnostics), `ONE_SHOT_PRESS/RELEASE` (mask 1..255), `CAPS_WORD_TOGGLE` (see "One-Shot Modifiers and Caps Word"), `LAYER_STATE` (both directions, see "Layer sync"), `FW_VERSION` (left -> master, see "Firmware version"), `TAP_PENDING` (left -> master) and `TAP_FLUSH` (master -> left only, see "Double-tap across both halves"), `REPEAT` (left -> master) and `REPEAT_RUN` (master -> left only, see "Repeat the last action"), `HOLD_PENDING` and `HOLD_RESOLVE` (both directions, see "Mod-Tap across both halves"), `MOUSE_MOVE` (left -> master, `arg` = X step, `code` = Y step; see "Mouse movement" in `FEATURES.md`), `SLEEP` (master -> left only, see "Split link status" in `FEATURES.md`), `OSL` (both directions, see "One-shot layer" in `FEATURES.md`), `MOUSE_SPEED` (both directions, see "Mouse precision and turbo keys" in `FEATURES.md`), `KEY_LOCK` (left -> master), `MASTER_PRESS` (master -> left only, see "Retro Tap" in `FEATURES.md`), `SENTENCE_CASE_TOGGLE` (left -> master, see `FEATURES.md`, section "Sentence case"), `CLEAR_STATE` (left -> master, see `FEATURES.md`, section "Clear-state key"), `COMBO_KEY` (left -> master) and `COMBO_CONSUMED` (master -> left only, see `FEATURES.md`, section "Cross-half combos"). Append new ops only; never renumber.
- `parseSplitHidPacket()` checks sender MAC, length (12 bytes), the value range, the tag and the counter (above the last accepted of the session); the 4-byte format is rejected. It also checks the value range of each op; it rejects `ACTIVITY`, `TAP_FLUSH`, `REPEAT_RUN`, `SLEEP`, `MASTER_PRESS` and `COMBO_CONSUMED` (master -> left only). The master runs it in the Wi-Fi task callback and only queues valid events (64-entry SPSC ring, `SplitRxQueue`); `loop()` executes them.
- Details: `FEATURES.md`, section "Split HID protocol". Read it only before you change this feature.
- Keep the arbitration rule: an input is released in the HID report only when neither half holds it (`SplitArbitratedKeyboard`).
- `MOUSE_SCROLL` is never retried. `KEY_EVENT` and `SPLIT_KEY` go only over USB serial, never over BLE (keylogger protection).

### Layer sync (`SPLIT_OP_LAYER_STATE`)
- Details: `FEATURES.md`, section "Layer sync". Read it only before you change this feature.
- Both halves need a firmware with `LAYER_STATE`. Flash both halves.

### Double-tap across both halves (`SPLIT_OP_TAP_PENDING`, `SPLIT_OP_TAP_FLUSH`)
- Details: `FEATURES.md`, section "Double-tap across both halves". Read it only before you change this feature.

### Send queue (`DactylLeftLogic.h`)
- Details: `FEATURES.md`, section "Send queue". Read it only before you change this feature.

### Config mode, NVS, power
- Details: `FEATURES.md`, section "Config mode, NVS, power". Read it only before you change this feature.
- The left half keeps 240 MHz in standby. A `setCpuFrequencyMhz()` change while Wi-Fi runs made every ESP-NOW send fail (hardware finding). Do not add such a change on the left half.

### Firmware version (`DactylVersion.h`)
- Details: `FEATURES.md`, section "Firmware version". Read it only before you change this feature.
- Increase `DACTYL_FW_VERSION` (`firmware/dactyl_right/DactylVersion.h`) with each change to the split protocol, the config commands or the NVS format.

### Firmware diagnostics (`GET_DIAG`)
- Details: `FEATURES.md`, section "Firmware diagnostics". Read it only before you change this feature.
- `GET_DIAG` works over USB serial and in config mode. Over BLE in keyboard mode it returns `ERR`.

### Split link status (`SPLIT_LINK`, `left_link`)
- Details: `FEATURES.md`, section "Split link status". Read it only before you change this feature.

### Wiring (diodes on columns, columns on RTC pins)
- **Diodes are on the columns** (cathode/black ring to the column wire). The scan drives one column `LOW` and reads the rows with `INPUT_PULLUP`. All columns must be RTC GPIOs for the Ext1 wakeup (`test_columns_are_rtc_wakeup_capable`).
- `esp_base_mac_addr_set(LEFT_BASE_MAC)` runs before Wi-Fi/BLE start. Without it, the board uses its eFuse MAC.

| Wire | Left function | GPIO | Board pin |
|---|---|---|---|
| 🟡 Yellow (row) | Row 0 (top) | 23 | Right 3 |
| 🟠 Orange (row) | Row 1 | 19 | Right 1 |
| 🟢 Green (row) | Row 2 | 18 | Left 13 |
| 🟤 Brown (row) | Row 3 | 17 | Left 12 |
| 🔵 Blue (row) | Row 4 | 16 | Left 11 |
| 🟣 Purple (row) | Row 5 (thumbs) | 4 | Left 5 |
| 🟣 Purple (col) | Col 0 (outer left) | 13 | Left 8 |
| 🟤 Brown (col) | Col 1, thumb bottom right | 14 | Left 9 |
| 🟢 Green (col) | Col 2, thumb bottom center | 27 | Right 6 |
| 🟠 Orange (col) | Col 3, thumb far left | 26 | Right 5 |
| 🟡 Yellow (col) | Col 4, thumb center right | 33 | Right 8 |
| 🔴 Red (col) | Col 5 (inner right), thumb top center | 32 | Right 7 |
| 🔵 Blue (col) | Col 6 (thumb only), thumb top right | 25 | Right 4 |
| ⚪ Gray | BAT_SENSE (not used yet) | 35 | Right 11 |

### ESP-NOW encryption (`DactylSplitCrypto.h`)
- Details: `FEATURES.md`, section "ESP-NOW encryption". Read it only before you change this feature.
- `firmware/dactyl_right/DactylSplitKey.h` is local state (in `.gitignore`, mode 0600). Create it with `bash scripts/generate-split-key.sh`. Both halves need the same key.
- Without the key file the build stops with `#error`. After a lost half or a leaked key, generate a new key and flash both halves.

### Build & flash (both halves use `min_spiffs`)
- BLE + ESP-NOW do not fit into the default 1.25 MB app partition (`text section exceeds available space`). Both halves use `PartitionScheme=min_spiffs` (1.875 MB app, NVS offset `0x9000` unchanged, so keymaps and the macOS bond survive the switch). `server.py` (`FIRMWARE_FQBN`) and CI use the same FQBN.
- Flash a half from the repository with `npm run flash -- L`, `npm run flash -- R` or `npm run flash -- both` (a change of the split protocol needs both). Do not call `arduino-cli upload` directly: that path skips the NVS backup.
- `npm run flash` (`scripts/flash.py`) finds the half through `GET_INFO`, compiles the repository sketch, checks the port again, backs up the NVS partition and uploads at 115200 baud. It renders no layout, so the NVS keymap stays. Details: `FEATURES.md`, section "NVS backup during flash".
- The ESP-NOW key is generated before the compile when it is missing (`generate-split-key.sh --if-missing`, see "ESP-NOW encryption").

```bash
npm run flash -- L   # left half
npm run flash -- R   # right half
npm run flash -- both   # left half, then right half
```

### App support for both halves (`js/side-profiles.js`, `js/side-right.js`, `js/side-left.js`, `js/side-state.js`)
- Details: `FEATURES.md`, section "App support for both halves". Read it only before you change this feature.
- Do not add side-specific logic or `"R"`/`"L"` literals to `app.js` or the other app modules. Read the value from the profile, or add a profile field.

---

## Action Codes & Key Mappings

Keys in the matrix use `uint16_t` action codes:

| Code Range | Type | Behavior / Examples |
|---|---|---|
| `0x00` | None / Transparent | Transparent fallback to Layer 0 |
| `0x20` .. `0x7E` | ASCII Characters | Printable keys (`'a'`, `'1'`, `'-'`, `' '`) |
| `0x80` .. `0x87` | Modifiers | `KEY_LEFT_CTRL` (0x80), `KEY_LEFT_SHIFT` (0x81), `KEY_LEFT_ALT` (0x82), `KEY_LEFT_GUI` (0x83), etc. |
| `0xB0` .. `0xEB` | Navigation / System | `KEY_RETURN` (0xB0), `KEY_ESC` (0xB1), `KEY_BACKSPACE` (0xB2), `KEY_TAB` (0xB3), `KEY_DELETE` (0xD4), Arrows (0xD7..0xDA), CapsLock (0xC1), Insert (0xD1), PrtSc (0xCE), Numpad (0xDC..0xEB) |
| `0xEC` | ISO Key (`KEY_NON_US_BACKSLASH`) | HID usage `0x64` between left Shift and Z; `§` / `±` with the macOS layout "U.S." |
| `0xC2` .. `0xCD` | Function Keys F1..F12 | `KEY_F1` (0xC2) to `KEY_F12` (0xCD) |
| `0xF0` .. `0xFB` | Function Keys F13..F24 | `KEY_F13` (0xF0) to `KEY_F24` (0xFB) |
| `0x100` .. `0x107` | Momentary Layer (`MO_0`..`MO_7`) | Activates target layer while held; `MO_0` forces temporary return to Base Layer 0 |
| `0x110` .. `0x117` | Toggle Layer (`TG_0`..`TG_7`) | Toggles layer on/off; `TG_0` clears all toggled layers and resets to Base Layer 0 |
| `0x193` .. `0x19A` | Tap-Toggle Layer (`TT_0`..`TT_7`) | Hold activates the layer like `MO_n`; two quick taps toggle it like `TG_n`; see `FEATURES.md`, section "Tap-Toggle layer keys" |
| `0x118` | Layer +1 Up (`LAYER_UP`) | `ACT_LAYER_UP` (`0x118`) steps +1 to next layer (wrapping `7 -> 0`) |
| `0x119` | Layer -1 Down (`LAYER_DOWN`) | `ACT_LAYER_DOWN` (`0x119`) steps -1 to previous layer (wrapping `0 -> 7`) |
| `0x16A` | Layer Lock (`LAYER_LOCK`) | Locks the highest held `MO_n` layer as a toggle layer; a second press, or a press without a held `MO_n`, releases it; see `FEATURES.md`, section "Layer lock" |
| `0x180` .. `0x187` | One-Shot Layer (`OSL_0`..`OSL_7`) | A tap arms the layer for the next key press of either half; a second tap disarms it, a second tap within the tapping term locks the layer until the next tap; a hold acts like `MO_n`; see `FEATURES.md`, section "One-shot layer" |
| `0x120` .. `0x126` | Media Keys | Play/Pause (0x120), Mute (0x121), Vol+ (0x122), Vol- (0x123), Next (0x124), Prev (0x125), Stop (0x126) |
| `0x128` .. `0x12B` | macOS System Keys | Brightness Up (0x128), Brightness Down (0x129), Mission Control (0x12A), Launchpad (0x12B) via the 24-bit Consumer report; see `FEATURES.md`, section "Consumer report and macOS system keys" |
| `0x127` | Apple Mac Globe / Fn Key | Emits HID Consumer Usage `0x029D` (*AC Next Keyboard Layout Select* / Globe 🌐) |
| `0x130` .. `0x134` | Mouse Actions | Left Click (0x130), Right Click (0x131), Middle Click (0x132), Scroll Up (0x133), Scroll Down (0x134) via Composite BLE HID Report ID 3 |
| `0x139` .. `0x13A` | Wheel Left / Right (`MOUSE_WHEEL_LEFT`, `MOUSE_WHEEL_RIGHT`) | Horizontal scroll with AC Pan in the mouse report; a held wheel key repeats with acceleration; see `FEATURES.md`, section "Horizontal scroll and held wheel keys" |
| `0x135` .. `0x138` | Mouse Movement (`MOUSE_UP`, `MOUSE_DOWN`, `MOUSE_LEFT_MOVE`, `MOUSE_RIGHT_MOVE`) | Held key moves the pointer with growing speed; see `FEATURES.md`, section "Mouse movement"; no combo action, not repeatable |
| `0x13B` .. `0x13C` | Mouse precision (`MOUSE_SLOW`, `MOUSE_FAST`) | Held: caps the pointer and wheel step at 1 (slow) or uses the maximum step from the first tick (fast), on both halves; see `FEATURES.md`, section "Mouse precision and turbo keys"; no combo action, not repeatable |
| `0x140` .. `0x14F` | Key Pair (`PAIR_0`..`PAIR_15`) | Presses two keyboard codes at the same time (e.g. `Alt` + `*` = `°` with the macOS layout "U.S."); index into `userKeyPairs[]` |
| `0x150` .. `0x156` | Umlaut (`UMLAUT_AE`, `UMLAUT_OE`, `UMLAUT_UE`, `UMLAUT_AE_UPPER`, `UMLAUT_OE_UPPER`, `UMLAUT_UE_UPPER`, `UMLAUT_SZ`) | Dead key `Alt` + `u`, then the vowel; `ß` = `Alt` + `s` (macOS layout "U.S.") |
| `0x160` .. `0x167` | One-Shot Modifier (`OSM_LCTRL`, `OSM_LSHIFT`, `OSM_LALT`, `OSM_LGUI`, `OSM_RCTRL`, `OSM_RSHIFT`, `OSM_RALT`, `OSM_RGUI`) | Bit `i` = modifier `KEY_LEFT_CTRL + i`; see "One-Shot Modifiers and Caps Word" |
| `0x168` | Caps Word (`CAPS_WORD`) | Toggles Caps Word; see "One-Shot Modifiers and Caps Word" |
| `0x169` | Repeat (`REPEAT`) | Runs the last resolved action again, also across both halves; see "Repeat the last action" |
| `0x16B` | Alternate Repeat (`ALT_REPEAT`) | Runs the opposite of the last resolved action (`altRepeatAction`), also across both halves; see `FEATURES.md`, section "Alternate repeat" |
| `0x16C` .. `0x16D` | Dynamic Macro (`DM_REC`, `DM_PLAY`) | Records the keys of both halves into one RAM slot on the master and plays it back; see "Dynamic macro" |
| `0x19B` | Dynamic Macro save (`DM_SAVE`) | Copies the slot into macro 0 in the NVS and overwrites a configured macro 0; see "Dynamic macro" |
| `0x16E` | Leader (`LEADER`) | Starts a capture of up to four keys of the same half; a matching sequence from `userLeaderSeqs[]` runs its action (key, key pair or macro), the sequence keys send nothing; see `FEATURES.md`, section "Leader key" |
| `0x16F` | Key Lock (`KEY_LOCK`) | The next key or mouse button press of either half stays held after the release; a second press releases it; layer keys, `KEY_LOCK` and macros are not locked; see `FEATURES.md`, section "Key lock" |
| `0x188` .. `0x18A` | BLE host slot (`HOST_1`..`HOST_3`) | Master only: releases all keys, stores the slot in the NVS and restarts BLE with the static random address of the slot; see `FEATURES.md`, section "BLE host slots" |
| `0x18B` | Swap hands (`SWAP_HANDS`) | Held: mirrors the key lookup of the own half; a tap arms one press; a double-tap locks until the next tap; see `FEATURES.md`, section "Swap hands" |
| `0x18C` | Sentence case (`SENTENCE_CASE`) | Toggles the mode on the master across both halves: the first lowercase letter after `.`, `!` or `?` and `Space` gets Shift; see `FEATURES.md`, section "Sentence case" |
| `0x18D` | Num Word (`NUM_WORD`) | Tap turns on the layer `numWordLayer` (`SET_NUM_WORD_LAYER`, NVS `nw_layer`, `DEVICE_INFO` `nwl`); digits, number symbols, modifiers and layer keys keep it on; the first other key or 5000 ms idle ends it; see `FEATURES.md`, section "Num Word"; no combo action |
| `0x18E` .. `0x18F` | Tapping term tune (`TT_UP`, `TT_DOWN`) | A tap changes `tappingTermMs` of the half by 10 ms (`100..500`, RAM only); both keys held for 1000 ms save it to the NVS; see `FEATURES.md`, section "Tapping term tune keys"; no combo action |
| `0x190` | Keep-awake (`KEEP_AWAKE`) | Master only: a tap toggles a 60 s mouse nudge (+1/-1 pixel) while the BLE link is up; a key press of either half restarts the timer; `RELEASE_ALL`, host loss and standby end it; see `FEATURES.md`, section "Keep-awake key"; no combo action |
| `0x191` | Deep sleep (`DEEP_SLEEP`) | A press outside config mode arms deep sleep of the own half; it starts after all keys of that half are released; the master also sends `SPLIT_OP_SLEEP` to the left half; config mode clears the request; see `FEATURES.md`, section "Deep-sleep key"; no combo action |
| `0x192` | Clear state (`CLEAR_STATE`) | Panic key: stops macros and mouse movement, releases all held keys, clears toggled and locked layers, One-Shot modifiers and layers, Caps Word, Num Word, Sentence Case, Swap Hands, Leader and Keep Awake; the left half sends `SPLIT_OP_CLEAR_STATE`; see `FEATURES.md`, section "Clear-state key"; no combo action |
| `0x170` .. `0x17F` | Macro (`MACRO_0`..`MACRO_15`) | Plays a sequence of tap, down, up and pause steps; index into `userMacros[]`; see "Macros" |

### Action metadata (`actions.json`)
- Details: `FEATURES.md`, section "Action metadata in one source (`actions.json`)". Read it only before you change this feature.
- Each action code from `0x100` has one row in `firmware/dactyl_right/actions.json` (name, code, flags). Run `npm run generate:actions` after a change; never edit `DactylActions.h`, `js/actions.js` or `dactyl_actions.py` by hand. A test in each suite fails when a generated file is stale.
- Use the flag lookups (`actionComboAllowed`, `actionLeaderAborts`, ...) instead of a new long condition.

### Key Pairs (`userKeyPairs`)
- Details: `FEATURES.md`, section "Key Pairs". Read it only before you change this feature.

### Key overrides (`userKeyOverrides`)
- Details: `FEATURES.md`, section "Key overrides". Read it only before you change this feature.
- The list lives only on the master (`DACTYL_KEY_OVERRIDES` in `dactyl_right.ino`). Never add it to `dactyl_left.ino`.

### Macros (`userMacros`)
- Details: `FEATURES.md`, section "Macros". Read it only before you change this feature.
- Codes in `DactylCommon.h` (`ACT_MACRO_BASE`, `MACRO_STEP_*`), `server_cpp.py` (`MACRO_STEP_TYPES`) and `js/keycodes.js` must match; tests compare them.

### macOS layout "U.S." and special characters (`DE_MAC_CHARS`, umlauts)
- Details: `FEATURES.md`, section "macOS layout "U.S." and special characters". Read it only before you change this feature.
- The Mac uses the input source "U.S.". App labels, presets and templates must use US labels.

### One-Shot Modifiers and Caps Word (`DactylOneShot.h`)
- Details: `FEATURES.md`, section "One-Shot Modifiers and Caps Word". Read it only before you change this feature.

### Host LED state (`DactylHostLeds.h`)
- Details: `FEATURES.md`, section "Host LED state and Caps Lock indicator". Read it only before you change this feature.
- `HOST_LEDS:` goes only over USB serial, never over BLE. The left half has no host: it sends no `host_leds` field.

### Repeat the last action (`ACT_REPEAT`)
- Details: `FEATURES.md`, section "Repeat the last action". Read it only before you change this feature.
- Each half runs its own repeat. The master sends `REPEAT_RUN` to the left half only when the left half acted last.
- `ALT_REPEAT` uses the same ops with a flag (`REPEAT` code 4, `REPEAT_RUN` code 2). The half that executes forms the opposite with `altRepeatAction`. Details: `FEATURES.md`, section "Alternate repeat".

### Custom alternate repeat pairs (`userAltRepeats`)
- Details: `FEATURES.md`, section "Custom alternate repeat pairs (`userAltRepeats`)". Read it only before you change this feature.
- Each half has its own list (up to 16 directed pairs). `altRepeatResolve()` checks it before the fixed `altRepeatAction()` table. Codes in `DactylCommon.h` (`MAX_ALT_REPEATS`), `server_cpp.py` and `js/keycodes.js` must match; tests compare them.
- In config mode, a nearby BLE client can store up to 16 pairs per half with `ADD_ALT_REPEAT`. They change what `ALT_REPEAT` sends and are not visible on the key matrix. The 3 min limit and the physical combo stay the only protection.

### Leader key (`DactylLeader.h`)
- Details: `FEATURES.md`, section "Leader key". Read it only before you change this feature.
- Each half has its own list (`userLeaderSeqs`, up to 16 sequences of up to 4 keys) and captures only its own keys. A key of a running capture sends nothing, neither at the press nor at the release. Keep `leaderConsumed` paired with the release.
- Codes in `DactylCommon.h` (`ACT_LEADER`, `MAX_LEADER_SEQS`, `LEADER_MAX_KEYS`, `LeaderSeq`), `server_cpp.py` and `js/keycodes.js` must match; tests compare them.

### BLE host slots (`DactylBleHost.h`)
- Details: `FEATURES.md`, section "BLE host slots". Read it only before you change this feature.
- Slot 1 also uses a static random address: pair each host again once after the update.
- Codes `0x188` .. `0x18A` (`0x170` .. `0x17F` belong to the macros). Never add the action to `dactyl_left.ino`; the left half has no BLE host.

### Key lock (`DactylKeyLock.h`)
- Details: `FEATURES.md`, section "Key lock". Read it only before you change this feature.
- The state lives only on the master (`SplitArbitratedKeyboard::keyLock`). The left half sends `SPLIT_OP_KEY_LOCK` and marks lockable presses with `arg 1`. Only physical key and mouse button presses use `pressLockable` / `mousePressLockable`; never use them for macro, key pair or umlaut output.
- Every path that clears the held state (`releaseAll`, `splitResetForHostLoss`, link timeout, overflow, standby) must clear the locks too. Codes in `DactylCommon.h` (`ACT_KEY_LOCK`), `server*.py` and `js/keycodes.js` must match; tests compare them.

### Dynamic macro (`DactylDynamicMacro.h`)
- Details: `FEATURES.md`, section "Dynamic macro". Read it only before you change this feature.
- The slot lives only on the master and in RAM. It never goes to the NVS automatically and never into `GET_CONFIG` (it can hold a password). Only an explicit `DM_SAVE` press copies it into macro 0 (this overwrites macro 0); `DM_SAVE:{...}` goes only over USB serial. `DM_REC:0|1` goes only over USB serial, never over BLE. Never add the slot to `dactyl_left.ino`.

### Mod-Tap / Layer-Tap (`HOLDMAP`)
- Details: `FEATURES.md`, section "Mod-Tap / Layer-Tap". Read it only before you change this feature.
- Setting `quickTapMs` (0 = off): the same Mod-Tap key pressed within this time after its tap is a held tap (`SET_QUICK_TAP`, NVS `quick_tap`). Another key press clears the window.
- Setting `requirePriorIdleMs` (0 = off): a Mod-Tap key pressed less than this time after the last key press of either half is a tap at once (`SET_PRIOR_IDLE`, NVS `prior_idle`, `DEVICE_INFO` `require_prior_idle_ms`). `MO_n` Layer-Tap and keys with a double-tap action are exempt.
- Setting `retroTap` (0 = off): releasing a held Mod-Tap or Layer-Tap key with no key press of either half in between sends its tap (`SET_RETRO_TAP`, NVS `retro_tap`, `DEVICE_INFO` `rt`). `DEVICE_INFO` uses `pi` for the prior idle time to stay under 512 bytes.
- Setting `chordalHold` (0 = off): a press of a key of the same half resolves an open Mod-Tap key as tap at once (`SET_CHORDAL_HOLD`, NVS `chordal`). The thumb row, `MO_n` Layer-Tap and keys with a double-tap action keep the decision of `holdTapMode`; the other half too.

### Combos per layer (`KeyCombo.layerMask`)
- Details: `FEATURES.md`, section "Combos per layer". Read it only before you change this feature.
- Each combo has a layer mask (default `0xFF`), an optional third key (`r3`, `c3`, `0xFF` = none) and an optional own window (`windowMs`, `0` = `comboTimeoutMs`). `ADD_COMBO` and `COMBO_DATA` carry them as optional last values. NVS key `combos_v2` replaces `combos_data`; the old 8-byte format stays readable. Keep the record size of `combos_v2` (12 bytes). Details: `FEATURES.md`, section "Combos per layer" (own subsections "Three-key combos and own window" and "Cross-half combos"). A cross-half combo (`sideFlags`, `side1`/`side2`) is fired by the master; the NVS blob with one gets version 3.

### Tap-Dance / Double-Tap (`DTAPMAP`)
- Details: `FEATURES.md`, section "Tap-Dance / Double-Tap". Read it only before you change this feature.

### Triple-tap action (`TTAPMAP`)
- Details: `FEATURES.md`, section "Triple-tap action per key". Read it only before you change this feature.
- Write `ttapmap` before `keymap_crc`. The checksum counts it only while `ttapmapStored()` is true.

### Auto Shift (`autoShift`, `autoShiftMs`)
- Details: `FEATURES.md`, section "Auto Shift". Read it only before you change this feature.
- Keys with a hold or double-tap action, modifiers and layer keys never wait for Auto Shift. `DEVICE_INFO` uses the short fields `as` and `at`: the line must stay under 512 bytes.

### Debounce mode (`debounceMode`)
- Setting `debounceMode` (0 = eager, 1 = defer; `SET_DEBOUNCE_MODE`, NVS `debounce_mode`). Both halves debounce through `debounceUpdate()` in `DactylDebounce.h`. `DEVICE_INFO` has no byte reserve: the value `dm` travels in the `AUTO_MOUSE:` line. Details: `FEATURES.md`, section "Eager debounce per key".

### Tapping term per key (`TAPTERMMAP`)
- Details: `FEATURES.md`, section "Mod-Tap / Layer-Tap" (own tapping term). Read it only before you change this feature.
- `0` = the value of the half (`tappingTermMs`). Use `effectiveTapTerm()`; never compare against `tappingTermMs` directly in the hold or double-tap logic. `SET_KT` is RAM only, like `SET_K`.

---

## Wireless Bluetooth Config Mode & Staged One-Shot Auto-Sync

- Config mode uses a static random BLE address, because macOS bonds to the public address. `exitConfigMode()` restarts the board.
- Every change goes through `markPendingSync`; the app then sends the full configuration (`requestLiveSync`, `js/config-sync.js`). Never send a single `SET_KEY`, `SET_NAME` or `SET_*` setting command for a live edit: the full sync keeps the device equal to the app.
- Details: `FEATURES.md`, section "Configuration and Sync". Read it only before you change this feature.

---

## Roadmap and Features (`ROADMAP.md`, `FEATURES.md`)

- `ROADMAP.md` lists only open work, in priority bands. Each entry has a `Rank` line with the model, the scores and the effort. Follow the rules at the top of `ROADMAP.md` and "Rules for ranking".
- Rate each new idea and insert it at its rank. Do not append it at the end. Mark an unrated entry with `Estimate`.
- The pull request that completes an entry removes it from `ROADMAP.md` and adds or updates the section in `FEATURES.md`.
- `FEATURES.md` holds the behavior and the details of the implemented features. Read only the section of the feature that you change. Do not load the whole file.
- When you implement or change a feature, update its section in `FEATURES.md`. Keep only short invariants and pointers in this file.

## Code Review Rule: LOW Findings

- Fix each finding from a code review in the current work, `LOW` included. Add a regression test for each fix, and check that the test fails without the fix.
- Verify each finding against the code before you change it. Reject a finding with a short technical reason if the code does not confirm it.
- Do not record open findings in `ROADMAP.md`. This rule also applies to a finding that the user defers and to a hardware check that needs the physical keyboard.
- Name each deferred finding and each open hardware check in the final report and in the pull request description. Write each one with file and line, the problem, the consequence and the recommended correction.
- A review cycle counts as clean when no `BLOCKER`, `HIGH` or `MEDIUM` finding remains. Fix the `LOW` findings of that last cycle too, but start no further cycle only for them. A `LOW` fix that changes code runs the relevant tests again.

## Development & Build Commands

### 0. Firmware Code Layout
- `firmware/dactyl_right/DactylLogic.h` is the coordinator of the hardware-independent logic. It includes the feature headers (`DactylDispatch.h`, `DactylTapHoldLogic.h`, `DactylMatrixEvents.h`, `DactylMacros.h`, `DactylMouse.h`, `DactylComboCheck.h`, `DactylNvsLoad.h`, `DactylNvsSettings.h`, `DactylConfigNotify.h` and others). `DactylLogic.h` and each of these headers have at most 1500 lines (`run_tests.sh` checks it). Put new logic into the header of its feature; see `FEATURES.md`, section "Split of `DactylLogic.h`". The config command parser lives in `firmware/dactyl_right/DactylConfigCommands.h`, which `DactylLogic.h` includes (see "Config command table"). It is included by `dactyl_right.ino` **and** by the firmware logic tests (`firmware/tests/test_*.cpp`, one file per topic; see `FEATURES.md`, section "Firmware logic tests by topic"), so unit tests execute production code. Never copy logic into the test file.
- `dactyl_right.ino` keeps hardware setup, BLE stack transitions, matrix scanning, and power management.
- `firmware/dactyl_right/DactylHidDescriptor.h` holds the report IDs and the composite HID report descriptor. It has no BLE stack dependency, so the unit tests check it (`firmware/tests/HIDTypes.h` is the host-build replacement for the core header).
- `firmware/dactyl_right/DactylKeycodes.h` defines the keycodes, `KeyReport`, `MediaKeyReport` (incl. Mac Globe `{0, 4}`), and the ASCII-to-HID mapping. The firmware builds with only the ESP32 core libraries (`BLE`, `Preferences`); CI pins `esp32:esp32@3.3.12`.

### Config command table (`DactylConfigCommands.h`)
- `handleConfigCommand()` first runs the gates (empty command, BLE only `GET_INFO` in keyboard mode, `otaInProgress`, `configMutex`), then finds the command in `CONFIG_COMMANDS[]` and calls its handler `cfgCmd_<NAME>(String &cmd, bool fromBle)`. Details: `FEATURES.md`, section "Config command table". Read it only before you change this feature.
- A new command needs one handler and one table row. Do not add an `if` branch to `handleConfigCommand()`. The order of the rows is the order of the checks; put a longer name before a shorter prefix (`SET_KEY ` before `SET_K `).
- A command that must not run over BLE (it sends serial-only data) gets `usbOnly = true` and a `denyName`. Do not test `fromBle` inside the handler for this.
- `DactylConfigCommands.h` is not a stand-alone header. It needs the state and the save functions of `DactylLogic.h`.

### 1. Compile Firmware (check only, no upload)
```bash
/opt/homebrew/bin/arduino-cli compile --fqbn esp32:esp32:lolin32-lite:PartitionScheme=min_spiffs firmware/dactyl_right/dactyl_right.ino
```

### 2. Upload Firmware (USB)
> **Important:** The CH340 USB-serial bridge on the WEMOS LOLIN32 Lite can fail stub verification at the default `921600` baud on macOS. `npm run flash` always uploads at `115200`.
```bash
npm run flash -- R   # backs up the NVS partition, then uploads
```

### 3. Tests, Syntax & XML Verification
```bash
python3 tests/test_server.py          # Codegen, validation, HTTP host/origin/static allowlist
node tests/test_app_logic.js          # web app action codes, sanitizing, config validation
node tests/test_side_profiles.js      # side profiles vs. firmware sources, per-half state, side routing and acks
node tests/test_main_single_instance.js  # main.js single instance lock with a mock electron module
python3 tests/test_ui_smoke.py        # real page start in headless Chrome (server.py on a free port)
bash firmware/tests/run_tests.sh      # DactylLogic.h (topic files test_<topic>.cpp), DactylLeftLogic.h, DactylSplitHid.h, left proxy; ASan + UBSan, incl. fuzz tests
python3 -m py_compile server*.py dactyl_actions.py
pip install shellcheck-py==0.10.0.1 ruff==0.8.6 mypy==1.13.0   # pinned like CI; use a venv
shellcheck scripts/*.sh firmware/tests/*.sh
ruff check server*.py dactyl_actions.py scripts tests                # config: ruff.toml
mypy                                                             # config: mypy.ini (server*.py, dactyl_actions.py)
node --check app.js && node --check main.js && for f in js/*.js; do node --check "$f"; done
npm run typecheck                                                   # tsc for the files with // @ts-check; see FEATURES.md, section "Type check of the own JavaScript"
xmllint --noout docs/lolin32_lite_wiring.svg
```

### 3a. Rebuild the Desktop App
```bash
npm run build:app   # copies main.js, server.py, server_*.py, web UI, default configs and firmware into ~/Applications/Dactyl Configurator.app and re-signs it ad hoc
npm run rebuild:app # quits the running app, runs build:app, starts the app again and verifies the new server.py
```
- `rebuild:app` (`scripts/rebuild-app.sh`) quits the app with `osascript` (so `before-quit` stops `server.py`), waits up to 20 s until the app has quit and port 8088 is free, runs `build-app.sh`, opens the app and waits up to 30 s for a new PID on port 8088 that answers HTTP 200. `main.js` reuses a server that already listens on 8088, so the script refuses to continue while a server without the app holds the port. It never kills a process; it fails if the app does not quit, the port stays busy or the build fails. Run it from the main checkout: the bundle gets the files of the calling checkout, so a call from a worktree installs that branch and prints a warning. A failed `osascript` (for example a denied Automation permission) stops the script with a message.
- The bundle (`Contents/Resources/app`) is self-contained: `main.js`, `package.json`, `server.py`, `server_*.py`, `dactyl_actions.py`, `index.html`, `app.js`, `style.css`, `js/*.js`, `default_config*.json` and `firmware/dactyl_right` + `firmware/dactyl_left`. `build-app.sh` builds it in `app.new`, moves the old directory to a backup next to the bundle (`.<App>.app-dir.old`, outside the signed bundle, because codesign seals everything inside), moves `app.new` in, signs and verifies; only then it deletes the backup. A failed move or signature, `SIGINT` or `SIGTERM` restores the old directory; a backup left by a killed run is restored at the next start. No stale file stays, and the bundle is never without a valid app. `main.js` starts the `server.py` next to itself (`__dirname`); it has no checkout path. Run `build:app` after every change to these files; quit the app first (the script refuses while it runs). `DACTYL_APP=<path>` selects another bundle.
- The signed bundle stays unchanged at runtime. `main.js` passes `DACTYL_DATA_DIR` (`~/Library/Application Support/dactyl-configurator/data`) to `server.py`. There it writes `current_config*.json` and a copy of both sketches; "Auf Dactyl flashen" renders the bundle `.ino` into that copy and compiles it. Each flash copies the bundle firmware again, so an app update also updates the compiled sources. `sync_firmware_sources` builds each sketch in a temp directory (directories made writable) and then replaces both old sketches together; a failure restores both. Files that a newer bundle removed do not stay, and leftover temp directories of a killed run are removed. A rendered `.ino` stays (a flash renders the `.ino` of its half from the bundle template); without one, the bundle template is copied. Without `DACTYL_DATA_DIR` (`python3 server.py` in the checkout), `server.py` uses its own directory as before. On the first build, `build-app.sh` copies `current_config*.json` from the checkout into the data directory; it never overwrites an existing file there (`DACTYL_DATA_DIR` overrides the path for tests).
- After a change to `server.py` or the web UI, run `npm run rebuild:app`. The app starts `server.py` itself and stops it on quit (`before-quit` in `main.js`). Do not stop the server process by hand. After the restart, verify that the PID on port 8088 changed and that the changed path answers.

- The firmware tests run with AddressSanitizer and UndefinedBehaviorSanitizer and include the fuzz tests of the split parser and the config parser. A new op needs a case in `fuzzOracleValid()` (`test_split_hid.cpp`). Details: `FEATURES.md`, section "Fuzz tests for the split parser and the config parser".

### 4. Run Local Server
```bash
python3 server.py
# Server listens on http://127.0.0.1:8088
```

---

## Architecture Rules & Safety Constraints

1. **Bluetooth Advertising Packet Limits:**
   - Legacy BLE 4.2 advertising packets and scan response packets are strictly limited to **31 bytes**.
   - The 128-bit `CONFIG_SERVICE_UUID` consumes 18 bytes (16 bytes payload + 2 bytes header).
   - Never combine a 128-bit UUID and a full device name in the same 31-byte PDU; in Config Mode, place Flags + Name (`"Dactyl Config"`, 18 B total) in `advData` and `CONFIG_SERVICE_UUID` (18 B) in `scanData`.

2. **Batch NVS Writes (`SET_K` + `SAVE_NVS`):**
   - Full configuration syncs must use `SET_K <l> <r> <c> <tap> [hold [dtap]]` (RAM-only update) followed by a single `SAVE_NVS` command at the end, avoiding 336 individual NVS flash writes and reducing sync time to ~1.5 seconds. The app no longer sends `SET_KEY` or `SET_NAME` for single edits (see "Full live sync"); the firmware still accepts `SET_KEY <l> <r> <c> <tap> [hold [dtap]]`. A missing `hold` or `dtap` argument clears that action; more than six values return `ERR ARGS`.
   - Every command reports its result: `OK <CMD> ...` on success, otherwise `ERR BUSY <cmd>`, `ERR ARGS <cmd>`, `ERR NVS <CMD>`, or `ERR UNKNOWN <cmd>`. `SET_K` sends no `OK`, only `ERR`. The app treats a sync as successful only after `OK SAVE_NVS`, `OK SAVE_COMBOS` and `OK SAVE_PAIRS`, and clears only the pending changes that the sync transmitted. `SET_TAPPING_TERM` is optional in the full sync (`buildSettingCommands`): firmware without it answers `ERR UNKNOWN`, the app shows a flash hint and continues. The progress bar counts the steps with `countSyncSteps`. The text above it (`#autoSyncProgressLabel`, `syncProgressLabel`) shows `Übertrage an <half>: <done> / <total> Schritte`, then "Übertragung abgeschlossen" or "Übertragung abgebrochen"; it makes clear that the bar shows the transfer, not a wait for more changes.

   - Layout diff before "Auf ESP32 speichern" (`writeConfigWithDiff`). Details: `FEATURES.md`, section "Layout diff".

2a. **BLE Command Authorization:**
   - In keyboard mode, BLE accepts only `GET_INFO`. Config mode is entered only through the physical `R4C5 + R0C0` combo or USB serial `ENTER_CONFIG`. The config characteristic is intentionally unauthenticated during the time-limited (3 min) config mode; this risk was explicitly accepted to preserve the macOS bonding design.
   - `GET_CONFIG` also sends the contents of combos, key pairs and macros. In config mode, a nearby BLE client can therefore read a macro that holds typed text, not only write one. The accepted risk covers this read exposure; the 3 min limit and the physical combo stay the only protection.
   - Key overrides raise it as well: in config mode, a nearby BLE client can store up to 16 global remaps with `ADD_OVERRIDE`, for example `Cmd` + a key to another key, on the master. They act on every layer and on both halves, and they are not visible on the key matrix. The 3 min limit and the physical combo stay the only protection.
   - Leader sequences add one more write: in config mode, a nearby BLE client can store up to 16 sequences per half with `ADD_LEADER` that run a key, a key pair or a macro after a short key sequence. They are not visible on the key matrix, and `GET_CONFIG` reads them back. The 3 min limit and the physical combo stay the only protection.
   - `GET_INFO` also sends the line `GIT_INFO:{"githash":"<hash>"}` over BLE in keyboard mode: a nearby client reads the Git short hash of the build (and `-dirty`). It holds no key data and no config. The accepted risk covers this read exposure.
   - Keep-awake adds one more write: in config mode, a nearby BLE client can store `KEEP_AWAKE` on a key of the master with `SET_K`. A later press sends a zero-net mouse nudge every 60 s while the Mac is connected (no keycode, no config command). A spoofed left MAC that sends `SPLIT_OP_KEY_EVENT` restarts the timer only. Standby still ends the state. The 3 min limit and the physical combo stay the only protection.
   - Host slots add one more write: in config mode, a nearby BLE client can store `HOST_1`..`HOST_3` on a key of the master with `SET_K`. A later press restarts BLE on another host address and drops the Mac connection (no keycode, no config command). The 3 min limit and the physical combo stay the only protection.
   - Macros raise the impact of this accepted risk: in config mode, a nearby BLE client can store a macro (up to 32 steps) on a key, for example a typed terminal command. Before macros, a client could only remap single keys and key pairs. The config mode stays time-limited (3 min) and starts only through the physical combo or USB.
   - `GET_DIAG` in config mode exposes the reset reason, the uptime and the heap values to a nearby BLE client (no keycodes, no config data). The 3 min limit and the physical combo stay the only protection.
   - ESP-NOW between the halves is encrypted with CCMP and a shared key (`DactylSplitCrypto.h`). A transmitter without the key cannot forge an encrypted frame. The ESP-IDF documentation does not state whether an encrypted peer also accepts an unencrypted frame from its MAC. Left -> master packets also carry a counter and a SipHash tag (`splitPacketAuth`); the master drops a packet without a valid tag or with a repeated counter, so an unencrypted or replayed frame has no effect without the tag key. The listed spoofing effects below apply to the direction master -> left (4-byte packets without tag) and, for left -> master, only if the key leaks or after a restart of the master replays a recorded session. Hardware check: Until a hardware check confirms that the master drops unencrypted frames, treat injection with a spoofed MAC as not excluded. The checks below stay as a second line of defense. Before the encryption, the master executed HID operations from any sender with the left MAC `2E:BC:BB:81:61:B0`; a nearby transmitter that spoofed this MAC could inject keystrokes. `parseSplitHidPacket()` limits the impact to valid HID operations; ESP-NOW never carries config commands. In the other direction, a transmitter that spoofs the master MAC can keep the left half awake with `SPLIT_OP_ACTIVITY` (battery drain only, no HID effect) or put an idle left half into deep sleep with `SPLIT_OP_SLEEP` (no HID effect, no config command; the next key press wakes it via Ext1). With `SPLIT_OP_LAYER_STATE`, a transmitter that spoofs either MAC can change the active layer of the other half (MO layers and toggles), so the following keys of that half send the actions of another layer. `isValidSplitLayerEvent()` and `isValidSplitMasterLayerEvent()` limit the packet to layer state; it carries no keycodes and no config commands. A spoofed left MAC can also send `SPLIT_OP_FW_VERSION` with any version: it changes only `left_fw` and the app hint "Beide Hälften flashen" (no HID effect, no activity, no config). Likewise, a spoofed left MAC can keep the master awake with `SPLIT_OP_KEY_EVENT`, also without a Mac connection (battery drain and at most `SPLIT_KEY_EVENTS_PER_RX` serial lines per `loop()`, no HID effect). A spoofed left MAC that repeats `SPLIT_OP_TAP_PENDING 1` delays each right key by at most `SPLIT_TAP_FLUSH_TIMEOUT_MS` (50 ms, no HID effect); a spoofed master MAC that sends `SPLIT_OP_TAP_FLUSH` only sends a waiting left tap early. A spoofed MAC that repeats `SPLIT_OP_HOLD_PENDING 1` (left MAC towards the master, master MAC towards the left half) delays each key of the receiver by at most `SPLIT_TAP_FLUSH_TIMEOUT_MS` (50 ms, no HID effect). A spoofed MAC that sends `SPLIT_OP_HOLD_RESOLVE` decides the open Mod-Tap keys of the receiver as hold: the key sends its hold action (a layer or a modifier) instead of its tap, so the next key acts on another layer; the packet carries no keycode. The master acts on it only with a Mac connection and outside the config mode. A spoofed left MAC can send `SPLIT_OP_REPEAT` and run the last right action again, for example a stored macro; a spoofed master MAC can send `SPLIT_OP_REPEAT_RUN` and keep the last left action held with refresh packets (no keycode, no config command; see "Repeat the last action"). A spoofed MAC can send `SPLIT_OP_OSL` (left MAC towards the master, master MAC towards the left half) and arm any layer of the receiver, or mark armed layers as used; the mirror expires after 3 s without a packet (no keycode, no config command, no HID effect; the next key press of the receiver acts on that layer once). A spoofed left MAC can send `SPLIT_OP_KEY_LOCK` and arm the lock, so the next key or mouse button press on the master stays held until a second press or a release path (`RELEASE_ALL`, link timeout, host loss, standby); the packet carries no keycode and no config command, and `arg 1` on `KEY_PRESS` / `MOUSE_PRESS` only marks a press that the sender could send anyway. A spoofed master MAC can send `SPLIT_OP_MASTER_PRESS`: the left half counts a key press and cancels an open Retro Tap or resolves a Mod-Tap key as tap with `requirePriorIdleMs` (no keycode, no config command, no HID effect). A spoofed left MAC can send `SPLIT_OP_MOUSE_MOVE` and move the pointer by up to 127 per axis per packet (no keycode, no config command, no held state; the master acts on it only with a Mac connection and outside the config mode). A spoofed MAC can send `SPLIT_OP_MOUSE_SPEED` (left MAC towards the master, master MAC towards the left half) and force the slow or fast pointer and wheel step of the receiver; the mirror expires after 3 s without a packet (no keycode, no config command, no HID effect). A spoofed left MAC can send `SPLIT_OP_SENTENCE_CASE_TOGGLE` and switch the sentence case mode (no keycode, no config command; only the case of a letter after a sentence end changes). A spoofed left MAC can send `SPLIT_OP_COMBO_KEY` and report a held left key, so the next matching right key fires a stored cross-half combo action (no keycode, no config command); a spoofed master MAC can send `SPLIT_OP_COMBO_CONSUMED` and suppress one held left key (no HID effect). A spoofed left MAC can send `SPLIT_OP_CLEAR_STATE` and stop a macro, clear toggle layers and switch off One-Shot modifiers, Caps Word and Sentence Case on the master (no keycode, no config command, no held key). The encryption removes these risks only if the hardware check confirms that unencrypted frames are dropped. They remain if the key leaks.

3. **NVS Synchronization upon Flashing:**
   - A persisted combo count of `0` (after `CLEAR_COMBOS` + `SAVE_COMBOS`) overrides the compiled-in combos at boot.
   - `loadKeymapFromNVS()` replaces an existing keymap only with a new non-zero `KEYMAP_DEFAULTS_ID`. The applied ID is stored in the NVS key `applied_id`; the firmware compares the ID, not the defaults. The repository keeps `KEYMAP_DEFAULTS_ID 0UL`, and a firmware with ID `0` never replaces an existing keymap, also not after a change of the repository defaults. "Auf Dactyl flashen" (`/api/save_and_flash`) writes a new random non-zero ID, so a flash from the app overwrites `keymap`/`holdmap`/`dtapmap` once with the app layout; a second boot with the same ID keeps a later edit. The first start and `RESET_CONFIG` (no keymap) always apply the compiled-in defaults.
   - `defaults_fp` (FNV-1a fingerprint of the compiled-in defaults) stays in NVS for the migration of devices from before `applied_id`: without `applied_id`, a firmware with a non-zero ID compares the fingerprint.
   - `keymap_crc` (CRC32 of `keymap`, `holdmap`, `dtapmap`) overrides the ID `0` rule: a mismatch applies the compiled-in defaults; see `FEATURES.md`, section "NVS layout checksum".
   - `defaults_fp` is written last and only after both `keymap` and `holdmap` were written completely, so a failed write is retried at the next boot. After `RESET_CONFIG` the next boot restores the compiled-in defaults.
   - Devices with the old `fw_build` key keep their keymap on a repository flash; a migration flash from the app (ID != 0) applies the app layout.
   - `npm run flash` reads the boot log after the upload. On `NVS: Neue Default-Belegung` it prints the NVS backup path and the restore way (`/api/nvs_restore?side=L|R`).
   - Never flash from the repository to "sync" a layout: use the app (BLE sync or "Auf Dactyl flashen").

3a. **User Config Is Local State:**
   - `current_config.json` is the app's local runtime state and is listed in `.gitignore`; never commit it. `default_config.json` is the versioned template that `GET /api/config` returns when no local `current_config.json` exists. The response carries `source` (`"user"` or `"default"`); the app strips it before use. An unreadable or corrupt user config returns `{"exists": false}` without a template fallback.
   - Upgrade: checkouts from before the untracking lose their local `current_config.json` on `git pull`. Back up the file before the pull and restore it afterwards.
   - A missing `holdmap` or `dtapmap` next to a kept user `keymap` (older schema or interrupted write) is filled with the compiled-in `HOLDMAP` / `DTAPMAP`; `defaults_fp` is written only after these writes succeed.

3b. **Raw Matrix Event (`MATRIX:`):**
   - Details: `FEATURES.md`, section "Raw matrix event".
   - The firmware prints `MATRIX:` only on USB serial (`Serial.println`), never over BLE, also not in config mode: no keylogger channel and no extra BLE load next to the sync acks. The matrix test for keys with action `0` therefore needs USB; over BLE the matrix test still counts keys with an action through `KEY_PRESS`.

4. **Live Monitor Layer Filtering:**
   - Visual keypress indicators in the configurator must compare `pressedLayer` with `activeLayerIndex`. Keys pressed on a different layer must not highlight keycaps on the currently viewed layer.
   - Details: `FEATURES.md`, section "Live monitor layer filtering".

5. **Composite BLE HID Architecture (`DactylBleComposite.h`):**
   - Implements a single unified HID service with three distinct Input Reports:
     - Report ID 1: Keyboard (8 bytes: modifier bitmask, reserved, 6 scancodes array). The key array declares usages `0x00`..`0x73`, so F13..F24 (`0x68`..`0x73`) are valid.
     - Report ID 2: Consumer Control (3 bytes: 20 usages including Mac Globe `0x029D`, Brightness, Mission Control and Launchpad, plus 4 padding bits).
     - Report ID 3: Mouse (5 bytes: buttons bitmask [Bit 0 Left, Bit 1 Right, Bit 2 Middle], X [-127..127], Y [-127..127], Wheel [-127..127], AC Pan [-127..127]).
   - Appearance is set to `HID_KEYBOARD` (`0x03C1`).

6. **macOS Bluetooth GATT Report Map Caching:**
   - macOS caches the BLE HID Report Map upon initial device pairing.
   - When report descriptors are expanded or modified (such as adding Report ID 3 Mouse), macOS does not re-read the report map on simple reconnects. The device must be explicitly forgotten in macOS Bluetooth Settings ("Dieses Gerät ignorieren...") and re-paired once.

7. **Native Desktop Application (`Dactyl Configurator.app`):**
   - The Dactyl Configurator is a native macOS desktop application (`Dactyl Configurator.app` / Electron), not a website in a browser. Always treat and refer to it as a native desktop application.

8. **Pending Changes Inspector & Undo Drawer:**
   - Staged edits (`markPendingSync`) store rich change records (`{ type, title, description, revert }`).
   - Revert closures must capture `const targetLayer = activeLayerIndex;` at creation time to prevent mutating the wrong layer if the user switches layer tabs before clicking "Rückgängig".
   - Key revert closures update inspector inputs immediately when the reverted key is currently selected.

9. **Split Keyboard Wireless Architecture (Left Hand -> Right Hand via ESP-NOW):**
   - **Right Hand (Master / Central Hub):**
     - Base MAC: `2E:BC:BB:81:61:A6`
     - Wi-Fi STA MAC (ESP-NOW Receiver): `2E:BC:BB:81:61:A6`
     - Bluetooth MAC (macOS BLE HID Host): `2E:BC:BB:81:61:A8`
   - **Left Hand (Slave / Transmitter):**
     - Base MAC: `2E:BC:BB:81:61:B0`
     - Wi-Fi STA MAC: `2E:BC:BB:81:61:B0`
     - Fixed ESP-NOW Target Peer: `2E:BC:BB:81:61:A6` (Kanal 1, verschlüsselt mit CCMP, `DactylSplitCrypto.h`).
   - **Split Payload:** 4-Byte Struct `SplitHidEvent { uint8_t op; int8_t arg; uint16_t code; }` mit einer fertig aufgelösten HID-Operation. Die linke Hälfte löst Layer, Tap-Hold und Combos selbst auf; sie sendet keine Matrix-Positionen.
   - **Master Merging:** Der rechte Master prüft das Paket im Wi-Fi-Callback (`parseSplitHidPacket`), legt es in den Empfangsring und führt es in `loop()` über `splitProcessRx` auf seiner BLE-HID-Verbindung aus. `SplitArbitratedKeyboard` verfolgt, welche Hälfte welche Eingabe hält. Details: „Split HID protocol" unter „Left Half Firmware".
