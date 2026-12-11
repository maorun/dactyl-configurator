#!/usr/bin/env bash
set -e

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN="${TMPDIR:-/tmp}/test_firmware_logic_$$"
BIN_LEFT="${TMPDIR:-/tmp}/test_left_logic_$$"
BIN_SPLIT="${TMPDIR:-/tmp}/test_split_hid_$$"
BIN_PROXY="${TMPDIR:-/tmp}/test_left_split_keyboard_$$"
trap 'rm -f "$BIN" "$BIN_LEFT" "$BIN_SPLIT" "$BIN_PROXY"' EXIT

# AddressSanitizer und UndefinedBehaviorSanitizer für alle Tests, auch für die Fuzz-Tests (parserFuzz).
# UBSan bricht beim ersten Fund ab; ASan bricht immer ab. Der Lauf endet dann mit einem Fehlercode.
SAN=("-fsanitize=address,undefined" -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1)

# Die erzeugte Aktionstabelle (DactylActions.h, js/actions.js, dactyl_actions.py) muss zu actions.json passen
python3 "$DIR/../../scripts/generate-actions.py" --check

echo "Compiling firmware unit tests with clang++ (ASan + UBSan)..."
# -I "$DIR": Host-Ersatz für HIDTypes.h (ESP32-Core ist im Host-Build nicht vorhanden)
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" -I "$DIR" "$DIR/test_firmware_logic.cpp" -o "$BIN"
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" "$DIR/test_left_logic.cpp" -o "$BIN_LEFT"
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" "$DIR/test_split_hid.cpp" -o "$BIN_SPLIT"
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" -I "$DIR" "$DIR/test_left_split_keyboard.cpp" -o "$BIN_PROXY"

echo "Running firmware unit tests..."
"$BIN"
"$BIN_LEFT"
"$BIN_SPLIT"
"$BIN_PROXY"

rm -f "$BIN" "$BIN_LEFT" "$BIN_SPLIT" "$BIN_PROXY"
echo "All firmware tests completed successfully!"
