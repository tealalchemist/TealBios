# Legal notice

## No affiliation

TealBios and Teal Alchemist are not affiliated with, endorsed by, or sponsored
by Sony Group Corporation, Sony Interactive Entertainment Inc., or their
subsidiaries or affiliates.

PlayStation and PS2 are trademarks or registered trademarks of Sony Interactive
Entertainment Inc. MagicGate is a trademark of Sony Corporation. These marks
are used here only to describe compatibility.

## Purpose

TealBios is a replacement BIOS intended for PlayStation 2 emulators and
homebrew. It is not intended for use on Sony consoles.

## Development

TealBios was developed with AI assistance. The AI tools were permitted to
reference the original BIOS binary, including its disassembly, to understand its
behavior and interfaces. This project is not a "clean room" implementation.
Similarities to the original firmware can arise from conventional
implementations of simple routines, hardware constraints, or compatibility
requirements that limit implementation choices.

AI models may have been trained on confidential material. We review the code for
potential provenance issues, remove material where appropriate, and investigate
reports through the issue tracker.

We believe that studying the original BIOS for interoperability is fair use
under U.S. law. See *Sony Computer Entertainment, Inc. v. Connectix Corp.*, 203
F.3d 596 (9th Cir. 2000), and *Sega Enterprises Ltd. v. Accolade, Inc.*, 977
F.2d 1510 (9th Cir. 1992). Laws differ by jurisdiction. TealBios itself is based
in the United States.

## Original firmware

The TealBios release contains the standalone ROM. Building it requires no Sony
firmware image.

The TealBios OSDSYS uses its own interface assets, including an atlas generated
from Zen Maru Gothic.

## Content protection

The standalone ROM contains no security keys or tooling to decrypt KELF
(encrypted ELF) files.

For emulator compatibility, the SECRMAN stub reports memory-card authentication
success without performing authentication. Its other protected operations are
unavailable.

## License

Unless otherwise noted, original TealBios code is licensed under the MIT No
Attribution (`MIT-0`) license. See [LICENSE.txt](LICENSE.txt).

## Third-party material

Third-party material remains under its own license:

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

## Contributions

Do not submit Sony firmware, code copied or translated from it, leaked or
confidential material, PS2 SDK source code, cryptographic keys, or anything you
do not have the right to license.

Do not submit, link to, or reference decryption tools or copy protection
circumvention methods. These submissions, links, and references will be removed,
and contributors who post them will be banned from the repository without
warning or appeal.

## Contact

Please raise legal concerns through the project's issue tracker.
