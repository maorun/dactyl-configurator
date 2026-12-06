# Roadmap

This file lists the open work for the Dactyl Configurator, the firmware of both halves and the desktop app.
The list uses priorities. Priority 1 is the highest priority.
Do the work in priority order, unless the maintainer gives a different order.

Rules for this file:

- Write in ASD-STE100 Simplified Technical English.
- Add one entry for each open item. Do not give an entry a status. Each entry in this file is open.
- Remove an entry in the pull request that completes it. Describe the finished feature in `FEATURES.md`.
- Each entry names the code location, the goal and the acceptance test.
- Each entry has an `Area` line with its tags. Write each tag in lowercase, and use a hyphen inside a tag, for example `tech-debt`. Separate the tags with a comma. Give each entry 2 to 4 tags. Write this line also for each new entry that you add or generate.
- Use a tag that another entry in this file already uses. Add a new tag only for a subject that no tag covers. The Roadmap panel reads this line and filters the list by tag.
- Each entry has a `Rank` line with the model, the total score, the four single scores and the effort size. See "Rules for ranking".
- Put each entry in the priority that matches its total score. Order the entries inside a priority by total score, highest first. For equal scores, put the smaller effort first. Put a dependency above the entry that needs it.
- Priority 1 is the exception. It holds faults that disturb the daily typing and has no score band.
- Do not record review findings in this file, also not `LOW` findings. Do not record hardware checks here. Name them in the final report and in the pull request description (see `AGENTS.md`).

## Priority 1: Faults that disturb daily typing

## Priority 2

### Combo markers in the matrix and the layer sheet (`comboMarkers`)

- **Rank:** Feature model. Total 27/40 (typing 4, configuration 8, harmony 7, safety 8). Effort S. Estimate.
- **Area:** app, combos.
- **Code:** `js/editor.js` (`renderMatrix`, `renderCombosTable`), `js/layer-sheet-ui.js` (`renderLayerSheet`, `sheetKeyElement`), `js/config-model.js`, `style.css`.
- **Problem:** The matrix and the printable layer sheet show only the tap, hold and double-tap actions. A combo is visible only in the combo table. The user cannot see on a key that it is a combo member, and the printed sheet does not show combos at all. So the user forgets combos and presses the members by accident.
- **Goal:** Add a pure function `combosForLayer(cfg, layer, side)` in `js/config-model.js`. It returns each combo that applies on the layer (layer mask) with its member keys, also the own key of a cross-half combo. Show a small marker on each member key in the matrix. Hover on the marker highlights the other members and shows the combo action. The layer sheet lists the combos of the layer below each half.
- **Acceptance test:** `tests/test_app_logic.js` checks `combosForLayer` with a layer mask, a three-key combo and a cross-half combo. A combo outside the mask returns nothing. `tests/test_ui_smoke.py` still passes.

### Layout diff before a profile load (`profileLoadDiff`)

- **Rank:** Feature model. Total 26/40 (typing 2, configuration 7, harmony 8, safety 9). Effort S. Estimate.
- **Area:** app, keymap.
- **Code:** `js/layout-profiles-ui.js`, `js/config-model.js` (`diffKeymap`), `js/config-sync.js` (`showSyncDiffDialog`).
- **Problem:** The dialog "Profile" loads a named layout at once as a pending change. The user sees no list of the keys, combos and macros that the load changes. A wrong profile replaces a good edit, and the user finds the change only after the next sync.
- **Goal:** Before a load, calculate `diffKeymap` between the edited config and the profile. Show the result in the existing diff dialog with the buttons "Laden" and "Abbrechen". Show "Keine Änderungen" for an equal profile. Keep the load as one snapshot pending change with the flags `pairs` and `macros`.
- **Acceptance test:** `tests/test_app_logic.js` checks that a profile with one changed key gives one diff row, and that an equal profile gives no row. A test checks that "Abbrechen" adds no pending change.

