# meshframe

https://github.com/user-attachments/assets/1544cde9-ba0d-46b1-84c7-43dcbbb0bfee

meshframe edits video and vector animation from the command line, built on
reactive values. Every property is a constant, a keyframe curve, or a Lua
expression that can read time, named signals, and other properties. meshframe
recomputes only what changes.

`meshframe-cli` works on project files, so AI agents and scripts can edit,
render, and export videos. It is written in
[Blood](https://github.com/anomalyco/blood).

An agent can also write a whole video as one Lua script, with scenes, transitions,
textures, and a generated soundtrack. The video above comes from
[`examples/opus-intro.lua`](examples/opus-intro.lua):

```sh
meshframe-cli build examples/opus-intro.lua
meshframe-cli --project examples/opus-intro.mfproj export intro.mp4 wait=true lufs=-14 motionBlur=16
```

## Set up

These steps are for Macs with Apple silicon, with Homebrew and
[Blood](https://github.com/anomalyco/blood) 0.0.24. See
[Building meshframe](docs/building.md) for details.

```sh
brew install meson ninja pkgconf
scripts/build-standalone.sh        # writes bin/standalone/meshframe-cli
export PATH="$PWD/bin/standalone:$PATH"
examples/demo.sh        # writes demo-out/demo.mp4
```

The program has its libraries inside, FFmpeg and x264 among them, and runs on Macs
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
