# Scenes that combine features

Seven scenes, each made of three or more features that react to each other. They all run as they stand, after the setup
below. Take how a scene is built, and make the subject, shapes, and colors your own: copied as they are, they are only
another template.

[Solid letters that land](#solid-letters-that-land) · [Figures in space](#figures-in-space) ·
[A material that hears the drum](#a-material-that-hears-the-drum) · [A picture inside type](#a-picture-inside-type) ·
[A lens over detail](#a-lens-over-detail) · [A flight through layers](#a-flight-through-layers) ·
[Letters that play the notes](#letters-that-play-the-notes)

```lua
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('studio', {bg = '#f2ead8', ink = '#10233f', accent = '#f2502c', accent2 = '#0f5c5a', accent3 = '#9fd0e0', panel = '#fffaf0',
  heading = 'Avenir Next Heavy, sans', font = 'Avenir Next Demi Bold, sans'})
mf.music{style = 'minimal', bpm = 120, sections = {{'drop', 16}}}
```

## Solid letters that land

3D text, spring, camera, light, a floor shadow, and lines that ripple when each letter hits the ground.

```lua
mf.scene({name = 'land', bars = 2, color = 'accent3', camera = false}, function(s)
  local word, x = {'T', 'I', 'D', 'E'}, {-2.5, -0.95, 0.55, 2.4}
  local function lands(i) return s:beat(i - 1) + 0.3 end                -- one letter a beat
  s:draw(function(g, u)
    local chain = {}
    for i = 1, 4 do
      local ago = u - lands(i)
      chain[i] = {type = 'ripple', x = x[i] * 190, y = 250, length = 240, phase = 3 * ago, amount = ago > 0 and 46 * exp(-3.5 * ago) or 0}
    end
    g:effects(chain, function() for i = 0, 36 do g:rect(-60, i * 30, g.w + 120, 7, mf.alpha(mf.color('accent2'), 0.35)) end end)
  end)
  s:space({camera = {distance = 10.5, orbit = {function(u) return lerp(-24, 12, mf.ease('ease-in-out-cubic', u / s.duration)) end, 12}, target = {0, 0.9, 0}},
    light = 'soft', lights = {{kind = 'sun', from = {-3, 5, 4}, strength = 1.5, soft = 0.1}}, floor = {y = 0, shadow = 0.5, color = 'ink'}}, function(v)
    for i, c in ipairs(word) do
      v:text(c, {size = 2.7, depth = 0.8, bevel = 0.05, color = 'panel', side = i % 2 == 0 and 'accent' or 'accent2',
        at = {x[i], function(u) return 0.95 + 7 * (1 - mf.spring((u - lands(i) + 0.3) / 0.7, 0.25)) end, 0},
        turn = {0, 0, function(u) return 14 * exp(-4 * max(0, u - lands(i))) * (i % 2 * 2 - 1) end}})
    end
  end)
  for i = 1, 4 do s:sfx('knock', lands(i)) end
end)
```

## Figures in space

A table as solid bars that rise on the beat, a camera that ends on the one that matters, and a label that counts.
Use the user's numbers, never invented ones: `mf.data('file.csv')` reads them.

```lua
local tides = {2.1, 2.9, 3.4, 4.6, 5.8, 4.9, 3.2}                         -- meters, Monday to Sunday
mf.scene({name = 'figures', bars = 2, color = 'accent2', camera = false}, function(s)
  local function grown(i, u) return mf.spring((u - s:beat((i - 1) / 2)) / 0.6, 0.2) end
  s:space({camera = {distance = function(u) return lerp(11, 8, mf.ease('ease-in-out-cubic', (u - 1) / 2.4)) end,
      orbit = {function(u) return lerp(-46, -18, mf.ease('ease-in-out-cubic', u / 3.4)) end, 20}, target = {-1.2, 1.3, 0}},
    light = 'studio', lights = {{kind = 'sun', from = {-4, 5, 3}, strength = 1.3, soft = 0.15}}, floor = {y = 0, shadow = 0.6, color = '#04271d'}}, function(v)
    for i, height in ipairs(tides) do
      local function h(u) return max(0.02, height * 0.5 * grown(i, u)) end
      v:box{w = 0.62, d = 0.62, h = h, bevel = 0.04, at = {(i - 4) * 0.86, function(u) return h(u) / 2 end, 0},
        color = i == 5 and 'accent' or 'accent3', material = i == 5 and 'gloss' or 'matte'}
    end
  end)
  s:number(function() return ('%.1f m'):format(5.8 * clamp(grown(5, t - s.start), 0, 1)) end, {size = 230, align = 'left', x = -860, y = -300, at = s:beat(2), color = 'panel'})
  s:body('Friday is the highest of the week', {size = 44, align = 'left', x = -850, y = -160, at = s:beat(2.5), color = 'panel'})
end)
```

## A material that hears the drum

A shader as the background, with the kick as one of its settings, and type that the same water bends.

```lua
mf.shader('water', {kick = 0, deep = 'accent2', lit = 'accent3'}, [[
  float4 pixel(float2 p) {
    float2 q = p / 300;
    float2 bend = float2(noise(float3(q, time * 0.25)), noise(float3(q + 40, time * 0.25)));
    float band = fbm(q * 0.7 + bend * 1.4, 2);
    float line = smoothstep(0.16 + 0.12 * kick, 0.0, abs(fract(band * 7 - time * 0.3) - 0.5));
    return mix(deep, lit, saturate(0.15 * band + line * (0.35 + 0.5 * kick)));
  }
]])
mf.scene({name = 'water', bars = 2, transition = {'ripple', duration = 0.7}, background = {'water', kick = function() return mf.hit('kick', t) end}}, function(s)
  s:hero('Below', {size = 420, color = 'panel', enter = {'mask', by = 'letter', time = 0.7}, effects = {
    {type = 'displace', size = 220, amount = function() return 10 + 70 * exp(-3 * (t - s.start)) + 16 * mf.hit('kick', t) end},
    {type = 'extrude', length = 46, angle = 60, color = 'ink'}}})
end)
```

## A picture inside type

A drawing shows only inside a word, the word has a solid side, and the next scene opens through it. The drawing can
as well be footage: `s:video(file, {matte = ...})`.

```lua
local NIGHT = '#10233f'                                                 -- 'ink' would turn light in a dark scene
local function sea(g, u)
  g:clear('accent3')
  g:shade{x = g.cx + 330, y = 330, r = 170, color = 'accent', color2 = '#b81f04', angle = 60}
  for row = 0, 7 do
    local points, y = {}, 400 + row * 85
    for x = -40, g.w + 40, 20 do points[#points + 1] = x; points[#points + 1] = y + (16 + 14 * mf.hit('kick', g.t)) * sin(x / 90 + u * (1.5 + row * 0.2) + row * 2) end
    for _, n in ipairs{g.w + 40, g.h, -40, g.h} do points[#points + 1] = n end
    g:poly(points, mf.mix(mf.color('accent2'), NIGHT, row / 7))
  end
end
mf.scene({name = 'inside', bars = 1, color = 'panel', camera = false}, function(s)
  s:draw(sea, {matte = {function(m) m:hero('SEA', {size = 760, fit = false, enter = 'none'}) end,
    effects = {{type = 'extrude', length = function() return 90 * mf.ease('ease-out-expo', (t - s.start) / 0.6) end, angle = 40, color = 'accent'}}}})
end)
mf.scene({name = 'outside', bars = 1, color = 'accent2', camera = false, transition = {'through', duration = 0.9, matte = function(m, u)
  m:hero('SEA', {size = 760, fit = false, enter = 'none', scale = function() return 1 + 9 * u() ^ 3 end})
  m:rect{w = 1920, h = function() return 1080 * clamp(2 * u() - 1) ^ 2 end}
end}}, function(s) s:draw(sea, {enter = false}) end)
```

## A lens over detail

A dense drawing that nobody could read, and a glass that finds the one line that counts. Everything else goes gray.

```lua
mf.scene({name = 'lens', bars = 2, color = 'panel', camera = false}, function(s)
  local function k(from, to) return mf.ease('ease-in-out-cubic', (t - s.start - from) / (to - from)) end
  local function x() return lerp(-760, 298, k(0.2, 1.5)) end
  local function y() return lerp(-380, 28, k(0.2, 1.5)) + 60 * sin(pi * k(0.2, 1.5)) end
  s:draw(function(g, u)                                                 -- stand-ins: show the real table
    for col = 0, 7 do for row = 0, 17 do
      local hit = col == 5 and row == 9
      g:text(('%02d:%02d'):format((col * 5 + row * 7) % 24, (row * 13 + col * 29) % 60), 90 + col * 225, 48 + row * 56, 34, hit and 'accent' or 'ink', {align = 'left'})
      g:rect(90 + col * 225, 94 + row * 56, 180, 2, mf.alpha(mf.color('ink'), 0.25))
    end end
  end, {check = false})
  -- Gray and soft, but not where the glass is, so that it enlarges what is still sharp.
  s:adjust({{type = 'saturation', amount = 0}, {type = 'blur', radius = 7}}, {at = s:beat(1), enter = 'fade',
    matte = {function(m) m:circle{r = 250, x = x, y = y, enter = 'none'} end, blend = 'cut'}})
  s:adjust({{type = 'lens', radius = 250, zoom = 2.2}}, {x = x, y = y, matte = function(m) m:circle{r = 250} end})
  s:circle{r = 250, x = x, y = y, fill = 'none', stroke = 'accent2', strokeWidth = 26, shadow = 0.35}
end)
```

## A flight through layers

Layers at different depths, a camera with keys, and what is far or near out of focus.

```lua
mf.scene({name = 'flight', bars = 2, color = 'accent3', transition = {'push', dir = 'up'}, focus = {z = 450, amount = 10},
  camera = {{0, zoom = 1, x = -260}, {2.2, zoom = 1.45, x = 0, ease = 'ease-in-out-expo'}, {4, zoom = 1.52}}}, function(s)
  s:circle{r = 420, y = -230, z = 700, fill = 'accent', enter = 'none'}
  s:hero('Kilkee', {size = 400, z = 450, y = -230, color = '#10233f', enter = {'rise', by = 'letter'}})
  for i = 1, 5 do                                                       -- hills, the last one nearest
    local d = {}                                                        -- paths go on past the frame, a drawing does not
    for x = -2400, 2400, 40 do d[#d + 1] = ('%s %d %d'):format(#d == 0 and 'M' or 'L', x, 80 * i + 60 + 220 * (noise(x / 330 + i * 17) - 0.5)) end
    s:path(table.concat(d, ' ') .. ' L 2400 2400 L -2400 2400 Z', {fill = mf.mix(mf.color('accent2'), '#10233f', (i - 1) / 4), strokeWidth = 0,
      z = 400 - i * 110, at = i * 0.06, enter = 'up', shadow = 0.35})
  end
end)
```

## Letters that play the notes

Each letter belongs to a note of the tune. It jumps when that note plays, in another ink, and leaves a trail.

```lua
mf.scene({name = 'notes', bars = 2, color = 'ink', transition = {'blinds', angle = 20}}, function(s)
  s:hero('Tidepool', {size = 340, color = 'panel', enter = 'none', check = {'off-frame'}, effects = {{type = 'trail', count = 6, gap = 0.035, fade = 0.35}}, parts = function(p, u)
    local ago = 9
    for i, n in ipairs(mf.notes('marimba')) do
      if n.time > t then break end
      if i % p.count + 1 == p.index then ago = t - n.time end
    end
    local hit = exp(-5 * ago)
    local come = mf.spring((u - p.index * 0.04) / 0.6, 0.3)
    return {y = 700 * (1 - come) - 150 * hit, turn = 10 * hit * (p.index % 2 * 2 - 1), color = mf.mix(mf.color('panel'), mf.color('accent'), clamp(hit * 1.6))}
  end})
end)
```
