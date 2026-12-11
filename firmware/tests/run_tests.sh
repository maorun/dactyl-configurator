#!/usr/bin/env bash
set -e

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/dactyl_fw_tests.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

# AddressSanitizer und UndefinedBehaviorSanitizer für alle Tests, auch für die Fuzz-Tests (parserFuzz).
# UBSan bricht beim ersten Fund ab; ASan bricht immer ab. Der Lauf endet dann mit einem Fehlercode.
SAN=("-fsanitize=address,undefined" -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1)

# Die erzeugte Aktionstabelle (DactylActions.h, js/actions.js, dactyl_actions.py) muss zu actions.json passen
python3 "$DIR/../../scripts/generate-actions.py" --check

# Themendateien der Logik-Tests (firmwareTestSplit): jede Datei ist ein eigenes Programm, das ihre
# TEST()-Einträge über test_logic_common.h / test_logic_main.h registriert. Eine neue Datei braucht nur
# den Namen hier. Reihenfolge = Reihenfolge der Ausgabe.
LOGIC_TOPICS=(actions combos config dynamic_macro host key_pairs layers leader macros mouse ota repeat tap_hold)
# Eigenständige Testprogramme (keine Themendateien); jede andere test_*.cpp muss in LOGIC_TOPICS stehen.
STANDALONE_TESTS=(left_logic left_split_keyboard split_hid)
# Eine vergessene Themendatei liefe nie.
for f in "$DIR"/test_*.cpp; do
  base="$(basename "$f" .cpp)"; topic="${base#test_}"
  case " ${STANDALONE_TESTS[*]} " in *" $topic "*) continue ;; esac
  case " ${LOGIC_TOPICS[*]} " in
    *" $topic "*) ;;
    *) echo "FEHLER: $base.cpp steht nicht in LOGIC_TOPICS (run_tests.sh)" >&2; exit 1 ;;
  esac
done
# Keine Verweise auf die entfernte Sammeldatei (firmwareTestSplit)
stale="test_firmware""_logic"
if git -C "$DIR/../.." grep -n -- "$stale" -- ':!*.log' >/dev/null 2>&1; then
  echo "FEHLER: Verweis auf die entfernte Datei $stale.cpp:" >&2
  git -C "$DIR/../.." grep -n -- "$stale" >&2
  exit 1
fi

echo "Compiling firmware unit tests with clang++ (ASan + UBSan)..."
# -I "$DIR": Host-Ersatz für HIDTypes.h (ESP32-Core ist im Host-Build nicht vorhanden)
pids=()
for topic in "${LOGIC_TOPICS[@]}"; do
  clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" -I "$DIR" "$DIR/test_$topic.cpp" -o "$WORK/logic_$topic" &
  pids+=($!)
done
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" "$DIR/test_left_logic.cpp" -o "$WORK/left_logic" &
pids+=($!)
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" "$DIR/test_split_hid.cpp" -o "$WORK/split_hid" &
pids+=($!)
clang++ -std=c++17 -Wall -Wextra "${SAN[@]}" -I "$DIR" "$DIR/test_left_split_keyboard.cpp" -o "$WORK/left_split_keyboard" &
pids+=($!)
# Auf alle Übersetzungen warten und erst danach einmal abbrechen (keine verwaisten clang++-Jobs)
compile_failed=0
for pid in "${pids[@]}"; do wait "$pid" || compile_failed=1; done
if [ "$compile_failed" -ne 0 ]; then
  echo "FEHLER: Übersetzung fehlgeschlagen" >&2
  exit 1
fi

# Jeder Testname ist über alle Themendateien eindeutig. Die Selbstprüfung zeigt, dass die Prüfung
# bei einem doppelten Namen fehlschlägt (zwei gleiche Listen).
echo "Checking test names..."
lists=()
for topic in "${LOGIC_TOPICS[@]}"; do
  "$WORK/logic_$topic" --list > "$WORK/names_$topic.txt"
  lists+=("$WORK/names_$topic.txt")
done
bash "$DIR/check_unique_test_names.sh" "${lists[@]}"
if bash "$DIR/check_unique_test_names.sh" "${lists[0]}" "${lists[0]}" 2>/dev/null; then
  echo "FEHLER: check_unique_test_names.sh erkennt einen doppelten Testnamen nicht" >&2
  exit 1
fi

echo "Running firmware unit tests..."
for topic in "${LOGIC_TOPICS[@]}"; do
  echo "--- logic tests: $topic ---"
  "$WORK/logic_$topic"
done
"$WORK/left_logic"
"$WORK/split_hid"
"$WORK/left_split_keyboard"

echo "All firmware tests completed successfully!"
