// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/memory_card_browser.hpp>

#include <ee/hw/addresses.h>

#include <ee/osdsys/accessibility.hpp>
#include <ee/osdsys/osd_scene.hpp>
#include <ee/osdsys/renderer.hpp>
#include <ee/osdsys/strings.hpp>

// Icon animation loop length: the file's frame length in 60 Hz ticks, or a
// fixed time per frame, clamped to a range.
static constexpr float icon_ticks_per_second = 60.0f;
static constexpr float icon_frame_seconds = 0.15f;
static constexpr float icon_loop_min_seconds = 0.3f;
static constexpr float icon_loop_max_seconds = 10.0f;

static void DrawMemoryCardIcon(const gs_display_config& display,
                        const volatile u8 *model,
                        const IconModelSummary& summary,
                        const MemoryCardSave& save,
                        float yaw, float pitch, float bob, float animation_time,
                        float transition_scale, u32 texture_address)
{
    const u32 vertex_stride = 8 * (summary.m_animation_shapes + 2);
    u32 animation_frame_count;

    if (summary.m_frame_count != 0)
    {
        animation_frame_count = summary.m_frame_count;
    }
    else
    {
        animation_frame_count = summary.m_animation_shapes;
    }

    u32 shape_a = 0;
    u32 shape_b = 0;
    float morph = 0.0f;

    if (animation_frame_count > 1)
    {
        float speed;

        if (summary.m_animation_speed > 0.0f)
        {
            speed = summary.m_animation_speed;
        }
        else
        {
            speed = 1.0f;
        }

        float loop_seconds;

        if (summary.m_frame_length != 0)
        {
            loop_seconds = (float)summary.m_frame_length / (icon_ticks_per_second * speed);
        }
        else
        {
            loop_seconds = (float)animation_frame_count * icon_frame_seconds;
        }

        if (loop_seconds < icon_loop_min_seconds)
        {
            loop_seconds = icon_loop_min_seconds;
        }

        if (loop_seconds > icon_loop_max_seconds)
        {
            loop_seconds = icon_loop_max_seconds;
        }

        float position = animation_time / loop_seconds
                       * (float)animation_frame_count;

        while (position >= (float)animation_frame_count)
        {
            position -= (float)animation_frame_count;
        }

        const u32 frame = (u32)position;
        morph = position - (float)frame;
        shape_a = IconAnimationShape(model, summary, frame);
        shape_b = IconAnimationShape(
            model, summary, (frame + 1) % animation_frame_count);
    }

    const float model_scale = 0.85f * summary.m_inverse_half_extent
                           * transition_scale;
    const Matrix4 rotation = Matrix4::RotationY(yaw)
                           * Matrix4::RotationX(pitch);
    const Matrix4 transform = Matrix4::Translation(osd_object_x, bob, osd_object_z)
                            * rotation
                            * Matrix4::Scaling(model_scale);
    float normalized_lights[3][3];

    for (u32 light = 0; light < ARRAY_SIZE(normalized_lights); ++light)
    {
        const float light_x = save.m_light_directions[light][0];
        const float light_y = save.m_light_directions[light][1];
        const float light_z = save.m_light_directions[light][2];
        const float light_length = SquareRoot(
            light_x * light_x + light_y * light_y + light_z * light_z);
        float inverse_light_length;

        if (light_length > 0.000001f)
        {
            inverse_light_length = 1.0f / light_length;
        }
        else
        {
            inverse_light_length = 0.0f;
        }

        normalized_lights[light][0] = light_x * inverse_light_length;
        normalized_lights[light][1] = light_y * inverse_light_length;
        normalized_lights[light][2] = light_z * inverse_light_length;
    }

    for (u32 triangle = 0; triangle < summary.m_vertex_count; triangle += 3)
    {
        TexturedVertex vertices[3];
        ScreenVertex projected[3];

        for (u32 corner = 0; corner < 3; ++corner)
        {
            const volatile u8 *vertex = model + 20
                + (triangle + corner) * vertex_stride;
            const volatile u8 *position_a = vertex + shape_a * 8;
            const volatile u8 *position_b = vertex + shape_b * 8;
            const float x_a = (float)ReadS16(position_a) / 4096.0f;
            const float y_a = (float)ReadS16(position_a + 2) / 4096.0f;
            const float z_a = (float)ReadS16(position_a + 4) / 4096.0f;
            const float x = x_a + ((float)ReadS16(position_b) / 4096.0f
                                  - x_a) * morph;
            const float y = y_a + ((float)ReadS16(position_b + 2) / 4096.0f
                                  - y_a) * morph;
            const float z = z_a + ((float)ReadS16(position_b + 4) / 4096.0f
                                  - z_a) * morph;

            projected[corner] = ProjectOsdPoint(transform.TransformPoint(
                Vector3
                {
                    summary.m_center_x - x,
                        summary.m_center_y - y,
                        summary.m_center_z - z
                }));

            const volatile u8 *texture = vertex
                + 8 * (summary.m_animation_shapes + 1);
            const volatile u8 *normal_data = vertex
                + 8 * summary.m_animation_shapes;

            const Vector3 transformed_normal = rotation.TransformPoint(Vector3
            {
                -(float)ReadS16(normal_data) / 4096.0f,
                -(float)ReadS16(normal_data + 2) / 4096.0f,
                -(float)ReadS16(normal_data + 4) / 4096.0f,
            });

            float lighting[3] =
            {
                save.m_ambient[0],
                save.m_ambient[1],
                save.m_ambient[2],
            };

            for (u32 light = 0; light < ARRAY_SIZE(normalized_lights); ++light)
            {
                float intensity = (
                    transformed_normal.X() * normalized_lights[light][0]
                    + transformed_normal.Y() * normalized_lights[light][1]
                    + transformed_normal.Z() * normalized_lights[light][2]);

                if (intensity < 0.0f)
                {
                    intensity = 0.0f;
                }

                for (u32 channel = 0; channel < 3; ++channel)
                {
                    lighting[channel] += intensity
                        * save.m_light_colors[light][channel];
                }
            }

            s32 u = (s32)ReadS16(texture) / 2;
            s32 v = (s32)ReadS16(texture + 2) / 2;

            if (u < 0)
            {
                u = 0;
            }
            else if (u > GS_FIXED(static_cast<s32>(icon_texture_width) - 1))
            {
                u = GS_FIXED(static_cast<s32>(icon_texture_width) - 1);
            }

            if (v < 0)
            {
                v = 0;
            }
            else if (v > GS_FIXED(static_cast<s32>(icon_texture_height) - 1))
            {
                v = GS_FIXED(static_cast<s32>(icon_texture_height) - 1);
            }

            const u32 color = ReadU32(texture + 4);
            u32 lit_color[3];

            for (u32 channel = 0; channel < 3; ++channel)
            {
                const u32 source = (color >> (channel * 8)) & 0xff;

                if (lighting[channel] < 0.0f)
                {
                    lighting[channel] = 0.0f;
                }

                if (lighting[channel] > 2.0f)
                {
                    lighting[channel] = 2.0f;
                }

                float value = (float)source * lighting[channel];

                if (value < 0.0f)
                {
                    value = 0.0f;
                }

                if (value > 255.0f)
                {
                    value = 255.0f;
                }

                lit_color[channel] = (u32)value;
            }

            u32 depth;

            if (projected[corner].m_depth > 0.001f)
            {
                depth = static_cast<u32>(268435456.0f
                                      / projected[corner].m_depth);
            }
            else
            {
                depth = 0xffffffff;
            }

            vertices[corner] =
            {
                .m_x = (u16)(display.draw_x + projected[corner].m_x),
                .m_y = OsdDrawY(display, projected[corner].m_y),
                .m_u = (u16)u,
                .m_v = (u16)v,
                .m_z = depth,
                .m_color =
                {
                    .m_red = (u8)lit_color[0],
                    .m_green = (u8)lit_color[1],
                    .m_blue = (u8)lit_color[2],
                    .m_alpha = 0x80,
                },
            };
        }

        const s32 area =
            (static_cast<s32>(projected[1].m_x) - projected[0].m_x)
                * (static_cast<s32>(projected[2].m_y) - projected[0].m_y)
            - (static_cast<s32>(projected[1].m_y) - projected[0].m_y)
                * (static_cast<s32>(projected[2].m_x) - projected[0].m_x);

        if (area >= 0)
        {
            continue;
        }

        g_renderer->DrawTexturedTriangle(vertices, texture_address);
    }
}

