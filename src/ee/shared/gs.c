// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/hw/gif.h>
#include <ee/hw/gs.h>
#include <ee/hw/mmio.h>
#include <ee/kernel/crt.h>
#include <ee/kernel/syscall.h>
#include <ee/shared/gif.h>
#include <ee/shared/gs.h>
#include <ee/shared/syscall.h>

enum
{
    GS_FRAMEBUFFER_PAGE_BYTES = 8192,
    GS_FRAMEBUFFER_WIDTH_PIXELS = 64,
    GS_CONTEXT_PACKET_QWORDS = 8,
};

const gs_display_config GS_DISPLAY_480P_640_480 =
{
    .width = 640,
    .height = 480,
    .display_height = 480,
    // Center 1280 VCKs within 480p's active video.
    .display_x = 233 + (1440 - 1280) / 2,
    .display_y = 36,
    .display_width = 1280,
    .draw_x = GS_FIXED(GS_PRIMITIVE_CENTER - 640 / 2),
    .draw_y = GS_FIXED(1936),
    .depth_format = GS_PSMZ16,
    .horizontal_magnification = 2,
    .vertical_magnification = 1,
    .crt_mode = GS_CRT_MODE_DTV_480P,
    .interlaced = false,
    .frame_mode = false,
};

void gs_reset()
{
    ee_mmio_write64(GS_CSR, GS_CSR_RESET);
    ee_mmio_write64(GS_IMR, 0xff00);
    ee_sync_pipeline();
    gif_path3_reset();
}

void gs_set_crt(const gs_display_config *config)
{
    (void)ee_syscall3(EE_SYSCALL_SET_GS_CRT, config->interlaced, config->crt_mode, config->frame_mode);
}

void gs_set_background(u8 red, u8 green, u8 blue)
{
    gs_bgcolor color =
    {
        .red = red,
        .green = green,
        .blue = blue,
    };

    gs_pmode pmode =
    {
        .en1 = true,
        .en2 = true,
        .mmod = true,
        .slbg = true,
    };

    ee_mmio_write64(GS_BGCOLOR, color.value);
    ee_mmio_write64(GS_PMODE, pmode.value);
    ee_sync_pipeline();
}

void gs_set_display(const gs_display_config *config, u32 framebuffer_address,
                    enum gs_pixel_format format)
{
    gs_pmode pmode =
    {
        .en2 = true,
        .mmod = true,
        .amod = true,
        .alp = 0xff,
    };

    gs_dispfb dispfb =
    {
        .fbp = framebuffer_address / GS_FRAMEBUFFER_PAGE_BYTES,
        .fbw = config->width / GS_FRAMEBUFFER_WIDTH_PIXELS,
        .psm = format,
    };

    gs_display display =
    {
        .dx = config->display_x,
        .dy = config->display_y,
        .magh = config->horizontal_magnification - 1,
        .magv = config->vertical_magnification - 1,
        .dw = config->display_width - 1,
        .dh = config->display_height - 1,
    };

    ee_mmio_write64(GS_DISPFB1, dispfb.value);
    ee_mmio_write64(GS_DISPLAY1, display.value);
    ee_mmio_write64(GS_DISPFB2, dispfb.value);
    ee_mmio_write64(GS_DISPLAY2, display.value);
    ee_mmio_write64(GS_BGCOLOR, (gs_bgcolor){.value = 0}.value);
    ee_mmio_write64(GS_PMODE, pmode.value);
    ee_sync_pipeline();
}

void gs_set_draw_context(const gs_display_config *config,
                         u32 framebuffer_address,
                         enum gs_pixel_format format)
{
    qword packet[GS_CONTEXT_PACKET_QWORDS] ALIGN(16);

    gs_frame frame =
    {
        .fbp = framebuffer_address / GS_FRAMEBUFFER_PAGE_BYTES,
        .fbw = config->width / GS_FRAMEBUFFER_WIDTH_PIXELS,
        .psm = format,
    };

    u32 framebuffer_size = config->width * config->height * sizeof(u32);

    gs_xyoffset offset =
    {
        .x = config->draw_x,
        .y = config->draw_y,
    };

    gs_scissor scissor =
    {
        .x1 = config->width - 1,
        .y1 = config->height - 1,
    };

    gs_test test =
    {
        .zte = true,
        .ztst = 1,
    };

