// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "Core/NetPlayChecksum.h"

TEST(NetPlayChecksum, OneSamplePerSecondAfterWarmup)
{
  for (u64 frame = 0; frame < 719; ++frame)
    EXPECT_FALSE(NetPlay::IsChecksumFrame(frame));
  for (u64 start = 719; start < 6000; start += 60)
  {
    EXPECT_TRUE(NetPlay::IsChecksumFrame(start));
    for (u64 frame = start + 1; frame < start + 60; ++frame)
      EXPECT_FALSE(NetPlay::IsChecksumFrame(frame));
  }
}

TEST(NetPlayChecksum, DelayedPeerAcrossSlotReuse)
{
  NetPlay::ChecksumTracker tracker;
  // Different ball positions sampled at two frames that shared a legacy slot.
  constexpr u32 early = 2819;
  constexpr u32 late = 3779;
  static_assert((early / 60) % 16 == (late / 60) % 16);
  EXPECT_FALSE(tracker.Record(1, early, 0x3b662f24, 2));
  EXPECT_FALSE(tracker.Record(1, late, 0x8114d01d, 2));
  EXPECT_FALSE(tracker.Record(2, early, 0x3b662f24, 2));
  EXPECT_FALSE(tracker.Record(2, late, 0x8114d01d, 2));
}

TEST(NetPlayChecksum, DuplicateCannotHideActualMismatch)
{
  NetPlay::ChecksumTracker tracker;
  EXPECT_FALSE(tracker.Record(2, 719, 12, 2));
  EXPECT_FALSE(tracker.Record(2, 719, 12, 2));
  EXPECT_FALSE(tracker.Record(2, 779, 34, 2));
  const auto mismatch = tracker.Record(1, 719, 13, 2);
  ASSERT_TRUE(mismatch);
  EXPECT_EQ(mismatch->expected, 12u);
  EXPECT_EQ(mismatch->received, 13u);
}

TEST(NetPlayChecksum, NewGameStartsWithNoPendingFrames)
{
  NetPlay::ChecksumTracker tracker;
  EXPECT_FALSE(tracker.Record(3, 719, 1, 3));
  EXPECT_FALSE(tracker.Record(1, 719, 1, 3));
  tracker = {};
  EXPECT_FALSE(tracker.Record(1, 719, 2, 3));
  EXPECT_FALSE(tracker.Record(3, 719, 2, 3));
  EXPECT_TRUE(tracker.Record(2, 719, 1, 3));
}