static void DrawMemoryCardMenu(const gs_display_config& display, const Font& font,
                        u32 selection,
                        float menu_position,
                        const MemoryCardSave *saves, u32 save_count,
                        float marquee_time, float opacity, s16 shift)
{
    const Color selected_color =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    // Long titles scroll inside a clipped area that starts where short ones do.
    constexpr u16 fade_width = 32;
    constexpr u16 viewport_width = 280;
    constexpr u16 content_width = viewport_width - fade_width * 2;
    const u16 viewport_left = static_cast<u16>(osd_ring_left - fade_width + shift);
    const u16 viewport_right = viewport_left + viewport_width;

    for (u32 index = 0; index < save_count; ++index)
    {
        const float ring_position = static_cast<float>(index)
                                 - menu_position;
        float distance;

        if (ring_position < 0.0f)
        {
            distance = -ring_position;
        }
        else
        {
            distance = ring_position;
        }

        const float cutoff = OsdRingCutoff(distance);

        if (cutoff <= 0.0f)
        {
            continue;
        }

        const float visibility = OsdRingVisibility(distance) * cutoff;
        const u16 x = static_cast<u16>(osd_ring_left + shift + OsdRingOffset(distance));
        const u16 y = static_cast<u16>(220.0f + ring_position * 42.0f);

        const Color normal_color =
        {
            .m_red = 0x78,
            .m_green = 0x78,
            .m_blue = 0x78,
            .m_alpha = static_cast<u8>(0x60 * visibility * opacity),
        };

        const StringView title{saves[index].m_title};
        const u32 title_width = FontMeasureText(
            &font, title.Data(), title.Size());

        if (title_width <= content_width)
        {
            DrawRingEntry(display, font, title,
                          x, y, index == selection,
                          selected_color, normal_color);
            continue;
        }

        float scroll_offset = 0.0f;

        if (index == selection)
        {
            constexpr float start_hold = 1.25f;
            constexpr float end_hold = 0.9f;
            constexpr float pixels_per_second = 28.0f;
            const float maximum_offset =
                static_cast<float>(title_width - content_width);
            const float scroll_duration = maximum_offset / pixels_per_second;
            const float cycle_duration = start_hold + scroll_duration + end_hold;
            float cycle_time = marquee_time;

            while (cycle_time >= cycle_duration)
            {
                cycle_time -= cycle_duration;
            }

            if (cycle_time > start_hold)
            {
                scroll_offset = (cycle_time - start_hold) * pixels_per_second;

                if (scroll_offset > maximum_offset)
                {
                    scroll_offset = maximum_offset;
                }
            }
        }

        const s16 ring_offset = static_cast<s16>(x) - osd_ring_left - shift;
        const s16 title_x = static_cast<s16>(viewport_left + fade_width)
                         + ring_offset
                         - static_cast<s16>(scroll_offset);
        gs_set_scissor(viewport_left, 0, viewport_right,
                       display.height - 1);

        if (index == selection)
        {
            constexpr Color glow =
            {
                .m_red = 0x80,
                .m_green = 0x80,
                .m_blue = 0x80,
                .m_alpha = 0x80,
            };

            bool succeeded = FontDrawTextGlowFaded(
                &display, &font, title.Data(), title.Size(), title_x, y, viewport_left, viewport_right,
                fade_width, glow);

            if (!succeeded)
            {
                panic("Failed to draw memory card title glow");
            }

            succeeded = FontDrawTextFaded(
                &display, &font, title.Data(), title.Size(), title_x, y, viewport_left, viewport_right,
                fade_width, selected_color);

            if (!succeeded)
            {
                panic("Failed to draw memory card title");
            }
        }
        else
        {
            const bool succeeded = FontDrawTextFaded(
                &display, &font, title.Data(), title.Size(), title_x, y, viewport_left, viewport_right,
                fade_width, normal_color);

            if (!succeeded)
            {
                panic("Failed to draw memory card title");
            }
        }

        gs_set_scissor(0, 0, display.width - 1, display.height - 1);
    }
}

