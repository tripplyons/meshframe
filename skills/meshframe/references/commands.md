# Sessions, commands, and the project model

Read this to edit an existing project clip by clip, to share a project with another client, or to
look up a command. To make a new video, write a script instead: see [SKILL.md](../SKILL.md).

## Sessions

- `meshframe-cli sessions` lists running sessions with their pid, project
  path, and dirty state. With one session, the CLI connects to it
  automatically. With several, pass `--session PID`.
- Without `--project`, `--session`, or `--socket`, the CLI picks a target in
  this order: the file in `$MESHFRAME_PROJECT`, the one running session, then
  the one `.mfproj` file in the working directory. Set `MESHFRAME_PROJECT`
  once per task instead of passing `--project` to every call.
- Start a session and use it for the whole task: `meshframe-cli serve FILE.mfproj`. It returns once the session is
  ready and prints its pid and socket. Then run `meshframe-cli --project
  FILE.mfproj CMD` as usual. While a session has FILE open, `--project FILE`
  sends commands to it, so separate calls share one undo history. The session
  saves FILE after each change. When you finish, stop it with
  `meshframe-cli --project FILE.mfproj quit`. It also stops by itself after
  30 minutes without requests (`--idle-timeout SEC` before `serve` changes
  this). Running `serve` on a file that is already open prints that session.
- Without a running session, `--project FILE` runs a one-off session: the file is created if missing and saved after the command
  (`--no-save` prevents this, and always works on a private copy).

Without `serve`, each invocation is a new session, so `undo` cannot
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
`pause`, `toggle`, `media.transcribe`, `timeline.transcribe`, or `wait`. Refer to clips made in the same batch by
name.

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
- Relative paths resolve against your working directory, not the session's.