## Priority 3

### NVS fill level in `GET_DIAG` with a warning before the sync (`nvsFillLevel`)

- **Rank:** Feature model. Total 25/40 (typing 2, configuration 7, harmony 7, safety 9). Effort S. Estimate.
- **Area:** firmware, app.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`buildDiagLine`), `firmware/dactyl_right/dactyl_right.ino` and `firmware/dactyl_left/dactyl_left.ino` (`nvs_get_stats`, only in the `STATUS:` line), `js/side-routing.js` (`parseDiagLine`), `js/diagnostics-ui.js`, `js/config-sync.js`.
- **Problem:** Macros, combos, key pairs, leader sequences, overrides and the per-key maps share the 20 KB NVS partition. Only the serial `STATUS:` line shows the free entries. A sync on a full partition fails with `ERR NVS`, and the user does not know the cause.
- **Goal:** Add `nvs_used` and `nvs_free` (entries of 32 bytes) to the `DIAG:` line of both halves. Keep the line below 512 bytes. The diagnostics panel shows the fill level per half. Before a sync, the app requests `GET_DIAG` and shows a warning when fewer than 40 entries are free. Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** `firmware/tests/test_firmware_logic.cpp` checks the new fields and the maximum line length. `tests/test_app_logic.js` checks `parseDiagLine` with and without the new fields and the warning threshold.

### Send failure counter of the left half in `GET_DIAG` (`splitTxFail`)

- **Rank:** Feature model. Total 25/40 (typing 2, configuration 7, harmony 7, safety 9). Effort S. Estimate.
- **Area:** firmware, split.
- **Code:** `firmware/dactyl_left/dactyl_left.ino` (`onEspNowSent`, `lastSendOk`), `firmware/dactyl_left/DactylLeftLogic.h` (`queueOnSendResult`, `SplitSendQueue`), `firmware/dactyl_right/DactylLogic.h` (`buildDiagLine`), `js/side-routing.js` (`parseDiagLine`).
- **Problem:** `GET_DIAG` of the left half shows `sq_max` and `sq_drop`. It does not show how often `esp_now_send` failed or how often the queue sent a packet again. A weak radio link and a full queue look the same in the app.
- **Goal:** Count failed send results (`tx_fail`) and retries (`tx_retry`) in `SplitSendQueue`. Append both fields to the `DIAG:` line of the left half. The diagnostics panel shows the failure rate per 100 packets. Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** `firmware/tests/test_left_logic.cpp` simulates three failed sends and one success and expects `tx_fail` 3 and `tx_retry` 3. `tests/test_app_logic.js` checks the parser with and without the new fields.

### Config mode countdown in the app (`configModeCountdown`)

- **Rank:** Feature model. Total 24/40 (typing 2, configuration 7, harmony 6, safety 9). Effort S. Estimate.
- **Area:** app, firmware.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (config mode inactivity timer, `sendConfigNotification`), `app.js` (`updateConfigModeUI`, `#configModeStatusPill`), `js/ble.js` (`handleBleNotification`).
- **Problem:** The config mode ends after 3 min without activity. The app does not show the remaining time. A long edit without a command ends the config mode, and the next sync fails without a clear reason.
- **Goal:** In config mode, the firmware sends `CONFIG_LEFT:<seconds>` every 15 s and after each `OK` answer. The pill `#configModeStatusPill` shows the remaining time. Below 30 s, the pill changes color and the app offers a button that sends `GET_INFO` to restart the timer. The line goes only over the config characteristic and USB serial, never in keyboard mode.
- **Acceptance test:** `firmware/tests/test_firmware_logic.cpp` checks the line at entry, after a command and its absence in keyboard mode. `tests/test_app_logic.js` checks the parser and the color threshold.

### Typing statistics history per day (`typingHistory`)