void MemoryCardBrowser::Draw(float yaw, float pitch, float pulse_phase) const
{
    DrawScene(yaw, pitch, pulse_phase, 1.0f);
    DrawTitles(pulse_phase, 1.0f);
}

void MemoryCardBrowser::DrawScene(float yaw, float pitch, float pulse_phase, float icon_visibility) const
{
    const auto& display = g_renderer->Display();
    const float bob = OsdBobOffset(pulse_phase);
    const float icon_transition = OsdSmoothStep(m_icon_transition) * icon_visibility;
    DrawOsdBackdrop(display, yaw, pitch, bob, icon_transition);

    const MemoryCardSave* save = nullptr;

    if (HasSaves())
    {
        save = &Saves()[m_icon_selection];
    }

    if (save != nullptr && save->m_model != nullptr && icon_transition > 0.001f)
    {
        const auto* model = static_cast<const volatile u8*>(ee_uncached(save->m_model));
        const u32 texture_address = g_renderer->UploadTexture(icon_texture_width, icon_texture_height, GS_PSMCT16,
                                                              save->m_texture);
        g_renderer->BeginDepthPass();
        float icon_yaw = yaw;
        float icon_pitch = default_icon_pitch;

        // Under reduced motion the icon faces forward instead of turning.
        if (OsdReducedMotion())
        {
            icon_yaw = 0.0f;
        }

        if (m_preview.m_active)
        {
            icon_yaw = m_preview.m_yaw;
            icon_pitch = m_preview.m_pitch;
        }

        DrawMemoryCardIcon(display, model, save->m_summary, *save, icon_yaw, icon_pitch, bob,
                           m_animation_time, icon_transition * m_preview.m_zoom, texture_address);
        g_renderer->EndDepthPass();
    }
}

