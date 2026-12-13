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

## Priority 3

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

### Status LED modes on GPIO 22 (`ledMode`)

- **Rank:** Feature model. Total 23/40 (typing 3, configuration 5, harmony 7, safety 8). Effort M. Estimate.
- **Area:** feature, firmware, app.
- **Code:** `firmware/dactyl_right/DactylHostLeds.h`, `firmware/dactyl_right/DactylLogic.h` (`capsLed`, NVS key `caps_led`), `firmware/dactyl_left/dactyl_left.ino`, `js/config-model.js`, `index.html` (`#capsLedCheckbox`).
- **Problem:** The onboard LED on GPIO 22 can only show Caps Lock on the master. The left half does not use its LED. Without a look at the app, the user cannot see the config mode, a toggled layer or a lost split link.
- **Goal:** Replace the setting `capsLed` with `ledMode` per half: 0 off, 1 Caps Lock (master only), 2 layer other than 0, 3 config mode blinks, 4 split link down blinks (master only). Read the old NVS key `caps_led` as mode 1. The app replaces the checkbox with a select. Turn the LED off before deep sleep.
- **Acceptance test:** `firmware/tests/test_host.cpp` checks each mode with a mock pin, the migration from `caps_led` and the LED state before deep sleep. `tests/test_app_logic.js` checks that the left half does not offer modes 1 and 4.

### Mouse buttons 4 and 5 (`MOUSE_BACK`, `MOUSE_FORWARD`)

- **Rank:** Feature model. Total 22/40 (typing 6, configuration 3, harmony 7, safety 6). Effort M. Estimate.
- **Area:** feature, firmware, keymap.
- **Code:** `firmware/dactyl_right/DactylHidDescriptor.h` (mouse report, `USAGE_MAXIMUM (3)`), `firmware/dactyl_right/DactylCommon.h`, `firmware/dactyl_right/DactylSplitHid.h` (mouse mask `1..7`), `js/keycodes.js`, `server.py`.
- **Problem:** The mouse report declares only the buttons left, right and middle. The browser and Finder use button 4 and 5 for back and forward. The user must type `Cmd` + `[` instead, which differs between programs.
- **Goal:** Extend the mouse report to 5 buttons (`USAGE_MAXIMUM (5)`, 3 padding bits). Add the actions `MOUSE_BACK` and `MOUSE_FORWARD` with free codes after `0x13C`. Extend the split mouse mask to `1..31`. Increase `DACTYL_FW_VERSION`. Document in `FEATURES.md` that macOS needs a new pairing, because it caches the report map.
- **Acceptance test:** `firmware/tests/test_mouse.cpp` checks the descriptor bytes and the button bits in the report. `firmware/tests/test_split_hid.cpp` accepts mask 16 and rejects mask 32. `tests/test_app_logic.js` and `tests/test_server.py` check the codes.

### Split `DactylLogic.h` into feature headers (`logicHeaderSplit`)

- **Rank:** Maintenance model. Total 21/40 (reach 7, safety 4, speed 6, unblocks 4). Effort L. Estimate.
- **Area:** tech-debt, firmware.
- **Code:** `firmware/dactyl_right/DactylLogic.h`, `firmware/dactyl_left/DactylLeftLogic.h`, `firmware/tests/test_*.cpp`, `firmware/tests/test_logic_common.h`.
- **Problem:** Tap-hold, combos, Num Word, Keep Awake, the tapping term tune keys, the deep-sleep key and the NVS persistence live in one header. The state of each feature is a set of free global variables, for example `leaderConsumed[r][c]` and `tapToggleReleaseMs[l]`. A reset path must know each variable by name. A missed variable keeps old state after `CLEAR_STATE` or standby.
- **Goal:** Move each feature into its own header, as `DactylLeader.h`, `DactylKeyLock.h` and `DactylBleHost.h` already do. Group the state of each feature into one struct with a `reset()` method. Call all `reset()` methods from one central function, which `CLEAR_STATE`, `RELEASE_ALL` and standby use. Do the work in several pull requests, one feature for each pull request. Do not change the behavior.
- **Progress:** Num Word is extracted (`DactylNumWord.h`, `NumWordState`, `numWordReset()` called by `oslClearAll()` and standby). Keep Awake is extracted (`DactylKeepAwake.h`, `KeepAwakeState`, `keepAwakeStop()` called by `oslClearAll()` and standby). Tapping term tune is extracted (`DactylTappingTermTune.h`, `TappingTermTuneState`, `ttReset()` called by `oslClearAll()` and standby of both halves). Deep-sleep key is extracted (`DactylDeepSleep.h`, `DeepSleepKeyState`, `deepSleepClear()` called by `oslClearAll()` and standby of both halves). The cross-half combo state is extracted (`DactylCombos.h`, `ComboRemoteState`, `comboRemoteClear()` called by `oslClearAll()` and standby of both halves). The report state of the left half is extracted (`ComboReportState` with `reset()`; it stays outside `oslClearAll()` because a reset there would change the refresh of a held key). The deferred key queue of tap-hold is extracted (`DactylTapHold.h`, `DeferredKeyQueue` with `reset()`, called by `resetTapHold()`; it stays outside `oslClearAll()` as before). The per-key tap-hold state is extracted (`TapHoldState` with `reset()`, called by `resetTapHold()`; it stays outside `oslClearAll()` as before). The other combo state and the NVS persistence remain.
- **Acceptance test:** `bash firmware/tests/run_tests.sh` passes without a change of an assertion. A new test sets the state of each feature, calls the central reset and checks that each struct equals its default value. The firmware of both halves compiles with the CI FQBN.

## Priority 4

### ES modules for the web app (`esModules`)

- **Rank:** Maintenance model. Total 18/40 (reach 6, safety 5, speed 5, unblocks 2). Effort M. Estimate.
- **Area:** tech-debt, app.
- **Code:** `index.html` (`<script>` order), `app.js` (31 top-level `let`/`var`), `js/*.js`, `server.py` (`APP_MODULES`, static allowlist), `tests/test_app_logic.js` (`vm.runInContext`), `tests/test_ui_smoke.py`.
- **Problem:** All modules are classic scripts in one global scope. The order of the `<script>` tags in `index.html` is a hidden dependency. A module can read or overwrite a global of another module without a visible import. A name collision between two modules gives no error.
- **Goal:** Change each file in `js/` to an ES module with explicit `import` and `export`. Load only `app.js` with `<script type="module">`. Keep the shared state in one module with explicit accessors. Keep zero external runtime dependencies and no build step. Adapt the test loader to the modules.
- **Acceptance test:** `tests/test_ui_smoke.py` starts the page without a console error. A test fails when a file in `js/` writes a property of `window` or `globalThis`. `tests/test_app_logic.js` and `tests/test_side_profiles.js` pass without a change of an assertion.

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
