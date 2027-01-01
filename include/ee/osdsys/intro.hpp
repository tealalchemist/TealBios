// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

constexpr usize intro_capacity = 8192;

class Gamepad;
class OsdUi;

// Start or the confirm button skips to the fade into the menu.
bool PlayIntro(const u8* data, usize size, OsdUi& ui, Gamepad& gamepad);
