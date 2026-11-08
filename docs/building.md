# Building meshframe

meshframe uses C++23, CMake, SDL3, LuaJIT, FFmpeg, FreeType, and libxml2.

## Build from source

On macOS with Homebrew:

```sh
brew install cmake ninja sdl3 luajit ffmpeg freetype libxml2 nlohmann-json fmt googletest pkgconf
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/meshframe_tests
```

The build produces `build/meshframe` and `build/meshframe-cli`.

## Build the macOS app

To build a self-contained `meshframe.app` that runs without Homebrew:

```sh
brew install librsvg
scripts/build-macos-app.sh
ditto build-app/meshframe.app /Applications/meshframe.app
```

The script writes `build-app/meshframe.app`. The bundle holds the editor,
`Contents/MacOS/meshframe-cli`, the icon, and copies of the libraries both
programs load. It registers itself as the editor for `.mfproj` files. It has an
ad-hoc signature, so other Macs need a Developer ID signature and notarization
before Gatekeeper will open it.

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
| `src/core` | Values, curves, and the reactive graph |
| `src/model` | Project data, schema, edits, undo history, and file format |
| `src/script` | LuaJIT runtime and scripting API |
| `src/engine` | Evaluator, frame renderer, and player |
| `src/render`, `src/audio`, `src/media`, `src/exporter` | Compositing, mixing, FFmpeg decoding, and export |
| `src/session` | Session state, commands, and the socket server |
| `src/ui` | Immediate-mode UI, workspace, shell, and views |
| `src/app`, `src/cli` | The editor and CLI executables |
