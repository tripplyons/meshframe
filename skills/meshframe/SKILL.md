---
name: meshframe
description: Make and edit videos with meshframe, a command-line video and motion-graphics tool. Use for launch, hype, intro, explainer, and social videos with generated music, for kinetic type, charts, code and UI animations, for shapes, SVG paths, and effects, and for cutting footage, captions, rendering, and export.
---

# meshframe

`meshframe-cli` turns one Lua file into a video with sound. The file describes scenes; meshframe
lays them end to end, writes the music, checks the result, and exports an MP4.

## Setup

If `meshframe-cli` is not on `PATH`, build it from the repository root with
[Blood](https://github.com/anomalyco/blood) 0.0.20:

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
   scene, and `meshframe-cli --project video.mfproj frame out.png 3.2` for one full-size frame.
5. **Change the script and go back to 3.** Expect several rounds. In each, name the weakest scene and
   fix that one.
6. **`meshframe-cli --project video.mfproj export video.mp4 wait=true lufs=-14`** Add
   `motionBlur=16` when shapes move fast.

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

## What makes the difference

- **Show the thing.** Draw what the video is about, with `s:draw`, `s:clip`, paths, or images. A
  scene that is only words and a background is a slide.
- **Give the shapes the music.** `mf.hit('kick', g.t)` is 1 when the kick plays and falls to 0.
  `mf.last` and `mf.notes` give the notes themselves. Cut on bars and beats.
- **Change something every bar or two**: a cut, a new color, a new scale. Hold only what must be
  read, and the last card, for 2 to 4 seconds.
- **Vary scale.** Follow a letter that fills the frame with a small line in a corner.
- **Give flat shapes a print texture** with `g:shade`: grain, dots, or lines. `mf.texture` sets
  strength, size, and shadow for the whole video, and a scene or a shape can override them.
- **One or two ways to move, used well.** Plain cuts are the default for a reason.
- **Set your own colors and typeface.** `meshframe-cli fonts` lists what is installed.
- **Use only facts the user gave you.** No made-up numbers, customers, or quotes.

## When something is wrong

- `build` names the line. Unknown options and names are errors that list the valid ones.
- `to look at` lists possible problems: text off the frame or too brief to read, overlaps, still
  stretches, silence, loudness. `meshframe-cli --project video.mfproj check` lists all of them.
  Judge each; a letter cropped on purpose is fine.
- You cannot hear the mix, so measure it: `audio.analyze` gives loudness, peaks, and silent ranges.
- Things draw in the order you add them, later ones on top, whatever their start.

## Other work

| For | Read |
| --- | --- |
| Every scene element, option, transition, sound, and drawing call | [references/scenes.md](references/scenes.md) |
| Color, type, layout, and motion that do not look generic | [references/art-direction.md](references/art-direction.md) |
| Cutting recordings, transcripts, captions, cleaning up speech | [references/footage.md](references/footage.md) |
| Editing clip by clip, sessions, undo, all commands | [references/commands.md](references/commands.md) |
| SVG import, stroke reveals, morphs, motion paths | [references/paths.md](references/paths.md) |
| Expressions, signals, generators, synths, `mf.clip` | [references/lua.md](references/lua.md) |

`examples/opus-intro.lua` in the repository is a complete 38-second video in one file.
`meshframe-cli help`, `help COMMAND`, and `schema` answer the rest without a project.
