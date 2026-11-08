---
name: meshframe
description: Create and edit video, audio, and vector animations in meshframe through its CLI, in a running editor or headless project. Use for shapes, SVG paths, stroke reveals, morphs, motion paths, effects, rendering, export, and driving the meshframe GUI.
---

# meshframe

meshframe is a video and vector animation editor in which every property is reactive. A property is
a constant, a keyframe curve, or a Lua expression, and expressions can read
time, signals, and other properties. The editor keeps a dependency graph of
these values and recomputes only what changed. `meshframe-cli` runs the same
commands as the GUI, so anything you do through it shows up live in an open
editor, with undo.

## Setup

The installed app holds both programs:

- `/Applications/meshframe.app/Contents/MacOS/meshframe` (the editor)
- `/Applications/meshframe.app/Contents/MacOS/meshframe-cli`

The examples below call both programs by name. If they are not on `PATH`, add
the app's `MacOS` directory first:

```sh
export PATH="/Applications/meshframe.app/Contents/MacOS:$PATH"
```

If the app is not installed, build it from the repository root (macOS;
dependencies come from Homebrew, plus `librsvg` for the icon), then copy it
to `/Applications`:

```sh
brew install cmake ninja sdl3 luajit ffmpeg freetype libxml2 nlohmann-json fmt googletest pkgconf librsvg
scripts/build-macos-app.sh
ditto build-app/meshframe.app /Applications/meshframe.app
```

For features built from a source checkout, use that checkout's binaries:

```sh
cmake --build build -j 6
./build/meshframe-cli --project animation.mfproj help path.import
./build/meshframe-cli --project animation.mfproj schema clips
```

The installed app can be older than the checkout. An open editor executes
commands with its own binary, even when you call a newer CLI. Check its
`schema clips` for `path` and `motionPath` before editing. If it lacks them,
use a separate project with the source-built editor or headless CLI. Preserve
any existing editor session and its unsaved work.

## Choose a session

- If the user has the editor open, use that session. `meshframe-cli sessions`
  lists running sessions with their pid, kind (`editor` or `headless`),
  project path, and dirty state. With one session, the CLI connects to it
  automatically. With several, pass `--session PID`.
- Without `--project`, `--session`, or `--socket`, the CLI picks a target in
  this order: the file in `$MESHFRAME_PROJECT`, the one running session, then
  the one `.mfproj` file in the working directory. Set `MESHFRAME_PROJECT`
  once per task instead of passing `--project` to every call.
- With no editor open, start a headless session and use it for the whole
  task: `meshframe-cli serve FILE.mfproj`. It returns once the session is
  ready and prints its pid and socket. Then run `meshframe-cli --project
  FILE.mfproj CMD` as usual. While a session (headless or editor) has FILE
  open, `--project FILE` sends commands to it, so separate calls share one
  undo history. A headless session saves FILE after each change (the editor
  does not; the user saves there). When you finish, stop it with
  `meshframe-cli --project FILE.mfproj quit`. It also stops by itself after
  30 minutes without requests (`--idle-timeout SEC` before `serve` changes
  this). Running `serve` on a file that is already open prints that session.
- Without a running session, `--project FILE` runs a one-off headless
  session: the file is created if missing and saved after the command
  (`--no-save` prevents this, and always works on a private copy). GUI
  commands (`ui.*`) need a running editor.
- To start an editor yourself, run `meshframe FILE.mfproj &`, then wait until
  `meshframe-cli sessions` lists it. Stop only editors you started, with
  `meshframe-cli quit`. With unsaved changes, the editor asks
  whether to save instead of quitting, and `ui.state` shows the question in
  `dialog` with its `choices`. Answer with `ui.dialog save` or
  `ui.dialog discard`.
- An editor that starts after one crashed may ask to restore unsaved changes
  (`dialog` choices `restore`, `later`, `discard`). It blocks other input in
  the window. Ask the user before you answer `restore` or `discard`; `later`
  keeps the copy for the next launch.

Without `serve`, each headless invocation is a new session, so `undo` cannot
reach changes from an earlier invocation. You can also send many requests
through one process with `-`:

```sh
meshframe-cli --project demo.mfproj - <<'EOF'
clip.add text V2 0 4 title 'props={"text":"Hello"}'
prop.key title opacity 0 0
undo
EOF
```

Each stdin line is either words, split like a shell command line, or a JSON
request `{"cmd": "...", "args": {...}, "id": ...}`. Lines starting with `#`
are comments. Each reply is printed as one JSON line: `{"ok":true,"result":...}`
or `{"ok":false,"error":"..."}`, plus the `id` you sent.

