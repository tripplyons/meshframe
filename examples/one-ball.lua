-- One ball. It starts flat, as a circle among words, columns and dots, then the sun over a lake. Then the picture gets depth, and it is water that
-- falls into silk, breaks a word, carves marble and turns to glass. Every scene shows the line that does it.
--
--   meshframe-cli build examples/one-ball.lua
--   meshframe-cli --project examples/one-ball.mfproj export one-ball.mp4 wait=true lufs=-14 motionBlur=8

local stock = mf.param('stock', 'original', {
  choices = {'original', '35mm', 'vintage', 'warm-print', 'cool-print', 'super16'},
  about = 'Film look for the Afterglow scene',
})
local RED, YELLOW, BLUE, PINK, SKY, INK, WHITE = '#f23b22', '#ffc42e', '#2257e6', '#ffa9c3', '#a5d5ea', '#14203a', '#f2f3ef'
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('studio', {bg = WHITE, ink = INK, accent = RED, accent2 = YELLOW, accent3 = SKY, panel = WHITE, heading = 'Futura ExtraBold, sans', font = 'Futura Medium, sans', mono = 'Menlo Bold, monospace'})
mf.texture('grain', {strength = 0.22, shadow = 0.25})
mf.music{style = 'upbeat', bpm = 120, key = 'D major', sections = {
  {'intro', 2}, {'build', 2}, {'drop', 4}, {'break', 3}, {'build', 2, rest = 1}, {'drop', 8}, {'break', 4, rest = 1}, {'drop', 8}, {'outro', 3}}}

local FONT = 'Futura ExtraBold'
local SUN = {{kind = 'sun', from = {-3, 5, 4}, strength = 1.4, soft = 0.12}}
local function ease(k, x) return mf.ease(k, clamp(x, 0, 1)) end
-- A circle that is pressed or stretched.
local function oval(g, x, y, a, b, color)
  local points = {}
  for i = 0, 63 do local q = i / 32 * pi points[2 * i + 1], points[2 * i + 2] = x + a * cos(q), y + b * sin(q) end
  g:poly(points, color)
end
-- The line of the script that makes what is seen, and the word for it.
local function line(s, code, o)
  o = o or {}
  s:mono(code, {x = -860, y = 462, size = 36, align = 'left', color = o.color or 'ink', at = o.at or 0.1, enter = 'fade'})
end
local function word(s, str, o)
  o = o or {}
  s:hero(str, {x = o.x or -860, y = o.y or -300, size = o.size or 330, align = 'left', color = o.color or 'ink', at = o.at or 0, fit = false, enter = {'mask', by = 'letter', time = 0.45}})
end

-- 1. A line of code, a ring, a circle, which jumps.
mf.scene({name = 'draw', bars = 2, color = 'bg', camera = false}, function(s)
  s:hero('meshframe', {x = -868, y = -400, size = 150, align = 'left', color = 'ink', enter = 'none'})
  s:mono("g:circle(x, y, 234, 'accent')", {x = -860, y = 0, size = 52, align = 'left', color = 'ink', enter = {'type', time = 1.1}})
  s:sfx('typing', 0.05, {gain = -8})
  s:draw(function(g, u)
    local k = ease('ease-in-out-cubic', (u - 1.1) / 0.85)
    if k > 0 and u < 2.1 then g:ring(g.cx + 440, g.cy, 234, 9, 'accent', -90, -90 + 360 * k) end
    if u >= 2 then
      local r = 234 * (0.7 + 0.3 * mf.spring((u - 2) / 0.5, 0.5))
      local down, up = ease('ease-in-out-cubic', (u - 3.05) / 0.35), ease('ease-out-cubic', (u - 3.4) / 0.12)
      local flat = 1 - 0.32 * down + 0.5 * up             -- it ducks, and stretches as it leaves
      local y = g.cy + 234 * 0.32 * down * (1 - up) - 1200 * ease('ease-in', (u - 3.42) / 0.4)
      oval(g, g.cx + 440, y, r / sqrt(flat), r * flat, 'accent')
    end
  end)
  s:sfx('pop', 2)
  s:sfx('swish', 3.4)
end)

-- 2. Follow the bouncing ball: the same word in eight languages.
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

