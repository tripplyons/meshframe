-- One ball. It is drawn, dropped, covered, sunk, turned to glass and lit, and every scene shows the line that does it.
-- Shows what spaces can do: physics, things that break, cloth, liquid, patterns, modelling, glass, traced light, screens.
--
--   meshframe-cli build examples/one-ball.lua
--   meshframe-cli --project examples/one-ball.mfproj export one-ball.mp4 wait=true lufs=-14 motionBlur=8

local RED, YELLOW, BLUE, PINK, SKY, INK, WHITE = '#f23b22', '#ffc42e', '#2257e6', '#ffa9c3', '#a5d5ea', '#14203a', '#f2f3ef'
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('studio', {bg = WHITE, ink = INK, accent = RED, accent2 = YELLOW, accent3 = SKY, panel = WHITE, heading = 'Futura ExtraBold, sans', font = 'Futura Medium, sans', mono = 'Menlo Bold, monospace'})
mf.texture('grain', {strength = 0.22, shadow = 0.25})
mf.music{style = 'upbeat', bpm = 120, key = 'D major', sections = {
  {'intro', 2}, {'build', 2, rest = 1}, {'drop', 4}, {'break', 2}, {'drop', 4}, {'break', 4, rest = 1}, {'drop', 8}, {'outro', 3}}}

local FONT = 'Futura ExtraBold'
local SUN = {{kind = 'sun', from = {-3, 5, 4}, strength = 1.4, soft = 0.12}}
local function ease(k, x) return mf.ease(k, clamp(x, 0, 1)) end
-- The line of the script that makes what is seen, and the word for it.
local function line(s, code, o)
  o = o or {}
  s:mono(code, {x = -860, y = 462, size = 36, align = 'left', color = o.color or 'ink', at = o.at or 0.1, enter = 'fade'})
end
local function word(s, str, o)
  o = o or {}
  s:hero(str, {x = o.x or -860, y = o.y or -300, size = o.size or 330, align = 'left', color = o.color or 'ink', at = o.at or 0, fit = false, enter = {'mask', by = 'letter', time = 0.45}})
end

-- 1. A line of code, a ring, a ball.
mf.scene({name = 'draw', bars = 2, color = 'bg', camera = false}, function(s)
  s:hero('meshframe', {x = -868, y = -400, size = 150, align = 'left', color = 'ink', enter = 'none'})
  s:mono("v:sphere{color = 'accent'}", {x = -860, y = 0, size = 52, align = 'left', color = 'ink', enter = {'type', time = 1.1}})
  s:sfx('typing', 0.05, {gain = -8})
  s:draw(function(g, u)
    local k = ease('ease-in-out-cubic', (u - 1.1) / 0.85)
    if k > 0 and u < 2.1 then g:ring(g.cx + 440, g.cy, 234, 9, 'accent', -90, -90 + 360 * k) end
  end)
  s:space({x = 440, camera = {distance = 8, orbit = {0, 5}, fov = 26}, light = 'studio', lights = SUN, floor = {y = -0.8, shadow = 0.45, color = 'ink'}}, function(v)
    v:sphere{r = 0.8, material = 'gloss', color = RED, scale = function(u) return u < 2 and 0 or 0.7 + 0.3 * mf.spring((u - 2) / 0.5, 0.5) end,
      at = {0, function(u) return 6 * ease('ease-in-cubic', (u - 3.45) / 0.5) end, 0}}
  end)
  s:sfx('pop', 2)
  s:sfx('swish', 3.45)
end)

