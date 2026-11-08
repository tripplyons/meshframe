<img src="assets/icon.svg" width="64" height="64" alt="">

# meshframe

meshframe is a video and vector animation editor built on reactive values.
Every clip, effect, and transition property is a constant, a keyframe curve,
or a Lua expression that can read time, named signals, and other properties.
The editor tracks the dependencies between these values and recomputes only
what changes. Lua scripts can also declare signals, generator clips that draw
images, and synth clips that produce audio.

You can drive it two ways. The GUI is a keyboard-driven, tiling editor. The
CLI, `meshframe-cli`, runs the same commands against a running editor or
headless against a project file, so AI agents and scripts can edit alongside
you.

## Set up with an AI agent

Give your agent this prompt:

> Go to https://github.com/tripplyons/meshframe and set up meshframe for me.
> Clone the repository, build and install the app as described in
> `docs/building.md`, and install the agent skill in `skills/meshframe` into
> your skills directory.

The skill teaches the agent to find a session, use the command reference,
write expressions and scripts, and check its work by rendering frames.

## Set up by hand

These steps are for macOS with Homebrew.

1. Clone the repository and build the app:

   ```sh
   git clone https://github.com/tripplyons/meshframe.git
   cd meshframe
   brew install cmake ninja sdl3 luajit ffmpeg freetype libxml2 nlohmann-json fmt googletest pkgconf librsvg
   scripts/build-macos-app.sh
   ditto build-app/meshframe.app /Applications/meshframe.app
   ```

2. Put the CLI on your `PATH`:

   ```sh
   export PATH="/Applications/meshframe.app/Contents/MacOS:$PATH"
   ```

3. Link the agent skill into your agent's skills directory. For Claude Code:

   ```sh
   ln -s "$PWD/skills/meshframe" ~/.claude/skills/meshframe
   ```

## Documentation

- [Building meshframe](docs/building.md): build from source, optional
  transcription and denoise models, and the source layout.
- [Using the editor](docs/editor.md): spaces, views, fields, settings, and
  default keys.
- [Using the CLI](docs/cli.md): sessions, headless editing, batches, and
  recording cleanup.
- [Path animation](docs/path-animation.md): shapes, SVG import, stroke
  reveals, morphs, and motion paths.
- [Agent skill](skills/meshframe/SKILL.md): the full command and scripting
  guide for agents.
