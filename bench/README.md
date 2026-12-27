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

Exports take the hardware or the software encoder for H.264, whichever is done first. On an M3 Max with idle cores that
is software, by 1.2 to 1.6 times at 1080p; when other programs keep more than about 6 of the 16 cores busy it is
hardware, by up to 2 times. Name one with `encoder=` to compare programs.

The software encoder runs on all cores of the CPU. On an M3 Max it handles about 320 to
400 1080p frames per second, and about 70 in 4K, where an export mostly waits for the GPU
to draw. A whole export takes about 500 MB of memory at 1080p and 1 GB
in 4K. Motion blur, 3D and footage add to that: an edit of two H.264 clips takes about 700 to 850 MB at 1080p and 1.1 GB
in 4K, and 3D with depth of field 900 MB. On an M3 Max, 170 MB of each is what macOS sets aside once a program
uses the GPU.