-- 2. It falls among its own letters.
local drop = mf.physics({seconds = 4.4, bounce = 0.35}, function(w)
  w:text('DROP', {font = FONT, size = 2.3, depth = 0.6, bevel = 0.03, at = {0, 0.83, 0}, color = 'ink', side = 'accent', bounce = 0.2, density = 0.4})
  w:sphere{name = 'ball', r = 0.7, at = {-0.35, 5.2, 0.05}, velocity = {0.4, -7, 0}, density = 9, material = 'gloss', color = RED}
end)
mf.scene({name = 'drop', bars = 2, color = 'accent2', camera = false}, function(s)
  s:space({camera = {distance = function(u) return lerp(11.5, 9.6, ease('ease-out-cubic', u / 3.5)) end, orbit = {function(u) return lerp(-24, 12, ease('ease-in-out-cubic', u / 4)) end, 14}, target = {0.3, 1.1, 0}, fov = 28},
    light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.5, color = 'ink'}}, function(v)
    v:physics(drop)
    for _, c in ipairs(drop:hits(0.25)) do
      if c.b == 'floor' then
        v:torus{r = 0.5, thick = 0.02, at = {c.at[1], 0.01, c.at[3]}, shadow = false, color = 'accent', scale = function(u) local a = (u - c.time) / 0.5 return a > 0 and a < 1 and 0.3 + 3.5 * a or 0 end}
      end
    end
  end)
  for _, c in ipairs(drop:hits(0.12)) do s:sfx('knock', c.time, {gain = -16 + 14 * c.strength}) end
  line(s, "w:sphere{velocity = {0.4, -7, 0}, density = 9}")
end)

-- 3. The drop of the music: it goes through a word, and time nearly stops while it does.
local smash = mf.physics({seconds = 3, gravity = 7}, function(w)
  w:text('BREAK', {font = FONT, size = 2.5, depth = 0.55, at = {0, 0.9, 0}, color = 'accent2', friction = 1, each = function(i) return {breaks = {pieces = 26, inside = 'accent', push = 1.2, speed = 1}} end})
  w:sphere{name = 'ball', r = 0.6, at = {function(u) return -5.5 + 9 * u end, 1.15, function(u) return 0.12 * sin(u * 5) end}, turn = {0, 0, function(u) return -500 * u end}, material = 'gloss', color = RED}
end)
local function slow(u) return mf.tween(u, {{0, 0.2}, {0.5, 0.62}, {2.4, 1.15}, {3.1, 1.9}, {4.2, 2.6}}) end
mf.scene({name = 'break', bars = 2, color = BLUE, camera = false}, function(s)
  s:space({camera = {distance = function(u) return lerp(8.2, 9.6, u / 4) end, orbit = {function(u) return lerp(-34, 26, ease('ease-in-out-cubic', u / 4)) end, 9}, target = {0, 1.05, 0}, fov = 30},
    light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.5, color = INK}}, function(v) v:physics(smash, {time = slow}) end)
  s:sfx('impact', 0)
  s:sfx('crash', 0.05, {gain = -8})
  line(s, "w:text('BREAK', {breaks = {pieces = 26, inside = 'accent'}})", {color = 'panel'})
end)

