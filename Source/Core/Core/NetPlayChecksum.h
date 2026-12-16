// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <map>
#include <optional>

#include "Common/CommonTypes.h"

namespace NetPlay
{
// The previous sender first transmitted bucket 11 at frame 1000. Its final sample was frame 719.
constexpr bool IsChecksumFrame(u64 frame)
{
  return frame >= 719 && frame % 60 == 59;
}

class ChecksumTracker
{
public:
  struct Mismatch
  {
    u32 expected;
    u32 received;
  };

  // The NetPlay channel is reliable and ordered per sender, but peers can advance independently.
  std::optional<Mismatch> Record(u8 player, u32 frame, u32 value, size_t player_count)
  {
    auto& last = m_last_frame[player];
    if (frame <= last)
      return std::nullopt;
    last = frame;

    auto [it, inserted] = m_pending.try_emplace(frame, Sample{value, 0});
    auto& sample = it->second;
    if (!inserted && sample.value != value)
      return Mismatch{sample.value, value};

    if (++sample.count >= player_count)
      m_pending.erase(it);
    return std::nullopt;
  }

private:
  struct Sample
  {
    u32 value;
    size_t count;
  };

  std::map<u8, u32> m_last_frame;
  std::map<u32, Sample> m_pending;
};
}  // namespace NetPlay