Use `--batch -` to make a group of edits atomic. The CLI sends all stdin
lines as one `batch` request. They become one undo step, and if any command
fails, none of them take effect. The reply holds each command's result in
order, or an error naming the command that failed. A batch cannot run
`undo`, `redo`, `new`, `open`, `save`, `export`, `export.cancel`, `play`,
`pause`, `toggle`, `media.transcribe`, `timeline.transcribe`, `wait`, or `ui.*` commands. Refer to clips made in the same batch
by name.

```sh
meshframe-cli --project demo.mfproj --batch - <<'EOF'
clip.add solid V1 0 4 bg
clip.add text V2 0 4 title 'props={"text":"Hello"}'
prop.key title opacity 0 0
EOF
```

Over the socket or in JSON, send `{"cmd": "batch", "args": {"commands":
[...], "label": "..."}}`, where each item is a command line or a request
object.

## Calling commands

```sh
meshframe-cli COMMAND ARG... [name=value...]
meshframe-cli help              # every command with its usage line
meshframe-cli help clip.add     # one command's arguments
```

`help` and `schema` need no session or project. `help` prints text: each
argument with its type and description. Add `--json` for the same as JSON.

- Arguments are positional in usage order, or `name=value` in any order.
- Values are parsed as JSON when they look like JSON. Otherwise they are
  strings. Quote JSON objects for the shell: `'props={"text":"Hi","size":64}'`.
- Clips, tracks, and other targets accept an id or a name. Names must be
  unique. Use ids after splitting a clip, because both halves keep the name.
- Times and durations are in seconds: `2.5` or `2.5s`. They also accept
  frames at the project frame rate (`90f`), timecode (`00:00:03:12`,
  HH:MM:SS:FF), clock time (`1:15.5` or `1:02:03.5`), markers (`@chorus`,
  `@chorus+2f`, `@chorus-0:01`), and clip edges (`bg.start`, `bg.end`,
  `bg.end+1s`, where `bg` is a clip name or id). Replies always use seconds.
  Keyframe times are clip-local, measured from the clip's start; a marker or
  clip edge given as a keyframe time still means that point on the timeline.
- On success, a string result prints raw and an object prints as JSON. With
  `--json`, the full reply is printed. On failure, `error: MESSAGE` goes to
  stderr. Exit status: 0 for success, 1 when the command fails, 2 for usage
  or connection errors.
- Relative paths resolve against your working directory, not the editor's.

## Workflow

1. Inspect: `status`, then `show` (tracks and clips) or `show clips`. Read
   `help` and `schema` output instead of guessing argument or property names.
2. Edit with the commands below. Commands that set expressions or the script
   return `errors`. Check that it is empty.
