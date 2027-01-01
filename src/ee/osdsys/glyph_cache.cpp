// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/glyph_cache.hpp>

#include <ee/osdsys/panic.hpp>
#include <ee/osdsys/texture.hpp>
#include <ipc/osd_status.h>

static_assert(FONT_PIXEL_FORMAT == FONT_PIXEL_FORMAT_SPLIT4);
static_assert(glyph_slot_count > FONT_GLYPH_COUNT && glyph_slot_count < 0xffff);
static_assert((glyph_bucket_count & (glyph_bucket_count - 1)) == 0);

// The font holds the PlayStation button prompts at U+F000 to U+F0FF and the
// Xbox prompt for the same button 0x100 higher.
static constexpr u32 prompt_first = 0xf000;
static constexpr u32 prompt_end = 0xf200;
static constexpr u32 prompt_alternate = 0x100;
// OSD_HINT_CONFIRM and OSD_HINT_BACK, and the cross and circle prompts in
// res/fonts/osd.yml that they stand for.
static constexpr u32 confirm_codepoint = 0xf0f0;
static constexpr u32 back_codepoint = 0xf0f1;
static constexpr u32 cross_codepoint = 0xf002;
static constexpr u32 circle_codepoint = 0xf001;
static constexpr u16 no_cell = 0xffff;
static constexpr u32 replacement_codepoint = 0xfffd;

static constexpr u32 cell_bytes = FONT_CELL_STRIDE_X * FONT_CELL_STRIDE_Y / 2;
static constexpr u32 mask_bytes = (FONT_CELL_WIDTH * FONT_CELL_HEIGHT + 1) / 2;
static_assert(cell_bytes % 16 == 0);

static u32 Bucket(u32 codepoint)
{
    return (codepoint ^ (codepoint >> 10)) & (glyph_bucket_count - 1);
}

static u32 FindBankGlyph(u32 codepoint)
{
    u32 first = 0;
    u32 end = FONT_BANK_GLYPHS;

    while (first < end)
    {
        const u32 middle = (first + end) / 2;

        if (osd_font_pixels_supplemental_codes[middle] < codepoint)
        {
            first = middle + 1;
        }
        else
        {
            end = middle;
        }
    }

    if (first == FONT_BANK_GLYPHS || osd_font_pixels_supplemental_codes[first] != codepoint)
    {
        return FONT_BANK_GLYPHS;
    }

    return first;
}

static Texture AtlasPlane(u32 atlas_address, gs_pixel_format format)
{
    return Texture{FONT_ATLAS_WIDTH, glyph_atlas_height, format, atlas_address};
}

void GlyphCache::Initialize(const u8* asset, u32 atlas_address)
{
    m_asset = asset;
    m_atlas_address = atlas_address;
    m_frame = 0;
    m_filled = FONT_GLYPH_COUNT;
    m_xbox = false;
    m_confirm_circle = false;

    for (u32 bucket = 0; bucket < glyph_bucket_count; ++bucket)
    {
        m_buckets[bucket] = no_cell;
    }

    for (u32 cell = 0; cell < FONT_GLYPH_COUNT; ++cell)
    {
        m_advances[cell] = osd_font_pixels_advances[cell];
        m_last_used[cell] = 0;
        Insert(cell, osd_font_pixels_codepoints[cell]);
    }

    m_replacement = Lookup(replacement_codepoint);
}

void GlyphCache::UploadBaseGlyphs() const
{
    const bool uploaded =
        AtlasPlane(m_atlas_address, GS_PSMT4HL).UploadRows(m_asset, 0, FONT_BASE_HEIGHT)
        && AtlasPlane(m_atlas_address, GS_PSMT4HH).UploadRows(m_asset + FONT_PLANE_BYTES, 0,
                                                             FONT_BASE_HEIGHT);

    if (!uploaded)
    {
        panic("Failed to upload the font");
    }
}

void GlyphCache::SetButtonStyle(u32 style)
{
    m_xbox = style == OSD_BUTTONS_XBOX;
}

void GlyphCache::SetConfirmButton(bool circle)
{
    m_confirm_circle = circle;
}

void GlyphCache::BeginFrame()
{
    ++m_frame;
}

s32 GlyphCache::Find(u32 codepoint)
{
    if (codepoint == confirm_codepoint || codepoint == back_codepoint)
    {
        const bool cross = (codepoint == confirm_codepoint) != m_confirm_circle;
        codepoint = circle_codepoint;

        if (cross)
        {
            codepoint = cross_codepoint;
        }
    }

    // Hint text names the PlayStation prompts; the Xbox style draws the
    // prompt for the same button instead.
    if (m_xbox && codepoint >= prompt_first && codepoint < prompt_end)
    {
        const u32 partner = codepoint ^ prompt_alternate;

        if (Lookup(partner) >= 0)
        {
            codepoint = partner;
        }
    }

    s32 found = Lookup(codepoint);

    if (found < 0)
    {
        const u32 bank_index = FindBankGlyph(codepoint);

        if (bank_index == FONT_BANK_GLYPHS)
        {
            return m_replacement;
        }

        u32 cell = m_filled;

        if (m_filled < glyph_slot_count)
        {
            ++m_filled;
        }
        else
        {
            cell = LeastRecentlyUsed();
            Remove(cell);
        }

        LoadGlyph(cell, bank_index);
        m_advances[cell] = osd_font_pixels_supplemental_advances[bank_index];
        Insert(cell, codepoint);
        found = static_cast<s32>(cell);
    }

    m_last_used[found] = m_frame;
    return found;
}

