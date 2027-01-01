# Building meshframe

meshframe is written in [Blood](https://github.com/anomalyco/blood) and uses
LuaJIT, FFmpeg, and FreeType. It needs Blood 0.0.29. HarfBuzz, which shapes text, is in `native/harfbuzz` and is
compiled into the program, so there is nothing to install for it. It makes the first build take about 10 seconds.

On a Mac with Apple silicon, use the [standalone program](#build-one-file-that-needs-nothing-else). The
examples and benchmarks run that one unless told otherwise, so build it again after a change. The build from
source below is for the tests, which use Homebrew's libraries, and for other computers. To run the examples with
it, set `MESHFRAME_CLI=bin/meshframe-cli`.

## Build from source

On macOS with Homebrew:

```sh
brew install luajit ffmpeg freetype
mkdir -p bin
blood build --release -o bin/meshframe-cli
scripts/test.sh
```

`package.blood` lists where the libraries' headers are, for Homebrew and for
common Linux folders. The Linux build has not been tried.

## Build one file that needs nothing else

The program from `blood build` loads its libraries from Homebrew. This makes
one with the libraries inside, for Macs with Apple silicon and macOS 13 or
later:

```sh
brew install meson ninja pkgconf
scripts/build-standalone.sh
```

It writes `bin/standalone/meshframe-cli` and `licenses.txt`, which goes wherever
the program goes. The program uses only what is part of macOS. It has been run
on macOS 27, but not yet on older ones.

The script downloads pinned releases of the libraries, checks their SHA-256, and
builds them in `.standalone`, which takes about 2 minutes. After that it builds
again only what has changed. It installs nothing outside this folder, and the
ordinary build does not use any of it. `MESHFRAME_JOBS` sets how many compilers
run at a time (6). To start over, delete `.standalone`.

FFmpeg has only these parts, which the lists in the script name one by one:

| Kind | Reads |
| --- | --- |
| Video | H.264, HEVC, AV1, VP8 and VP9 (also with alpha), ProRes (also 4444 and RAW), DNxHD, CineForm, HAP, MJPEG, MPEG-1, 2 and 4, WMV, Flash, Theora, DV, FFV1, HuffYUV, Ut Video, uncompressed |
| Pictures | PNG, APNG, JPEG, WebP and GIF (also animated), TIFF, BMP, TGA, JPEG 2000, OpenEXR, HDR, DPX, PSD, QOI, PNM, DDS |
| Sound | AAC, MP3, Opus, Vorbis, FLAC, ALAC, PCM, AC-3, E-AC-3, DTS, TrueHD, WMA, WavPack, APE, TTA, AMR, GSM, Speex, ADPCM |
| Files | MP4, MOV, MKV, WebM, AVI, MXF, MPEG-TS and PS, ASF, FLV, WAV, AIFF, CAF, MP3, OGG, FLAC, numbered images |

It writes H.264, HEVC and HEVC with alpha (VideoToolbox), ProRes 422 HQ and 4444 (VideoToolbox, or FFmpeg's own), VP9 with
and without alpha (libvpx), AAC, Opus (libopus) and PCM, into MP4, MOV and WebM. PNG and GIF are
written by meshframe itself, and so is H.264 when enough cores are free, with `encoder=software`, and where the hardware will not start.

Files of other kinds, mostly from old games and devices, need the ordinary
program. So do AVS, VVC, and RealVideo.

[Third-party material](third-party.md) says what each asks of you when you give
the program to others.

### What stays outside

`whisper-cli` is the only other program that meshframe runs, and only for
transcription.

## Optional: transcription

Transcription (`media.transcribe`, `timeline.transcribe`, and the `captions`
made from them) runs `whisper-cli` from whisper.cpp with a model file from
`~/.cache/meshframe/whisper`. It uses `ggml-large-v3-turbo.bin` (or its `-q8_0`
or `-q5_0` version) when present, else `ggml-base.en.bin`. The large model
spells names and numbers much better, which matters for captions, and takes
about 3 times as long:

```sh
brew install whisper-cpp
mkdir -p ~/.cache/meshframe/whisper
curl -L -o ~/.cache/meshframe/whisper/ggml-large-v3-turbo-q5_0.bin \
  https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-large-v3-turbo-q5_0.bin
```

## Denoise

The `denoise` audio effect runs RNNoise through FFmpeg's `arnndn` filter. Its
speech model is part of the program, so there is nothing to set up; see
[Third-party material](third-party.md). To use another `.rnnn` file, give the
effect `model=PATH`, or set `$MESHFRAME_RNNOISE_MODEL` for all of them.

## Source layout

| Directory | Contents |
| --- | --- |
| `src/core` | Values, colors, curves, JSON, time codes |
| `src/model` | Projects, schemas, undo, files, captions |
| `src/model/edit` | The edits of a project, by what they change |
| `src/render` | Images, compositing, shapes, text, contact sheets and onion skins |
| `src/render/effects` | Video effects and transitions on the CPU |
| `src/render/gpu` | The Metal backend and its shaders |
| `src/render/path` | Paths: reading, morphing, drawing |
| `src/render/svg` | SVG files: reading and drawing |
| `src/render/lottie` | Loading and drawing Lottie files. `LottiePicture.draw_cached` reuses downsampled images across frames. |
| `src/render/space` | Things with depth: shapes, letters, light, shadows, depth of field, and drawing them |
| `src/physics` | Simulations: rigid bodies, how they break, cloth, particles, and liquid |
| `src/audio` | Audio effects, loudness and silence analysis |
| `src/media` | Decoding, writing movies, caches, scene cuts, transcription |
| `src/media/gltf` | 3D models: reading glTF files |
| `src/track` | Motion tracking: following points and surfaces through footage, and keeping the results |
| `src/h264` | The [H.264 encoder](#h264) |
| `src/engine` | Lua, the reactive graph, mixing, export |
| `src/engine/evaluator` | Properties over time, and what scripts declare and draw |
| `src/engine/frames` | Frames: what clips show, where, and the layers kept between frames |
| `src/engine/library` | The Lua that scripts build on: `mf`, scenes, music, sounds |
| `src/session` | Sessions, checks, the socket server and its client |
| `src/session/commands` | The commands and how their arguments are read |
| `src/native` | Bindings for the C libraries and Metal |
| `native` | C glue for FFmpeg, FreeType, HarfBuzz, and a few LuaJIT calls, the threads and innermost loops of the H.264 encoder, and tables of Unicode |
| `native/harfbuzz` | The part of HarfBuzz that is compiled in |
| `scripts` | The build with the libraries inside, what keeps many agents from overloading a machine, and what wrote the files of HarfBuzz and Unicode |

`src/engine/guide.blood` has one line about everything that scripts can use, and `lua_api()` in `src/engine/script.blood` the
rest. `schema search=` looks through them. A new element, `mf` function, effect, transition, background or sound needs a line
there, or a test fails.

FFmpeg and FreeType pass data in large structs that Blood would have to
declare field by field for each library version, so `native` wraps them in
small C functions. Metal has no such glue: `src/native/metal.blood` calls it
through the Objective-C runtime.

## H.264

`src/h264` is an encoder of its own, written from the text of the standard. It makes H.264 at any size
and on any computer, when it is quicker than the hardware or `encoder=software` asks for it (`src/media/movie.blood` chooses); FFmpeg only puts its frames into the file, next to the sound.

- It writes High profile: 8 bits, 4:2:0, CABAC, both transforms, vectors in quarter pixels, two frames to predict from,
  and up to three frames in a row that are predicted from both sides. Frames that stand alone come every two seconds and
  at cuts.
- `encoder.blood` takes pictures and gives out frames. It looks up to 16 pictures ahead, on pictures of half the size
  (`ahead.blood`): for cuts, for how many frames to put between two others, and for which macroblocks much depends on
  later, which get more bits.
- `rows.blood` is what the threads do. Rows of macroblocks follow each other two macroblocks apart, and a frame begins as
  soon as the rows that it needs of the ones before are done, so that several are on the way at once. A row that has to
  wait is put aside, and its thread does something else. The same pictures always give the same bytes.
- Most of the memory is for frames on the way and pictures ahead, about 200 MB at 1080p. `places_for` says how many frames
  there is room for: with fewer, the threads wait for each other. Levels have room for 24 rows of each frame.
- `decide.blood` and `between.blood` choose how to predict each macroblock. An 8 × 8 part tries the motion
  of the whole block and its neighbors before searching on its own. A half block can choose among those and
  the two parts inside it, at quarter-pixel precision. The encoder still codes the difference from the chosen
  prediction. `cabac.blood` writes it down, and `smooth.blood` filters the seams between blocks.
- `native/h264.c` has the innermost loops, which compare and move blocks of pixels and smooth the seams between them,
  through `Loops` in `memory.blood`. Blood checks each address that it reads from for 0, which cost more there than the
  rest.
- The threads share the memory of their frames, which Blood's own tasks may not do. `native/cores.c` has the threads, and
  `inside.blood` all that the encoder's safe part has done to that memory.

What a decoder shows must be what the encoder predicted from, or errors add up from frame to frame. With `check` set, the
encoder returns what it made of each frame, to compare with a decoder that leaves out the filter where nothing depends on
it: `ffmpeg -skip_loop_filter noref`.

It runs on the CPU. The GPU turns frames into the planes that it takes. Searching for motion on the GPU too would save at
most 8% of the encoder's time, and exports of large pictures already wait for the GPU.

## Text

`src/render/shape.blood` makes a line of text into placed glyphs: it splits the text into letters as Unicode does
(`characters.blood`), orders both directions (`bidi.blood`), finds a font for each letter, and shapes each stretch with
HarfBuzz. All that measures, wraps, splits or draws text uses that line, so they agree. FreeType makes the pixels of
each letter on the CPU, once for each size. For the text of generators in an export, the GPU keeps those pixels and
puts the letters in place; the CPU draws text clips.

- `scripts/vendor-harfbuzz.sh` fetches a pinned release of HarfBuzz and keeps only the files that are compiled.
- `scripts/unicode-tables.py` writes `native/unicode_tables.c` from Unicode's files.

The build runs neither. The order of both directions and the split into letters pass all of Unicode's own tests
(`BidiTest`, `BidiCharacterTest`, `GraphemeBreakTest`, version 17). Thai, Lao, Khmer and Burmese words come from macOS;
on Linux those scripts only get simple breaks.

## Rendering

An export draws its frames with Metal on macOS, whatever their size: even a
short export at 160x90 takes no longer that way, and longer or larger ones use
much less of the CPU. `frame` and `sheet` use the CPU, on all cores, as does any
frame the GPU could not finish. Scripts' own Metal and GLSL shaders (`mf.shader`) run on Metal
in both cases: the CPU hands over that one layer and reads it back. WGSL shaders
(`fn shade(uv, px) -> vec4f` and the twelve built-in `pkg/shader` library shaders) run
deterministically on the CPU without a GPU and compile via `pkg/shader` to Metal during GPU exports.
Both give the same pixels within rounding, usually 1 level per channel.

On the GPU, a frame is one command buffer, with every moment of its motion
blur, their mean, and the Y, U and V planes that the encoder takes. `threshold`
effects still run on the CPU. Of what generators draw, the CPU draws only polygons
with a texture, and hands those over as a layer.

Large transformed layers with a compatible row stride use Metal's texture units for samples between pixels.
Dodge, burn and other blends that can amplify rounding use the full-precision buffer path. Directional blur,
zoom blur and repeated copies also use the texture units. The copies
share a list of turns, scales and opacities. A fading trail ends once all its remaining copies together could add
less than half a level to a channel. Where possible the texture shares the buffer of the layer. When the row stride
doesn't fit, a copy adds padding between rows. The texture still ends at the last pixel, so a sample just past
the edge sees the same amount of clear space.

Crossfades, wipes, dips and slides blend straight into the canvas. Metal rounds the mixed color to bytes
before the blend, so skipping an intermediate image leaves the same result even in sensitive blend modes.

For noise displacement with cells of at least 12 pixels, Metal can compute the random vectors and their
animation once per lattice point at both frequencies. Each pixel then gets its displacement by smooth
interpolation and samples the original at full resolution.

The chroma key tests each tile (8 × 4 on Metal, 16 × 8 on the CPU) and the pixels around it. When every pixel must
disappear or every one must pass through unchanged, it skips the weighted averages. Matte cleanup keeps only one
byte of alpha per pixel between passes. Only pixels that become more opaque need a color from their neighbors.

For `g:rect`, `g:rrect`, `g:line` and `g:circle`, consecutive commands of the same kind and color share a
header in the Lua draw list. The evaluator keeps long runs of boxes and lines in `DrawCmd.Shapes` and circles
in `DrawCmd.Dots`. These vectors can span color changes. Every shape still blends separately and in order on
both the CPU and GPU.

`src/render/gpu/batch.blood` collects shapes, strokes, soft lights and letters that follow each other, up to about 4096
parts, and the GPU draws them in one pass, in their order. The CPU lists what touches each square of 128 pixels, and
each tile of 16 pixels finds in its square's list what touches it. Large polygons are cut into cells of 32 pixels
first, so that a pixel looks only at the edges near it. In measurements this took fewer instructions of the CPU than
filling the shapes there, from one label to 20000 dots, so there is no limit above which the CPU takes over.

Where a frame is made on the GPU, it also draws the spaces in it. `src/render/space/on_gpu.blood` writes down what is in
a space and `src/render/gpu/space_shaders.blood` draws it, all in compute kernels: triangles are set up and put in cells
of 16 pixels and more, each square of 8 x 8 pixels lists those that may touch it, and each pixel finds what its eight
samples show and shades that. Shapes, textures and skies are copied to the GPU once and stay, and so do the shadow maps
while neither lights nor things move. A moment of motion blur then costs the CPU just a few numbers. A render pass of
Metal would take 235 MB for the driver alone, so shadow maps are drawn by a kernel, too. A lens is drawn in slices by
how blurred things are (`src/render/space/lens.blood`), one after another from the nearest on, so that only one is in
memory. For glass that bends light, the GPU first draws all but the glass, and Metal sorts the triangles into a tree,
which stays while nothing moves; without Metal's ray tracing, such a space is drawn on the CPU as a whole, as all spaces
in `frame` and `sheet` are. Metal takes about 340 MB for itself as soon as a kernel looks for triangles on a line,
however small the space is. Both give the same picture but for rounding, a few pixels on edges, and some more at narrow
edges of glass.

During motion blur, a generator can move labels or slide a 3D picture around while the view itself stays still.
`src/engine/frames/space.blood` checks the two ends of the exposure and every moment that uses the picture.
The renderer saves the first draw list and its SVG and Lottie paint overrides while checking the other endpoint.
Generator callbacks can run out of time order, so animations should use the time passed to them.
The compositor handles position, rotation, clipping and opacity separately. A change of dimensions or zoom requires
new pixels. A drawing can keep up to eight screenless views within a 32 MiB pixel budget per rendering path.
Only views independent of files, fonts and simulations carry over to the next frame.

Spaces with `traced` are drawn by the GPU, for `frame` and `export` with the same kernels and so the same pixels. In a
frame that the GPU draws they stay there, and nobody waits for them: up to three pictures are under way, each with its
own copy of what the CPU writes, on the same queue as the frame. `src/render/space/trace.blood` writes down what is in
the space, `src/render/gpu/trace.blood` builds the structure that Metal finds triangles with, and `trace_shaders.blood`
follows the light. Metal's own test finds the triangles; on edges its answers change with the way the structure was
built, so what the camera sees is looked up again within a hair's breadth, and the first triangle in order wins.

A change of camera or paint can keep that structure. For moving instances of a fixed mesh with no emitting faces,
the GPU keeps indices and face assignments together. If the instances only shift, the normals stay there too.
When vertices move with the same indices and the same split
between opaque and transparent triangles, the next build enables Metal refitting. Up to 15 further poses update the
bounds in place on the same command queue. Then a fresh build groups the triangles by where they have moved to.

Light is only followed as far as it shows:

- Unless fog fills the frame, the tracer projects the bounds of the meshes and the part of the floor that
  catches shadows. With a wide lens it includes the blur of each corner at that depth. It keeps 36 extra
  pixels on each side for the denoiser, or three without filtering. Sampling uses the original screen
  coordinates, including which half of the pixels gets light at each moment.
- A pixel gets an eighth of its samples first. `trace_judge` looks at how much those differ around it, and only edges,
  glass and noisy places get more. A fixed sample count skips this scan entirely. When denoising is off,
  the final pass works directly from the sums, including the same fallback to nearby shadows.
- The denoiser uses the memory of the sample hints and pixel lists for its guide and first filtered image.
  The GPU finishes sampling before either is overwritten.
- With motion blur, the moments of a frame share the samples. From four moments on, each follows light for half of the
  pixels only, like the black fields of a chessboard, and the next one for the others. The rest just look what is there,
  with a much shorter kernel, and take the light from the pixels around. Mirrors, bumps, haze and glass do not take part.
- The first samples of 8 x 8 pixels lie evenly together, which leaves less for the denoiser to do. The second coordinate of
  each Sobol point takes five shifts and masks, folding all 32 bits of the index together.
- After the first samples, only pixels that want more are in the lists that the kernel runs over, those of glass apart.
- Each sample weighs several possible light directions and follows one shadow ray. With denoising and at least eight
  moments, a primary hit takes one proposal from each half of the light distribution. Other primary hits take four.
  Paths that carry little light end early. From the third surface on the surface color stands in for the hidden sky.
- The first glass splits a path into what goes through, always, and what it mirrors, now and then. In a group of
  paths the first follows light further from what is seen through the glass. When the checkerboard pass leaves
  glass for later, the second takes the faint reflection. This keeps neighboring GPU lanes working together.
- With eight or more moments, a patch of glass whose normals agree across 3 x 3 pixels needs only one group per
  moment. Edges and spray get more. The checkerboard pass uses pairs unless some glass in the space can split
  colors, in which case it keeps groups of three, one path per color.
- `trace_light` is compiled for what a space has (`TRACE_HAS_...`), as code that never runs makes it slower, too. A new kind
  of space takes a moment for that, once on each machine.
- Triangles that let no light through come first and are marked, so that the GPU ends shadows there by itself.

Without `traced`, a smooth surface is shaded once for each pixel, however many of its triangles meet there. The moments of a
frame, whose mean is all that shows, also share their work:

- They take turns with the places that a soft light or the sky looks from. Each draws only the shadow maps that it reads, and
  its own map of the floor's shadows. A pair can share maps when even the fastest point on a shadow caster moves
  less than one shadow texel. This comparison uses the same lights and shapes, skips floors that follow the lowest
  object, and starts afresh with each pair. The geometry for refraction still uses the exact poses.
- Each takes four samples to a pixel, at other places than the others, so that edges have 32 with eight moments.
- `space_see` lists what all pixels show, `space_shade` shades that list, and `space_join` puts the picture together.
- Each second moment takes its colors from where the same places were in the moment before (`space_again`), and shades only
  what did not show there, the floor, and what has a drawing on it.

Pictures without blur, with a lens or with glass that bends light are drawn whole by `space_draw`, and so are the few squares
with too much in them for the list. Memory that the threads of a square share limits how many squares the GPU draws at a
time, far more than arithmetic does: 1024 places for triangles there instead of 3072, and shading in a kernel without any,
brought more than fewer samples did.

An export has up to three frames under way: another thread encodes one
while the GPU draws the next and the CPU prepares the one after. In scenes with depth the GPU takes several times as long
as the CPU and the encoder, so more frames under way would only take memory.

What an export keeps in memory follows what it uses. Buffers of the GPU serve again as soon as it is done with them; with
motion blur it gets a frame in parts for that. For eight moments on canvases up to 8 MiB each, `Gpu.expose` adds all
eight in registers. Otherwise it adds up to four moments at once, two above 10 MiB and one above 32 MiB.
The last group writes the mean into one of its canvases, rounding just once for the whole frame. Decoded frames have a quarter of their 256 MB until one is asked for that was dropped. Decoders that no frame has used for 60 frames are closed, and layers go after 30.

## Simulations

Bodies are simulated while the script runs, all the way, since it may ask for their contacts. Cloth, particles and liquid
wait until a frame shows them. Cloth and liquid then go on just as far as that frame needs, and from there for the next.
What comes out is the same whichever frames are drawn, and in any order. A liquid with a `cloth` and that cloth are one
simulation (`src/physics/soak.blood`): in each part of a step the drops feel the sheet as a wall that moves, and what it pushes them
comes back to it. A block or ball of liquid settles once at the start. Away from walls and without
cloth it stops settling as soon as a pass moves every drop less than one thousandth of the drop spacing.
It falls with one velocity until a floor, tank, body or sheet comes within reach. The simulation keeps
this flag when saved. From the first possible contact on, and throughout a pour, each drop feels its neighbors.

A sheet keeps its triangle indices, texture coordinates and vertex buffers from one moment to the next.
The renderer writes the simulated points into the grid and fills the gaps with cubic curves along the rows
and then between them. A pose still visible elsewhere in the picture keeps its own mesh.

The skin of a liquid (`src/render/space/surface.blood`) can travel with the drops. The store keeps one initial
mesh and translates it while every drop follows the same motion to within 1/500 of the spacing. It uses the
first nonempty sample even on a seek, so the result is independent of draw order. Near a wall or when the shape
changes, it makes the skin anew for each moment. Each drop is an ellipsoid, flat in a film and long
in a thread (`src/physics/grains.blood`), and only blocks of the grid that drops reach are there. Each row of 17 grid points
fits in a word, one bit for each point inside. Four such words give all 16 cells in a row that the surface cuts.

What took more than 20 ms goes into a file in `~/.cache/meshframe/simulations` (or `$MESHFRAME_SIMULATION_CACHE`, where
`off` keeps nothing): how things move, and for cloth and liquid also what they need to go on. The name of the file is made
from all numbers of the world and the shapes of its bodies, so a script may change elsewhere. A file is written beside
its place and then moved there, so several exports can share the folder. Beyond 1 GB, the files go that were not used
for the longest time. After a change of what comes out of a solver, raise `VERSION` in `src/physics/store.blood`, or the
files from before are taken for it. The tests keep no files but in folders of their own.

## Limits of scripts

- A shader stops after 200000 rounds of loops for one pixel, or when the GPU works
  on it for 15 seconds. Functions that call themselves are refused, since Metal
  has no limit for those and the GPU would hang.
- Expressions and signals stop after 0.5 seconds. Generators run compiled and
  have no time limit, so a loop that never ends in one hangs the program.
