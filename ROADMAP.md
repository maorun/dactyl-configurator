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

### Text to macro steps in the macro editor (`textToMacroSteps`)

- **Rank:** Feature model. Total 30/40 (typing 6, configuration 7, harmony 8, safety 9). Effort S. Estimate.
- **Area:** feature, app, keymap.
- **Code:** `js/macros-ui.js` (step editor), `js/keycodes.js` (`DE_MAC_CHARS`, ASCII helpers), `js/config-model.js` (macro validation, `MAX_MACRO_STEPS`), `tests/test_app_logic.js`.
- **Problem:** A macro that types a word or a command needs one `tap` step for each character. For a shifted character, the user must add `down Shift`, `tap` and `up Shift` by hand. A text of 10 characters takes many clicks, and an error in one step is hard to find.
- **Goal:** Add a field "Text einfügen" to the step editor. A pure function `textToMacroSteps(text)` converts each printable ASCII character into steps for the macOS layout "U.S.". It also converts the characters of `DE_MAC_CHARS` (umlauts, `ß`, `°`) into their dead-key or `Alt` steps. The function returns the steps and a list of characters it cannot convert. The editor adds the steps only when the result fits into `MAX_MACRO_STEPS`, and else shows the number of missing slots. The change is a pending change with undo.
- **Acceptance test:** `tests/test_app_logic.js` checks `textToMacroSteps("ls -la")`, a text with `A`, `ä` and `ß`, a text with a character outside the table and a text that is longer than `MAX_MACRO_STEPS`.

### Leader prefix delay check (`leaderPrefixLint`)

- **Rank:** Feature model. Total 27/40 (typing 3, configuration 6, harmony 8, safety 10). Effort S. Estimate.
- **Area:** app, keymap.
- **Code:** `js/config-model.js` (`lintLayouts`), `js/layout-lint-ui.js`, `firmware/dactyl_right/DactylLeader.h` (`leaderHasLonger`, `LEADER_WAIT`), `tests/test_app_logic.js`.
- **Problem:** When a Leader sequence is the start of a longer sequence, the firmware waits for `leaderTimeoutMs` before it runs the short sequence. The user sees a delay of up to 5 s and thinks that the sequence does not work. The layout check does not report this case.
- **Goal:** Add the finding `leader-prefix-wait` (level `info`) to `lintLayouts`. It names the short sequence, the longer sequence and the wait time of that half. The check uses the same prefix rule as `leaderHasLonger`.
- **Acceptance test:** `tests/test_app_logic.js` checks a prefix pair on the same half (one finding with the time), the same pair on two halves (no finding) and two sequences without a common prefix (no finding). A firmware case file shared with `test_leader.cpp` gives the same prefix result in both suites.

### Tap-hold decision trace over USB (`TAPHOLD:`)

- **Rank:** Feature model. Total 27/40 (typing 3, configuration 9, harmony 8, safety 7). Effort M. Estimate.
- **Area:** feature, firmware, app, keymap.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (hold resolution, `effectiveTapTerm`, chordal hold, retro tap, `requirePriorIdleMs`), `js/serial.js` (`handleSerialLine`), `js/config-model.js` (`computeTimingRecommendations`), `index.html` (timing assistant).
- **Problem:** A Mod-Tap key that sends the wrong action gives no information about the cause. The user cannot see if the tapping term, another key, chordal hold, retro tap or the prior idle time decided the key. The timing assistant only uses press and release times.
- **Goal:** The firmware prints `TAPHOLD:{"r":n,"c":n,"res":"tap"|"hold","ms":n,"by":"term"|"key"|"chordal"|"retro"|"idle"|"release"}` for each decided Mod-Tap or Layer-Tap key. The line goes only over USB serial, never over BLE, like `MATRIX:`. The line carries no keycode. The app shows the last 20 decisions in the timing assistant and counts the causes per key.
- **Acceptance test:** `firmware/tests/test_tap_hold.cpp` checks the `by` value for each cause and that no BLE notification carries the line. `tests/test_app_logic.js` checks the parser with valid, malformed and unknown `by` values.

### Setting differences between the halves (`settingsParityLint`)

- **Rank:** Feature model. Total 26/40 (typing 2, configuration 6, harmony 8, safety 10). Effort S. Estimate.
- **Area:** app, split.
- **Code:** `js/config-model.js` (`lintLayouts`, `SETTINGS_RANGES`), `js/layout-lint-ui.js`, `FEATURES.md` ("Boot layer"), `tests/test_app_logic.js`.
- **Problem:** Some settings must have the same value on both halves. `FEATURES.md` tells the user to set the same `bootLayer` on both halves, because the layer sync can drop or switch off a boot layer of one half. Different values of `tappingTermMs`, `holdTapMode` or `oneShotTimeoutMs` give keys that act differently on each half. The layout check compares no settings.
- **Goal:** Add the finding `setting-differs` with `side: null` to `lintLayouts`. Use level `warn` for `bootLayer` and level `info` for the timing settings. Keep the list of compared settings in one table in `js/config-model.js`. The finding names the setting and both values.
- **Acceptance test:** `tests/test_app_logic.js` checks a different `bootLayer` (warning), a different `tappingTermMs` (info), equal values (no finding) and a setting that only the master has (no finding).

### Rejected split packets per reason (`splitRxReject`)

