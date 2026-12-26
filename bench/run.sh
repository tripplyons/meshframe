#!/usr/bin/env bash
# Times exports of the benchmark projects. Run from anywhere, after
# bench/make-media.sh:
#
#   bench/run.sh [CLI...]
#
# Prints the median of RUNS exports (default 5) for each program and project.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
# Timings mean little while other work runs.
[[ -n ${MESHFRAME_HEAVY:-} ]] || exec "$root/scripts/heavy.py" --alone "$0" "$@"
[[ $# -gt 0 ]] || set -- "$root/bin/standalone/meshframe-cli"
runs="${RUNS:-5}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
# A private folder, so an open session never answers instead.
export MESHFRAME_RUNTIME_DIR="$tmp/run"
TIMEFORMAT=%R

for project in "$root"/bench/projects/*.mfproj; do
  for ((i = 0; i < runs; i++)); do
    n=0
    for cli in "$@"; do
      n=$((n + 1))
      { time "$cli" --no-save --project "$project" export "$tmp/out.mp4" wait=true >/dev/null; } 2>>"$tmp/$n"
    done
  done
  n=0
  for cli in "$@"; do
    n=$((n + 1))
    printf '%-12s %s s  %s\n' "$(basename "$project" .mfproj)" "$(sort -n "$tmp/$n" | sed -n "$((runs / 2 + 1))p")" "$cli"
    rm "$tmp/$n"
  done
done