- **Rank:** Feature model. Total 24/40 (typing 3, configuration 4, harmony 7, safety 10). Effort S. Estimate.
- **Area:** app, heatmap.
- **Code:** `js/heatmap.js` (`computeLiveWpm`, `serializeTypingStats`, `localStorage`), `js/config-model.js` (`recordKeyPress`), `index.html`.
- **Problem:** The app shows the live WPM of the last 10 s and the total key counts. It keeps no history. The user cannot see if a layout change makes the typing faster or slower over some days.
- **Goal:** Store per half and per day the number of key presses, the number of `Backspace` presses and the median WPM of the active typing windows. Keep the last 60 days in `localStorage`. Show a small bar chart in the heatmap panel. Add the history to the JSON export.
- **Acceptance test:** `tests/test_app_logic.js` checks the day bucket across midnight, the 60-day limit, the median and the export field. A corrupt stored history gives an empty history and no error.

### Mouse speed settings per half (`mouseMaxStep`, `mouseAccelMs`)

- **Rank:** Feature model. Total 24/40 (typing 5, configuration 4, harmony 7, safety 8). Effort M. Estimate.
- **Area:** feature, firmware, app.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`MOUSE_MOVE_MAX_STEP` 16, `MOUSE_MOVE_ACCEL_MS` 80, `mouseMoveTick`), `js/config-model.js` (`SETTINGS_RANGES`), `server.py` (`SETTINGS_RANGES`), `js/config-sync.js` (`buildSettingCommands`).
- **Problem:** The maximum pointer step and the acceleration time are fixed in the firmware. On a large display, the pointer is too slow. For exact work, it accelerates too fast. `MOUSE_SLOW` and `MOUSE_FAST` change the speed only while the user holds them.
- **Goal:** Add the settings `mouseMaxStep` (4..64, default 16) and `mouseAccelMs` (20..300, default 80) per half. Add the commands `SET_MOUSE_MAX_STEP` and `SET_MOUSE_ACCEL`, the NVS keys `mouse_max` and `mouse_acc`, and the fields in the `AUTO_MOUSE:` line (`DEVICE_INFO` has no byte reserve). The full sync sends them as optional steps. Keep `MOUSE_SLOW` and `MOUSE_FAST` unchanged.
- **Acceptance test:** `firmware/tests/test_firmware_logic.cpp` checks the step after 200 ms with two different settings, the NVS reload and `ERR ARGS` outside the range. `tests/test_server.py` and `tests/test_app_logic.js` check the ranges.

### Firmware feature check in the editor (`firmwareFeatureCheck`)

- **Rank:** Feature model. Total 24/40 (typing 2, configuration 7, harmony 7, safety 8). Effort M. Estimate.
- **Area:** app, firmware.
- **Code:** `js/keycodes.js` (action definitions), `js/side-routing.js` (`isFwVersion`, firmware version per half), `js/editor.js` (keycode select), `js/layout-lint-ui.js`.
- **Problem:** The app offers each action, also when the connected half runs an older firmware. The firmware ignores an unknown action code, or it answers a setting with `ERR UNKNOWN`. The user sees the fault only when the key does nothing.
- **Goal:** Give each action and each optional setting the field `minFw` (the `DACTYL_FW_VERSION` that added it). When the firmware version of the edited half is known, mark actions with a higher `minFw` in the keycode select. Add the layout check rule `action-needs-flash` with the affected keys. Show the hint "Hälfte flashen".
- **Acceptance test:** `tests/test_app_logic.js` checks that each action code has a `minFw`, that the rule reports a key with a too new action, and that an unknown firmware version reports nothing. `tests/test_side_profiles.js` still passes.

### Minus as underscore in Caps Word (`capsWordMinus`)

