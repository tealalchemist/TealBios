# Building TealBios

## Requirements

- Linux or WSL
- [PS2DEV](https://github.com/ps2dev/ps2dev) installed at `/usr/local/ps2dev`
- CMake 4.0 or newer, Ninja, and Python 3

## Build

```sh
python3 -m venv venv
venv/bin/python -m pip install -r requirements.txt
cmake --preset debug
cmake --build --preset debug
```

This writes two ROMs:

- `build/debug/TealBios.bin`, with the menu
- `build/debug/TealBios-headless.bin`, with no user interface (see the
  [README](README.md#headless-rom))

Use the `release` preset for a Release build. To build one module, name it in
lower case: `cmake --build --preset debug --target igreeting`.

## Test

```sh
ctest --preset debug
```

The tests need no original BIOS.

## Source layout

```
src/
  reset/      RESET, shared by both processors
  romver/     ROMVER, generated from romver.yml
  verstr/     VERSTR, generated from verstr.yml
  ee/         EE kernel, OSDSYS and loaders; shared/ holds the EE client library
  iop/        one directory per IOP module; abi.json lists their imports and exports
include/      headers, mirroring src/
res/          ROM manifest, fonts, audio and the intro scene
tools/        ROM packing and extraction (see tools/README.md)
tests/        host tests and module verifiers
cmake/        toolchains, linker scripts and the module list
```

`build/` holds generated files.
