// ██╗  ██╗███████╗██╗███████╗██╗  ██╗ ██████╗
// ██║ ██╔╝██╔════╝██║██╔════╝██║  ██║██╔═══██╗
// █████╔╝ █████╗  ██║███████╗███████║██║   ██║
// ██╔═██╗ ██╔══╝  ██║╚════██║██╔══██║██║   ██║
// ██║  ██╗███████╗██║███████║██║  ██║╚██████╔╝
// ╚═╝  ╚═╝╚══════╝╚═╝╚══════╝╚═╝  ╚═╝ ╚═════╝
//            継 承  ( k e i s h ō )
//
// A Sega Model 1, 2 & 3 arcade emulator.
// Copyright (c) 2025+ Daniel Martin (dmanlfc)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This header must not be removed. Keisho is licensed under the GNU General
// Public License, version 3 or later, with additional terms under section 7 of
// that licence. See LICENSE and NOTICE.
//
//
// The game list as a cover wheel: a carousel with weight, after the "Cover
// Wheel" design of BlackBearReloaded's ps5-homebrew-ui (GPL-3.0-or-later, as
// drawn in mihawk-99/PS5_VKHomebrewUI's src/concepts/carousel.cpp). Redrawn
// here with ImGui's draw lists, so it runs wherever Keisho does.
//
// The wheel has a position and a velocity: the stick scrubs it, it coasts and
// a spring snaps it to a cover; the ends stretch and bounce. Covers are placed,
// sized and lit by their distance from the centre and drawn far to near, with
// a reflection on the floor. The caption waits for the wheel to settle, so
// fast scrubbing never strobes text. Cross lifts the centred cover beside a
// frosted details panel, and Cross again plays it.

#pragma once

#include <imgui.h>

#include <string>
#include <vector>

/// DualSense buttons drawn with ImGui shapes, and a row of hints made of them
/// ("Cross Open", "L2 R2 Category"), shared by the game wheel and the settings.
namespace sm2::osd::pad {

enum class Glyph { Cross, Circle, Triangle, Square, LStick, DPad, L1, R1, L2, R2 };

/// One hint: a run of buttons and what they do.
struct Hint {
    std::vector<Glyph> glyphs;
    std::string        label;
};

/// A button of radius `r` centred at `c`.
void glyph(ImDrawList* list, ImFont* font, Glyph which, ImVec2 c, float r);

/// The hints, right-aligned at `right` and centred on `y`, at the scale `u`
/// (1 for a 720-line screen), labels in `ink`.
void hints_row(ImDrawList* list, ImFont* font, float u, float right, float y, const std::vector<Hint>& hints,
               ImU32 ink = IM_COL32(255, 255, 255, 255));

}  // namespace sm2::osd::pad
