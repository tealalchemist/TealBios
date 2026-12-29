// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/renderer.hpp>

#include <common/log.h>
#include <ee/runtime/memory.h>
#include <ee/hw/addresses.h>
#include <ee/hw/gif.h>
#include <ee/hw/gs.h>
#include <ee/shared/gif.h>

#include <ee/osdsys/draw.hpp>
#include <ee/osdsys/font.hpp>
#include <ee/osdsys/panic.hpp>
#include <ee/osdsys/texture.hpp>
#include <ee/osdsys/strings.hpp>
#include <ipc/osd_status.h>

Renderer* g_renderer = nullptr;

// The font holds the PlayStation button prompts at U+F000 to U+F0FF and the
// Xbox prompt for the same button 0x100 higher.
static constexpr u32 prompt_first = 0xf000;
static constexpr u32 prompt_end = 0xf200;
static constexpr u32 prompt_alternate = 0x100;

static void LogVramAllocation([[maybe_unused]] const char *name,
                       [[maybe_unused]] const VramAllocation& allocation)
{
    log_debug("VRAM %s address=%u size=%u",
              name, allocation.m_address, allocation.m_size);
}

void Renderer::InitializeVramLayout()
{
    const auto& display = Display();
    VramLayout layout;
    m_framebuffers[0] = layout.Allocate(
        display.width, display.height, GS_PSMCT32, VramLayout::PageAlignment);
    m_framebuffers[1] = layout.Allocate(
        display.width, display.height, GS_PSMCT32, VramLayout::PageAlignment);
    // PSMZ16 pages are 64 pixels tall. Reserve the full final page row.
    const u32 depth_height = (display.height + 63u) & ~63u;
    m_depth_buffer = layout.Allocate(
        display.width, depth_height, display.depth_format, VramLayout::PageAlignment);

    if (layout.Exhausted() || !m_framebuffers[0].IsValid())
    {
        panic("GS VRAM layout exhausted");
    }

    if (!m_framebuffers[1].IsValid() || !m_depth_buffer.IsValid())
    {
        panic("GS VRAM layout exhausted");
    }

    m_transient_vram_base = layout.Used();
    m_transient_vram.Reset(m_transient_vram_base);

    LogVramAllocation("framebuffer-0", m_framebuffers[0]);
    LogVramAllocation("framebuffer-1", m_framebuffers[1]);
    LogVramAllocation("depth", m_depth_buffer);
    log_debug("Transient VRAM=%u", m_transient_vram.Available());
}

static void BuildFontClut(u32 *clut, Color glow_color, u8 glow_intensity)
{
    for (u32 index = 0; index < 256; ++index)
    {
        u32 color = 0;

        if (index != 0 && index < 128)
        {
            const u32 alpha = index * glow_intensity / 128;
            color = glow_color.m_red | (glow_color.m_green << 8)
                  | (glow_color.m_blue << 16) | (alpha << 24);
        }
        else if (index > 128)
        {
            const u32 alpha = index - 128;
            color = 0x00ffffff | (alpha << 24);
        }

        const u32 physical_index = (index & ~0x18u)
                                | ((index & 0x08u) << 1)
                                | ((index & 0x10u) >> 1);
        clut[physical_index] = color;
    }
}

