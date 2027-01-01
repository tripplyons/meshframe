# Scenes, elements, music, and drawing

Everything here is available in a script run by `meshframe-cli build FILE.lua` or `script.set`.
Unknown names and options are errors that list the valid ones.

- Places are pixels from the middle of the frame (or of the enclosing group), `y` down. Inside
  `s:draw`, they are from the top left.
- Times are seconds from the start of the scene (or group). `s:beat(n)` and `s:bar(n)` convert.
- A color is a theme name (`'accent'`), `'#rrggbb'`, `'#rrggbbaa'`, or `rgb()`, `hsv()`, `gray()`.
- Any number can be a function, called each frame. It reads `t`, the project's time.

## Contents

[Project and theme](#project-and-theme) · [Scenes](#scenes) · [Options of every element](#options-of-every-element) ·
[Mattes](#mattes) · [Effect chains](#effect-chains) · [Shaders](#shaders) · [Adjustments](#adjustments) · [Text](#text) · [Shapes and drawing](#shapes-and-drawing) · [Pictures](#pictures) · [Data](#data) ·
[Ready-made elements](#ready-made-elements) · [Backgrounds](#backgrounds) · [Music](#music) ·
[Sounds](#sounds) · [Helpers](#helpers)

Whole scenes that combine these are in [recipes.md](recipes.md).

## Project and theme

```lua
mf.project{width = 1920, height = 1080, fps = 30}   -- 1080 x 1920 for vertical video
mf.theme('studio', {accent = '#ff4b1f', heading = 'Futura Bold, Avenir Next, sans'})
mf.look{contrast = 1.05, grain = {amount = 0.03, size = 1.5}}
mf.texture('grain', {strength = 0.3, shadow = 0.3})   -- for g:shade in all scenes below; see Overrides
```

Themes: `studio` (default), `programme`, `depot`, `atlas`, `nocturne`, `orchard`, `mono`,
`blackout`. Treat them as starting points and change them: `bg`, `ink` (text), `muted`, `accent`,
`accent2`, `accent3`, `panel`, `heading` (typeface of headlines), `font` (other text), `mono`.

A typeface is a name with an optional weight, then fallbacks: `'Helvetica Neue Bold, Arial Bold,
sans'`. `meshframe-cli fonts` lists families and weights. It can also be a font file, by a path from the
script's folder: `mf.theme('studio', {heading = 'fonts/Display.otf'})`. Every `font` option takes both.

Use [`stock = '35mm'`](footage.md#film-looks) inside `mf.look` or a scene's `look` for a film preset.
Override settings individually, for example `mf.look{stock = 'vintage', grain = false}`.

`mf.look` grades the whole video, all off by default: `grain`, `vignette`, [`distortion`](footage.md#lens-distortion), [`halation`](footage.md#halation), `bloom`, `chromatic`,
`contrast`, `saturation`, [`levels`](footage.md#levels), [`grade`](footage.md#primary-color-grade), [`curves`](footage.md#color-curves), `lut`, `letterbox`.
Use `grade = {stops = 0.25, tint = 0.1}` or `curves = {master = {{0,0}, {0.5,0.6}, {1,1}}}`.
The short forms take gamma for `levels`, exposure stops for `grade` or an input:output string for `curves`. A value is a strength, or a table of that effect's settings
(`schema videoEffects`). For `contrast` and `saturation`, 1 changes nothing and 0 is gray.
`lut = 'film.cube'`, or `{file = 'film.cube', amount = 0.8}`, grades with the color table of a `.cube` file
beside the script. For independent red, green and blue curves, a `LUT_1D_SIZE` file keeps the table
small. Use `LUT_3D_SIZE` when the channels affect one another. If a 3D table contains only independent
curves, meshframe automatically stores one row at the original sample spacing. Smooth 3D tables can
also use a smaller grid when the error over the whole grade is below a quarter of an 8-bit level per
channel before rounding. `effects = {{type = ...}}` adds others. Film grain multiplies the file's size.

### Overrides

A setting for the whole video is only a default. The closest one wins, and it changes only what it names:

```lua
mf.texture('grain', {strength = 0.3, shadow = {opacity = 0.3, y = 20}})        -- from here on
mf.scene({name = 'archive', bars = 2, textures = {grain = {strength = 0.8}},   -- this scene only
  look = {saturation = 0, grain = false}}, function(s)
  s:draw(function(g)
    g:shade{x = 300, y = 300, r = 90, color = 'accent', color2 = 'ink'}        -- the scene's grain
    g:shade{x = 600, y = 300, r = 90, color = 'accent', color2 = 'ink', strength = 0.1, shadow = {opacity = 0.6}}   -- keeps y = 20
    g:shade{x = 900, y = 300, r = 90, color = 'accent', color2 = 'ink', shadow = false}
  end)
end)
```

- `mf.theme` and `mf.texture` hold for the scenes after them, so call them again to change the rest.
  `mf.texture('grain', false)` goes back to the built-in settings.
- `mf.look` is for the whole video. A scene's `look` goes over it and moves with the scene through
  transitions; `look = false` turns it off there. Scene looks do not grade `mf.clip` layers outside scenes.
- To use two styles side by side, name them: `mf.texture('rough', {texture = 'grain', strength = 0.8})`,
  then `texture = 'rough'` on the shapes that want it.

## Scenes

```lua
mf.scene({name = 'intro', bars = 2, color = 'accent', transition = 'push', camera = false}, function(s) ... end)
```

| Option | Meaning |
| --- | --- |
| `duration`, `beats`, `bars` | One of them is required |
| `name` | For the list, the sheet, and `build scene=NAME` |
| `color` | Fills the frame and picks text colors that read on it |
| `background` | See [Backgrounds](#backgrounds); a flat field unless given, or `'none'` |
| `transition` | How it takes over from the scene before. A cut unless given |
| `camera` | `false` for still. By default it moves in by 4%. `{push = 0.1}`, `{from = {zoom = 1.3, x = 200}, to = {zoom = 1}}`, or keys `{{0, zoom = 1.2}, {0.5, zoom = 1, ease = 'ease-out-expo'}}`. Fields: `x`, `y`, `zoom`, `rotation`, `dolly` |
| `check` | `false`, or a list such as `{'still'}`: what [`check`](commands.md#what-check-finds) would report in the scene is meant |
| `focus` | `{z = 0, amount = 14}` blurs what is at other depths. `z` can be a function, to move the focus; `amount` is a fixed number. Elements without a `z`, or at 0, stay sharp, and with `camera = false` there is no depth |
| `textures`, `look` | Settings for this scene over the video's; see [Overrides](#overrides) |
| `effects` | A chain over the whole scene; see [Effect chains](#effect-chains) |

A transition is a name, or a table: `transition = {'push', dir = 'up', duration = 0.6, sound = false}`.
All take `duration`, `ease`, `sound` (a name from [Sounds](#sounds), or `false`), and `gain`.

| Transition | Its own options |
| --- | --- |
| `cut`, `fade` | |
| `push`; `whip` | `dir` = `left`, `right`, `up`, `down`; `whip` also `blur`, `amount` |
| `zoom`, `dissolve` | `amount` |
| `wipe` | `dir`, `bands` = `false` for a plain edge |
| `iris` | `x`, `y` from the middle, `softness`, `ring`, `amount` |
| `dip`, `flash` | `color`; `flash` also `amount` |
| `pixel`, `glitch` | `amount`, `size` |
| `blinds`, `dots` | `size` in pixels, `angle`, `softness` 0 to 1, `spread` (how unevenly it crosses the frame) |
| `tiles` | `size`, `softness`, `spread`, `seed` |
| `clock`, a hand that sweeps round | `angle` it starts at, `softness` |
| `torn`, a ragged paper edge | `size`, `angle`, `softness`, `seed` |
| `grain`, a fine soft dissolve | `size`, `angle`, `softness`, `spread`, `seed` |
| `ripple`, waves run out from a point and carry the new scene | `x`, `y` from the middle, `amount`, `size` of a wave, `softness` |
| `glass`, fluted glass whose ribs turn one by one | `pattern` = `ribs`, `tiles`, `drops`, `size`, `angle`, `amount`, `spread` |
| `liquid`, a wavy poured edge | `color` for a layer of paint ahead of it, `angle`, `amount`, `size`, `seed` |
| `twist`, both scenes turn like water going down | `x`, `y`, `amount` |
| `through`, the new scene opens through anything that you draw | `matte` |

Pick one that moves like what the scene is about, and cut most of the rest. Most make a sound;
`mf.sound(false)` stops all sounds that you did not ask for.

The [matte](#mattes) of `through` gets the elements and `u`, whose value goes from 0 to 1. By the end it should
cover the frame:

```lua
transition = {'through', duration = 0.9, matte = function(m, u)          -- the strokes of an I grow past the frame
  m:hero('I', {size = 600, enter = 'none', scale = function() return 0.3 + 9.7 * u() ^ 3 end})
  m:rect{w = 1920, h = function() return 1080 * u() ^ 6 end}
end}
```

A transition is centered on the cut, so the new scene is seen half its length early. An element with `enter
= false` comes in with its scene. With `enter = 'none'` it appears on the scene's first beat.

Make your own with functions of `u`, which goes from 0 to 1. `a` is the scene that leaves and `z` the one
that comes. Both take `x`, `y`, `scale`, `zoom`, `opacity`, and `effects`, whose settings may be such functions. `z` also takes a `matte` like that of `through`:

```lua
mf.transition('fold', {duration = 0.6, far = 300}, function(a, z, o)
  a.effects = {{type = 'extrude', color = '#0b4f3c', length = function(u) return o.far * u end}}
  a.x = function(u) return -mf.width * mf.ease('ease-in-expo', u) end
  z.effects = {{type = 'blur', radius = function(u) return 30 * (1 - u) end}}
end)
mf.scene({name = 'next', bars = 2, transition = {'fold', far = 500}}, function(s) ... end)
```

In a scene: `s:beat(n)`, `s:bar(n)`, `s.duration`, `s.start`, `s.w`, `s.h`, `s:shake(at, amount, length)`,
`s:flash(at, color, length)`, `s:sfx(name, at, {gain = -3})`.

## Options of every element

| Option | Meaning |
| --- | --- |
| `x`, `y`, `scale`, `rotation`, `opacity` | Number or function. Rotation is in degrees |
| `pivot` | The point that it turns and grows around, `{x, y}` from its middle: `{0, 300}` is 300 px below it |
| `at` | When it appears |
| `hold` or `out` | How long it stays, or when it goes. To the end of the scene and through its transition unless given |
| `enter`, `exit` | `false`, `'none'`, `'fade'`, `'up'`, `'down'`, `'left'`, `'right'`, `'pop'`, `'spring'`, `'grow'`, `'zoom'`, `'far'`, `'slam'`, `'drop'`, `'spin'`, `'swing'`, `'blur'`, `'draw'` (strokes). With a length: `{'grow', time = 0.3}` |
| `z` | Depth, from -900 (near) up. Shifts and scales with the camera |
| `follow` | `{video, track}` puts it on a point or a flat surface in footage; see [Follow something in footage](footage.md#follow-something-in-footage) |
| `float`, `pulse`, `sway`, `spin` | Constant motion. Use sparingly |
| `shadow`, `glow`, `tilt` | `shadow = 0.4` or `{opacity, x, y, blur, color}`, `glow = 0.6` or `{intensity, radius, threshold}`, `tilt = {x, y}` in degrees |
| `effects` | A list such as `{{type = 'blur', radius = 8}}`; see [Effect chains](#effect-chains) |
| `blend` | `normal`, `add`, `multiply`, `screen`, `darken`, `lighten`, `difference`, `overlay`, `color_dodge`, `color_burn`, `soft_light`, `hard_light`, `exclusion`, `subtract` (from what is below), `color` (its hue over the light and dark below), `luminosity` (the reverse) |
| `fill`, `stroke`, `color` | A theme color by name, `'#rgb'` to `'#rrggbbaa'`, or `'none'` |
| `matte` | What cuts it, drawn by a function; see [Mattes](#mattes) |
| `motionPath`, `motionProgress`, `motionRotate` | An SVG path to follow, 0 to 1 along it |
| `check` | `false`, or a list such as `{'contrast', 'pop'}`: what [`check`](commands.md#what-check-finds) would report there is meant |

Later elements draw over earlier ones.

```lua
s:group({x = 300, at = 1, enter = 'up'}, function(g) g:rect{w = 400, h = 200} g:heading('Moves as one') end)
```

## Mattes

A matte is drawn with any elements, and only says where another one shows. A drawing or footage inside
type, a picture seen through a moving shape, and a hole in a card are all this:

```lua
s:video('sea.mp4', {matte = function(m) m:hero('TIDE', {size = 600}) end})
s:rect{w = 1500, h = 600, fill = 'panel', matte = {function(m) m:hero('OPEN', {size = 420}) end, blend = 'cut'}}
s:draw(waves, {matte = {function(m) m:shape('star', {w = 900, h = 900, spin = 20}) end, effects = {'sticker'}}})
```

An element's own `effects` change it before it is cut. The matte's `effects` come after, around what is left: a
solid side, an outline, or a shadow for type with a picture in it.

`blend` is `mask` (default), `cut` (hides what the matte covers), `mask_light`, or `cut_light` (by how light the
matte is and not how opaque). Times in it start from the element's. The matte does not follow the element when
that moves, so footage can drift inside still letters. To move both, put the element in a group and move the
group. To reveal a new picture over an old one, give a group with a full-frame `rect` in it a matte that grows.

## Effect chains

`effects` is a list that runs in order, each on what the last one made. Give it to an element, a group, a
scene, or `mf.look`, or to part of a drawing with `g:effects`. Every setting can be a function of time.

```lua
s:hero('Tide', {effects = {{type = 'extrude', length = 90, angle = 40, color = 'accent2'}, 'sticker'}})
```

| For | Effects |
| --- | --- |
| Solid and cut-out things | `extrude` (a solid side), `outline` (`keep = 'outline'` for the line alone), `relief` (from its own shape or light, or a map), `drop_shadow` |
| Copies | `repeat` (`count`, and the `x`, `y`, `scale`, `rotation`, `fade` from one to the next), `transform`, `mirror` (`count` above 1 is a kaleidoscope), `trail` |
| Bending | `ripple`, `lens`, `twist`, `displace` (soft noise, or a map), [`turbulent_displace`](footage.md#turbulent-displacement) (looping noise with a ramp), `glass` (`ribs`, `tiles`, `drops`), `wave`, `tilt` |
| Ink | `fill`, `gradient_map` (`dark`, `mid`, `light`), `posterize`, `halftone`, `stipple`, `grain`, [`fractal_noise`](footage.md#animated-noise), `threshold`, `lut` (`file`, `amount`: a `.cube` table) |
| Part of the picture | `mask`, `fade` (to nothing along an angle or from a point), `matte`, `crop` |
| Color correction | [`levels`](footage.md#levels), [`grade`](footage.md#primary-color-grade) (white balance, exposure, lift/gamma/gain, contrast, hue and vibrance), [`curves`](footage.md#color-curves) |
| Color selection | [`hsl_secondary`](footage.md#selective-color) (qualify by hue, saturation and exposure, then adjust the selection) |
| Footage | [`luma_key`](footage.md#key-by-brightness) (cuts by brightness), `chroma_key` (takes a green screen or any other color out), `matte_cleanup` (moves, softens and fills the edge of alpha), `light_wrap` (light from below over the edges). See the [recipe](footage.md#green-screens) |
| Light and focus | [`lens_distortion`](footage.md#lens-distortion), [`halation`](footage.md#halation), `blur`, `motion_blur` (`bias` from −1 to 1 aims the trail, `edge = 'clamp'` holds the border), `zoom_blur`, `glow`, `vignette`, `chromatic` |

`meshframe-cli schema videoEffects` has every setting with its range.

**Branches** make the difference between a filter and a look. The effects in a branch change a copy, which is
then put together with the picture. `from = 'start'` copies what the chain began with, and not what it is by now:

```lua
effects = {
  {type = 'branch', from = 'start', blend = 'behind', effects = {{type = 'fill', color = 'accent'}, {type = 'transform', x = 24, y = 16}}},
  {type = 'branch', blend = 'behind', effects = {{type = 'outline', width = 5, keep = 'outline'}, {type = 'repeat', count = 7, x = 18, y = -10}}},
}
```

`blend` is one of the blend modes above, or `behind`, `inside` (only where the picture is), `mask` (keeps the
picture where the branch is), `cut` (removes it there), `mask_light` and `cut_light` (the same by how light the branch is), or `replace`. `mix` is how much, 0 to 1. Branches nest. Any
single effect takes `mix` and `blend` too: `{type = 'glass', size = 90, mix = 0.4}`.

**Maps.** `displace` and `relief` can take their slopes from other elements: where those are light is high, and
black or clear is flat. `displace` then moves the picture up the slopes, as water or thick glass does, and `relief` lights
them. A map is drawn like a [matte](#mattes), lies in the scene, and does not move with the element. Blur it for
round slopes:

```lua
local function drops(m) m:draw(rain, {effects = {{type = 'blur', radius = 8}}}) end        -- white dots
s:adjust({{type = 'displace', amount = 120, map = drops}, {type = 'relief', size = 8, map = drops}})   -- a wet window
s:hero('PRESS', {effects = {{type = 'relief', size = 4, strength = 0.8, map = function(m) m:draw(weave) end}}})
```

The light of `relief` is far away at `angle`. With a `reach` it is a lamp instead, at `x`, `y` from the middle, whose
light ends that many pixels away; `shine` adds highlights where a slope faces it. Move it with functions:

```lua
s:adjust({{type = 'relief', reach = 900, x = function() return 800 * sin(t) end, shine = 1, map = weave}})
```

`light_wrap` needs no map: it reads what lies below its element, in the same group if it is in one, and what is
already drawn when it is in `g:effects`. Over nothing it changes nothing.

`size` is how far apart it compares the map's light: small for crisp edges. Maps work in the effects of elements,
groups, scenes, and `s:adjust`.

**Trails.** `trail` draws the element again as it was `gap` seconds ago, and before that, `count` times, each fainter by
`fade`: `{type = 'trail', count = 12, gap = 0.03, fade = 0.2}`. The copies follow what moves, turns, or changes in the
element or group itself, and not the camera. They have its other effects and its `blend`. Each costs as much as
the element, so give long trails to simple things.

**Ready chains**, by name, each with its options: `sticker` (`width`, `color`, `lift`, `shadow`), `misprint`
(two inks out of register: `x`, `y`, `color`, `color2`), `block` (`length`, `angle`, `color`, `color2`, `edge`), `stack`
(outlines that step away: `count`, `x`, `y`, `width`, `color`, `fade`), `screenprint` (a photo in two inks: `dark`, `light`, `size`),
`tiltshift` (`radius`, `at`, `band`).

**Your own**, with options, so that one line changes it everywhere and each use can differ. It can read `t`:

```lua
-- Plates that land apart and slide into register.
mf.effect('plates', {at = 0, off = 60, time = 0.45}, function(o)
  local d = o.off * (1 - mf.ease('ease-out-expo', (t - o.at) / o.time))
  return {{'misprint', x = d, y = d * 0.4, color = 'accent', color2 = 'accent3'}}
end)
s:hero('Tide', {at = 1, enter = 'none', effects = {{type = 'plates', at = s.start + 1, off = 120}}})
-- A wave from a point, after a moment.
mf.effect('knock', {at = 0, x = 0, y = 0, amount = 60}, function(o)
  local ago = t - o.at
  return {{type = 'ripple', x = o.x, y = o.y, length = 260, phase = 3 * ago, amount = ago > 0 and o.amount * exp(-3 * ago) or 0}}
end)
```

Things to know: `t` is the project's time, so add `s.start`. On a full frame, `outline`, `extrude`, and whatever goes
`behind` have nothing to show, since they need clear space around the shape. In a drawing, wrap the shape
alone. Put shadows last. Edges of a full frame are repeated when it bends.

## Shaders

When no chain makes what you want, write the effect. `mf.shader(name, settings, body)` declares one, and from then on
its name works like a built-in one. What the body reads makes it one of three things:

| It reads | It is | Use it as |
| --- | --- | --- |
| `src(p)` | an effect | `effects = {{type = 'name', ...}}` on elements, groups, scenes, `s:adjust`, `g:effects`, `mf.look` and `mf.clip`, in branches, with `mix` and `blend`, and in `mf.effect` |
| `from(p)`, `to(p)` | a transition | `transition = {'name', ...}` of a scene |
| neither | a picture | `background = {'name', ...}`, `s:shader('name', {w =, h =, ...})`, `g:shader('name', x, y, w, h, {...})`; as an effect it takes the place of the element |

```lua
-- An effect: the ink runs along noise. It draws past the letters, so it says how far.
mf.shader('ink', {amount = 0.5, tint = 'accent', margin = function(o) return 60 * o.amount end}, [[
  float4 pixel(float2 p) {
    float2 pull = (float2(fbm(p / 40), fbm(p / 40 + 90)) - 0.5) * 120 * amount;
    float4 c = src(p + pull);
    return mix(c, tint * c.a, 0.5);
  }
]])
-- A transition: u goes from 0 to 1. duration, ease, sound and gain here are what it has when a scene does not say.
mf.shader('burn', {duration = 1, ease = 'linear', edge = '#ffb030'}, [[
  float4 pixel(float2 p) {
    float d = fbm(p / 160) - lerp01(u);
    float4 c = d > 0 ? from(p) : to(p);
    return over(edge * exp(-abs(d) * 60) * step(0.001, u), c);
  }
  float lerp01(float x) { return 0.1 + 0.8 * x; }
]])
-- A picture: woven bands.
mf.shader('weave', {gap = 40, a = 'accent2', b = 'accent3'}, [[
  float4 pixel(float2 p) {
    float2 f = fract(p / gap) - 0.5, i = floor(p / gap);
    bool up = mod(i.x + i.y, 2) < 1;
    float4 c = up ? a : b;
    return float4(c.rgb * (1 - 1.1 * pow(abs(up ? f.x : f.y), 2.0)), 1);
  }
]])
mf.scene({duration = 3, background = {'weave', gap = 60}}, function(s)
  s:hero('Tide', {effects = {{type = 'ink', amount = function() return 0.5 * exp(-2 * (t - s.start)) end}}})
  s:shader('weave', {w = 300, h = 300, x = 600, gap = 12, rotation = 8, enter = 'pop'})
end)
mf.scene({duration = 3, transition = {'burn', edge = 'accent'}}, function(s)
  s:draw(function(g) g:shader('weave', 60, 60, 400, 200, {gap = 20}) end)
end)
```

**Settings** are numbers, colors (also names of the theme) and points `{x, y}`. The table says what each is when a use
does not. In a use, each can be a function of the time that returns the same kind; a transition's settings can be
functions of `u`. In the body they are a `float`, a `float4` and a `float2`. A name that is not there, or a value of
another kind, is an error. When a setting has the name of an option of elements, such as `scale`, give it to `s:shader` in `settings = {scale = 2}`.

**`margin`** is how many pixels a shader draws past the edges of its element, 0 unless given: a number, or a function of
the settings. Without enough of it, what lies outside is cut off. A use can also give it.

**Places** are pixels of the project from the top left of what the shader is on, so it looks the same at any
size of export. `size` is the size of that: the element's box, or the frame for a group, a scene and `s:adjust`.

**Colors** are multiplied by their alpha, those that come in and the one that goes out: half-clear white is
`float4(0.5)`. `straight(c)` undoes that and `premul(c)` does it.

**WGSL & built-in library shaders:** For picture shaders (`background`, `s:shader`, `g:shader`) that also run on the CPU without Metal, write WGSL (`fn shade(uv: vec2f, px: vec2f) -> vec4f`, returning straight-alpha sRGB; read `frame.time`, `frame.resolution`, and `params.<name>`), or load one of the twelve built-in `pkg/shader` library shaders (`aurora`, `chromatic_glass`, `dithering`, `god_rays`, `grain_gradient`, `halftone`, `liquid_metal`, `mesh_gradient`, `noise_warp`, `plasma`, `starfield`, `voronoi`):

```lua
mf.shader('plasma', {speed = 1.0})                     -- built-in WGSL shader
mf.shader('northern', {speed = 0.8}, 'aurora')         -- alias when the library name clashes with a built-in background/effect
mf.shader('wave', {speed = 1, tint = 'accent'}, [[     -- custom WGSL (settings become struct Params)
  fn shade(uv: vec2f, px: vec2f) -> vec4f {
    let v = 0.5 + 0.5 * sin(uv.x * 12.0 + frame.time * params.speed);
    return vec4f(params.tint.rgb * v, 1.0);
  }
]])
```

| In the body | |
| --- | --- |
| `src(p)` | The picture at any point, smooth between pixels, and clear outside |
| `srcEdge(p)` | The same, but the edge goes on outside |
| `srcSoft(p, r)` | The mean of 32 points within `r`: a cheap blur |
| `from(p)`, `to(p)`, `u` | Both scenes of a transition, and how far it is |
| `map(p)` | What `map = function(m) ... end` of the effect draws, as for `displace`; not in `g:effects` and `mf.look` |
| `time`, `since`, `size`, `px` | Seconds of the project, seconds since the clip came, the size, and one pixel of the output |
| `hash(p)`, `hash2(p)` | Random numbers from 0 to 1, for a `float`, `float2` or `float3` (`hash2`: `float2`) |
| `noise(p)`, `fbm(p, octaves = 5)` | Smooth noise from 0 to 1, one unit in size, and layers of it; `p` is a `float2` or `float3` |
| `rotate(p, angle)` | Turns around `(0, 0)`, in radians |
| `sdCircle(p, r)`, `sdBox(p, half, round = 0)`, `sdLine(p, a, b)` | Distance to a shape around `(0, 0)`, below 0 inside |
| `smin(a, b, k)`, `fill(d)` | Joins two distances softly; turns a distance into 0 to 1 with a clean edge |
| `luma(c)`, `over(top, under)`, `straight(c)`, `premul(c)` | Colors |
| `palette(t, a, b, c, d)` | `a + b * cos(2 pi (c * t + d))` |
| `PI`, `TAU` | |

**Language.** The body is Metal's: `float2`, `float4`, `sin`, `mix`, `smoothstep`, and functions of your own in any order.
GLSL works too: `vec2`, `mat2`, `fract`, `mod`, `atan(y, x)`, `const` and `#define`. So do Shadertoy's
`mainImage` with `iTime`, `iResolution` and `texture(iChannel0, uv)` (`iChannel1` is the map), and `transition(vec2 uv)` with
`getFromColor`, `getToColor` and `progress` from gl-transitions.com. As there, `y` then goes up, and `iTime` is `since`. What cannot work is an error that says
what to do instead: `dFdx` and `fwidth` (use `px`), `discard`, `uniform`, buffers, and functions that call themselves.
`==` between vectors needs `all(a == b)`.

**Mistakes** come from `build` with the line of the script, also for shaders that nothing uses. A loop of more than 200000
rounds, or a frame that takes over 15 seconds, stops the shader with an error, and its picture stays as it was. Shaders need a Mac's GPU,
for `frame` and `build` too; without one there is an error and they change nothing.

A shader looks random but must not be: with `hash` and `time`, a frame is the same each time it is drawn.
`examples/shaders.lua` in the repository has ink that runs along fibres, a transition through heat, and a cloth.

## Adjustments

`s:adjust` runs a chain over everything drawn before it in the scene. It has the timing, place, entrances, and
`opacity` of other elements. With a [matte](#mattes), it changes only the part that the matte shows:

```lua
s:adjust({{type = 'saturation', amount = 0}}, {at = s:beat(4), hold = 0.5})          -- half a second in gray
local x = function() return lerp(-700, 700, (t - s.start) / s.duration) end          -- a lens that crosses
s:adjust({{type = 'lens', radius = 260, zoom = 1.7}}, {x = x, matte = function(m) m:circle{r = 260} end})
s:adjust({{type = 'blur', radius = 14}}, {enter = 'up', matte = function(m) m:rect{w = 900, h = 400, radius = 40} end})   -- frosted glass
```

The effects measure from its `x`, `y`, and here the matte moves with it. A small matte also costs less, since
only what it shows is drawn. What the chain makes replaces the picture below, so what it moves leaves nothing
behind. In a group with effects or a matte of
its own, it changes only what is in that group.

## Text

```lua
s:hero('Tidepool', {size = 330, align = 'left', x = -860, color = 'accent', enter = {'mask', by = 'letter', time = 0.8}})
```

Roles: `hero` (210 px), `title` (128), `heading` (76), `subtitle` (46), `body` (36), `label` (28),
`kicker` (40), `quote` (70), `number` (200), `mono` (32). Sizes are for a 1080 px frame and scale with
it. `s:text(str, {role = 'title'})` is the same thing.

- `size`, `weight`, `italic`, `font`, `tracking` (pixels), `lineHeight`, `color`, `color2` (gradient).
- `align = 'left'` puts the left edge at `x`; `'right'` the right edge.
- `fit`: headlines shrink to about 90% of the frame's width. `fit = 0.6` for another share, `fit =
  false` to let them run off. `wrap = 900` breaks lines at a width.
- `enter` also takes text reveals: `'rise'`, `'drop'`, `'mask'`, `'fade'`, `'slide'`, `'pop'`, `'flip'`,
  `'type'`, with `by = 'letter'`, `'word'`, or `'line'`.
- `parts` moves every letter, word, or line by itself, in place of a reveal; see below. `by` chooses which. Without it,
  `hero`, `title`, `label`, `number`, and `mono` go by letter, and the rest by word.
- `*stars*` around words color them with `highlight` (default `accent`).
- The text can be a function: `s:number(function() return round(100 * sig.level) end)`.
- `s:stack({{'title', 'One'}, {'body', 'Two', gap = 40}}, {x = -860, align = 'left', gap = 26, stagger = 0.18})`
  puts lines in a column by their real heights.
- `measure('words', {size = 90, font = '...', tracking = -3}).width` gives sizes before you place things.
  It also has `height`, `lines`, `lineHeight`, `capHeight` (of the capitals), `ascent` (from the top of a
  line to its baseline), and `baseline` (from the top of the block to the first baseline).

`parts` works for a text as for an [SVG](#pictures). The function gets a part and the seconds since the text
appeared, and returns what to change. A table changes single parts, by number or by what they say:

```lua
s:hero('Tidepool', {parts = function(p, u)              -- letters fall in from the middle outwards, then float
  local k = mf.spring(clamp(u * 2 - abs(p.index - (p.count + 1) / 2) * 0.15), 0.4)
  return {y = -300 * (1 - k) + 8 * sin(u * 3 + p.index), turn = 40 * (1 - k), opacity = clamp(k * 2),
          effects = {{type = 'blur', radius = 20 * (1 - clamp(k))}}}
end})
s:title('Ships on Friday', {by = 'word', parts = {Friday = {color = 'accent', scale = 1.1}}})
```

A part has `index`, `count`, `text`, `line`, and its middle `x`, `y` and size `w`, `h`, in pixels from the middle of the
text. It takes `x`, `y` (moves), `scale`, `turn`, `opacity`, `color`, and `effects`; which effects it has is read once,
their numbers in every frame. `enter`, `exit`, `effects`, and the other options still apply to the whole text. Several
elements need no `parts`: make them in a loop and use its number in `at`, `x`, or an effect.

### Languages and emoji

Any language and emoji work in every text: elements, `g:text`, code, terminals and SVG files.

```lua
s:title('مرحبا بالعالم')
s:title('नमस्ते 👋🏽', {font = 'Futura, Kohinoor Devanagari Bold, sans'})   -- each letter from the first font that has it
```

- **Fonts.** A letter comes from the first font of the `font` list that has it, then from an installed one in about the
  same weight, always the same one. Name your own for a script that matters to the design. Emoji come from Apple Color
  Emoji unless the list has another color font. Chinese characters look Japanese in a text with kana and Korean in
  one with hangul, otherwise simplified Chinese. For other forms name the font: `'PingFang TC'`.
- **Missing letters.** A letter that no font has is drawn as a box with a question mark. `build` and `check` list it as
  `missing-glyph`, and an export under `problems`. Icons at private code points only come from the fonts in the list.
- **Shaping.** Kerning, ligatures, joined Arabic, and Indic and Thai clusters are as the font has them. `tracking` turns
  ligatures off, and leaves joined scripts and Devanagari, Bengali and Gurmukhi as they are.
- **Right to left.** Arabic and Hebrew run from the right, also mixed with Latin words and numbers. A line's direction is
  that of its first letter with one. `align` stays as you set it: use `align = 'right'` for a right-to-left column.
- **Line breaks.** `wrap` also breaks between Chinese and Japanese characters, but not before `。」` or after `「`, and
  between the words of Thai, Lao, Khmer and Burmese. Korean breaks at its spaces.
- **Letters and words.** `by = 'letter'` and `parts` count what a reader sees as one letter: `é`, `स्ते`, `👨‍👩‍👧`, and also a
  ligature. Joined Arabic letters come as a whole word, except with `'type'`. `by = 'word'` takes each Chinese or
  Japanese character, and each Thai word. Parts come in the order of reading, so Arabic arrives from the right.
- **Emoji.** `color`, `color2` and `highlight` leave them as they are, except for how opaque they are. `opacity`, effects,
  `outline` and mattes work. Their pictures are 160 px, so they look soft at much more than 300 px.
- **Code and terminals.** Chinese, Japanese and Korean letters and emoji take two columns. Lines always start at the left.

Text does not run from top to bottom.

## Shapes and drawing

```lua
s:rect{w = 600, h = 300, x = 0, y = 0, fill = 'accent', radius = 0}
s:circle{r = 120, fill = 'accent2', enter = 'grow'}
s:shape('star', {w = 200, h = 200, sides = 7, innerRadius = 0.5})        -- also triangle, polygon, ellipse
s:path('M -200 0 C -100 -150 100 150 200 0', {stroke = 'ink', strokeWidth = 12, enter = 'draw'})
s:line{from = {-300, 0}, to = {300, 0}, thickness = 6}
s:arrow{from = {-300, 0}, to = {300, 0}, curve = 0.2}   -- curve: part of its length
s:clip{shape = 'ellipse', width = f, height = f, fill = '#ff4b1f', strokeWidth = 0}   -- any clip property
```

To grow a shape by a lot, animate `width` and `height` rather than `scale`, so that edges stay sharp.

Use `s:draw` for hundreds of shapes at once. Compute the picture from the time `u` passed to the function.
Motion blur can check the end of the shutter interval before drawing the middle and reuse a drawing it already
has. A counter advanced on each call will give inconsistent motion.

```lua
s:draw(function(g, u)          -- u: seconds since it appeared
  for i, n in ipairs(mf.notes('marimba')) do
    if n.time > g.t then break end
    g:circle(100 + i * 60, g.cy - (n.midi - 65) * 14, 24 * mf.ease('ease-out-expo', (g.t - n.time) / 0.3), mf.color('accent'))
  end
end, {at = 0})
```

| Call | |
| --- | --- |
| `g.w`, `g.h`, `g.cx`, `g.cy`, `g.t`, `g.lt`, `g.progress` | Size, middle, project time, own time, 0 to 1 |
| `g:clear(color)` | |
| `g:rect(x, y, w, h, color)`, `g:rrect(x, y, w, h, radius, color)` | From the top-left corner. For a chart, keep boxes and lines together in one `s:draw` so Meshframe batches them in order, even across color changes. |
| `g:circle(x, y, r, color)` | For particles, keep calls together in one `s:draw`. Meshframe batches them automatically and preserves the order of overlapping dots. |
| `g:ring(x, y, r, width, color, from, to)` | An outlined circle, or an arc of it |
| `g:line(x1, y1, x2, y2, width, color)` | |
| `g:polyline({x1, y1, ...}, width, color, closed)`, `g:curve(...)` | Straight or smooth through the points. The last value may be `{closed, dash, gap, offset, from, to}`; animate `to` from 0 to 1 to draw the line |
| `g:poly({x1, y1, ...}, color)` | A filled polygon |
| `g:gradient(from, to, angle or 'radial', x, y, w, h)`, `g:glow(x, y, r, color)` | |
| `g:shade{x, y, r, inner, from, to, ...}` | A disc, ring, or sector with a print texture; see below |
| `g:shade{x, y, w, h, turn, ...}` | The same for a box, from its middle |
| `g:shade{points = {x1, y1, ...}, ...}` | The same for any polygon |
| `g:text(str, x, y, size, color, {font, weight, align, tracking, anchor, turn, wrap, lineHeight})` | From the top left. `wrap` breaks lines at a width. With `anchor = 'cap'`, `y` is the middle of the capitals, which centers a label in a button, also one of several lines; with `'baseline'`, the first baseline |
| `g:image(name, x, y, w, h, {crop, fit, radius, opacity, time, loop, parts})` | An imported image, SVG, Lottie, or video, from its top-left corner; see below |
| `g:at(x, y, {scale, turn, from, opacity, effects, blend}, function() ... end)` | Moves, scales, turns, and fades a whole drawing; see below |
| `g:effects(chain, function() ... end)` | Runs an [effect chain](#effect-chains) over part of the drawing. `x`, `y` in it are from the middle of the frame, and inside `g:at` from its point |
| `g:blend('multiply', function() ... end)` | Prints what the function draws over what is there, as one ink over another |
| `g:clip(x, y, w, h)`, `g:unclip()` | Cuts everything drawn between them to a box. Text that slides in from outside the box is a masked reveal |

Colors here can be theme names as well. `build` checks drawn text as it does other text. A string that a
drawing repeats three times or more counts as a pattern, and is not checked.

`g:at` draws a thing around its own middle and puts it anywhere. Calls nest. With `from`, the point of
the drawing that lands at `x, y`, it is a camera over a drawing larger than the frame. Do that instead
of moving the `s:draw` layer, which ends at the edges of the frame:

```lua
local function note(g, label)
  g:shade{x = 0, y = 0, w = 300, h = 200, color = '#ffd9e6', color2 = '#ff9fc0', shadow = 0.3}
  g:text(label, -125, -75, 34, 'ink', {wrap = 250})
end
s:draw(function(g, u)
  local k = mf.ease('ease-in-out-expo', u / 1.5)
  g:at(g.cx, g.cy, {from = {lerp(0, 2400, k), 0}, scale = lerp(1, 1.6, k)}, function()
    for i = 0, 3 do g:at(i * 800, 0, {turn = i * 7 - 10}, function() note(g, 'Note ' .. i) end) end
  end)
end)
```

A chain on part of a drawing is where most detail comes from, because a note can set it off:

```lua
s:draw(function(g, u)
  local ago = mf.last('kick', g.t)
  g:effects({{type = 'ripple', x = 320, amount = 50 * exp(-4 * ago), length = 210, phase = 3 * ago}}, function()
    for i = 0, 41 do g:rect(0, i * 26, g.w, 8, 'muted') end        -- the kick shakes the lines
  end)
  -- Two inks. What one g:blend draws goes over the rest as one picture, so each has its own.
  g:blend('multiply', function() g:circle(g.cx + 260, g.cy, 220, 'accent') end)
  g:blend('multiply', function() g:circle(g.cx + 420, g.cy, 220, 'accent3') end)
end)
```

`opacity` fades the drawing as one picture, so shapes that overlap do not show through each other. A box
from `g:clip` outside `g:at` also cuts what is inside. `g:clip` cannot be turned, so call it outside a
`g:at` that turns.

`g:image` moves, turns, and is cut with the rest of the drawing:

```lua
local app = mf.import('app.png')
s:draw(function(g, u)
  g:at(g.cx, g.cy, {scale = lerp(1, 1.4, mf.ease('ease-out-expo', u))}, function()
    g:image(app, -480, -300, 960, 600, {radius = 24})
    g:image(app, 200, 80, 320, 200, {crop = {40, 900, 640, 400}, radius = 12})   -- a detail, enlarged
  end)
end)
```

`crop` is `{x, y, w, h}` in the image's own pixels. Leave out `h`, or both `w` and `h`, to keep the
shape. When a box has another shape, `fit` is `'cover'` (cuts the image), `'contain'`, or `'stretch'`.
A video plays from its start when the element appears; `time` picks another second of it. It has no
sound here. Prefer `s:video` for footage that fills the frame.

`g:shade` goes from `color` to `color2` along `angle` (90 is down) through a texture, so flat shapes
look printed and not like a computer's gradient:

```lua
g:shade{x = 400, y = 400, r = 200, inner = 80, from = -90, to = 90,   -- a half ring; angles in degrees
  color = '#ff4b1f', color2 = '#b81f00', texture = 'grain', angle = 60, start = 0.3, stop = 1.1}
g:shade{x = 1200, y = 400, w = 500, h = 300, color = '#a8d2ff', color2 = '#5b97ea', texture = 'lines', size = 14}
```

| Option | Meaning |
| --- | --- |
| `texture` | `grain` (default), `dots`, `lines`, `smooth`, or a name from `mf.texture` |
| `size` | Of a grain (1.5 px), or from one dot or line to the next (14 px) |
| `strength` | 0 is a smooth shade, 1 the full texture. Grain is 0.35, dots and lines 1 |
| `softness` | Of the edges of dots and lines, 0 to 1 |
| `angle`, `start`, `stop` | Direction of the shade, and where it begins and ends as parts of the shape |
| `textureAngle` | Turns dots and lines |
| `blur` | How wide the edge of the shape is, in pixels |
| `shadow` | A strength such as 0.3, or `{opacity, x, y, blur, color}`. It fits the shape's size |
| `seed` | Another pattern of grain |

Without `color2` it is one flat color. Set these once at the top of the script, and [override](#overrides) them for a scene or a shape:

```lua
mf.texture('grain', {strength = 0.3, size = 1.5, angle = 60, shadow = 0.3})   -- changes a built-in one
mf.texture('newsprint', {texture = 'dots', size = 8, softness = 0.3, textureAngle = 20})   -- adds one
```

Grain is fine and has every strength between none and full. Keep it near the default: above a size
of 3 or a strength of 0.6 it looks like a low resolution.

Functions here run compiled and have no time limit. `sig`, `mf.color`, and all of [Helpers](#helpers)
work inside them.

## Pictures

```lua
mf.import('shots/app.png')                    -- a path from the script's folder
s:image('app.png', {w = 1200, h = 700, fit = 'cover', radius = 0, enter = 'up'})
s:video('clip.mp4', {w = 1920, ['in'] = 4, sync = true})   -- from 4 s into the file
```

A transition shows a scene half its length before the scene starts, and a video that is there from
the start plays from then on. So by the scene's first beat it is that much further along. With `sync =
true`, the moment that `in` names lands on the start of the scene. Use it when a word or an action in
the footage must land on a beat. During the transition it shows what comes before `in`, or holds the
first frame.

A video is silent unless you ask for its sound: `audio = true` plays it, with an optional `gain` in dB, and
`denoise = true` plays it without the noise behind the speech (a number from 0 to 1 removes part of it). In
a transition the sounds of both scenes cross. For the sound without the picture, use
`mf.clip{media = 'talk.mp4', audio = true, start = 0, duration = 12}`, which also takes `denoise` and
`duck`. `duck = true` lowers the music while the video speaks; see [Sounds](#sounds).

Animated GIF, WebP, and APNG files and numbered images are videos too. Alpha is kept, also that of ProRes
4444 and VP9. `loop = true` starts any video again at its end, in `s:video`, `g:image`, and `mf.clip`:

```lua
local fire = mf.import('fire/%04d.png', {fps = 24})   -- fire/0001.png and on, 30 a second unless given
s:video(fire, {w = 500, loop = true})
```

Real screenshots, photos, and recordings beat drawn imitations. Ask for them if they would help.

### Speed ramps, freezes, and backwards

`speed` is a number, or keys for one that changes, in `s:video` and `mf.clip`. Sound follows, with its pitch:

```lua
s:video('jump.mp4', {audio = true, speed = {{0, 1}, {1.2, 1, 'ease-in-out'}, {1.6, 0.15}, {2.6, 0.15, 'ease-in'}, {3, 2}}})  -- slow at the jump
s:video('jump.mp4', {speed = {{0, 1, 'hold'}, {1.5, 0, 'hold'}, {2.5, 1}}})   -- stands still from 1.5 to 2.5 s
s:video('jump.mp4', {['in'] = 2, reverse = true})                         -- the same part as without it, from its end to 2 s
```

A key is `{time, speed}` or `{time, speed, ease}`. Times count in seconds from the element's start, or the clip's, and must be
in order. The ease shapes the way **to the next key**: `hold` stays until then, and without one the speed changes evenly.
(In `mf.tween` an ease leads to its own key.) Two keys at one time make a jump. Before the first key and after the last one,
the speed stays. Speeds go from -100 to 100: 0 is a freeze, and below 0 the video runs backwards from where it is. There
may be 1000 keys. How much of the file shows is the area under the curve: a second from speed 1 to 0 shows half a second.

Sound is silent in a freeze, fades in 5 ms around it, and fades out below a twentieth of its speed. `loop`, `sync`, `duck`, and
`denoise` work as before. For a Lottie, `s:lottie` takes `time = function(u)` instead, and `mf.clip` takes keys.

### SVG pictures

An SVG file is a picture too, drawn sharp at any size with its own fills, strokes, and gradients.
`parts` changes single shapes or groups of it, by their `id` or by the number of a shape in drawing
order:

```lua
local logo = mf.import('logo.svg')
s:draw(function(g, u)
  g:image(logo, 460, 140, 1000, nil, {parts = {
    ring = {to = mf.ease('ease-in-out-cubic', clamp(u / 1.2, 0, 1)), fillOpacity = 0},   -- draws its line on
    name = {to = clamp(u / 1.2, 0, 1), fillOpacity = 0, stroke = 'accent', strokeWidth = 3},   -- also a text or shape without a line
    star = {fill = 'accent', turn = 90 * u, scale = 1.2},                          -- around its middle
    [3] = {opacity = 0.4},
  }})
end)
s:image(logo, {w = 600, parts = function(p, u)          -- the same for every shape, one after another
  return {opacity = clamp(u * 3 - p.index * 0.15, 0, 1), y = 40 * (1 - clamp(u * 3 - p.index * 0.15, 0, 1))}
end})
```

A part takes `x`, `y` (moves), `scale`, `turn`, `pivot = {x, y}`, `opacity`, `fill`, `fillOpacity`,
`stroke`, `strokeWidth`, and `from`, `to` (0 to 1, the piece of its line that shows). Places are in the
SVG's own units. What a group gets applies to all in it, but its `fill` and `stroke` change only what has one; when
nothing in it has a line, `stroke` gives one to all. A new line is 1 unit wide, which is thin in a large SVG: set
`strokeWidth` too. A function gets a shape's `index`, `id`, `x`,
`y` (its middle), `w`, `h`, `fill`, `stroke`, `strokeWidth`; `logo.parts` is the list of them.

`morph = {'star', amount}` turns a shape into another one, as `amount` goes from 0 to 1: its outline,
place, colors, and line. The other shape can be in a second SVG, which is fitted to the middle of this one:

```lua
local after = mf.import('after.svg')
g:image(logo, 460, 140, 1000, nil, {parts = {ring = {morph = {'heart', mf.ease('ease-in-out-cubic', u), after}}}})
```

A shape of the same file still shows itself; hide it with `opacity = 0`. To morph a group, morph each of
its shapes.

`layers` makes elements of some parts, between the rest of the drawing, with the options of every element:

```lua
s:image('metronome.svg', {w = 900, parts = inks, layers = {      -- the arm swings behind the door that is drawn after it
  arm = {pivot = {400, 720}, rotation = function() return 27 * cos(pi * t) end, effects = {{type = 'trail'}}},
}})
```

There, `pivot` is in the SVG's units too, and `x` and `y` are in pixels.

Text in an SVG is drawn with the fonts of this computer, so it can stay text. A `<text>` is one shape. When a `<tspan>`
in it looks different, the text is a group and each stretch a shape, both under their `id`. The first font of
`font-family` that is installed is used; it can also name a font file beside the SVG (`font-family="Brand.ttf, sans-serif"`),
which is the same everywhere. More than 100 letters make several shapes, and each emoji is one of its own.
[Languages and emoji](#languages-and-emoji) work as elsewhere, but as in browsers a text only runs from the right with
`direction="rtl"`, and then `text-anchor="start"` is its right end. Text on a path, underlines, filters,
and embedded images are errors.

### Lottie animations

A Lottie file (`.json`, or the `.lottie` archive) plays in time and is sharp at any size:

```lua
local badge = mf.import('badge.json')               -- badge.w, badge.h, badge.dur, badge.fps, badge.markers, badge.layers
s:lottie(badge, {w = 500, enter = 'pop'})           -- plays once, and its last picture stays
s:lottie(badge, {w = 500, loop = 'turn', parts = {Face = {fill = 'accent'}, Sparks = {opacity = 0.5}}})
g:image(badge, 100, 100, 400, 400, {time = u / 2})  -- in a drawing
mf.clip{media = badge, start = 2, duration = 6, loop = true, speed = 2}
```

`s:lottie` takes all options of an element, also effects and mattes, and shows the whole picture unless `fit` says
otherwise. `s:image` and `s:video` do the same, and fill their box as they do for photos. To take it away at its
end, use `out` or `hold`, as for any element. These options say what plays, there and in `g:image`:

| Option | |
| --- | --- |
| `loop` | `true` starts again at the end. A range, `{1, 2.5}`, or a marker that lasts, `'turn'`, plays up to its end once, and then only the range again and again |
| `speed` | 2 is twice as fast, and -1 plays backwards from the end |
| `from`, `to` | Where to start and end. `from` with a marker that lasts plays just that marker |
| `time` | The time in the file: a number that stands still, or `function(u)` of the seconds since the element appeared. Takes the place of `speed`, `from` and `to` |

A place in the file is a number of seconds, a frame such as `'24f'`, or the name of a marker. `mf.clip` takes `in`, `speed`,
and `loop = true`.

`parts` recolors layers and shapes by their names, with `fill`, `stroke`, `strokeWidth`, `opacity`, and `fillOpacity`.
All that have a name change together. What a layer or group gets applies to all in it, unless something in it is named too. A
flat color takes the place of a gradient. `parts = function(p, u)` is asked for each name, with `p.id`, and whether it has a
`p.fill` and a `p.stroke`. `media.inspect badge.json` lists the names and the markers, and what cannot be drawn.

When several layers show the same bitmap, reference one image asset ID in the Lottie file.
Meshframe reuses reduced copies of that image across layers and frames, even as the layers move.
Each loaded animation can keep up to 16 reduced images totaling at most 4 MiB.

An archive may hold several animations: `mf.import('pack.lottie', {animation = 'wave'})`. A wrong name lists them. Without
one, it is the one that the archive starts with. Other JSON is data; read it with `mf.data`.

| | Drawn | Left out, which `check` says once for each layer |
| --- | --- | --- |
| Layers | shapes, solids, compositions with time remapping and stretch, pictures (in the file, the archive, or beside the file), text; parents, auto-orient | sound, cameras |
| Shapes | rectangles, ellipses, stars, paths, fills, strokes with dashes, linear and radial gradients with transparency, trim, repeater, round corners, merge, offset, pucker and bloat | twist, zig zag |
| Movement | keys with easing for each number, held keys, curved ways, separate x and y, animated paths, colors, gradients; exact between frames too, for motion blur | expressions: the keys below them show |
| Cutting | all mask modes with opacity, feather, and expansion; mattes by opacity or light, also inverted, from any layer | |
| Blending | the modes that meshframe has | hue, saturation, hard mix; the mode of a group in a layer |
| Effects | fill, tint, tritone, drop shadow, gaussian blur; the styles drop shadow and color overlay | all others |
| 3D | position, scale, and the turn around z | turns around x and y, distance |
| Text | letters in the file, else installed fonts; boxes, tracking, animators with ranges | text on a path, small capitals, random order, emoji; Arabic and Hebrew stand letter by letter from the left |

`examples/badge.json` in the repository is a small one to try.

## Data

`mf.data('sales.csv')` reads a table: a list of rows with the names in the first line as keys, and
`columns` with those names. Numbers are numbers, and an empty cell is nil. A `.json` file gives what it holds.
Call it at the top of the script, not while drawing:

```lua
local sales, values, labels = mf.data('sales.csv'), {}, {}       -- month,users
for i, row in ipairs(sales) do values[i], labels[i] = row.users, row.month end
s:bars(values, {labels = labels, w = 900, h = 420})
```

For a value that differs from video to video, use `mf.param`; see [batch.md](batch.md).

## Ready-made elements

Useful, and easy to overuse. Each takes the options above too.

```lua
s:code([[local x = 1]], {title = 'app.lua', size = 40, cps = 70, focus = {3, 4}, focusAt = 2, numbers = true})
s:terminal({'$ npm test', '42 passed'}, {w = 1100, size = 36, cps = 26, pause = 0.3})
s:window({w = 1100, h = 680, title = 'Notes'}, function(w) ... end)
s:browser({url = 'example.com'}, function(w) ... end)     s:phone({}, function(p) ... end)
s:cursor{{0, 300, 200}, {0.8, 40, -20, 'click'}, {1.6, 200, 90}}      -- {time, x, y, 'click'}
s:counter(98, {from = 0, prefix = '', suffix = '%', decimals = 0, time = 1.4})
s:bars({12, 40, 95}, {labels = {'A', 'B', 'C'}, w = 900, h = 420, suffix = 'x', best = 3, horizontal = false})
s:line_chart({3, 5, 4, 9, 14}, {w = 900, h = 400, time = 1.6, labels = {...}})
s:ring(0.87, {size = 280, label = 'Coverage'})             s:progress(0.6, {w = 800})
s:icon('check', {size = 90, color = 'accent'})             -- or an SVG path with grid = its size
s:card({w = 460, h = 300, title = 'Fast', text = '...'})   s:pill('New', {fill = 'accent'})
s:lower_third('Ada Lovelace', 'Mathematician')             s:marquee('WORDS', {rows = 5, strength = 0.07})
s:mesh('sphere', {size = 640, morph = {{2, 'torus'}}})     -- wireframes: sphere, torus, cube, knot, plane, helix
s:model(mf.import('shoe.glb'), {turn = {0, 30, 0}, light = 'studio', floor = 0.4})     -- solid, with light and shadows
s:space({camera = {distance = 6}}, function(v) v:phone{screen = draw} v:text('Tide', {depth = 0.3}) end)
s:equalizer{w = 900}   s:ripple{x = 0, y = 0, at = 1}   s:burst{at = 1}   s:confetti{at = 1}
```

`s:model`, `s:space`, and `g:space` are in [Things with depth](space.md): shapes, devices, letters, logos, and glTF models with
materials, lights, and a camera.

Icons: `check` `x` `plus` `minus` `play` `pause` `right` `left` `up` `down` `star` `heart` `bolt` `sparkle` `code` `terminal`
`film` `music` `layers` `clock` `search` `user` `lock` `globe` `chart` `trend` `cursor` `folder` `download` `eye`
`message` `cube` `rocket` `brain` `image` `mic` `settings` `send` `wave` `gift`.

## Backgrounds

`background = 'halftone'`, a list to layer them, or `s:background('stripes', {colors = {'accent', 'bg'},
speed = 0.5, strength = 0.8})`. Flat and graphic: `solid` (default), `halftone`, `stripes`, `dots`, `grid`,
`waves`. Atmospheric, and quick to look generic: `gradient`, `aurora`, `spotlight`, `horizon`,
`stars`, `rays`, `particles`, `tunnel`. Your own is a [shader](#shaders) that draws a picture.

### No background

```lua
mf.project{width = 1920, height = 1080, fps = 30, background = 'none'}   -- a lower third, a title, an overlay
```

Then scenes are clear unless they name a `background` or `color`, and `export lower.mov alpha=true` keeps them
clear (see `commands.md`, What export writes). Sheets show a checkerboard there, and `frame` writes a clear PNG.
In a project with a background, `background = 'none'` lets that show through one scene. A backdrop such as
`'dots'` with `color = 'none'` draws only its dots.

- **Transitions** between clear scenes move, fade and cut both of them, so the old one never stands behind the
  new one. `flash` and `dip`, and `s:flash`, color what is there and leave the rest clear. A transition of your
  own that needs a full picture to cut from should use `z.matte`.
- **Glow, shadows and blur** keep their soft edges. A glow is as opaque as it is bright, since there is nothing
  yet to add its light to.
- **Blend modes** work between the elements. Over nothing, an element shows as it is: `multiply` cannot darken
  a video that is not there yet, nor `add` light it up.
- **`s:adjust` and `mf.look`** change what is drawn. A vignette or grain does not appear on clear parts.
- Give text that will lie on any video a panel, a shadow or an outline, so that it can be read.

## Music

```lua
mf.music{style = 'minimal', bpm = 126, key = 'D dorian', chords = 'i VII VI VII', gain = 0, fade = 1.2,
  sections = {{'intro', 2}, {'build', 2}, {'drop', 4}, {'break', 1, layers = {'marimba'}}, {'outro', 2}}}
```

Call it before the scenes, since it sets the tempo. The number is bars, and the last section goes on
to the end. Make sections change where scenes do. Without `sections`, an arc is made to fit. A mix with
generated music or sounds is kept below -1 dBTP by itself.

| Style | BPM | Sound |
| --- | --- | --- |
| `minimal` | 126 | Marimbas, claps, upright bass, reeds, in patterns that drift against each other |
| `hype` | 128 | Four on the floor, wide synth chords, lead |
| `trap` | 140 | Half-time drums, sub bass, bells |
| `cinematic` | 96 | Strings, toms, low brass hits |
| `upbeat` | 116 | Keys, claps, major key |
| `chill` | 84 | Electric keys, swung soft drums |
| `ambient` | 72 | Pads and bells |

A section also takes `rest = beats`, which silences its end so that the next one hits harder, and
`energy` from 0 to 1. A layer can be a table: `{'kick', from = 2}` joins two beats into the section,
`{'stab', at = {0, 2}}` and `{'fill', at = {1}}` play on those beats, and `{'tune', line = 2}` is
another melody. A drop that starts with a hit, an answer, and a second hit beats one that just starts:

```lua
{'drop', 4, layers = {{'stab', at = {0, 2}}, {'fill', at = {1}}, 'hat', {'kick', from = 2}, {'upright', from = 2}, {'marimba', from = 2}}}
```

Section names: `intro`, `verse`, `build`, `drop`, `break`, `outro`, or any name with its own
`layers`. Layers, usable in any style: `kick clap snare hat open_hat shaker tom crash roll clapping
block` (drums), `bass sub growl pulse upright` (bass), `pad strings chords keys arp lead bell marimba
marimba_high reeds tune` (notes), `tremolo` (a roll over a section's last two beats), `stab` (the
whole band, once, on a section's first beat), `fill` (a quick run up, on its last beat), `riser boom braam` (effects).

### A song of your own

```lua
local song = mf.music{file = 'song.mp3'}         -- finds its tempo and plays it from its first bar
mf.scene({name = 'intro', bars = 2}, function(s)
  s:draw(function(g) g:circle(g.cx, g.cy, 200 + 120 * mf.level(song, g.t, 'low') + 40 * mf.pulse(g.t), 'accent') end)
end)
```

`beats`, `bars`, `mf.beat`, `mf.bar`, and `mf.pulse` then keep to the song. `song.bpm` and `song.offset`, the seconds
into the file at which the video starts, tell what was found. Listen to it once. Set `bpm` or
`offset` by hand when the cuts come twice too fast or slow (half-time drums), when bars start on the wrong beat, to start
at a later part, or when an error says that there is no steady beat. A song whose tempo changes does not keep
to one `bpm`. The file also takes `gain` and `fade`. `mf.hit`, `mf.last`, and `mf.notes` know only generated music.

To follow generated music:

- `mf.hit(layer, time, length)`: 1 when the layer plays, falling to 0 within about `length` (0.4) seconds.
- `mf.last(layer, time)`: seconds since its last note, that note, and its number.
- `mf.notes(layer)`: all of them as `{time, midi, freq, dur, gain}`. With `sections`, they are known as
  soon as `mf.music` has run; otherwise only while drawing.
- `mf.pulse(time)`: 1 on each beat, falling to 0.

A layer that a section leaves out does not play there, so `mf.hit` stays 0.

To follow a sound or a video you import, `mf.level(media, time, band)` tells how loud it is, from 0 to 1 at
its loudest. `time` counts from the start of the file, or with a song from `mf.music` from the start of the video; `band` is `'low'`, `'mid'`, or `'high'`, or left out
for all of it:

```lua
local song = mf.import('song.mp3')
mf.clip{media = song, track = 'A1', start = 0, duration = 20}
s:draw(function(g) g:circle(g.cx, g.cy, 200 + 120 * mf.level(song, g.t, 'low'), 'accent') end)
```

## Sounds

`mf.sfx('impact', 3.2, {gain = -3, pan = 0})` in project time, or `s:sfx('impact', at)` in the scene's:
`whoosh`, `swish`, `impact`, `boom`, `splash`, `braam`, `riser`, `reverse`, `pop`, `click`, `tick`, `ticks`, `key`,
`typing`, `glitch`, `sparkle`, `chime`, `crash`, `kick`, `clap`, `knock` (soft wood). A `riser` lasts 2 seconds, so start it 2
seconds before its hit. For recorded sound, import a file and place it with
`mf.clip{media = 'voice.wav', start = 0, duration = 12}`. `denoise = true` cleans noisy speech.

`duck = true` on a voice lowers the music of `mf.music`, generated or a file, while the voice speaks:

```lua
mf.clip{media = 'voice.wav', start = 2, duration = 12, duck = true}     -- the music goes down by 12 dB
s:video('talk.mp4', {duck = 8, denoise = true})                         -- by 8 dB
```

The music is down when the first word starts, stays down in pauses shorter than 2.5 seconds, and comes back
within a second. Sound effects stay as loud as they are.

## Helpers

- `mf.ease('ease-out-expo', x)`: eases 0 to 1. `mf.spring(x, bounce)`.
- `mf.tween(u, {{0, 80}, {0.6, 330, 'ease-out-expo'}, {4, 330}})`: a value through keys; each ease leads
  to its key.
- `mf.mix(a, b, x)`, `mf.alpha(color, a)`, `mf.color('accent')`, `mf.contrast(a, b)`.
- `mf.spread(n, gap)`: `n` evenly spaced centers. `mf.grid(cols, rows, w, h)`: cells as `{x, y, col, row}`.
- `mf.beat(n)`, `mf.bar(n)`, `mf.duration()`, `mf.scenes()`.
- `lerp`, `clamp`, `smoothstep`, `round`, `hash(n)` (the same random number each time), `noise(x)`, [`mf.fbm(x, y, evolution, options)`](footage.md#sample-noise-in-lua).
- `mf.signal('name', fn)` then `sig.name`, for a value that several things share.
