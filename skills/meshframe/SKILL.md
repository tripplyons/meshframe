---
name: meshframe
description: Make and edit videos with meshframe, a command-line video and motion-graphics tool. Use for launch, hype, intro, explainer, and social videos with generated music, for kinetic type, charts, code and UI animations, for 3D models, devices and letters, custom shaders, Lottie and SVG animation, and effects, for transparent overlays and many videos from one table, and for cutting footage, captions, rendering, and export.
---

# meshframe

`meshframe-cli` turns one Lua file into a video with sound. The file describes scenes; meshframe
lays them end to end, writes the music, checks the result, and exports an MP4.

## Setup

If `meshframe-cli` is not on `PATH`, build it from the repository root with
[Blood](https://github.com/anomalyco/blood) 0.0.29:

```sh
brew install meson ninja pkgconf
scripts/build-standalone.sh && export PATH="$PWD/bin/standalone:$PATH"
```

## Make a video

1. **Decide what it looks like before you write code.** Read
   [references/art-direction.md](references/art-direction.md). It takes a minute and matters more
   than anything else here.
2. **Plan the features, scene by scene.** Go through [What you can use](#what-you-can-use) and write one line for
   each scene: its *lead* (the thing people will remember), what *reacts* to it, and what it is *made of*.
   See [Make it impressive](#make-it-impressive). Without this step you will use text, rectangles, and fades.
3. **Write `video.lua`**, as below. [references/recipes.md](references/recipes.md) has whole scenes that combine
   features, and [references/scenes.md](references/scenes.md) every element and option. Read the part on each feature
   that you planned.
4. **`meshframe-cli build video.lua`** runs it, lists the scenes with their times, reports errors by
   line, looks for problems, and draws `video-sheet.png` with three frames of every scene. The
   project goes to `video.mfproj` beside the script. It takes about a second.
5. **Look at the sheet.** Then look closer: `build video.lua scene=NAME frames=8 width=640` for one
   scene, and `meshframe-cli --project video.mfproj frame out.png 3.2` for one full-size frame. Stills can also show
   motion, cuts, and details: see [Look closer](#look-closer).
6. **Change the script and go back to 4.** Expect several rounds. In each, name the weakest scene and
   fix that one.
7. **Enrich it.** When every scene reads well, hold the script against your plan and the catalog: which scenes still have
   no lead, or nothing that reacts? Give those one. A first draft is always too plain.
8. **Judge motion on short drafts.** `export draft.mp4 wait=true start=12 end=15 motionBlur=8` exports three
   seconds in a second or two. A whole video at `motionBlur=16` can take a minute of all the GPU, so do that once, at the end.
9. **`meshframe-cli --project video.mfproj export video.mp4 wait=true lufs=-14`** Add
   `motionBlur=16` when shapes move fast. Its reply lists `problems` met while rendering; fix them and export again.
   The name chooses the format: `.mov`, `.webm`, `.gif`, `frames/%04d.png`. Overlays: `mf.project{background = 'none'}` and `alpha=true`.

```lua
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('studio', {bg = '#f6efe0', ink = '#12263f', accent = '#ff4b1f', accent2 = '#0b4f3c', accent3 = '#a8d2ff', panel = '#fffaf0'})
mf.texture('grain', {strength = 0.3, shadow = 0.3})                     -- the surface of every g:shade below
mf.music{style = 'minimal', bpm = 126, sections = {{'intro', 2}, {'drop', 4}, {'outro', 1}}}

-- Lead: a moon that circles once a bar. It pulls the sea up below it, and each note of the marimba is a ring in the water.
mf.scene({name = 'orbit', bars = 2, color = 'accent3'}, function(s)
  s:draw(function(g, u)
    local a = 2 * pi * u / mf.bar(1) - 2
    local mx, my = g.cx + 560 + 220 * cos(a), 330 + 150 * sin(a)
    g:shade{x = mx, y = my, r = 120, color = 'accent', color2 = '#b81f04', angle = 60}
    for row = 0, 5 do
      local points = {0, g.h}
      for x = 0, g.w, 20 do
        points[#points + 1] = x
        points[#points + 1] = 700 + row * 75 - 130 * exp(-((x - mx) / 330) ^ 2) + 12 * sin(x / 80 + u * 3 + row * 2)
      end
      points[#points + 1] = g.w; points[#points + 1] = g.h
      g:shade{points = points, color = mf.mix(mf.color('accent2'), '#12263f', row / 5), color2 = mf.mix(mf.color('accent2'), '#12263f', row / 5 + 0.3), angle = 90}
    end
    for i, n in ipairs(mf.notes('marimba')) do
      local ago = g.t - n.time
      if ago > 0 and ago < 1 then g:ring(200 + hash(i) * 1500, 880 + hash(i + 50) * 150, 130 * mf.ease('ease-out-cubic', ago), 5, mf.alpha('#fffaf0', 1 - ago)) end
    end
  end, {enter = 'none'})
  s:hero('What if the tide\nkept time?', {align = 'left', x = -860, y = -300, size = 135, enter = 'none'})
end)

-- Lead: the name in solid letters that drop in. The light and the camera move, and the whole thing stands on the scene.
mf.scene({name = 'name', bars = 2, color = 'accent', transition = {'liquid', color = 'panel'}, camera = false}, function(s)
  s:space({camera = {distance = 9.5, orbit = {function(u) return lerp(-28, 14, mf.ease('ease-out-cubic', u / 3)) end, 10}}, light = 'soft',
    lights = {{kind = 'sun', from = {-3, 5, 4}, strength = 1.5, soft = 0.1}}, floor = {y = -0.75, shadow = 0.5, color = 'ink'}}, function(v)
    v:text('Tidepool', {size = 1.6, depth = 0.5, bevel = 0.03, color = '#fffaf0', side = 'accent2', at = {0, function(u) return 5 * (1 - mf.spring(u / 0.8, 0.3)) end, 0}})
  end)
end)
```

Times inside a scene start from the scene, and `x`, `y` from the middle of the frame, in pixels, with
`y` down. `s:beat(n)` and `s:bar(n)` give times on the music.

## What you can use

Read all of it before you plan. Names are exact, and the links lead to the options.

**Things to show**

| Feature | What it does | Good for |
| --- | --- | --- |
| [`s:space`, `s:model`](references/space.md) | Lit 3D with shadows, a camera with [depth of field](references/space.md#depth-of-field), and materials (`gloss`, `metal`, `chrome`, `gold`, `glass`): solid letters, SVG logos (`v:svg(mf.import('logo.svg'))`), boxes and other solids, glTF models, a phone or laptop with a live screen; [physics](references/space.md#physics) lets them fall, collide, pile up and [break](references/space.md#things-that-break), with sounds on the hits, and makes [cloth](references/space.md#cloth), [particles](references/space.md#particles) and [liquid](references/space.md#liquid) | A product, a logo, a title, figures as solid bars |
| [`s:draw`](references/scenes.md#shapes-and-drawing) | Anything drawn anew in each frame, hundreds of shapes at once, printed with `g:shade` in grain, dots, or lines | The subject itself: instruments, maps, machines, patterns |
| [`mf.shader`](references/scenes.md#shaders) | Your own effect, transition, or moving picture in Metal, GLSL (Shadertoy / gl-transitions), or WGSL (`fn shade(uv, px) -> vec4f`, CPU + Metal), or a built-in WGSL shader (`plasma`, `voronoi`, `mesh_gradient`, `liquid_metal`, etc.) | Water, ink, cloth, smoke, heat: a material that belongs to the subject |
| [`s:image` with `parts`, `layers`, `morph`](references/scenes.md#pictures) | An SVG whose shapes draw themselves, move, recolor, or turn into other shapes | Logos, icons, diagrams |
| [`s:lottie`](references/scenes.md#lottie-animations) | Plays `.json` and `.lottie` files: loops, markers, speed, new colors | Animations that the user has |
| [`s:video`, `s:image`](references/scenes.md#pictures) | Footage, photos, GIFs, and numbered images, with cuts, loops, [speed ramps, freezes, reverse](references/scenes.md#speed-ramps-freezes-and-backwards), and speech cleaned of noise | Real things, always better than imitations |
| [`s:code`, `s:terminal`, `s:browser`, `s:window`, `s:phone`, `s:cursor`](references/scenes.md#ready-made-elements) | Typed code with focus on lines, a shell, an interface with a pointer that clicks | Software shown at work |
| [`s:bars`, `s:line_chart`, `s:ring`, `s:progress`, `s:counter`, `mf.data`](references/scenes.md#data) | Charts and counting numbers, from a CSV or JSON file | Real figures |
| `s:mesh`, `s:icon`, `s:marquee`, `s:lower_third`, `s:confetti`, `s:burst`, `s:equalizer` | [Ready-made elements](references/scenes.md#ready-made-elements); wireframes also turn into each other | Small parts, not whole scenes |

**Type**

| Feature | What it does |
| --- | --- |
| [Reveals](references/scenes.md#text) | `enter = {'mask', by = 'letter'}`, and `rise`, `drop`, `slide`, `pop`, `flip`, `type`, by letter, word, or line |
| [`parts`](references/scenes.md#text) | Every letter or word moves, turns, colors, and blurs by a function of its own, also to the notes |
| [A picture in letters](references/scenes.md#mattes) | `matte` shows a drawing, footage, or shader only inside type, or cuts type out of a card |
| [Any language, emoji](references/scenes.md#languages-and-emoji) | Joined Arabic, Indic, Thai, Chinese, and color emoji, with fonts found by themselves |

**Movement and space**

| Feature | What it does |
| --- | --- |
| [Camera, `z`, `focus`](references/scenes.md#scenes) | Moves a camera with keys through layers at different depths, with what is near or far out of focus |
| `g:at` with `from` | A camera over a drawing larger than the frame, for maps, timelines, and boards |
| [`motionPath`](references/scenes.md#options-of-every-element), `pivot`, `mf.spring`, `mf.tween` | Things that fly along a curve, hang and swing, bounce, or follow keys |
| [`stabilize`](references/footage.md#steady-a-shaky-shot) | Footage without the shake of the hand |
| [`mf.track`, `follow`](references/footage.md#follow-something-in-footage) | Things that stick to a moving point in footage: a label on a ball, a name beside a face, or a picture that [lies on a sign or a screen](references/footage.md#lay-something-on-a-flat-surface) in perspective |
| [Path drawing and morphs](references/paths.md) | Lines that draw themselves, and shapes that turn into others |
| [Transitions](references/scenes.md#scenes) | `ripple`, `glass`, `liquid`, `twist`, `torn`, `dots`, `blinds`, `clock`, `iris`, `whip`, and others; `through` opens a scene through anything you draw; `mf.transition` makes your own |

**Surface and light**

| Feature | What it does |
| --- | --- |
| [Effect chains](references/scenes.md#effect-chains) | Over 40 effects, run in order on a shape in a drawing (`g:effects`), an element, a group, a scene, or the whole video: `extrude`, `outline`, `ripple`, `lens`, `twist`, `glass`, `mirror`, `halftone`, `gradient_map`, `trail`, `lut` |
| Branches | Work on a copy and put it behind, inside, or over the original: echoes, second inks, cut-outs |
| Maps | `displace` and `relief` take a `map` that you draw: thick glass, wet windows, pressed type, a lamp that moves over paper |
| Ready chains | `sticker`, `misprint`, `block`, `stack`, `screenprint`, `tiltshift` |
| [`s:adjust`](references/scenes.md#adjustments) | Changes everything below it, or only a part that moves: a lens, frosted glass, a moment in gray |
| Blend modes, [`mf.look`](references/scenes.md#project-and-theme) | Overprinted inks, and one grade for the whole video or a scene |
| `mf.effect` | Names a chain of your own with options, so that it can return changed |

**Sound**

| Feature | What it does |
| --- | --- |
| [`mf.music`](references/scenes.md#music) | Writes music in seven styles, with sections, layers, stabs, fills, and rests; or plays the user's song and finds its tempo |
| `mf.hit`, `mf.last`, `mf.notes`, `mf.pulse`, `mf.level` | Tell the picture what plays right now, note by note, or how loud a song or voice is |
| [`mf.sfx`, `s:sfx`](references/scenes.md#sounds) | 20 sounds, such as `whoosh`, `impact`, `riser`, `click`, `knock`, for what lands, clicks, and passes |
| [`turbulent_displace`](references/footage.md#turbulent-displacement) | Bend a reflection or make heat shimmer. Ramp the movement away from a still horizon |
| [`fractal_noise`](references/footage.md#animated-noise) | Animate clouds inside a shape, recolor them with `gradient_map` and loop them with `cycle` |
| `motion_blur` | A directional trail. `bias = 1` spreads along the angle, `-1` against it, `0` both ways. Use `edge = 'clamp'` for full-frame footage |
| [`mf.stock`](references/footage.md#film-looks) | Apply a film look to a layer, or set `mf.look{stock = '35mm'}` for a whole video |
| [`mf.fbm`](references/footage.md#sample-noise-in-lua) | Drive movement with a smooth, loopable 3D noise field shared with `fractal_noise` |
| [`lens_distortion`](references/footage.md#lens-distortion) | Bend straight lines across the whole shot, with optional automatic framing |
| [`halation`](references/footage.md#halation) | Add a warm fringe where bright highlights meet darker areas |
| [`curves`](references/footage.md#color-curves) | Draw a tone curve with points, together for RGB or per channel. Also works in `mf.look` |
| [`levels`](references/footage.md#levels) | Set black and white points, adjust gamma or lift the shadows |
| [`grade`](references/footage.md#primary-color-grade) | Balance the shot with exposure, temperature and tint. Shape shadows, highlights and color in a single grade |
| [`hsl_secondary`](references/footage.md#selective-color) | Shift one color or mute everything around it |
| [`luma_key`](references/footage.md#key-by-brightness) | Remove a black background from sparks or white paper from ink |
| `chroma_key`, `matte_cleanup`, `light_wrap` | A person from a green screen in front of anything. See the [recipe](references/footage.md#green-screens) |
| `duck`, `denoise` | Music that makes way for a voice, and a voice without noise. See [references/footage.md](references/footage.md), also for transcripts, captions, and cutting by what is said |

**Output**

| Feature | What it does |
| --- | --- |
| [Formats](references/commands.md#what-export-writes) | MP4, MOV, WebM, GIF, and PNG frames, also with a clear background for overlays |
| [`mf.param`, `rows=`](references/batch.md) | One script, many videos: a name, color, language, or format from each row of a table |

## Look closer

Most draw one picture. All but `build`, `frames`, `schema`, `scopes` on a file and `compare` of two files need `--project video.mfproj` or `MESHFRAME_PROJECT`.

| To judge | Run |
| --- | --- |
| Motion: easing, path, overshoot | `build video.lua scene=NAME mode=onion` lays eight moments over each other. Even gaps are linear, shrinking gaps ease out |
| One element's motion | `sheet a.png mode=onion clip=NAME start=3 end=3.8` (give it a `name`), with its path, and its places in the reply |
| Where it is fastest, and if it jumps | `clip.motion NAME`: the time, the place, and the speed in pixels per second and per frame |
| Cuts and transitions | `sheet a.png mode=cuts`, five frames for each. Look for flashes, empty frames, and jumps |
| If text can be read on a phone | `sheet a.png mode=phone` |
| Fine detail | `frame a.png 3.2 crop=600,300,400,225 zoom=3`, or `clip=NAME` for the part around an element |
| What is what, and which line drew it | `frame a.png 3.2 ids=true` |
| Sample a color | [`scopes still.png probe=0.5,0.5 radius=3`](references/commands.md#sample-a-color) returns the mean hex color and variation at the center |
| Exposure and color | [`scopes 3.2 levels.png`](references/commands.md#video-scopes) measures a frame or still, with waveform, parade, vectorscope and histograms |
| Where pictures differ | [`compare a.png b.png details=true align=12`](references/commands.md#locate-a-difference) ranks local errors and estimates a shift. Add `crop=x,y,w,h` to inspect a patch |
| What a change did | `compare before.png 3.2 diff.png` scores a picture and a frame, or two of either, and shows what differs |
| The finished file | `frames video.mp4 a.png time=3.2`: its real frames with their times, over the sound |
| What there is for an idea | `schema search='torn paper'` names the few effects, elements, and commands that fit |

## What makes the difference

- **Show the thing.** Draw what the video is about, with `s:draw`, `s:space`, paths, or images. A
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
- **Use many features, but one world.** Different leads in different scenes, in the same colors, materials, and typeface.
  Each effect and transition needs a cause.
- **Set your own colors and typeface.** `meshframe-cli fonts` lists what is installed.
- **Use only facts the user gave you.** No made-up numbers, customers, or quotes.

## Make it impressive

A video of flat shapes, fades, and plain cuts works, and nobody remembers it. What people remember is
detail that has a cause. So give every scene three layers, from different parts of the catalog:

- **A lead**: one feature at full size. Solid letters that land, a picture inside type, a shader that is the subject's own
  material, a camera through depth, a drawing with a hundred moving parts.
- **A reaction**: a second thing that the lead or the music sets off. Lines ripple, letters jump to notes, a light flashes.
- **A surface**: what it is made of. Print texture, a solid side, gloss or metal, paper with shadows, a second ink.

| Subject | Lead | Reaction | Surface |
| --- | --- | --- | --- |
| An app | `v:phone` with a live `screen` that turns into view | The background takes the color of the tapped button, `s:sfx('click')` | `gloss`, floor shadow |
| A command-line tool | `s:terminal`, then a `lens` that finds the line that counts | The rest goes gray and soft | Dots from `g:shade` |
| A figure | `v:box` bars that rise on the beat | A number counts with them, the camera goes to the highest | `matte`, one in `gloss` |
| A name or logo | `v:svg` or `v:text`, or an SVG that draws itself and then fills | The ground ripples where it lands | `extrude`, `misprint` that settles |
| A place or a mood | Layers at different `z`, or footage inside type | Focus moves from near to far on a chord | Paper shadows, `mf.look` |

[references/recipes.md](references/recipes.md) has scenes like these, ready to run and change. Then ask of each scene, in
order, and write the answers into the script:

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

mf.scene({name = 'title', bars = 2, color = 'accent2', transition = {'ripple', x = 320, duration = 0.6}}, function(s)
  s:draw(function(g, u)                       -- lines that the kick shakes
    local ago = mf.last('kick', g.t)
    g:effects({{type = 'ripple', amount = 50 * exp(-4 * ago), length = 210, phase = 3 * ago}}, function()
      for i = 0, 41 do g:rect(0, i * 26, g.w, 7, '#1d6b54') end
    end)
  end)
  s:hero('Tidepool', {size = 380, color = '#fffaf0', enter = 'none',
    effects = {{type = 'plates', at = s.start}, {type = 'extrude', length = 60, angle = 40, color = '#12263f'}}})
end)
```

**How much.** Unless the user wants it plain, a video of 30 seconds should have:

- a lead in every scene, and no two neighbors with the same one;
- one showpiece that took real work: a 3D scene, a shader of your own, a drawing with many parts, or a flight through depth. Put it on the drop;
- picture that follows the notes in at least half of the scenes;
- one or two effects or transitions of your own (`mf.effect`, `mf.transition`, `mf.shader`) that come back changed. They make it
  one piece and not a sampler;
- three to five kinds of transition, with plain cuts between, and two or three moments where the whole frame changes at once.

More is not better inside one scene: one lead, one reaction. Keep text readable: effects on type go from strong to nearly none
within half a second, and small text gets none. When the user's footage or speech is the point, let these support it.

**Before the last export, count.** List the features of the catalog that the video uses. If they are only text, flat shapes,
entrances, and one or two transitions, it is still a draft: take the weakest scene and give it a lead.

## When something is wrong

- `build` names the line. Unknown options and names are errors that list the valid ones.
- `to look at` lists possible problems: text that is faint, covered, off the frame or too brief to read,
  overlaps, elements that pop up, still stretches, loudness. `meshframe-cli --project video.mfproj check` lists all of them.
  Judge each, and say what is meant: `check = {'off-frame'}` on the element or scene.
- For a one-frame glitch, run [`check pops=true`](references/commands.md#one-frame-glitches). Inspect the reported box and its neighboring frames.
- Before you deliver: `export ... flashes=true` finds flashes that can set off seizures, and `check loop=true` jumps and clicks
  where a loop starts again. See [Flashes and loops](references/commands.md#flashes-and-loops).
- You cannot hear the mix, so measure it: `audio.analyze` gives loudness, peaks, and silent ranges.
  Run [`check audioQuality=true`](references/commands.md#audio-quality) to catch possible clicks, stereo cancellation and changes in room tone.
  Inspect the end against the start with [`audio.analyze seam=join.png`](references/commands.md#audio-loop-joins).
  Use [`bands=true`](references/commands.md#octave-bands) to compare bass, mids and highs per step.
  Add [`spectrogram=detail.png`](references/commands.md#spectrogram) to locate hum, clicks and changes in tone.
- Noise behind recorded speech (fans, hiss, a room) goes with one word: `s:video('talk.mp4', {denoise = true})`,
  or `denoise = true` on `mf.clip`. It needs no setup.
- Music under speech goes down by itself with `duck = true` on the voice, in the same two places.
- Things draw in the order you add them, later ones on top, whatever their start.

## References

| File | What is in it |
| --- | --- |
| [art-direction.md](references/art-direction.md) | Color, type, layout, and motion that do not look generic |
| [recipes.md](references/recipes.md) | Whole scenes that combine features, tested, to learn from and change |
| [scenes.md](references/scenes.md) | Every element, option, effect chain, shader, transition, sound, and drawing call |
| [space.md](references/space.md) | 3D: models, devices, solid letters and logos, falling and colliding, materials, light, camera |
| [footage.md](references/footage.md) | Cutting recordings, transcripts, captions, cleaning up speech, green screens |
| [batch.md](references/batch.md) | One script, many videos |
| [paths.md](references/paths.md) | SVG import, stroke reveals, morphs, motion paths, clip by clip |
| [lua.md](references/lua.md) | Expressions, signals, generators, synths, `mf.clip` |
| [commands.md](references/commands.md) | Sessions, undo, all commands, what `check` finds, export formats |

The repository's `examples` are complete videos in one script each: `space.lua` (3D: a buoy, a phone with a live app, solid letters),
`shaders.lua` (ink in paper, a transition through heat, cloth), and `cards.lua` (a batch in two formats).
`examples/one-ball.lua` is a 66-second video that starts flat, with drawing, words, and dots, turns the picture around into depth, and then
shows what spaces can do: clear water that falls into silk, physics, a word that breaks, modelling, glass, traced light, screens, and bars, with the line of the script that does it in most scenes.
`examples/opus-intro.lua` in the repository is a complete 45-second video in one script. It makes four effects of its
own and uses them in most scenes. It also fills words with a moving picture, presses rings into paper with a map, holds
a lens with a `.cube` table over a mistake, leans a wall of 81 pictures back in 3D, animates the parts of an SVG file, and opens a scene through a full stop. Read it before a video that has to impress.
`meshframe-cli help`, `help COMMAND`, and `schema` answer the rest without a project; `schema videoEffects` lists every effect.
