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

### Firmware compile and size check on each pull request (`firmwareCompileCi`)

- **Rank:** Maintenance model. Total 27/40 (reach 8, safety 9, speed 5, unblocks 5). Effort S. Estimate.
- **Area:** ci, firmware, tooling.
- **Code:** `.github/workflows/tests.yml` (job `firmware-compile`, `if: github.event_name == 'workflow_dispatch'`), new `scripts/check-firmware-size.py`, `tests/test_server.py`.
- **Problem:** CI compiles the two sketches only on a manual start. A pull request can merge a firmware that does not compile. Commit `41e575c` (#161) fixed such compile errors in both sketches after they reached `master`. Also, no check reports the free space in the 1.875 MB app partition (`min_spiffs`). The firmware grows with each feature, and a full partition stops the build without a warning before.
- **Goal:** Run the job `firmware-compile` on each push and each pull request. Cache the ESP32 core `esp32:esp32@3.3.12`. Read the program size of each half from the `arduino-cli compile` output. Stop the job when the free app space is less than 64 KB, and show the free space of both halves in the job summary.
- **Acceptance test:** A pull request with a compile error in `DactylLogic.h` fails CI. A unit test gives `scripts/check-firmware-size.py` a sample `arduino-cli` output with less than 64 KB free space and expects exit code 1; with more free space it expects exit code 0.

## Priority 3

### Triple-tap action per key (`TTAPMAP`)

- **Rank:** Feature model. Total 23/40 (typing 6, configuration 4, harmony 7, safety 6). Effort M. Estimate.
- **Area:** feature, firmware, keymap, app.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`DoubleTapKey`, `resolveKeyActions`, `DTAPMAP`, `saveKeymapToNVS`, `GET_CONFIG`), `firmware/dactyl_right/DactylSplitHid.h` (`SPLIT_OP_TAP_PENDING`), `server.py` (block `[[[START_DTAPMAP]]]`), `js/editor.js` (inspector), `js/config-sync.js` (`SET_K`).
- **Problem:** A key has at most three actions: tap, hold and double-tap. A third quick tap has no own action. Rare actions, for example `DEEP_SLEEP`, `HOST_2` or a macro, need a free key or a layer.
- **Goal:** Add an optional fourth action per key (`TTAPMAP`, `0` = none). A third press within the own tapping term (`effectiveTapTerm()`) after the second release sends the triple-tap action. A key without a triple-tap action keeps its current timing. Persist the map in the NVS key `ttapmap`, include it in `keymap_crc` and in `keymapDefaultsFingerprint()` only when it has a value, and send it with `GET_CONFIG` as `TTAP_DATA:`. Keep the character order with key presses of the other half (`TAP_PENDING`). Increase `DACTYL_FW_VERSION`.
- **Acceptance test:** A firmware test sends three quick taps and expects one triple-tap action and no tap or double-tap action. Two quick taps still send the double-tap action. A key without a triple-tap action sends its double-tap action without extra delay. `tests/test_server.py` checks the codegen and the range check, and `tests/test_app_logic.js` checks the inspector field and the sync command.

### Config command parser in its own header (`DactylConfigCommands.h`)

- **Rank:** Maintenance model. Total 22/40 (reach 7, safety 5, speed 6, unblocks 4). Effort M. Estimate.
- **Area:** tech-debt, firmware, tests.
- **Code:** `firmware/dactyl_right/DactylLogic.h` (`handleConfigCommand`, lines 4866 to 5724, about 860 lines), `firmware/tests/test_firmware_logic.cpp` (13258 lines), `firmware/tests/run_tests.sh`.
- **Problem:** `DactylLogic.h` has 5919 lines. One function, `handleConfigCommand`, holds all commands in one long `if` chain. Each new setting adds a branch, the `OK`/`ERR` answer and the `GET_CONFIG` line in this function. Merge conflicts between parallel feature branches occur often in this function, and a review must read the full chain to find a missing `ERR ARGS` path.
- **Goal:** Move the command parser into `firmware/dactyl_right/DactylConfigCommands.h`. Use one table of command name, handler and source rule (`fromBle` allowed or USB only). Keep each command text, each answer and the order of `GET_CONFIG` lines unchanged. Do not change behavior.
- **Acceptance test:** All existing tests in `bash firmware/tests/run_tests.sh` pass without a change to their assertions. A new test runs each table entry with `fromBle = true` in keyboard mode and expects `ERR` for each command except `GET_INFO`. A new test checks that each table name is unique.

## Priority 4

### Authenticated split packets with a counter (`splitPacketAuth`)

- **Rank:** Feature model. Total 20/40 (typing 4, configuration 3, harmony 7, safety 6). Effort L. Estimate.
- **Area:** security, split, firmware.
- **Code:** `firmware/dactyl_right/DactylSplitHid.h` (`SplitHidEvent`, `parseSplitHidPacket`), `firmware/dactyl_right/DactylSplitCrypto.h`, `firmware/dactyl_right/dactyl_right.ino` (`onSplitDataRecv`), `firmware/dactyl_left/DactylSplitKeyboard.h`, `firmware/dactyl_right/DactylVersion.h`.
- **Problem:** The protection of the split link depends only on ESP-NOW CCMP. The ESP-IDF documentation does not state whether an encrypted peer drops an unencrypted frame from its MAC. `AGENTS.md` therefore treats keystroke injection with a spoofed left MAC as not excluded. The 4-byte packet has no sender proof and no counter, so a recorded frame can also be sent again.
- **Goal:** Add a packet counter and a short authentication tag to each split packet. Calculate the tag from the packet bytes and the counter with a key that both halves derive from `DactylSplitKey.h`. The receiver accepts a packet only with a valid tag and a counter above the last accepted counter of the current session. A new session after a reboot of a half starts with a new random session value in `SPLIT_OP_HEARTBEAT`. Keep the `SPLIT_LINK_TIMEOUT_MS` behavior. Increase `DACTYL_FW_VERSION`, because both halves need the new format.
- **Acceptance test:** `firmware/tests/test_split_hid.cpp` rejects a packet with a wrong tag, a packet with a repeated counter and a packet with the old 4-byte format. A valid packet sequence still gives the same HID events as before. A test checks that a reboot of the left half starts a new session that the master accepts.

### App start smoke test in headless Chrome (`uiSmokeTest`)

- **Rank:** Maintenance model. Total 19/40 (reach 6, safety 6, speed 4, unblocks 3). Effort S. Estimate.
- **Area:** tests, app, ci.
- **Code:** `index.html` (script tags), `server.py` (`APP_MODULES`), `app.js` (`DOMContentLoaded`), `.github/workflows/tests.yml`, new `tests/test_ui_smoke.py`.
- **Problem:** The app modules are classic scripts in one global scope. The Node tests load the modules in a `vm` context and read `index.html` only as text. No test starts the real page. A missing `<script>` tag, a wrong script order, a missing `APP_MODULES` entry or an exception at `DOMContentLoaded` is found only when the user opens the desktop app.
- **Goal:** Start `server.py` on a free port with a temporary data directory. Load `index.html` in headless Chrome (installed on the CI runner, no npm dependency). Fail the test on each uncaught exception, each console error and each static file that `server.py` refuses. Check that the editor shows layer 0 of the right half after the start.
- **Acceptance test:** The test passes on `master`. The test fails when one `<script>` tag is removed from `index.html`, and when one module name is removed from `APP_MODULES`. CI runs the test in the job `unit-tests`.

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
