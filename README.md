# TealBios

![TealBios](res/TealBios.webp)

Download TealBios, set it up in PCSX2 and check game compatibility at
[tealbios.com](https://tealbios.com).

## What is TealBios?

TealBios is a free and open source PS2 bios reimplementation.

In practical terms, this means you are free to use it with LLE-style
(low-level emulation) emulators without needing to dump a bios from
your PlayStation 2. It reimplements most of the bios with some exceptions
like the DVD player, HDD support and PSX compatibility.

TealBios is built in two versions. `TealBios.bin` has a menu. The headless
`TealBios-headless.bin` has no user interface; see [Headless ROM](#headless-rom).

DO NOT use TealBios to flash a real PlayStation 2.
It is designed only for emulation.

## Headless ROM

The headless ROM is meant for emulator development and automated tests. It
boots the inserted disc, ignoring saved settings, and checks the drive about
twice a second, so a disc inserted later also boots. When it can't boot, it
fills the screen with a color and logs the reason to the EE console:

| Screen  | Console message                        | Meaning                                             |
|---------|----------------------------------------|-----------------------------------------------------|
| Black   | `Disc detected; waiting for the drive` | Starting up, or the drive is reading a new disc.    |
| Red     | `No disc; waiting for one`             | No disc is inserted. Polling continues.             |
| Orange  | `Disc type 0x… is not a PS2 disc`      | A PS1, DVD video, or audio disc.                    |
| Magenta | `No BOOT2 path in SYSTEM.CNF`          | SYSTEM.CNF is missing, unreadable, or has no BOOT2. |
| Yellow  | `Could not start the disc program`     | The kernel's LoadExecPS2 returned.                  |
| Purple  | `CDVD drive status unavailable`        | The CDVD status RPC failed.                         |

A disc that fails keeps its color until the drive reports a change, such as
removing it.

## Legal and content protection

See [LEGAL.md](LEGAL.md) for affiliation, development, licensing, and
third-party notices.

## Building

See [BUILDING.md](BUILDING.md). Code conventions are in
[CODE_STYLE.md](CODE_STYLE.md), and [CONTRIBUTING.md](CONTRIBUTING.md)
covers bug reports and merge requests.

## License

TealBios is licensed under [MIT No Attribution](LICENSE.txt). Credit is appreciated and optional.

See [LEGAL.md](LEGAL.md) for provenance and third-party notices.
