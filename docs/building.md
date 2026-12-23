# Building meshframe

meshframe is written in [Blood](https://github.com/anomalyco/blood) and uses
LuaJIT, FFmpeg, and FreeType. It needs Blood 0.0.20.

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

## Optional: denoise

The `denoise` audio effect runs RNNoise through FFmpeg's `arnndn` filter. It
needs a model file, such as one from
[GregorR/rnnoise-models](https://github.com/GregorR/rnnoise-models), in
`~/.cache/meshframe/rnnoise` (any `*.rnnn` file) or at
`$MESHFRAME_RNNOISE_MODEL`.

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

An export draws frames of at least 262,144 pixels with Metal on macOS. Everything
else uses the CPU, on all cores: smaller exports, `frame` and `sheet`, whose
single frames take less time than starting the GPU, and any frame the GPU could
not finish. Both give the same pixels within rounding, usually 1 level per
channel.

On the GPU, a frame is one command buffer. `threshold` effects and generators
that draw text or polygons still run on the CPU, which hands over the finished
layer. An export has up to three frames under way: another thread encodes one
while the GPU draws the next and the CPU prepares the one after.

## Differences from the C++ version

The C++ version, which includes the editor, is on the `main` branch. Both read
and write the same `.mfproj` files and accept the same commands, except that
this one has no editor and no `ui.*` commands. Also:

- This one has more: scenes, music, and sounds in scripts, `build` and `fonts`,
  text reveals, tracking and gradients, more video effects, reverb, group
  effects, and `motionBlur`. The C++ version opens projects that use them, but
  leaves those effects out, and a script that uses `mf.scene` or the like stops
  with an error there.
- `schema` prints text here. Add `--json` for JSON.
- `sig.NAME`, `prop()`, and `measure()` do not work inside a callback that
  LuaJIT itself calls, such as a `table.sort` comparison or a `string.gsub`
  replacement function. Read the value before the call.
- Expressions and signals stop after 0.5 seconds even in a loop that LuaJIT
  would compile. The C++ version can hang there. Generators run compiled in
  both, so a loop that never ends in a generator can hang either one.
- An export or transcription advances between requests on the session's own
  thread, while a separate thread encodes.
