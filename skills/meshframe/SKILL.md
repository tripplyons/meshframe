---
name: meshframe
description: Make and edit videos with meshframe, a command-line video and motion-graphics tool. Use for launch, hype, intro, explainer, and social videos with generated music, for kinetic type, charts, code and UI animations, for shapes, SVG paths, and effects, and for cutting footage, captions, rendering, and export.
---

# meshframe

`meshframe-cli` turns one Lua file into a video with sound. The file describes scenes; meshframe
lays them end to end, writes the music, checks the result, and exports an MP4.

## Setup

If `meshframe-cli` is not on `PATH`, build it from the repository root with
[Blood](https://github.com/anomalyco/blood) 0.0.22:

```sh
brew install luajit ffmpeg freetype
mkdir -p bin && blood build --release -o bin/meshframe-cli && export PATH="$PWD/bin:$PATH"
```

## Make a video

1. **Decide what it looks like before you write code.** Read
   [references/art-direction.md](references/art-direction.md). It takes a minute and matters more
   than anything else here.
2. **Write `video.lua`**, as below. [references/scenes.md](references/scenes.md) lists every element
   and option.
3. **`meshframe-cli build video.lua`** runs it, lists the scenes with their times, reports errors by
   line, looks for problems, and draws `video-sheet.png` with three frames of every scene. The
   project goes to `video.mfproj` beside the script. It takes about a second.
4. **Look at the sheet.** Then look closer: `build video.lua scene=NAME frames=8 width=640` for one
   scene, and `meshframe-cli --project video.mfproj frame out.png 3.2` for one full-size frame. Stills can also show
   motion, cuts, and details: see [Look closer](#look-closer).
5. **Change the script and go back to 3.** Expect several rounds. In each, name the weakest scene and
   fix that one.
6. **Enrich it.** When every scene reads well, go through them once more and add what makes them worth
   a second look; see [Make it impressive](#make-it-impressive). A first draft is always too plain.
7. **Judge motion on short drafts.** `export draft.mp4 wait=true start=12 end=15 motionBlur=8` exports three
   seconds in a second or two. A whole video at `motionBlur=16` can take a minute of all the GPU, so do that once, at the end.
8. **`meshframe-cli --project video.mfproj export video.mp4 wait=true lufs=-14`** Add
   `motionBlur=16` when shapes move fast. Its reply lists `problems` met while rendering; fix them and export again.
   The name chooses the format: `.mov`, `.webm`, `.gif`, `frames/%04d.png`. Overlays: `mf.project{background = 'none'}` and `alpha=true`.

```lua
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('studio', {bg = '#ffffff', accent = '#ff4b1f', accent2 = '#0b4f3c', accent3 = '#a8d2ff'})
mf.music{style = 'minimal', bpm = 126, sections = {{'intro', 2}, {'drop', 4}, {'outro', 1}}}

mf.scene({name = 'question', bars = 2}, function(s)
  s:hero('What if the tide\nkept time?', {align = 'left', x = -860})
end)

mf.scene({name = 'orbit', bars = 2, color = 'accent2'}, function(s)
  -- A moon that circles once a bar, and a sea that swells with the bass drum.
  s:draw(function(g, u)
    local a = 2 * pi * u / mf.bar(1)
    g:circle(g.cx + 330 * cos(a), g.cy - 80 + 120 * sin(a), 70, mf.color('accent3'))
    g:rect(0, g.h * 0.72 - 60 * mf.hit('kick', g.t), g.w, g.h, mf.color('accent'))
  end)
  s:heading('Twice a day, every day', {align = 'left', x = -860, y = -430, at = s:beat(2)})
end)

mf.scene({name = 'name', bars = 3, transition = 'push'}, function(s)
  s:hero('Tidepool', {enter = {'mask', by = 'letter', time = 0.7}})
end)
```

Times inside a scene start from the scene, and `x`, `y` from the middle of the frame, in pixels, with
`y` down. `s:beat(n)` and `s:bar(n)` give times on the music.

## Look closer

Each of these draws one picture. All but the first need `--project video.mfproj` or `MESHFRAME_PROJECT`.

| To judge | Run |
| --- | --- |
| Motion: easing, path, overshoot | `build video.lua scene=NAME mode=onion` lays eight moments over each other. Even gaps are linear, shrinking gaps ease out |
| One element's motion | `sheet a.png mode=onion clip=NAME start=3 end=3.8` (give it a `name`), with its path, and its places in the reply |
| Cuts and transitions | `sheet a.png mode=cuts`, five frames for each. Look for flashes, empty frames, and jumps |
| If text can be read on a phone | `sheet a.png mode=phone` |
| Fine detail | `frame a.png 3.2 crop=600,300,400,225 zoom=3`, or `clip=NAME` for the part around an element |
| What is what, and which line drew it | `frame a.png 3.2 ids=true` |

## What makes the difference

- **Show the thing.** Draw what the video is about, with `s:draw`, `s:clip`, paths, or images. A
  scene that is only words and a background is a slide.
- **Give the shapes the music.** `mf.hit('kick', g.t)` is 1 when the kick plays and falls to 0.
  `mf.last` and `mf.notes` give the notes themselves; `mf.level(song, g.t)` follows a song of your own, and
  `mf.music{file = 'song.mp3'}` plays it and takes its tempo.
  Cut on bars and beats.
- **Change something every bar or two**: a cut, a new color, a new scale. Hold only what must be
  read, and the last card, for 2 to 4 seconds.
- **Vary scale.** Follow a letter that fills the frame with a small line in a corner.
- **Give flat shapes a print texture** with `g:shade`: grain, dots, or lines. `mf.texture` sets
  strength, size, and shadow for the whole video, and a scene or a shape can override them.
- **A few ways to move, used well.** Each effect and transition needs a cause. The rest are plain cuts.
- **Set your own colors and typeface.** `meshframe-cli fonts` lists what is installed.
- **Any language and emoji work**, with other fonts for what yours lacks; see [Languages and emoji](references/scenes.md#languages-and-emoji).
- **Use only facts the user gave you.** No made-up numbers, customers, or quotes.

## Make it impressive

A video of flat shapes, fades, and plain cuts works, and nobody remembers it. What people remember is
detail that has a cause. For each scene, ask these in order and write the answers into the script:

1. **What is it made of?** Give shapes a texture, a solid side, a second ink, or an echo, and not only a color.
2. **What sets off each change?** A note, a landing, a cut, a number. Tie an effect's strength to it and let it
   settle: `amount = 60 * exp(-4 * ago)`. An effect that just stays on is a filter.
3. **What happens to everything else?** When a ball lands, the ground ripples. When the kick plays, the lines
   behind it bend. A second thing that reacts is what looks intricate.
4. **How does it leave?** With the shape, direction, or color that starts the next scene.

```lua
-- Two inks that land out of register, on a beat, over a title with a solid side.
mf.effect('plates', {at = 0, off = 70}, function(o)
  local d = o.off * (1 - mf.ease('ease-out-expo', (t - o.at) / 0.45))
  return {{'misprint', x = d, y = d * 0.4, color = 'accent3', color2 = 'accent'}}
end)

mf.scene({name = 'title', bars = 2, transition = {'ripple', x = 320, duration = 0.6}}, function(s)
  s:draw(function(g, u)                       -- lines that the kick shakes
    local ago = mf.last('kick', g.t)
    g:effects({{type = 'ripple', amount = 50 * exp(-4 * ago), length = 210, phase = 3 * ago}}, function()
      for i = 0, 41 do g:rect(0, i * 26, g.w, 7, 'panel') end
    end)
  end)
  s:hero('Tidepool', {enter = 'none', effects = {{type = 'plates', at = s.start}, {type = 'extrude', length = 60, angle = 40, color = 'accent2'}}})
end)
```

What there is to combine, all in [Effect chains](references/scenes.md#effect-chains):

- **Chains.** Effects run in order, so `lens`, then `ripple`, then `mirror` is a picture that none of them makes alone.
- **Branches** work on a copy and put it behind, inside, or over the original: echoes, second inks, masks, cut-outs.
- **Mattes**: `matte = function(m) ... end` shows any element or group only inside type or a moving shape.
- **Adjustments**: `s:adjust` runs a chain over everything below it, or over a part that moves, such as a lens or a grade.
- **Opening a scene through a shape**: `transition = {'through', matte = function(m, u) ... end}`, with type, ink, or any drawing that grows.
- **Maps and trails**: `displace` and `relief` take a `map` drawn with elements, for water, thick glass, or pressed type; `trail` shows where a thing was.
- **Your own**: `mf.effect` names a chain with options, and `mf.transition` a transition. Make two or three for the
  video and bring them back with other settings. That is what makes it one piece and not a sampler.
- **Your own pixels**: `mf.shader` writes an effect, a transition or a background as a few lines of shader code, for a material that no chain makes.
- **Any level**: a shape in a drawing (`g:effects`, `g:blend`), an element, a group, a scene, the whole video.
- **Transitions** beyond a cut: `ripple`, `glass`, `liquid`, `twist`, `torn`, `dots`, `blinds`, `clock`, and others.

**How much.** In a video of 30 seconds, aim for one strong effect in most scenes, a different one in each, three to
five kinds of transition with plain cuts between, and two or three moments where the whole frame changes
at once. Put the largest on the drop. Then keep text readable: effects on type go from strong to nearly none within
half a second, and small text gets none.

## When something is wrong

- `build` names the line. Unknown options and names are errors that list the valid ones.
- `to look at` lists possible problems: text that is faint, covered, off the frame or too brief to read,
  overlaps, elements that pop up, still stretches, loudness. `meshframe-cli --project video.mfproj check` lists all of them.
  Judge each, and say what is meant: `check = {'off-frame'}` on the element or scene.
- You cannot hear the mix, so measure it: `audio.analyze` gives loudness, peaks, and silent ranges.
- Noise behind recorded speech (fans, hiss, a room) goes with one word: `s:video('talk.mp4', {denoise = true})`,
  or `denoise = true` on `mf.clip`. It needs no setup.
- Music under speech goes down by itself with `duck = true` on the voice, in the same two places.
- Things draw in the order you add them, later ones on top, whatever their start.

## Other work

| For | Read |
| --- | --- |
| Every scene element, option, effect chain, transition, sound, and drawing call | [references/scenes.md](references/scenes.md) |
| Color, type, layout, and motion that do not look generic | [references/art-direction.md](references/art-direction.md) |
| Cutting recordings, transcripts, captions, cleaning up speech | [references/footage.md](references/footage.md) |
| Editing clip by clip, sessions, undo, all commands | [references/commands.md](references/commands.md) |
| 3D: models (glTF), devices, solid letters and logos, materials, light, shadows | [references/space.md](references/space.md) |
| One script, many videos: `mf.param`, a table of names or formats, batch export | [references/batch.md](references/batch.md) |
| Playing Lottie files (`.json`, `.lottie`) with `s:lottie`, recoloring and looping them | [references/scenes.md](references/scenes.md#lottie-animations) |
| SVG import, stroke reveals, morphs, motion paths | [references/paths.md](references/paths.md) |
| Expressions, signals, generators, synths, `mf.clip` | [references/lua.md](references/lua.md) |

`examples/opus-intro.lua` in the repository is a complete 45-second video in one script. It makes four effects of its
own and uses them in most scenes. It also fills words with a moving picture, presses rings into paper with a map, holds
a lens with a `.cube` table over a mistake, leans a wall of 81 pictures back in 3D, animates the parts of an SVG file, and opens a scene through a full stop. Read it before a video that has to impress.
`meshframe-cli help`, `help COMMAND`, and `schema` answer the rest without a project.
