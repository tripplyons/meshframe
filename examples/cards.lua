-- One script, a video for each person in cards.csv. The people are made up.
--
--   meshframe-cli build examples/cards.lua params='name=Grace Sample'
--   meshframe-cli --project examples/cards.mfproj sheet examples/cards-sheet.png rows=examples/cards.csv
--   meshframe-cli --project examples/cards.mfproj export 'demo-out/cards/{index}-{name}-{format}.mp4' rows=examples/cards.csv lufs=-14 wait=true

local name   = mf.param('name', 'Ada Placeholder', {about = 'Who the card is for'})
local role   = mf.param('role', 'Test pilot', {about = 'The line under the name'})
local color  = mf.param('color', '#ff4b1f', {about = 'Fills the first scene'})
local format = mf.param('format', 'wide', {choices = {'wide', 'tall'}})
local side   = mf.param('photo_side', 'left', {choices = {'left', 'right'}, about = 'Where the badge stands'})
local points = mf.param('points', 0, {min = 0, whole = true, about = 'Counted up at the end; 0 leaves the scene out'})

-- The size comes first: everything below measures itself against it.
local tall = format == 'tall'
local W, H = tall and 1080 or 1920, tall and 1920 or 1080
mf.project{width = W, height = H, fps = 30}
mf.theme('studio', {bg = '#f6f1e7', ink = '#17130f', accent = color})
mf.music{style = 'minimal', bpm = 116, sections = {{'intro', 1}, {'drop', points > 0 and 3 or 2}}}

-- The largest size at which a text breaks between words only and fits a box. Its lines must also break the
-- same in a box that is a little narrower: letters can be a little wider in small previews.
local function fitted(text, width, height, most)
  local size = most
  while size > 24 do
    local widest = 0
    for word in text:gmatch('%S+') do widest = max(widest, measure(word, {size = size, font = 'sans', weight = 800}).width) end
    local block = measure(text, {size = size, font = 'sans', weight = 800, wrap = width})
    local tight = measure(text, {size = size, font = 'sans', weight = 800, wrap = width * 0.95})
    if widest <= width * 0.95 and block.height <= height and tight.height == block.height then break end
    size = size - 4
  end
  return size
end

local ink = '#17130f'
local margin = W * 0.1

-- A badge of two letters, on the side that the row names, with the name beside or below it.
mf.scene({name = 'name', bars = 2, color = 'accent'}, function(s)
  local r = tall and 210 or 230
  local bx = tall and 0 or (side == 'left' and -1 or 1) * (W / 2 - margin - r)
  local by = tall and -H * 0.24 or 0
  local letters = ''
  for word in name:gmatch('%S+') do
    if #letters < 4 then letters = letters .. (word:match('^[%z\1-\127\194-\244][\128-\191]*') or '') end
    if select(2, letters:gsub('[^\128-\191]', '')) == 2 then break end
  end
  s:draw(function(g, u)
    local grow = mf.ease('ease-out-back', min(1, u / 0.5))
    local kick = mf.hit('kick', g.t)
    for i = 3, 1, -1 do g:circle(g.cx + bx, g.cy + by, r * grow * (1 + 0.16 * i + 0.05 * kick * i), rgb(1, 1, 1, 0.10)) end
    g:circle(g.cx + bx, g.cy + by, r * grow, '#ffffff')
    g:text(letters, g.cx + bx, g.cy + by, r * 0.8 * grow + 1, ink, {weight = 800, align = 'center', anchor = 'cap', font = 'sans'})
  end)
  local room = tall and W - 2 * margin or W - 2 * margin - 2 * r - 110
  local size = fitted(name, room, tall and H * 0.3 or H * 0.5, tall and 150 or 170)
  local x = tall and 0 or (side == 'left' and 1 or -1) * (r + 55)
  local box = measure(name, {size = size, font = 'sans', weight = 800, wrap = room})
  local small = min(tall and 56 or 48, fitted(role, room, 180, 56))
  local under = measure(role, {size = small, font = 'sans', weight = 500, wrap = room})
  -- Name and role are one block, in the middle of the space beside the badge or of that below it.
  local gap = 44
  local middle = tall and H * 0.16 or 0
  local top = middle - (box.height + gap + under.height) / 2
  s:text(name, {x = x, y = top + box.height / 2, size = size, font = 'sans', weight = 800, wrap = room, align = 'center', color = '#ffffff', at = 0.15})
  s:text(role, {x = x, y = top + box.height + gap + under.height / 2, size = small, font = 'sans', weight = 500, wrap = room, align = 'center', color = '#ffffff', at = 0.5})
end)

if points > 0 then
  mf.scene({name = 'points', bars = 1, transition = 'push'}, function(s)
    s:counter(points, {time = 0.9, size = min(420, W / (#tostring(points) * 0.62 + 0.4)), color = 'accent', y = -40})
    s:text(points == 1 and 'point' or 'points', {y = 220, size = 64, font = 'sans', weight = 600})
  end)
end

mf.scene({name = 'end', bars = 1, color = '#17130f', transition = 'fade'}, function(s)
  s:text('Thank you,\n' .. (name:match('^%S+')):gsub(',$', ''), {size = fitted(name:match('^%S+') .. ' Thank you,', W - 2 * margin, H * 0.5, 150), font = 'sans', weight = 800, align = 'center', color = '#f6f1e7', wrap = W - 2 * margin})
end)