// "Memory Card 1 / 2", with the slot on screen bright and the other dim.
static void DrawSlotTitle(const gs_display_config& display, const Font& font, u32 port,
                          float opacity, u16 shift)
{
    const Color bright =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    const Color dim =
    {
        .m_red = 0x78,
        .m_green = 0x78,
        .m_blue = 0x78,
        .m_alpha = static_cast<u8>(0x60 * opacity),
    };

    const StringView parts[] = { "Memory Card", "1", "/", "2" };
    constexpr u16 gap = 7;
    // The number of the slot on screen is bright.
    Color colors[] = { bright, dim, dim, dim };

    if (port == 0)
    {
        colors[1] = bright;
    }

    if (port == 1)
    {
        colors[3] = bright;
    }

    u16 x = osd_ring_left + shift;

    for (u32 index = 0; index < ARRAY_SIZE(parts); ++index)
    {
        FontDrawText(&display, &font, parts[index].Data(), parts[index].Size(), x, 100,
                     colors[index]);
        x += static_cast<u16>(FontMeasureText(&font, parts[index].Data(), parts[index].Size()) + gap);
    }
}

void MemoryCardBrowser::DrawTitles(float pulse_phase, float opacity, u16 shift) const
{
    const auto cache_visible_titles = [&]()
    {
        if (HasSaves() && !g_renderer->CacheFontGlyphs(StringView{Saves()[m_selection].m_title}))
        {
            return false;
        }

        for (u32 index = 0; index < Saves().Size(); ++index)
        {
            const float y = 220.0f + (static_cast<float>(index) - m_menu_position) * 42.0f;
            const bool visible = y >= 0.0f && y < g_renderer->Display().height;

            if (visible && !g_renderer->CacheFontGlyphs(StringView{Saves()[index].m_title}))
            {
                return false;
            }
        }

        return true;
    };

    if (!cache_visible_titles())
    {
        g_renderer->ClearFontCache();
        cache_visible_titles();
    }

    const auto& display = g_renderer->Display();
    const Font font = UploadOsdFont(pulse_phase, opacity);
    DrawSlotTitle(display, font, m_port, opacity, shift);

    // After a slot switch the list slides in from the side it came from.
    const float slide = Absolute(m_slot_slide);
    const float list_opacity = opacity * (1.0f - slide);
    const s16 list_shift = static_cast<s16>(m_slot_slide * 48.0f + shift);
    const MemoryCardSlotState state = SlotState();

    if (state == MemoryCardSlotState::Saves)
    {
        DrawMemoryCardMenu(display, font, m_selection, m_menu_position, Saves().Data(),
                           static_cast<u32>(Saves().Size()), m_marquee_time, list_opacity,
                           list_shift);
    }
    else
    {
        const Color color =
        {
            .m_red = 0xa0,
            .m_green = 0xa0,
            .m_blue = 0xa0,
            .m_alpha = static_cast<u8>(0x78 * list_opacity),
        };

        StringView text{"No saves"};

        if (state == MemoryCardSlotState::Reading)
        {
            text = StringView{"Reading..."};
        }
        else if (state == MemoryCardSlotState::NoCard)
        {
            text = StringView{"No memory card"};
        }

        FontDrawText(&display, &font, text.Data(), text.Size(), osd_ring_left + list_shift, 220,
                     color);
    }

    constexpr StringView saves_hint{OSD_HINT_CROSS " Details" OSD_HINT_GAP OSD_HINT_SLOTS
                                    " Switch Slot" OSD_HINT_GAP OSD_HINT_BACK};
    constexpr StringView empty_hint{OSD_HINT_SLOTS " Switch Slot" OSD_HINT_GAP OSD_HINT_BACK};

    if (state == MemoryCardSlotState::Saves)
    {
        DrawHintBar(display, font, saves_hint, opacity, shift, OSD_HINT_ICON);
    }
    else
    {
        DrawHintBar(display, font, empty_hint, opacity, shift);
    }
}


