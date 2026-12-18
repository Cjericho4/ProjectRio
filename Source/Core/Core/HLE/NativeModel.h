// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "Common/CommonTypes.h"

namespace NativeAppearance
{
constexpr u32 MaxSourceBytes = 1024 * 1024;
constexpr u32 MaxGrowth = 16 * 1024;
constexpr u32 MemStart = 0x80000000;
constexpr u32 MemEnd = 0x81800000;

// GPC root offsets are big-endian. The last entry is optional actor effects.
inline bool CompatibleLayout(std::span<const u8> source, std::span<const u8> fitted)
{
  if (source.size() < 20 || source.size() > MaxSourceBytes || fitted.size() < source.size())
    return false;
  const auto growth = fitted.size() - source.size();
  if (growth > MaxGrowth || growth % 32)
    return false;
  const auto read = [](std::span<const u8> model) {
    std::array<u32, 5> offsets;
    for (auto& value : offsets)
    {
      value = (u32(model[0]) << 24) | (u32(model[1]) << 16) | (u32(model[2]) << 8) | model[3];
      model = model.subspan(4);
    }
    return offsets;
  };
  const auto src = read(source);
  const auto dst = read(fitted);
  const auto valid = [](const auto& offsets, size_t length) {
    return offsets[0] >= 20 && offsets[0] < offsets[1] && offsets[1] < offsets[2] &&
           offsets[2] < offsets[3] && offsets[3] < length &&
           (!offsets[4] || (offsets[3] < offsets[4] && offsets[4] < length));
  };
  if (!valid(src, source.size()) || !valid(dst, fitted.size()) || src[0] != dst[0] ||
      dst[1] < src[1])
    return false;
  // Insertions are allowed only before the actor layout and before the skin data.
  const auto panel = dst[1] - src[1];
  return panel <= growth && panel % 32 == 0 && dst[2] == src[2] + panel &&
         dst[3] == src[3] + growth && dst[4] == (src[4] ? src[4] + growth : 0);
}

struct ModelSizes
{
  u32 far_bytes = 0;
  u32 near_bytes = 0;
};

struct ModelPool
{
  u32 base;
  u32 length;
  ModelSizes strides;

  // Nine fielders, four close actors, then one cache per view.
  u32 Capacity(u32 body) const
  {
    const auto [far_size, near_size] = strides;
    if (base < MemStart || base >= MemEnd || base % 32 || !far_size || !near_size ||
        far_size % 32 || near_size % 32 || length > MemEnd - base ||
        length != 10ULL * far_size + 5ULL * near_size || body < base || body - base >= length)
      return 0;
    const u32 offset = body - base;
    if (offset < 9 * far_size)
      return offset % far_size == 0 ? far_size : 0;
    const u32 close_offset = offset - 9 * far_size;
    return close_offset < 4 * near_size && close_offset % near_size == 0 ? near_size : 0;
  }
};
}  // namespace NativeAppearance
