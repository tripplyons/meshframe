#!/usr/bin/env bash
# Runs the tests, at most a few suites at a time on the whole machine (see heavy.py).
#
#   scripts/test.sh                 all tests
#   scripts/test.sh --quick         without the few that are tagged slow
#   scripts/test.sh -k "a matte"    those with this in their name
#
# Other options go to `blood test`.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
args=()
for a in "$@"; do
  if [[ $a == --quick ]]; then args+=(--skip-tag slow); else args+=("$a"); fi
done

exec "$root/scripts/heavy.py" blood test ${args[@]+"${args[@]}"}
