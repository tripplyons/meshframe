# Things with depth

Solid things in the light, as an element of a scene: products, devices, letters, and logos, with materials,
shadows, and a camera that moves around them. `examples/space.lua` is a short video made with it.

```lua
local shoe = mf.import('shoe.glb')
s:model(shoe, {turn = {0, function(u) return 40 * u end, 0}, camera = {distance = 4}, light = 'soft', floor = 0.4})

s:space({camera = {distance = 7, orbit = {-25, 14}}, light = 'studio', floor = 0.5}, function(v)
  v:phone{screen = function(g, u) g:rect(0, 0, g.w, g.h, 'panel'); g:text('Hello', g.cx, 300, 80, 'ink', {align = 'center'}) end}
  v:text('Tide', {at = {2, 0, 0}, depth = 0.3, side = 'accent'})
end)
```

- `s:model` shows one file, `s:space` whatever its function draws, and `g:space({x, y, w, h, opacity, ...}, fn)` does the
  same inside `s:draw`, from its left upper corner.
- `x` goes right, `y` **up**, and `z` towards the viewer. Lengths are units, not pixels. Most things are about 1
  unit large and stand around `{0, 0, 0}`, where the camera looks from 5 units away.
- **Every number, place, and color can be a function.** It gets the seconds since the element appeared, and `t` is the
  project's time. The function of `s:space` runs for each frame, so it may use `if`, loops, and sums too, but `v` has no
  time of its own: put functions in the options.
