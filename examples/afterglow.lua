-- A six-second loop drawn entirely in Lua. Build with
-- meshframe-cli build examples/afterglow.lua
-- Preview another film look with params='stock=vintage'.
local stock = mf.param('stock', 'original', {
  choices = {'original', '35mm', 'vintage', 'warm-print', 'cool-print', 'super16'},
  about = 'Film look for the entire scene',
})
local width, height, water, duration = 1280, 720, 436, 6
local sunX, sunY, radius = 846, 303, 119
mf.project{width = width, height = height, fps = 30}
mf.sound(false)
if stock == 'original' then
  mf.look{
    curves = {master = {{0, 0}, {0.22, 0.19}, {0.68, 0.75}, {1, 1}}},
    grain = {amount = 0.024, size = 1.2, speed = 0},
  }
else
  -- Hold grain still so there is no random change at the loop boundary.
  mf.look{stock = stock, grain = {speed = 0}}
end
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

mf.scene({name = 'Afterglow', duration = duration, camera = false}, function(s)
  s:draw(function(g, seconds)
    local phase = seconds / duration
    local angle = phase * 2 * math.pi
    g:gradient('#271f54', '#f87d62', 90, 0, 0, width, 325)
    g:gradient('#f87d62', '#ffc777', 90, 0, 325, width, water-325)
    g:glow(sunX, sunY, 448, '#ff783888')
    g:circle(sunX, sunY, radius, '#fff4b4')

    -- Map the noise to a translucent ink so the sun still shines through.
    g:at(0, 0, {opacity = 0.22}, function()
      g:effects({
        {type = 'fractal_noise', scaleX = 350, scaleY = 40, octaves = wind.octaves,
         evolution = phase*wind.cycle, cycle = wind.cycle, seed = wind.seed},
        {type = 'levels', inputBlack = 0.18, inputWhite = 0.75},
        {type = 'gradient_map', dark = '#512451', mid = '#f77761', light = '#fff1a6'},
      }, function() g:rect(0, 0, width, water, '#ffffff') end)
    end)
    coast(g, false)
    for i, bird in ipairs({{340, 179, 16}, {298, 205, 10}, {395, 157, 12}}) do
      -- Sample the cloud field at each bird's home position for a shared updraft.
      local lift = mf.fbm(bird[1]/350, bird[2]/40, phase*wind.cycle, wind)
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
  end)
end)