- **Rank:** Feature model. Total 26/40 (typing 2, configuration 8, harmony 8, safety 8). Effort S. Estimate.
- **Area:** split, firmware, app.
- **Code:** `firmware/dactyl_right/DactylSplitHid.h` (`parseSplitHidPacket`, `splitPacketAuth`, `SPLIT_LINK` line), `js/side-routing.js` (`describeSplitLink`), `js/config-model.js` (`SUPPORT_LINK_NUMBERS`).
- **Problem:** The master drops a packet with a wrong MAC, length, value range, tag or counter without a count. `SPLIT_LINK` shows only `rx_dropped` for a full ring. A user cannot see a replay, a spoofed sender or a key mismatch between the halves. The open hardware check for unencrypted frames has no measurement value.
- **Goal:** Let `parseSplitHidPacket` return a reason. Count the rejected packets per reason on the master (`rej_len`, `rej_range`, `rej_tag`, `rej_ctr`), saturated at `0xFFFFFFFF`. Add the counters to the `SPLIT_LINK` line and to the support report. The app shows a warning when `rej_tag` grows, because then the split keys of the halves do not agree. Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** `firmware/tests/test_split_hid.cpp` sends one packet for each reason and checks each counter. The fuzz test checks that the sum of the counters equals the number of rejected packets. `tests/test_app_logic.js` checks the parser with and without the new fields.

## Priority 3

### Redo and keyboard shortcuts for pending changes (`redoPendingChange`)

- **Rank:** Feature model. Total 25/40 (typing 0, configuration 7, harmony 8, safety 10). Effort S. Estimate.
- **Area:** app, ui.
- **Code:** `app.js` (`markPendingSync`, `undoPendingChange`), `js/editor-events.js` (key handler), `index.html` (undo drawer), `tests/test_app_logic.js`.
- **Problem:** The drawer can undo a pending change, but a wrong undo cannot be repeated. The user must edit the key again. The editor has no `Cmd` + `Z` shortcut, which each macOS program has.
- **Goal:** Keep a redo stack next to the pending changes. Each change record gets an `apply` closure next to `revert`. Clear the redo stack with each new change. Add `Cmd` + `Z` for undo and `Cmd` + `Shift` + `Z` for redo, but not while a text field or the key capture has the focus. Keep the capture of `targetLayer` at the time of the change.
- **Acceptance test:** `tests/test_app_logic.js` checks undo, redo, a new change after undo (empty redo stack) and a redo after a layer switch (the change goes to the original layer). A test checks that the shortcut does nothing in an input field.

### Gap between macro steps per macro (`macroGapMs`)

- **Rank:** Feature model. Total 25/40 (typing 4, configuration 4, harmony 8, safety 9). Effort S. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`macroTick`, `MACRO_STEP_GAP_MS`), `firmware/dactyl_right/DactylConfigCommands.h` (`cfgCmd_ADD_MACRO`), `js/macros-ui.js`, `server.py`.
- **Problem:** The macro engine sends one HID event each 5 ms (`MACRO_STEP_GAP_MS`). Some programs, for example remote desktops and web terminals, lose characters at this speed. The user can only add a `pause` step between each pair of steps, which uses the 32 step slots.
- **Goal:** Add an optional gap per macro (`5..200` ms, default 5) as an optional last value of `ADD_MACRO`. Store it in the macro NVS blob with a new version, and read the old format with 5 ms. `GET_CONFIG` sends the value. The app shows a number field in the macro editor. Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** `firmware/tests/test_macros.cpp` checks the time between two events with gap 5 and 50, the old NVS format and `ERR ARGS` for 201. `tests/test_server.py` and `tests/test_app_logic.js` check the range and the rendering.

### Reset history across restarts (`resetHistory`)

- **Rank:** Feature model. Total 25/40 (typing 2, configuration 8, harmony 7, safety 8). Effort S. Estimate.
- **Area:** firmware, app.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`resetReasonName`, `buildDiagLine`), `firmware/dactyl_right/dactyl_right.ino` and `firmware/dactyl_left/dactyl_left.ino` (`diagBootReason`, `RTC_NOINIT_ATTR`), `js/side-routing.js` (`parseDiagLine`, `describeDiag`).
- **Problem:** `GET_DIAG` shows only the reason of the last start. A `panic` or `brownout` during typing is lost when the user restarts the half once more, for example to connect USB. The user cannot see if a half restarts often.
- **Goal:** Keep the last 8 reset reasons and a start counter in an `RTC_NOINIT_ATTR` ring with a magic value and a checksum. A power-on clears the ring. Send them in an own `DIAG_HIST:` line, because `DIAG:` has a fixed buffer. The app shows the list in the diagnostics panel and in the support report.
- **Acceptance test:** `firmware/tests/test_host.cpp` checks the ring after 10 starts, the reset after power-on and a ring with a wrong checksum. `tests/test_app_logic.js` checks the parser.

### Hyper and Meh keys (`HYPER`, `MEH`)

