// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/osdsys/osd_font.h>

// The font atlas lives in the alpha byte of both framebuffers, which are drawn
// as PSMCT24 and so never write it. Each glyph cell holds the glyph's body in
// the low nibble (PSMT4HL) and its glow in the high nibble (PSMT4HH). The
// framebuffers are contiguous, so the atlas spans the rows of both.
inline constexpr u16 glyph_atlas_height = 960;
inline constexpr u32 glyph_slot_count =
    FONT_ATLAS_COLUMNS * (glyph_atlas_height / FONT_CELL_STRIDE_Y);
inline constexpr u32 glyph_bucket_count = 1024;

// The glyphs in the atlas: the font's own glyphs, uploaded once, and glyphs
// from the ROM bank, loaded into the remaining cells as text needs them.
class GlyphCache
{
public:
    // asset is the FONTM file: the base glyph planes, then the bank. The atlas
    // starts at atlas_address.
    void Initialize(const u8* asset, u32 atlas_address);
    // Uploads the base glyphs. Call after the GS is reset.
    void UploadBaseGlyphs() const;
    // OSD_BUTTONS_PLAYSTATION or OSD_BUTTONS_XBOX prompts in hint text.
    void SetButtonStyle(u32 style);
    // Whether hint text's confirm button is circle, and back is cross.
    void SetConfirmButton(bool circle);
    // Marks the glyphs used from here on as used this frame.
    void BeginFrame();
    // The cell holding codepoint. A bank glyph not in the atlas is loaded into
    // a free cell, or the least recently used one. A glyph the font lacks
    // gives the replacement glyph, or -1 if there is none.
    s32 Find(u32 codepoint);
    u8 Advance(u32 cell) const;

private:
    s32 Lookup(u32 codepoint) const;
    void Insert(u32 cell, u32 codepoint);
    void Remove(u32 cell);
    u32 LeastRecentlyUsed() const;
    void LoadGlyph(u32 cell, u32 bank_index) const;

    const u8* m_asset;
    u32 m_atlas_address;
    u32 m_frame;
    u32 m_filled;
    s32 m_replacement;
    bool m_xbox;
    bool m_confirm_circle;
    u32 m_codepoints[glyph_slot_count];
    u32 m_last_used[glyph_slot_count];
    u16 m_next[glyph_slot_count];
    u16 m_buckets[glyph_bucket_count];
    u8 m_advances[glyph_slot_count];
};
