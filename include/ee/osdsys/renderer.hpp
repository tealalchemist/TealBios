// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/font.hpp>
#include <ee/osdsys/string_view.hpp>
#include <ee/osdsys/osd_font.h>
#include <ee/osdsys/vram_layout.hpp>

class Renderer
{
public:
    void InitializeVramLayout();
    void LoadFont(const u8* asset);
    bool CacheFontGlyphs(StringView text);
    void ClearFontCache();
    // OSD_BUTTONS_PLAYSTATION or OSD_BUTTONS_XBOX prompts in hint text.
    void SetButtonStyle(u32 style);
    void Initialize();
    void BeginFrame();
    const gs_display_config& Display() const;
    Font UploadFont(Color glow_color, u8 glow_intensity);
    u32 UploadTexture(u16 width, u16 height, gs_pixel_format format, const void* pixels);
    void BeginDepthPass();
    void EndDepthPass();
    void DrawTexturedTriangle(const TexturedVertex* vertices, u32 texture_address);
    void Present(bool wait_for_vsync = true);

private:
    alignas(64) u8 m_font_atlas[FONT_ATLAS_WIDTH * FONT_ATLAS_HEIGHT];
    u32 m_font_codepoints[FONT_GLYPH_COUNT + FONT_DYNAMIC_SLOTS];
    u8 m_font_advances[FONT_GLYPH_COUNT + FONT_DYNAMIC_SLOTS];
    u16 m_font_glyph_count;
    const u8* m_font_bank;
    VramAllocation m_framebuffers[2];
    VramAllocation m_depth_buffer;
    VramAllocation m_font_atlas_allocation;
    VramAllocation m_font_clut_allocation;
    VramLayout m_transient_vram;
    u32 m_transient_vram_base;
    u32 m_draw_index;
};

extern Renderer* g_renderer;
