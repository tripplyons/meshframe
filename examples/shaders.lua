-- Three shaders written in the script: ink that runs along the fibres of paper, a transition through
-- heat, and a woven cloth. No media. Run: meshframe-cli build examples/shaders.lua
mf.project{width = 1920, height = 1080, fps = 30}
mf.theme('programme', {bg = '#efe6d2', bg2 = '#e3d6ba', ink = '#1d2b4f', accent = '#c8372d', accent2 = '#1f5d57', accent3 = '#e0a02c'})
mf.music{style = 'minimal', bpm = 96}

-- An effect. Ink spreads where the fibres lead it, thins out, and dries darker at its rim.
mf.shader('bleed', {wet = 0.5, fibre = 26, margin = function(o) return 20 + 90 * o.wet end}, [[
  // Fibres are noise that is long in the direction in which it flows.
  float fibres(float2 p, float turn) {
    float2 q = rotate(p, turn + 0.9 * noise(p / 260));
    return fbm(q / float2(fibre * 5, fibre * 0.22), 4);
  }
  float4 pixel(float2 p) {
    float a = fibres(p, 0.35), b = fibres(p + 900, 1.75);
    float reach = 80 * wet;
    float2 pull = (float2(a, b) - 0.5) * reach * 2.2;
    float grain = 0.88 + 0.12 * noise(p / 3);
    float4 body = src(p + pull * 0.1);
    // A pale wash that goes everywhere, with a darker rim where it dried.
    float4 far = srcSoft(p + pull * 0.6, 3 + reach * 0.7);
    float edge = 0.30 - 0.14 * wet;
    float wash = smoothstep(edge - 0.1, edge + 0.04, far.a * (0.75 + 0.5 * a));
    float rim = wash * smoothstep(edge + 0.16, edge, far.a * (0.75 + 0.5 * a));
    // Long fibres carry more of it.
    float4 near = srcSoft(p + pull, 3 + reach * 0.3);
    float vein = smoothstep(0.35, 1.0, near.a * (0.5 + max(a, b)));
    float4 ink = straight(far);
    float4 stain = premul(float4(ink.rgb, saturate(0.2 * wash + 0.22 * rim + 0.6 * vein) * grain));
    return over(body * grain, stain);
  }
]])

-- A transition. Hot air rises through the old picture, which glows at the edge where the new one is.
mf.shader('heat', {duration = 1.4, ease = 'ease-in-out-cubic', sound = 'whoosh', glow = '#ff8a2a', haze = 46}, [[
  float4 pixel(float2 p) {
    float2 q = p / size.y;
    float air = fbm(float3(q.x * 5, q.y * 3 + time * 1.3, time * 0.35), 4);
    // The front climbs, and its tongues run ahead.
    float front = q.y - (1.35 - 1.75 * u) + (air - 0.5) * 0.7;
    float near = exp(-abs(front) * 5) * smoothstep(0.0, 0.12, u) * smoothstep(1.0, 0.85, u);
    float2 shake = (float2(noise(float2(p.y / 34 + time * 9, air * 6)), air) - 0.5) * haze * near * 2;
    float show = smoothstep(-0.012, 0.012, front);
    float4 c = mix(from(p + shake), to(p + shake * 0.5), show);
    float ember = exp(-abs(front) * 38) * near;
    c.rgb += glow.rgb * (near * near * 0.35 + ember * 1.2);
    return c;
  }
]])

-- A picture. Warp and weft pass over and under each other, each thread with its twist and its shade.
mf.shader('twill', {gap = 22, warp = 'accent2', weft = 'accent3', stripe = 'accent', sway = 1}, [[
  float3 yarn(float across, float along, float3 color, float id) {
    float round = sqrt(max(0.0, 1 - across * across * 3.6));
    float twist = 0.5 + 0.5 * sin((along * 9 + across * 5) + id * 2.4);
    return color * (0.36 + 0.5 * round + 0.16 * twist * round) * (0.9 + 0.2 * hash(id));
  }
  float4 pixel(float2 p) {
    // The cloth hangs in slow folds.
    float2 k = p / size.y;
    float fold = sin(k.x * 7 + 1.6 * noise(k * 2 + time * 0.16) * sway + time * 0.35 * sway);
    float2 q = (p + float2(fold * 9, 5 * fold) * sway) / gap;
    float2 cell = floor(q), f = fract(q) - 0.5;
    // Over two, under two, one further in each row.
    bool over = mod(cell.x + cell.y, 4) < 2;
    float3 a = mod(cell.x, 24) < 3 ? stripe.rgb : warp.rgb;
    float3 b = mod(cell.y, 24) < 3 ? stripe.rgb : weft.rgb;
    float3 c = over ? yarn(f.x, q.y, a, cell.x) : yarn(f.y, q.x, b, cell.y + 500);
    return float4(c * (0.86 + 0.2 * fold), 1);
  }
]])

mf.scene({duration = 3.5, name = 'ink'}, function(s)
  local function wet() return 0.04 + 0.62 * ease('ease-out-cubic', clamp(t / 2.8)) end
  s:hero('Written', {size = 330, y = -40, enter = 'none', color = 'ink', effects = {{type = 'bleed', wet = wet}}})
  s:text('on paper that drinks', {size = 64, y = 240, at = 0.8, color = 'accent'})
end)

mf.scene({duration = 3.5, name = 'cloth', transition = 'heat', background = 'twill'}, function(s)
  s:shader('twill', {w = 760, h = 760, gap = 9, warp = '#efe6d2', weft = '#e3d6ba', sway = 0, rotation = -6, shadow = true, at = 0.2})
  s:hero('Woven', {size = 165, rotation = -6, color = 'accent2', at = 0.6, enter = 'fade', effects = {{type = 'bleed', wet = 0.12}}})
end)
