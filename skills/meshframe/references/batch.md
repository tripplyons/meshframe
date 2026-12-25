# Many videos from one script

A script can ask for its values: a name, a color, a format. Then one script makes a video for each row
of a table.

```lua
local name  = mf.param('name', 'Ada')
local color = mf.param('color', '#ff4b1f', {about = 'Brand color'})
local size  = mf.param('format', 'wide', {choices = {'wide', 'tall'}})

mf.project{width = size == 'wide' and 1920 or 1080, height = size == 'wide' and 1080 or 1920, fps = 30}
```

```sh
meshframe-cli build card.lua params='{"name":"Grace"}'
meshframe-cli --project card.mfproj sheet variants.png rows=people.csv
meshframe-cli --project card.mfproj export 'out/{name}.mp4' rows=people.csv lufs=-14 wait=true
```

`examples/cards.lua` with `examples/cards.csv` fits its layout to long names and to two formats.

## Declaring params

`mf.param(name, default, options)` returns the value to use. Call it at the top, before `mf.project`,
and anything can follow from it: the size, the theme, the music, which scenes there are and how long,
and which files are imported. A name has letters, digits, `_` and `-`, and starts with a letter or `_`.
`index` is taken. Declaring a name again with other settings is an error.

The kind follows from the default, or from `kind`:

| Kind | From a default such as | Takes |
| --- | --- | --- |
| `text` | `'Ada'` | any text; numbers become text |
| `number` | `3` | a number, limited by `min`, `max`, and `whole = true` |
| `bool` | `true` | `true`, `yes`, `on`, `1`, `false`, `no`, `off`, `0` |
| `color` | `'#ff4b1f'` | hex digits: `#rrggbb`, `#rrggbbaa`, `#rgb`, with or without the `#` (as a default, `#fff` needs `kind = 'color'`) |
| `choice` | any, with `choices = {'wide', 'tall'}` | one of the choices |
| `file` | only with `kind = 'file'` | the path of a file that is there |
| `list` | `{'a', 'b'}` | texts, or numbers when the default has numbers; in a cell or a pair, `a;b;c` |

`about` is a line of help. `meshframe-cli params card.lua` lists what a script declares, with
its kinds, values, defaults, choices, and lines, and needs no project. `--project card.mfproj params` lists a project's.
Add `--json` before the command for JSON.

Paths start from the script's folder. Those in a table or a `@FILE.json` start from the folder of that file.
A `file` param gives the script a path that `mf.import`, `mf.data`, and the rest take as it is.

## Setting values

`params=` takes a JSON object, pairs such as `params='name=Grace, format=tall'`, or a file with an object,
`params=@values.json`. In pairs, a comma belongs to the value unless `NAME=` follows it. Names
that the script does not have, and values it cannot take, are errors that say what it does take.

- **`build`** keeps the values in the project, as part of the same undo step. A later `build` without `params`
  goes back to the defaults.
- **`frame`, `sheet`, `check`, and `export`** use them for that one command, over the values that the project keeps.
  The project stays as it is.

## Tables

`rows=FILE` takes `.csv`, `.tsv`, or `.json` (a list of objects, or an object with such a list as `rows`). The columns are
the params' names. An empty cell, or a missing key, means the default,
also when the project keeps another value. Write `""` for an empty text.
Cells stay as they are written, so `007` keeps its zeros. Values in `params=` hold for every row that
does not have its own.

All rows are checked before anything is drawn: the columns, every value, and every output name. One bad
row stops the batch before it starts, and the error lists what is wrong by row.

- `ignoreColumns=email,notes` leaves out columns that are no params. `*` leaves out all of them.
- `only=3`, `only=2-5`, `only=1,4-6` and `only=format=tall` choose rows. Rows count from 1, without the
  line of names.

## Looking at every variant

```sh
meshframe-cli --project card.mfproj sheet variants.png rows=people.csv time=2.5
meshframe-cli --project card.mfproj sheet variants.png rows=people.csv time=1,4 only=format=tall
meshframe-cli --project card.mfproj check rows=people.csv
```

`sheet` draws each row at `time`, or 60% of the way through, with the row's number and name under it.
With several times, each row has a line of its own. `check` runs on every row and puts `row` and `rowName`
on each issue. Do both before an export: long names, empty values, and the other format are
where a layout breaks. `measure(text, options)` in the script tells how much room a text takes. Leave 5% to spare:
in small previews text can be about 1% wider, and a line that only just fits breaks.

## Exporting

The path names each video. `{name}` stands for a param or a column, ignored ones too, and `{index}` for the row's number.
In values, characters that a file name cannot have become `-`, and no value can lead to another folder. Two rows with
the same output are an error. Folders are made. All other options of `export` apply to every row.
`export` with `params` and without `rows` fills in the names as well.

Rows are exported one after another. When one fails, the others go on. The reply and `manifest.json`
have for each row its `values`, `output`, `status` (`done`, `failed`, `skipped`, or `canceled`),
`seconds`, `error`, and `problems`. The CLI exits with 1 when a row failed.

- The manifest goes to the first folder of the path without a `{name}`; `manifest=PATH` puts it elsewhere. It is
  written after each row. With `only`, it keeps the entries of the other rows.
- A video is written as `.NAME.partial.mp4` and gets its name when it is done. A file under its own name is always whole,
  so after a stop, run the same command with `skipExisting=true`.
- `skipExisting=true` goes by the file's name alone. After you change the script or a row, leave it out, or choose
  the changed rows with `only`.
- In a session, without `wait=true`, `export.status` has the progress of the whole batch and `export.cancel` ends it. Finished videos stay.
