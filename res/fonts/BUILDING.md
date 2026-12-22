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

The controller sprites are from [Kenney Input Prompts](https://kenney.nl/assets/input-prompts)
(CC0 1.0). The generator adds their alpha masks at U+F000 (Square),
U+F001 (Circle), U+F002 (Cross), and U+F00A (Triangle), outside the
private-use range produced by the card-title decoder.
The other controller sprites are TealBios's own drawings: L1, R1, L2 and
R2 (U+F005 to U+F008) and the right stick (U+F009), with labels cut out in
Zen Maru Gothic, and the controller and memory card indicators (U+F003,
U+F004).