- **Rank:** Feature model. Total 23/40 (typing 5, configuration 3, harmony 7, safety 8). Effort S. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylOneShot.h` (`capsWordContinues`, `oneShotModsForInput`), `firmware/dactyl_right/DactylLogic.h` (settings, NVS), `js/config-model.js`, `server.py`.
- **Problem:** Caps Word continues for letters, digits, `_`, `Backspace` and `Delete`. A `-` ends Caps Word. For a constant like `MAX_MACRO_STEPS`, the user must hold `Shift` for each underscore.
- **Goal:** Add the setting `capsWordMinus` (0 = off, default; 1 = on) on the master. When on, a `-` in Caps Word gets `Shift`, so the host receives `_`, and Caps Word continues. Add the command `SET_CAPS_WORD_MINUS 0|1` and the NVS key `cw_minus`. The left half sends no new op, because the master keeps the Caps Word state.
- **Acceptance test:** `firmware/tests/test_firmware_logic.cpp` checks `MAX-STEP` with the setting on (shifted `-`, Caps Word stays on) and off (Caps Word ends). `firmware/tests/test_split_hid.cpp` checks a left `-`.

### Shared range test for settings (`settingsRangeParity`)

- **Rank:** Maintenance model. Total 23/40 (reach 7, safety 7, speed 5, unblocks 4). Effort S. Estimate.
- **Area:** tests, tech-debt.
- **Code:** `js/config-model.js` (`SETTINGS_RANGES`), `server.py` (`SETTINGS_RANGES`), `firmware/dactyl_right/DactylLogic.h` (range checks in the `SET_*` commands), `tests/test_server.py`, `tests/test_app_logic.js`.
- **Problem:** The app, the server and the firmware each keep their own range for each setting. The tests check single values in each copy. A new setting can get a different range in one copy. Then the app sends a value that the firmware rejects with `ERR ARGS`.
- **Goal:** Add a shared case file `tests/settings_ranges.json` with the minimum, the maximum and the default of each setting. One test in each suite compares its table with the file. The firmware test sends the minimum, the maximum and the value outside the range for each `SET_*` command.
- **Acceptance test:** Each of the three suites fails when one range in its table differs from the case file. A setting in one table that the file does not list also fails the test.

### Desktop notification for a lost connection (`connectionNotify`)

- **Rank:** Feature model. Total 23/40 (typing 3, configuration 5, harmony 6, safety 9). Effort S. Estimate.
- **Area:** app, split.
- **Code:** `js/serial.js` (`updateSplitLinkUI`), `js/ble.js` (disconnect handler), `main.js` (Electron window), `js/side-routing.js` (`describeSplitLink`).
- **Problem:** The pill `#splitLinkPill` shows a lost split link only while the app window is visible. When the left half loses the link during typing in another program, the user notices it only by missing characters.
- **Goal:** When the app window is not in focus and the split link goes down for more than 5 s, or the BLE or USB connection of a half ends, show one macOS notification. Show at most one notification per minute for the same cause. Add a checkbox to turn it off. Store the choice in `localStorage`.
- **Acceptance test:** `tests/test_app_logic.js` checks the pure decision function: a link loss of 6 s without focus gives one notification, a second loss within 60 s gives none, and a loss with focus gives none.

### Status LED modes on GPIO 22 (`ledMode`)

- **Rank:** Feature model. Total 23/40 (typing 3, configuration 5, harmony 7, safety 8). Effort M. Estimate.
- **Area:** feature, firmware, app.
- **Code:** `firmware/dactyl_right/DactylHostLeds.h`, `firmware/dactyl_right/DactylLogic.h` (`capsLed`, NVS key `caps_led`), `firmware/dactyl_left/dactyl_left.ino`, `js/config-model.js`, `index.html` (`#capsLedCheckbox`).
- **Problem:** The onboard LED on GPIO 22 can only show Caps Lock on the master. The left half does not use its LED. Without a look at the app, the user cannot see the config mode, a toggled layer or a lost split link.
- **Goal:** Replace the setting `capsLed` with `ledMode` per half: 0 off, 1 Caps Lock (master only), 2 layer other than 0, 3 config mode blinks, 4 split link down blinks (master only). Read the old NVS key `caps_led` as mode 1. The app replaces the checkbox with a select. Turn the LED off before deep sleep.
- **Acceptance test:** `firmware/tests/test_firmware_logic.cpp` checks each mode with a mock pin, the migration from `caps_led` and the LED state before deep sleep. `tests/test_app_logic.js` checks that the left half does not offer modes 1 and 4.