u8 GlyphCache::Advance(u32 cell) const
{
    return m_advances[cell];
}

s32 GlyphCache::Lookup(u32 codepoint) const
{
    for (u16 cell = m_buckets[Bucket(codepoint)]; cell != no_cell; cell = m_next[cell])
    {
        if (m_codepoints[cell] == codepoint)
        {
            return cell;
        }
    }

    return -1;
}

void GlyphCache::Insert(u32 cell, u32 codepoint)
{
    const u32 bucket = Bucket(codepoint);
    m_codepoints[cell] = codepoint;
    m_next[cell] = m_buckets[bucket];
    m_buckets[bucket] = static_cast<u16>(cell);
}

void GlyphCache::Remove(u32 cell)
{
    u16* link = &m_buckets[Bucket(m_codepoints[cell])];

    while (*link != cell)
    {
        link = &m_next[*link];
    }

    *link = m_next[cell];
}

// Only bank glyphs are evicted; the base glyphs stay.
u32 GlyphCache::LeastRecentlyUsed() const
{
    u32 oldest = FONT_GLYPH_COUNT;

    for (u32 cell = FONT_GLYPH_COUNT + 1; cell < glyph_slot_count; ++cell)
    {
        if (m_last_used[cell] < m_last_used[oldest])
        {
            oldest = cell;
        }
    }

    return oldest;
}

static void SetNibble(u8* cell, u32 x, u32 y, u32 value)
{
    const u32 pixel = y * FONT_CELL_STRIDE_X + x;
    const u32 shift = (pixel & 1) * 4;
    cell[pixel / 2] = static_cast<u8>((cell[pixel / 2] & ~(0xfu << shift)) | (value << shift));
}

// Expands a bank mask into the cell's body nibbles, blurs it into the glow
// nibbles and uploads both planes.
void GlyphCache::LoadGlyph(u32 cell, u32 bank_index) const
{
    constexpr u32 padding = FONT_GLOW_PADDING;
    constexpr u32 glow_width = FONT_CELL_WIDTH + padding * 2;
    constexpr u32 glow_height = FONT_CELL_HEIGHT + padding * 2;
    constexpr u32 weights[] = {1, 4, 6, 4, 1};
    // The blur's weights total 16 on each axis.
    constexpr u32 blur_scale = 255 * 16 * 16;
    const u8* mask = m_asset + FONT_BASE_BYTES + bank_index * mask_bytes;
    alignas(16) u8 body[cell_bytes] = {};
    alignas(16) u8 glow[cell_bytes] = {};
    u8 coverage[FONT_CELL_HEIGHT][glow_width] = {};
    u16 horizontal[FONT_CELL_HEIGHT][glow_width];

    for (u32 y = 0; y < FONT_CELL_HEIGHT; ++y)
    {
        for (u32 x = 0; x < FONT_CELL_WIDTH; ++x)
        {
            const u32 pixel = y * FONT_CELL_WIDTH + x;
            const u32 value = (mask[pixel / 2] >> ((pixel & 1) * 4)) & 15;
            coverage[y][x + padding] = value * 17;
            SetNibble(body, x + padding, y + padding, value);
        }

        for (s32 x = 0; x < static_cast<s32>(glow_width); ++x)
        {
            u32 sum = 0;

            for (s32 tap = -2; tap <= 2; ++tap)
            {
                if (x + tap >= 0 && x + tap < static_cast<s32>(glow_width))
                {
                    sum += coverage[y][x + tap] * weights[tap + 2];
                }
            }

            horizontal[y][x] = sum;
        }
    }

    for (s32 y = 0; y < static_cast<s32>(glow_height); ++y)
    {
        for (u32 x = 0; x < glow_width; ++x)
        {
            u32 sum = 0;

            for (s32 tap = -2; tap <= 2; ++tap)
            {
                const s32 row = y + tap - static_cast<s32>(padding);

                if (row >= 0 && row < FONT_CELL_HEIGHT)
                {
                    sum += horizontal[row][x] * weights[tap + 2];
                }
            }

            SetNibble(glow, x, y, (sum * 15 + blur_scale / 2) / blur_scale);
        }
    }

    const u16 x = cell % FONT_ATLAS_COLUMNS * FONT_CELL_STRIDE_X;
    const u16 y = cell / FONT_ATLAS_COLUMNS * FONT_CELL_STRIDE_Y;
    const bool uploaded =
        AtlasPlane(m_atlas_address, GS_PSMT4HL).UploadRect(body, x, y, FONT_CELL_STRIDE_X,
                                                           FONT_CELL_STRIDE_Y)
        && AtlasPlane(m_atlas_address, GS_PSMT4HH).UploadRect(glow, x, y, FONT_CELL_STRIDE_X,
                                                              FONT_CELL_STRIDE_Y);

    if (!uploaded)
    {
        panic("Failed to upload a glyph");
    }
}
