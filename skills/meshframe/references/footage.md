# Working with footage and speech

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

To remove the noise behind speech (fans, hiss, a room), use `denoise`. It needs
no setup:

```sh
meshframe-cli effect.add 12 denoise          # clip 12, on an audio track
```

```lua
s:video('talk.mp4', {denoise = true})        -- plays the sound of the video, cleaned
mf.clip{media = 'voice.wav', start = 0, duration = 12, denoise = 0.8}   -- keeps a little of the room
```

It keeps the sound in sync and the voice as loud as it was. It removes anything
that is not speech, so keep music on another track. A strong hum also needs
a `highpass` at about 100 before it. `mix` (0 to 1) is the amount. `model=PATH.rnnn` or
`$MESHFRAME_RNNOISE_MODEL` names another RNNoise model; when that cannot be
read, the sound passes through and `check` and
`export` say why.

In a script, `duck = true` on the voice lowers the music of `mf.music` while it
speaks (`duck = 8` by 8 dB instead of 12).

Other audio cleanup uses effects too (`schema audioEffects`): `highpass`, `eq` (a
peaking band: `freq`, `gain`, `q`), `compressor`, and `limiter` (`ceiling`,
`release`). For the level, `track.loudness Voice -16 peak=-3`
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
  when the clip trims part of it, `backward` when it runs backwards; a clip whose
  speed turns can play it several times). Use these to cut by what people say: find
  the first and last words of the part to keep, then `clip.split` and
  `clip.trim` at those times.

## Animated noise

`fractal_noise` mixes smooth grayscale noise into the existing picture in linear light.
It keeps the layer's alpha, so put it on a solid shape or text. This example makes blue clouds.

```lua
s:draw(function(g, u)
  g:effects({
    {type = 'fractal_noise', scaleX = 180, scaleY = 80, octaves = 6, seed = 24, evolution = u * 3, cycle = 3},
    {type = 'gradient_map', dark = '#081629', mid = '#246498', at = 0.7, light = '#ffefcc'},
  }, function() g:rect(0, 0, 640, 360, '#ffffff') end)
end)
```

- `scaleX` and `scaleY` set the coarsest cells in pixels. Each octave adds detail at half the size and weight.
  Choose 1–8 `octaves` (default 4). Zero disables the effect. Change `seed` for a different field.
- `evolution` moves continuously through the field. For a loop set `cycle` to an integer such as 3 and animate
  `evolution` from 0 to that value. The default `cycle = 0` leaves time open-ended.
- `amount = 1` replaces the color. Lower it to mix the texture into the source.

### Sample noise in Lua

Use `mf.fbm(x, y, evolution, options)` to place individual marks or drive a property with
the same field. This draws a ribbon of dots whose heights repeat every six seconds.

```lua
local field = {seed = 24, octaves = 4, cycle = 3}
s:draw(function(g, seconds)
  for i = 0, 80 do
    local x = g.w * i / 80
    local n = mf.fbm(x / 180, 0, seconds * 0.5, field)
    g:circle(x, g.h * (0.2 + 0.6 * n), 4, '#f7bc61')
  end
end)
```

- Coordinates are in cells. Evolution defaults to 0. The optional table takes `seed`
  (default 0), `octaves` (1–8, default 4) and `cycle` (0–256, default 0 for no repeat).
- The result runs from 0 to 1. To follow a `fractal_noise` layer at full resolution, use
  `(x + 0.5) / scaleX` and `(y + 0.5) / scaleY` for pixel indices starting at zero.
  The effect converts this linear value to display RGB. Lua and renderer precision can
  differ slightly, especially at very large coordinates.
- For a texture covering the whole frame, use the effect directly.

## Turbulent displacement

To ripple a reflection, keep the top half still and increase the displacement below the waterline.

```lua
g:effects({
  {type = 'turbulent_displace', scaleX = 96, scaleY = 12, dx = 14, dy = 3,
   evolution = 2 * u, cycle = 2, ramp = 'y', rampStart = 0.5, rampEnd = 1},
}, drawReflection)
```