-- 3. Columns grow as it lands on them.
mf.scene({name = 'chart', bars = 2, color = SKY, transition = {'push', dir = 'up'}, camera = false}, function(s)
  local HIGH = {150, 260, 215, 370, 300, 480, 420, 640}
  local COLORS = {INK, BLUE, WHITE, YELLOW}
  local BASE, STEP, WIDE = 900, 208, 168
  local function top(i, u)
    local a = u - (i - 1) * 0.5
    if a < 0 then return BASE - 24 end
    return BASE - HIGH[i] * mf.spring(a / 0.5, 0.45) - 24 * exp(-9 * a)
  end
  s:draw(function(g, u)
    for i = 1, 8 do
      local x, y = g.cx + (i - 4.5) * STEP, top(i, u)
      g:rrect(x - WIDE / 2, y, WIDE, BASE - y, 18, COLORS[(i - 1) % 4 + 1])
      local a = u - (i - 1) * 0.5
      if a > 0 then g:text(tostring(floor(HIGH[i] / 6.4 * clamp(a / 0.35, 0, 1) + 0.5)), x, y + 20, 64, (i - 1) % 4 < 2 and WHITE or INK, {align = 'center', font = FONT}) end
    end
    local i = clamp(floor(u / 0.5), 0, 7)
    local k = u / 0.5 - i
    local a, b = i + 1, min(i + 2, 8)
    local ya, yb = top(a, u), b > a and BASE - 24 or -500
    local x = g.cx + (lerp(a, b, k) - 4.5) * STEP
    local y = lerp(ya, yb, k * k) - 4 * k * (1 - k) * 330
    local press = exp(-14 * k * 0.5) * 0.28
    local r = 66
    oval(g, x, y - r * (1 - press), r * (1 + press), r * (1 - press), RED)
  end)
  for i = 0, 7 do s:sfx('pop', i * 0.5, {gain = -7}) end
  line(s, "g:rrect(x, y, w, high(u), 18, color)")
end)

-- 4. 6,000 dots are the ball, and the kick blows them apart.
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