Font Renderer::UploadFont(Color glow_color, u8 glow_intensity)
{
    alignas(16) u32 clut[256];
    BuildFontClut(clut, glow_color, glow_intensity);

    const Texture atlas{FONT_ATLAS_WIDTH, FONT_ATLAS_HEIGHT, GS_PSMT8,
                        m_font_atlas_allocation.m_address};
    const u16 foreground_rows = (m_font_glyph_count + FONT_ATLAS_COLUMNS - 1)
                              / FONT_ATLAS_COLUMNS * FONT_CELL_HEIGHT;
    const u16 glow_rows = (m_font_glyph_count + FONT_GLOW_ATLAS_COLUMNS - 1)
                        / FONT_GLOW_ATLAS_COLUMNS * FONT_GLOW_CELL_HEIGHT;
    const u8* glow_pixels = m_font_atlas + FONT_ATLAS_WIDTH * FONT_GLOW_ATLAS_Y;
    bool uploaded = atlas.UploadRows(m_font_atlas, 0, foreground_rows);

    if (uploaded)
    {
        uploaded = atlas.UploadRows(glow_pixels, FONT_GLOW_ATLAS_Y, glow_rows);
    }

    if (uploaded)
    {
        uploaded = Texture::UploadClut(clut, m_font_clut_allocation.m_address);
    }

    if (!uploaded)
    {
        panic("Failed to upload frame font");
    }

    return
    {
        .m_texture_address = m_font_atlas_allocation.m_address,
        .m_clut_address = m_font_clut_allocation.m_address,
        .m_atlas_width = FONT_ATLAS_WIDTH,
        .m_atlas_height = FONT_ATLAS_HEIGHT,
        .m_cell_width = FONT_CELL_WIDTH,
        .m_cell_height = FONT_CELL_HEIGHT,
        .m_columns = FONT_ATLAS_COLUMNS,
        .m_glow_atlas_y = FONT_GLOW_ATLAS_Y,
        .m_glow_cell_width = FONT_GLOW_CELL_WIDTH,
        .m_glow_cell_height = FONT_GLOW_CELL_HEIGHT,
        .m_glow_columns = FONT_GLOW_ATLAS_COLUMNS,
        .m_glyph_count = m_font_glyph_count,
        .m_vertical_scale = 1,
        .m_texture_format = GS_PSMT8,
        .m_glow_padding = FONT_GLOW_PADDING,
        .m_advances = m_font_advances,
        .m_codepoints = m_font_codepoints,
    };
}

void Renderer::LoadFont(const u8* asset)
{
    // FILEIO writes directly to EE memory through SIF DMA.
    const auto* source = static_cast<const u8*>(ee_uncached(asset));
    constexpr u32 foreground_bytes = FONT_ATLAS_WIDTH * FONT_BASE_HEIGHT;

    memcpy(m_font_atlas, source, foreground_bytes);

    for (u32 index = foreground_bytes; index < FONT_BASE_BYTES; ++index)
    {
        m_font_atlas[FONT_ATLAS_WIDTH * FONT_GLOW_ATLAS_Y + index - foreground_bytes] =
            source[index];
    }

    // Keep using the uncached alias for DMA-populated glyph masks.
    m_font_bank = source + FONT_BASE_BYTES;

    for (u32 glyph = 0; glyph < FONT_GLYPH_COUNT; ++glyph)
    {
        m_font_codepoints[glyph] = osd_font_pixels_codepoints[glyph];
        m_font_advances[glyph] = osd_font_pixels_advances[glyph];
    }

    ClearFontCache();
}

static bool HasBaseGlyph(u32 codepoint)
{
    for (u32 glyph = 0; glyph < FONT_GLYPH_COUNT; ++glyph)
    {
        if (osd_font_pixels_codepoints[glyph] == codepoint)
        {
            return true;
        }
    }

    return false;
}

void Renderer::SetButtonStyle(u32 style)
{
    const bool xbox = style == OSD_BUTTONS_XBOX;

    // Swap the labels of each prompt pair, so the hint text keeps naming
    // U+F0xx and draws the chosen style. Glyphs without a pair stay put.
    for (u32 glyph = 0; glyph < FONT_GLYPH_COUNT; ++glyph)
    {
        const u32 codepoint = osd_font_pixels_codepoints[glyph];
        const u32 partner = codepoint ^ prompt_alternate;
        const bool prompt = codepoint >= prompt_first && codepoint < prompt_end;
        m_font_codepoints[glyph] = codepoint;

        if (xbox && prompt && HasBaseGlyph(partner))
        {
            m_font_codepoints[glyph] = partner;
        }
    }
}

void Renderer::ClearFontCache()
{
    m_font_glyph_count = FONT_GLYPH_COUNT;
}

static u32 FindSupplementalGlyph(u32 codepoint)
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

    return first;
}