`dx` and `dy` bound the signed offsets in pixels. Each axis uses a different pattern with the
[animated noise](#animated-noise) controls, including `seed` and `octaves`. The image and its alpha move together.
`edge = 'clamp'` holds the last pixel. Use `'transparent'` to pull in clear pixels from outside.

The default `ramp = 'off'` applies full strength everywhere. With `'x'` or `'y'`, `rampStart` and `rampEnd`
are fractions of the layer width or height, measured from the left or top. Strength runs from zero to full.
Swap the endpoints to reverse the ramp. Equal endpoints disable it. Use `curve = 'linear'` for a constant
rate of change or leave it at `'smooth'` to ease both ends.

## Film looks

Start with a film-inspired grade, then adjust the components. These are creative approximations
for display RGB. Each combines lens distortion, halation, color grading, curves, vignette and grain.

| Stock | Starting point |
| --- | --- |
| `35mm` | Warm highlights, fine grain, gentle contrast |
| `vintage` | Lifted blacks, amber highlights, broad red fringes |
| `warm-print` | Gold highlights and cooler shadows, stronger contrast |
| `cool-print` | Blue highlights, restrained saturation |
| `super16` | Large grain, more lens curvature and darker corners |

```lua
mf.look{stock = '35mm', grain = {speed = 12}, grade = {stops = 0.25}}
mf.scene({duration = 3, look = {stock = 'vintage', distortion = false}}, function(s)
  s:title('Intermission')
end)
```

The scene's stock replaces the global stock. Explicit video settings still apply, then the
scene's own overrides. `stock = false` drops just the preset. `look = false` removes the
whole grade. Use `grain = {speed = 0}` for a still grain pattern in a loop.

For one layer, pass `effects = mf.stock('cool-print', {grain = false})`. Every call returns
a fresh effect list. A whole-video grade still applies on top. To keep titles clean, apply
the stock only to the footage or 3D group behind them.

## Lens distortion

Bend the entire shot around its optical center. Try `mf.look{distortion = 0.025}` for a hint of
barrel distortion, or `mf.look{distortion = {amount = -0.12, x = 30}}` for pincushion distortion
centered 30 pixels right of the frame center.

- `amount` runs from −0.3 to 0.6. Zero bypasses the effect. The distortion grows with the square
  of distance from the center. `x` and `y` move that center in pixels.
- The default `edge = 'auto'` reframes a barrel warp to avoid empty corners. Choose `'clamp'`
  to extend edge pixels or `'transparent'` to reveal the layer below without reframing.
- In an effect chain, use `{type = 'lens_distortion', amount = 0.2}`. For a magnifying glass
  that acts only inside a circle, use `lens`.

## Halation

Give a brightly lit window or neon sign a warm film edge. A softened copy of the highlights
spills into darker neighbors, strongest in red. The bright core, flat fields and alpha stay intact.
Apply this to the composited shot so the effect has a surface to fall on.

```lua
mf.look{halation = {intensity = 0.45, radius = 18, threshold = 0.62, green = 0.19}}
```

- `threshold` selects bright areas by display luma. Lower it for a darker source.
- `radius` sets the spread in pixels. `green` shifts the fringe from red at 0 toward yellow at 1.
- Use `mf.look{halation = 0.4}` to set intensity alone. For a single layer or drawing, add
  `{type = 'halation', intensity = 0.4}` to the effect chain. Use `glow` to spill into transparency.

## Levels

Set the black and white points of a shot, then move the midtones. This example takes a washed-out
shot with little detail above 85% linear light, expands the tonal range and lifts the midtones.

```lua
mf.look{levels = {inputBlack = 0.01, inputWhite = 0.85, gamma = 1.15}}
```

- Each channel maps from `inputBlack` through `inputWhite` to 0 through 1 in linear light.
  Values beyond these points clip. Keep the white point above black. If they meet or cross,
  the effect switches off.
- `gamma` runs from 0.1 to 10. Values above 1 lighten midtones. The default is 1.
  The short form `mf.look{levels = 1.15}` sets just gamma.
- `outputBlack` and `outputWhite` set the final range. Both pairs of points default to 0 and 1.
  To fade the blacks, try `outputBlack = 0.005`. Reverse the output points to invert the image.
- Animate all five controls in an effect chain, for example
  `{type = 'levels', gamma = 1 + 0.3 * u}`. Alpha stays the same.

## Primary color grade

Balance the whole shot with `grade`, then use [selective color](#selective-color) for specific objects.

```lua
s:video(mf.import('street.mp4'), {enter = 'none', effects = {
  {type = 'grade', stops = 0.25, kelvin = 7200, tint = 0.03,
   liftB = 0.012, gainR = 1.04, contrast = 1.08, vibrance = 0.25},
}})
```

The controls run in this order, with no clipping between them.

1. `stops` adjusts linear exposure. +1 doubles the light. For white balance, raise `kelvin` above 6500 to
   warm the result or lower it to cool it. Positive `tint` adds magenta, negative adds green.
2. Set black and white levels per channel with `liftR`, `liftG`, `liftB` (default 0) and `gainR`, `gainG`,
   `gainB` (default 1). Raise `gammaR`, `gammaG` or `gammaB` above 1 to brighten that channel's midtones.
3. `contrast` scales distances from `pivot` in linear light. The defaults are 1 and 0.18.
4. In Oklab, rotate `hue` in degrees, multiply `saturation` (0 for grayscale), add `lightness` and use
   `vibrance` from −1 to 1 to affect muted colors more than saturated ones.

The output returns to display RGB and keeps the original opacity. A neutral grade skips the effect.

## Color curves

Set points in the script to shape contrast or shift specific channel levels. This lifts the darkest
blues and adds an S curve to the whole video.

```lua
mf.look{
  grade = {stops = 0.2, kelvin = 6800},
  curves = {
    master = {{0, 0}, {0.2, 0.14}, {0.7, 0.78}, {1, 1}},
    blue = {{0, 0.025}, {0.3, 0.3}, {1, 1}},
    amount = 0.8,
  },
}
```

- Put `{input, output}` pairs in increasing input order. Each curve takes 2–256 points.
  Inputs run from 0 to 1. Outputs can run from −4 to 4. The result clips to display RGB.
- Use `master` for all channels, followed by `red`, `green` or `blue` for individual channels.
  The smooth curve stays between each pair of points and continues the end slopes outside them.
  An omitted curve leaves that channel alone.
- Default `space = 'linear'` works in linear light. With `space = 'srgb'`, 0.5 is a middle display value.
  Animate `amount` to blend the result with the input.
- The same effect works in a chain as `{type = 'curves', red = '0:0 0.5:0.6 1:1'}`.
  In the CLI, run `effect.add title curves`, then use the returned effect ID in
  `prop.set 7 master '0:0 0.5:0.6 1:1'` (here the ID is 7).

## Selective color

To keep a red coat in color and turn everything else gray, select the reds, then apply the correction outside.

```lua
s:video(mf.import('street.mp4'), {enter = 'none', effects = {
  {type = 'hsl_secondary', center = 0, radius = 18, feather = 12, select = 'outside', saturation = 0},
}})
```

- First set `view = 'mask'` to see where the correction applies. White gets the full change, gray a fraction,
  black none. Source opacity stays the same. Switch back to `view = 'result'` to see the grade.
- `center`, `radius` and `feather` are degrees on the hue wheel (red 0, green 120, blue 240). A selection
  around 0 wraps across 360. A radius of 180 includes every hue.
- Narrow the selection by saturation (`satMin = 0.15`, `satMax = 1`, `satFeather = 0.08`) or by stops
  above 18% linear gray (`evMin = -24`, `evMax = 24`, `evFeather = 0.5`). The default exposure limits
  are off. To include neutral grays, set `satMin = 0` and `radius = 180`.
- `select = 'inside'` is the default. Rotate the hue by `hue` degrees, multiply `saturation` or adjust exposure
  with `stops`. For example `hue = 120` shifts red to green. Hue and saturation use HSL on the square root
  of linear RGB. The correction blends in linear light and clips at display white.

## Key by brightness

To put sparks filmed against black on top of another shot, put the sparks on the higher layer and remove
the darkest pixels. For black ink on white paper use `level = 1` to remove the paper.

```lua
s:video(mf.import('sparks.mp4'), {enter = 'none', effects = {
  {type = 'luma_key', level = 0, tolerance = 0.008, feather = 0.04, strength = 1},
}})
```

`level` is linear Rec.709 luminance between 0 and 1. An sRGB gray of 128 is about 0.216, even at half
opacity. Pixels within `tolerance` (default 0.02) of the level disappear. Over the next `feather`
(default 0.08) they fade smoothly back in. Set it to zero for a hard cut. `strength` (default 1) blends
the cut with the original. To inspect it, add `view = 'mask'` for white where kept and black where
removed, preserving the layer's original opacity. Switch back to `'result'` before compositing.

## Green screens

Three effects, in this order, put a person in front of anything:

```lua
mf.scene({name = 'talk', duration = 6, color = '#101018', camera = false}, function(s)
  s:image('street.jpg', {w = 1920, h = 1080, enter = 'none'})
  s:video(mf.import('green.mp4'), {enter = 'none', effects = {
    {type = 'chroma_key', color = '#00b140'},
    {type = 'matte_cleanup', black = 0.05, white = 0.9, shrink = 1, feather = 1},
    {type = 'light_wrap', strength = 0.5, radius = 20},
  }})
end)
```

1. **Take the color from the footage**, not from the name of the paint: render a `frame` of the clip without the key
   and read a pixel of the screen near the person. Blue, or any other color with a hue, works too. Grays do not: go by light
   with a [matte](scenes.md#mattes) and `matteBlend = 'mask_light'`.
2. **Look at the mask** with `view = 'mask'` in `chroma_key`: the person should be white and the screen black. Render some
   frames, also one with fast motion. Then set `view` back.
   - Gray in the screen: raise `tolerance` (0.3), or raise `black` in the cleanup.
   - Gray in the person: lower `tolerance`, or lower `white` in the cleanup.
   - Hair and glass cut too hard: raise `softness` (0.8). At 0 every pixel stays or goes.
   - Edges in steps of two pixels, as video keeps less color than light: raise `smooth` (2 px). At 0 it is off.
3. `spill` (1) takes the light of the screen off skin, hair and gray cloth. Whites, grays and other hues stay as they are.
   Lower it when something that should be a little green turns gray.
4. `matte_cleanup` works on the alpha of anything, not only of keys. `shrink` takes pixels off the edge (below 0 it adds them),
   `feather` softens it, `specks` and `holes` remove dots and fill gaps up to that many pixels wide. It has a `view = 'mask'`
   too. Shrink by 1 or 2 when a dark or colored line is left around the person; more eats hair.
5. `light_wrap` goes last. It takes its light from what is below the clip and moves with it. Keep `strength` low: it should be missed when
   it is off, and not seen when it is on.

What is clear and colored at once, such as a pink veil, looks the same as something solid and gray to a key, so it comes out solid.
Crop stands and the edges of the screen off with `crop` or a matte, and keep green clothes away from it.

For a clip on the timeline:

```sh
meshframe-cli effect.add 7 chroma_key        # says the number of the effect, here 8
meshframe-cli prop.set 8 view mask
```

## Follow something in footage

`mf.track` finds a point again in every frame of a video file, and `follow` puts an element on it:

```lua
local clip = mf.import('street.mp4')
local ball = mf.track(clip, {point = {640, 360}, at = 1.5})   -- pixels of the file's picture, seconds of the file
mf.scene({name = 'match', duration = 6}, function(s)
  local v = s:video(clip, {w = 1500, radius = 40, speed = {{0, 1}, {2, 0.3}}, enter = 'none'})
  s:label('Ball', {follow = {v, ball}, y = -60, enter = 'none'})
end)
```

1. **Find the point.** `media.inspect street.mp4 sheet=s.png`, or a `frame` of the file, shows what is there. `point` counts
   from the top left corner of the picture in the file's own size, and `at` is the time in the file at which it is there.
   Choose a place with corners and marks: a window, a sign, an eye. Sky, plain walls and a straight edge cannot be followed.
2. **Look at how it went**, before you build on it:

   ```sh
   meshframe-cli media.track street.mp4 points='640,360 900,200' at=1.5 picture=tracks.png
   ```

   The picture has a cross on the point in each frame, its way in the last second, and `lost` below frames without it. The
   reply lists the positions, how many frames were `found`, the lowest `likeness` to the first frame (1 is the same), and
   each time in which it was `lost`, with the reason.
3. **Attach things.** `x` and `y` of the element now count from the point. It follows wherever the video is placed, scaled and
   turned, and through trims, splits, speed ramps, freezes, reverse and loops. The video must come first, in the same scene.

| Option | Meaning |
| --- | --- |
| `point`, or `points = {nose = {640, 360}, ear = {700, 350}}` | What to follow. Several give `track.nose`, `track.ear` |
| `at` | The time in the file at which it is there (0) |
| `surface = {{x, y}, {x, y}, {x, y}, {x, y}}` | A flat thing instead of a point; see [Lay something on a flat surface](#lay-something-on-a-flat-surface) |
| `size` | The side of the square around it whose details are followed, in pixels; a twelfth of the longer side. Larger for blurred or plain places, smaller when things around it move by themselves |
| `from`, `to` | The part of the file to follow it in. Without them, a minute each way |
| `follow = {video, track, mode = 'all'}` | `position` (the default), or also `rotation`, `scale`, or `all` of them, as the thing turns and comes nearer |
| `follow = {video, track, lost = 'hold'}` | While it is lost, the element hides; with `hold` it stays where the point was last seen |

- When something passes in front, the point is lost and found again after it. It is never guessed. `check` tells of each such
  time as `lost-track`. Start from a later `at`, or end the element there.
- A cut to another shot ends a track. Track in each shot by itself.
- A track is worked out once for a file and its settings, at a few hundred frames a second, and kept in `~/.cache/meshframe/tracks`
  (or `$MESHFRAME_TRACK_CACHE`). Ask for all points of a file at once: reading the file takes most of the time.
- `track:at(time)` gives `x, y, rotation, scale` at a time in the file, for drawings, or `nil` and the reason. `track:lost()` lists
  `{from, to, why}`.
- Effects that bend the picture, such as `lens` or `transform`, are not counted in.

On the timeline, a clip takes the same as properties. After a split it follows whichever piece shows:

```sh
meshframe-cli prop.set label followPlace '640,360 at 1.5'
meshframe-cli prop.set label follow '#7'       # the clip with the footage; also followMode and followLost
```

## Lay something on a flat surface

A screen, a sign, a wall or a page: give its four corners, and what follows it is drawn on it in perspective.

```lua
local clip = mf.import('street.mp4')
local sign = mf.track(clip, {surface = {{610, 220}, {980, 250}, {975, 410}, {605, 395}}, at = 1.5})
mf.scene({name = 'street', duration = 6}, function(s)
  local v = s:video(clip, {enter = 'none'})
  s:image('poster.png', {follow = {v, sign}, fit = 'cover', enter = 'none'})
end)
```

- The corners go around it from what is to be the top left one: top left, top right, bottom right, bottom left. They need not
  be corners of a real thing, but all between them must be flat and have details. A blank screen has none, so take in its frame.
- **See how it went** with `media.track street.mp4 points='610,220 980,250 975,410 605,395' surface=true at=1.5 picture=t.png`.
- `s:image` and `s:video` fill the surface. They are stretched to it, or with `fit = 'cover'` cut to it, and take no `w` and `h`.
- For anything else, use a group with the size that you want to lay it out in, up to the size of the frame. That is stretched
  to the surface, so give it about the same proportions:

  ```lua
  s:group({w = 960, h = 300, follow = {v, sign}, enter = 'none'}, function(g)
    g:rect{w = 960, h = 300, fill = '#7a1f2b', enter = 'none'}
    g:title('GRAND HOTEL', {size = 110})
  end)
  ```

  A single text or shape can lie on it too. `x` and `y` count from the middle of the surface, which is as many pixels across as
  it is in the video at `at`, or as `follow = {v, sign, size = {960, 300}}` says.
- `x`, `scale`, `rotation`, entrances and effects of the element happen on the surface. `opacity` and `blend = 'multiply'`, for
  print on a wall, work as usual. `mode` is only for points.
- What passes in front makes the surface lost once it covers most of it, and the element hides, as with a point. To let someone
  pass in front of the element, on a [green screen](#green-screens) with marks on it, draw the video again above it, keyed.
- A Lottie file needs a group on the surface, and an adjustment cannot lie on one. Effects that read what is below, such as
  `light_wrap`, see only what lies in the same group. `check` does not measure the contrast of text there, so look at a frame.

On the timeline: `prop.set poster followPlace '610,220 980,250 975,410 605,395 at 1.5'`, `follow`, and if needed `followSize 960x300`
and `fit cover`.

## Steady a shaky shot

```lua
s:video('walk.mp4', {stabilize = 0.5, enter = 'none'})                 -- evens out the way of the camera over half a second
mf.clip{media = 'walk.mp4', duration = 6, stabilize = {1, zoom = 1.3}}   -- smoother, and may zoom in by 30 %
```

- The number, from 0 to 2 seconds, says how smooth. 0.3 takes out trembling, 0.5 (also `true`) a walk, and 1 or more makes the
  camera glide. Pans and tilts that are slower than that stay.
- The picture is moved and turned against the shake, and enlarged so that no edge is empty. It zooms no farther than `zoom`
  (1.2). Where that is not enough, less of the shake is taken out, and `check` says so as `shaky`.
- It follows the file and not the clip, so splits, trims, speed ramps and reverse change nothing, and what follows a point in
  the footage stays on it. Cuts inside the file are found, and each shot is steadied by itself.
- The first time it reads the part of the file that is shown and some seconds around it, then the result is kept, as tracks are.
- It cannot mend the blur of a hard shake, or a picture that bends as the camera moves past things near and far. When something
  large moves by in front, look at the result.

On the timeline: `prop.set CLIP stabilize 0.5`, and `stabilizeZoom`.
