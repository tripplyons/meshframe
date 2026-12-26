# Working on meshframe

See [Building meshframe](docs/building.md) for the build and the source layout.

## Share the machine

Several agents often work here at once, in worktrees of their own. A full test run, a long export and a
benchmark each want all cores and the GPU, so start them through `scripts/heavy.py`, which lets three of them
run at a time on the whole machine:

```sh
scripts/heavy.py bin/standalone/meshframe-cli --project video.mfproj export video.mp4 wait=true
scripts/heavy.py --alone COMMAND        # for timings: nothing else under heavy.py runs meanwhile
```

- `bench/run.sh` does this by itself. Builds, `frame` and `sheet` are short and need no place.
- To look at a change, export only the seconds that show it, with `start=` and `end=`, and with `motionBlur=8`. Export
  the whole demo only when the result will be kept.
- Time things once, when the work is done, not after every step. Go by user + system time as well as by the
  time to wait, and take old and new in turn.

## Tests

```sh
scripts/test.sh -k "a matte"    # tests with this in their name, while you work on something
scripts/test.sh --quick         # all but the slow ones, after each change that builds
scripts/test.sh                 # all, before you commit or hand over work
```

- `blood test mf.model` does not run just the tests in `mf.model`, but every test that reaches it, which is most
  of them. Use `-k`.
- Tag a test `@tag("slow")` when it takes more than about a second of all cores. Never leave the slow ones out
  of the last run.

## Merging the work of several agents

- Merge all branches that are ready, then build and run all tests once. Only when that fails, go through the
  merges to find which one broke it.
- Do not run the tests again for a branch that fast-forwards: its agent ran them on the same files.
- When a branch is merged and its agent is done, take its worktree away with `git worktree remove`. Blood keeps the
  build files, hundreds of MB for each worktree, in `~/.cache/blood/v1/ws`, where that command and
  `blood cache prune` leave them. Delete them too, with the worktree's full path as `tree`:

  ```sh
  tree=/full/path/of/worktree
  grep -lE "\"physical_path\":\"$tree(/\.test|/\.standalone/package)?\"" ~/.cache/blood/v1/ws/*/origin | xargs -n1 dirname | xargs rm -rf
  ```