- **Rank:** Feature model. Total 24/40 (typing 6, configuration 3, harmony 7, safety 8). Effort S. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/actions.json`, `firmware/dactyl_right/DactylLogic.h` (action dispatch, hold actions), `scripts/generate-actions.py`, `js/keycodes.js`, `server.py`.
- **Problem:** A global macOS shortcut often uses `Ctrl` + `Alt` + `Shift` + `Cmd`. A key pair holds only two codes, and a macro does not stay held. The user cannot put the four modifiers on one key or on the hold action of a Mod-Tap key.
- **Goal:** Add the actions `HYPER` (`Ctrl`, `Shift`, `Alt`, `Cmd`) and `MEH` (`Ctrl`, `Shift`, `Alt`) with the next free codes after `0x19B`. They hold the left modifiers while the key is held, also as a hold action. Both halves support them. Mark them as not repeatable. Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** `firmware/tests/test_actions.cpp` checks the modifier byte for tap and hold. `firmware/tests/test_split_hid.cpp` checks a left `HYPER` with the arbitration. `tests/test_app_logic.js` and `tests/test_server.py` check the codes from `actions.json`.

### Leader sequences and key overrides on the layer sheet (`layerSheetExtras`)

- **Rank:** Feature model. Total 24/40 (typing 2, configuration 4, harmony 8, safety 10). Effort S. Estimate.
- **Area:** app, ui.
- **Code:** `js/layer-sheet-ui.js` (`buildLayerSheet`, combo list), `js/config-model.js`, `tests/test_app_logic.js`.
- **Problem:** The printable layer sheet lists the layers and the combos. It does not list the Leader sequences or the key overrides. These actions are not visible on the key matrix, so the user forgets them first.
- **Goal:** Add a section for the Leader sequences of each half (keys and action) and a section for the key overrides of the master (trigger, modifiers, result, layers) to the sheet. Leave out an empty section. Use the labels of the US layout.
- **Acceptance test:** `tests/test_app_logic.js` checks the sheet data with two Leader sequences and one override, and without both (no section).

### Negotiated BLE connection parameters (`bleConnParams`)

- **Rank:** Feature model. Total 24/40 (typing 1, configuration 7, harmony 7, safety 9). Effort S. Estimate.
- **Area:** firmware, app.
- **Code:** `firmware/dactyl_right/DactylBleComposite.h` (GAP events), `firmware/dactyl_right/DactylHidDescriptor.h` (`BLE_CONN_ACTIVE_*`, `BLE_CONN_STANDBY_*`), `firmware/dactyl_right/DactylLogic.h` (`buildDiagLine`), `js/side-routing.js`.
- **Problem:** The master requests fast parameters when typing and slave latency in standby. macOS can accept or change these values. The user cannot see the value that macOS really uses, so a slow key response after standby has no clear cause.
- **Goal:** Store the interval, the latency and the timeout from the last `ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT`. Send them in an own `BLE_CONN:` line over USB serial and in `GET_DIAG` in config mode. The app shows them in the diagnostics panel next to the requested values.
- **Acceptance test:** `firmware/tests/test_host.cpp` checks the line after a simulated GAP event and before the first event (no line). `tests/test_app_logic.js` checks the parser and the display of requested and real values.

### Minus as underscore in Caps Word (`capsWordMinus`)

- **Rank:** Feature model. Total 23/40 (typing 5, configuration 3, harmony 7, safety 8). Effort S. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylOneShot.h` (`capsWordContinues`, `oneShotModsForInput`), `firmware/dactyl_right/DactylLogic.h` (settings, NVS), `js/config-model.js`, `server.py`.
- **Problem:** Caps Word continues for letters, digits, `_`, `Backspace` and `Delete`. A `-` ends Caps Word. For a constant like `MAX_MACRO_STEPS`, the user must hold `Shift` for each underscore.
- **Goal:** Add the setting `capsWordMinus` (0 = off, default; 1 = on) on the master. When on, a `-` in Caps Word gets `Shift`, so the host receives `_`, and Caps Word continues. Add the command `SET_CAPS_WORD_MINUS 0|1` and the NVS key `cw_minus`. The left half sends no new op, because the master keeps the Caps Word state.
- **Acceptance test:** `firmware/tests/test_repeat.cpp` checks `MAX-STEP` with the setting on (shifted `-`, Caps Word stays on) and off (Caps Word ends). `firmware/tests/test_split_hid.cpp` checks a left `-`.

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

### Caps Word idle time setting (`capsWordIdleMs`)

