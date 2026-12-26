# Building meshframe

meshframe is written in [Blood](https://github.com/anomalyco/blood) and uses
LuaJIT, FFmpeg, and FreeType. It needs Blood 0.0.24. HarfBuzz, which shapes text, is in `native/harfbuzz` and is
compiled into the program, so there is nothing to install for it. It makes the first build take about 10 seconds.

On a Mac with Apple silicon, use the [standalone program](#build-one-file-that-needs-nothing-else), with x264. The
examples and benchmarks run that one unless told otherwise, so build it again after a change. The build from
source below is for the tests, which use Homebrew's libraries, and for other computers. To run the examples with
it, set `MESHFRAME_CLI=bin/meshframe-cli`.

## Build from source

On macOS with Homebrew:

```sh
brew install luajit ffmpeg freetype
mkdir -p bin
blood build --release -o bin/meshframe-cli
scripts/test.sh
```

`package.blood` lists where the libraries' headers are, for Homebrew and for
common Linux folders. The Linux build has not been tried.

## Build one file that needs nothing else

The program from `blood build` loads its libraries from Homebrew. This makes
one with the libraries inside, for Macs with Apple silicon and macOS 13 or
later:

```sh
brew install meson ninja pkgconf
scripts/build-standalone.sh
```

It writes `bin/standalone/meshframe-cli` and `licenses.txt`, which goes wherever
the program goes. The program uses only what is part of macOS. It has been run
on macOS 27, but not yet on older ones.

The script downloads pinned releases of the libraries, checks their SHA-256, and
builds them in `.standalone`, which takes about 2 minutes. After that it builds
again only what has changed. It installs nothing outside this folder, and the
ordinary build does not use any of it. `MESHFRAME_JOBS` sets how many compilers
run at a time (6). To start over, delete `.standalone`.

FFmpeg has only these parts, which the lists in the script name one by one:

| Kind | Reads |
| --- | --- |
| Video | H.264, HEVC, AV1, VP8 and VP9 (also with alpha), ProRes (also 4444 and RAW), DNxHD, CineForm, HAP, MJPEG, MPEG-1, 2 and 4, WMV, Flash, Theora, DV, FFV1, HuffYUV, Ut Video, uncompressed |
| Pictures | PNG, APNG, JPEG, WebP and GIF (also animated), TIFF, BMP, TGA, JPEG 2000, OpenEXR, HDR, DPX, PSD, QOI, PNM, DDS |
| Sound | AAC, MP3, Opus, Vorbis, FLAC, ALAC, PCM, AC-3, E-AC-3, DTS, TrueHD, WMA, WavPack, APE, TTA, AMR, GSM, Speex, ADPCM |
| Files | MP4, MOV, MKV, WebM, AVI, MXF, MPEG-TS and PS, ASF, FLV, WAV, AIFF, CAF, MP3, OGG, FLAC, numbered images |

It writes H.264 (VideoToolbox, or x264), HEVC and HEVC with alpha (VideoToolbox), MPEG-4 Part 2,
ProRes 422 HQ and 4444 (VideoToolbox, or FFmpeg's own), VP9 with and without alpha (libvpx),
AAC, Opus (libopus) and PCM, into MP4, MOV and WebM. PNG and GIF are written by meshframe itself.
Both variants have all of these, but for x264.

Files of other kinds, mostly from old games and devices, need the ordinary
program. So do AVS, VVC, and RealVideo.

### With or without x264

Exports use the Mac's H.264 encoder (VideoToolbox). x264 is there for when that
one refuses: frames larger than 4096x2304, a Mac without the encoder, such as
most virtual machines, or an encoder that is busy.

- By default the script downloads x264 and puts it into the program, and exports
  are as with the ordinary one. x264 is not part of meshframe, whose own code is
  under the MIT license. If you give the program to others, the GPL applies to
  the whole of it.
- `scripts/build-standalone.sh --lgpl` leaves x264 out and writes to
  `bin/standalone-lgpl`. When VideoToolbox refuses, the export is MPEG-4 Part 2,
  which is larger or looks worse, and which many players and browsers do not
  play. The other formats are the same in both.

[Third-party material](third-party.md) says what each asks of you when you give
the program to others.

### What stays outside

`whisper-cli` is the only other program that meshframe runs, and only for
transcription.

## Optional: transcription

Transcription (`media.transcribe`, `timeline.transcribe`, and the `captions`
made from them) runs `whisper-cli` from whisper.cpp with a model file from
`~/.cache/meshframe/whisper`. It uses `ggml-large-v3-turbo.bin` (or its `-q8_0`
or `-q5_0` version) when present, else `ggml-base.en.bin`. The large model
spells names and numbers much better, which matters for captions, and takes
about 3 times as long:

```sh
brew install whisper-cpp
mkdir -p ~/.cache/meshframe/whisper
curl -L -o ~/.cache/meshframe/whisper/ggml-large-v3-turbo-q5_0.bin \
  https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-large-v3-turbo-q5_0.bin
```

## Denoise

The `denoise` audio effect runs RNNoise through FFmpeg's `arnndn` filter. Its
speech model is part of the program, so there is nothing to set up; see
[Third-party material](third-party.md). To use another `.rnnn` file, give the
effect `model=PATH`, or set `$MESHFRAME_RNNOISE_MODEL` for all of them.

## Source layout

| Directory | Contents |
| --- | --- |
| `src/core` | Values, colors, curves, JSON, time codes |
| `src/model` | Projects, schemas, undo, files, captions |
| `src/model/edit` | The edits of a project, by what they change |
| `src/render` | Images, compositing, shapes, text, contact sheets and onion skins |
| `src/render/effects` | Video effects and transitions on the CPU |
| `src/render/gpu` | The Metal backend and its shaders |
| `src/render/path` | Paths: reading, morphing, drawing |
| `src/render/svg` | SVG files: reading and drawing |
| `src/render/lottie` | Lottie files: reading and drawing |
| `src/render/space` | Things with depth: shapes, letters, light, shadows, and drawing them |
| `src/audio` | Audio effects, loudness and silence analysis |
| `src/media` | Decoding, caches, scene cuts, transcription |
| `src/media/gltf` | 3D models: reading glTF files |
| `src/engine` | Lua, the reactive graph, mixing, export |
| `src/engine/evaluator` | Properties over time, and what scripts declare and draw |
| `src/engine/frames` | Frames: what clips show, where, and the layers kept between frames |
| `src/engine/library` | The Lua that scripts build on: `mf`, scenes, music, sounds |
| `src/session` | Sessions, checks, the socket server and its client |
| `src/session/commands` | The commands and how their arguments are read |
| `src/native` | Bindings for the C libraries and Metal |
| `native` | C glue for FFmpeg, FreeType, HarfBuzz, and a few LuaJIT calls, and tables of Unicode |
| `native/harfbuzz` | The part of HarfBuzz that is compiled in |
| `scripts` | The build with the libraries inside, what keeps many agents from overloading a machine, and what wrote the files of HarfBuzz and Unicode |

FFmpeg and FreeType pass data in large structs that Blood would have to
declare field by field for each library version, so `native` wraps them in
small C functions. Metal has no such glue: `src/native/metal.blood` calls it
through the Objective-C runtime.

## Text

`src/render/shape.blood` makes a line of text into placed glyphs: it splits the text into letters as Unicode does
(`characters.blood`), orders both directions (`bidi.blood`), finds a font for each letter, and shapes each stretch with
HarfBuzz. All that measures, wraps, splits or draws text uses that line, so they agree. Text is rasterized on the CPU,
also for exports.

- `scripts/vendor-harfbuzz.sh` fetches a pinned release of HarfBuzz and keeps only the files that are compiled.
- `scripts/unicode-tables.py` writes `native/unicode_tables.c` from Unicode's files.

The build runs neither. The order of both directions and the split into letters pass all of Unicode's own tests
(`BidiTest`, `BidiCharacterTest`, `GraphemeBreakTest`, version 17). Thai, Lao, Khmer and Burmese words come from macOS;
on Linux those scripts only get simple breaks.

## Rendering

An export draws its frames with Metal on macOS, whatever their size: even a
short export at 160x90 takes no longer that way, and longer or larger ones use
much less of the CPU. `frame` and `sheet` use the CPU, on all cores, as does any
frame the GPU could not finish. Scripts' own shaders (`mf.shader`) run on Metal
in both cases: the CPU hands over that one layer and reads it back. Both give the same pixels within rounding,
usually 1 level per channel.

On the GPU, a frame is one command buffer, with every moment of its motion
blur, their mean, and the Y, U and V planes that the encoder takes. `threshold`
effects still run on the CPU, and so do generators that draw text, strokes, or
polygons that are not convex, which hands over the finished layer. With effects
in a generator, it draws only those shapes.
An export has up to three frames under way: another thread encodes one
while the GPU draws the next and the CPU prepares the one after.

## Limits of scripts

- A shader stops after 200000 rounds of loops for one pixel, or when the GPU works
  on it for 15 seconds. Functions that call themselves are refused, since Metal
  has no limit for those and the GPU would hang.
- Expressions and signals stop after 0.5 seconds. Generators run compiled and
  have no time limit, so a loop that never ends in one hangs the program.
