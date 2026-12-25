#!/usr/bin/env bash
# Puts the source of HarfBuzz that meshframe compiles into native/harfbuzz/src, from a pinned release,
# and only the files that the .cc files beside it reach. Two methods get another name, see below.
#
#   scripts/vendor-harfbuzz.sh
#
# The build does not run this. It is how the files got here, and how to move to another release:
# change the two lines below, run it, and update docs/third-party.md.
set -euo pipefail

version=15.2.0
sum=e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb
url="https://github.com/harfbuzz/harfbuzz/releases/download/$version/harfbuzz-$version.tar.xz"

root="$(cd "$(dirname "$0")/.." && pwd)"
here="$root/native/harfbuzz"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

curl -fsSL --proto '=https' --proto-redir '=https' --retry 3 -o "$work/release" "$url"
echo "$sum  $work/release" | shasum -a 256 -c - >/dev/null || { echo "the download does not have the SHA-256 in this script: $url" >&2; exit 1; }
mkdir "$work/all"
tar -xf "$work/release" -C "$work/all" --strip-components 1

freetype=()
for dir in /opt/homebrew/include/freetype2 /usr/local/include/freetype2 /usr/include/freetype2; do
  if [[ -d $dir ]]; then freetype+=("-I$dir"); fi
done
cp "$here"/*.cc "$here/config.h" "$work/all/"
rm -rf "$here/src"
cd "$work/all"
for unit in "$here"/*.cc; do clang++ -DHAVE_CONFIG_H -I. "${freetype[@]}" -MM "$(basename "$unit")"; done |
  tr ' \\' '\n\n' | grep '^src/' | sort -u | while read -r file; do echo "$(cd "$(dirname "$file")" && pwd -P)/$(basename "$file")"; done |
  sort -u | while read -r file; do
    to="$here/${file#"$(pwd -P)"/}"
    mkdir -p "$(dirname "$to")"
    cp "$file" "$to"
  done
# Blood takes "embed (" for C's #embed and then compiles the file again in every build.
grep -rl 'embed[^a-z_]' "$here/src" | while read -r file; do sed -i.old 's/embed\([^a-z_]\)/embed_\1/g' "$file" && rm "$file.old"; done
cp COPYING "$here/COPYING"
echo "HarfBuzz $version: $(find "$here/src" -type f | wc -l | tr -d ' ') files"
