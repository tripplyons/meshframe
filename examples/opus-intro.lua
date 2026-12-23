-- An intro for Opus 5.6 + meshframe, written by Opus 5.6.
--
-- The idea: an opus is a composition, so the picture is the score. Every shape that moves follows a
-- note that the soundtrack plays at that moment, and "meshframe" has nine letters, so it is a mesh
-- of 3 x 3 frames. Flat inks with a print's grain, dots and lines, and one typeface.
--
-- meshframe-cli build examples/opus-intro.lua
-- meshframe-cli --project examples/opus-intro.mfproj export opus-intro.mp4 wait=true lufs=-14 peak=-1.5 motionBlur=16 crf=24

mf.project{width = 1920, height = 1080, fps = 30}
local WHITE, BLUSH, GREEN, ORANGE, SKY, INK = '#ffffff', '#ffc4da', '#0b4f3c', '#ff4b1f', '#a8d2ff', '#0d0d0d'
-- What each ink is shaded with.
local SHADE = {[WHITE] = '#d3d6da', [BLUSH] = '#ff86b3', [GREEN] = '#04271d', [ORANGE] = '#b81f04', [SKY] = '#5b9ff0', [INK] = '#4a4a4a'}
mf.theme('studio', {bg = WHITE, ink = INK, muted = '#6b6b6b', accent = ORANGE, accent2 = GREEN, accent3 = SKY, panel = BLUSH, heading = 'Helvetica Neue Bold, Arial Bold, sans'})
local CODE = 'Menlo Bold, mono'
-- How the shapes are printed. Every shape follows these, so this is the place to change the look.
local SHADOW = 0.3
local LIFT = {opacity = SHADOW, x = 14, y = 22, blur = 44}
mf.texture('grain', {strength = 0.32, size = 1.5})
mf.texture('dots', {size = 20, strength = 0.85})
mf.texture('lines', {size = 18, strength = 0.7})