static void ExpandGlyph(u8* atlas, const u8* mask, u32 glyph)
{
    constexpr u32 padding = FONT_GLOW_PADDING;
    constexpr u32 weights[] = {1, 4, 6, 4, 1};
    const u32 foreground_x = glyph % FONT_ATLAS_COLUMNS * FONT_CELL_WIDTH;
    const u32 foreground_y = glyph / FONT_ATLAS_COLUMNS * FONT_CELL_HEIGHT;
    const u32 glow_x = glyph % FONT_GLOW_ATLAS_COLUMNS * FONT_GLOW_CELL_WIDTH;
    const u32 glow_y = FONT_GLOW_ATLAS_Y + glyph / FONT_GLOW_ATLAS_COLUMNS * FONT_GLOW_CELL_HEIGHT;
    u8 coverage[FONT_CELL_HEIGHT][FONT_GLOW_CELL_WIDTH] = {};
    u16 horizontal[FONT_CELL_HEIGHT][FONT_GLOW_CELL_WIDTH];

    for (u32 y = 0; y < FONT_CELL_HEIGHT; ++y)
    {
        for (u32 x = 0; x < FONT_CELL_WIDTH; ++x)
        {
            const u32 pixel = y * FONT_CELL_WIDTH + x;
            const u32 value = ((mask[pixel / 2] >> ((pixel & 1) * 4)) & 15) * 17;
            coverage[y][x + padding] = value;
            u8 palette_index = 0;

            if (value != 0)
            {
                palette_index = 128 + value / 2;
            }

            atlas[(foreground_y + y) * FONT_ATLAS_WIDTH + foreground_x + x] = palette_index;
        }

        for (s32 x = 0; x < FONT_GLOW_CELL_WIDTH; ++x)
        {
            u32 sum = 0;

            for (s32 tap = -2; tap <= 2; ++tap)
            {
                if (x + tap >= 0 && x + tap < FONT_GLOW_CELL_WIDTH)
                {
                    sum += coverage[y][x + tap] * weights[tap + 2];
                }
            }

            horizontal[y][x] = sum;
        }
    }

    for (s32 y = 0; y < FONT_GLOW_CELL_HEIGHT; ++y)
    {
        for (u32 x = 0; x < FONT_GLOW_CELL_WIDTH; ++x)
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

            atlas[(glow_y + y) * FONT_ATLAS_WIDTH + glow_x + x] = sum / 512;
        }
    }
}

bool Renderer::CacheFontGlyphs(StringView text)
{
    for (usize index = 0; index < text.Size();)
    {
        usize consumed;
        const u32 codepoint = FontDisplayCodepoint(
            DecodeUtf8(text.Data() + index, text.Size() - index, &consumed));
        index += consumed;

        if (codepoint < 0x80)
        {
            continue;
        }

        u32 slot = 0;

        while (slot < m_font_glyph_count && m_font_codepoints[slot] != codepoint)
        {
            ++slot;
        }

        if (slot < m_font_glyph_count)
        {
            continue;
        }

        const u32 bank_index = FindSupplementalGlyph(codepoint);

        if (bank_index == FONT_BANK_GLYPHS)
        {
            continue;
        }

        if (osd_font_pixels_supplemental_codes[bank_index] != codepoint)
        {
            continue;
        }

        if (slot == FONT_GLYPH_COUNT + FONT_DYNAMIC_SLOTS)
        {
            return false;
        }

        constexpr u32 mask_bytes = (FONT_CELL_WIDTH * FONT_CELL_HEIGHT + 1) / 2;
        ExpandGlyph(m_font_atlas, m_font_bank + bank_index * mask_bytes, slot);
        m_font_codepoints[slot] = codepoint;
        m_font_advances[slot] = osd_font_pixels_supplemental_advances[bank_index];
        ++m_font_glyph_count;
    }

    return true;
}

void Renderer::Initialize()
{
    const auto& display = Display();
    const u32 address = m_framebuffers[0].m_address;
    log_info("Initializing display");
    gs_reset();
    gs_set_crt(&display);
    gs_set_display(&display, address, GS_PSMCT32);
    gs_set_background(0xff, 0x00, 0xff);
    m_draw_index = 0;
}

const gs_display_config& Renderer::Display() const
{
    return GS_DISPLAY_480P_640_480;
}

void Renderer::BeginFrame()
{
    gs_set_draw_context(&Display(), m_framebuffers[m_draw_index].m_address, GS_PSMCT32);
    m_font_atlas_allocation = m_transient_vram.Allocate(
        FONT_ATLAS_WIDTH, FONT_ATLAS_HEIGHT, GS_PSMT8);
    m_font_clut_allocation = m_transient_vram.Allocate(16, 16, GS_PSMCT32);

    if (!m_font_atlas_allocation.IsValid() || !m_font_clut_allocation.IsValid())
    {
        panic("Failed to allocate frame font in GS VRAM");
    }
}

