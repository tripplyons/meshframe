-- Things with depth: a buoy made of simple shapes, a phone with a living screen, and letters to walk around.
--
--   meshframe-cli build examples/space.lua
--   meshframe-cli --project examples/space.mfproj export space.mp4 wait=true lufs=-14 motionBlur=16

local SKY, DEEP, RED, FOAM, SUN = '#a9d3e6', '#0d2b45', '#ff4f2e', '#fbf7ee', '#ffc93c'
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('studio', {bg = SKY, ink = DEEP, accent = RED, accent2 = SUN, panel = FOAM, heading = 'Avenir Next Heavy, sans', font = 'Avenir Next, sans'})
mf.music{style = 'minimal', bpm = 120, key = 'D major', chords = 'I V vi IV'}


-- A buoy, 2.2 units tall. The sea rocks it, and its lamp flashes on every second beat.
local function buoy(v, o)
  v:group(o, function()
    v:group({turn = {function(u) return 4 * sin(u * 2.1) end, 0, function(u) return 6 * sin(u * 1.6 + 1) end}}, function()
      v:cylinder{r = 0.7, top = 0.86, h = 0.42, bevel = 0.09, at = {0, 0.21, 0}, color = 'accent', material = 'gloss'}
      v:cylinder{r = 0.87, h = 0.12, bevel = 0.05, at = {0, 0.46, 0}, color = 'panel'}
      v:cylinder{r = 0.62, top = 0.3, h = 0.95, bevel = 0.04, at = {0, 0.98, 0}, color = 'accent', material = 'gloss'}
      v:cylinder{r = 0.5, top = 0.41, h = 0.26, bevel = 0.02, at = {0, 1.02, 0}, color = 'panel'}
      v:cylinder{r = 0.38, h = 0.08, bevel = 0.03, at = {0, 1.48, 0}, color = 'ink'}
      v:capsule{r = 0.19, h = 0.44, at = {0, 1.75, 0}, color = 'accent2', emission = function() return 0.3 + 1.2 * mf.pulse(t, 2, 2) end}
      for i = 0, 3 do v:cylinder{r = 0.022, h = 0.5, at = {0.28 * cos(i * pi / 2 + 0.6), 1.74, 0.28 * sin(i * pi / 2 + 0.6)}, color = 'ink'} end
      v:cone{r = 0.4, h = 0.24, bevel = 0.02, at = {0, 2.1, 0}, color = 'ink'}
    end)
  end)
end
local SHADE = {shadow = 0.55, color = 'ink'}

mf.scene({name = 'buoy', bars = 2, color = 'bg', camera = false}, function(s)
  s:hero('High', {size = 290, x = -225, y = -40, align = 'right', color = 'panel', enter = {'mask', by = 'letter', time = 0.7}})
  s:hero('tide', {size = 290, x = 275, y = -40, align = 'left', color = 'panel', at = 0.2, enter = {'mask', by = 'letter', time = 0.7}})
  -- The space is as large as the frame, so its shadow lies on the scene behind it.
  s:space({camera = {distance = function(u) return lerp(9.5, 8, mf.ease('ease-out-cubic', u / 3)) end, orbit = {function(u) return -30 + 14 * u end, 16}, target = {0, 0.95, 0}, fov = 26},
    light = 'soft', lights = {{kind = 'sun', from = {-3, 5, 3}, strength = 1.6, soft = 0.1}}, floor = SHADE}, function(v)
    buoy(v, {at = {0, function(u) return 5 * (1 - mf.spring(u / 0.9, 0.35)) end, 0}})
  end)
end)

-- What the phone shows: the tide of a day, with the water behind it.
local function tide_app(g, u)
  local high = lerp(0.35, 0.62, 0.5 - 0.5 * cos(u * 0.9))
  g:rect(0, 0, g.w, g.h, 'panel')
  local top = g.h * (1 - high)
  for i = 1, 2 do
    local points = {}
    for x = 0, g.w + 10, 10 do points[#points + 1] = x; points[#points + 1] = top + 26 * i - 26 + 11 * sin(x / 52 + u * (3 - i) + i * 2) end
    for _, n in ipairs{g.w + 10, g.h, 0, g.h} do points[#points + 1] = n end
    g:poly(points, i == 1 and '#6db7d6' or 'ink')
  end
  g:text('Kilkee pier', 34, 104, 25, 'ink', {align = 'left', weight = 600})
  g:text(('%.1f m'):format(1 + 6 * high), 30, 176, 84, 'accent', {align = 'left', weight = 900})
  g:text(high > 0.5 and 'High at 14:20' or 'Rising until 14:20', 34, g.h - 74, 27, 'panel', {align = 'left', weight = 600})
end

mf.scene({name = 'phone', bars = 2, color = 'accent2', transition = 'push', camera = false}, function(s)
  s:stack({{'title', 'The sea,\nto the minute.', size = 150, lineHeight = 0.85}, {'body', 'Tide reads 214 buoys and tells you when to go.', size = 40, gap = 40}}, {x = -840, align = 'left', stagger = 0.2})
  s:space({x = 440, camera = {distance = 6.4, orbit = {0, 6}, fov = 26}, light = 'studio', lights = {{kind = 'sun', from = {-2, 4, 3}, strength = 1.2, soft = 0.12}},
    floor = {y = -1.2, shadow = 0.45, color = 'ink'}}, function(v)
    v:phone{screen = tide_app, turn = {-6, function(u) return lerp(-200, -28, mf.ease('ease-out-expo', u / 1.6)) + 9 * u end, 3}}
  end)
end)

mf.scene({name = 'name', bars = 2, color = 'accent', transition = 'push', camera = false}, function(s)
  -- The buoy is the I.
  s:space({camera = {distance = 11, orbit = {function(u) return lerp(38, -10, mf.ease('ease-out-cubic', u / 3.4)) end, 13}, target = {0, 0.85, 0}, fov = 28},
    light = 'soft', lights = {{kind = 'sun', from = {-3, 4, 4}, strength = 1.5, soft = 0.1}}, floor = SHADE}, function(v)
    for i, c in ipairs{{'T', -2.45}, {'D', 0.95}, {'E', 2.75}} do
      v:text(c[1], {size = 2.6, depth = 0.7, bevel = 0.05, at = {c[2], function(u) return 0.92 + 5 * (1 - mf.spring((u - i * 0.12) / 0.8, 0.2)) end, 0}, color = 'panel', side = 'accent2'})
    end
    buoy(v, {at = {-0.75, 0, 0}, scale = 0.9})
  end)
end)
