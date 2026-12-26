#!/usr/bin/env bash
# Runs the tests, at most a few suites at a time on the whole machine (see heavy.py).
#
#   scripts/test.sh                 all tests
#   scripts/test.sh --quick         without the few that are tagged slow
#   scripts/test.sh -k "a matte"    those with this in their name
#
# Other options go to `blood test`.
#
# On macOS the tests run in a copy of the package, in .test. Blood remembers which tests passed only when
# it can read all of the folder that the libraries come from, and Homebrew's holds files that are too large
# for it. The copy has just the libraries that meshframe uses.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
args=()
for a in "$@"; do
  if [[ $a == --quick ]]; then args+=(--skip-tag slow); else args+=("$a"); fi
done

brew=""
for dir in /opt/homebrew/lib /usr/local/lib; do
  if [[ -e $dir/libluajit-5.1.dylib ]]; then brew=$dir; break; fi
done
# --update writes into the package, which must be the real one.
if [[ -n $brew && " $* " != *" --update "* ]]; then
  copy="$root/.test"
  mkdir -p "$copy/libs"
  for lib in luajit-5.1 freetype avfilter avformat avcodec swscale swresample avutil; do
    from="$brew/lib$lib.dylib"
    to="$copy/libs/lib$lib.dylib"
    cmp -s "$from" "$to" || cp -fL "$from" "$to"
  done
  rsync -a --delete src native skills package.lock "$copy/"
  sed 's|ld_flags: \["-L/opt/homebrew/lib", "-L/usr/local/lib"\]|lib_dirs: ["libs"]|' package.blood > "$copy/package.new"
  grep -q 'lib_dirs: \["libs"\]' "$copy/package.new" || { echo "package.blood has no ld_flags that this script knows" >&2; exit 1; }
  cmp -s "$copy/package.new" "$copy/package.blood" || cp "$copy/package.new" "$copy/package.blood"
  cd "$copy"
fi
exec "$root/scripts/heavy.py" blood test ${args[@]+"${args[@]}"}
