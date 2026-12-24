# Working on meshframe

See [Building meshframe](docs/building.md) for the build and the source layout.

## Share the machine

Several agents often work here at once, in worktrees of their own. A full test run, a long export and a
benchmark each want all cores and the GPU, so start them through `scripts/heavy.py`, which lets three of them
run at a time on the whole machine:

```sh
scripts/heavy.py bin/meshframe-cli --project video.mfproj export video.mp4 wait=true
scripts/heavy.py --alone COMMAND        # for timings: nothing else under heavy.py runs meanwhile
```

- `bench/run.sh` does this by itself. Builds, `frame` and `sheet` are short and need no place.
- Time things once, when the work is done, not after every step. Go by user + system time as well as by the
  time to wait, and take old and new in turn.
