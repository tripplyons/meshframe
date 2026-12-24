# Shapes and path animation

Use `clip.add path` for vector objects. These primitives support Manim-like
animation; they do not execute Manim Python scenes. Run `schema clips` for
current defaults and `help path.import` for import arguments. Choose `shape=rectangle`, `ellipse`,
`line`, or `triangle`, with `width` and `height` in local pixels. Choose
`shape=path` and set `path` to SVG path data for custom geometry. Coordinates
are relative to the object's origin; positive y points down. The clip origin
starts at the frame center. `fill`, `stroke`, `strokeWidth`, and `fillRule`
control paint. The default stroke is 2 pixels. `strokeLinecap` chooses
`butt`, `round`, or `square`; `strokeLinejoin` chooses `miter`, `round`, or
`bevel`. `strokeMiterLimit` limits sharp corners. Use `none` for
transparent paint. A nonempty `path` overrides the procedural `shape`.

`path.import drawing.svg V2 0 4` creates one editable clip per SVG element,
in paint order, as one undo step. It embeds geometry and paint in the project.
The command returns an array of clip objects, including their IDs and names.
Use those IDs for later edits when an import produces several clips. A supplied
name becomes `NAME 1`, `NAME 2`, and so on for multiple elements. Import failure
leaves the project unchanged. The original file is not required for rendering. The importer applies SVG
viewBox scaling and `preserveAspectRatio` alignment, then centers the viewport
at the clip origin. Without explicit viewport dimensions, it uses the viewBox
size. It retains geometry outside the viewport without clipping, including
with `slice`. `.path` and `.txt` files contain raw SVG path data in local
coordinates. Use these formats for geometry; use `media.import` for ordinary
raster images and video.

To show an SVG as one picture, with its gradients, use `mf.import` (see Pictures in
[scenes.md](scenes.md)). `path.import` is for clips you want to edit one by one.

SVG import supports paths (including curves and arcs), rectangles with rounded
corners, circles, ellipses, lines, polylines, and polygons. It preserves group
transforms, inherited paint, `<style>` rules by tag, class, and id, `use`, fill
rules, and standard stroke caps and joins. `<text>` becomes paths in its font.

The importer reports an error for unsupported features: embedded images,
filters, masks, and dashed strokes. As clips have plain paint,
`path.import` also refuses gradients, clip paths, and group opacity other than 1.
Stroked objects require transforms with uniform scale and no shear. Element
opacity other than 1 requires either fill or stroke; use separate paint opacity
when both are present. Convert unsupported artwork to plain paths first.
Files and individual flattened path strings have a 1 MiB limit. SVGs have
limits of 32,768 sampled points, 16,384 elements, and 64 nesting levels. Rendering
also limits raster dimensions and work, and reports excessive geometry in
`errors` instead of rendering it.

Animate numeric properties with the usual keyframes, expressions, or signals:

```sh
meshframe-cli clip.add path V2 0 4 drawing 'props={"shape":"path","path":"M -120 0 Q 0 -120 120 0","fill":"none","stroke":"#65d5d0","strokeWidth":4}'
meshframe-cli prop.key drawing trimEnd 0 0
meshframe-cli prop.key drawing trimEnd 2 1 ease-in-out
meshframe-cli effect.add drawing drop_shadow
meshframe-cli prop.set drawing motionPath 'M -200 0 C -100 -100 100 100 200 0'
meshframe-cli prop.expr drawing motionProgress progress
meshframe-cli prop.set drawing motionRotate 1
```

`trimStart` and `trimEnd` reveal the stroke by distance, from 0 to 1. The fill
appears when the full stroke is visible (`trimStart=0`, `trimEnd=1`).
`targetPath` holds a second SVG path; animate `morph`
from 0 to 1 to interpolate sampled points along corresponding contours.
Contour counts and open/closed status must match. Contour order, direction,
and start points determine correspondence. Use fill/opacity keys for fades.

For example, morph two closed triangles with corresponding vertices:

```sh
meshframe-cli clip.add path V2 0 4 morphing 'props={"path":"M -80 60 L 0 -60 L 80 60 Z","targetPath":"M -100 40 L 0 -100 L 100 40 Z","fill":"#65d5d0"}'
meshframe-cli prop.key morphing morph 0 0
meshframe-cli prop.key morphing morph 3 1 ease-in-out
```

These examples target the selected session. For a headless project, add
`--project animation.mfproj` before each command. Use a persistent session or
`--batch -` when edits must share an undo history.

All visual clips, including text and media, accept `motionPath`,
`motionProgress`, and `motionRotate`. Positions along the path add to `x`
and `y`. With `motionRotate=1`, the path's tangent adds to `rotation`.
Path clips use the same effects, blend modes, clip edits, and transitions
as other visual clips. Inspect the evaluated properties with `clip.get`,
then render `sheet` and `frame`. Run `check` and inspect `errors` before export.

Lua uses the same properties:

```lua
mf.clip{kind="path", track="V2", start=0, duration=4, shape="ellipse",
        width=40, height=40, fill="#65d5d0",
        motionPath="M -200 0 C -100 -100 100 100 200 0",
        motionProgress=function() return progress end}
```

`examples/path-animation.sh` creates a project, a contact sheet, and a video
with SVG import, draw-on, motion, morphing, a shadow, and a crossfade. Pass a
new output directory; it refuses to overwrite an existing project.
