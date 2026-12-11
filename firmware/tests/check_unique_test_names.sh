#!/usr/bin/env bash
# Checks that no test name occurs twice in the given name lists (one name per line).
# Usage: check_unique_test_names.sh LIST_FILE...
# Exit code 0: all names are unique. Exit code 1: a name occurs more than once (printed).
set -e
if [ "$#" -eq 0 ]; then
  echo "Usage: $0 LIST_FILE..." >&2
  exit 2
fi
dups="$(cat "$@" | sort | uniq -d)"
if [ -n "$dups" ]; then
  echo "Duplicate test names:" >&2
  echo "$dups" >&2
  exit 1
fi