    gs_zbuf zbuf =
    {
        .zbp = (framebuffer_address + framebuffer_size)
             / GS_FRAMEBUFFER_PAGE_BYTES,
        .psm = config->depth_format & 0x0f,
        .zmsk = true,
    };

    gs_prmodecont prmodecont = {.use_prim = true};
    gs_colclamp colclamp = {.enabled = true};

    packet[0] = gif_tag(7, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(frame.value, GS_REG_FRAME_1);
    packet[2] = gif_ad(zbuf.value, GS_REG_ZBUF_1);
    packet[3] = gif_ad(offset.value, GS_REG_XYOFFSET_1);
    packet[4] = gif_ad(scissor.value, GS_REG_SCISSOR_1);
    packet[5] = gif_ad(test.value, GS_REG_TEST_1);
    packet[6] = gif_ad(prmodecont.value, GS_REG_PRMODECONT);
    packet[7] = gif_ad(colclamp.value, GS_REG_COLCLAMP);
    gif_path3_submit(packet, GS_CONTEXT_PACKET_QWORDS);
    gif_path3_wait_idle();
}

void gs_set_scissor(u16 left, u16 top, u16 right, u16 bottom)
{
    qword packet[2] ALIGN(16);

    gs_scissor scissor =
    {
        .x0 = left,
        .x1 = right,
        .y0 = top,
        .y1 = bottom,
    };

    packet[0] = gif_tag(1, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(scissor.value, GS_REG_SCISSOR_1);
    gif_path3_submit(packet, 2);
}

void gs_begin_depth_pass(const gs_display_config *config,
                         u32 framebuffer_address,
                         u32 depth_buffer_address)
{
    qword packet[11] ALIGN(16);

    gs_frame masked_frame =
    {
        .fbp = framebuffer_address / GS_FRAMEBUFFER_PAGE_BYTES,
        .fbw = config->width / GS_FRAMEBUFFER_WIDTH_PIXELS,
        .psm = GS_PSMCT32,
        .fbmsk = 0xffffffff,
    };

    gs_frame frame = masked_frame;
    frame.fbmsk = 0;

    gs_zbuf depth =
    {
        .zbp = depth_buffer_address / GS_FRAMEBUFFER_PAGE_BYTES,
        .psm = config->depth_format & 0x0f,
        .zmsk = false,
    };

    gs_test always =
    {
        .zte = true,
        .ztst = 1,
    };

    gs_test greater_equal =
    {
        .zte = true,
        .ztst = 2,
    };

    gs_prim primitive = {.primitive = GS_PRIMITIVE_SPRITE};
    gs_rgbaq color = {.q = 0x3f800000};

    gs_xyz first =
    {
        .x = config->draw_x,
        .y = config->draw_y,
        .z = 0,
    };

    gs_xyz second =
    {
        .x = config->draw_x + GS_FIXED(config->width),
        .y = config->draw_y + GS_FIXED(config->height),
        .z = 0,
    };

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

void gs_end_depth_pass(const gs_display_config *config, u32 depth_buffer_address)
{
    qword packet[3] ALIGN(16);

    gs_zbuf depth =
    {
        .zbp = depth_buffer_address / GS_FRAMEBUFFER_PAGE_BYTES,
        .psm = config->depth_format & 0x0f,
        .zmsk = true,
    };

    gs_test always =
    {
        .zte = true,
        .ztst = 1,
    };

    packet[0] = gif_tag(2, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(depth.value, GS_REG_ZBUF_1);
    packet[2] = gif_ad(always.value, GS_REG_TEST_1);
    gif_path3_submit(packet, 3);
}

void gs_wait_finish()
{
    qword packet[2] ALIGN(16);
    ee_mmio_write64(GS_CSR, GS_CSR_FINISH);
    packet[0] = gif_tag(1, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(0, GS_REG_FINISH);
    gif_path3_submit(packet, 2);
    gif_path3_wait_idle();

    while ((ee_mmio_read64(GS_CSR) & GS_CSR_FINISH) == 0)
    {
    }

    ee_mmio_write64(GS_CSR, GS_CSR_FINISH);
}

void gs_wait_vsync()
{
    ee_mmio_write64(GS_CSR, GS_CSR_VSYNC);

    while ((ee_mmio_read64(GS_CSR) & GS_CSR_VSYNC) == 0)
    {
    }
}