- The background is clear. The element takes `x`, `y`, `enter`, `effects`, `matte`, `blend`, and all other
  [options of an element](scenes.md#options-of-every-element), and `w` and `h`, which are the whole frame unless given.
- A scene's own camera acts on the whole element, as on any other. Turn it off (`camera = false`) when the one in the space moves.

## Things

| Call | Options, with what they are unless given |
| --- | --- |
| `v:box{}` | `w`, `h`, `d` (1), `radius` (0, corners seen from the front), `bevel` (edges) |
| `v:sphere{}` | `r` (0.5) |
| `v:cylinder{}` | `r` (0.5), `h` (1), `top` (the radius up there, as `r`), `bevel` |
| `v:cone{}` | `r` (0.5), `h` (1), `bevel` |
| `v:torus{}` | `r` (0.5), `thick` (0.15). It lies flat; `turn = {90, 0, 0}` stands it up |
| `v:capsule{}` | `r` (0.25), `h` (1, with its ends) |
| `v:plane{}` | `w`, `h` (1), `radius` (0). A card without a thickness, facing the viewer |
| `v:text(str, {})` | `size` (1), `depth` (0.2 of the size), `bevel`, `font`, `weight`, `align`, `tracking`. Any language; emoji have no outline, so they are an error |
| `v:svg(file, {})` | `size` (2, the longer side), `depth` (0.1 of it), `bevel`. It has the file's colors, or one `color` |
| `v:model(file, {})` | See [Models](#models) |
| `v:phone{}` | 2 units tall. `screen` is 390 x 844. Also `color`, `metal`, `roughness` of its body |
| `v:laptop{}` | 3 units wide, and stands on `y = 0`. `screen` is 1440 x 900, `open` (108) the angle of its lid |
| `v:group({at, turn, scale}, function() ... end)` | Things that move together |

All take `at = {x, y, z}`, `turn = {x, y, z}` in degrees (one number turns around `y`), and `scale` (a number or three).
All but devices and groups take `shadow = false`, to throw none.

## Materials

`material` is where to start: `matte`, `plastic`, `gloss` (lacquer), `metal`, `chrome`, `gold`, `glass`. These change it:

| Option | Meaning |
| --- | --- |
| `color` | A theme color by name or any other. `accent` unless given, and `ink` for text |
| `metal`, `roughness` | 0 to 1. Roughness near 0 is a mirror, 0.4 (the default) satin, 1 chalk |
| `coat` | 0 to 1, a clear lacquer on top |
| `emission` | Light of its own: a number, a color, or `{color = 'accent', strength = 2}`. It does not light other things; add a light for that |
| `opacity` | Below 1 it is clear, and still reflects |
| `texture` | An imported picture or video, cut to the shape of the face. A video plays |
| `screen` | A drawing on the face; see below |
| `side` | The material of the edges, for a box, cylinder, cone, or text: `side = 'accent2'` or `side = {material = 'gold'}` |

A **screen** is drawn with everything that `s:draw` has, anew for each frame, so an interface can live in it:

```lua
v:box{w = 1.6, h = 0.9, d = 0.08, screen = {w = 1600, h = 900, draw = function(g, u)
  g:rect(0, 0, g.w, g.h, 'panel')
  g:rrect(80, 80, 600 * mf.ease('ease-out-cubic', u), 90, 20, 'accent')
end}}
```

With only a function, it is 1000 wide or high, in the shape of the face. A screen shines with its colors as they are;
`glow = false` makes it a print that takes light and shadow. Draw a ground first, or the material shows through.
On a box it is on the front, and it goes around a cylinder or a sphere.

## Models

`mf.import('shoe.glb')` reads glTF 2.0, as `.glb` or `.gltf` with its files beside it. `meshframe-cli media.inspect
shoe.glb` tells its size, triangles, materials, and animations; so do `shoe.size`, `shoe.materials`, and `shoe.animations`
in a script.

```lua
s:model(shoe, {size = 2.4, animation = 'Spin', materials = {Sole = {color = 'accent'}, Label = {screen = {w = 600, h = 300, draw = fn}}}})
```

- `size` is the longest side (2), and the model is put in the middle. `size = 'own'` keeps the units and the place of the file.
- `animation` is a name, a number, or `true` for the first. It runs with the element and starts again at its end, unless
  `loop = false`. `time` sets the moment by hand: `time = function(u) return u * 0.5 end`.
- `materials` changes those with a name in the file, and options such as `color` change all of them. A screen or texture
  needs a material with places for a texture (UVs).
- `s:model` takes the options of the space and of the element. `opacity` and `scale` are the element's there.
- Files with Draco, meshopt, or KTX2 compression are refused at import, with what to do. Lines and points are not drawn.

## Light

`light` is what is all around, and what shiny things reflect: `studio` (default, large soft boxes), `soft` (an even day),
`sunset` (low and warm), `night` (dark, with colored lamps), or `false` for none. `light = {'studio', strength = 0.7, turn = 40}` dims it
and turns it around.

`lights` is a list, up to 8. `v:light{}` adds one inside the function, where it can move with a group:

| Light | Options |
| --- | --- |
| `{kind = 'sun', from = {-2, 4, 3}}` | The same everywhere, coming from there |
| `{at = {2, 2, 2}}` | A lamp. It gets weaker with the square of the distance |
| `{at = {0, 4, 1}, to = {0, 0, 0}, angle = 40}` | A spot, with a soft `edge` (0.4) |

Each takes `color`, `strength` (1), `soft` (how large the light is, so how soft its shadows get; 0 for hard ones), and `shadow = false`.

`floor = 0.5` puts a ground below everything that shows nothing but shadows, that dark, so things stand on the scene behind.
`floor = {y = -1, shadow = 0.5, color = 'ink'}` sets its height; without `y` it is under the lowest thing and moves with it, so
**give `y` when something jumps or floats**. In an element that is moved with `x`
and `y` or is smaller than the frame, shadows fade before its edges: keep it as large as the frame when they fall far. A shadow in a dark color of the scene looks better than black.

`exposure` (1) makes everything but screens lighter or darker.

## Camera

`camera = {distance = 5, orbit = {around, up}, target = {0, 0, 0}, fov = 30, roll = 0, aperture = 0}`, with angles in degrees and `up` 10 unless
given. Or `camera = {at = {x, y, z}, target = {x, y, z}}`. A `fov` of 20 to 30 looks like a product photo, 60 and more like
being close.

```lua
camera = {distance = function(u) return lerp(9, 6, mf.ease('ease-out-cubic', u / 2)) end, orbit = {function(u) return -30 + 12 * u end, 12}}
```

### Depth of field

`aperture` is how wide the lens is, in units: 0.1 is subtle and 0.5 strong at 5 units away, and without it everything is sharp.
`focus` is what stays sharp: how far away it is, or a place `{x, y, z}`; the `target` unless given. Both can be functions, so
focus can move from one thing to another:

```lua
camera = {distance = 7, aperture = 0.35, focus = function(u)      -- from the letters in front to those behind
  return {0, 0, lerp(2.2, -4, mf.ease('ease-in-out-cubic', (u - 0.5) / 1.2))}
end}
```

What is blurred in front spreads over sharp things behind it, and sharp things in front keep their edges. Bright things become
discs. Put things far apart in `z`, or little changes. It makes a frame take two to three times as long.

## What to know

- Aim for one large thing, one clear light from the side, and a slow turn of 10 to 15 degrees a second. The rest is material:
  mix rough and shiny parts, and give edges a `bevel`, which is what catches light.
- Plain materials keep the theme's colors under `soft` and `studio`. Full white and very light colors lose their shape, so
  take them slightly darker.
- Metal and glass reflect the light around, not the things beside them. Glass shows what is behind it without bending it.
- An SVG keeps fills, strokes, and gradients. Clip paths and masks in it are not applied.
- A space can have 2,000 things, 2 million triangles, and 16 screens and textures, and a text 400 letters.
- It is drawn the same for `frame` and `export`. A space where nothing changes is drawn once; a 1080p frame that moves takes
  roughly 20 to 60 ms, times the samples of `motionBlur`.
