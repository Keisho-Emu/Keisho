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
// Setting a title's test-menu settings before it boots.

#include "hw/game_settings.h"

#include <algorithm>

namespace sm2::hw {
namespace {

std::span<u8> store_of(Machine& machine, const rom::SettingSpec& spec)
{
    return machine.store(spec.store == rom::SettingSpec::Store::Eeprom ? Machine::Store::Eeprom
                                                                          : Machine::Store::Backup);
}

u16 checksum(std::span<const u8> store, const rom::SettingSpec::Check& check)
{
    // Bytes past `to` are the zero padding.
    const u32  end = check.to + check.pad;
    const auto at  = [&](u32 i) -> u8 { return i >= check.to ? 0 : store[check.swap ? i ^ 1 : i]; };
    if (check.algo == rom::SettingSpec::Check::Algo::Sum8) {
        u16 value = static_cast<u16>(check.init);
        for (u32 i = check.from; i < end; ++i) value = static_cast<u16>(value + at(i));
        return value;
    }
    if (check.algo == rom::SettingSpec::Check::Algo::Sum16) {
        u16 value = static_cast<u16>(check.init);
        for (u32 i = check.from; i + 1 < end; i += 2) value = static_cast<u16>(value + (at(i) | (at(i + 1) << 8)));
        return value;
    }
    if (check.algo != rom::SettingSpec::Check::Algo::Crc16) {
        const bool add   = check.algo == rom::SettingSpec::Check::Algo::S32aAdd;
        u32        value = check.init;
        const bool after = check.algo == rom::SettingSpec::Check::Algo::DataEast;
        const auto shift = [&] {
            const bool top = (value & 0x80000000u) != 0;
            value <<= 1;
            if (after ? (value & 0x80000000u) != 0 : top) value = add ? value + 0x10210000u : value ^ 0x10210000u;
        };
        for (u32 i = check.from; i < end; ++i) {
            value = (value & 0xffffff00u) + at(i);
            for (int bit = 0; bit < 8; ++bit) shift();
        }
        for (u32 bit = 0; bit < check.flush; ++bit) shift();
        return static_cast<u16>(value >> 16);
    }
    u16 value = static_cast<u16>(check.init);
    for (u32 i = check.from; i < end; ++i) {
        value = static_cast<u16>(value ^ (at(i) << 8));
        for (int bit = 0; bit < 8; ++bit) {
            value = static_cast<u16>((value & 0x8000) != 0 ? (value << 1) ^ 0x1021 : value << 1);
        }
    }
    return static_cast<u16>(value ^ check.xorout);
}

u16 stored(std::span<const u8> store, const rom::SettingSpec::Check& check)
{
    const u8 first = store[check.at], second = store[check.at + 1];
    return static_cast<u16>(check.big_endian ? (first << 8) | second : (second << 8) | first);
}

bool fits(std::span<const u8> store, const rom::SettingSpec& spec)
{
    for (const u32 offset : spec.offsets) {
        if (offset >= store.size()) return false;
    }
    for (const rom::SettingSpec::Option& option : spec.options) {
        for (const auto& [offset, value] : option.also) {
            if (offset >= store.size()) return false;
        }
    }
    for (const rom::SettingSpec::Check& check : spec.checks) {
        if (check.to > store.size() || check.at + 2 > store.size()) return false;
    }
    for (const auto& [offset, bytes] : spec.signatures) {
        if (offset + bytes.size() > store.size()) return false;
    }
    return true;
}

}  // namespace

std::optional<u32> current_setting(Machine& machine, const rom::SettingSpec& spec)
{
    const std::span<u8> store = store_of(machine, spec);
    if (!spec.present() || !fits(store, spec)) return std::nullopt;
    // A blank store (all 0x00 or all 0xFF) can pass a CRC; the program
    // would write its factory block over it.
    if (std::all_of(store.begin(), store.end(), [&](u8 b) { return b == store.front(); })) return std::nullopt;
    for (const rom::SettingSpec::Check& check : spec.checks) {
        if (checksum(store, check) != stored(store, check)) return std::nullopt;
    }
    for (const auto& [offset, bytes] : spec.signatures) {
        if (!std::equal(bytes.begin(), bytes.end(), store.begin() + offset)) return std::nullopt;
    }
    const u8 value = store[spec.offsets.front()] & spec.mask;
    for (const u32 offset : spec.offsets) {
        if ((store[offset] & spec.mask) != value) return std::nullopt;
    }
    for (u32 i = 0; i < spec.options.size(); ++i) {
        if ((spec.options[i].value & spec.mask) == value) return i;
    }
    return std::nullopt;
}

SettingResult apply_setting(Machine& machine, const rom::SettingSpec& spec, u32 index)
{
    const std::optional<u32> now = current_setting(machine, spec);
    if (!now || index >= spec.options.size()) return SettingResult::NotReady;
    if (*now == index) return SettingResult::Unchanged;

    const std::span<u8> store = store_of(machine, spec);
    for (const u32 offset : spec.offsets) {
        store[offset] = static_cast<u8>((store[offset] & ~spec.mask) | (spec.options[index].value & spec.mask));
    }
    for (const auto& [offset, value] : spec.options[index].also) {
        store[offset] = value;
    }
    for (const rom::SettingSpec::Check& check : spec.checks) {
        const u16 value = checksum(store, check);
        store[check.at]     = static_cast<u8>(check.big_endian ? value >> 8 : value);
        store[check.at + 1] = static_cast<u8>(check.big_endian ? value : value >> 8);
    }
    return SettingResult::Applied;
}

}  // namespace sm2::hw
