#!/usr/bin/env bash
# Builds a meshframe-cli that needs nothing but macOS, with its libraries inside:
#
#   scripts/build-standalone.sh [--lgpl]
#
# Writes bin/standalone/meshframe-cli and licenses.txt, which goes wherever the program goes.
# With --lgpl it leaves out x264, writes to bin/standalone-lgpl, and the GPL does not apply.
#
# Downloads and builds go to .standalone, as Blood reads every folder without a dot. Each library
# is built once for its version and options. MESHFRAME_JOBS sets how many compilers run at a time,
# 6 when unset.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
work="$root/.standalone"
jobs="${MESHFRAME_JOBS:-6}"
export MACOSX_DEPLOYMENT_TARGET=13.0

gpl=1
out="$root/bin/standalone"
case "${1:-}" in
  "") ;;
  --lgpl) gpl=0 out="$root/bin/standalone-lgpl" ;;
  *) echo "usage: scripts/build-standalone.sh [--lgpl]" >&2; exit 2 ;;
esac

[[ "$(uname -sm)" == "Darwin arm64" ]] || { echo "this script is for Macs with Apple silicon" >&2; exit 1; }
for tool in blood meson ninja pkg-config; do
  command -v "$tool" >/dev/null || { echo "$tool is not installed; see docs/building.md" >&2; exit 1; }
done

version="$(sed -n 's/^ *toolchain: "\(.*\)"/\1/p' "$root/package.blood")"
toolchain="$HOME/.blood/toolchains/v$version"
[[ -f "$toolchain/THIRD-PARTY-NOTICES.md" ]] || { echo "the licenses of Blood are not in $toolchain" >&2; exit 1; }

# Nothing from the caller's compiler settings or from Homebrew gets into the libraries.
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CPATH C_INCLUDE_PATH LIBRARY_PATH PKG_CONFIG_PATH MAKEFLAGS SDKROOT
export CC=/usr/bin/clang CXX=/usr/bin/clang++
compiler="$($CC --version | head -1) $(xcrun --show-sdk-version)"

mkdir -p "$work/downloads" "$work/src" "$work/deps" "$work/logs" "$work/pkgconfig"

# ---- Sources ----

ffmpeg_url=https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
ffmpeg_sum=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
x264_url=https://code.videolan.org/videolan/x264/-/archive/b35605ace3ddf7c1a5d67a2eb553f034aef41d55/x264-b35605ace3ddf7c1a5d67a2eb553f034aef41d55.tar.bz2
x264_sum=6eeb82934e69fd51e043bd8c5b0d152839638d1ce7aa4eea65a3fedcf83ff224
dav1d_url=https://code.videolan.org/videolan/dav1d/-/archive/1.5.5/dav1d-1.5.5.tar.bz2
dav1d_sum=afc5378daba30eafd11d7b4f0ec863270d7b175f38393a2e1e0ff76f3a45c8b9
libvpx_url=https://github.com/webmproject/libvpx/archive/refs/tags/v1.17.0.tar.gz
libvpx_sum=1020f184046187baa2985dbde38e0691f49c44088bca7a1842b0236c6081dc0a
libopus_url=https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz
libopus_sum=6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1
luajit_url=https://github.com/LuaJIT/LuaJIT/archive/b82d612fe6d4d9901e63cb9fb9d7ddd201b03180.tar.gz
luajit_sum=f3d3ac2702e8fac5e7db30d8ac8092e5180113f769d6f5ae0ac88d1f79c2ae9e
freetype_url=https://downloads.sourceforge.net/project/freetype/freetype2/2.15.0/freetype-2.15.0.tar.xz
freetype_sum=93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5
libpng_url=https://downloads.sourceforge.net/project/libpng/libpng16/1.6.59/libpng-1.6.59.tar.xz
libpng_sum=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
brotli_url=https://github.com/google/brotli/archive/refs/tags/v1.2.1.tar.gz
brotli_sum=98d35d11a78dc453aebb7d10c3748f3f73ff78c8267c0dc697b8631f67bf7e8f

