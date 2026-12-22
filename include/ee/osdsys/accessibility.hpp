// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Applies the accessibility bits of the settings word.
void SetOsdAccessibility(u32 options);
// The cube holds still, the glow stops pulsing, rings snap to the selection
// and menus fade without sliding.
bool OsdReducedMotion();
// Menu text and the connection indicator are drawn brighter.
bool OsdHighContrast();
// Moves position toward target by rate of the distance, or straight to it
// under reduced motion.
float OsdApproach(float position, float target, float rate);