-- The voices come in one at a time, and are on screen as they do.
local ALL = {'kick', 'upright', 'clapping', 'reeds', 'marimba', 'marimba_high', 'block', 'hat', 'shaker'}
local function band(...) local out = {...}; for _, l in ipairs(ALL) do out[#out + 1] = l end return out end
mf.music{style = 'minimal', bpm = 126, key = 'D dorian', chords = 'i VII VI VII', fade = 0.4, sections = {
  {'intro', 2, layers = {'marimba'}},
  {'verse', 2, layers = {'marimba', 'marimba_high', 'block'}},
  {'build', 1, layers = {'marimba', 'marimba_high', 'block', 'clapping', 'shaker', 'tremolo'}},
  {'solo', 1, layers = {'kick', {'upright', from = 2}}},
  {'solo', 1, layers = {'kick', 'upright', 'clapping'}},
  {'solo', 1, layers = {'kick', 'upright', 'clapping', 'reeds', 'tremolo'}},
  {'break', 1, layers = {'marimba', 'tremolo'}, rest = 0.5},
  {'drop', 2, layers = band('stab'), rest = 0.25},
  {'drop', 2, layers = band('stab', 'tune')},
  {'break', 2, layers = {'marimba', 'upright', 'block', 'shaker'}},
  {'build', 2, layers = {'marimba', 'marimba_high', 'upright', 'clapping', 'shaker', 'tremolo'}, rest = 0.5},
  -- One hit, an answer from the mallets, and then everybody.
  {'drop', 2, rest = 0.5, layers = {{'stab', at = {0, 2}}, {'fill', at = {1}}, {'tune', line = 2}, 'shaker', 'hat', 'reeds', {'marimba', from = 2}, {'marimba_high', from = 2},
    {'kick', from = 2}, {'upright', from = 2}, {'clapping', from = 2}, {'block', from = 2}}},
  {'end', 1, layers = {'stab'}},
}}
mf.sound(false)

---------------------------------------------------------------- shapes

local function settle(ago, length) return mf.ease('ease-out-expo', ago / (length or 0.35)) end
-- The texture that shapes are shaded with, the height of the frame they are in, and whether the
-- texture should stand out.
local skin, tall, bold = 'grain', 1080, false
local function shaded(g, color, o)
  o.color, o.color2 = color, SHADE[color]
  o.angle, o.start, o.stop = o.angle or 55, o.start or 0.15, o.stop or 1.15
  o.texture = skin
  if skin ~= 'grain' then o.size = max(5, tall / 54) end
  if bold then o.start, o.stop, o.strength = 0.05, 1.05, 1; o.size = skin == 'grain' and 2.2 or tall / 26 end
  -- Each lies a little above the paper.
  if o.shadow == nil then o.shadow = SHADOW end
  g:shade(o)
end
local function disc(g, x, y, r, color) shaded(g, color, {x = x, y = y, r = r}) end
-- Angles in turns, clockwise from the right.
local function slice(g, x, y, r, inner, from, to, color, shadow) shaded(g, color, {shadow = shadow, x = x, y = y, r = r, inner = inner, from = from * 360, to = to * 360}) end
local function box(g, x, y, w, h, color, turn) shaded(g, color, {x = x, y = y, w = w, h = h, turn = turn}) end

-- One picture for each voice. They fill a box of width w and height h around (x, y).
local VOICE = {}
function VOICE.kick(g, x, y, w, h, now, ink, second)
  local k = max(mf.hit('kick', now, 0.5), mf.hit('stab', now, 0.9))
  disc(g, x, y, h * (0.27 + 0.17 * k), ink)
  disc(g, x, y, h * 0.09, second)
end
function VOICE.upright(g, x, y, w, h, now, ink, second)
  -- A bow of rings that swings to where the note is, and is plucked by it.
  local ago, note, i = mf.last('upright', now)
  local before = mf.notes('upright')[max(1, i - 1)]
  local function turn(n) return n and (n.midi - 38) / 24 or 0 end
  local a = lerp(turn(before), turn(note), settle(ago, 0.4)) * 0.5 - 0.25
  local s = h * (0.2 + 0.018 * mf.hit('upright', now, 0.4))
  for k = 4, 1, -1 do slice(g, x, y + h * 0.36, s * k, s * (k - 1), a - 0.25, a + 0.25, k % 2 == 0 and ink or second, k < 4 and false or nil) end
end
function VOICE.clapping(g, x, y, w, h, now, ink, second)
  -- Two hands: halves of a disc that meet when the clap sounds, and part again.
  local ago, _, i = mf.last('clapping', now)
  local after = mf.notes('clapping')[i + 1]
  -- As far as there is time for before the next one.
  local reach = after and clamp((after.time - now + ago) / 0.36, 0.4, 1) or 1
  local open = min(mf.ease('ease-out-cubic', (ago - 0.06) / 0.14), after and clamp((after.time - now) / 0.05) or 1)
  local gap = h * 0.17 * reach * open - 0.5
  slice(g, x - gap, y, h * 0.4, 0, 0.25, 0.75, ink)
  slice(g, x + gap, y, h * 0.4, 0, -0.25, 0.25, second)
end
function VOICE.reeds(g, x, y, w, h, now, ink, second)
  -- Each breath widens the lines.
  local ago, note = mf.last('reeds', now)
  local v = note and note.gain * 7 * min(1, ago / 0.05) * clamp(1.6 - ago / 0.28) or 0
  for i = 0, 6 do box(g, x, y + (i - 3) * h / 7, w + 2, h * (0.03 + 0.085 * v), i % 3 == 1 and second or ink) end
end
function VOICE.marimba(g, x, y, w, h, now, ink, second)
  -- The last eight notes, at their pitches.
  local _, _, at = mf.last('marimba', now)
  local notes = mf.notes('marimba')
  local cell = w / 8
  for i = 0, 7 do
    local n = notes[at - (at - 1) % 8 + i]
    if n and n.time <= now then
      disc(g, x - w / 2 + (i + 0.5) * cell, y + h * 0.3 - (n.midi - 60) / 14 * h * 0.6, min(cell, h / 6) * 0.48 * settle(now - n.time, 0.25), n.midi % 12 == 2 and second or ink)
    end
  end
end
function VOICE.marimba_high(g, x, y, w, h, now, ink, second)
  local _, _, at = mf.last('marimba_high', now)
  local notes = mf.notes('marimba_high')
  for i = 0, 5 do
    local n = notes[at - (at - 1) % 6 + i]
    if n and n.time <= now then
      local high = (0.2 + (n.midi - 72) / 14 * 0.7) * h * settle(now - n.time, 0.25)
      box(g, x + (i - 2.5) * w / 6, y + h / 2 - high / 2, w / 6 + 1, high, i % 2 == 0 and ink or second)
    end
  end
end
function VOICE.block(g, x, y, w, h, now, ink, second)
  local ago, _, i = mf.last('block', now)
  local turn = 45 * (i - 1 + settle(ago, 0.2))
  box(g, x, y, h * 0.58, h * 0.58, ink, turn)
  box(g, x, y, h * 0.26, h * 0.26, second, -turn)
end
function VOICE.hat(g, x, y, w, h, now, ink, second)
  local _, _, i = mf.last('hat', now)
  for r = 0, 3 do for c = 0, 3 do
    local on = (r * 4 + c) == i % 16
    disc(g, x + (c - 1.5) * h * 0.21, y + (r - 1.5) * h * 0.21, h * (on and 0.1 or 0.045), on and second or ink)
  end end
end
function VOICE.shaker(g, x, y, w, h, now, ink, second)
  -- A quarter disc that steps to the next corner with each shake.
  local ago, _, i = mf.last('shaker', now)
  local corner = i % 4
  local sx, sy = (corner == 0 or corner == 3) and -1 or 1, corner < 2 and -1 or 1
  disc(g, x + sx * w / 2, y + sy * h / 2, h * (0.6 + 0.32 * settle(ago, 0.22)), ink)
  disc(g, x - sx * w / 2, y - sy * h / 2, h * 0.42, second)
end
-- Name, field, two inks, texture. They fill the mesh from the top left.
local CELLS = {
  {'kick', WHITE, ORANGE, INK, 'grain'}, {'marimba', GREEN, BLUSH, SKY, 'grain'}, {'clapping', SKY, GREEN, WHITE, 'dots'},
  {'reeds', ORANGE, BLUSH, WHITE, 'grain'}, {'upright', BLUSH, GREEN, ORANGE, 'grain'}, {'block', INK, WHITE, SKY, 'lines'},
  {'marimba_high', SKY, INK, ORANGE, 'dots'}, {'hat', WHITE, INK, ORANGE, 'grain'}, {'shaker', GREEN, WHITE, BLUSH, 'grain'},
}
-- A field with a shaded corner.
local function field(g, color, x, y, w, h, texture, angle)
  skin, tall = texture or 'grain', h
  shaded(g, color, {x = x, y = y, w = w, h = h, angle = angle or 35, start = 0.35, stop = 1.3, shadow = false})
end
-- One frame: a field and its voice, cut to its edges.
local function frame(g, cell, x, y, w, h, texture, part)
  local x1, y1, x2, y2 = floor(x - w / 2 + 0.5), floor(y - h / 2 + 0.5), floor(x + w / 2 + 0.5), floor(y + h / 2 + 0.5)
  g:clip(x1, y1, x2 - x1, (y2 - y1) * (part or 1))
  field(g, cell[2], x, y, w + 4, h + 4, texture or cell[5])
  VOICE[cell[1]](g, x, y, w, h, g.t, cell[3], cell[4])
  g:unclip()
end
-- The endless mesh, from above (cx, cy) in frames. The frame at (1, 1) is the kick. Any three by
-- three that line up hold all nine. Rows can slide, every other one the other way, and what leaves
-- on one side then comes in on the other, unless `wide` shows the frames beyond.
local function mesh(g, cx, cy, w, h, texture, slide, wide)
  slide = slide or 0
  for row = floor(cy - g.h / 2 / h), floor(cy + g.h / 2 / h) do
    local way = row % 2 == 0 and 1 or -1
    local x = cx + slide * way
    for col = floor(x - g.w / 2 / w), floor(x + g.w / 2 / w) do
      local k = (row % 3) * 3 + col % 3 + 5
      if wide then k = k + floor(row / 3) * 2 + floor((col - floor(slide + 0.5) * way) / 3) * 4 end
      frame(g, CELLS[k % 9 + 1], g.cx + (col + 0.5 - x) * w, g.cy + (row + 0.5 - cy) * h, w, h, texture)
    end
  end
end

---------------------------------------------------------------- scenes

local LEFT = -864
local function say(s, str, o)
  local e = {role = 'heading', align = 'left', x = LEFT, y = 420, size = 92, enter = 'none', fit = false, tracking = -3.5}
  for k, v in pairs(o or {}) do e[k] = v end
  return s:text(str, e)
end
-- A frame of the mesh with a letter in it.
local function letter_frame(s, i, at)
  local cell = mf.grid(3, 3, 640, 360)[i]
  local letter, c = ('meshframe'):sub(i, i), CELLS[i]
  s:draw(function(g) field(g, c[2], g.cx + cell[1], g.cy + cell[2], 640, 360, c[5]) end, {at = at})
  -- Letters with a stem reach higher, so they sit lower.
  s:hero(letter, {size = 340, x = cell[1], y = cell[2] - ((letter == 'h' or letter == 'f') and 4 or 28), at = at, color = c[3], shadow = {opacity = SHADOW, x = 5, y = 8, blur = 18}, enter = 'none', fit = false})
end

-- Every note of the first two bars leaves a disc where it was played, and the last one floods the frame.
mf.scene({name = 'first notes', bars = 2, camera = false}, function(s)
  local step = mf.beat(0.25)
  local function place(n)
    local i = floor(n.time / step + 0.5)
    return 96 + (i % 16 + 0.5) * 108, 250 + floor(i / 16) * 290 - (n.midi - 65) * 14
  end
  local last
  for _, n in ipairs(mf.notes('marimba')) do if n.time < s:beat(7.2) then local x, y = place(n); last = {x, y, n.time} end end
  s:draw(function(g, u)
    skin, tall = 'grain', 900
    for _, n in ipairs(mf.notes('marimba')) do
      if n.time > g.t or n.time >= mf.bar(2) then break end
      local x, y = place(n)
      -- Each lands large.
      disc(g, x, y, 53 * (1 + 2.4 * (1 - settle(g.t - n.time, 0.34))), n.midi % 12 == 2 and ORANGE or GREEN)
    end
  end)
  say(s, 'Opus 5.6 wrote this video.', {size = 132, tracking = -5, y = 292, enter = {'mask', by = 'word', time = 0.5}})
  say(s, 'And the music.', {size = 132, tracking = -5, y = 430, at = s:bar(1), color = GREEN, enter = {'mask', by = 'word', time = 0.4}})
  s:draw(function(g, u)
    skin, tall = 'grain', 1080
    disc(g, last[1], last[2], lerp(53, 2300, mf.ease('ease-in-expo', u / (s.duration - last[3]))), GREEN)
  end, {at = last[3]})
end)

-- Letters too big for the frame, one to a beat, each on another texture.
local letters = {{'O', GREEN, BLUSH, -240, 0, 'grain'}, {'p', ORANGE, WHITE, 170, -190, 'dots'}, {'u', SKY, GREEN, -170, -40, 'lines'}, {'s', INK, BLUSH, 220, -40, 'dots'}}
for i, l in ipairs(letters) do
  mf.scene({name = l[1], beats = 1, camera = {{0, zoom = 1.18, x = -60}, {0.45, zoom = 1, x = 0, ease = 'ease-out-expo'}}}, function(s)
    s:draw(function(g) field(g, l[2], g.cx, g.cy, g.w + 400, g.h + 300, l[6], i % 2 == 0 and 145 or 35) end)
    s:hero(l[1], {size = 1420, x = l[4], y = l[5], color = l[3], color2 = l[3] == WHITE and '#e6e8ec' or SHADE[l[3]], gradientAngle = 60, shadow = LIFT, enter = 'none', fit = false})
  end)
end
mf.scene({name = '5.6', beats = 2, camera = false}, function(s)
  s:draw(function(g) field(g, BLUSH, g.cx, g.cy, g.w, g.h, 'grain', 90) end)
  s:hero('5', {size = 1240, x = -560, y = -30, color = GREEN, color2 = SHADE[GREEN], gradientAngle = 60, shadow = LIFT, enter = 'none', fit = false})
  s:hero('6', {size = 1240, x = 560, y = -30, color = GREEN, color2 = SHADE[GREEN], gradientAngle = 60, shadow = LIFT, at = s:beat(1), enter = 'none', fit = false})
  s:draw(function(g, u)
    -- The point drops in, lands on its beat, and then takes the frame.
    skin, tall = 'grain', 1080
    local fall = mf.beat(0.5)
    local r = lerp(100, 2300, mf.ease('ease-in-expo', (u - mf.beat(1.35)) / mf.beat(0.65)))
    disc(g, g.cx, lerp(-120, g.cy + 316, u < fall and (u / fall) ^ 2 or 1 - 0.05 * math.abs(sin((u - fall) * 14)) * exp(-(u - fall) * 9)), r, ORANGE)
  end)
end)
mf.scene({name = 'Opus 5.6', beats = 2, color = ORANGE, camera = {{0, zoom = 1.3}, {0.5, zoom = 1, ease = 'ease-out-expo'}}}, function(s)
  s:draw(function(g) field(g, ORANGE, g.cx, g.cy, g.w + 600, g.h + 400, 'grain', 35) end)
  s:hero('Opus 5.6', {size = 440, color = WHITE, shadow = {opacity = SHADOW, x = 8, y = 12, blur = 26}, enter = 'none', fit = 0.92, tracking = -18})
end)

-- Nine letters, nine frames.
mf.scene({name = 'the mesh', bars = 1, color = ORANGE, camera = false}, function(s)
  s:draw(function(g) field(g, ORANGE, g.cx, g.cy, g.w, g.h, 'grain', 35) end)
  for i, beat in ipairs{0, 0.5, 1, 1.5, 2, 2.5, 2.75, 3, 3.25} do letter_frame(s, i, s:beat(beat)) end
end)

-- The voices as they join. Each takes the frame the way it moves, and then keeps a small one at the
-- side. A name leaves before the next picture comes.
local solos = {
  {1, 'Kick', 2, 'iris', {x = 320}}, {5, 'Bass', 2, 'clock', {}},
  {3, 'Claps', 4, 'blinds', {size = 960}}, {4, 'Reeds', 4, 'blinds', {angle = 90, size = 154}},
}
for i, v in ipairs(solos) do
  local c = CELLS[v[1]]
  local cut = {v[4], duration = 0.28, sound = false}
  for k, x in pairs(v[5]) do cut[k] = x end
  mf.scene({name = v[2], beats = v[3], color = c[2], camera = false, transition = cut}, function(s)
    s:draw(function(g)
      field(g, c[2], g.cx, g.cy, g.w, g.h, c[5])
      if v[2] == 'Reeds' then g:clip(640, 0, g.w, g.h) end
      VOICE[c[1]](g, v[2] == 'Bass' and 1390 or 1280, g.cy, 1280, g.h, g.t, c[3], c[4])
      g:unclip()
      for k = 1, i - 1 do
        -- The newest comes out from under the one above it.
        frame(g, CELLS[solos[k][1]], 160, 180 * (k - 0.5), 320, 180, nil, k == i - 1 and settle(g.t - s.start - 0.1, 0.3) or 1)
      end
    end)
    say(s, v[2], {size = 170, y = 392, color = (v[1] == 1 or v[1] == 4) and INK or c[3], tracking = -7, hold = s.duration - (i < 4 and 0.17 or 0), enter = {'mask', by = 'line', time = 0.16}})
  end)
end

mf.scene({name = 'every sound', bars = 1, color = INK, camera = false, transition = {'torn', duration = 0.3, angle = 8}}, function(s)
  say(s, 'Every sound', {y = -120, size = 290, color = WHITE, tracking = -12})
  say(s, 'is a shape.', {y = 160, size = 290, color = BLUSH, tracking = -12, at = s:beat(2)})
end)

-- Out from one frame to nine and to eighty-one, over them, and back to nine, where they spell it.
mf.scene({name = 'mesh in full', bars = 4, color = INK, camera = false}, function(s)
  local function beat() return (t - s.start) / mf.beat(1) end
  local function lean() return mf.tween(beat(), {{0, 0}, {8.6, 0}, {10, 1, 'ease-in-out-cubic'}, {11.6, 1}, {13, 0, 'ease-in-out-expo'}}) end
  s:draw(function(g, u)
    local b = beat()
    local zoom = mf.tween(b, {{0, 9}, {0.9, 3.04, 'ease-in-out-expo'}, {7.45, 3}, {8.12, 1.04, 'ease-in-out-expo'}, {8.6, 1.04}, {10, 0.9, 'ease-in-out-cubic'}, {11.6, 0.9}, {13, 3, 'ease-in-out-expo'}})
    local go = mf.tween(b, {{0, 0}, {8.6, 0}, {13, 6, 'ease-in-out-cubic'}})
    -- The rows slide by a frame on each of four beats: the same nine in another order.
    local slide = 0
    for k = 3, 6 do slide = slide + settle((b - k) * mf.beat(1), 0.4) end
    mesh(g, 1.5 + go / 2, 1.5 - go, g.w / 9 * zoom, g.h / 9 * zoom, nil, slide, b >= 7.2)
  end, {scale = function() return 1 + 1.6 * lean() end, y = function() return 40 * lean() end, effects = {
    {type = 'tilt', x = function() return 46 * lean() end, y = 0, depth = 1.1}}, rotation = function() return -10 * lean() end})
  for i = 1, 9 do letter_frame(s, i, s:beat(13.25 + (i - 1) * 0.25)) end
end)

-- One line changes in the code, and the picture changes with it.
mf.scene({name = 'change a line', bars = 2, color = WHITE, camera = false, transition = {'push', dir = 'up', duration = 0.4, sound = false}}, function(s)
  local steps = {{0, 'columns', 3}, {1, 'columns', 6}, {2, 'columns', 9}, {3, 'columns', 1}, {4, 'texture', 'dots'}, {5, 'texture', 'lines'}, {6, 'texture', 'grain'}, {7, 'columns', 3}}
  s:draw(function(g, u)
    local b = u / mf.beat(1)
    local columns, look = 3, nil
    for i, e in ipairs(steps) do
      if b >= e[1] then
        if e[2] == 'columns' then columns = lerp(columns, e[3], settle((b - e[1]) * mf.beat(1), 0.3)) else look = e[3] end
      end
    end
    local w = g.w / columns
    -- From the kick's frame outward.
    bold = b >= 4 and b < 7
    mesh(g, 1.5, 1.5 + 130 / (w * 9 / 16), w, w * 9 / 16, bold and look or nil, 0, true)
    bold = false
    g:rect(0, 820, g.w, 260, WHITE)
  end)
  for i, e in ipairs(steps) do
    local at, hold = s:beat(e[1]), s:beat((steps[i + 1] or {8})[1] - e[1])
    local head = e[2] .. ' = '
    s:text(head, {role = 'mono', font = CODE, size = 84, align = 'left', x = LEFT, y = 412, at = at, hold = hold, enter = 'none', color = INK})
    s:text(type(e[3]) == 'string' and "'" .. e[3] .. "'" or tostring(e[3]), {role = 'mono', font = CODE, size = 84, align = 'left', y = 412, at = at, hold = hold, enter = 'none', color = ORANGE,
      x = LEFT + measure(head .. 'x', {size = 84, font = CODE}).width - measure('x', {size = 84, font = CODE}).width})
    if i > 1 then s:sfx('knock', at, {gain = -4}) end
  end
  say(s, 'Change one line.', {align = 'right', x = 864, y = 412})
end)

-- `build` reports what runs off the edge, and Opus reads the report. The repaired frame then fills
-- the screen.
mf.scene({name = 'look and fix', bars = 2, color = SKY, camera = false, transition = {'dots', duration = 0.4, size = 120, sound = false}}, function(s)
  local fixed, full = s:beat(4), s:beat(6)
  local name = {size = 290, tracking = -12, font = mf.theme().heading}
  local width = measure('meshframe', name).width
  local off = LEFT + 1240 - width * 0.16
  local percent = round((off + width / 2 - (LEFT + 1240)) / width * 100)
  local function k() return mf.ease('ease-out-expo', (t - s.start - fixed) / 0.32) end
  local function f() return mf.ease('ease-in-out-expo', (t - s.start - full) / s:beat(1.4)) end
  s:draw(function(g) field(g, SKY, g.cx, g.cy, g.w, g.h, 'dots', 20) end)
  say(s, 'meshframe flags it.', {hold = fixed, size = 110, tracking = -4.5})
  say(s, 'Opus 5.6 fixes it.', {at = fixed, hold = full - fixed + 0.3, size = 110, tracking = -4.5})
  s:text('off-frame: ' .. percent .. '% outside', {role = 'mono', font = CODE, size = 80, align = 'left', x = LEFT, y = 294, at = s:beat(1), hold = fixed - s:beat(1), enter = 'none', color = INK})
  s:text('0 errors, 0 warnings', {role = 'mono', font = CODE, size = 80, align = 'left', x = LEFT, y = 294, at = fixed + 0.15, hold = full - fixed + 0.3, enter = 'none', color = GREEN})
  s:clip{shape = 'rectangle', strokeWidth = 0, fill = INK, width = function() return lerp(1240, 1930, f()) end, height = function() return lerp(698, 1090, f()) end,
    x = function() return lerp(LEFT + 620, 0, f()) end, y = function() return lerp(-135, 0, f()) end,
    effects = {{type = 'drop_shadow', opacity = SHADOW, x = 14, y = 22, blur = 44}}}
  s:hero('meshframe', {size = name.size, tracking = name.tracking, color = function() return k() > 0.02 and WHITE or t - s.start < s:beat(1) and WHITE or ORANGE end, enter = 'none', fit = false,
    -- It slides too far, and stops on the warning.
    x = function() return lerp(lerp(off - 420 * (1 - mf.ease('ease-out-cubic', (t - s.start - s:beat(0.1)) / s:beat(0.9))), LEFT + 620, k()), 0, f()) end, y = function() return lerp(-150, -20, f()) end,
    scale = function() return lerp(lerp(1, 0.8, k()), 1.2, f()) end})
  s:sfx('knock', s:beat(1), {gain = -4})
  s:sfx('knock', fixed, {gain = -1})
end)

-- All nine voices at once. They land in a strip on the second hit, which brings the names, and the
-- last chord turns the colors over.
local function names(s, first, second, k, at)
  local enter = at and {'mask', by = 'line', time = 0.22} or 'none'
  local function on(beat) return at and s:beat(at + beat) or 0 end
  say(s, 'Opus 5.6', {y = -340, size = 330, tracking = -14, color = first, at = on(0), enter = enter})
  say(s, 'meshframe', {y = -40, size = 330, tracking = -14, color = second, at = on(0), enter = enter})
  say(s, 'Picture and music. One Lua file.', {y = 212, size = 78, tracking = -2.5, color = first, at = on(1), enter = enter})
  s:draw(function(g, u)
    local k = k(u)
    local high = 214 + 60 * mf.hit('stab', g.t, 1.2) * smoothstep(0.9, 1, k)
    for i, c in ipairs(CELLS) do
      frame(g, c, lerp(((i - 1) % 3 + 0.5) * 640, (i - 0.5) * g.w / 9, k), lerp((floor((i - 1) / 3) + 0.5) * 360, g.h - high / 2, k), lerp(640, g.w / 9, k), lerp(360, high, k))
    end
  end)
end
mf.scene({name = 'names', bars = 2, color = WHITE, camera = false}, function(s)
  names(s, INK, ORANGE, function(u) return mf.ease('ease-in-out-cubic', (u - mf.beat(1.2)) / mf.beat(0.8)) end, 2)
end)
mf.scene({name = 'end', beats = 3, color = GREEN, camera = false}, function(s)
  s:draw(function(g) field(g, GREEN, g.cx, g.cy, g.w, g.h, 'grain', 35) end)
  names(s, WHITE, BLUSH, function() return 1 end)
end)
