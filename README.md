<img src="assets/icon.svg" width="64" height="64" alt="">

# meshframe

meshframe is a video and vector animation editor built on reactive values.
Every property is a constant, a keyframe curve, or a Lua expression that can
read time, named signals, and other properties. The editor recomputes only
what changes.

![The meshframe editor with script, preview, inspector, and timeline panes](docs/screenshot.png)

The GUI is a keyboard-driven, tiling editor. The CLI, `meshframe-cli`, runs
the same commands against a running editor or a project file, so AI agents
and scripts can edit alongside you.

## Set up

These steps are for macOS with Homebrew. See
[Building meshframe](docs/building.md) for details.

```sh
git clone https://github.com/tripplyons/meshframe.git
cd meshframe
brew install cmake ninja sdl3 luajit ffmpeg freetype libxml2 nlohmann-json fmt googletest pkgconf librsvg
scripts/build-macos-app.sh
ditto build-app/meshframe.app /Applications/meshframe.app
export PATH="/Applications/meshframe.app/Contents/MacOS:$PATH"
```

To let an AI agent drive the editor, link the skill into the agent's skills
directory. For Claude Code:

```sh
ln -s "$PWD/skills/meshframe" ~/.claude/skills/meshframe
```

An agent can also do the whole setup. Give it this prompt:

> Go to https://github.com/tripplyons/meshframe and set up meshframe for me.
> Build and install the app as described in `docs/building.md`, and install
> the agent skill in `skills/meshframe` into your skills directory.

## Documentation

- [Building meshframe](docs/building.md)
- [Using the editor](docs/editor.md)
- [Using the CLI](docs/cli.md)
- [Path animation](docs/path-animation.md)
- [Agent skill](skills/meshframe/SKILL.md)