# Downloads and checks a library's source.
fetch() {
  local url="$1_url" sum="$1_sum"
  local file="$work/downloads/$1-${!sum}"
  [[ -f "$file" ]] && return
  curl -fsSL --proto '=https' --proto-redir '=https' --retry 3 -o "$file.part" "${!url}"
  if ! echo "${!sum}  $file.part" | shasum -a 256 -c - >/dev/null 2>&1; then
    echo "the download of $1 does not have the SHA-256 in this script: ${!url}" >&2
    rm -f "$file.part"
    exit 1
  fi
  mv "$file.part" "$file"
}

# ---- Libraries ----
# Each build_* runs in a fresh copy of the source and installs into $prefix. LuaJIT and libvpx keep
# the prefix they were built for in the program, so they get the usual one instead of a folder here.

build_luajit() {
  make -j"$jobs" amalg BUILDMODE=static CC="$CC"
  make install BUILDMODE=static PREFIX="$prefix" CC="$CC"
}

build_brotli() {
  mkdir -p "$prefix/include" "$prefix/lib/pkgconfig" objects
  (cd objects && $CC -O2 -I../c/include -c ../c/common/*.c ../c/dec/*.c)
  ar rcs "$prefix/lib/libbrotlidec.a" objects/*.o
  cp -R c/include/brotli "$prefix/include/"
  printf '%s\n' "Name: libbrotlidec" "Description: Brotli decoder" "Version: 1.2.1" \
    "Cflags: -I$prefix/include" "Libs: -L$prefix/lib -lbrotlidec" > "$prefix/lib/pkgconfig/libbrotlidec.pc"
}

build_libpng() {
  ./configure --prefix="$prefix" --disable-shared --disable-tools --disable-tests
  make -j"$jobs" install
}

# TrueType and OpenType fonts, variable ones too, with bitmaps and as WOFF or WOFF2.
build_freetype() {
  printf '%s\n' "FONT_MODULES += truetype" "FONT_MODULES += cff" "FONT_MODULES += hvf" "FONT_MODULES += sfnt" \
    "HINTING_MODULES += autofit" "HINTING_MODULES += pshinter" "RASTER_MODULES += smooth" \
    "AUX_MODULES += gzip" "AUX_MODULES += psaux" "AUX_MODULES += psnames" "BASE_EXTENSIONS += ftbitmap.c" "BASE_EXTENSIONS += ftmm.c" > modules.cfg
  ./configure --prefix="$prefix" --disable-shared --with-zlib=yes --with-png=yes --with-brotli=yes \
    --with-bzip2=no --with-harfbuzz=no
  make -j"$jobs"
  make install
}

build_dav1d() {
  meson setup out --prefix="$prefix" --libdir=lib --buildtype=release --default-library=static \
    -Denable_tools=false -Denable_tests=false
  ninja -C out -j "$jobs" install
}

# Decodes VP8 and VP9 with alpha, the others being FFmpeg's own, and writes the VP9 of .webm exports.
build_libvpx() {
  mkdir out
  cd out
  ../configure --prefix=/usr/local --target=arm64-darwin22-gcc --enable-pic --enable-vp9-highbitdepth \
    --enable-runtime-cpu-detect --disable-vp8-encoder --disable-examples --disable-tools \
    --disable-docs --disable-unit-tests
  make -j"$jobs" install DESTDIR="$PWD/installed"
  cp -R installed/usr/local/ "$prefix/"
  sed -i '' "s|^prefix=.*|prefix=$prefix|" "$prefix/lib/pkgconfig/vpx.pc"
}

# Writes the sound of .webm exports; FFmpeg decodes Opus itself.
build_libopus() {
  ./configure --prefix="$prefix" --disable-shared --enable-static --with-pic --disable-doc --disable-extra-programs
  make -j"$jobs" install
}

# Its exports are 8-bit 4:2:0.
build_x264() {
  ./configure --prefix="$prefix" --enable-static --enable-pic --disable-cli --bit-depth=8 --chroma-format=420
  make -j"$jobs" install-lib-static
}

ffmpeg_decoders=(
  # Video
  h264 hevc vp8 vp9 libvpx_vp8 libvpx_vp9 libdav1d prores prores_raw mpeg4 mpeg2video mpeg1video h263 h263p
  msmpeg4v1 msmpeg4v2 msmpeg4v3 wmv1 wmv2 wmv3 vc1 flv vp6 vp6a vp6f theora vp3 dnxhd cfhd hap dvvideo
  qtrle rpza svq1 svq3 cinepak rawvideo v210 r210 r10k ffv1 ffvhuff huffyuv utvideo magicyuv
  mjpeg mjpegb
  # Images
  png apng gif webp webp_anim bmp tiff targa jpeg2000 jpegls exr hdr dpx psd qoi pcx sgi dds
  pam pbm pgm ppm pfm
  # Sound
  aac aac_latm alac ac3 eac3 dca truehd mlp flac mp1 mp2 mp3float opus vorbis speex wavpack ape tta
  wmav1 wmav2 wmapro wmalossless amrnb amrwb gsm gsm_ms qdm2 mace3 mace6
  adpcm_ima_qt adpcm_ima_wav adpcm_ms adpcm_g722 adpcm_g726 adpcm_yamaha adpcm_swf
  pcm_alaw pcm_mulaw pcm_bluray pcm_dvd pcm_f16le pcm_f24le pcm_f32be pcm_f32le pcm_f64be pcm_f64le
  pcm_s8 pcm_s16be pcm_s16le pcm_s24be pcm_s24le pcm_s32be pcm_s32le pcm_s64be pcm_s64le pcm_s16be_planar
  pcm_s16le_planar pcm_s24le_planar pcm_s32le_planar pcm_s8_planar pcm_u8 pcm_u16be pcm_u16le pcm_u24be
  pcm_u24le pcm_u32be pcm_u32le
)
ffmpeg_demuxers=(
  mov matroska avi mpegts mpegps mpegvideo flv live_flv asf mxf dv ivf obu av1 h264 hevc m4v mjpeg yuv4mpegpipe
  wav w64 aiff caf au mp3 aac loas ac3 eac3 dts dtshd truehd ogg flac wv ape tta amr gsm
  gif apng webp_anim image2 image2pipe
  image_bmp_pipe image_dds_pipe image_dpx_pipe image_exr_pipe image_gif_pipe image_hdr_pipe image_j2k_pipe
  image_jpeg_pipe image_jpegls_pipe image_pam_pipe image_pbm_pipe image_pcx_pipe image_pfm_pipe image_pgm_pipe
  image_png_pipe image_ppm_pipe image_psd_pipe image_qoi_pipe image_sgi_pipe image_tiff_pipe image_webp_pipe
)

# What exports are written with. meshframe writes PNG and GIF itself.
ffmpeg_encoders=(
  h264_videotoolbox hevc_videotoolbox mpeg4 prores_videotoolbox prores_ks libvpx_vp9
  aac aac_at libopus pcm_s24le
)
ffmpeg_muxers=(mp4 mov webm)

build_ffmpeg() {
  local decoders demuxers encoders muxers known name extra=()
  # configure only warns about a name it does not know.
  known=" $(./configure --list-decoders | tr -s '[:space:]' ' ') $(./configure --list-demuxers | tr -s '[:space:]' ' ') "
  for name in "${ffmpeg_decoders[@]}" "${ffmpeg_demuxers[@]}"; do
    [[ "$known" == *" $name "* ]] || { echo "FFmpeg has no $name"; return 1; }
  done
  known=" $(./configure --list-encoders | tr -s '[:space:]' ' ') $(./configure --list-muxers | tr -s '[:space:]' ' ') "
  for name in "${ffmpeg_encoders[@]}" "${ffmpeg_muxers[@]}"; do
    [[ "$known" == *" $name "* ]] || { echo "FFmpeg does not write $name"; return 1; }
  done
  decoders="$(IFS=,; echo "${ffmpeg_decoders[*]}")"
  demuxers="$(IFS=,; echo "${ffmpeg_demuxers[*]}")"
  encoders="$(IFS=,; echo "${ffmpeg_encoders[*]}")"
  muxers="$(IFS=,; echo "${ffmpeg_muxers[*]}")"
  if (( gpl )); then extra=(--enable-gpl --enable-libx264 --enable-encoder=libx264); fi
  ./configure --prefix="$prefix" --cc="$CC" --pkg-config-flags=--static --enable-static --disable-shared --enable-pic \
    --disable-autodetect --disable-programs --disable-doc --disable-avdevice --disable-network --disable-debug \
    --enable-zlib --enable-videotoolbox --enable-audiotoolbox --enable-libdav1d --enable-libvpx --enable-libopus \
    --disable-everything --enable-protocol=file --enable-decoder="$decoders" --enable-demuxer="$demuxers" \
    --enable-parsers --enable-muxer="$muxers" --enable-encoder="$encoders" \
    --enable-filter=abuffer,abuffersink,aresample,aformat,arnndn ${extra[@]+"${extra[@]}"}
  make -j"$jobs" install
}

# Names the folder of a library in dir_NAME, after its place, source, options, compiler, and the
# libraries under it, which come as further arguments.
plan() {
  local name="$1" sum="$1_sum" uses=() use dir key
  shift
  for use in "$@"; do
    dir="dir_$use"
    uses+=("${!dir}")
  done
  key="$(
    { echo "$work ${!sum} $MACOSX_DEPLOYMENT_TARGET $compiler ${uses[*]-}"
      declare -f "build_$name"
      if [[ "$name" == ffmpeg ]]; then echo "$gpl ${ffmpeg_decoders[*]} ${ffmpeg_demuxers[*]} ${ffmpeg_encoders[*]} ${ffmpeg_muxers[*]}"; fi
    } | shasum -a 256 | cut -c1-12
  )"
  eval "dir_$name=\$work/deps/$name-$key"
  eval "uses_$name=(\${uses[@]+\"\${uses[@]}\"})"
  libraries+=("$name")
}

# Builds a library unless its folder is there from before.
build() {
  local name="$1" sum="$1_sum" dir="dir_$1" uses="uses_$1[@]" use paths="$work/pkgconfig"
  local prefix="${!dir}" src="$work/src/$1" log="$work/logs/$1.log"
  [[ -f "$prefix/done" ]] && return
  echo "building $name"
  for use in ${!uses+"${!uses}"}; do paths="$paths:$use/lib/pkgconfig"; done
  fetch "$name"
  rm -rf "$src" "$prefix"
  mkdir -p "$src" "$prefix"
  tar -xf "$work/downloads/$name-${!sum}" -C "$src" --strip-components 1
  # Not in an if or with ||, which would let the build go on after an error.
  set +e
  ( set -e; cd "$src"; export PKG_CONFIG_LIBDIR="$paths"; "build_$name" ) > "$log" 2>&1
  local status=$?
  set -e
  if (( status != 0 )); then
    tail -20 "$log" >&2
    echo "$name did not build; its whole log is $log" >&2
    exit 1
  fi
  touch "$prefix/done"
}

libraries=()
plan luajit
plan brotli
plan libpng
plan freetype libpng brotli
plan dav1d
plan libvpx
plan libopus
if (( gpl )); then
  plan x264
  plan ffmpeg dav1d libvpx libopus x264
else
  plan ffmpeg dav1d libvpx libopus
fi

# The system's zlib, which comes without a file for pkg-config.
printf '%s\n' "Name: zlib" "Description: zlib" "Version: 1.2.12" "Libs: -lz" > "$work/pkgconfig/zlib.pc"

# Three at a time, as much of each build is a configure script that uses one core.
all=$jobs
jobs=$(( all > 3 ? all / 3 : 1 ))
( build luajit; build brotli; build libpng; build freetype ) & first=$!
( build libvpx; build libopus ) & second=$!
( build dav1d; if (( gpl )); then build x264; fi ) & third=$!
failed=0
for job in $first $second $third; do wait "$job" || failed=1; done
(( failed == 0 )) || exit 1
jobs=$all
build ffmpeg

# ---- meshframe ----
# A copy of the package with the libraries in it, as Blood takes no paths outside, and with a
# manifest that names them instead of Homebrew's.

package="$work/package"
rm -rf "$package/deps"
mkdir -p "$package/deps/include" "$package/deps/lib" "$out"
rsync -a --delete "$root/src" "$root/native" "$package/"
cp "$root/package.lock" "$package/"
for name in "${libraries[@]}"; do
  dir="dir_$name"
  cp -RL "${!dir}/include/" "$package/deps/include/"
  cp "${!dir}"/lib/*.a "$package/deps/lib/"
done

libs='"dav1d", "vpx", "opus", "png16", "brotlidec", "z", "hvf"'
if (( gpl )); then libs="\"x264\", $libs"; fi
frameworks='"AudioToolbox", "CoreFoundation", "CoreMedia", "CoreVideo", "VideoToolbox"'
awk -v libs="$libs" -v frameworks="$frameworks" '
  /^ *macos: Link/ { mac = 1 }
  mac && /c_flags:/ {
    gsub(/, "-I[^"]*"/, "")
    print
    print "            include_dirs: [\"deps/include\", \"deps/include/freetype2\", \"deps/include/luajit-2.1\"]"
    seen++
    next
  }
  mac && / libs:/ { sub(/\]/, ", " libs "]"); seen++ }
  mac && /ld_flags:/ { sub(/ld_flags: \[.*\]/, "lib_dirs: [\"deps/lib\"]"); seen++ }
  mac && /frameworks:/ { sub(/\]/, ", " frameworks "]"); seen++ }
  mac && /^ *}/ { mac = 0 }
  { print }
  END { exit seen != 4 }
' "$root/package.blood" > "$package/package.blood" || { echo "package.blood has no macos part that this script knows" >&2; exit 1; }

(cd "$package" && blood build --release -o "$out/meshframe-cli.new")
strip -x "$out/meshframe-cli.new" 2>/dev/null
codesign --force --sign - "$out/meshframe-cli.new" 2>/dev/null

if otool -L "$out/meshframe-cli.new" | tail -n +2 | grep -vE '^[[:space:]]+(/usr/lib|/System)/' >&2; then
  echo "the program still needs the libraries above" >&2
  exit 1
fi
mv "$out/meshframe-cli.new" "$out/meshframe-cli"

# ---- Licenses ----

license() {
  local name="$1" url="$1_url" file
  shift
  printf '\n%s\n\n%s\n%s\n' "$(printf '=%.0s' {1..80})" "$name" "${!url}"
  for file in "$@"; do printf '\n'; tar -xOf "$work/downloads/$name-$(sum="${name}_sum"; echo "${!sum}")" "*/$file"; done
}

{
  printf 'meshframe\n\n'
  cat "$root/LICENSE"
  printf '\n%s\n\n' "$(printf '=%.0s' {1..80})"
  cat "$root/docs/third-party.md"
  if (( gpl )); then
    license ffmpeg LICENSE.md COPYING.GPLv2
    license x264 AUTHORS
    license freetype LICENSE.TXT
  else
    license ffmpeg LICENSE.md COPYING.LGPLv2.1
    license freetype LICENSE.TXT docs/FTL.TXT
  fi
  # Compiled from native/harfbuzz, so there is no download.
  printf '\n%s\n\nharfbuzz\nhttps://github.com/harfbuzz/harfbuzz\n\n' "$(printf '=%.0s' {1..80})"
  cat "$root/native/harfbuzz/COPYING"
  license luajit COPYRIGHT
  license libpng LICENSE
  license brotli LICENSE
  license dav1d COPYING
  license libvpx LICENSE PATENTS
  license libopus COPYING
  printf '\n%s\n\nblood\nhttps://github.com/anomalyco/blood\n' "$(printf '=%.0s' {1..80})"
  for file in LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt; do printf '\n'; cat "$toolchain/$file"; done
} > "$out/licenses.txt"
echo "built ${out#"$root"/}/meshframe-cli"
