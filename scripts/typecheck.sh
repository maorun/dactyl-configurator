#!/usr/bin/env bash
# Statische Typprüfung der Module mit "// @ts-check" (nur Entwicklungswerkzeug: kein Laufzeitcode, kein Build-Schritt).
# Die TypeScript-Version steht nur hier. Sie wird bei jedem Lauf per npx geladen; die App hat keine Abhängigkeit.
# Zweiter Schritt: eine Fixture mit einer unbekannten Eigenschaft muss scheitern, sonst prüft tsc nichts.
set -euo pipefail

TS_VERSION="5.9.3"
cd "$(dirname "$0")/.."

tsc() {
  npx --yes -p "typescript@${TS_VERSION}" tsc "$@"
}

echo "tsc ${TS_VERSION}: js/*.js"
tsc -p tsconfig.json

echo "tsc ${TS_VERSION}: Fixture mit unbekannter Eigenschaft muss scheitern"
if out=$(tsc -p tests/ts_fixtures/tsconfig.json 2>&1); then
  echo "FEHLER: tsc hat die Fixture akzeptiert" >&2
  exit 1
fi
if ! grep -q "TS2339.*'tapTerm'" <<<"$out"; then
  echo "FEHLER: tsc scheitert, aber nicht mit TS2339 für 'tapTerm':" >&2
  echo "$out" >&2
  exit 1
fi
echo "OK: unbekannte Eigenschaft 'tapTerm' wird gemeldet"
