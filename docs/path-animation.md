# Path animation

Path clips hold editable vector geometry. Create rectangles, ellipses, lines,
triangles, or custom SVG path data. In the timeline's video-track menu, add a
shape and edit its properties in the inspector. Use **Import paths** to import
an SVG or a text file containing SVG path data. Imported elements become
separate clips in paint order, with their geometry stored in the project.

The CLI exposes the same objects and undo history:

```sh
./build/meshframe-cli --project shapes.mfproj clip.add path V2 0 4 box 'props={"shape":"rectangle","width":180,"height":100,"fill":"#65d5d0","stroke":"#ffffff","strokeWidth":3}'
./build/meshframe-cli --project shapes.mfproj path.import drawing.svg V3 0 4
./build/meshframe-cli --project shapes.mfproj prop.key box trimEnd 0 0
./build/meshframe-cli --project shapes.mfproj prop.key box trimEnd 2 1 ease-in-out
```

## Stroke reveals and morphs

`trimStart` and `trimEnd` reveal a fraction of the stroke by distance. The fill
appears at full reveal. Use a transparent fill (`#00000000`) for line drawings.

`targetPath` and `morph` interpolate geometry by distance along corresponding
contours. Both paths must have the same number of contours, with matching open
or closed status. Morphing uses sampled geometry, so contour order and
direction affect the result. This is not automatic matching between unrelated
illustrations.

## Motion paths

Every visual clip can follow a `motionPath`. Animate `motionProgress` from
0 to 1, and set `motionRotate` to 1 to follow the tangent. Path coordinates
are local pixels, with the origin at the frame center and positive y down.
The usual `x`, `y`, `scale`, and `rotation` apply as well. You can use curves,
Lua expressions, and signals for the numeric animation properties:

```sh
./build/meshframe-cli --project shapes.mfproj prop.set box motionPath 'M -200 0 C -100 -150 100 150 200 0'
./build/meshframe-cli --project shapes.mfproj prop.expr box motionProgress 'progress'
./build/meshframe-cli --project shapes.mfproj prop.set box motionRotate 1
```

## Other features

Path clips use the standard video effect chain, opacity, blend modes,
transitions, timeline edits, bounds inspection, contact sheets, and export.
Lua scripts can declare them with `mf.clip{kind="path", ...}`. Run
`schema clips` and `help path.import` for the current property and command
definitions.

See [the agent skill](../skills/meshframe/SKILL.md) for import limits and
[`examples/path-animation.sh`](../examples/path-animation.sh) for a complete
SVG import, draw-on, motion, morph, effect, and transition example.