-- 5. Afterglow. The ball of dots opens onto a sunset for three bars.
do
  local width, height, water, duration = 1280, 720, 436, 6
  local sunX, sunY, radius = 846, 303, 119
  local wind = {octaves = 5, seed = 24, cycle = 2}

  -- The same silhouettes appear below the water, compressed vertically.
  local function ridge(g, line, color, mirror)
    local points = {}
    for i = 1, #line, 2 do
      local y = line[i+1]
      points[i], points[i+1] = line[i], mirror and water + (water-y)*0.8 or y
    end
    points[#points+1], points[#points+2] = width, water
    points[#points+1], points[#points+2] = 0, water
    g:poly(points, color)
  end

  local function coast(g, mirror)
    ridge(g, {0,202, 146,272, 260,261, 390,318, 442,310, 609,373, 708,350, 771,385,
      850,409, 999,351, 1080,358, 1280,268}, '#c66469', mirror)
    ridge(g, {0,248, 147,290, 212,285, 324,346, 473,341, 582,396, 746,421, 824,436,
      867,436, 974,406, 1040,374, 1127,356, 1192,312, 1280,286}, '#824969', mirror)
    ridge(g, {0,310, 88,300, 167,331, 219,325, 389,395, 516,415, 568,436,
      992,436, 1128,397, 1189,390, 1280,339}, '#422e53', mirror)
    ridge(g, {0,343, 113,369, 187,403, 297,420, 384,436, 1104,436, 1237,420, 1280,404},
      '#201e3e', mirror)
  end

  local function sailboat(g, x, y)
    g:poly({x-52,y-8, x+54,y-8, x+35,y+4, x-39,y+4}, '#141832')
    g:line(x,y-112, x,y-6, 3, '#211833')
    g:poly({x-4,y-108, x-54,y-19, x-4,y-12}, '#271b39')
    g:poly({x+5,y-94, x+45,y-22, x+5,y-13}, '#ffcb88')
    g:poly({x,y-112, x-23,y-108, x,y-102}, '#fa5b44')
  end

  local function lake(g, seconds)
    local phase = seconds / duration
    local angle = phase * 2 * math.pi
    local evolution = phase * wind.cycle
    g:gradient('#271f54', '#f87d62', 90, 0, 0, width, 325)
    g:gradient('#f87d62', '#ffc777', 90, 0, 325, width, water-325)
    g:glow(sunX, sunY, 448, '#ff783888')
    g:circle(sunX, sunY, radius, '#fff4b4')

    -- Map the noise to a translucent ink so the sun still shines through.
    g:at(0, 0, {opacity = 0.22}, function()
      g:effects({
        {type = 'fractal_noise', scaleX = 350, scaleY = 40, octaves = wind.octaves,
         evolution = evolution, cycle = wind.cycle, seed = wind.seed},
        {type = 'levels', inputBlack = 0.18, inputWhite = 0.75},
        {type = 'gradient_map', dark = '#512451', mid = '#f77761', light = '#fff1a6'},
      }, function() g:rect(0, 0, width, water, '#ffffff') end)
    end)
    coast(g, false)
    for i, bird in ipairs({{340, 179, 16}, {298, 205, 10}, {395, 157, 12}}) do
      -- Sample the cloud field at each bird's home position for a shared updraft.
      local lift = mf.fbm(bird[1]/350, bird[2]/40, evolution, wind)
      local x, y, r = bird[1] + 9*math.sin(angle), bird[2] + 26*(0.5-lift), bird[3]
      local tip = y - r*(0.32 + 0.36*math.sin(angle*4+i))
      g:poly({x-r,tip, x-r*0.38,y-3, x,y, x+r*0.38,y-3, x+r,tip,
              x+r*0.36,y, x,y+4, x-r*0.36,y}, '#331d40')
    end

    -- Confine the reflection to the lake, even when the glow crosses the shore.
    g:rect(0, water, width, height-water, '#201e3e')
    g:clip(0, water, width, height-water)
    g:effects({
      {type = 'turbulent_displace', scaleX = 92, scaleY = 7, dx = 126, dy = 13,
       evolution = phase*3, cycle = 3, seed = 42, ramp = 'y', rampStart = 0, rampEnd = 0.86},
    }, function()
      g:gradient('#fd9464', '#312148', 90, 0, water-16, width, height-water+16)
      g:glow(sunX, water+140, 275, '#ff872fa0')
      g:circle(sunX, water+(water-sunY)*0.8, radius, '#ffe18e')
      coast(g, true)
      for i = 1, 48 do
        local z = i/48
        local y = water + z*z*284
        local span = 46 + 146*z
        g:line(sunX-span, y, sunX+span, y, 1 + 6*z, '#a5425d95')
      end
    end)
    g:unclip()
    g:line(0, water, width, water, 2, '#ffbc73')
    local x, y = 552 + 5*math.sin(angle), 506 + 2*math.cos(angle*2)
    for i = 1, 10 do
      local dx = 10*math.sin(i*8 + angle*2)
      local half = (11-i)*(4 + math.sin(i*2 + angle))
      g:line(x+dx-half, y+i*6, x+dx+half, y+i*6, 4, '#311f44aa')
    end
    sailboat(g, x, y)
  end

  mf.scene({name = 'Afterglow', bars = 3, camera = false, transition = {'iris', x = 0, y = 0},
    look = stock == 'original' and {
      curves = {master = {{0, 0}, {0.22, 0.19}, {0.68, 0.75}, {1, 1}}},
      grain = {amount = 0.024, size = 1.2, speed = 0},
    } or {stock = stock, grain = {speed = 0}}}, function(s)
    s:draw(function(g, u)
      g:at(0, 0, {scale = g.w / width}, function() lake(g, u) end)
    end)
    s:rect{x = -548, y = 462, w = 688, h = 70, fill = '#211832dc', enter = 'none'}
    line(s, "mf.fbm(x, y, evolution, wind)", {color = '#fff4d7'})
  end)
end

-- 6. The same picture, seen through a lens so long that it is flat. Then the camera walks around it, and it never was.
mf.scene({name = 'depth', bars = 2, color = PINK, transition = {'iris', x = 309, y = -86}, camera = false}, function(s)
  local function k(u) return ease('ease-in-out-cubic', (u - 1.85) / 1.45) end
  local function fov(u) return lerp(3, 34, k(u)) end
  -- Flat colors, as printed, until there is light.
  local function own(c) return {color = c, strength = function(u) return 0.16 * (1 - k(u)) end} end
  local function pop(at) return function(u) return u > at and mf.spring((u - at) / 0.45, 0.4) or 0 end end
  -- As much depth as there is, 0 to 1.
  local function deep(full) return function(u) return lerp(0.012, full, k(u)) end end
  local function hop(at) return function(u) local a = u - at return a > 0 and a < 0.5 and 4 * a / 0.5 * (1 - a / 0.5) * 0.5 or 0 end end
  s:space({camera = {distance = function(u) return lerp(4.1, 4.35, k(u)) / tan(fov(u) * pi / 360) end, orbit = {function(u) return -34 * k(u) + 5 * max(0, u - 3.2) end, function(u) return 16 * k(u) end}, target = {function(u) return -0.75 * k(u) end, 1.5, 0}, fov = fov},
    light = 'soft', lights = {{kind = 'sun', from = {-3, 5, 4}, soft = 0.12, strength = function(u) return 1.1 * k(u) end}}, floor = {y = 0, color = INK, shadow = function(u) return 0.5 * k(u) end}}, function(v)
    for i, c in ipairs{'2', '3', 'D'} do
      local two, three = c == '2', c == '3'
      v:text(c, {font = FONT, size = 3.1, depth = deep(0.9), color = 'ink', side = RED, at = {i == 3 and -3.15 or -5.25, function(u) return 1.13 + hop(i == 3 and 1 or 0.5)(u) end, 0},
        turn = {function(u) local a = ease('ease-in-out-cubic', (u - 2.35) / 0.5) return two and -180 * a or three and 180 - 180 * a or 0 end, 0, 0},
        scale = function(u) local flip = u > 2.6 if two and flip or three and not flip then return 0 end return pop(i == 3 and 0.12 or 0)(u) end})
    end
    v:sphere{r = 1.15, material = 'plastic', color = RED, emission = own(RED), at = {-0.35, function(u) return 1.15 + hop(1)(u) + 9 * ease('ease-in-cubic', (u - 3.45) / 0.5) end, 0},
      scale = {pop(0.5), pop(0.5), function(u) return pop(0.5)(u) * lerp(0.01, 1, k(u)) end}}
    v:box{w = 2.2, h = 2.2, d = deep(2.2), at = {2.55, function(u) return 1.1 + hop(1.5)(u) end, 0}, color = BLUE, emission = own(BLUE), scale = pop(1)}
    v:cylinder{r = 1.35, top = 0, h = 2.3, at = {5.6, function(u) return 1.15 + hop(1.5)(u) end, 0}, color = YELLOW, emission = own(YELLOW), scale = {pop(1.5), pop(1.5), function(u) return pop(1.5)(u) * lerp(0.01, 1, k(u)) end}}
  end)
  for i = 0, 3 do s:sfx('pop', i * 0.5, {gain = -6}) end
  s:sfx('riser', 1.9, {gain = -6})
  s:sfx('swish', 3.45)
  s:mono('camera = {fov = 3}', {x = -860, y = 462, size = 36, align = 'left', color = 'ink', at = 0.1, hold = 1.7, enter = 'fade', exit = false})
  s:mono('camera = {fov = 34, orbit = {-34, 16}}', {x = -860, y = 462, size = 36, align = 'left', color = 'ink', at = 1.8, enter = 'none'})
end)

-- 7. The drop of the music: water falls into silk. Each feels the other, and the light goes through the one onto the other.
local silk = mf.physics({seconds = 3.2, floor = {y = 0}}, function(w)
  w:cloth{name = 'silk', w = 3.4, h = 3.4, detail = 100, at = {0, 1.9, 0}, turn = {-90, 0, 0}, pins = 'all', stiffness = 0.1, weight = 0.8,
    color = '#c4122f', roughness = 0.5, sheen = {strength = 0.25, color = '#ff5a5a'}, side = {color = '#a00f28', roughness = 0.5}}
  w:liquid{shape = 'ball', w = 1.15, h = 1.15, d = 1.15, at = {0, 3.3, 0}, velocity = {0, -2, 0}, detail = 42, viscosity = 0.15, cloth = 'silk', material = 'crystal', ior = 1.33, color = '#d8f0f4', tint = 0.4}
end)
-- Slow motion, and slowest as it hits, on beat 3.
local function falls(u) local a = max(0, u - 1) return 0.43 * min(u, 1) + 0.23 * a + 0.0175 * a * a end
mf.scene({name = 'silk', bars = 4, color = '#0d1115', camera = false}, function(s)
  s:space({traced = {samples = 64, bounces = 6}, camera = {distance = function(u) return lerp(6.4, 5.3, ease('ease-in-out', u / 8)) end, orbit = {function(u) return 22 + 5.5 * u end, function(u) return lerp(15, 27, ease('ease-in-out', u / 7)) end},
      target = {0, function(u) return lerp(1.95, 1.6, ease('ease-in-out', u / 2.5)) end, 0}, fov = 32, aperture = 0.08}, light = {'studio', strength = 0.35}, fog = {density = 0.09, from = 7, color = '#0d1115'},
    lights = {{at = {-3.5, 5, -3.5}, to = {0, 1.8, 0}, angle = 60, strength = 16, soft = 0.8, color = '#fff1dc'}, {at = {4, 4.5, 3}, to = {0, 1.8, 0}, angle = 60, strength = 9, soft = 0.8, color = '#cfe2ff'}}}, function(v)
    v:box{w = 90, h = 0.2, d = 90, at = {0, -0.1, 0}, color = '#2a3036', roughness = 0.35}
    v:box{w = 4, h = 3, d = 0.05, at = {-4.5, 6.5, -5}, turn = {0, 40, 0}, color = '#000000', emission = {color = '#fff4e4', strength = 3.5}}
    v:box{w = 1.2, h = 5, d = 0.05, at = {5.5, 5.2, -4}, turn = {0, -50, 0}, color = '#000000', emission = {color = '#dbe9ff', strength = 3.5}}
    v:physics(silk, {time = falls})
  end)
  s:sfx('boom', 1)
  s:sfx('splash', 1.05)
  s:mono("w:cloth{name = 'silk', pins = 'all'}", {x = -860, y = -470, size = 36, align = 'left', color = 'panel', at = 0.1, enter = 'fade'})
  s:mono("w:liquid{shape = 'ball', cloth = 'silk'}", {x = -860, y = -414, size = 36, align = 'left', color = 'panel', at = 0.5, enter = 'fade'})
end)

-- 8. It falls among its own letters.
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

-- 9. It goes through a word, and time nearly stops while it does.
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

-- 10. A new material on every beat.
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

-- 11. It carves a block; beside it a vase is turned and a knot is drawn.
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

-- 12. Glass, with light that is traced.
mf.scene({name = 'bend', bars = 2, color = '#a9c1f5', transition = {'glass', pattern = 'ribs'}, camera = false}, function(s)
  s:space({traced = {samples = 40, bounces = 5}, camera = {distance = 8, orbit = {function(u) return lerp(8, -8, u / 4) end, 4}, target = {0, 0, 0}, fov = 30}, light = 'studio', lights = SUN, floor = {y = -1.5, shadow = 0.4, color = INK}}, function(v)
    for i = -4, 4 do v:box{w = 1.1, h = 5, d = 0.12, at = {i * 2.2, 0, -4}, color = i % 2 == 0 and 'accent' or 'accent2'} end
    v:text('BEND', {font = FONT, size = 1.7, depth = 0.3, at = {0, 0, -2.4}, color = 'ink'})
    v:sphere{r = 0.95, material = 'crystal', dispersion = 0.5, at = {function(u) return mf.tween(u, {{0, -2.9}, {1.2, -0.8, 'ease-out-cubic'}, {3, 0.8}, {4, 1.7, 'ease-in'}}) end, 0, 1.3}}
  end)
  line(s, "v:sphere{material = 'crystal', dispersion = 0.5}")
end)

-- 13. The lamps are the only light, and each lights the others.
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

-- 14. It leaves one screen and enters the next.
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

-- 15. Seconds to export, before and after, measured on an M3 Max on 27 December 2026.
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

-- 16. The name, and the ball is its full stop.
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
