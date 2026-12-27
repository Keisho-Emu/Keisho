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
// Setting a title's test-menu settings (difficulty, country) before it boots,
// by editing the block it keeps in EEPROM or backup RAM and fixing its
// checksums.

#pragma once

#include "core/types.h"
#include "hw/machine.h"
#include "rom/game.h"

#include <optional>

namespace sm2::hw {

enum class SettingResult {
    Applied,    ///< The store now holds the option.
    Unchanged,  ///< It already did.
    NotReady,   ///< Blank, corrupt or an unknown layout; left untouched.
};

/// Write `spec.options[index]` into the machine's store. Nothing is touched
/// unless every check verifies and every copy holds a known option, so a
/// blank store or a clone with another layout is left alone.
SettingResult apply_setting(Machine& machine, const rom::SettingSpec& spec, u32 index);

/// The option index the store holds now, or nothing when it is not valid.
[[nodiscard]] std::optional<u32> current_setting(Machine& machine, const rom::SettingSpec& spec);

}  // namespace sm2::hw