## Inspect, edit, verify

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
     and `columns` set the layout. The reply lists each cell's time. `mode`
     draws other pictures; see [Sheets that explain](#sheets-that-explain).
   - `frame out.png TIME [WIDTH]` renders one frame to PNG. Read the image.
     `crop`, `clip`, and `ids` show parts and names; see
     [Close-ups and names](#close-ups-and-names).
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
     and markers labeled. Add [`spectrogram=PATH`](#spectrogram) for a frequency view. Values in dB are null for silence. Common targets:
     about -14 LUFS for online video, true peak below -1 dBTP.
   - `levels` shows audio meters at the current time. `errors` lists script,
     expression, and render errors at the current frame.
4. Run `check` before you hand the work back or export. It lists issues,
   each with `severity` (`error` or `warning`), `kind`, `start` and `end`,
   the clip it concerns, and a message: script errors and errors at any
   sampled time, gaps, problems with media and sound (`lufs=-14`,
   `truePeak=-1`), and text that cannot be read. [What check
   finds](#what-check-finds) has every kind. It samples every `step` seconds
   (default 0.5) and at clip edges. Fix errors; judge warnings against what
   the user asked for (a fade to black is intentional).
5. Run `export out.mp4 wait=true` if the user wants a video, and fix the
   `problems` it lists. Changes are already saved.

## Sheets that explain

`sheet PATH mode=...` draws one PNG that shows what single frames do not. Without `mode` it is the plain grid.
Every reply lists the times shown, and `errors` met on the way. An argument that a mode does not take is an error.
`scene=` takes a scene's name or number.

**`mode=onion`** lays moments of one stretch over each other, to judge motion:

```sh
meshframe-cli sheet a.png mode=onion scene=arc              # the first second of a scene
meshframe-cli sheet a.png mode=onion start=3 end=3.8 count=10
meshframe-cli sheet a.png mode=onion clip=title             # one clip or group, with its path
```

- The moments are numbered and colored from blue (first) to orange (last), and a strip below gives their times.
  The last is drawn in full, the first a little lighter, and those between grow stronger.
- Steps are equal, so the gaps show the speed. Even gaps are linear; gaps that shrink ease out; gaps that grow ease
  in; numbers that pass the last place and come back overshoot. `5-8` means that it rested from 5 on.
- It needs `scene`, `clip`, or `start`. It shows one second unless `end` says more. A scene starts after the
  transition into it. `count` is 2 to 24 (8), or `every=0.05` sets the step.
- Without `clip`, what moves is told from what stands still by comparing the frames. When most of the picture
  changes, as in footage from a moving camera, that fails, and `note` says so. Take one clip then.
- With `clip`, only that clip or group is drawn over the last frame, which is toned down, with the path of its middle.
  `moments` lists its middle `x`, `y` in project pixels from the top left, `moved` since the moment before, `scale`,
  `rotation`, and `opacity`. The strip shows opacity and scale when they change, for fades and pops.
  A drawing is a clip too, but its middle is that of all it draws, so use `scene` or `start` for the shapes in one.
- A scene's camera is held still where it shows the most, so that it does not smear everything. `cameraHeld` in
  the reply says when it would have moved. `camera=true` lets it move. Elements with a `z` still shift a little.
- `width` is the project's up to 1920. Use `width=1200` for a smaller file.

**`mode=cuts`** draws a row for each scene change: five frames from before it to after it.

- A plain cut shows -0.2 s, the last frame before, the first after, +0.1, and +0.2 s. A transition is spread over its
  whole length. Each row is titled with both scenes, the transition, and the line.
- Look for a flash of an empty or black frame, a jump in color that has no cause, and an incoming scene that is
  still empty when it should land.
- `scene=NAME` shows only the cuts into and out of it; `start` and `end` limit the range. Long videos have pages of
  about 7 cuts: `pages` in the reply says how many, and `page=2` draws the next. `count` sets the cuts to a page.
- Without `mf.scene`, the cuts are those of the timeline: where a clip starts as another on its track ends, and where
  footage starts or ends over another track. `clip=NAME` shows those at both ends of a clip.

**`mode=phone`** draws frames of each scene 360 px wide, which is how large a phone held upright shows them.
Text that you cannot read here is too small. `count` is the frames of each scene (2, late enough for text to have
arrived), and `scene` and `page` work as above. Pages stay small enough that viewers do not shrink them.

`build video.lua mode=onion scene=NAME`, `mode=cuts`, and `mode=phone` draw the same after running the script, to
`video-onion.png` and so on. There, `frames` is the `count` of `onion` and `phone`.

## The fastest moment

`clip.motion NAME [start] [end]` measures a clip, an element, or a group over its time, or over part of it:

```sh
meshframe-cli clip.motion ball start=3 end=4
```

- `fastest` has the `time` and `frame` at the end of the fastest step, `x` and `y` of the middle there, in project pixels from
  the top left, `pixelsPerSecond`, `pixelsPerFrame`, and where the step came `from`. It is null when nothing moves. Above about
  a tenth of the frame's width in each frame, the eye sees separate pictures: use `motionBlur`, or more time.
- A place that changes at once is no motion, however short the time. `jumps` lists the first 8 with their time and length,
  and `moreJumps` counts the others. `appears` is where an element comes in at once, and `note` says it in words.
- A scene's camera is held still unless `camera=true`; `cameraHeld` says so.
- What moves only in parts, such as letters of a reveal, or by effects, stands still for this. A drawing is `measured` by the box
  of what it draws. `sheet mode=onion clip=NAME` gives the same numbers as `motion`.

## Video scopes

Measure a still image or a frame at a time in the project. Give a PNG path for four charts.
For a close look at skin tones or a backdrop, use `crop=x,y,width,height` in whole pixels
from the top left. The crop applies after any project frame resizing.

```sh
meshframe-cli scopes still.png chart.png                 # no project needed
meshframe-cli --project video.mfproj scopes 2.5 shot.png width=1280
meshframe-cli --project video.mfproj scopes 45f crop=120,100,400,240 histogram=true
```

- **Luma waveform** plots display brightness against horizontal position. A flat line at 255
  can indicate clipped highlights. The **RGB parade** splits the same view by channel.
- **Vectorscope** plots Rec. 709 Cb horizontally and Cr vertically, with boxes for 75% color
  bars. Neutral pixels gather at the center. Greater distance means stronger chroma.
- **Histograms** show RGB counts in color and luma in white on a logarithmic scale.
  `histogram=true` also returns all 256 counts for each channel.
- The report gives the mean, range and percentiles of each channel and luma in 8-bit display
  codes. `contrast.rms` is the population standard deviation of luma. `clip` gives fractions
  from 0 to 1 for pure black and white, any channel at 0 or 255, and luma at 0–2 or 253–255.
  Only fully opaque pixels count. An entirely transparent or translucent area gives an error.

To adjust a shot, use [levels](footage.md#levels) or [curves](footage.md#color-curves) and
check the same frame again. Their default inputs are in linear light, while scopes use display codes.

### Sample a color

To pick a color from a still, run `meshframe-cli scopes still.png probe=0.25,0.5 radius=3`.
The two fractions go from 0 to 1 across and down. Here the center is a quarter of the way
across and halfway down. The same probe works on a project frame at a different size.

- The default radius of zero samples one pixel. A radius of 3 takes a 7 by 7 square,
  clipped at the picture edges. Choose either a probe or a crop.
- `meanColor` gives a hex swatch. `saturation` is the HSV saturation of that mean color.
  Each channel's `stdDev` measures local variation. `tint` shows the red and blue offsets
  from green, useful for checking what should be a neutral surface.
- Read `probe.x` and `probe.y` for the center pixel and `crop` for the sampled bounds.

## Comparing pictures

`compare A B [PATH]` tells how much two pictures differ. Each side is a picture file or a time of the project:

```sh
meshframe-cli frame before.png 3.2                     # then change something
meshframe-cli compare before.png 3.2 diff.png          # what the change did to that frame
meshframe-cli compare 3.2 4.7 width=960                # two times of one project
meshframe-cli compare old.png new.png                  # two files need no project
```

- `identical` is true when every byte is the same. `psnr` is in dB, higher when more alike and null when identical: a high score can still hide a small local change. `ssim` is 1 for the same picture and falls as shapes and texture change.
- `largest` is the largest difference of a color channel, 0 to 255, with its place and both colors. `changed` is the share of pixels that
  differ by more than 2, which is what rounding makes, and `area` the box around them.
- The picture shows A in dark gray, and what differs from violet (little) over red to yellow (much), with that box.
- A frame is drawn as large as the file on the other side. Files of different sizes are an error unless `scale=true`, which
  stretches B to the size of A and says so.

### Locate a difference

For example, `compare before.png after.png patch.png crop=100,80,300,200 details=true`
compares only the selected patch. Use whole pixels in the first picture after any resizing.
The output PNG, reported width and height, error coordinates and alignment all refer to that
crop. Omit `crop` to measure the full picture.

- `details=true` returns `p50`, `p90`, `p95` and `p99` of the largest absolute channel
  difference at each pixel. A low median and high p99 can indicate a localized change.
- `bias` gives signed channel averages of B minus A and `meanAbsolute` gives their absolute
  errors. Both arrays use premultiplied red, green, blue, alpha order. `rmse` is the root
  mean squared channel error. Like `meanDifference`, it omits alpha for two opaque pictures.
- `worstTiles` divides the picture into up to 8 by 8 tiles and lists the five changed tiles
  with the highest mean absolute error. Right and bottom bounds are exclusive.

### Find a shift

Use `compare before.png after.png align=16` to estimate how far to move the **second** image
to match the first. Positive `alignment.dx` moves it right and positive `dy` moves it down.
The normal scores and difference PNG always show the original comparison.

- The search is approximate and covers integer translations. Give a limit of 1–256 pixels.
  Each axis is capped at a quarter of its length. Use the smallest useful limit.
- `alignment.before` and `after` give the mean absolute difference over four premultiplied
  RGBA channels, measured on the same interior pixels. The search margin on each side is
  omitted so that moving content off the canvas cannot improve the score.
- A large `improvement` suggests framing accounts for much of the difference. Repeating
  textures and blank backgrounds can give ambiguous answers. Ties favor smaller shifts.

## Looking at a finished file

`frames FILE [PATH]` reads a video file itself, not the project that made it. It needs no project:

```sh
meshframe-cli frames video.mp4 a.png                   # 9 frames from the first to the last
meshframe-cli frames video.mp4 a.png time=3.2          # each frame around 3.2 s; time=96f is frame 96
meshframe-cli frames video.mp4 a.png time=3.2 every=0.1 count=16
meshframe-cli frames video.mp4 still.png time=3.2 count=1   # one plain frame, for compare
```

- The sheet names each frame by its number from 0, its exact time, and the loudest sample from it to the next one shown. Below is
  the sound, marked where the frames start.
- `shown` lists the same: `index`, `time`, `end`, and `peakDbfs`, null for silence. `audio.peaks` has the loudest moments with their
  times: the hit should lie on the frame that shows what it belongs to.
- `duration`, `fps`, `frames`, `lastFrame`, and `videoEnd` come from the frames in the file, and `audio` says where the sound starts and how long it is.
  Times count from the first frame. `steady` is false when frames are missing or late, and `irregular` lists where.

## Finding by meaning

`schema search='...'` answers a few words about what you want with up to 8 commands, effects, elements, and Lua calls, best
first: what each is for, how it is written, and where to read on. It needs no project. A `section` lists everything of a kind instead.

```sh
meshframe-cli schema search='footage inside letters'
```

## Close-ups and names

- `frame a.png 3.2 crop=600,300,400,225 zoom=3` draws only that part: `x,y,w,h` in project pixels from the top left.
  The frame is drawn at `zoom` times its size and then cut, so type and shapes are sharp, not enlarged pixels.
  Footage and images have no more detail than their files. Without `zoom` the longer side comes out at about 1200 px.
  Zoom goes to 5.55 at 1920x1080 and to 8 for small projects.
- `frame a.png 3.2 clip=title` crops around a clip or group, with some room. `crop` in the reply says where.
- `frame a.png 3.2 ids=true` puts a thin box and a label on each element: its number, its name or kind, its text, and
  the script line after a colon. `elements` in the reply lists the same with `id`, `scene`, and `box`, so it helps
  without the image too. The lowest comes first. Text in `s:draw` is listed as `drawn text`. What covers the whole
  frame is listed with `wholeFrame` and gets no box. At most 40 boxes are drawn, the largest, and 150 elements listed;
  `more` counts the rest. `crop` and `ids` go together.

## Model

`meshframe-cli schema` lists every clip kind with its properties (type,
default, range, unit, choices), every video and audio effect with its
parameters, transition types, eases, blend modes, and the Lua API. It comes
from the same specs the commands use, so read it instead of guessing names.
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
    a pair until `clip.unlink`. Use `clip.speed` to change playback speed, also
    over time, to freeze, and to play backwards.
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
    the block. `wrap` breaks lines to fit a width in pixels (0 for none), at
    spaces, and where Chinese, Japanese and Thai may break without them. `lineHeight` multiplies the line spacing. `outline` (pixels)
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
  The effects between a `branch` and its `merge` change a copy, which `merge`
  puts back by its `blend` (`behind`, `mask`, `multiply`, ...) and `mix`.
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
  `title` starts a chapter: exports as `.mp4`, `.mov` and `.webm` carry the chapters, and `chapters`
  lists them as YouTube description lines.
- **Eases** shape keyframe segments and transition curves. A key's ease
  shapes the segment that starts at that key.
- Colors are `#rrggbb` or `#rrggbbaa`. In Lua, use `rgb()`, `gray()`, or `hsv()`.

## Commands

Run `meshframe-cli help NAME` for exact arguments.

| Area | Commands |
| --- | --- |
| Files | `new`, `open PATH`, `save [PATH]`, `status`, `show [WHAT]`, `schema [SECTION] [search]`, `quit` |
| Project | `settings [width] [height] [fps] [sampleRate] [background]` |
| Tracks | `track.add KIND [NAME]`, `track.ensure TRACKS [order]`, `track.set TRACK [name] [muted] [hidden] [locked] [gain] [limit]`, `track.loudness TRACK LUFS [peak] [start] [end]`, `track.move TRACK INDEX`, `track.remove TRACK` |
| Media | `media.import PATH`, `media.list`, `media.refresh [force]`, `media.inspect MEDIA [sheet] [count] [threshold]`, `media.speech MEDIA [start] [end] [pad] [min] [threshold] [place] [track] [audioTrack]`, `media.transcribe MEDIA [model] [language] [force] [start] [end] [prompt]`, `media.track MEDIA POINTS [at] [surface] [size] [start] [end] [picture] [count]`, `transcript.get MEDIA [start] [end] [words]`, `transcript.find TEXT [media]`, `timeline.transcribe [tracks] [start] [end] [prompt] [model] [language]`, `timeline.transcript [start] [end] [words]`, `captions PATH [replace] [lineLength]`, `media.remove MEDIA` |
| Clips | `clip.bounds CLIP [TIME]`, `clip.motion CLIP [start] [end] [camera]`, `text.measure TEXT [size] [font]`, `clip.add KIND TRACK START DURATION [NAME] [PROPS] [insert]`, `clip.media MEDIA [START] [TRACK] [AUDIOTRACK] [insert]`, `clip.get CLIP [TIME]`, `clip.move CLIP START [TRACK]`, `clip.trim CLIP START DURATION [ripple]`, `clip.split CLIP TIME`, `clip.speed CLIP [SPEED] [keys] [reverse]`, `clip.rename`, `clip.unlink`, `clip.remove CLIP [ripple]`, `close-gaps [start] [end]` |
| Paths | `path.import PATH TRACK START DURATION [NAME]` |
| Properties | `prop.set TARGET NAME VALUE`, `prop.key TARGET NAME TIME VALUE [EASE]`, `prop.unkey TARGET NAME TIME`, `prop.expr TARGET NAME EXPR`, `prop.get TARGET NAME [TIME]` |
| Effects | `effect.add TARGET TYPE [INDEX]`, `effect.enable EFFECT [ENABLED]`, `effect.move EFFECT DELTA`, `effect.remove EFFECT` |
| Transitions | `transition.add A B [TYPE] [DURATION]`, `transition.set TR [TYPE] [DURATION]`, `transition.curve TR CURVE`, `transition.remove TR` |
| Markers | `marker.add [NAME] [TIME] [title]`, `marker.move MARKER TIME`, `marker.rename MARKER NAME`, `marker.title MARKER TITLE`, `marker.remove MARKER`, `show markers`, `chapters [PATH]` |
| Reactive | `signal.set NAME value=V` or `expr=E`, `signal.remove NAME`, `script.get`, `script.set [SOURCE] [file=PATH] [files=LIST]`, `eval CODE [TIME]`, `graph [TIME]`, `errors`, `params [FILE]` |
| Transport | `play`, `pause`, `toggle`, `seek TIME`, `time` |
| History | `undo`, `redo`, `history`, `batch COMMANDS [LABEL]`, `diff SINCE`, `wait [since] [timeout]` |
| Output | `check [step] [lufs] [truePeak] [ignore] [audioQuality] [flashes] [pops] [loop] [params] [rows]`, `audio.analyze [start] [end] [clip] [media] [step] [silence] [audioQuality] [waveform] [loop] [seam] [seamMs] [bands] [spectrogram] [width] [height] [minHz] [maxHz] [floorDb]`, `frame PATH [TIME] [WIDTH] [HEIGHT] [crop] [clip] [zoom] [ids] [params]`, `sheet PATH [start] [end] [count] [every] [clip] [width] [columns] [mode] [scene] [camera] [page] [params] [rows] [time]`, `scopes SOURCE [PATH] [crop] [probe] [radius] [histogram] [width] [params]`, `compare A B [PATH] [crop] [details] [align] [scale] [width] [params]`, `frames FILE [PATH] [time] [count] [every] [width] [columns]`, `glb PATH [TIME] [space] [params]`, `export PATH [width] [height] [start] [end] [fps] [alpha] [codec] [encoder] [crf] [overwrite] [wait] [lufs] [peak] [motionBlur] [shutter] [flashes] [pops] [params] [rows] [only] [ignoreColumns] [skipExisting] [manifest]`, `export.status`, `export.cancel`, `levels`, `log [SINCE]` |
| Selection | `select [clips] [track] [media] [effect] [transition] [prop]` |

Notes:

- `prop.*` targets are clips, effects (by id), or transitions (by id).
  `prop.set` replaces keys or an expression with a constant.
- Linked media clips move, trim, split, change speed, and delete together.
  Pass `linked=false` to edit one side only. Speed changes keep the clips'
  timeline bounds and source offsets.
- `clip.speed CLIP 2` sets one speed: 0 is a freeze, and -1 runs backwards from
  the clip's first moment. `clip.speed CLIP keys='[[0,1],[1,0,"hold"],[2,1,"ease-out"],[3,4]]'`
  sets one that changes: `[time, speed, ease]`, with times in seconds from the
  clip's start. An ease shapes the way to the next key, and `hold` keeps the speed
  until then. `clip.speed CLIP reverse=true` plays the same part of the file
  backwards, and forwards when repeated. Linked sound that was in sync stays so.
  Splitting and trimming keep every other moment as it was: both halves have
  the same keys, and `from` in `clip.get` says how far into them the clip starts.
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
- `export` writes the kind of file that the path ends in; see
  [What export writes](#what-export-writes). It runs in the background. Use `wait=true` to reply when it finishes, or poll
  `export.status`. `problems` in the reply lists what went wrong on the way,
  each once with the `time` it was first met: a file that cannot be drawn or
  played, a drawing function that failed, a denoise model that is missing.
  The file is written all the same, without those parts. `crf` is 0 to 51 (0 to 63 for `.webm`), and lower means higher quality; the default is 18. For H.264,
  each step up makes the file about an eighth smaller. Titled markers
  in the exported range become chapters of `.mp4`, `.mov` and `.webm`. `width=1280` alone keeps
  the video's shape and makes a quick preview. `motionBlur=16` averages 16
  moments within half of each frame, as a camera would, and takes a few times
  as long. `shutter=0.25` halves the smear and `shutter=1` doubles it. Fewer than 16 can show as separate copies of fast shapes,
  but 8 is enough for a draft and takes about 40% less time. The GPU adds these moments in small groups to
  limit memory use. Each moment still counts equally, even if the last group has fewer of them.
- `params` sets values that the script asks for with `mf.param`, and
  `rows=FILE` goes through a table of them: a video, a line of a sheet, or a check
  for each row. See [batch.md](batch.md).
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
- `media.import` fails when no picture of a file can be decoded. When a video
  breaks off later, `check` and an export's `problems` tell from when.
- `check ignore=unused-media:whoosh*.wav,gap` leaves out issues by kind, or
  by kind and a glob on the clip name, media name, or media path
  (`unused-media:*/assets/sfx/*`). The reply counts them in `ignored`. A script
  says it for one element or scene with [`check`](#what-check-finds).
- Each change raises the `revision` in `status`. `diff SINCE` lists the
  objects added, removed, and changed since that revision, with the old and
  new value of each changed field, and the label and source of each revision
  in between. The session keeps the last 200 revisions.
- `wait [since] [timeout]` replies when the revision passes `since` (default:
  the current one), with the same diff. After `timeout` seconds (default 30)
  it replies with `timedOut: true`. Use it to see what another
  client changes: read `revision` from `status`, then call `wait` in a loop with the
  last reply's `revision`.

## What check finds

`check`, and `build` under `to look at`, report these. Text means text clips and also what `g:text` draws in
`s:draw` and generators, with its transforms, clips and opacity.

| Kind | What is wrong | `check =` on |
| --- | --- | --- |
| `script`, `expression` | An error in the script, or in a property at a sampled time | |
| `missing-media`, `past-media`, `unused-media` | A file that is gone or cannot be read, that ends before its clip, or that nothing shows | |
| `lottie` | Something in a Lottie file that is not drawn, with its layer | |
| `gap` | No video for a while | |
| `silent`, `sound`, `clipping`, `loudness`, `true-peak` | No sound, errors in it, or a mix that is off target | |
| `black`, `empty`, `still` | A black frame, or nothing at all in a project without a background; nothing moves for 2.5 s | scene |
| `empty-start` | The first frame is a plain color. Many sites show that frame for the video | scene |
| `contrast` | Text at rest stands out too little from the pixels around its letters: less than 4.5:1, 3:1 for letters of 4.5% of the frame's shorter side (3.5% in bold), 2:1 for those of 20%. It names the nearest color that would do. An error below 1.5:1 | element, scene |
| `covered-text` | Something drawn later covers a text for most of its time. An error when it is for all of it | element, scene |
| `text-overflow` | A text is wider or taller than the box it sits on | element, scene |
| `text-overlap` | Two texts lie over each other | element, scene |
| `off-frame`, `title-safe` | A text is partly outside the frame, or less than 2.5% from its edge. Drawn letters 30% of the frame high or more may be cropped | element, scene |
| `small-text` | Letters below 1.8% of the frame's shorter side | element, scene |
| `brief-text` | Three words or more that are gone before they can be read | element, scene |
| `missing-glyph` | No installed font has a character, or the font that a text names lacks it. It says which font has it | element, scene |
| `pop` | An element appears or vanishes at once in the middle of a scene. Cuts from one thing to another, elements in an even rhythm or three at once, and those on the beat of `mf.music` are fine | element, scene |
| `hidden` | An opaque full-frame clip covers another for its whole length | element, scene |
| `dc-offset`, `phase-cancellation`, `audio-edge`, `audio-click`, `noise-step` | With `audioQuality=true`, suspect levels or edits in the mix. See [Audio quality](#audio-quality) |
| `frame-pop` | With `pops=true`, a patch of the rendered image changes for just one frame. See [One-frame glitches](#one-frame-glitches) |
| `flash`, `red-flash` | With `flashes=true`: flashes that can set off seizures. See [Flashes and loops](#flashes-and-loops) | |
| `loop-jump`, `loop-rest`, `loop-click`, `loop-level` | With `loop=true`: the end does not lead back to the start | |

When something is meant, say so in the script: `check = {'contrast', 'pop'}` on an element, a group or a scene
leaves out those kinds, there and in all that is inside, and `check = false` leaves out all of them. It works
on `mf.clip` too. The reply counts them in `ignored`.

```lua
s:text('barely there', {color = '#eee', check = {'contrast'}})
mf.scene({name = 'hold', duration = 5, check = {'still'}}, function(s) ... end)
```

## Audio quality

```sh
meshframe-cli check audioQuality=true
meshframe-cli audio.analyze media=interview audioQuality=true spectrogram=room.png
```

Both commands return an `audioQuality` object when there is audio. Use `audio.analyze` to measure
a source or range. Times are relative to the source or project, including the range's start time.
Use `check` for warnings about the whole mix. These are places to listen, since a deliberate edit
or a synthetic sound can also trigger them.

| Measurement | How to read it |
| --- | --- |
| `dcLeft`, `dcRight` | Signed channel means. `dc-offset` when either exceeds 0.005 in absolute value. |
| `correlation` | Pearson correlation from −1 to 1. Null for a constant or silent channel. `phase-cancellation` below −0.15 with audible side energy. Check the mono mix. |
| `midDbfs`, `sideDbfs`, `bassSideDbfs` | RMS of half the sum, half the difference and the difference signal after a 120 Hz low-pass. |
| `crestDb` | Sample peak above stereo RMS in dB. Null for silence. |
| `firstPeak`, `lastPeak` | Maximum absolute sample across channels at the two endpoints. `audio-edge` above 0.05. With `loop=true` the separate loop checks take over. |
| `clickCount`, `clicks` | Abrupt sample steps of at least 0.25 and over eight times the differences on either side. `audio-click` reports their times. |
| `noiseStepCount`, `noiseSteps` | Changes over 6 dB in high-frequency background level between two steady, quiet 300 ms stretches. `noise-step` reports the edit with before and after levels. |

The report keeps the first 64 click times and 64 noise changes. Noise analysis uses a 4 kHz high-pass,
a −60 dBFS floor, and 100 ms windows below −38 dBFS. Each side must be steady within 4 dB.

To investigate a click in a loop, run all four analyses over the same range.

```sh
meshframe-cli audio.analyze start=0 end=2 audioQuality=true bands=true step=0.25 spectrogram=mix.png seam=join.png seamMs=8 width=960
```

Look at `audioQuality.clicks` for the time of an abrupt change inside the clip. Check the
[spectrogram](#spectrogram) and [octave bands](#octave-bands) at that time. If you hear a click
only on repeat, check `loop.click` and the two traces in [the join chart](#audio-loop-joins).
The two measurements can disagree because the transition from end to start only happens on repeat.

## Audio loop joins

Check how a selection would sound on repeat without exporting or moving the clips.
Use `loop=true` to measure the join. Add `seam=PATH` for a PNG, which also turns on the measurement.

```sh
meshframe-cli audio.analyze start=1.2 end=4.7 seam=join.png seamMs=8 width=960
meshframe-cli audio.analyze media=ambience loop=true
```

- The chart shows the end in blue on the left and the start in green on the right. The
  orange line is where they meet. The two rows show left and right at the same full scale.
- `seamMs` shows 1–1000 milliseconds on **each** side, default 20. Shorter selections show
  at most one full play on each side. The image is 320–8192 pixels wide and 336 high.
- `loop.click` estimates a discontinuity as a fraction of full scale, with 0 for no detected
  click. Compare `beforeDbfs` and `afterDbfs` for a level change. `levelJump` flags changes
  larger than those nearby. Use [`check loop=true`](#flashes-and-loops) to test the final
  project with its picture.

## Octave bands

Use `bands=true` to see which frequencies change as a mix gets louder or quieter.

```sh
meshframe-cli audio.analyze start=2 end=8 bands=true step=0.25
```

- `bandCentersHz` lists the ten nominal centers from 31.5 Hz through 16 kHz. Each entry in
  `steps` has a matching `bandsDbfs` array. Index 0 measures the deepest bass, index 5 the octave
  around 1 kHz. Silence and bands entirely above half the sample rate read as null.
- Values measure stereo RMS power in dBFS, without loudness weighting. The channels contribute
  equally even if their waveforms cancel when mixed to mono. A full-scale sine on both channels
  near a band center reads about −3 dBFS.
- The 4096-sample transforms overlap within each step. Use `step=0.5` (the default) or longer
  for bass. Shorter steps down to 0.05 seconds help locate quick changes. The last step may
  be shorter. Use the [spectrogram](#spectrogram) for individual tones.

## Spectrogram

```sh
meshframe-cli audio.analyze start=2 end=5 waveform=wave.png spectrogram=detail.png width=1200 height=480
meshframe-cli audio.analyze media=interview spectrogram=bass.png minHz=30 maxHz=500 floorDb=-75
```

Time runs to the right. Frequency increases upward on a logarithmic scale. Bright parts are loud.
A steady hum makes a horizontal line. A click makes a short vertical stripe across many frequencies.
The analysis uses overlapping 4096-sample Hann windows. Stereo power includes both channels even
if they have opposite polarity. Each pixel keeps the strongest level that falls in its time and frequency range.

- Defaults are 1200 × 480 pixels, 30 Hz to the lower of 20 kHz and half the sample rate, and −90 to 0 dBFS.
- `width` (240–8192) also sets the waveform width. `height` (128–2048) applies only to the spectrogram.
- Set `minHz` and `maxHz` to zoom in, and `floorDb` (−160 to −1) to set the darkest level.
- Use two different paths when requesting both PNGs. `clip` chooses that clip's range of the mix.
  For just the source, use `media` with optional source times.

## One-frame glitches

```sh
meshframe-cli --project video.mfproj check pops=true
meshframe-cli --project loop.mfproj check pops=true loop=true
meshframe-cli --project video.mfproj export video.mp4 wait=true motionBlur=8 pops=true
```

Use `pops=true` when a texture, subtitle or part of a simulation appears to flicker. This looks at
the **rendered picture**, including imported footage. The ordinary `pop` check looks at how clips enter or leave.

- `check` renders every frame at up to 512 pixels on the longer side. It adds a `frame-pop` warning.
  With `loop=true` it checks across the join too. Use `ignore=frame-pop` to omit these warnings.
- `export` checks frames after motion blur and before encoding. GIFs include the loop join. Both commands
  can also run `flashes=true` in the same pass.
- Read `pops.count` for how many frames changed sharply. `pops.found` lists up to 64 of the strongest,
  in time order. Each gives a zero-based `frame` within the scan, project times `start` and `end`, the number
  of affected `patches` and the strongest patch's `box` as `[x, y, width, height]` in project pixels.
- The detector divides the long side into up to 32 cells. It compares each cell's average color with
  the midpoint of its neighbors in time. `delta` is the larger of the brightness change and mean absolute
  RGB change on a 0–1 scale. `ratio` is that change divided by half the difference between the neighbors
  plus 0.01. It flags a cell when `delta` reaches 0.04 and `ratio` reaches 3.
- Review the three frames together. A fast object crossing a small patch or an intentional flash can
  trigger a warning. A tiny change may average away. This check looks for isolated changes, so use
  `flashes=true` separately for repeated flashes.

## Flashes and loops

Neither is part of a plain `check`, since most videos need neither, and flashes take a look at every frame.

```sh
meshframe-cli --project video.mfproj export video.mp4 wait=true motionBlur=16 flashes=true
meshframe-cli --project video.mfproj check flashes=true
meshframe-cli --project loop.mfproj check loop=true
```

**`flashes=true`** looks for what WCAG 2.3.1 calls unsafe: more than three flashes in any second, over a quarter of any 10 degrees
of the view, which is 341x256 pixels of a video that fills a screen of 1024x768. A flash is a change of a tenth of full light or more and one
back, where the darker side is below 0.8, or two such changes to and from a saturated red.

- With `export` it looks at the frames of the file, so its `fps`, `motionBlur`, size and range count. For a `.gif` it also counts
  flashes across the point where the GIF starts again. With `rows`, the manifest has the result of each video.
- With `check` it draws every frame small, at the project's rate and without motion blur. With `loop=true` too, it counts across the join.
- `flashes` in the reply has `found`: for each, `kind` (`flash` or `red-flash`), `start`, `end`, `rate` (the most in one second), `area` (the
  part of 10 degrees, 1 is all of it) and `box` (`x, y, w, h` in pixels of the project). `most` is the highest rate of each kind, also when it is fine.
- Fix them with fewer flashes a second, less contrast, or a smaller area. Fast flights over patterns with high contrast can count as well.
- **Finding none does not certify that a video is safe.** It does not look for stripes and other still patterns. For
  broadcast, or when it matters, have the video tested.

**`check loop=true`** judges the step from the last frame to the first by the steps next to it, so steady movement is fine:

- `loop-jump`: the picture changes by more than in both steps next to it. A cut that is meant to be there is found too.
- `loop-rest`: the last frame is the first one again, so what moves rests for a frame. For a loop of `d` seconds let `t / d`
  go from 0 to 1, and do not draw 1.
- `loop-click`: the wave jumps, as when a tone does not end after whole waves. A tone that goes on in phase and a hit on the first beat are fine.
- `loop-level`: the level changes by more than 6 dB beyond what it does right before and after.
- `loop` in the reply has the numbers. It judges the mix: AAC adds a few milliseconds of silence, and some players leave a gap.

## What export writes

| Path | Pictures | Sound | `codec=` | `alpha=true` |
| --- | --- | --- | --- | --- |
| `out.mp4` | H.264 | AAC | `h264`, `hevc` | no |
| `out.mov` | ProRes 422 HQ | PCM, 24 bits | `prores`, `prores4444`, `hevc`, `h264` | ProRes 4444, or `codec=hevc` |
| `out.webm` | VP9 | Opus | | yes |
| `'frames/%04d.png'` | One PNG per frame, from 1 | none | | yes |
| `out.gif` | GIF that loops | none | | yes, but each pixel is there or not |
| `out.wav` | none | PCM, 16 bits | | |

```sh
meshframe-cli --project lower.mfproj export lower.mov alpha=true wait=true          # for editors
meshframe-cli --project lower.mfproj export lower.webm alpha=true wait=true         # for browsers
meshframe-cli --project lower.mfproj export 'frames/%04d.png' alpha=true wait=true
meshframe-cli --project lower.mfproj export lower.gif width=480 fps=12 wait=true
```

- `alpha=true` needs a project without a background: `mf.project{background = 'none'}`, or
  `settings background=none`. Without `alpha=true` such a project exports over black.
- ProRes 4444, VP9 and PNG hold straight alpha, which is what editors, browsers and FFmpeg
  expect. HEVC holds premultiplied alpha and says so: Apple's programs read it right. In
  FFmpeg put `format=rgba,unpremultiply=inplace=1` before `overlay`.
- FFmpeg shows the alpha of a `.webm` only with `-c:v libvpx-vp9` before `-i`.
- H.264 comes from the computer's media engine or from meshframe's own encoder, whichever is done first:
  `encoder=fastest`, the default. It looks at the size and at how many cores other programs leave free. With idle cores a large
  Mac is quicker with its own encoder; a busy or a small one with the media engine, which takes hardly any CPU time. `encoder=hardware` and `encoder=software` choose one. The same `crf` gives about the same quality and size with both.
  `encoder` in the reply says which it was. Hardware may write slightly different files on another computer; software always writes the same, so choose it when files must not change from run to run.
- ProRes has one quality, so it takes no `crf`, and its files are large: about 10 MB a second at 720p.
  For HEVC with `codec=hevc`, players from Apple and most new ones work.
- A GIF is at most 640 pixels on its longer side and 15 frames a second unless `width=`, `height=` or `fps=`
  say otherwise. Flat colors and few seconds keep it small. Frames that show the same picture
  become one longer frame.
- Numbered images are not written over: give another name, or `overwrite=true`. The folder is made.
- `fps=` sets the rate of any video or GIF, by default the project's.
- An option that does not go with the kind of file is an error, such as `lufs` for a GIF. `notes` in the
  reply says what the file does not have, such as sound in a GIF.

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
