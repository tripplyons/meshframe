# Export benchmark

`bench/run.sh` exports every project in `bench/projects` a few times and prints
the median time. Name more than one program to compare them in turn, such as a
build of another branch:

```sh
bench/make-media.sh                 # once, needs ffmpeg
bench/run.sh
bench/run.sh bin/standalone/meshframe-cli ../other/bin/standalone/meshframe-cli
```

- `make-media.sh` generates three test videos in `bench/media` with ffmpeg:
  1280x720 detail-heavy motion, 1920x1080 smooth gradients, and 640x360 color
  bars with a frame counter. The files are ignored by git, because encoder
  output is not reproducible byte for byte. The clips are lossless and skip
  color conversion, so they decode to the same frames with any x264 or ffmpeg
  version.
- `projects/make-projects.sh` builds the projects through `meshframe-cli`.
  - `layers.mfproj`: stacked video layers with cover-fit scaling, blend modes,
    per-pixel effects, and a wipe and a dip transition.
  - `text_paths.mfproj`: outlined text, a stroke reveal with a shape morph, a
    path animated along a motion path, and drop shadows over a blurred video.
  - `generators.mfproj`: a Lua generator and expressions rasterized every frame,
    with effects over solid, generator, text, and path clips.

`run.sh` waits until no other command under `scripts/heavy.py` runs, and holds
the rest back until it is done.

On macOS, H.264 encoding uses VideoToolbox, which handles about 225 1080p frames
per second on an M4 Pro. An export runs close to that, so faster rendering
barely shortens it.
