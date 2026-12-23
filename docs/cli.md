# Using the CLI

`meshframe-cli` edits, renders, and exports `.mfproj` files. Add
`--project FILE.mfproj` to name the file, which is created if missing and
saved after each change:

```sh
meshframe-cli help                           # every command; needs no project
meshframe-cli help clip.add                  # its arguments (--json for JSON)
meshframe-cli schema                         # clip props, effects, eases, Lua API
export MESHFRAME_PROJECT=demo.mfproj
meshframe-cli clip.add text V2 0 4 title 'props={"text":"Hello"}'
meshframe-cli effect.add title drop_shadow
meshframe-cli prop.expr title y "sin(t * 2) * 20"
meshframe-cli sheet frames.png count=12          # contact sheet
meshframe-cli clip.remove title ripple=true       # pull later clips left
```

## Sessions

`meshframe-cli serve FILE.mfproj` keeps a session open in the background, so
separate calls share one undo history. While a session has FILE open,
`--project FILE` sends commands to it. `quit` stops it.

```sh
meshframe-cli sessions                       # running sessions
meshframe-cli wait timeout=60                # next change and its diff
```

Without `--project`, `--session`, or `--socket`, the CLI uses the file in
`$MESHFRAME_PROJECT`, else the one running session, else the one `.mfproj`
file in the working directory. Sessions listen on a Unix socket in
`$MESHFRAME_RUNTIME_DIR` or `/tmp/meshframe-<uid>`.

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
