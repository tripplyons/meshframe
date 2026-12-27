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
# for it. The copy has just the libraries that meshframe uses. Blood also remembers nothing for a package with
# C++ in it, and compiles that again every time, so HarfBuzz is one of the libraries there.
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

  # HarfBuzz is built again when its files, FreeType's headers, the compiler or these flags change.
  flags=(-O2 -mmacosx-version-min=13.0 "-I${brew%/lib}/include/freetype2")
  made="$({ echo "${flags[@]}"; clang++ --version; find native/harfbuzz "${brew%/lib}/include/freetype2/" -type f -print0 | sort -z | xargs -0 shasum; } | shasum)"
  if [[ ! -f $copy/libs/libmfharfbuzz.a || $made != "$(cat "$copy/harfbuzz.made" 2>/dev/null)" ]]; then
    objects="$(mktemp -d)"
    trap 'rm -rf "$objects"' EXIT
    printf '%s\n' native/harfbuzz/*.cc | xargs -P 4 -I{} sh -c 'out=$1; src=$2; shift 2; exec clang++ "$@" -c "$src" -o "$out/$(basename "$src").o"' sh "$objects" {} "${flags[@]}"
    ZERO_AR_DATE=1 ar rcs "$objects/libmfharfbuzz.a" "$objects"/*.o
    mv -f "$objects/libmfharfbuzz.a" "$copy/libs/libmfharfbuzz.a"
    echo "$made" > "$copy/harfbuzz.made"
    rm -rf "$objects"
  fi
  sed -e 's|ld_flags: \["-L/opt/homebrew/lib", "-L/usr/local/lib"\]|lib_dirs: ["libs"]|' \
    -e 's|"native/harfbuzz/[a-z]*\.cc", ||g' -e 's|libs: \["luajit-5.1"|libs: ["mfharfbuzz", "luajit-5.1"|' package.blood > "$copy/package.new"
  grep -q 'lib_dirs: \["libs"\]' "$copy/package.new" || { echo "package.blood has no ld_flags that this script knows" >&2; exit 1; }
  if grep -q '\.cc"' "$copy/package.new"; then echo "package.blood has C++ that this script does not know" >&2; exit 1; fi
  cmp -s "$copy/package.new" "$copy/package.blood" || cp "$copy/package.new" "$copy/package.blood"
  cd "$copy"
fi
# Tests must not find what an older solver kept.
export MESHFRAME_SIMULATION_CACHE=off
exec "$root/scripts/heavy.py" blood test ${args[@]+"${args[@]}"}