### Config command parser in its own header (`DactylConfigCommands.h`)

- **Rank:** Maintenance model. Total 22/40 (reach 7, safety 5, speed 6, unblocks 4). Effort M. Estimate.
- **Area:** tech-debt, firmware, tests.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`handleConfigCommand`, lines 4866 to 5724, about 860 lines), `firmware/tests/test_firmware_logic.cpp` (13258 lines), `firmware/tests/run_tests.sh`.
- **Problem:** `DactylLogic.h` has 5919 lines. One function, `handleConfigCommand`, holds all commands in one long `if` chain. Each new setting adds a branch, the `OK`/`ERR` answer and the `GET_CONFIG` line in this function. Merge conflicts between parallel feature branches occur often in this function, and a review must read the full chain to find a missing `ERR ARGS` path.
- **Goal:** Move the command parser into `firmware/dactyl_right/DactylConfigCommands.h`. Use one table of command name, handler and source rule (`fromBle` allowed or USB only). Keep each command text, each answer and the order of `GET_CONFIG` lines unchanged. Do not change behavior.
- **Acceptance test:** All existing tests in `bash firmware/tests/run_tests.sh` pass without a change to their assertions. A new test runs each table entry with `fromBle = true` in keyboard mode and expects `ERR` for each command except `GET_INFO`. A new test checks that each table name is unique.

### Mouse buttons 4 and 5 (`MOUSE_BACK`, `MOUSE_FORWARD`)

