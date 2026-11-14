// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/hw/gs.h>

EXTERN_C_BEGIN

typedef struct gs_display_config
{
    u16 width;
    u16 height;
    u16 display_height;
    u16 display_x;
    u16 display_y;
    u16 display_width;
    u16 draw_x;
    u16 draw_y;
    enum gs_pixel_format depth_format;
    u8 horizontal_magnification;
    u8 vertical_magnification;
    u8 crt_mode;
    bool interlaced;
    bool frame_mode;
} gs_display_config;

extern const gs_display_config GS_DISPLAY_480P_640_480;

void gs_reset();
void gs_set_crt(const gs_display_config *config);
void gs_set_background(u8 red, u8 green, u8 blue);
void gs_set_display(const gs_display_config *config, u32 framebuffer_address,
                    enum gs_pixel_format format);
void gs_set_draw_context(const gs_display_config *config,
                         u32 framebuffer_address,
                         enum gs_pixel_format format);
void gs_set_scissor(u16 left, u16 top, u16 right, u16 bottom);
void gs_begin_depth_pass(const gs_display_config *config,
                         u32 framebuffer_address,
                         u32 depth_buffer_address);
void gs_end_depth_pass(const gs_display_config *config, u32 depth_buffer_address);
void gs_wait_finish();
void gs_wait_vsync();

EXTERN_C_END
