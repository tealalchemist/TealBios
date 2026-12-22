# OSD fonts

`osd.yml` selects Zen Maru Gothic Regular and enables Japanese save titles. The standalone build stages the font asset
as `FONTM`
and places `ZenMaruGothic-OFL.txt` beside the ROM.

Generate the atlas and its glyph metadata directly with:

```sh
venv/bin/python tools/font res/fonts/osd.yml \
  --output-bin build/generated/osd-font.bin \
  --output-header build/generated/osd-font.h \
  --output-source build/generated/osd-font.c \
  --external-pixels
```

The atlas contains one palette index per pixel for the foreground glyphs
and the preblurred glow. OSDSYS loads the atlas from `rom0:FONTM` and sets
the GS palette at runtime. The asset also stores compact glyph masks for
the characters shared by CP932 and Zen Maru Gothic. OSDSYS adds the glyphs
used by visible save titles to the atlas as needed. The decoder uses the
full CP932 double-byte mapping independently of glyph coverage.

The button prompts come from the PlayStation and Xbox fonts of
[Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0,
see `kenney-input-prompts/License.txt`). `icon_glyphs` in `osd.yml` picks
each glyph by its name in the font's `_map.txt`. The PlayStation prompts
sit at U+F000 to U+F00A, outside the private-use range produced by the
card-title decoder, and the Xbox prompt for the same button sits 0x100
higher:

| Codepoint | PlayStation | Xbox (+0x100) |
|---|---|---|
| U+F000 | Square | X |
| U+F001 | Circle | B |
| U+F002 | Cross | A |
| U+F005, U+F006 | L1, R1 | LB, RB |
| U+F007, U+F008 | L2, R2 | LT, RT |
| U+F009 | Right stick | Right stick |
| U+F00A | Triangle | Y |

Hint text always uses the PlayStation codepoints. When the Button Prompts
setting is Xbox, OSDSYS swaps the labels of each pair in its glyph table.

The controller and memory card indicators (U+F003, U+F004) are sprites in
`controller/`, drawn to match the outline prompts. The controller is an
outline traced from the silhouette of Kenney's `controller_playstation2`
glyph. The memory card is TealBios's own drawing. Both were drawn at eight
times their size with a 9-pixel stroke and scaled down.