- **Rank:** Feature model. Total 22/40 (typing 6, configuration 3, harmony 7, safety 6). Effort M. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylHidDescriptor.h` (mouse report, `USAGE_MAXIMUM (3)`), `firmware/dactyl_right/DactylCommon.h`, `firmware/dactyl_right/DactylSplitHid.h` (mouse mask `1..7`), `js/keycodes.js`, `server.py`.
- **Problem:** The mouse report declares only the buttons left, right and middle. The browser and Finder use button 4 and 5 for back and forward. The user must type `Cmd` + `[` instead, which differs between programs.
- **Goal:** Extend the mouse report to 5 buttons (`USAGE_MAXIMUM (5)`, 3 padding bits). Add the actions `MOUSE_BACK` and `MOUSE_FORWARD` with free codes after `0x13C`. Extend the split mouse mask to `1..31`. Increase `DACTYL_FW_VERSION`. Document in `FEATURES.md` that macOS needs a new pairing, because it caches the report map.
- **Acceptance test:** `firmware/tests/test_firmware_logic.cpp` checks the descriptor bytes and the button bits in the report. `firmware/tests/test_split_hid.cpp` accepts mask 16 and rejects mask 32. `tests/test_app_logic.js` and `tests/test_server.py` check the codes.

### Pinned backups that the rotation keeps (`backupPin`)

- **Rank:** Feature model. Total 21/40 (typing 1, configuration 5, harmony 6, safety 9). Effort S. Estimate.
- **Area:** app, server.
- **Code:** `server.py` (`MAX_BACKUPS` 20, `create_backup`, `load_backups`, `/api/backups`), `js/layout-profiles-ui.js`.
- **Problem:** Each sync and each flash makes a backup. The server keeps the last 20 and deletes the older ones. A known good layout from last month is lost after 20 syncs.
- **Goal:** Add `POST /api/backups?side=L|R&pin=<id>` and `&unpin=<id>`. The rotation never deletes a pinned backup and counts only unpinned backups against `MAX_BACKUPS`. Allow at most 10 pinned backups per half. The dialog "Profile" shows a pin button for each backup.
- **Acceptance test:** `tests/test_server.py` creates 25 backups with one pinned backup and expects 20 unpinned backups and the pinned one. An eleventh pin returns HTTP 400. A pin with an unknown ID returns HTTP 404.

## Priority 4

### Authenticated split packets with a counter (`splitPacketAuth`)

- **Rank:** Feature model. Total 20/40 (typing 4, configuration 3, harmony 7, safety 6). Effort L. Estimate.
- **Area:** security, split, firmware.
- **Code:** `firmware/dactyl_right/DactylSplitHid.h` (`SplitHidEvent`, `parseSplitHidPacket`), `firmware/dactyl_right/DactylSplitCrypto.h`, `firmware/dactyl_right/dactyl_right.ino` (`onSplitDataRecv`), `firmware/dactyl_left/DactylSplitKeyboard.h`, `firmware/dactyl_right/DactylVersion.h`.
- **Problem:** The protection of the split link depends only on ESP-NOW CCMP. The ESP-IDF documentation does not state whether an encrypted peer drops an unencrypted frame from its MAC. `AGENTS.md` therefore treats keystroke injection with a spoofed left MAC as not excluded. The 4-byte packet has no sender proof and no counter, so a recorded frame can also be sent again.
- **Goal:** Add a packet counter and a short authentication tag to each split packet. Calculate the tag from the packet bytes and the counter with a key that both halves derive from `DactylSplitKey.h`. The receiver accepts a packet only with a valid tag and a counter above the last accepted counter of the current session. A new session after a reboot of a half starts with a new random session value in `SPLIT_OP_HEARTBEAT`. Keep the `SPLIT_LINK_TIMEOUT_MS` behavior. Increase `DACTYL_FW_VERSION`, because both halves need the new format.
- **Acceptance test:** `firmware/tests/test_split_hid.cpp` rejects a packet with a wrong tag, a packet with a repeated counter and a packet with the old 4-byte format. A valid packet sequence still gives the same HID events as before. A test checks that a reboot of the left half starts a new session that the master accepts.

### Fuzz test for the split parser and the config parser (`parserFuzz`)

- **Rank:** Maintenance model. Total 19/40 (reach 5, safety 8, speed 3, unblocks 3). Effort M. Estimate.
- **Area:** tests, security, split.
- **Code:** `firmware/dactyl_right/DactylSplitHid.h` (`parseSplitHidPacket`), `firmware/dactyl_right/DactylLogic.h` (`handleConfigCommand`), `firmware/tests/run_tests.sh`, `.github/workflows/tests.yml`.
- **Problem:** The tests send chosen packets and commands. No test sends random bytes. A missing range check in one op or in one command argument stays unseen until a nearby transmitter or BLE client sends the bad value.
- **Goal:** Add a deterministic fuzz test with a fixed seed. It sends 100000 random packets of 0 to 8 bytes to `parseSplitHidPacket` and 20000 random command lines to `handleConfigCommand` in config mode. Build it with AddressSanitizer and UndefinedBehaviorSanitizer. Each accepted packet must pass the value check of its op again.
- **Acceptance test:** The fuzz test runs in `bash firmware/tests/run_tests.sh` in less than 30 s and has no sanitizer report. A test with a removed range check for `SPLIT_OP_MOUSE_SCROLL` fails.

### Split the firmware test file by topic (`firmwareTestSplit`)

- **Rank:** Maintenance model. Total 19/40 (reach 6, safety 3, speed 6, unblocks 4). Effort M. Estimate.
- **Area:** tech-debt, tests.
- **Code:** `firmware/tests/test_firmware_logic.cpp` (13606 lines), `firmware/tests/run_tests.sh`.
- **Problem:** One test file holds the tests of all firmware features. Each feature branch adds tests at the end of the same file and to the same `main()`. This causes merge conflicts between parallel branches, and a compile of one test takes the full file.
- **Goal:** Move the tests into topic files, for example `test_macros.cpp`, `test_combos.cpp`, `test_tap_hold.cpp` and `test_settings.cpp`, with one shared header for the mocks. Each file registers its tests in a list, so `main()` needs no change for a new test. Do not change an assertion.
- **Acceptance test:** `bash firmware/tests/run_tests.sh` runs the same number of tests as before the change, and all tests pass. A test checks that each test name is unique.

### Single app instance (`requestSingleInstanceLock`)

- **Rank:** Feature model. Total 18/40 (typing 0, configuration 4, harmony 5, safety 9). Effort S. Estimate.
- **Area:** app, tooling.
- **Code:** `main.js` (Electron start, server check on port 8088), `scripts/rebuild-app.sh`.
- **Problem:** A second start of `Dactyl Configurator.app` opens a second window. Both windows use the same `server.py` and the same data directory. Two windows can sync different pending changes to the same half and can hold two Web Serial connections.
- **Goal:** Call `app.requestSingleInstanceLock()` at the start. A second start quits at once and brings the first window to the front (`second-instance` event). Keep the reuse of a server that already listens on port 8088.
- **Acceptance test:** A Node test loads `main.js` with a mock `electron` module. Without the lock, the start calls `app.quit()` and creates no window. With the lock, a `second-instance` event focuses the existing window.

### Shell and Python lint in CI (`lintCi`)

- **Rank:** Maintenance model. Total 18/40 (reach 5, safety 5, speed 5, unblocks 3). Effort S. Estimate.
- **Area:** ci, tooling.
- **Code:** `.github/workflows/tests.yml`, `scripts/*.sh`, `scripts/*.py`, `server.py`, `tests/*.py`.
- **Problem:** CI runs `py_compile` and `node --check` only. These checks find syntax errors. They do not find an unquoted variable in `build-app.sh` or an unused import in `server.py`. The build and flash scripts change files in the app bundle and the data directory, so a quoting fault can do damage.
- **Goal:** Add a CI step with `shellcheck` for `scripts/*.sh` and `ruff check` for the Python files. Pin both tool versions. Fix or explicitly mark each current finding. Document the local commands in `AGENTS.md`.
- **Acceptance test:** The CI step passes on `master`. A test branch with an unquoted `$1` in `scripts/build-app.sh` fails the step.

### Dark mode for the app (`prefers-color-scheme`)

- **Rank:** Feature model. Total 17/40 (typing 0, configuration 3, harmony 4, safety 10). Effort M. Estimate.
- **Area:** app, ui.
- **Code:** `style.css`, `index.html`, `js/heatmap.js` (heatmap colors), `js/layer-sheet-ui.js` (print view).
- **Problem:** The app has only a light theme. In the evening, the bright window disturbs the work on a dark macOS desktop.
- **Goal:** Move the colors in `style.css` into CSS variables. Add a dark theme through `prefers-color-scheme: dark`. Keep the heatmap scale readable in both themes. The print view of the layer sheet stays light.
- **Acceptance test:** `tests/test_ui_smoke.py` loads the page with `--force-dark-mode` and checks the background color of `body`. A test checks that `style.css` has no color literal outside the variable block, except in the print rules.

## Priority 5

### Flash both halves in one call (`npm run flash -- both`)

- **Rank:** Maintenance model. Total 15/40 (reach 3, safety 4, speed 6, unblocks 2). Effort S. Estimate.
- **Area:** tooling, firmware.
- **Code:** `scripts/flash.py` (`main`, `SKETCHES`), `package.json`.
- **Problem:** A change of the split protocol needs a flash of both halves. The user must start `npm run flash -- L` and `npm run flash -- R` one after the other. When the user forgets the second half, the halves run different firmware versions.
- **Goal:** Accept `both` as argument. Flash the left half first, then the master. Stop before the second half when the first flash fails. Keep the NVS backup for each half. Print one summary with the result of each half.
- **Acceptance test:** A test in `tests/test_server.py` calls `flash.main(["both"])` with mock functions. It expects the order L, R, two NVS backups, and no second flash after a failed first flash.

## Deferred

The entry below is outside the priorities. It needs a hardware change first.

### Real LiPo voltage measurement

- **Rank:** Feature model. Total 17/40 (typing 5, configuration 4, harmony 4, safety 4). Effort M. Estimate.
- **Area:** feature, firmware, battery, app.
- **Code:** `firmware/dactyl_right/dactyl_right.ino` (`BAT_SENSE`, GPIO 35), `firmware/dactyl_left/dactyl_left.ino` (`BAT_SENSE`, GPIO 35), `firmware/dactyl_right/DactylSplitHid.h`, `js/serial.js` (`updateBatteryUI`, disabled).
- **Problem:** The app shows no battery level for either half. Without it the keyboard stops without a warning.
- **Decision needed:** Build an external voltage divider on `BAT_SENSE` on both halves. The code does not start before this hardware change.
- **Hardware finding:** Both boards have no divider. A measurement confirmed this. The keyboard has no battery switch.
- **Hardware plan:** On both halves, solder R1 between LiPo `+` and a middle point. Solder R2 between the middle point and GND. Connect the middle point to GPIO 35. Take `+` and GND at the JST socket of each board.
  - Two equal resistors halve the voltage: 4.2 V gives 2.1 V, which is below the 3.3 V limit of the ADC. The firmware factor is 2.
  - 2 x 100 kOhm draw about 21 uA all the time. 2 x 470 kOhm draw about 4.5 uA; then add a 100 nF capacitor from the middle point to GND.
  - Without a switch, the divider also drains the battery in deep sleep. Prefer 470 kOhm.
  - Solder only with the battery disconnected. Check for a short between `+` and GND before the first connection. Check the middle point with a multimeter: maximum 2.1 V.
  - The ESP32 ADC is inaccurate (about 5 %). Calibrate each half with a multimeter. This is an open hardware check.
- **Goal:** Read `BAT_SENSE` on both halves, forward the left battery level over ESP-NOW to the master, set the BLE battery level and show the battery level of both halves in the app.
- **Acceptance test:** A firmware test maps ADC values to a battery level and verifies split forwarding. The app shows the battery level of both halves.

## Rules for ranking

Rate each entry with one of two models. Each model has four criteria. Each criterion has a value from 0 to 10. The total score is the sum, with a maximum of 40.
Both models use the same scale. Therefore, one priority table applies to both models.
Effort does not add to the total. Give the effort as a size: S (one small pull request), M (one large pull request), L (several pull requests).

**Feature model.** Use it for an entry that changes the firmware behavior or the app:

1. **Typing:** How much does the idea help the daily typing?
2. **Configuration:** How much does it help to configure the keyboard or to find a fault?
3. **Harmony:** How many existing features does the idea use or extend?
4. **Safety:** How small is the risk for the layout, the radio link and the security? 10 means no risk.

**Maintenance model.** Use it for an entry that changes code structure, tests or tooling. The entry has no direct effect on the keyboard:

1. **Reach:** How many modules or features gain from the change?
2. **Safety:** How many bugs or regressions does the change prevent or find?
3. **Speed:** How much does the change speed up the daily work of maintainers?
4. **Unblocks:** How many other entries need this entry or become cheaper after it?

If an entry fits neither model, add a model here first. Do not reinterpret the criteria of a model.

The mark `Estimate` means that the maintainer did not rate the entry. Replace the estimate when the maintainer rates the entry.

Put a new entry in the priority that matches its total score:

| Total score | Priority |
|---|---|
| 26 or more | 2 |
| 21 to 25 | 3 |
| 16 to 20 | 4 |
| below 16 | 5 |

An entry that waits for a hardware change goes to "Deferred", whatever its score.
