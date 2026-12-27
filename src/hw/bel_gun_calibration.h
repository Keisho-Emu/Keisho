#pragma once

// Behind Enemy Lines' gun calibration, filled in while the game has none.

#include "core/types.h"

#include <cstring>
#include <span>

namespace sm2::hw {

/// The game keeps a MIN and a DEL byte per gun axis in work RAM and derives an
/// origin and a scale from them. An EEPROM never calibrated leaves the bytes at
/// 0xff, which puts the sight off the screen whatever the gun sends. Store the
/// calibration games.xml's aim points are drawn for, MIN 00 and DEL FF.
/// Returns whether it wrote one; a calibration made in the test menu is kept.
inline bool seed_bel_gun_calibration(std::span<u8> work_ram)
{
    // Offsets into work RAM (0x500000); player 2's follow at +1 and +4.
    constexpr usize kMinX = 0xa8607, kMinY = 0xa8609, kDelX = 0xa860b, kDelY = 0xa860d;
    constexpr usize kOriginX = 0xa17d4, kScaleX = 0xa021c, kOriginY = 0xa2230, kScaleY = 0xa0224;

    if (work_ram.size() <= kDelY + 1) return false;

    const auto put = [&](usize offset, float value) {
        std::memcpy(work_ram.data() + offset, &value, sizeof(value));
    };
    bool seeded = false;
    for (usize player = 0; player < 2; ++player) {
        u8& min_x = work_ram[kMinX + player];
        u8& min_y = work_ram[kMinY + player];
        u8& del_x = work_ram[kDelX + player];
        u8& del_y = work_ram[kDelY + player];
        if (min_x != 0xff || min_y != 0xff || del_x != 0xff || del_y != 0xff) continue;

        min_x = 0x00;
        min_y = 0x00;
        // The sight sits at (raw - origin) / scale, about 0 to 2 from the left
        // and from the bottom. The game only derives these at boot and on
        // leaving its calibration, so write them too.
        put(kOriginX + player * 4, 0.0f);
        put(kScaleX + player * 4, 127.5f);
        put(kOriginY + player * 4, 0.0f);
        put(kScaleY + player * 4, 127.5f);
        seeded = true;
    }
    return seeded;
}

}  // namespace sm2::hw
