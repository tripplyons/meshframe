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
- To slide or fade a still 3D panel, animate the `x`, `y`, or `opacity` of `g:space` and keep `w` and `h` fixed.
  With motion blur, Meshframe can reuse a screenless view even while the labels around it move.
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
| `v:lathe{}`, `v:tube{}`, `v:loft{}`, `v:mesh{}`, `v:solid{}` | Shapes of your own; see [Modelling](#modelling) |
| `v:group({at, turn, scale}, function() ... end)` | Things that move together |

All take `at = {x, y, z}`, `turn = {x, y, z}` in degrees (one number turns around `y`), and `scale` (a number or three).
All but devices and groups take `shadow = false`, to throw none.

## Modelling

When no ready shape fits, make one. All take `at`, `turn`, `scale`, and the [materials](#materials), and every number can be
a function, so shapes can change over time.

```lua
v:lathe{smooth = true, points = {{0, 0, sharp = true}, {0.45, 0, sharp = true}, {0.7, 0.6}, {0.3, 1.4}, {0.42, 1.8, sharp = true},      -- a vase,
  {0.36, 1.8, sharp = true}, {0.24, 1.4}, {0.6, 0.6}, {0, 0.1}}}                                                          -- and its inside
v:tube{smooth = true, r = 0.08, caps = 'round', stop = function(u) return u / 2 end, points = {{-2, 0, 0}, {0, 1, 0.5}, {2, 0, 0}}}
v:loft{smooth = true, outlines = {{w = 1, h = 1}, {r = 0.3, at = {0, 0, 1}}, {r = 0.7, sides = 6, at = {0, 0, 2}}}}
v:solid{blend = 0.1, parts = {{'box', w = 1.6, h = 0.5}, {'cylinder', r = 0.4, h = 1.2}, {'sphere', r = 0.28, at = {0, 0.6, 0}, op = 'cut', blend = 0.03}}}
```

| Call | Options, with what they are unless given |
| --- | --- |
| `v:lathe{}` | Turns a line around `y`. `points` are `{distance from the axis, height}`. `angle` (360) turns it only so far, from the front to the right, or from the angle `from`. `closed` joins the last point to the first, for a ring. `sides` (96) |
| `v:tube{}` | Pulls a circle along `points` (`{x, y, z}`). `r` (0.1), `closed`, `twist` (0, in degrees over all of it), `start` (0) and `stop` (1), the part of the way that shows, `sides` (32). `outline` pulls another shape, and `r` is then how many times as large it is (1) |
| `v:loft{}` | A skin over `outlines`, a list of at least two. Each has its own `at`, `turn`, and `scale`; it faces the viewer, so without `at` all lie in one place. `closed` goes on from the last to the first |
| `v:mesh{}` | `points` and `faces`, which are lists of the numbers of their points, counterclockwise from outside: `faces = {{1, 2, 3, 4}}` |
| `v:solid{}` | `parts` put together, `blend` (0) for how soft their seams are, `detail` (64, 8 to 256), the cells of the grid along the longest side |

- `smooth = true` draws a curve through the points. One with `sharp = true` stays a corner.
- `r` and `twist` of a tube can be lists, spread evenly along it: `r = {0.02, 0.15, 0}` swells and ends in a tip.
- An **outline** is a list of points, `{r = 0.5}`, `{r = 0.5, sides = 6}`, `{w = 1, h = 0.4, radius = 0.1}`, or
  `{points = {...}, smooth = true}`. Outlines of a loft with as many points each are joined one to one, and others by how far around they are.
- `caps = false` leaves the ends open, and the inside shows. A tube also has `caps = 'round'`. `side` is the material of flat ends
  and of the cut faces of a lathe.
- Faces that meet at more than `crease` degrees (40) have an edge. A lathe with `sides = 6` is a prism, and `crease = 0` makes every face flat.
- `subdivide` (0, up to 6) rounds a lathe, tube, loft, or mesh by Catmull and Clark's method, four times as many faces each round. Use it on
  shapes with few points: `v:mesh{subdivide = 3}` of a rough cage is a smooth thing. Lathes and tubes then have 8 sides.
- A texture or screen needs its size here: `screen = {w = 800, h = 400, draw = fn}`. It goes around a lathe, along a tube, and onto a solid from the front.

**Parts of a solid** are `sphere` (`r`), `box` (`w`, `h`, `d`, `bevel`), `cylinder` (`r`, `h`, and `top` or `bevel`), `cone` (`r`, `h`),
`torus` (`r`, `thick`), and `capsule` (`r`, `h`), with the sizes that the things have. Each takes `at`, `turn`, `scale` (one number), a
`blend` of its own, and `op`: `join` (unless given), `cut`, or `intersect`, with all parts before it. `{parts = {...}, op = 'cut'}` is a
group that is made on its own first.

- Edges of a solid are sharp without `blend`. What is thinner than a cell of the grid gets lost, so raise `detail` for fine parts
  and for tight seams that look uneven.
- Balls that move with `blend = 0.3` flow into each other like drops. A solid that changes is made again for each frame, which
  takes a few ms at `detail = 64` and about 30 at 256.
- A tube that bends more tightly than it is wide goes through itself. In a closed one, the `twist` has to bring the outline back onto itself.
- In [physics](#physics), a lathe is full, without its hollow, a tube is made of straight pieces, and the others are the box around them.

### As a file

`meshframe-cli glb out.glb 3.2` writes the things of a space as they are at 3.2 seconds to a `.glb` file, for Blender, a website, or
`mf.import`. Each thing is a node, with its materials, screens, and textures. Lights, the camera, the floor, and animations are not in it. When several
spaces show at that time, `space=2` chooses one. [Glass](#glass), sheen, films, anisotropy, and `wet` are written in the terms of glTF, as far as
the program that reads them knows those. A [pattern](#patterns) becomes one color, and `subsurface` stays behind.

## Materials

`material` is where to start: `matte`, `plastic`, `gloss` (lacquer), `metal`, `chrome`, `gold`, `glass`,
`crystal` and `frosted` ([glass that bends](#glass)), `wood`, `marble`, `stone`, `concrete`, `brushed`, `leather`, `fabric`, `ceramic`
([patterns](#patterns)), `velvet`, `wax`, `skin`, and `pearl` ([more](#skin-cloth-and-films)). These change it:

| Option | Meaning |
| --- | --- |
| `color` | A theme color by name or any other. `accent` unless given, and `ink` for text |
| `metal`, `roughness` | 0 to 1. Roughness near 0 is a mirror, 0.4 (the default) satin, 1 chalk |
| `coat` | 0 to 1, a clear lacquer on top |
| `emission` | Light of its own: a number, a color, or `{color = 'accent', strength = 2}`. It lights other things only when [traced](#traced-light); add a light otherwise |
| `opacity` | Below 1 it is clear, and still reflects. What is behind it stays where it is; for real glass see [Glass](#glass) |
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

### Patterns

A pattern goes all through a thing, so it needs no picture and no places for one: a box of wood has rings on its ends. It brings
color, roughness, and bumps, and moves with its thing.

```lua
v:box{material = 'marble'}
v:text('Oak', {material = 'wood', color = '#6e4a2f'})
v:sphere{material = 'gloss', pattern = {'noise', scale = 2, colors = {'#ffcf40', '#b2214f'}}}
```

`pattern` is `wood`, `marble`, `stone`, `concrete`, `brushed`, `leather`, `fabric`, `glaze`, or `noise`, or a table with the name and:

| Option | Meaning |
| --- | --- |
| `scale` | How large it is (1, right for things about 1 unit large) |
| `colors` | Two of them: `{'#eee', '#333'}`. Without, it is the `color` and a darker shade of it |
| `bump` | How deep it is (1, and 0 for a smooth surface) |
| `seed` | Any number, for another piece of the same |
| `along` | Where grain and lines run: `'x'`, `'y'`, `'z'`, or `'round'` the upright axis. `'y'` for wood, otherwise `'x'` |

What is finer than a pixel fades, so nothing flickers when it moves away. On [cloth](#cloth) it lies on the sheet and folds with it. Liquid flows
through its pattern, so give it a plain color or `ior = 1.33`.

### Glass

`ior` makes a thing bend what is behind it: 1.33 is water, 1.5 glass, 2.4 diamond. `material = 'crystal'` is glass with 1.5, and `'frosted'` a rough one.

```lua
v:sphere{material = 'crystal'}                                               -- a lens, which turns things around
v:box{material = 'crystal', color = '#7fd4c1', tint = 0.8, bevel = 0.04}  -- the thicker, the more color
v:plane{w = 2, h = 1.2, radius = 0.1, material = 'frosted', roughness = 0.3}
```

- `color` is what light takes on inside (none unless given), and `tint` (1) how fast. `roughness` blurs what is behind,
  `opacity` (0) makes it milky, and `dispersion` (0 to 1) parts the colors at the edges, as a prism does.
- It needs something to bend: put things, letters, or stripes behind it, in the same space. The scene behind the space shows through
  straight, without being bent.
- A `v:plane` is a sheet, which blurs and does not bend. Use a box or a sphere for that.
- Glass does not show in other glass, and throws no shadow by itself.

### Skin, cloth, and films

Each is a strength from 0 to 1, or a table:

| Option | Meaning |
| --- | --- |
| `subsurface` | Light goes in and comes out beside, so shadows get soft and thin parts glow: wax, skin, milk, marble. `{strength, color, depth}`: the color inside, and how far light gets in units (0.2). Put a light behind it |
| `sheen` | The bright edge of velvet and cloth. `{strength, color}` |
| `anisotropy` | Fine lines stretch reflections, as on brushed steel. `{strength, along}`, with `along` as for a pattern |
| `film` | The colors of soap, oil, and pearl, which change with the angle. `{strength, thickness}`, in nanometers (400): 200 to 700 give other colors. Best on something shiny |
| `wet` | Water: darker and shiny. Between 0 and 1 it lies in patches |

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

## Physics

`mf.physics` lets things fall, collide, bounce, and pile up. It simulates all bodies once, while the script runs, and
`v:physics` shows it: any frame looks the same in any order, also with `motionBlur`. Because it is done before the scenes are
made, the script knows when things hit, and can put a sound or anything else there.

```lua
local p = mf.physics({seconds = 5}, function(w)
  w:text('Tide', {at = {0, 3, 0}, depth = 0.3, bounce = 0.3, each = function(i)       -- one letter after another
    return {hold = 0.15 * i, spin = {w:random(-90, 90), 0, w:random(-90, 90)}}
  end})
  w:sphere{name = 'ball', r = 0.4, at = {-6, 1, 0}, velocity = {9, 3, 0}, density = 3, material = 'chrome'}
  w:box{fixed = true, w = 3, h = 0.2, at = {0, 1, 0}, turn = {0, 0, 12}}
end)
mf.scene({duration = 5}, function(s)
  s:space({camera = {distance = 9, target = {0, 1, 0}}, floor = {y = 0}}, function(v) v:physics(p) end)
  for _, c in ipairs(p:hits(0.2)) do s:sfx('knock', c.time, {gain = -16 + 16 * c.strength}) end
end)
```

`w` has the [things](#things) of `v` with all their options, `w:group` for one body of several things, and `w:text`, where each letter is a
body. Their places are those at the start. A body also takes:

| Option | Meaning |
| --- | --- |
| `velocity`, `spin` | Units per second along x, y, and z, and degrees per second around them |
| `bounce`, `friction` | 0 to 1 (0.2), and 0 for ice to 1 for rubber (0.6). Where two bodies meet, the higher bounce counts, and friction between theirs |
| `density` or `mass` | How heavy it is (density 1). Heavy things push light ones away; all fall equally fast |
| `hold` | Seconds for which it stays where it is before it falls |
| `fixed = true` | Never moves: walls, ramps, shelves |
| `hidden = true` | Is there and does not show, such as a wall that keeps things in the picture |
| `name` | How contacts call it; otherwise `box 1`, `box 2`, and `Tide 1` for the first letter of a text |

- A body whose `at` or `turn` is a function moves as that says, and pushes and carries others: `at = {0, function(u) return u end, 0}`.
  Sizes cannot be functions. Colors and screens can.
- `each = function(i, letter, count)` returns options for one letter: `hold`, `color`, `velocity`, and so on; `at` and `turn` move it from its place in the text.
- `mf.physics` takes `seconds` (10, at most 60; then all stays as it is), `gravity` (9.8, or three numbers), `floor` (0, its height; `{y, bounce, friction}`;
  `false` for none), `bounce` and `friction` for all bodies, `seed`, and `wind` for [cloth](#cloth) and [particles](#particles). `w:random(-1, 1)` gives numbers that only change with the seed.
- `v:physics(p, {time = function(u) return 0.3 * u end})` shows it slower, and `at`, `turn`, and `scale` place the whole.
- The floor only stops things. For its shadow, give the space `floor = {y = 0}` too.

What comes back:

| | |
| --- | --- |
| `p.contacts` | Every hit, in order: `time`, `a` and `b` (names; `floor` is always `b`), `at` (`{x, y, z}`), `speed`, and `strength` from 0 to 1, where 1 is a fall from 3 units |
| `p:hits(strength, apart)` | Those that are at least so strong (0.15), and of several within `apart` seconds (0.08) only the strongest |
| `p:place('ball', time)` | Where the middle of a body is: `focus = function(u) return p:place('ball', u) end` lets the camera follow it |
| `p.rest` | When every body came to rest |
| `p.breaks` | What [broke](#things-that-break), in order: `time`, `name`, and `at` |

A ring that spreads from each hit on the floor:

```lua
for _, c in ipairs(p:hits(0.4)) do
  if c.b == 'floor' then
    v:torus{r = 0.5, thick = 0.02, at = {c.at[1], 0, c.at[3]}, shadow = false, scale = function(u)
      local age = (u - c.time) / 0.5
      return age > 0 and age < 1 and 3 * age or 0
    end}
  end
end
```

Letters collide with their own shapes, holes too, and an SVG with its outline. A cylinder and a cone have 24 sides, a model is a box around it, and a bevel
does not count. Things that overlap at the start are pushed apart. There can be 300 bodies, letters and pieces included. Thirty letters
for 10 seconds take about 0.2 seconds to simulate, 300 boxes and balls a second or two, and 250 letters in one pile six, once for each change of the world.

### Things that break

`breaks` lets a body break into closed pieces that fall, collide, and pile up as bodies of their own:

```lua
w:text('Tide', {at = {0, 2, 0}, depth = 0.3, breaks = {pieces = 12, inside = 'accent2'}})    -- each letter, when it lands
w:box{fixed = true, w = 3, h = 2, d = 0.06, at = {0, 1, 0}, material = 'glass', breaks = {pieces = 60, around = {0.4, 0.2, 0}}}
w:sphere{at = {0, 3, 0}, hold = 9, breaks = {pieces = 40, time = 1.5, push = 2}}             -- bursts in the air
```

| Option | Meaning |
| --- | --- |
| `pieces` | About how many, 2 to 150 (16). `breaks = 12` is short for this |
| `speed` | Breaks at a hit of at least so many units per second (2) |
| `time` | Breaks then, whatever happens. Hits break it earlier only when `speed` is given too |
| `around` | A place in the thing, from its middle, around which the pieces are smaller, such as where it is hit |
| `push` | How fast the pieces fly apart (0.2, or 0.6 with `time`) |
| `inside` | The color or `{material =, color =}` of the new sides; otherwise that of the thing |

Boxes, balls, rods, cones, rings, letters, and SVG files can break, also when they are `fixed` or move by a function. Groups, models,
phones, laptops, and planes cannot. A piece does not break again. `p.breaks` has the times, for a sound: `s:sfx('impact', p.breaks[1].time)`.

### Cloth

`w:cloth` is a sheet that hangs from pins, falls over bodies and the floor, and moves in the wind:

```lua
local p = mf.physics({seconds = 6, floor = false, wind = {5, 0, 1}, gusts = 0.6}, function(w)
  w:cloth{w = 3, h = 1.9, at = {0, 1.5, 0}, pins = 'left', screen = function(g) g:clear('accent') g:text('TIDE', g.cx, g.cy, 160, 'panel') end}
end)
```

It stands upright at `at` with its front to the camera, and `turn = {-90, 0, 0}` lays it flat. It takes the options of
[materials](#materials) with `screen` and `texture`, and `side` for its back.

| Option | Meaning |
| --- | --- |
| `w`, `h`, `detail` | Its size (2, 2), and how many squares its longer side has (40; 4 to 100). Folds get as fine as those |
| `pins` | What is held: `'top'` (default), `'bottom'`, `'left'`, `'right'`, `'corners'` (the upper two), `'all'` four corners, `false`, places like `{{0, 0}, {0.5, 0}}` from the upper left corner to `{1, 1}`, or `function(x, y)` |
| `release` | When the pins let go, in seconds |
| `gather` | By how much the sheet is pushed together into folds, like a curtain (0 to 0.7) |
| `stiffness`, `weight` | 0 for silk to 1 for canvas (0.3), and how little the air moves it (1) |
| `name` | For a [liquid](#liquid) that falls into it |

With functions in `at` or `turn`, the pins move and take the cloth along: `at = {function(u) return -3 + u end, 2, 0}`.

`wind` of the world is a speed: `{4, 0, 0}`, a number along x, or functions of time. 3 is a breeze and 8 blows a flag out. `gusts`
from 0 to 1 let it come and go. Bodies do not feel it.

### Particles

`w:particles` throws many small things: sparks, snow, confetti, dust, smoke.

```lua
w:particles{at = {0, 0.1, 0}, rate = 300, life = {1, 2}, velocity = {0, 6, 0}, spread = 12, size = {0.1, 0.03}, color = {'accent2', 'accent'}}
w:particles{at = {2, 0, 0}, form = 'soft', rate = 60, life = 3, velocity = {0, 1.2, 0}, gravity = -0.05, turbulence = 1.5,      -- smoke
  size = {0.3, 1.4}, opacity = {0, 0.35, 0}, color = '#cdd6e4'}
w:particles{at = {0, 5, 0}, area = {6, 0, 3}, form = 'flake', rate = 80, life = 6, drag = 3, turbulence = 2, color = 'accent'}   -- confetti
```

| Option | Meaning |
| --- | --- |
| `rate`, `count` | How many a second (100), and how many at once at the start |
| `start`, `stop`, `life` | When it throws, and how long each lives (2, or `{from, to}`) |
| `area`, `shape` | They start in a `'box'` or `'ball'` of this size |
| `velocity`, `spread`, `uneven` | How they start, up to how many degrees they stray from that, and by what share some are slower (0.3) |
| `gravity`, `drag` | The share of the world's gravity that they feel (1; below 0 they rise), and how fast the air takes them along (0.3) |
| `turbulence`, `whirl` | How hard whirls in the air push them, and how large those are (1.5) |
| `collide`, `bounce`, `friction` | Whether they hit bodies and the floor (yes, and no for soft ones), and how |
| `form` | `'ball'`, `'cube'`, `'flake'`, or `'soft'` for discs without an edge |
| `size`, `color`, `opacity` | One value, or a list of what it is from birth to death |
| `vary`, `emission` | The share by which some are smaller (0.4), and above 0 they shine by themselves |

`at` and `turn` may be functions, so an emitter can fly and leave a trail. Particles do not feel each other: a heap of them is flat.

### Liquid

`w:liquid` is a block of liquid that falls and splashes, in a tank or onto the floor, or with `pour` a jet:

```lua
w:liquid{w = 1, h = 1.5, d = 1, at = {-1, 0.75, 0}, tank = {w = 3, d = 1.05}, material = 'gloss'}
w:liquid{pour = 3, r = 0.13, at = {0, 2.8, 0}, viscosity = 0.8, color = '#d98a1e', material = 'gloss'}
```

| Option | Meaning |
| --- | --- |
| `w`, `h`, `d`, `at` | The block (1, 1, 1) and its middle |
| `pour`, `r` | For how many seconds it pours, out of a round mouth at `at` (0.12) along `velocity` (`{0, -2, 0}`) |
| `shape` | `'box'`, or `'ball'` for one as round as fits into its size |
| `cloth` | The `name` of a cloth made before it, which holds it |
| `detail` | How many drops lie across the longest side (20) or the mouth (6). Twice as many are eight times the work |
| `tank` | Walls and a bottom that nobody sees: `{w = 3, d = 1, at = {0, 0, 0}}`, with the middle of the bottom. Draw a `v:box` around it for the glass |
| `viscosity` | 0 for water to 1 for honey |
| `velocity`, `start` | How it moves at first, and when it is there |

A ball or block settles before its first frame, then keeps its shape in free fall until it nears a surface.
Without cloth, starting it clear of the floor and walls lets it settle faster. A jet flows from the start.

It is drawn as one surface. A color like `'#1f7fd1'` with `'gloss'` looks like water that is painted. For water as in a photograph, make it clear,
give it many drops, and [trace](#traced-light) the space with something bright beside it, or it has nothing to reflect.

With `cloth`, the two feel each other: the sheet sags, throws the liquid back, and gets darker where it is wet.

```lua
w:cloth{name = 'silk', w = 3.4, h = 3.4, detail = 100, at = {0, 1.9, 0}, turn = {-90, 0, 0}, pins = 'all', stiffness = 0.1}
w:liquid{shape = 'ball', w = 1.15, h = 1.15, d = 1.15, at = {0, 3.3, 0}, detail = 42, viscosity = 0.15, cloth = 'silk', material = 'crystal', ior = 1.33}
```

A cloth can hold one liquid. A `time` function of `v:physics` that runs slower shows it in slow motion. See the scene `silk` in `examples/one-ball.lua`.

### Limits

Cloth, particles, and liquid feel the bodies, the pieces, and the floor of their world, also those that move. Bodies do not feel them,
and they do not feel each other, but for a liquid and the `cloth` that holds it. A world can have 20 of them; a sheet 100 squares a side, an emitter 20,000 particles at a time and
200,000 in all, and a liquid 60,000 drops. To simulate 5 seconds takes about 0.1 seconds for a box in 100 pieces or 6,000 particles, 0.3 for cloth
(2 with `detail = 100`), and 1 for 4,000 drops (1.5 for 10,000, and 9 for 40,000 that fall into a cloth), once for each change of the world. Cloth, particles, and liquid
are only simulated when a frame shows them, cloth and liquid only up to that frame. What was simulated is kept on disk, so the next export
or `frame` need not do it again.

## Light

`light` is what is all around, and what shiny things reflect: `studio` (default, large soft boxes), `soft` (an even day),
`sunset` (low and warm), `night` (dark, with colored lamps), or `false` for none. `light = {'studio', strength = 0.7, turn = 40}` dims it
and turns it around.

### A picture as the light

`light = mf.import('sky.hdr')`, or `light = {mf.import('sky.hdr'), strength = 0.8, turn = 90}`, takes the light of a real place: a
panorama twice as wide as high, in Radiance's `.hdr`. It is made as bright as the other kinds, and what is as small and strong as
the sun throws shadows too. It does not show behind the things.

### Lamps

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

### Fog

`fog = 0.1` hides what is far away, that densely: at 0.1, about two thirds are gone after 10 units. Or a table:

```lua
s:space({fog = {density = 0.08, from = 4}, ...}, fn)                                   -- in front it is clear
s:space({fog = {density = 0.35, y = 0, fall = 0.4, color = '#8fa9c9', behind = 30}, ...}, fn)   -- mist low over the ground
```

`color` is that of the theme's background unless given, so things fade into the scene; give the color of the scene when it has another.
`from` is where it starts, away from the camera. With `fall` it lies on `y` and gets thinner upwards: `fall` units higher, about a third
is left. The background stays clear, unless `behind` says how far away it is.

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

## Traced light

`traced = true` follows light through the space instead of drawing it the quick way:

```lua
s:space({traced = true, camera = {distance = 6}, floor = 0.5}, function(v) ... end)
s:model(shoe, {traced = {samples = 128, bounces = 6}})
```

| Option | Meaning |
| --- | --- |
| `samples` | The most paths for a pixel, 1 to 4096 (64). Edges, glass and noisy places get more paths. Even surfaces use about an eighth, or half of that with `motionBlur`. Four times as many leave half the noise. 16 is enough to try things out |
| `bounces` | How often light goes from one thing to the next, 0 to 32 (4). More for rooms and things that hold light; passing through glass does not count |
| `denoise = false` | Leaves the noise in |

- A small traced object can sit anywhere in a large transparent frame. With a pinhole camera, no fog and
  `floor = false`, Meshframe limits the rays and denoising to the projected objects with room for soft edges.
  Moving an existing mesh lets Metal reuse its triangle layout. Translation also keeps its surface normals.
- Things light each other and take each other's colors, shadows are as soft as the lights are large, and shiny things show what is beside them.
- **Glass** bends what is behind it, in the space: put things there, as the scene behind the space shows through straight. All clear things do, as if with
  `ior = 1.5`, but for cards (`v:plane`) and clear parts of a model. With `ior`, glass also shows in other glass, `tint` colors its shadow, and `dispersion`
  parts colors more strongly. Shadows of glass are pale, without the bright spots that real glass throws.
- Patterns, sheen, anisotropy, films, water, fog, and light from an `.hdr` picture are as without tracing. Fog lies only between the camera and what it sees: things in
  mirrors have none.
- **`subsurface` is not traced**: wax and skin are drawn as plain surfaces of their `color`. Draw a space without `traced` when the glow matters.
- `emission` and screens light what is around them, without a light of their own. The larger they are, the less noise.
- Lights with `shadow = false` and things with `shadow = false` work as before. Lights show in reflections as balls of the size of `soft`, not to the camera.
- The floor still shows nothing but shadows. It does not take the color of things on it; for that, put a wide, flat `v:box` there.
- Materials, lights, the sky, the lens and the clear background are the same, so a space can change over with little to adjust. Corners and insides get darker or
  take on color, as they do.
- A picture is the same each time it is drawn, but for the last digit of a color. Noise changes only when something moves, and a space where nothing does is traced once.
- With `motionBlur`, the moments of a frame share the samples. What moves fast gets few for each moment: raise both together.
- It needs a Mac whose GPU can trace rays: all with Apple silicon can, and those from M3 on are much faster. Others tell so, and leave the space out. A 1080p frame
  with 64 samples takes an M3 Max about a tenth of a second, and twice that with much glass.

## What to know

- Aim for one large thing, one clear light from the side, and a slow turn of 10 to 15 degrees a second. The rest is material:
  mix rough and shiny parts, and give edges a `bevel`, which is what catches light.
- Plain materials keep the theme's colors under `soft` and `studio`. Full white and very light colors lose their shape, so
  take them slightly darker.
- Metal and glass reflect the light around, not the things beside them, unless the space is [traced](#traced-light).
- An SVG keeps fills, strokes, and gradients. Clip paths and masks in it are not applied.
- A space can have 2,000 things, 2 million triangles, and 16 screens and textures, and a text 400 letters.
- It is drawn the same for `frame` and `export`. A space where nothing changes is drawn once; a 1080p frame that moves takes
  roughly 20 to 60 ms, times the samples of `motionBlur`. On an M3 Max, it takes about 15 to 30 ms with 8 of them, as these share
  their work, but not with an `aperture` or glass with `ior`.
- Where they cover much of the frame, patterns take up to about three times as long, a picture as the light twice, and glass with `ior` about six
  times, more when it is rough, and over twenty times with `dispersion`. Fog, films, wax, and velvet cost little.
