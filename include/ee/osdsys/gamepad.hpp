// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/status_feed.hpp>

enum class Stick : u8
{
    Left,
    Right,
};

enum class Button : u8
{
    Select, L3, R3, Start,
    Up, Right, Down, Left,
    L2, R2, L1, R1,
    Triangle, Circle, Cross, Square,
};

class Gamepad
{
public:
    bool Initialize(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                    u8* loadfile_buffer);
    bool Stop(ee_sif_command_context& sif);
    void Update();

    f32 GetX(Stick stick) const;
    f32 GetY(Stick stick) const;
    bool IsDown(Button button) const;
    bool WasPressed(Button button) const;
    bool WasReleased(Button button) const;
    u8 GetPressure(Button button) const;
    // Whether a controller is in port 0 or 1.
    bool IsConnected(u32 port) const;

private:
    StatusFeed m_feed;
    u32 m_axes{ 0x80808080 };
    u16 m_buttons{};
    u16 m_previous_buttons{};
    bool m_connected{};
    bool m_port2_connected{};
    bool m_module_loaded{};
};

// Set by osdsys_main during controller setup.
extern Gamepad* g_gamepad;
