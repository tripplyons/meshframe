# meshframe

https://github.com/user-attachments/assets/f92aa066-7063-4a75-9643-68e978785690

meshframe edits video and vector animation from the command line, built on
reactive values. Every property is a constant, a keyframe curve, or a Lua
expression that can read time, named signals, and other properties. meshframe
recomputes only what changes.

`meshframe-cli` works on project files, so AI agents and scripts can edit,
render, and export videos. It is written in
[Blood](https://github.com/anomalyco/blood).

An agent can also write a whole video as one Lua script, with scenes, transitions,
textures, and a generated soundtrack. The video above comes from
[`examples/one-ball.lua`](examples/one-ball.lua):

```sh
meshframe-cli build examples/one-ball.lua
meshframe-cli --project examples/one-ball.mfproj export one-ball.mp4 wait=true lufs=-14 motionBlur=8
```

**Afterglow** starts at **0:16**, when the ball becomes the sun over a lake.
The birds sample the same [noise field](skills/meshframe/references/footage.md#sample-noise-in-lua)
as the clouds. [Turbulent displacement](skills/meshframe/references/footage.md#turbulent-displacement)
ripples the reflections. At **0:22**, the sun opens into the 3D sequence.

Inspect the sunset with [video scopes](skills/meshframe/references/commands.md#video-scopes),
try one of five [film looks](skills/meshframe/references/footage.md#film-looks), or
[compare the boat](skills/meshframe/references/commands.md#comparing-pictures) at two times.

```sh
meshframe-cli --project examples/one-ball.mfproj scopes 17 scopes.png
meshframe-cli --project examples/one-ball.mfproj frame vintage.png 17 params='stock=vintage'
meshframe-cli --project examples/one-ball.mfproj compare 16.5 17.9 crop=728,545,210,240 details=true align=12
```

## Set up

These steps are for Macs with Apple silicon, with Homebrew and
[Blood](https://github.com/anomalyco/blood) 0.0.29. See
[Building meshframe](docs/building.md) for details.

```sh
brew install meson ninja pkgconf
scripts/build-standalone.sh        # writes bin/standalone/meshframe-cli
export PATH="$PWD/bin/standalone:$PATH"
examples/demo.sh        # writes demo-out/demo.mp4
```

The program has its libraries inside, FFmpeg among them, and runs on Macs
without Homebrew. For other computers, see
[Build from source](docs/building.md#build-from-source).

To let an AI agent use it, link the skill into the agent's skills directory.
For Claude Code:

```sh
ln -s "$PWD/skills/meshframe" ~/.claude/skills/meshframe
```

## Documentation

- [Building meshframe](docs/building.md)
- [Using the CLI](docs/cli.md)
- [Path animation](docs/path-animation.md)
- [Third-party material](docs/third-party.md)
- [Agent skill](skills/meshframe/SKILL.md)
- [Benchmark](bench/README.md)

## License

meshframe is under the [MIT license](LICENSE). Parts from others, and what they
ask of you when you share a standalone build, are in
[Third-party material](docs/third-party.md).
