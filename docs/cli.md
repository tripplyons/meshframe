# Using the CLI

`meshframe-cli` edits, renders, and exports `.mfproj` files. Add
`--project FILE.mfproj` to name the file, which is created if missing and
saved after each change:

```sh
meshframe-cli help                           # every command; needs no project
meshframe-cli help clip.add                  # its arguments (--json for JSON)
meshframe-cli schema                         # clip props, effects, eases, Lua API (--json for JSON)
meshframe-cli schema search='torn paper'      # the few names that fit what you want
meshframe-cli fonts                          # typefaces and weights
export MESHFRAME_PROJECT=demo.mfproj
meshframe-cli clip.add text V2 0 4 title 'props={"text":"Hello"}'
meshframe-cli effect.add title drop_shadow
meshframe-cli prop.expr title y "sin(t * 2) * 20"
meshframe-cli sheet frames.png count=12          # contact sheet
meshframe-cli sheet cuts.png mode=cuts           # five frames around every cut
meshframe-cli frame close.png 3 clip=title       # the part around one clip, enlarged
meshframe-cli clip.motion title                  # its fastest moment, and if it jumps
meshframe-cli compare before.png 3 diff.png      # what a change did to the frame at 3 s
meshframe-cli frames video.mp4 look.png time=3   # what a finished file holds around 3 s
meshframe-cli clip.remove title ripple=true       # pull later clips left
```

## Videos from a script

`build` runs a Lua file as a project's script, lists its scenes, reports errors
by line, checks the result, and draws a sheet with frames of every scene. The
project is saved beside the script:

```sh
meshframe-cli build video.lua                        # video.mfproj and video-sheet.png
meshframe-cli build video.lua scene=intro frames=8   # one scene, closer
meshframe-cli build video.lua scene=intro mode=onion # how things move in it
meshframe-cli --project video.mfproj export video.mp4 wait=true lufs=-14 motionBlur=16
```

`motionBlur` averages that many moments within half of each frame, and never
across a cut. `shutter` is that part of the frame, 0.5 unless given.
[`examples/one-ball.lua`](../examples/one-ball.lua), which goes from 2D to 3D, and
[`examples/opus-intro.lua`](../examples/opus-intro.lua) are complete videos with
music. [The scene reference](../skills/meshframe/references/scenes.md) lists the
elements, transitions, and sounds that scripts have.

## Many videos from one script

A script that asks for its values with `mf.param('name', 'Ada')` makes a video
for each row of a table:

```sh
meshframe-cli params card.lua                        # what the script asks for
meshframe-cli build card.lua params='{"name":"Grace"}'
meshframe-cli --project card.mfproj sheet variants.png rows=people.csv
meshframe-cli --project card.mfproj check rows=people.csv
meshframe-cli --project card.mfproj export 'out/{name}.mp4' rows=people.csv wait=true
```

A `manifest.json` beside the videos lists how each row went.
`skipExisting=true` goes on with a batch that was stopped. See
[the batch reference](../skills/meshframe/references/batch.md) and
[`examples/cards.lua`](../examples/cards.lua).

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

## Formats and transparency

The end of the path chooses what `export` writes:

```sh
meshframe-cli export out.mp4 wait=true                       # H.264; codec=hevc for HEVC
meshframe-cli export out.mp4 encoder=software wait=true      # the same file every time; by default the quicker of hardware and software
meshframe-cli export out.mov wait=true                       # ProRes 422 HQ
meshframe-cli export out.gif width=480 fps=12 wait=true      # loops, for chats and issues
meshframe-cli export lower.mov alpha=true wait=true          # ProRes 4444, clear where nothing is
meshframe-cli export lower.webm alpha=true wait=true         # VP9 with alpha, for browsers
meshframe-cli export 'frames/%04d.png' alpha=true wait=true  # numbered images
```

`alpha=true` needs a project without a background: `mf.project{background = 'none'}` in its script, or
`meshframe-cli settings background=none`. The skill's
[command reference](../skills/meshframe/references/commands.md#what-export-writes) has the details.

## Inspect the mix

```sh
meshframe-cli audio.analyze waveform=wave.png spectrogram=frequency.png
```

The waveform shows level over time. The [spectrogram](../skills/meshframe/references/commands.md#spectrogram)
shows which frequencies carry that energy. Both can use a range such as `start=3 end=6` or an imported file
such as `media=interview`.

Add [`audioQuality=true`](../skills/meshframe/references/commands.md#audio-quality) to `audio.analyze` for stereo,
DC offset and edit diagnostics. Run `check audioQuality=true` to flag possible problems in the whole mix.

## Before you publish

```sh
meshframe-cli export out.mp4 flashes=true wait=true          # looks for flashes in every frame of the file
meshframe-cli check flashes=true                             # the same without a file, at the project's rate
meshframe-cli check pops=true                                # locate one-frame changes in the rendered picture
meshframe-cli check loop=true                                # does the end lead back to the start?
```

`pops=true` checks every frame for a patch that changes sharply and immediately changes back.
Use it with `check` or `export`. The [report](../skills/meshframe/references/commands.md#one-frame-glitches)
gives project times and a box to inspect. Fast movement can trigger it too.

`flashes=true` looks for flashes that can set off seizures: more than three in a second, of light or of saturated red, over a
quarter of any 10 degrees of the view (WCAG 2.3.1). Finding none does not certify that a video is safe. `loop=true`
finds jumps in the picture and clicks and jumps of level in the sound where a video starts again. The skill's
[command reference](../skills/meshframe/references/commands.md#flashes-and-loops) has the details.

## Talking-head and screen recordings

```sh
meshframe-cli media.speech talk.mov place=0                 # jump cuts between pauses
meshframe-cli effect.add 7 chroma_key                       # clip 7: take out its green screen
meshframe-cli effect.add 12 denoise                         # clip 12: remove the noise behind speech
meshframe-cli track.loudness A1 -16 peak=-3                 # static gain and a limiter
meshframe-cli timeline.transcribe prompt="Hi, I'm Ada."     # words for the script
meshframe-cli export out.mp4 lufs=-14 wait=true             # loudness target
```

Transcription needs an extra model file. See
[Building meshframe](building.md#optional-transcription).

The project script reads the timeline words as `transcript.words`, so it can
place captions or titles on them. Media files that change on disk are probed
again when the project opens and while a session runs.
