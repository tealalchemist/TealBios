// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/gamepad.hpp>
#include <ee/osdsys/iop_module.hpp>

#include <common/log.h>

Gamepad* g_gamepad = nullptr;

bool Gamepad::Initialize(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                         u8* loadfile_buffer)
{
    if (!m_module_loaded)
    {
        m_module_loaded = EnsureSio2ManLoaded(sif, loadfile, loadfile_buffer)
            && LoadIopModule(sif, loadfile, loadfile_buffer, "rom0:OSDPAD");
    }

    if (!m_module_loaded || !m_feed.Start(sif, OSD_PAD_SERVICE))
    {
        log_warning("OSDPAD initialization failed");
        return false;
    }

    return true;
}

bool Gamepad::Stop(ee_sif_command_context& sif)
{
    return m_feed.Stop(sif);
}

void Gamepad::Update()
{
    m_previous_buttons = m_buttons;
    u32 buttons;

    if (m_feed.Read(buttons, m_axes))
    {
        m_connected = (buttons & OSD_PAD_CONNECTED) != 0;
        m_port2_connected = (buttons & OSD_PAD2_CONNECTED) != 0;
        m_buttons = static_cast<u16>(buttons);
    }
}

static f32 NormalizeAxis(u8 value)
{
    const int offset = static_cast<int>(value) - 128;

    if (offset < 0)
    {
        return offset / 128.0f;
    }

    return offset / 127.0f;
}

f32 Gamepad::GetX(Stick stick) const
{
    if (!m_connected)
    {
        return 0.0f;
    }

    u32 shift = 0;

    if (stick == Stick::Left)
    {
        shift = 16;
    }

    return NormalizeAxis(static_cast<u8>(m_axes >> shift));
}

f32 Gamepad::GetY(Stick stick) const
{
    if (!m_connected)
    {
        return 0.0f;
    }

    u32 shift = 8;

    if (stick == Stick::Left)
    {
        shift = 24;
    }

    return -NormalizeAxis(static_cast<u8>(m_axes >> shift));
}

static u16 ButtonMask(Button button)
{
    return static_cast<u16>(1u << static_cast<u8>(button));
}

bool Gamepad::IsDown(Button button) const
{
    return (m_buttons & ButtonMask(button)) != 0;
}

bool Gamepad::WasPressed(Button button) const
{
    return IsDown(button) && (m_previous_buttons & ButtonMask(button)) == 0;
}

bool Gamepad::WasReleased(Button button) const
{
    return !IsDown(button) && (m_previous_buttons & ButtonMask(button)) != 0;
}

bool Gamepad::IsConnected(u32 port) const
{
    if (port == 0)
    {
        return m_connected;
    }

    return port == 1 && m_port2_connected;
}

u8 Gamepad::GetPressure(Button button) const
{
    if (IsDown(button))
    {
        return 255;
    }

    return 0;
}
