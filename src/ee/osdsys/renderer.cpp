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

Renderer* g_renderer = nullptr;

// The framebuffers are PSMCT24 so drawing leaves their alpha byte, which holds
// the font atlas, alone.
static constexpr gs_pixel_format framebuffer_format = GS_PSMCT24;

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
        display.width, display.height, framebuffer_format, VramLayout::PageAlignment);
    m_framebuffers[1] = layout.Allocate(
        display.width, display.height, framebuffer_format, VramLayout::PageAlignment);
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

    // The font atlas spans the alpha bytes of both framebuffers' rows.
    const bool atlas_fits = display.width == FONT_ATLAS_WIDTH
                         && display.height * 2 == glyph_atlas_height
                         && m_framebuffers[1].m_address == m_framebuffers[0].m_address
                                                         + m_framebuffers[0].m_size;

    if (!atlas_fits)
    {
        panic("Framebuffers cannot hold the font atlas");
    }

    m_transient_vram_base = layout.Used();
    m_transient_vram.Reset(m_transient_vram_base);

    LogVramAllocation("framebuffer-0", m_framebuffers[0]);
    LogVramAllocation("framebuffer-1", m_framebuffers[1]);
    LogVramAllocation("depth", m_depth_buffer);
    log_debug("Transient VRAM=%u", m_transient_vram.Available());
}

// The body CLUT is white with coverage as alpha. The glow CLUT is the glow
// colour, its alpha scaled by intensity. Alpha 0x80 is opaque.
static void BuildFontCluts(u32* body, u32* glow, Color glow_color, u8 glow_intensity)
{
    constexpr u32 levels = 15;
    const u32 glow_rgb = glow_color.m_red | (glow_color.m_green << 8) | (glow_color.m_blue << 16);

    for (u32 index = 0; index <= levels; ++index)
    {
        const u32 alpha = index * 0x7f / levels;
        body[index] = 0x00ffffff | (alpha << 24);
        glow[index] = glow_rgb | ((alpha * glow_intensity / 0x80) << 24);
    }

    body[0] = 0;
    glow[0] = 0;
}

Font Renderer::UploadFont(Color glow_color, u8 glow_intensity)
{
    alignas(16) u32 body[16];
    alignas(16) u32 glow[16];
    BuildFontCluts(body, glow, glow_color, glow_intensity);

    const bool uploaded = Texture::UploadClut(body, m_font_clut_allocation.m_address)
                       && Texture::UploadClut(glow, m_glow_clut_allocation.m_address);

    if (!uploaded)
    {
        panic("Failed to upload the font colours");
    }

    return
    {
        .m_atlas_address = m_framebuffers[0].m_address,
        .m_clut_address = m_font_clut_allocation.m_address,
        .m_glow_clut_address = m_glow_clut_allocation.m_address,
        .m_glyphs = &m_glyphs,
    };
}

void Renderer::LoadFont(const u8* asset)
{
    // FILEIO writes directly to EE memory through SIF DMA, so read the
    // asset through the uncached alias.
    m_glyphs.Initialize(static_cast<const u8*>(ee_uncached(asset)), m_framebuffers[0].m_address);
}

void Renderer::SetButtonStyle(u32 style)
{
    m_glyphs.SetButtonStyle(style);
}

void Renderer::SetConfirmButton(bool circle)
{
    m_glyphs.SetConfirmButton(circle);
}

void Renderer::Initialize()
{
    const auto& display = Display();
    const u32 address = m_framebuffers[0].m_address;
    log_info("Initializing display");
    gs_reset();
    gs_set_crt(&display);
    gs_set_display(&display, address, framebuffer_format);
    m_glyphs.UploadBaseGlyphs();
    gs_set_background(0xff, 0x00, 0xff);
    m_draw_index = 0;
}

const gs_display_config& Renderer::Display() const
{
    return GS_DISPLAY_480P_640_480;
}

void Renderer::BeginFrame()
{
    gs_set_draw_context(&Display(), m_framebuffers[m_draw_index].m_address, framebuffer_format);
    m_glyphs.BeginFrame();
    m_font_clut_allocation = m_transient_vram.Allocate(8, 2, GS_PSMCT32);
    m_glow_clut_allocation = m_transient_vram.Allocate(8, 2, GS_PSMCT32);

    if (!m_font_clut_allocation.IsValid() || !m_glow_clut_allocation.IsValid())
    {
        panic("Failed to allocate the font colours in GS VRAM");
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
    masked_frame.psm = framebuffer_format;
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
                   m_framebuffers[m_draw_index].m_address, framebuffer_format);
    m_draw_index ^= 1;
}
