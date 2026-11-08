# Using the editor

```sh
./build/meshframe [--settings FILE] [--socket PATH] [PROJECT.mfproj]
```

## Layout

The window has 10 spaces, like i3 workspaces. Each space has a layout preset
and remembers which view each pane shows. The status bar at the bottom has
the space buttons, the layout picker, the menu, the project name, and the
time. Each pane header has a view picker. Drag the borders between panes to
resize them. Cmd+K opens the command palette, which finds any action by
name and shows its keys. The menu lists recent projects, and an empty
timeline or media view offers buttons to import media or open a project.

Views: preview, timeline, media, inspector, video effects, audio effects,
transition curves, script, reactive graph, audio meters, scopes, console,
history, export, and settings.

While a project has unsaved changes, the editor keeps a copy of it in
`recovery/` next to the settings file, at most every 10 seconds. If the editor
does not quit normally, the next launch offers to restore the copy.

## Fields

The UI follows Blender's default dark theme and widget metrics, and the fields
work like Blender's:

- Drag a number field to change its value. The cursor hides while you drag
  and does not stop at the window edge. Hold Shift for steps 10 times finer.
  Hold Ctrl to snap to multiples of 10 steps. Press Escape to restore the
  value from before the drag.
- Click the arrow at either end of a number field to step the value down or
  up. Click elsewhere in the field to type a value. Fields accept math, such
  as `2*pi` or `1920/2`, and ignore the field's unit, such as `px`.
- Type while a menu is open to filter its items. An item matches when the
  text is part of its name or when each typed word starts a word of the name
  in order, so `sa as` finds "Save as".
- Click a panel header in the inspector, effects, and settings views to
  collapse or expand the panel.
- The inspector shows readable property names, such as "Motion progress".
  Hover a name to see the name that scripts and the CLI use, such as
  `motionProgress`.
- Each property gets a widget that fits its value. A choice shows as
  segmented buttons when every option fits the row, and as a dropdown when
  they do not. A value in a short range, such as opacity, fills its field to
  show where it is in the range. `motionRotate` is a checkbox. `parent`,
  `generator`, and `synth` list the clips or script functions that you can
  pick. Click `...` beside `font` or the denoise `model` to choose a file.
- Click the arrow beside the project frame rate or sample rate to pick a
  common value, such as 29.97 fps or 48000 Hz.

## Settings

You can change every color, the fonts, the scale, and every key binding in
the settings view (Cmd+,). Settings are saved to `settings.json` in the SDL
preference directory (`~/Library/Application Support/meshframe/meshframe/` on
macOS) or to the path in `MESHFRAME_SETTINGS`. A settings file from an older
version keeps its saved font sizes. Click "Reset interface" to use the new
defaults.

The UI uses the bundled Inter and JetBrains Mono fonts, both under the SIL Open
Font License (see `assets/fonts/`). The editor draws the UI with the SDL3 GPU
API. When no GPU device is available, it draws with a CPU raster instead. Set
`MESHFRAME_UI_RENDERER=cpu` to use the CPU raster on any machine.

## Default keys

| Keys | Action |
| --- | --- |
| Cmd+1 … Cmd+0 | Switch to space 1–10 |
| Cmd+Option+1 … Cmd+Option+0 | Swap the current space with that space and follow it |
| Space | Play or pause |
| Left, Right | Previous or next frame |
| Shift+Left, Shift+Right | Back or forward one second |
| Home, End | Go to start or end |
| Option+Left, Option+Right | Previous or next marker |
| M | Add a marker at the playhead |
| Cmd+L | Toggle loop |
| Cmd+Z, Cmd+Shift+Z | Undo, redo |
| Cmd+B | Split at the playhead |
| Backspace, Delete | Delete the selection |
| Cmd+A, Escape | Select all clips, clear the selection |
| Cmd+N, Cmd+O, Cmd+S, Cmd+Shift+S | New, open, save, save as |
| Cmd+I | Import media |
| Cmd+E | Show export |
| Cmd+=, Cmd+- | Zoom the timeline in or out |
| Shift+Z | Fit the timeline to the project |
| Cmd+Enter | Apply the script |
| Cmd+K | Command palette |
| Cmd+, | Show settings |
| Cmd+Q | Quit |