3. Verify what you made:
   - `sheet out.png` renders a contact sheet: a grid of frames, each labeled
     with its timecode and any marker on that frame. Read the image to check
     motion, cuts, and timing in one look. By default it shows 12 frames
     across the project. `clip=NAME` limits it to one clip, `start` and `end`
     set the range, `count=N` or `every=15f` set the sampling, and `width`
     and `columns` set the layout. The reply lists each cell's time.
   - `frame out.png TIME [WIDTH]` renders one frame to PNG. Read the image.
   - `clip.bounds CLIP TIME` shows where a video clip actually draws: the box
     of covered pixels after effects (`left`, `top`, `right`, `bottom` from
     the frame's top-left), its `center` in clip `x`, `y` terms, `inFrame`
     (the fraction of covered pixels inside the frame), the frame edges it
     `crosses`, and whether it is `titleSafe` (inside the central 90%). To
     center a clip, subtract `center` from its `x` and `y`. A fully
     transparent clip reports `visible: false`, so pick a time after any
     fade-in.
   - `text.measure TEXT [size] [font]` gives a text clip's block size before
     scale and rotation, so you can choose a size that fits.
   - `clip.get CLIP TIME` shows evaluated values. `prop.get TARGET NAME TIME`
     shows one property's definition and value.
   - `audio.analyze` measures the mix, since you cannot listen to it:
     integrated loudness (`integratedLufs`, BS.1770), loudness range (needs
     3 s), true and sample peak, RMS, silent ranges (below `silence=-50`
     dBFS for 0.3 s), clipping ranges (samples at full scale, which clip on
     export), and loudness per `step` (default 0.5 s). Use `clip=NAME` or
     `start` and `end` for part of the mix, or `media=NAME` to measure an
     imported file before you place it (times are then source times).
     `waveform=PATH` also draws a PNG with silence shaded, clipping in red,
     and markers labeled. Values in dB are null for silence. Common targets:
     about -14 LUFS for online video, true peak below -1 dBTP.
   - `levels` shows audio meters at the current time. `errors` lists script,
     expression, and render errors at the current frame.
   - In a GUI session, `ui.screenshot shot.png` saves the whole window.
4. Run `check` before you hand the work back or export. It lists issues,
   each with `severity` (`error` or `warning`), `kind`, `start` and `end`,
   the clip it concerns, and a message: script errors and errors at any
   sampled time (`script`, `expression`), gaps with no video, clips past the
   end of their media, missing and unused media, clips hidden under an opaque
   full-frame clip, black frames, text off frame or outside title-safe,
   overlapping text, clipping, and loudness or true peak off target
   (`lufs=-14`, `truePeak=-1`). It samples every `step` seconds (default 0.5)
   and at clip edges. Fix errors; judge warnings against what the user asked
   for (a fade to black is intentional).
5. `save` writes the project in a GUI session; headless runs save it for you.
   Then `export out.mp4 wait=true` if the user wants a video.

## Model

`meshframe-cli schema` lists every clip kind with its properties (type,
default, range, unit, choices), every video and audio effect with its
parameters, transition types, eases, blend modes, and the Lua API. It comes
from the same specs the editor uses, so read it instead of guessing names.
`schema SECTION` shows one part, for example `schema clips` or `schema lua`.

- **Project**: settings (`width`, `height`, `fps`, `sampleRate`,
  `background`), tracks, media, clips, transitions, signals, a master audio
  effect chain, and one Lua script.
- **Tracks**: the default project has V3, V2, V1 (top to bottom) and A2, A1.
  Higher video tracks draw over lower ones. Track kinds: `video` or `audio`.
- **Clips** have a kind, track, start, duration, properties, and effect
  chains. Video tracks hold `text`, `solid`, `generator` (drawn by a script
  generator), `path`, `group`, and `media` clips. Audio tracks hold `synth` (a script synth)
  and `media` clips.
  - `media` clips are placed with `clip.media`. `media.import` names media by
    file name, extension included (`clip.mp4`). Video and audio stay linked as
    a pair until `clip.unlink`. Use `clip.speed` to change playback speed.
  - Project files store each media path relative to the project file, plus
    its absolute path. On open, the relative path wins if the file is there,
    so a folder holding a project and its media can move as a whole; a
    project file moved alone still finds media by the absolute path.
  - Image files (PNG, JPEG, and others FFmpeg reads) import as `image`
    media. `clip.media` places them as a 5-second video clip; change the
    length with `clip.trim`. They show the same picture throughout.
  - `fit` sizes a media clip before `scale`: `contain` (default) fits the
    whole picture inside the frame, `cover` fills the frame and crops the
    overflow, `stretch` fills it exactly, and `none` keeps one source pixel
    per project pixel.
  - Text clips: `align` (`left`, `center`, `right`) places shorter lines in
    the block. `wrap` breaks lines at spaces to fit a width in pixels (0
    for none). `lineHeight` multiplies the line spacing. `outline` (pixels)
    and `outlineColor` draw a border around the glyphs. `text.measure` takes
    the same `wrap`, `lineHeight`, and `outline` and returns the lines.
  - Video clips share `x`, `y` (pixels from the frame center; +y is down),
    `scale`, `rotation` (degrees), `opacity`, and `blend`. Audio clips share
    `gain` (dB) and `pan`.
  - `anchorX` and `anchorY` (pixels from the clip's center) name the point
    that `scale` and `rotation` keep in place. They do not move the clip at
    scale 1 and rotation 0, so `anchorX=200 scale=1.2` zooms in on a point
    200 px right of center.
  - `parent` names another video clip, by name or as `#id`. The child's `x`,
    `y`, `scale`, `rotation`, and `opacity` then apply inside the parent's:
    it moves, scales, turns, and fades with the parent. A `group` clip draws
    nothing and exists to be a parent. A child still shows only during its
    own time range. `errors` reports a missing or ambiguous parent and
    parent cycles.
- **Effects** run in chain order. Audio effects can also go on `master`.
  Video effects work on any video clip, including text and images.
  `drop_shadow` draws a blurred, offset copy of the clip's shape behind it.
  `crop` removes edges as fractions of the clip (`left=0.1`). `mask` keeps
  the `inside` or `outside` of a `rectangle` or `ellipse` with a `feather`;
  its `x` and `y` are pixels from the clip's center, so it moves with the
  clip.
  Effect parameters are properties, so they can be keyed or driven by
  expressions too.
- **Transitions** blend clip A into clip B over a window centered on B's
  start. The transition's curve maps progress to mix.
- **Signals** are named project values, constant or expression, read as
  `sig.NAME`.
- **Markers** are named timeline times. Names use letters, digits, and `_`
  and are unique. Add markers for beats, sections, and cue points, then
  place clips and keys at `@name` and read `marker.NAME` in expressions and
  the script. Moving a marker updates everything that reads it through
  `marker.NAME`; clips placed with `@name` keep their time. A marker with a
  `title` starts a chapter: MP4 exports carry the chapters, and `chapters`
  lists them as YouTube description lines.
- **Eases** shape keyframe segments and transition curves. A key's ease
  shapes the segment that starts at that key.
- Colors are `#rrggbb` or `#rrggbbaa`. In Lua, use `rgb()`, `gray()`, or `hsv()`.

## Commands

Run `meshframe-cli help NAME` for exact arguments.

| Area | Commands |
| --- | --- |
| Files | `new`, `open PATH`, `save [PATH]`, `status`, `show [WHAT]`, `schema [SECTION]`, `quit` |
| Project | `settings [width] [height] [fps] [sampleRate] [background]` |
| Tracks | `track.add KIND [NAME]`, `track.ensure TRACKS [order]`, `track.set TRACK [name] [muted] [hidden] [locked] [gain] [limit]`, `track.loudness TRACK LUFS [peak] [start] [end]`, `track.move TRACK INDEX`, `track.remove TRACK` |
| Media | `media.import PATH`, `media.list`, `media.refresh [force]`, `media.inspect MEDIA [sheet] [count] [threshold]`, `media.speech MEDIA [start] [end] [pad] [min] [threshold] [place] [track] [audioTrack]`, `media.transcribe MEDIA [model] [language] [force] [start] [end] [prompt]`, `transcript.get MEDIA [start] [end] [words]`, `transcript.find TEXT [media]`, `timeline.transcribe [tracks] [start] [end] [prompt] [model] [language]`, `timeline.transcript [start] [end] [words]`, `captions PATH [replace] [lineLength]`, `media.remove MEDIA` |
| Clips | `clip.bounds CLIP [TIME]`, `text.measure TEXT [size] [font]`, `clip.add KIND TRACK START DURATION [NAME] [PROPS] [insert]`, `clip.media MEDIA [START] [TRACK] [AUDIOTRACK] [insert]`, `clip.get CLIP [TIME]`, `clip.move CLIP START [TRACK]`, `clip.trim CLIP START DURATION [ripple]`, `clip.split CLIP TIME`, `clip.speed`, `clip.rename`, `clip.unlink`, `clip.remove CLIP [ripple]`, `close-gaps [start] [end]` |
| Paths | `path.import PATH TRACK START DURATION [NAME]` |
| Properties | `prop.set TARGET NAME VALUE`, `prop.key TARGET NAME TIME VALUE [EASE]`, `prop.unkey TARGET NAME TIME`, `prop.expr TARGET NAME EXPR`, `prop.get TARGET NAME [TIME]` |
| Effects | `effect.add TARGET TYPE [INDEX]`, `effect.enable EFFECT [ENABLED]`, `effect.move EFFECT DELTA`, `effect.remove EFFECT` |
| Transitions | `transition.add A B [TYPE] [DURATION]`, `transition.set TR [TYPE] [DURATION]`, `transition.curve TR CURVE`, `transition.remove TR` |
| Markers | `marker.add [NAME] [TIME] [title]`, `marker.move MARKER TIME`, `marker.rename MARKER NAME`, `marker.title MARKER TITLE`, `marker.remove MARKER`, `show markers`, `chapters [PATH]` |
| Reactive | `signal.set NAME value=V` or `expr=E`, `signal.remove NAME`, `script.get`, `script.set [SOURCE] [file=PATH] [files=LIST]`, `eval CODE [TIME]`, `graph [TIME]`, `errors` |
| Transport | `play`, `pause`, `toggle`, `seek TIME`, `time` |
| History | `undo`, `redo`, `history`, `batch COMMANDS [LABEL]`, `diff SINCE`, `wait [since] [timeout]` |
| Output | `check [step] [lufs] [truePeak] [ignore]`, `audio.analyze [start] [end] [clip] [media] [step] [silence] [waveform] [width]`, `frame PATH [TIME] [WIDTH] [HEIGHT]`, `sheet PATH [start] [end] [count] [every] [clip] [width] [columns]`, `export PATH [width] [height] [start] [end] [crf] [wait] [lufs] [peak]`, `export.status`, `export.cancel`, `levels`, `log [SINCE]` |
| Selection | `select [clips] [track] [media] [effect] [transition] [prop]` |
| GUI | `ui.state`, `ui.space N`, `ui.swap N`, `ui.layout NAME [space]`, `ui.pane N VIEW [space]`, `ui.actions`, `ui.action ID`, `ui.dialog CHOICE`, `ui.bind ID [KEYS]`, `ui.theme [SLOT] [COLOR]`, `ui.settings [set]`, `ui.screenshot PATH` |

Notes:

- `prop.*` targets are clips, effects (by id), or transitions (by id).
  `prop.set` replaces keys or an expression with a constant.
- Linked media clips move, trim, split, change speed, and delete together.
  Pass `linked=false` to edit one side only. Speed changes keep the clips'
  timeline bounds and source offsets.
- Ripple edits keep the timeline packed. `clip.remove CLIP ripple=true`
  pulls later clips left by the removed time. `clip.trim ... ripple=true`
  shifts later clips by the change in end time. `insert=true` on `clip.add`
  or `clip.media` pushes later clips right, and splits a clip that spans the
  start on the same track. `close-gaps` removes time where no track has a
  clip. A ripple shifts clips that start at or after the edit point on every
  track, and markers there too. It fails when a clip on a locked track would
  shift, or when another clip starts inside removed time.
- To place clips end to end, start each at the previous one's edge:
  `clip.add solid V1 intro.end 3 bg`.
- `transition.curve` takes an ease name or a JSON key list such as
  `'[{"t":0,"v":0},{"t":1,"v":1,"interp":"linear"}]'`.
- `export` writes MP4 (H.264 and AAC) or, for a `.wav` path, audio only. It
  runs in the background. Use `wait=true` to reply when it finishes, or poll
  `export.status`. `crf` is 0 to 51, and lower means higher quality. On macOS
  it sets VideoToolbox's constant quality, so the default of 18 gives files
  about 1.5 times as large as x264 would at the same quality. Titled markers
  in the exported range become MP4 chapters.
- `chapters [PATH]` lists the chapters as `M:SS Title` lines for a YouTube
  description, writes them to PATH when given, and reports `problems` that
  keep YouTube from showing them: the first must start at 0:00, there must
  be at least three, and each must last at least 10 seconds.
- `export` covers the whole timeline by default, script clips included.
  `lufs=-14` sets a loudness target: a first pass measures the mix, then a
  static gain reaches the target and a peak limiter holds `peak` (default
  -1 dBFS). This is not a moment-to-moment normalizer, so the mix keeps its
  dynamics. `export.status` reports `measuredLufs` and the `gain` applied.
- `track.ensure V1:video,Titles:video,A1:audio,Music:audio` adds the listed
  tracks that are missing and puts them at the bottom in that order. A name
  without `:KIND` must already exist. It makes no undo step when nothing
  changes, so build scripts can call it every time.
- `check ignore=unused-media:whoosh*.wav,gap` leaves out issues by kind, or
  by kind and a glob on the clip name, media name, or media path
  (`unused-media:*/assets/sfx/*`). The reply counts them in `ignored`.
- `select` changes what the GUI's inspector, curves, and effects views show.
- Each change raises the `revision` in `status`. `diff SINCE` lists the
  objects added, removed, and changed since that revision, with the old and
  new value of each changed field, and the label and source (`gui` or `cli`)
  of each revision in between. The session keeps the last 200 revisions.
- `wait [since] [timeout]` replies when the revision passes `since` (default:
  the current one), with the same diff. After `timeout` seconds (default 30)
  it replies with `timedOut: true`. Use it to see what the user changes in
  the GUI: read `revision` from `status`, then call `wait` in a loop with the
  last reply's `revision`.

## Shapes and path animation

Use `clip.add path` for vector objects. These primitives support Manim-like
animation; they do not execute Manim Python scenes. Run `schema clips` for
current defaults and `help path.import` for import arguments. Choose `shape=rectangle`, `ellipse`,
`line`, or `triangle`, with `width` and `height` in local pixels. Choose
`shape=path` and set `path` to SVG path data for custom geometry. Coordinates
are relative to the object's origin; positive y points down. The clip origin
starts at the frame center. `fill`, `stroke`, `strokeWidth`, and `fillRule`
control paint. The default stroke is 2 pixels. `strokeLinecap` chooses
`butt`, `round`, or `square`; `strokeLinejoin` chooses `miter`, `round`, or
`bevel`. `strokeMiterLimit` limits sharp corners. Use `#00000000` for
transparent paint. A nonempty `path` overrides the procedural `shape`.

`path.import drawing.svg V2 0 4` creates one editable clip per SVG element,
in paint order, as one undo step. It embeds geometry and paint in the project.
The command returns an array of clip objects, including their IDs and names.
Use those IDs for later edits when an import produces several clips. A supplied
name becomes `NAME 1`, `NAME 2`, and so on for multiple elements. Import failure
leaves the project unchanged. The original file is not required for rendering. The importer applies SVG
viewBox scaling and `preserveAspectRatio` alignment, then centers the viewport
at the clip origin. Without explicit viewport dimensions, it uses the viewBox
size. It retains geometry outside the viewport without clipping, including
with `slice`. `.path` and `.txt` files contain raw SVG path data in local
coordinates. Use these formats for geometry; use `media.import` for ordinary
raster images and video.

SVG import supports paths (including curves and arcs), rectangles with rounded
corners, circles, ellipses, lines, polylines, and polygons. It preserves group
transforms, inherited paint, fill rules, and standard stroke caps and joins.
Lengths must be numbers or pixels. Paint accepts hex colors, `none`, and the
names black, white, red, green, and blue.

The importer reports an error for unsupported features: gradients, text,
embedded images, references (`use`), CSS classes, filters, masks, clip paths,
dashed strokes, nested SVGs, document types, and group opacity other than 1.
Stroked objects require transforms with uniform scale and no shear. Element
opacity other than 1 requires either fill or stroke; use separate paint opacity
when both are present. Convert unsupported artwork to plain paths first.
Files and individual flattened path strings have a 1 MiB limit. SVGs have
limits of 32,768 sampled points, 4,096 elements, and 64 nesting levels. Rendering
also limits raster dimensions and work, and reports excessive geometry in
`errors` instead of rendering it.

Animate numeric properties with the usual keyframes, expressions, or signals:

```sh
meshframe-cli clip.add path V2 0 4 drawing 'props={"shape":"path","path":"M -120 0 Q 0 -120 120 0","fill":"#00000000","stroke":"#65d5d0","strokeWidth":4}'
meshframe-cli prop.key drawing trimEnd 0 0
meshframe-cli prop.key drawing trimEnd 2 1 ease-in-out
meshframe-cli effect.add drawing drop_shadow
meshframe-cli prop.set drawing motionPath 'M -200 0 C -100 -100 100 100 200 0'
meshframe-cli prop.expr drawing motionProgress progress
meshframe-cli prop.set drawing motionRotate 1
```

`trimStart` and `trimEnd` reveal the stroke by distance, from 0 to 1. The fill
appears when the full stroke is visible (`trimStart=0`, `trimEnd=1`).
`targetPath` holds a second SVG path; animate `morph`
from 0 to 1 to interpolate sampled points along corresponding contours.
Contour counts and open/closed status must match. Contour order, direction,
and start points determine correspondence. Use fill/opacity keys for fades.

For example, morph two closed triangles with corresponding vertices:

```sh
meshframe-cli clip.add path V2 0 4 morphing 'props={"path":"M -80 60 L 0 -60 L 80 60 Z","targetPath":"M -100 40 L 0 -100 L 100 40 Z","fill":"#65d5d0"}'
meshframe-cli prop.key morphing morph 0 0
meshframe-cli prop.key morphing morph 3 1 ease-in-out
```

These examples target the selected session. For a headless project, add
`--project animation.mfproj` before each command. Use a persistent session or
`--batch -` when edits must share an undo history.

All visual clips, including text and media, accept `motionPath`,
`motionProgress`, and `motionRotate`. Positions along the path add to `x`
and `y`. With `motionRotate=1`, the path's tangent adds to `rotation`.
Path clips use the same effects, blend modes, clip edits, and transitions
as other visual clips. Inspect the evaluated properties with `clip.get`,
then render `sheet` and `frame`. Run `check` and inspect `errors` before export.

Lua uses the same properties:

```lua
mf.clip{kind="path", track="V2", start=0, duration=4, shape="ellipse",
        width=40, height=40, fill="#65d5d0",
        motionPath="M -200 0 C -100 -100 100 100 200 0",
        motionProgress=function() return progress end}
```

`examples/path-animation.sh` creates a project, a contact sheet, and a video
with SVG import, draw-on, motion, morphing, a shadow, and a crossfade. Pass a
new output directory; it refuses to overwrite an existing project.

## Working with footage

Look at media before you place it:

- `media.inspect MEDIA` reports the file's size, duration, and streams;
  scene `cuts` (source times where the picture changes; `threshold=0.15`,
  lower finds more); the audio's loudness, peaks, and silent ranges; and
  whether it has a transcript. `sheet=PATH` also writes a contact sheet of
  the file (`count=12`).
- `media.transcribe MEDIA` turns speech into text with word timings and
  stores it in the project, so later calls are instant (`force=true` redoes
  it). It needs `whisper-cli` (`brew install whisper-cpp`) and a model file:
  `model=PATH`, `$MESHFRAME_WHISPER_MODEL`, or a large-v3-turbo model or
  else `ggml-base.en.bin` in `~/.cache/meshframe/whisper`. If either is missing, the
  error says how to get it; ask the user before installing or downloading.
  Transcription can take a while for long files, so over the socket pass
  `--timeout 0` (or a long timeout) to the CLI.
- `media.transcribe MEDIA start=S end=E` transcribes only that source range
  and replaces the words in it, keeping the rest of the transcript.
  `prompt="..."` gives whisper text to continue from: a punctuated sentence
  that uses the names to spell keeps capitals, punctuation, and spellings.
- `transcript.get MEDIA [start] [end] [words=true]` shows the transcript
  between source times.
- `timeline.transcribe [tracks] [prompt]` mixes the audio tracks (default
  every unmuted one; `tracks=A1,Voice` to choose) from the first clip to
  the last, transcribes the mix, and stores the words in timeline seconds.
  Words whisper gives one shared start get their own, spread by letter count.
  `timeline.transcript` shows them, and the project script reads them as
  `transcript.words` (see scripting). Run it again after you change the
  voice edit.
- `media.speech MEDIA [start] [end]` lists the spoken ranges between pauses:
  quiet (20 ms windows under `threshold`, default -40 dBFS) of at least
  `min` seconds (default 0.5) is cut, keeping `pad` seconds (default 0.07)
  on each side. `place=TIME` also places the ranges back to back from that
  timeline time as linked media clips: jump cuts in one undo step.
- A media file that changes on disk (by size or modification time) is probed
  again when the project opens, and every second in a running session. Its
  decoded frames and audio are read again, and its transcript is dropped.
  `media.refresh` does this now; `force=true` probes every file.

Audio cleanup uses effects (`schema audioEffects`): `highpass`, `eq` (a
peaking band: `freq`, `gain`, `q`), `compressor`, `limiter` (`ceiling`,
`release`), and `denoise`, which runs RNNoise at 48 kHz through FFmpeg's
`arnndn`. `denoise` needs a model file: `model=PATH.rnnn`,
`$MESHFRAME_RNNOISE_MODEL`, or the first `.rnnn` file in
`~/.cache/meshframe/rnnoise`; without one it passes audio through and
`errors` says why. RNNoise removes anything that is not speech, so keep
music on another track. For the level, `track.loudness Voice -16 peak=-3`
measures that track alone and sets its static `gain` and peak `limit`
(`track.set` changes them; `limit=off` removes the limiter).
- `captions PATH [replace] [lineLength]` writes captions for the speech on
  the timeline: SRT, or WebVTT for a `.vtt` path. It uses the transcripts of
  media clips on unmuted audio tracks, at the times the clips play them, so
  transcribe the media first. Captions follow sentences and pauses, with up
  to two lines of `lineLength` characters (default 42). Pass names whisper
  mishears as `replace='{"VLLM": "vLLM"}'`, then read the file for others.
- `transcript.find TEXT [media]` finds spoken words, ignoring case and
  punctuation. Each match gives source `start` and `end` and, under
  `timeline`, every clip that plays it with its timeline times (`partial`
  when the clip trims part of it). Use these to cut by what people say: find
  the first and last words of the part to keep, then `clip.split` and
  `clip.trim` at those times.

## Expressions and scripting

Property and signal expressions are Lua expressions. They can read `t`
(project time), `lt` (time since the clip's start), `progress` (0 to 1 across
the clip or transition), `sig.NAME`, `marker.NAME`, `transcript.words`, `prop("clip name", "prop")`, project
settings, math and color helpers, and functions defined in the project script.
`schema lua` lists every variable and helper with its signature.

Examples:

```sh
meshframe-cli prop.expr title x "sin(t * 3) * 100"
meshframe-cli prop.expr bg color "hsv(t * 0.1, 0.6, 0.4)"
meshframe-cli signal.set beat expr="exp(-fmod(t * 2, 1) * 6)"
meshframe-cli prop.expr logo scale "1 + sig.beat * 0.1"
meshframe-cli prop.expr shadow opacity 'prop("title", "opacity") * 0.5'
```

The project script (`script.set`) runs whenever it changes. It can declare:

```lua
-- Signals, constant or computed per frame.
mf.signal("pulse", function() return exp(-fmod(t * 2, 1) * 6) end)

-- Generators draw a clip's image. g has w, h, t, lt, and progress, and the
-- drawing methods in `schema lua` (canvas). Coordinates are project pixels.
mf.generator("rings", function(g)
  g:clear(gray(0.05))
  for i = 1, 6 do g:circle(g.w / 2, g.h / 2, i * 40 * (1 + sig.pulse * 0.2), hsv(i / 6, 0.5, 0.9, 0.3)) end
end)

-- Synths return one sample in -1..1 for a timeline time.
mf.synth("tone", function(time) return sin(time * 2 * pi * 220) * 0.2 end)

-- Clips the script owns. They appear on the timeline as read-only. Property
-- values can be constants or functions.
for i = 0, 3 do
  mf.clip{ track = "V3", kind = "text", text = "Item " .. i, start = i, duration = 1,
           x = function() return -300 + lt * 200 end }
end

-- mf.clip returns a handle. parent = handle makes a clip follow another one,
-- usually a group, which draws nothing.
local card = mf.clip{ track = "V2", kind = "group", start = 4, duration = 3, x = -200,
                      rotation = function() return 3 * (1 - progress) end }
mf.clip{ track = "V2", kind = "solid", color = "#ffffff", start = 4, duration = 3, parent = card, scale = 0.4 }
mf.clip{ track = "V3", kind = "text", text = "Hello", start = 4, duration = 3, parent = card, y = 60 }

-- media(name) reads an imported file: width, height, duration, fps, kind,
-- hasVideo, hasAudio (w, h, dur for short), or nil. The script reruns when media
-- changes. measure(text, size, font) or measure(text, {size=, font=, wrap=,
-- lineHeight=, outline=}) returns the block a text clip draws: width, height,
-- lines, lineHeight, in pixels before scale. Use both to size layouts.
local photo = media("photo.png")
local label = measure("Photo", 48)
if photo then
  mf.clip{ track = "V3", kind = "text", text = "Photo", size = 48, start = 0, duration = 4,
           y = photo.h * 0.4 / 2 + label.height / 2 }
end

-- transcript.words and transcript.segments hold the speech timeline.transcribe
-- found: {text, start, ["end"], dur} in timeline seconds, empty before. The
-- script reruns when they change.
for _, w in ipairs(transcript.words) do
  mf.clip{ track = "V4", kind = "text", text = w.text, start = w.start, duration = w.dur, y = 400 }
end

-- Script clips take an effect chain. Types and parameters are the video or
-- audio effects in `schema videoEffects` or `schema audioEffects`, chosen by
-- the clip's track. Parameters
-- can be functions too; unset ones use their defaults.
mf.clip{ track = "V2", media = "photo.png", start = 0, duration = 4, effects = {
  { type = "drop_shadow", opacity = 0.4, x = 0, y = 12, blur = 24 },
  { type = "blur", radius = function() return 8 * (1 - progress) end },
} }

mf.log("script loaded")  -- appears in `log` and the console view
```

`script.set` replies with what the script declared. A script error is
reported with its line number, and nothing the script declares takes effect
until the error is fixed. Use `script.set file=path.lua` for longer scripts.
`script.set files=lib/core.lua,scene.lua` (or a JSON list) runs several
files in order in one environment, so later files can call functions the
earlier ones define. The project stores them as one script with a
`--@file NAME` line before each file. Errors then carry `file` and `line`
within that file, and an `mf.clip` error inside a helper also names the
outer line that called it (`called from scene.lua:12`). Run `script.set`
again after you edit a file; the project keeps the text, not the paths.
`eval CODE [TIME]` runs Lua in the same environment, which is useful for
checking an expression before you set it.

## Driving the GUI

These commands need a running editor. Read the result back with
`ui.screenshot` (the whole window) or `ui.state`.

- 10 spaces (`ui.space 1`–`10`), each with a layout preset: `editor`,
  `single`, `columns-2`, `columns-3`, `rows-2`, `grid-2x2`, `main-stack`,
  `code`.
- Panes are numbered from 1 in reading order. Views: `preview`, `timeline`,
  `media`, `inspector`, `video-effects`, `audio-effects`, `curves`, `script`,
  `graph`, `meters`, `scopes`, `console`, `history`, `export`, `settings`.
- `ui.state` also shows the status bar `notice`, such as an export result.
- `ui.actions` lists every action with its keys. `ui.action ID` runs one, for
  example `transport.toggle`, `edit.split`, `file.save`, or `app.quit`.
- `ui.bind ID "Alt+1, Ctrl+1"` rebinds an action. `ui.bind ID` with no keys
  restores its defaults. `ui.theme SLOT #rrggbb` recolors a theme slot, and
  `ui.theme` with no arguments lists the slots. These changes persist in the
  user's settings file, so make them only when asked.

## Example: a short title sequence

`examples/demo.sh` builds a complete project this way and exports it. A
smaller version:

```sh
P="--project title.mfproj"
meshframe-cli $P settings width=1280 height=720 fps=30
meshframe-cli $P clip.add solid V1 0 5 bg 'props={"color":"#101820"}'
meshframe-cli $P clip.add text V2 0.5 4 title 'props={"text":"Hello","size":120}'
meshframe-cli $P prop.key title opacity 0 0
meshframe-cli $P prop.key title opacity 0.6 1 ease-out
meshframe-cli $P prop.expr title y "sin(t * 2) * 10"
meshframe-cli $P effect.add title vignette
meshframe-cli $P sheet check.png       # look at it
meshframe-cli $P export title.mp4 wait=true
```

In zsh, `$P` does not split into words, so spell the option out or use bash.
