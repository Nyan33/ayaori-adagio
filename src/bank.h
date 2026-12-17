// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <vector>
namespace adagio {
struct Take {
    std::vector<int16_t> pcm;
    uint32_t frames{};
    float gain{};
    float speed{};
};
constexpr unsigned Keys=88, Layers=3, Release=Keys*Layers, Pedal=Release+Keys;
using Bank=std::array<Take,Pedal+4>;
// Constructed once, on a host worker; repeated instruments share immutable audio.
const Bank& samples();
}
