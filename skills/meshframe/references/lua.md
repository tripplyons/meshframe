# Expressions and low-level scripting

Scenes and elements ([scenes.md](scenes.md)) are built from the calls below. Use these directly for
expressions on single properties, footage timelines, and anything scenes do not cover.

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
-- matte = handle cuts a clip by another one, which is then not drawn itself.
-- matteBlend is "mask", "cut", "mask_light" or "cut_light". On a clip of kind
-- "adjustment", it says where that changes what is below.

-- media(name) reads an imported file: width, height, duration, fps, kind,
-- hasVideo, hasAudio (w, h, dur for short), or nil. The script reruns when media
-- changes. measure(text, size, font) or measure(text, {size=, font=, wrap=,
-- lineHeight=, outline=, tracking=, weight=}) returns the block a text clip
-- draws: width, height, lines, lineHeight, ascent, capHeight, baseline, in
-- pixels before scale. Use both to size layouts.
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
-- can be functions too; unset ones use their defaults. Branches, blends, and
-- named chains work here as well: see "Effect chains" in scenes.md.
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
