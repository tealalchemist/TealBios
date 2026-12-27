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

See [LEGAL.md](LEGAL.md) for affiliation, development, and licensing.

## Building

See [BUILDING.md](BUILDING.md). Code conventions are in
[CODE_STYLE.md](CODE_STYLE.md), and [CONTRIBUTING.md](CONTRIBUTING.md)
covers bug reports and merge requests.

## Credits

- **[DobieStation](https://github.com/PSI-Rockin/DobieStation):** the PS2
  emulator TealBios is developed and tested with.
- **[PS2tek](https://psi-rockin.github.io/ps2tek/):** PS2 hardware
  documentation, used as a reference throughout development.

Third-party material included in TealBios remains under its own license:

- **Zen Maru Gothic:** SIL Open Font License 1.1. Its glyphs are rasterized
  into the system ROM. See [its license](res/fonts/zen-maru-gothic/OFL.txt).
- **VSCO 2 Community Edition:** CC0 1.0. The intro uses edited cello and
  violin recordings. See [source recordings](res/audio/README.md) and the
  [license](res/audio/VSCO-2-CE-CC0.txt).
- **Retractable Pen Click In Out** by dslrguide is licensed under CC0 1.0 and
  used for menu cues. See the [audio sources](res/audio/README.md).
- **Kenney Input Prompts:** CC0 1.0. The PlayStation and Xbox button prompt
  fonts in `res/fonts/kenney-input-prompts/` come from
  [Input Prompts](https://kenney.nl/assets/input-prompts), and their glyphs
  are rasterized into the OSD font. See the [font notes](res/fonts/BUILDING.md).

## License

TealBios is licensed under [MIT No Attribution](LICENSE.txt). Credit is appreciated and optional.

See [LEGAL.md](LEGAL.md) for provenance, and [Credits](#credits) for third-party material.