- **Rank:** Feature model. Total 23/40 (typing 4, configuration 3, harmony 7, safety 9). Effort S. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylOneShot.h` (`CAPS_WORD_IDLE_MS`), `firmware/dactyl_right/DactylLogic.h` (settings, NVS), `js/config-model.js` (`SETTINGS_RANGES`), `server.py`.
- **Problem:** Caps Word ends after 5000 ms without a key press. The time is a constant. A user who thinks while typing a long constant name loses Caps Word, and a user who forgets Caps Word gets capital letters 5 s later.
- **Goal:** Add the setting `capsWordIdleMs` (0 = no timeout, `1000..30000`, default 5000) on the master with the command `SET_CAPS_WORD_IDLE <ms>` and the NVS key `cw_idle`. Send the value in the `AUTO_MOUSE:` line or an own line, because `DEVICE_INFO` has no byte reserve. The full sync sends it as an optional step.
- **Acceptance test:** `firmware/tests/test_repeat.cpp` checks the end after the set time, no end with 0 and `ERR ARGS` for 500. `tests/test_server.py` and `tests/test_app_logic.js` check the range.

### Warning before quit with unsynced changes (`quitGuard`)

- **Rank:** Feature model. Total 23/40 (typing 0, configuration 7, harmony 6, safety 10). Effort S. Estimate.
- **Area:** app, ui.
- **Code:** `main.js` (window `close`, `before-quit`), `app.js` (pending changes), `tests/test_main_single_instance.js`.
- **Problem:** The app keeps pending changes in memory until a sync. When the user quits the app with `Cmd` + `Q`, all pending changes are lost without a question.
- **Goal:** The renderer reports the number of pending changes to `main.js` through a preload channel. When the number is above 0, `main.js` shows a dialog with "Beenden" and "Abbrechen" before the window closes. Keep the stop of `server.py` in `before-quit` after the choice.
- **Acceptance test:** A Node test with the mock electron module checks: 0 pending changes quits at once, 3 pending changes show the dialog, and "Abbrechen" calls `preventDefault`.

### Automatic USB reconnect (`serialAutoReconnect`)

- **Rank:** Feature model. Total 23/40 (typing 0, configuration 7, harmony 7, safety 9). Effort S. Estimate.
- **Area:** app, split.
- **Code:** `js/serial.js` (connect and disconnect), `navigator.serial` (`connect` event, `getPorts()`), `js/side-routing.js`.
- **Problem:** After a replug of the USB cable or a restart of a half, the user must click "Verbinden" again and select the port. The live monitor and the matrix test stop until then.
- **Goal:** Listen to the `connect` event of `navigator.serial`. When a port that the app knew before returns, open it again and send `GET_INFO`. Connect it only when `DEVICE_INFO.side` matches the half of the port before. Do not reconnect during a flash.
- **Acceptance test:** `tests/test_app_logic.js` checks the pure decision function: a known port with the same side connects, a port with another side does not connect, and a port during a flash does not connect.

### Status LED modes on GPIO 22 (`ledMode`)

- **Rank:** Feature model. Total 23/40 (typing 3, configuration 5, harmony 7, safety 8). Effort M. Estimate.
- **Area:** feature, firmware, app.
- **Code:** `firmware/dactyl_right/DactylHostLeds.h`, `firmware/dactyl_right/DactylLogic.h` (`capsLed`, NVS key `caps_led`), `firmware/dactyl_left/dactyl_left.ino`, `js/config-model.js`, `index.html` (`#capsLedCheckbox`).
- **Problem:** The onboard LED on GPIO 22 can only show Caps Lock on the master. The left half does not use its LED. Without a look at the app, the user cannot see the config mode, a toggled layer or a lost split link.
- **Goal:** Replace the setting `capsLed` with `ledMode` per half: 0 off, 1 Caps Lock (master only), 2 layer other than 0, 3 config mode blinks, 4 split link down blinks (master only). Read the old NVS key `caps_led` as mode 1. The app replaces the checkbox with a select. Turn the LED off before deep sleep.
- **Acceptance test:** `firmware/tests/test_host.cpp` checks each mode with a mock pin, the migration from `caps_led` and the LED state before deep sleep. `tests/test_app_logic.js` checks that the left half does not offer modes 1 and 4.

### Keep pending changes after a restart of the app (`pendingPersist`)

- **Rank:** Feature model. Total 23/40 (typing 0, configuration 8, harmony 7, safety 8). Effort M. Estimate.
- **Area:** app, server.
- **Code:** `app.js` (`markPendingSync`, server save), `server.py` (`/api/config`), `js/config-sync.js`.
- **Problem:** The app saves the config to `current_config.json`, but the list of pending changes lives only in memory. After a crash or a restart of the app, the app does not know which edits the device does not have yet. The stale layout banner shows only a difference to the device, not the list.
- **Goal:** Store a list of the pending change titles and a flag per type (keys, combos, pairs, macros, settings) next to the config of each half. Revert closures cannot be stored, so restored records have no undo. After a restart, the app shows the restored records and requests a full sync for the flagged types.
- **Acceptance test:** `tests/test_server.py` checks the save and load of the list. `tests/test_app_logic.js` checks that the restored flags give the same sync steps as before the restart.

### NVS space estimate before a sync (`nvsEstimate`)

- **Rank:** Feature model. Total 23/40 (typing 0, configuration 7, harmony 8, safety 8). Effort M. Estimate.
- **Area:** app, firmware.
- **Code:** `js/serial.js` (`checkNvsHeadroom`), `js/side-routing.js` (`nvsFillWarning`, `NVS_FREE_WARN_ENTRIES`), `firmware/dactyl_right/DactylLogic.h` (NVS keys and blob sizes), `tests/test_app_logic.js`.
- **Problem:** The warning before a sync uses a fixed limit of 40 free entries. A sync can still fail with `ERR NVS` when it writes more entries than are free. A sync with large macros fails, and a sync of one key gets a needless warning.
- **Goal:** Add a pure function that computes the number of NVS entries (32 bytes each, including the blob overhead) for each blob of the sync from the config. Compare the difference to the stored blobs with `nvs_free` and warn only when the sync does not fit. Keep the blob sizes in a table that a firmware test also reads.
- **Acceptance test:** `tests/test_app_logic.js` checks the estimate for an empty config, for 16 full macros and for one key change. A firmware test compares the table with the real `putBytes` sizes in `ArduinoMock.h`.

### Auto Shift off per key (`AUTOSHIFTOFFMAP`)

- **Rank:** Feature model. Total 23/40 (typing 5, configuration 4, harmony 7, safety 7). Effort M. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`autoShiftModeAllows`, per-key maps, NVS), `firmware/dactyl_right/DactylConfigCommands.h`, `js/editor.js` (inspector), `server.py`.
- **Problem:** Auto Shift uses one mode for the whole half. A key that the user holds often, for example `-` in a terminal or a digit in a game, gets `Shift` against the wish of the user. The only choice is a different mode for all keys.
- **Goal:** Add a bit per key that turns off Auto Shift for this key on all layers. Add the command `SET_KAS <r> <c> 0|1` (RAM only), the NVS key `asoffmap` and the field in `GET_CONFIG`. Write the key before `keymap_crc`, like `ttapmap`. The inspector shows a checkbox.
- **Acceptance test:** `firmware/tests/test_tap_hold.cpp` checks a marked key (no wait, no Shift) and an unmarked key in the same mode. `tests/test_server.py` and `tests/test_app_logic.js` check the rendering and the sync steps.

