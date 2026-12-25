# HarfBuzz

`src` and `COPYING` are from HarfBuzz 15.2.0, put here by `scripts/vendor-harfbuzz.sh`, which has the address and
SHA-256 of the release. Do not edit them: run the script. Its license is in `COPYING`, and more in
[Third-party material](../../docs/third-party.md).

The files beside `src` are meshframe's:

- `config.h` leaves out what meshframe does not use.
- Each `.cc` is a part of HarfBuzz, so that they compile at the same time.
- `no_exceptions.c` keeps the C++ runtime out of the program.