-- 4. A new material on every beat.
local STUFF = {{'wood', '#c17a3a', PINK}, {'marble', '#eceae4', INK}, {'leather', '#8a3b1f', SKY}, {'brushed', '#c9ced6', RED}, {'fabric', BLUE, YELLOW}, {'ceramic', '#1b8f8a', '#ffe1c9'}, {'velvet', '#c2154a', '#f7a08c'}, {'gold', nil, INK}}
mf.scene({name = 'materials', bars = 2, color = PINK, camera = false}, function(s)
  local function now(u) return STUFF[clamp(floor(u / 0.5) + 1, 1, #STUFF)] end
  s:draw(function(g, u) g:clear(now(u)[3]) end)
  s:space({x = 400, camera = {distance = 5, orbit = {0, 8}, fov = 26}, light = 'studio', lights = SUN}, function(v)
    for i, m in ipairs(STUFF) do
      v:sphere{r = 1.05, material = m[1], color = m[2], turn = {12, function(u) return 60 * u end, 18},
        scale = function(u) local k = u - (i - 1) * 0.5 return k >= 0 and (k < 0.5 or i == #STUFF) and 0.88 + 0.12 * mf.spring(k / 0.35, 0.5) or 0 end}
    end
  end)
  for i, m in ipairs(STUFF) do
    local dark = m[3] == INK or m[3] == RED
    s:hero(m[1], {x = -860, y = -40, size = 215, align = 'left', color = dark and 'panel' or 'ink', at = (i - 1) * 0.5, hold = i < #STUFF and 0.5 or nil, enter = 'none', exit = false, fit = false})
    s:sfx('tick', (i - 1) * 0.5, {gain = -10})
  end
end)

-- 5. A sheet falls over it, and goes back up: the simulation runs backwards.
local cover = mf.physics({seconds = 3}, function(w)
  w:sphere{name = 'ball', fixed = true, r = 0.95, at = {0, 0.95, 0}, material = 'gloss', color = RED}
  w:cloth{w = 4.2, h = 4.2, detail = 64, at = {0, 2.55, 0}, turn = {-90, 0, 0}, pins = 'all', release = 0.3, stiffness = 0.15, friction = 0.5, side = 'panel', screen = {w = 1200, h = 1200, glow = false, draw = function(g)
    g:clear(WHITE)
    for i = 0, 4 do g:rect(i * 240, 0, 120, 1200, BLUE) end
  end}}
end)
mf.scene({name = 'drape', bars = 2, color = PINK, transition = {'push', dir = 'down'}, camera = false}, function(s)
  word(s, 'Drape')
  s:space({x = 400, y = 60, camera = {distance = 9.6, orbit = {function(u) return 20 + 9 * u end, 20}, target = {0, 0.9, 0}, fov = 28}, light = 'soft', lights = SUN, floor = {y = 0, shadow = 0.45, color = '#7a1f45'}}, function(v)
    v:physics(cover, {time = function(u) return mf.tween(u, {{0, 0.25}, {1.7, 1.95}, {2.75, 2.5}, {3.9, 0.35, 'ease-in-cubic'}}) end})
  end)
  s:sfx('whoosh', 0.25)
  s:sfx('reverse', 2.8, {gain = -4})
  line(s, "w:cloth{w = 4.2, h = 4.2, pins = 'all', release = 0.3}")
end)

-- 6. And into the water.
local pool = mf.physics({seconds = 4.6}, function(w)
  w:liquid{w = 4.2, h = 0.9, d = 2.6, at = {0, 0.45, 0}, tank = {w = 4.2, d = 2.6}, detail = 40, material = 'gloss', color = BLUE}
  for i, x in ipairs{-0.9, 0.9, 0} do      -- once a bar's half, each from out of the picture
    w:sphere{name = 'ball ' .. i, r = 0.36 + 0.04 * i, at = {x, 4.4, 0}, hold = 0.1 + (i - 1), velocity = {0, -2.5, 0}, density = 0.45, material = 'gloss', color = RED}
  end
end)
mf.scene({name = 'splash', bars = 2, color = 'accent3', transition = {'liquid', color = BLUE}, camera = false}, function(s)
  word(s, 'Splash')
  s:space({x = 270, camera = {distance = function(u) return lerp(10.6, 9.4, ease('ease-out-cubic', u / 3)) end, orbit = {function(u) return -28 + 11 * u end, 12}, target = {0, 1.1, 0}, fov = 30}, light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.4, color = INK}}, function(v) v:physics(pool) end)
  for i = 0, 2 do s:sfx('boom', 0.6 + i, {gain = -5}) end
  line(s, "w:liquid{w = 4.2, h = 0.9, d = 2.6, detail = 40}")
end)

-- 7. It carves a block; beside it a vase is turned and a knot is drawn.
mf.scene({name = 'shape', bars = 2, color = WHITE, transition = {'push', dir = 'left'}, camera = false}, function(s)
  word(s, 'Shape')
  local function bx(u) return mf.tween(u, {{0, -3}, {1, -0.62, 'ease-out-cubic'}, {1.5, -0.62}, {2, 0.55, 'ease-in-out-cubic'}, {4, 0.55}}) end
  local function by(u) return mf.tween(u, {{0, 2.6}, {1, 1.45, 'ease-out-cubic'}, {1.5, 1.45}, {2, 1.5, 'ease-in-out-cubic'}, {2.5, 1.5}, {3.2, 2.7, 'ease-out-expo'}, {4, 2.75}}) end
  s:space({x = 160, y = 90, camera = {distance = 10.5, orbit = {function(u) return lerp(18, -14, ease('ease-in-out-cubic', u / 4)) end, 13}, target = {0, 1.0, 0}, fov = 30}, light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.45, color = INK}}, function(v)
    v:solid{detail = 96, material = 'marble', color = '#e9e5da', at = {0, 0.85, 0}, parts = {
      {'box', w = 1.9, h = 1.7, d = 1.7, bevel = 0.05},
      {'sphere', r = 0.58, op = 'cut', at = {function(u) return min(bx(u), -0.62) end, function(u) return u > 0.4 and 0.6 or 5 end, 0.62}},
      {'capsule', r = 0.58, h = 1.8, turn = {0, 0, 90}, op = 'cut', at = {function(u) return min(bx(u), 0.55) - 0.64 end, function(u) return u > 1.5 and 0.62 or 5 end, 0.62}}}}
    v:sphere{r = 0.56, material = 'gloss', color = RED, at = {bx, by, 0.62}}
    v:lathe{smooth = true, material = 'wood', color = '#c17a3a', at = {3.0, 0, 0}, turn = {0, function(u) return 160 * u end, 0}, angle = function(u) return max(4, 360 * ease('ease-in-out-cubic', (u - 0.4) / 1.6)) end,
      points = {{0, 0, sharp = true}, {0.5, 0, sharp = true}, {0.78, 0.7}, {0.3, 1.65}, {0.46, 2.1, sharp = true}, {0.4, 2.1, sharp = true}, {0.24, 1.65}, {0.68, 0.7}, {0, 0.1}}}
    local knot = {}
    for i = 0, 47 do local a = i / 48 * 2 * pi; knot[#knot + 1] = {0.34 * (sin(a) + 2 * sin(2 * a)), 0.34 * (cos(a) - 2 * cos(2 * a)), 0.34 * -sin(3 * a)} end
    v:tube{points = knot, closed = true, smooth = true, r = 0.17, caps = 'round', material = 'gold', at = {-3.0, 1.15, 0}, turn = {0, function(u) return 40 * u end, 0}, stop = function(u) return max(0.01, ease('ease-in-out-cubic', (u - 0.9) / 1.8)) end}
  end)
  line(s, "v:solid{parts = {{'box'}, {'sphere', op = 'cut', at = ball}}}")
end)

-- 8. Glass, with light that is traced.
mf.scene({name = 'bend', bars = 2, color = '#a9c1f5', transition = {'glass', pattern = 'ribs'}, camera = false}, function(s)
  s:space({traced = {samples = 40, bounces = 5}, camera = {distance = 8, orbit = {function(u) return lerp(8, -8, u / 4) end, 4}, target = {0, 0, 0}, fov = 30}, light = 'studio', lights = SUN, floor = {y = -1.5, shadow = 0.4, color = INK}}, function(v)
    for i = -4, 4 do v:box{w = 1.1, h = 5, d = 0.12, at = {i * 2.2, 0, -4}, color = i % 2 == 0 and 'accent' or 'accent2'} end
    v:text('BEND', {font = FONT, size = 1.7, depth = 0.3, at = {0, 0, -2.4}, color = 'ink'})
    v:sphere{r = 0.95, material = 'crystal', dispersion = 0.5, at = {function(u) return mf.tween(u, {{0, -2.9}, {1.2, -0.8, 'ease-out-cubic'}, {3, 0.8}, {4, 1.7, 'ease-in'}}) end, 0, 1.3}}
  end)
  line(s, "v:sphere{material = 'crystal', dispersion = 0.5}")
end)

-- 9. The lamps are the only light, and each lights the others.
mf.scene({name = 'glow', bars = 2, color = '#0c1326', camera = false}, function(s)
  s:space({traced = {samples = 48, bounces = 5}, camera = {distance = 9, orbit = {function(u) return lerp(-20, 14, ease('ease-in-out-cubic', u / 4)) end, 12}, target = {0, 0.95, 0}, fov = 30}, light = {'night', strength = 0.12}}, function(v)
    v:box{w = 60, h = 0.2, d = 40, at = {0, -0.1, -8}, color = '#1a2440', roughness = 0.22}
    for i, c in ipairs{{'G', -2.45, YELLOW}, {'L', -1.05, PINK}, {'O', 0.35, RED}, {'W', 2.3, SKY}} do
      v:text(c[1], {font = FONT, size = 2.1, depth = 0.25, at = {c[2], 0.8, -0.7}, color = c[3], emission = {color = c[3], strength = function(u) return u > (i - 1) * 0.5 and 1.6 + 0.8 * mf.pulse(t) or 0.02 end}})
    end
    v:sphere{r = 0.55, material = 'chrome', at = {function(u) return lerp(-3.2, 2.9, ease('ease-in-out-cubic', u / 3.9)) end, 0.55, 1.1}}
  end)
  for i = 0, 3 do s:sfx('click', i * 0.5, {gain = -4}) end
  line(s, "s:space({traced = true}, ...)", {color = 'panel'})
end)

-- 10. Flat again: 6,000 dots are the ball, and the kick blows them apart.
mf.scene({name = 'dots', bars = 2, color = RED, transition = {'iris', x = 280, y = 40}, camera = false}, function(s)
  s:draw(function(g, u)
    local out = u < 1.5 and 0 or mf.tween(u, {{1.5, 0}, {2.3, 1, 'ease-out-expo'}, {3, 1}, {3.9, 0, 'ease-in-out-expo'}})
    local kick = mf.hit('kick', g.t, 0.3)
    for i = 1, 6000 do
      local a, r = i * 2.399963, sqrt(i / 6000)
      local x, y = r * cos(a + u * 0.4), r * sin(a + u * 0.4)
      local col, row = (i - 1) % 100, floor((i - 1) / 100)
      local gx, gy = 10 + col * 19.2, 9 + row * 18
      local wave = 0.5 + 0.5 * sin(col / 9 + row / 6 - u * 5)
      local size = lerp(3.3 + 1.6 * kick * (1 - r), 2 + 6 * wave, out)
      local px, py = lerp(g.cx + 420 * x * (1 + 0.1 * kick), gx, out), lerp(g.cy + 420 * y * (1 + 0.1 * kick), gy, out)
      g:circle(px, py, size, (row % 12 < 6) and WHITE or YELLOW)
    end
  end)
  s:rect{x = -330, y = 462, w = 1110, h = 70, fill = 'ink', enter = 'none'}
  line(s, "for i = 1, 6000 do g:circle(x, y, r, color) end", {color = 'panel'})
end)

-- 11. Follow the bouncing ball: the same word in eight languages.
local WORDS = {{'ball', 'pelota', 'мяч', 'كرة'}, {'球', 'गेंद', '공', 'ボール'}}
mf.scene({name = 'say', bars = 2, color = 'panel', transition = {'blinds', angle = 20}, camera = false}, function(s)
  local SAY = {size = 170, weight = 800, font = 'Futura ExtraBold, sans'}
  -- Even gaps between the words, whatever their widths.
  local X = {}
  for row = 1, 2 do
    local wide, sum = {}, 0
    for i, w in ipairs(WORDS[row]) do wide[i] = measure(w, SAY).width sum = sum + wide[i] end
    local x = -860
    X[row] = {}
    for i = 1, 4 do X[row][i] = x + wide[i] / 2 x = x + wide[i] + (1720 - sum) / 3 end
  end
  for row = 1, 2 do
    for i, w in ipairs(WORDS[row]) do
      local at = (row - 1) * 2 + (i - 1) * 0.5
      s:text(w, {x = X[row][i], size = 170, weight = 800, font = 'Futura ExtraBold, sans', at = (row - 1) * 2, hold = row == 1 and 2 or nil, enter = 'none', exit = false, pivot = {0, 100},
        y = function() local a = t - s.start - at return 150 + (a > 0 and 60 * exp(-7 * a) * cos(a * 22) or 0) end, color = function() return t - s.start >= at and mf.color(BLUE) or mf.color(INK) end})
      s:sfx('pop', at, {gain = -9})
    end
  end
  s:draw(function(g, u)
    local n = clamp(floor(u / 0.5), 0, 7)
    local k = clamp(u / 0.5 - n, 0, 1)
    local a, b = X[n < 4 and 1 or 2][n % 4 + 1], n < 7 and X[n < 3 and 1 or 2][(n + 1) % 4 + 1] or 1300
    local x, y = g.cx + lerp(a, b, k), g.cy - 30 - 1500 * k * (1 - k) * (b < a and 1.15 or 1)
    g:shade{x = x, y = y, r = 74, color = RED, color2 = '#b81d0a', angle = 60, shadow = 0.25}
  end)
  line(s, "s:text('كرة')  s:text('गेंद')  s:text('球')")
end)

-- 12. It leaves one screen and enters the next.
local CODE = {"v:laptop{screen = function(g, u)", "  g:text(line, 90, y, 58, INK)", "  g:shade{x = x, y = y, r = 90}", "end}", "v:phone{screen = same}"}
mf.scene({name = 'screens', bars = 2, color = BLUE, transition = 'push', camera = false}, function(s)
  -- Four hops over the laptop, then four on the phone, twice as many as beats.
  s:space({x = 40, camera = {distance = 7.4, orbit = {function(u) return lerp(-14, 10, ease('ease-in-out-cubic', u / 4)) end, 8}, target = {0, 0.95, 0}, fov = 28}, light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.5, color = INK}}, function(v)
    v:laptop{at = {-0.95, 0, 0}, turn = {0, 14, 0}, open = function(u) return lerp(20, 106, ease('ease-out-expo', u / 0.9)) end, screen = function(g, u)
      g:clear(YELLOW)
      local n = clamp(floor(u / 0.5), 0, 4)
      for i, c in ipairs(CODE) do
        if i == n + 1 and u < 2.5 then g:rect(0, 150 + i * 118, g.w, 104, mf.alpha(WHITE, 0.75)) end
        g:text(c, 90, 168 + i * 118, 58, INK, {font = 'Menlo Bold'})
      end
      local k = u / 0.5 - n
      if u < 2.5 then g:shade{x = 1230 + 170 * k * (n == 4 and 2 or 0), y = 200 + (n + 1) * 118 - 90 * (1 - k) * k * 4 + 118 * k * (n < 4 and 1 or 0), r = 62, color = RED, color2 = '#b81d0a', angle = 60, shadow = 0.3} end
    end}
    v:phone{at = {1.75, 1.02, 0.7}, turn = {0, -16, 0}, screen = function(g, u)
      g:clear(PINK)
      for i = 0, 8 do
        local ago = u - 2.5 - i * 0.5
        if ago > 0 then g:ring(g.w / 2, 650, 700 * ago, 26 * exp(-1.5 * ago), mf.alpha(WHITE, clamp(1.4 - ago))) end
      end
      g:text('ball', 30, 90, 150, INK, {font = FONT})
      local k = (u % 0.5) / 0.5
      if u > 2.2 then g:shade{x = lerp(-90, 195, ease('ease-out-cubic', (u - 2.2) / 0.3)), y = 600 - 300 * 4 * k * (1 - k), r = 66, color = RED, color2 = '#b81d0a', angle = 60, shadow = 0.3} end
    end}
  end)
  for i = 0, 7 do s:sfx('tick', i * 0.5, {gain = -12}) end
  line(s, "v:laptop{screen = draw}  v:phone{screen = draw}", {color = 'panel'})
end)

-- 13. Seconds to export, before and after, measured on an M3 Max on 27 December 2026.
local TIMES = {{'3D', 1.39, 0.17}, {'3D, lens, blur', 4.93, 1.39}, {'dots, blur', 5.64, 0.66}}
mf.scene({name = 'fast', bars = 2, color = YELLOW, transition = {'push', dir = 'up'}, camera = false}, function(s)
  local function high(i, u) local a = i * 1.0; return lerp(TIMES[i][2], TIMES[i][3], ease('ease-out-expo', (u - a) / 0.45)) * 0.46 end
  local X, BASE = {-0.75, 1.5, 3.75}, 1.15        -- where the plinths stand, and how high they are
  local function ball(u)
    local i = clamp(floor(u), 0, 3)
    local k = clamp(u - i, 0, 1)
    if i == 0 then return X[1], high(1, u) + 0.45 + 5 * (1 - k * k) end
    if i == 3 then return X[3], high(3, u) + 0.45 end
    local a, b = high(i, u), high(i + 1, u)
    if k < 0.45 then return X[i], a + 0.45 end
    local q = (k - 0.45) / 0.55
    return lerp(X[i], X[i + 1], q), lerp(a, b, q) + 0.45 + 4 * q * (1 - q) * 1.6
  end
  s:hero('Export,\nin seconds', {x = -860, y = -290, size = 170, align = 'left', color = 'ink', lineHeight = 0.9, enter = {'mask', by = 'letter', time = 0.45}})
  s:space({camera = {distance = 11.5, orbit = {-10, 10}, target = {0.4, 1.75, 0}, fov = 30}, light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.45, color = INK}}, function(v)
    for i, r in ipairs(TIMES) do
      v:box{w = 1.9, h = BASE, d = 1.5, bevel = 0.04, at = {X[i], BASE / 2, 0}, color = WHITE}
      v:box{w = 1.5, d = 1.2, bevel = 0.04, h = function(u) return high(i, u) end, at = {X[i], function(u) return BASE + high(i, u) / 2 end, 0}, material = 'gloss', color = function(u) return mf.mix(mf.color(INK), mf.color(BLUE), ease('ease-out-cubic', (u - i) / 0.4)) end}
      v:text(('%.1f s'):format(r[2]), {font = FONT, size = 0.56, depth = 0.08, at = {X[i], 0.74, 0.78}, color = INK, scale = function(u) return u < i and 1 or 0 end})
      v:text(('%.1f s'):format(r[3]), {font = FONT, size = 0.56, depth = 0.08, at = {X[i], 0.74, 0.78}, color = RED, scale = function(u) return u < i and 0 or mf.spring((u - i) / 0.4, 0.4) end})
      v:text(r[1], {font = FONT, size = 0.26, depth = 0.05, at = {X[i], 0.27, 0.78}, color = INK})
    end
    v:sphere{r = 0.45, material = 'gloss', color = RED, at = {function(u) return (ball(u)) end, function(u) local _, y = ball(u) return BASE + y end, 0}}
  end)
  for i, r in ipairs(TIMES) do s:sfx('impact', i, {gain = -6}) end
  line(s, 'Short test clips on an M3 Max, before and now')
end)

-- 14. The name, and the ball is its full stop.
mf.scene({name = 'name', bars = 3, color = SKY, camera = false, check = {'still'}}, function(s)
  local NAME, SIZE = 'meshframe', 2.0
  -- Each letter where it stands in the word, in units.
  local function width(str) return measure(str, {size = 200, font = FONT}).width / 200 * SIZE end
  local wide = width(NAME)
  local function fall(u, i) return 5 * (1 - mf.spring((u - i * 0.09) / 0.7, 0.18)) end
  -- Three bounces to its place, the first landing on beat 3.
  local function height(u)
    if u < 1.5 then return 0.25 + 7 * (1 - clamp(u / 1.5, 0, 1) ^ 2) end
    local a = u - 1.5
    for _, b in ipairs{{0.5, 1.3}, {0.35, 0.6}, {0.2, 0.2}} do
      if a < b[1] then return 0.25 + b[2] * 4 * (a / b[1]) * (1 - a / b[1]) end
      a = a - b[1]
    end
    return 0.25
  end
  s:space({traced = {samples = 48}, y = -40, camera = {distance = 13.5, orbit = {function(u) return lerp(-22, -4, ease('ease-out-cubic', u / 2.6)) end, 8}, target = {0.15, 0.9, 0}, fov = 28}, light = 'studio', lights = SUN, floor = {y = 0, shadow = 0.5, color = INK}}, function(v)
    for i = 1, #NAME do
      v:text(NAME:sub(i, i), {font = FONT, size = SIZE, depth = 0.5, bevel = 0.025, color = '#e9eae6', side = INK,
        at = {-wide / 2 - 0.15 + width(NAME:sub(1, i)) - width(NAME:sub(i, i)) / 2, function(u) return 0.62 + fall(u, i) end, 0}})
    end
    v:sphere{r = 0.25, material = 'gloss', color = RED, at = {wide / 2 + 0.15, height, 0.1}}
  end)
  for i = 1, 9 do s:sfx('knock', 0.22 + i * 0.09, {gain = -12}) end
  s:sfx('knock', 1.5) s:sfx('knock', 2, {gain = -5}) s:sfx('knock', 2.35, {gain = -10})
  s:text('Video from one Lua file', {x = 0, y = 330, size = 64, color = 'ink', at = 2, enter = {'mask', by = 'word'}})
  s:text('Made with Opus 5.6', {x = 0, y = 430, size = 36, color = 'ink', at = 2.5, enter = 'fade'})
end)
