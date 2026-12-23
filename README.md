# meshframe

https://github.com/user-attachments/assets/1a89d097-63ba-4649-a87b-7ae118956c0e

meshframe edits video and vector animation from the command line, built on
reactive values. Every property is a constant, a keyframe curve, or a Lua
expression that can read time, named signals, and other properties. meshframe
recomputes only what changes.

`meshframe-cli` works on project files, so AI agents and scripts can edit,
render, and export videos. This branch is written in
[Blood](https://github.com/anomalyco/blood) and has no editor. The `main` branch
has the C++ version with the editor.

An agent can also write a whole video as one Lua script, with scenes, transitions,
textures, and a generated soundtrack. The video above comes from
[`examples/opus-intro.lua`](examples/opus-intro.lua):

```sh
meshframe-cli build examples/opus-intro.lua
meshframe-cli --project examples/opus-intro.mfproj export intro.mp4 wait=true lufs=-14 motionBlur=16
```

## Set up

These steps are for macOS with Homebrew and
[Blood](https://github.com/anomalyco/blood) 0.0.20. See
[Building meshframe](docs/building.md) for details.

```sh
brew install luajit ffmpeg freetype
mkdir -p bin
blood build --release -o bin/meshframe-cli
export PATH="$PWD/bin:$PATH"
examples/demo.sh        # writes demo-out/demo.mp4
```

To let an AI agent use it, link the skill into the agent's skills directory.
For Claude Code:

```sh
ln -s "$PWD/skills/meshframe" ~/.claude/skills/meshframe
```

## Documentation

- [Building meshframe](docs/building.md)
- [Using the CLI](docs/cli.md)
- [Path animation](docs/path-animation.md)
- [Agent skill](skills/meshframe/SKILL.md)
- [Benchmark](bench/README.md)