static void WriteDigits(char* text, u32 value, u32 digits)
{
    while (digits != 0)
    {
        text[--digits] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
}

static u16 DrawWrappedSaveTitle(const gs_display_config& display, const Font& font,
                                StringView title, u16 x, u16 y, u32 title_width,
                                Color color, bool centered)
{
    // Wrap at glyph boundaries so Japanese titles can break without spaces.
    for (usize start = 0; start < title.Size();)
    {
        usize end = start;
        usize last_space = start;
        u32 space_width = 0;
        u32 width = 0;

        while (end < title.Size())
        {
            usize consumed;
            DecodeUtf8(title.Data() + end, title.Size() - end, &consumed);
            width += FontMeasureText(&font, title.Data() + end, consumed);

            if (width > title_width)
            {
                if (last_space > start && (!centered || space_width >= title_width * 4 / 5))
                {
                    end = last_space;
                }

                break;
            }

            if (title[end] == ' ')
            {
                last_space = end;
                space_width = width;
            }

            end += consumed;
        }

        const StringView line = title.Substr(start, end - start);

        if (centered)
        {
            DrawCenteredText(display, font, line, x, y, color);
        }
        else
        {
            FontDrawText(&display, &font, line.Data(), line.Size(), x, y, color);
        }

        y += 30;
        start = end;

        while (start < title.Size() && title[start] == ' ')
        {
            ++start;
        }
    }

    return y;
}

// Copies text, replacing '#' with a memory card's number.
static StringView WithCardNumber(char* buffer, usize size, const char* text, u32 port)
{
    usize length = 0;

    for (; text[length] != '\0' && length + 1 < size; ++length)
    {
        buffer[length] = text[length];

        if (text[length] == '#')
        {
            buffer[length] = static_cast<char>('1' + port);
        }
    }

    buffer[length] = '\0';
    return StringView{buffer, length};
}

static const char* ActionResultText(SaveAction action, SaveActionState state, u32 error)
{
    if (state == SaveActionState::Succeeded)
    {
        if (action == SaveAction::Copy)
        {
            return "Copied to Memory Card #";
        }

        return "Save deleted";
    }

    switch (error)
    {
    case OSD_CARD_ERROR_NO_CARD:
        return "No memory card in slot #";
    case OSD_CARD_ERROR_UNFORMATTED:
        return "Memory Card # is not formatted";
    case OSD_CARD_ERROR_FULL:
        return "Not enough space on Memory Card #";
    case OSD_CARD_ERROR_EXISTS:
        return "Memory Card # already has this save";
    case OSD_CARD_ERROR_TOO_MANY_FILES:
        return "This save has too many files to copy";
    default:
        break;
    }

    if (action == SaveAction::Copy)
    {
        return "Could not copy the save";
    }

    return "Could not delete the save";
}

void MemoryCardBrowser::DrawDetails(float pulse_phase, float opacity, SaveDetailsView view,
                                    SaveAction action, bool action_selected) const
{
    if (!HasSaves())
    {
        return;
    }

    const auto& save = Saves()[m_selection];
    const StringView title{save.m_title};

    if (!g_renderer->CacheFontGlyphs(title))
    {
        g_renderer->ClearFontCache();
        g_renderer->CacheFontGlyphs(title);
    }

    constexpr StringView details_hint{OSD_HINT_TRIANGLE " Copy" OSD_HINT_GAP OSD_HINT_SQUARE " Delete"
                                      OSD_HINT_GAP OSD_HINT_BACK};
    constexpr StringView confirm_hint{OSD_HINT_CROSS " Select" OSD_HINT_GAP OSD_HINT_BACK};
    constexpr StringView result_hint{OSD_HINT_CROSS " OK"};
    StringView hint = details_hint;

    switch (view)
    {
    case SaveDetailsView::Confirm:
        hint = confirm_hint;
        break;
    case SaveDetailsView::Working:
        hint = StringView{""};
        break;
    case SaveDetailsView::Result:
        hint = result_hint;
        break;
    default:
        break;
    }

    const Font font = UploadOsdFont(pulse_phase, opacity);
    const auto& display = g_renderer->Display();

    const Color header =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    const Color normal =
    {
        .m_red = 0xa0,
        .m_green = 0xa0,
        .m_blue = 0xa0,
        .m_alpha = static_cast<u8>(0x78 * opacity),
    };

    // The save icon sits to the right of x 392.
    constexpr u16 label_x = osd_ring_left;
    constexpr u16 value_x = label_x + 112;
    constexpr u8 metadata_scale = 85;
    constexpr u32 title_width = 296;

    if (view != SaveDetailsView::Details)
    {
        const u16 center_x = display.width / 2;
        // A copy's messages name the card it goes to.
        u32 card = m_port;
        const char* question = "Delete this save?";
        StringView verb{"Delete"};
        StringView working{"Deleting..."};

        if (action == SaveAction::Copy)
        {
            card = m_port ^ 1;
            question = "Copy this save to Memory Card #?";
            verb = StringView{"Copy"};
            working = StringView{"Copying..."};
        }

        char text[48];
        DrawCenteredText(display, font, WithCardNumber(text, sizeof(text), question, card), center_x, 80, header);
        DrawWrappedSaveTitle(display, font, title, center_x, 138, 560, normal, true);

        switch (view)
        {
        case SaveDetailsView::Confirm:
            DrawMenuEntry(display, font, "Cancel", center_x, 300, !action_selected,
                          header, normal, header.m_alpha);
            DrawMenuEntry(display, font, verb, center_x, 338, action_selected,
                          header, normal, header.m_alpha);
            break;
        case SaveDetailsView::Working:
            DrawCenteredText(display, font, working, center_x, 318, header);
            break;
        default:
        {
            const char* result = ActionResultText(action, m_action_state, m_action_error);
            DrawCenteredText(display, font, WithCardNumber(text, sizeof(text), result, card), center_x, 318,
                             header);
            break;
        }
        }

        DrawHintBar(display, font, hint, opacity);
        return;
    }

    const u16 y = DrawWrappedSaveTitle(display, font, title, label_x, 138, title_width, header, false);
    DrawHintBar(display, font, hint, opacity, 0, OSD_HINT_ICON);

    char size[] = "0000000KB";
    const u32 size_kb = save.m_size_bytes / 1024 + (save.m_size_bytes % 1024 != 0);
    u32 digits = 1;

    for (u32 value = size_kb; value >= 10; value /= 10)
    {
        ++digits;
    }

    WriteDigits(size, size_kb, digits);
    constexpr char suffix[] = "KB";

    for (u32 index = 0; index < sizeof(suffix); ++index)
    {
        size[digits + index] = suffix[index];
    }

    StringView size_value{"Unavailable"};

    if (save.m_size_known)
    {
        size_value = StringView{size, digits + sizeof(suffix) - 1};
    }

    char modified[] = "0000-00-00 00:00";
    const bool valid_date = save.m_modified_year > 0 && save.m_modified_year <= 9999 &&
                            save.m_modified_month >= 1 && save.m_modified_month <= 12 &&
                            save.m_modified_day >= 1 && save.m_modified_day <= 31 &&
                            save.m_modified_hour < 24 && save.m_modified_minute < 60;
    WriteDigits(modified + 0, save.m_modified_year, 4);
    WriteDigits(modified + 5, save.m_modified_month, 2);
    WriteDigits(modified + 8, save.m_modified_day, 2);
    WriteDigits(modified + 11, save.m_modified_hour, 2);
    WriteDigits(modified + 14, save.m_modified_minute, 2);
    StringView modified_value{"Unavailable"};

    if (valid_date)
    {
        modified_value = StringView{modified};
    }

    const auto draw_row = [&](StringView label, StringView value, u16 row_y)
    {
        FontDrawText(&display, &font, label.Data(), label.Size(), label_x, row_y,
                     normal, metadata_scale);
        FontDrawText(&display, &font, value.Data(), value.Size(), value_x, row_y,
                     header, metadata_scale);
    };

    char free_space[] = "0000000KB";
    StringView free_value{"Checking..."};

    if (m_free_known[m_port])
    {
        const u32 free_kb = m_free_kilobytes[m_port];
        u32 free_digits = 1;

        for (u32 value = free_kb; value >= 10; value /= 10)
        {
            ++free_digits;
        }

        WriteDigits(free_space, free_kb, free_digits);

        for (u32 index = 0; index < sizeof(suffix); ++index)
        {
            free_space[free_digits + index] = suffix[index];
        }

        free_value = StringView{free_space, free_digits + sizeof(suffix) - 1};
    }

    draw_row("Size:", size_value, y + 16);
    draw_row("Last Modified:", modified_value, y + 44);
    draw_row("Card Free:", free_value, y + 72);
}
