// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/osdsys/draw.hpp>
#include <ee/osdsys/string_view.hpp>

// The menu accent colour: the cube, its lights, the startup animation's
// lights, the selected-text glow and the connection indicator.
void SetOsdAccent(u32 index);
u32 OsdAccentIndex();
StringView OsdAccentName(u32 index);
// The accent at full intensity scaled by intensity (0-255), with this alpha.
Color OsdAccent(u8 intensity, u8 alpha);
// Recolours a teal colour (green and blue carry the shade) in the accent.
// Teal returns it unchanged.
Color OsdAccentTint(Color teal);