### Check the ESP32 core version before a flash (`coreVersionCheck`)

- **Rank:** Feature model. Total 22/40 (typing 0, configuration 7, harmony 6, safety 9). Effort S. Estimate.
- **Area:** server, firmware.
- **Code:** `server.py` (`flash_firmware`, `find_arduino_cli`), `scripts/flash.py`, `.github/workflows/tests.yml` (`esp32:esp32@3.3.12`), `tests/test_server.py`.
- **Problem:** CI compiles with `esp32:esp32@3.3.12`. A local flash uses the core that `arduino-cli` has installed. Another core version can change the BLE stack or the partition size, so the local firmware differs from the tested firmware without a notice.
- **Goal:** Read `arduino-cli core list --format json` before the compile. Keep the pinned version in one constant that CI and the server read. When the version differs, write a warning into the flash log and the NDJSON stream. Stop the flash only when the core is missing.
- **Acceptance test:** `tests/test_server.py` checks the parser of the core list with the pinned version (no warning), another version (warning) and no core (error). A test checks that the workflow file uses the same version as the constant.

### Mouse buttons 4 and 5 (`MOUSE_BACK`, `MOUSE_FORWARD`)

- **Rank:** Feature model. Total 22/40 (typing 6, configuration 3, harmony 7, safety 6). Effort M. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylHidDescriptor.h` (mouse report, `USAGE_MAXIMUM (3)`), `firmware/dactyl_right/DactylCommon.h`, `firmware/dactyl_right/DactylSplitHid.h` (mouse mask `1..7`), `js/keycodes.js`, `server.py`.
- **Problem:** The mouse report declares only the buttons left, right and middle. The browser and Finder use button 4 and 5 for back and forward. The user must type `Cmd` + `[` instead, which differs between programs.
- **Goal:** Extend the mouse report to 5 buttons (`USAGE_MAXIMUM (5)`, 3 padding bits). Add the actions `MOUSE_BACK` and `MOUSE_FORWARD` with free codes after `0x13C`. Extend the split mouse mask to `1..31`. Increase `DACTYL_FW_VERSION`. Document in `FEATURES.md` that macOS needs a new pairing, because it caches the report map.
- **Acceptance test:** `firmware/tests/test_mouse.cpp` checks the descriptor bytes and the button bits in the report. `firmware/tests/test_split_hid.cpp` accepts mask 16 and rejects mask 32. `tests/test_app_logic.js` and `tests/test_server.py` check the codes.

### Forget one BLE host slot (`CLEAR_HOST_BOND`)

- **Rank:** Feature model. Total 22/40 (typing 2, configuration 7, harmony 7, safety 6). Effort M. Estimate.
- **Area:** feature, firmware, app.
- **Code:** `firmware/dactyl_right/DactylBleHost.h`, `firmware/dactyl_right/dactyl_right.ino` (Bluedroid stop, bonds in the NVS), `firmware/dactyl_right/DactylConfigCommands.h`, `js/serial.js` (`BLE_HOST:`).
- **Problem:** A new pairing of a host slot needs the removal of the bond on the Mac and on the keyboard. The keyboard has no command to remove the bond of one slot. After a change of the report map (see `AGENTS.md`), the user can only clear the whole NVS.
- **Goal:** Add the USB-only command `CLEAR_HOST_BOND <1..3>` (`usbOnly = true`). It removes the bonds of the static address of that slot with `esp_ble_remove_bond_device`, keeps the bonds of the other slots and restarts BLE. The app shows a button per slot in the diagnostics panel with a confirm dialog.
- **Acceptance test:** `firmware/tests/test_config.cpp` checks `ERR FORBIDDEN` over BLE, `ERR ARGS` for slot 4 and the call of the bond removal for the right address with a mock.

### Lossy radio simulation test for the split link (`splitLossSim`)

- **Rank:** Maintenance model. Total 22/40 (reach 6, safety 9, speed 4, unblocks 3). Effort M. Estimate.
- **Area:** tests, split.
- **Code:** `firmware/tests/test_split_hid.cpp`, `firmware/tests/test_left_split_keyboard.cpp`, `firmware/dactyl_left/DactylLeftLogic.h` (send queue), `firmware/dactyl_right/DactylSplitHid.h` (`SplitArbitratedKeyboard`, link timeout).
- **Problem:** The tests check the send queue and the master parser with single events. No test runs the left half and the master together over a channel that loses, delays or repeats packets. A stuck key after a lost release is the worst split fault for daily typing.
- **Goal:** Add a host test that connects `DactylSplitKeyboard` and the master through a simulated channel with a fixed random seed. The channel drops, delays and duplicates packets. The test types a fixed text with modifiers and Mod-Tap keys and checks the final HID report.
- **Acceptance test:** With a loss of 20 % and seeds 1..100, the final report holds no key and the master never sends a key that the left half did not press. A test with a link loss longer than `SPLIT_LINK_TIMEOUT_MS` checks the `RELEASE_ALL` path.

### Notes per key in the editor (`keyNote`)

- **Rank:** Feature model. Total 21/40 (typing 0, configuration 5, harmony 6, safety 10). Effort S. Estimate.
- **Area:** app, server, ui.
- **Code:** `js/editor.js` (inspector), `js/config-model.js` (validation, normalization), `server.py` (config validation), `js/layer-sheet-ui.js`.
- **Problem:** The user cannot record why a key has an action, for example "Hyper for Raycast". After some weeks the reason is lost, and the user removes a key that a program needs.
- **Goal:** Add an optional `note` (up to 80 characters) to each key cell. The note stays in the app config and never goes to the firmware. The inspector shows a text field, and the layer sheet shows the note as a small line. The server validates the length and the type.
- **Acceptance test:** `tests/test_server.py` checks the rejection of a note with 81 characters and of a non-string note. `tests/test_app_logic.js` checks that the sync steps do not change with a note.

### Default base layer key (`DF_0` .. `DF_7`)

- **Rank:** Feature model. Total 21/40 (typing 5, configuration 4, harmony 6, safety 6). Effort M. Estimate.
- **Area:** feature, firmware, keymap, split.
- **Code:** `firmware/dactyl_right/actions.json`, `firmware/dactyl_right/DactylLogic.h` (layer resolution, transparent fallback to layer 0), `firmware/dactyl_right/DactylSplitHid.h` (`SPLIT_OP_LAYER_STATE`), `js/keycodes.js`, `server.py`.
- **Problem:** A transparent key always falls back to layer 0. A user with two base layouts, for example QWERTY and Colemak, must copy each other layer, or must use `TG_n` and lose the fallback. `bootLayer` only toggles a layer at start.
- **Goal:** Add the actions `DF_0` .. `DF_7` with free codes. A press sets the base layer of both halves through the layer sync and stores it in the NVS key `df_layer`. Transparent keys fall back to this base layer. `TG_0` and `CLEAR_STATE` keep the base layer. Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** `firmware/tests/test_layers.cpp` checks the fallback after `DF_2`, the NVS value after a restart and the layer sync to the other half. `tests/test_app_logic.js` checks the layer graph of `lintLayouts` with a `DF_n` key.

### Schema version for the config files (`configSchemaVersion`)

- **Rank:** Maintenance model. Total 21/40 (reach 6, safety 7, speed 4, unblocks 4). Effort M. Estimate.
- **Area:** tech-debt, server, app.
- **Code:** `server.py` (`/api/config`, config validation, backups, profiles), `js/config-model.js` (normalization), `default_config.json`, `default_config_left.json`.
- **Problem:** The config files have no version. The normalization fills missing fields with defaults on each load, also for old backups and profiles. A field that changes its meaning cannot be migrated, because the code cannot see which format a file has.
- **Goal:** Add the field `schemaVersion` to each config, backup and profile. Add one list of migration functions in `server.py`, one for each version step. The server migrates a file on read and writes the current version. The app rejects a config with a higher version than it knows.
- **Acceptance test:** `tests/test_server.py` migrates a file without a version and a file of each older version and compares the result with a reference file. A test checks that a file with a higher version gives HTTP 400.

### Split `DactylLogic.h` into feature headers (`logicHeaderSplit`)

- **Rank:** Maintenance model. Total 21/40 (reach 7, safety 4, speed 6, unblocks 4). Effort L. Estimate.
- **Area:** tech-debt, firmware.
- **Code:** `firmware/dactyl_right/DactylLogic.h`, `firmware/dactyl_left/DactylLeftLogic.h`, `firmware/tests/test_*.cpp`, `firmware/tests/test_logic_common.h`.
- **Problem:** Tap-hold, combos, Num Word, Keep Awake, the tapping term tune keys, the deep-sleep key and the NVS persistence live in one header. The state of each feature is a set of free global variables, for example `leaderConsumed[r][c]` and `tapToggleReleaseMs[l]`. A reset path must know each variable by name. A missed variable keeps old state after `CLEAR_STATE` or standby.
- **Goal:** Move each feature into its own header, as `DactylLeader.h`, `DactylKeyLock.h` and `DactylBleHost.h` already do. Group the state of each feature into one struct with a `reset()` method. Call all `reset()` methods from one central function, which `CLEAR_STATE`, `RELEASE_ALL` and standby use. Do the work in several pull requests, one feature for each pull request. Do not change the behavior.
- **Progress:** Num Word is extracted (`DactylNumWord.h`, `NumWordState`, `numWordReset()` called by `oslClearAll()` and standby). Keep Awake is extracted (`DactylKeepAwake.h`, `KeepAwakeState`, `keepAwakeStop()` called by `oslClearAll()` and standby). Tapping term tune is extracted (`DactylTappingTermTune.h`, `TappingTermTuneState`, `ttReset()` called by `oslClearAll()` and standby of both halves). Deep-sleep key is extracted (`DactylDeepSleep.h`, `DeepSleepKeyState`, `deepSleepClear()` called by `oslClearAll()` and standby of both halves). The cross-half combo state is extracted (`DactylCombos.h`, `ComboRemoteState`, `comboRemoteClear()` called by `oslClearAll()` and standby of both halves). The report state of the left half is extracted (`ComboReportState` with `reset()`; it stays outside `oslClearAll()` because a reset there would change the refresh of a held key). The deferred key queue of tap-hold is extracted (`DactylTapHold.h`, `DeferredKeyQueue` with `reset()`, called by `resetTapHold()`; it stays outside `oslClearAll()` as before). The per-key tap-hold state is extracted (`TapHoldState` with `reset()`, called by `resetTapHold()`; it stays outside `oslClearAll()` as before). The combo runtime state (`ComboRuntimeState`) and the press layer (`ComboPressState`) are extracted with `reset()`; both stay outside `oslClearAll()` because a reset there would change when a held combo ends. The NVS persistence remains.
- **Acceptance test:** `bash firmware/tests/run_tests.sh` passes without a change of an assertion. A new test sets the state of each feature, calls the central reset and checks that each struct equals its default value. The firmware of both halves compiles with the CI FQBN.

## Priority 4

### Image export of a layer (`layoutImageExport`)

- **Rank:** Feature model. Total 20/40 (typing 0, configuration 4, harmony 6, safety 10). Effort S. Estimate.
- **Area:** app, ui.
- **Code:** `js/layer-sheet-ui.js` (`buildLayerSheet`), `js/editor.js` (matrix render), `js/side-profiles.js` (key positions).
- **Problem:** The user can print the layer sheet, but cannot save one layer as an image for a note, a chat or the README. A screenshot also shows the app frame and the inspector.
- **Goal:** Add a button "Als SVG speichern" for the active layer. A pure function builds an SVG with the key positions of both halves, the labels and the layer name. Use the same labels as the layer sheet. The export needs no network access.
- **Acceptance test:** `tests/test_app_logic.js` checks that the SVG has one key element for each physical key of both halves, no element for `R4C0` and `R5C5`, and escaped text for a label with `<`. `xmllint` accepts the output.

### Mark own JavaScript with type checks (`tsCheck`)

- **Rank:** Maintenance model. Total 20/40 (reach 7, safety 7, speed 4, unblocks 2). Effort M. Estimate.
- **Area:** tests, tech-debt, app.
- **Code:** `js/*.js`, `app.js`, `main.js`, `.github/workflows/tests.yml`, `package.json`.
- **Problem:** The app has no static type check. A wrong field name, for example `tapTerm` against `tapTermMs`, shows only at runtime. The tests find it only when a test covers that path.
- **Goal:** Add `// @ts-check` and JSDoc types to the DOM-free modules first, starting with `js/config-model.js` and `js/keycodes.js`. Run `tsc --noEmit --allowJs` with a pinned TypeScript version in CI, as a development tool only. Keep zero runtime dependencies and no build step.
- **Acceptance test:** The CI job fails when a typed module reads an unknown property of a typed object. The job passes on the current code.

### Reset a half from the app (`resetConfigUi`)

- **Rank:** Feature model. Total 19/40 (typing 0, configuration 6, harmony 7, safety 6). Effort S. Estimate.
- **Area:** app, firmware.
- **Code:** `js/serial.js`, `js/diagnostics-ui.js`, `firmware/dactyl_right/DactylConfigCommands.h` (`RESET_CONFIG`), `server.py` (`/api/nvs_backups`).
- **Problem:** The firmware has `RESET_CONFIG`, but the app has no button for it. After a broken layout, the user must type the command in a serial monitor, without a backup first.
- **Goal:** Add a button "Auf Standard zurücksetzen" for the active half in the diagnostics panel. Before the command, the app stores an automatic backup of the app config. The dialog names the half and tells the user that the Mac bond stays. Send the command only over USB.
- **Acceptance test:** `tests/test_app_logic.js` checks the order: backup first, then `RESET_CONFIG`, no command after "Abbrechen", and no command over BLE.

### Non-blocking server during a flash (`threadedServer`)

- **Rank:** Feature model. Total 19/40 (typing 0, configuration 7, harmony 6, safety 6). Effort M. Estimate.
- **Area:** server, app.
- **Code:** `server.py` (`socketserver.TCPServer`, `with_usb_lock`, `/api/save_and_flash&stream=1`), `tests/test_server.py`.
- **Problem:** The server handles one request at a time. A flash takes about one minute and streams the log. During this time, `/api/status`, `/api/config` and the static files wait. The app shows no backup list and cannot save a config.
- **Goal:** Use `socketserver.ThreadingMixIn` with daemon threads. Keep one lock for all writes of config, backup and profile files, and keep `with_usb_lock` for the serial port. A second flash request during a flash returns HTTP 409.
- **Acceptance test:** `tests/test_server.py` starts a flash with a mock `arduino-cli` that waits 2 s and checks that `/api/status` answers within 200 ms. A second flash gets 409. Two parallel config writes give a valid file.

### ES modules for the web app (`esModules`)

- **Rank:** Maintenance model. Total 18/40 (reach 6, safety 5, speed 5, unblocks 2). Effort M. Estimate.
- **Area:** tech-debt, app.
- **Code:** `index.html` (`<script>` order), `app.js` (31 top-level `let`/`var`), `js/*.js`, `server.py` (`APP_MODULES`, static allowlist), `tests/test_app_logic.js` (`vm.runInContext`), `tests/test_ui_smoke.py`.
- **Problem:** All modules are classic scripts in one global scope. The order of the `<script>` tags in `index.html` is a hidden dependency. A module can read or overwrite a global of another module without a visible import. A name collision between two modules gives no error.
- **Goal:** Change each file in `js/` to an ES module with explicit `import` and `export`. Load only `app.js` with `<script type="module">`. Keep the shared state in one module with explicit accessors. Keep zero external runtime dependencies and no build step. Adapt the test loader to the modules.
- **Acceptance test:** `tests/test_ui_smoke.py` starts the page without a console error. A test fails when a file in `js/` writes a property of `window` or `globalThis`. `tests/test_app_logic.js` and `tests/test_side_profiles.js` pass without a change of an assertion.

### Security headers for the local server (`securityHeaders`)

- **Rank:** Maintenance model. Total 17/40 (reach 6, safety 7, speed 2, unblocks 2). Effort S. Estimate.
- **Area:** server, security.
- **Code:** `server.py` (`send_json`, static serving, no-cache headers), `index.html` (inline styles), `tests/test_server.py`.
- **Problem:** The server checks `Host` and `Origin`, but it sends no `Content-Security-Policy` and no `X-Content-Type-Options`. When a config field with HTML text reaches the DOM through a wrong `innerHTML`, the browser runs it without a second line of defense.
- **Goal:** Send `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer` and a CSP with `default-src 'self'` for each response. Move the inline styles of `index.html` into `style.css`, or allow them with a hash. Keep Web Bluetooth and Web Serial working.
- **Acceptance test:** `tests/test_server.py` checks the headers on HTML, JS and JSON responses. `tests/test_ui_smoke.py` starts the page without a CSP violation in the console.

### Split `config-model.js` by domain (`configModelSplit`)

- **Rank:** Maintenance model. Total 17/40 (reach 5, safety 3, speed 6, unblocks 3). Effort M. Estimate.
- **Area:** tech-debt, app.
- **Code:** `js/config-model.js` (4032 lines, 238 functions), `index.html`, `server.py` (`APP_MODULES`), `tests/test_app_logic.js`.
- **Problem:** One file holds the validation, the normalization, the layout diff, the layout profiles, the layout check, the layer overview, the cheat sheet, the practice mode and the typing statistics. A change in one domain touches a file that each feature branch also changes. This causes merge conflicts and makes a review slow.
- **Goal:** Move each section of `config-model.js` into its own DOM-free module, for example `js/config-validate.js`, `js/layout-diff.js`, `js/layout-lint.js`, `js/cheat-sheet.js` and `js/practice.js`. Keep `config-model.js` for limits, validation and normalization. Do this after `esModules`, so that each new module has explicit imports.
- **Acceptance test:** `node tests/test_app_logic.js` passes with the same number of tests and without a change of an assertion. `tests/test_ui_smoke.py` starts the page without a console error. A test checks that no module in `js/` has more than 1500 lines.

### Dark mode for the app (`prefers-color-scheme`)

- **Rank:** Feature model. Total 17/40 (typing 0, configuration 3, harmony 4, safety 10). Effort M. Estimate.
- **Area:** app, ui.
- **Code:** `style.css`, `index.html`, `js/heatmap.js` (heatmap colors), `js/layer-sheet-ui.js` (print view).
- **Problem:** The app has only a light theme. In the evening, the bright window disturbs the work on a dark macOS desktop.
- **Goal:** Move the colors in `style.css` into CSS variables. Add a dark theme through `prefers-color-scheme: dark`. Keep the heatmap scale readable in both themes. The print view of the layer sheet stays light.
- **Acceptance test:** `tests/test_ui_smoke.py` loads the page with `--force-dark-mode` and checks the background color of `body`. A test checks that `style.css` has no color literal outside the variable block, except in the print rules.

### Static type check for `server.py` (`mypyServer`)

- **Rank:** Maintenance model. Total 16/40 (reach 4, safety 6, speed 4, unblocks 2). Effort S. Estimate.
- **Area:** tests, tech-debt, server.
- **Code:** `server.py`, `scripts/*.py`, `dactyl_actions.py`, `.github/workflows/tests.yml`, `ruff.toml`.
- **Problem:** `ruff` finds style faults, but no type faults. `server.py` has 2584 lines with many dictionaries from JSON. A wrong type in a validation path shows only at runtime as HTTP 500.
- **Goal:** Add type hints to the public functions of `server.py`. Run `mypy` with a pinned version in CI, like `ruff`. Start with `--check-untyped-defs` for `server.py` only, and add the scripts later.
- **Acceptance test:** The CI job fails when a test function passes a `str` to a function that expects an `int`. The job passes on the current code.

### Split `DactylSplitHid.h` by topic (`splitHidHeaderSplit`)

- **Rank:** Maintenance model. Total 16/40 (reach 5, safety 3, speed 5, unblocks 3). Effort M. Estimate.
- **Area:** tech-debt, firmware, split.
- **Code:** `firmware/dactyl_right/DactylSplitHid.h` (2690 lines: ops, parser, authentication, receive ring, arbitration, link status), `firmware/dactyl_left/DactylSplitKeyboard.h`, `firmware/tests/test_split_hid.cpp`.
- **Problem:** The split protocol, the packet authentication, the receive ring, the arbitration and the link status live in one header. A change of the link status touches the same file as a new op. The file is hard to review and causes merge conflicts.
- **Goal:** Move the parts into `DactylSplitOps.h`, `DactylSplitAuth.h`, `DactylSplitRx.h`, `DactylSplitArbiter.h` and `DactylSplitLink.h`. Keep `DactylSplitHid.h` as the include that both sketches use. Do not change the behavior or the wire format.
- **Acceptance test:** `bash firmware/tests/run_tests.sh` passes without a change of an assertion. Both sketches compile with the CI FQBN. A test checks that no new header has more than 800 lines.

## Priority 5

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
