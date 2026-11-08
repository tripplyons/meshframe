# Using the CLI

`meshframe-cli` runs the same commands as the editor. It can drive a running
editor or edit a project file headless.

## Connect to an editor

The running editor listens on a Unix socket in `$MESHFRAME_RUNTIME_DIR` or
`/tmp/meshframe-<uid>`. The CLI finds it automatically:

```sh
./build/meshframe-cli sessions                       # running editors
./build/meshframe-cli help                           # every command; needs no session
./build/meshframe-cli help clip.add                  # its arguments (--json for JSON)
./build/meshframe-cli schema                         # clip props, effects, eases, Lua API
./build/meshframe-cli clip.add text V2 0 4 title 'props={"text":"Hello"}'
./build/meshframe-cli effect.add title drop_shadow
./build/meshframe-cli prop.expr title y "sin(t * 2) * 20"
./build/meshframe-cli sheet frames.png count=12          # contact sheet
./build/meshframe-cli clip.remove title ripple=true       # pull later clips left
./build/meshframe-cli wait timeout=60                    # next change and its diff
./build/meshframe-cli ui.screenshot window.png
```

## Edit a file headless

Without a running editor, add `--project FILE.mfproj` to edit a file headless.
Without `--project`, `--session`, or `--socket`, the CLI uses the file in
`$MESHFRAME_PROJECT`, else the one running session, else the one `.mfproj`
file in the working directory.

`meshframe-cli serve FILE.mfproj` keeps a headless session open in the
background, so separate calls share one undo history. While any session has
FILE open, `--project FILE` sends commands to it. `quit` stops it.

Use `-` to read many commands from stdin in one session, or `--batch -` to run
them as one undo step that has no effect if any command fails.
[`examples/demo.sh`](../examples/demo.sh) builds, renders, and exports a demo
project this way.

## Talking-head and screen recordings

```sh
meshframe-cli media.speech talk.mov place=0                 # jump cuts between pauses
meshframe-cli effect.add 12 denoise                         # clip 12; needs an RNNoise model
meshframe-cli track.loudness A1 -16 peak=-3                 # static gain and a limiter
meshframe-cli timeline.transcribe prompt="Hi, I'm Ada."     # words for the script
meshframe-cli export out.mp4 lufs=-14 wait=true             # loudness target
```

Transcription and denoise need extra model files. See
[Building meshframe](building.md#optional-transcription).

The project script reads the timeline words as `transcript.words`, so it can
place captions or titles on them. Media files that change on disk are probed
again when the project opens and while a session runs.
