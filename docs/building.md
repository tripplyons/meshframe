# Building meshframe

meshframe is written in [Blood](https://github.com/anomalyco/blood) and uses
LuaJIT, FFmpeg, and FreeType. It needs Blood 0.0.22.

## Build from source

On macOS with Homebrew:

```sh
brew install luajit ffmpeg freetype
mkdir -p bin
blood build --release -o bin/meshframe-cli
blood test
```

`package.blood` lists where the libraries' headers are, for Homebrew and for
common Linux folders. The Linux build has not been tried.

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
| `src/model` | Projects, schemas, edits, undo, files, captions |
| `src/render` | Images, compositing, effects, text, paths, SVG, and the Metal backend |
| `src/audio` | Audio effects, loudness and silence analysis |
| `src/media` | Decoding, caches, scene cuts, transcription |
| `src/engine` | Lua, the reactive graph, frames, mixing, export |
| `src/session` | Commands, sessions, the socket server and its client |
| `src/native` | Bindings for the C libraries and Metal |
| `native` | C glue for FFmpeg, FreeType, and a few LuaJIT calls |

FFmpeg and FreeType pass data in large structs that Blood would have to
declare field by field for each library version, so `native` wraps them in
small C functions. Metal has no such glue: `src/native/metal.blood` calls it
through the Objective-C runtime.

## Rendering

An export draws its frames with Metal on macOS, whatever their size: even a
short export at 160x90 takes no longer that way, and longer or larger ones use
much less of the CPU. `frame` and `sheet` use the CPU, on all cores, as does any
frame the GPU could not finish. Both give the same pixels within rounding,
usually 1 level per channel.

On the GPU, a frame is one command buffer, with every moment of its motion blur
and their mean. `threshold` effects still run on the CPU, and so do generators
that draw text, strokes, or polygons that are not convex, which hands over the
finished layer. With effects in a generator, it draws only those shapes.
An export has up to three frames under way: another thread encodes one
while the GPU draws the next and the CPU prepares the one after.

## Limits of scripts

- Expressions and signals stop after 0.5 seconds. Generators run compiled and
  have no time limit, so a loop that never ends in one hangs the program.
