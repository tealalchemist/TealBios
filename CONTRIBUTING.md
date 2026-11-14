# Contributing

Thanks for helping out. Bug reports and merge requests are both welcome.

## Reporting a bug

Open an issue with:

- the game and its serial number (for example SLUS-20194)
- the emulator and its version
- what happened, and the EE and IOP console logs if you can get them

If a game won't boot, try `TealBios-headless.bin` too. Its screen color
names the reason; see [Headless ROM](README.md#headless-rom).

## Sending changes

1. Build and test as described in [BUILDING.md](BUILDING.md). `ctest` must
   pass.
2. Follow [CODE_STYLE.md](CODE_STYLE.md).
3. Keep each merge request to one change, and say in the description which
   games or emulators you tested with.

TealBios is only tested on emulators, so please don't report real-hardware
results as bugs.

## What can't be accepted

No Sony firmware, code copied or translated from it, SDK sources, keys, or
decryption tools. The full list is in
[LEGAL.md](LEGAL.md#contributions).
