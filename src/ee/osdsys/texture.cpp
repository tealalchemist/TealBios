// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/texture.hpp>
#include <ee/hw/gif.h>
#include <ee/shared/gif.h>

constexpr u32 texture_block_bytes = 256;
constexpr u32 texture_buffer_width_pixels = 64;
constexpr usize texture_upload_packet_qwords = 5;
constexpr usize gif_max_loops = 0x7fff;

static bool IsUploadAligned(const void *pixels, u32 vram_address)
{
    return pixels != nullptr && (reinterpret_cast<uptr>(pixels) & 0xf) == 0
        && vram_address % texture_block_bytes == 0;
}

static void SubmitTextureUpload(const void *pixels, u16 width, u16 height,
                                gs_pixel_format format, u32 vram_address,
                                u32 buffer_width, usize byte_count, u16 x, u16 y)
{
    qword setup[texture_upload_packet_qwords] ALIGN(16);
    gs_bitbltbuf bitbltbuf{};
    bitbltbuf.dbp = vram_address / texture_block_bytes;
    bitbltbuf.dbw = buffer_width;
    bitbltbuf.dpsm = format;
    gs_trxpos position{};
    position.dsax = x;
    position.dsay = y;
    gs_trxreg region{};
    region.width = width;
    region.height = height;
    gs_trxdir direction{};
    setup[0] = gif_tag(4, true, false, 0, GIF_FORMAT_PACKED, 1,
                       GIF_REG_A_D);
    setup[1] = gif_ad(bitbltbuf.value, GS_REG_BITBLTBUF);
    setup[2] = gif_ad(position.value, GS_REG_TRXPOS);
    setup[3] = gif_ad(region.value, GS_REG_TRXREG);
    setup[4] = gif_ad(direction.value, GS_REG_TRXDIR);
    gif_path3_submit(setup, texture_upload_packet_qwords);

    const auto *source = static_cast<const qword *>(pixels);
    usize remaining = byte_count / sizeof(qword);

    while (remaining != 0)
    {
        usize count = remaining;

        if (remaining > gif_max_loops)
        {
            count = gif_max_loops;
        }

        qword image_tag ALIGN(16) = gif_tag(count, count == remaining,
                                            false, 0, GIF_FORMAT_IMAGE,
                                            0, 0);
        gif_path3_submit(&image_tag, 1);
        gif_path3_submit(source, count);
        source += count;
        remaining -= count;
    }

    qword flush[2] ALIGN(16);
    flush[0] = gif_tag(1, true, false, 0, GIF_FORMAT_PACKED, 1,
                       GIF_REG_A_D);
    flush[1] = gif_ad(0, GS_REG_TEXFLUSH);
    gif_path3_submit(flush, 2);
    gif_path3_wait_idle();
}

Texture::Texture(u16 width, u16 height, gs_pixel_format format, u32 vram_address)
  : m_width{width}
  , m_height{height}
  , m_format{format}
  , m_vram_address{vram_address}
{
}

bool Texture::Upload(const void *pixels) const
{
    return UploadRows(pixels, 0, m_height);
}

bool Texture::UploadRows(const void* pixels, u16 first_row, u16 row_count) const
{
    return UploadRect(pixels, 0, first_row, m_width, row_count);
}

// The bits each pixel takes in an upload, or 0 for formats not uploaded here.
static u32 BitsPerPixel(gs_pixel_format format)
{
    switch (format)
    {
        case GS_PSMCT32:
            return 32;
        case GS_PSMCT16:
            return 16;
        case GS_PSMT8:
            return 8;
        case GS_PSMT4HL:
        case GS_PSMT4HH:
            return 4;
        default:
            return 0;
    }
}

bool Texture::UploadRect(const void* pixels, u16 x, u16 y, u16 width, u16 height) const
{
    const bool buffer_valid = m_width != 0 && m_width % texture_buffer_width_pixels == 0;
    const bool columns_valid = width != 0 && static_cast<u32>(x) + width <= m_width;
    const bool rows_valid = height != 0 && static_cast<u32>(y) + height <= m_height;
    const u32 bits = BitsPerPixel(m_format);

    if (!IsUploadAligned(pixels, m_vram_address) || !buffer_valid || !columns_valid || !rows_valid)
    {
        return false;
    }

    // The GS takes four- and eight-bit uploads in rows of whole 8-pixel groups.
    if (bits == 0 || (bits <= 8 && width % 8 != 0))
    {
        return false;
    }

    const u32 byte_count = static_cast<u32>(width) * height * bits / 8;

    if (byte_count % sizeof(qword) != 0)
    {
        return false;
    }

    SubmitTextureUpload(pixels, width, height, m_format, m_vram_address,
                        m_width / texture_buffer_width_pixels, byte_count, x, y);
    return true;
}

bool Texture::UploadClut(const u32 *colors, u32 vram_address)
{
    if (!IsUploadAligned(colors, vram_address))
    {
        return false;
    }

    // A 16-entry CLUT is an 8x2 PSMCT32 block in GS memory.
    SubmitTextureUpload(colors, 8, 2, GS_PSMCT32, vram_address, 1,
                        16 * sizeof(u32), 0, 0);
    return true;
}