u32 Renderer::UploadTexture(u16 width, u16 height, gs_pixel_format format, const void* pixels)
{
    const auto allocation = m_transient_vram.Allocate(width, height, format);

    if (!allocation.IsValid() || !Texture{width, height, format, allocation.m_address}.Upload(pixels))
    {
        panic("Failed to upload transient texture");
    }

    return allocation.m_address;
}

void Renderer::BeginDepthPass()
{
    const auto& display = Display();
    qword packet[11] ALIGN(16);

    // Clear the depth buffer by drawing a full-screen sprite at depth 0 with
    // colour writes masked, then test greater-or-equal until EndDepthPass.
    gs_frame masked_frame{};
    masked_frame.fbp = m_framebuffers[m_draw_index].m_address / GS_FRAMEBUFFER_PAGE_BYTES;
    masked_frame.fbw = display.width / GS_FRAMEBUFFER_WIDTH_PIXELS;
    masked_frame.psm = GS_PSMCT32;
    masked_frame.fbmsk = 0xffffffff;

    gs_frame frame = masked_frame;
    frame.fbmsk = 0;

    gs_zbuf depth{};
    depth.zbp = m_depth_buffer.m_address / GS_FRAMEBUFFER_PAGE_BYTES;
    depth.psm = display.depth_format & 0x0f;
    depth.zmsk = false;

    gs_test always{};
    always.zte = true;
    always.ztst = GS_DEPTH_TEST_ALWAYS;

    gs_test greater_equal{};
    greater_equal.zte = true;
    greater_equal.ztst = GS_DEPTH_TEST_GREATER_EQUAL;

    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_SPRITE;

    gs_rgbaq color{};
    color.q = 1.0f;

    gs_xyz first{};
    first.x = display.draw_x;
    first.y = display.draw_y;

    gs_xyz second{};
    second.x = display.draw_x + GS_FIXED(display.width);
    second.y = display.draw_y + GS_FIXED(display.height);

    packet[0] = gif_tag(10, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(masked_frame.value, GS_REG_FRAME_1);
    packet[2] = gif_ad(depth.value, GS_REG_ZBUF_1);
    packet[3] = gif_ad(always.value, GS_REG_TEST_1);
    packet[4] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[5] = gif_ad(color.value, GS_REG_RGBAQ);
    packet[6] = gif_ad(first.value, GS_REG_XYZ2);
    packet[7] = gif_ad(second.value, GS_REG_XYZ2);
    packet[8] = gif_ad(frame.value, GS_REG_FRAME_1);
    packet[9] = gif_ad(greater_equal.value, GS_REG_TEST_1);
    packet[10] = gif_ad(depth.value, GS_REG_ZBUF_1);
    gif_path3_submit(packet, 11);
}

void Renderer::EndDepthPass()
{
    qword packet[3] ALIGN(16);

    // Mask depth writes and pass every pixel again, as the draw context set them.
    gs_zbuf depth{};
    depth.zbp = m_depth_buffer.m_address / GS_FRAMEBUFFER_PAGE_BYTES;
    depth.psm = Display().depth_format & 0x0f;
    depth.zmsk = true;

    gs_test always{};
    always.zte = true;
    always.ztst = GS_DEPTH_TEST_ALWAYS;

    packet[0] = gif_tag(2, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(depth.value, GS_REG_ZBUF_1);
    packet[2] = gif_ad(always.value, GS_REG_TEST_1);
    gif_path3_submit(packet, 3);
    gs_wait_finish();
}

void Renderer::DrawTexturedTriangle(const TexturedVertex* vertices, u32 texture_address)
{
    qword packet[GS_TEXTURED_TRIANGLE_PACKET_QWORDS] ALIGN(16);
    TexturedTrianglePacket(packet, vertices, texture_address);
    gif_path3_submit(packet, GS_TEXTURED_TRIANGLE_PACKET_QWORDS);
}

void Renderer::Present(bool wait_for_vsync)
{
    gs_wait_finish();
    m_transient_vram.Reset(m_transient_vram_base);

    if (wait_for_vsync)
    {
        gs_wait_vsync();
    }

    gs_set_display(&Display(),
                   m_framebuffers[m_draw_index].m_address, GS_PSMCT32);
    m_draw_index ^= 1;
}
