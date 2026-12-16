// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "Core/MSB_StatTracker.h"

TEST(MSBFielder, AllContactPathsUseTheSameBatterBaseline)
{
  StatTracker::FielderTracker defense;
  auto& player = defense.fielder_map.at(3);
  player.current_pos = 7;
  defense.newBatter();

  for (u8 disruption : {0, 2, 16})
  {
    const auto first = defense.snapshot(3, 7, 22, disruption);
    EXPECT_FALSE(first.fielder_swapped_for_batter);
    EXPECT_EQ(first.bobble, disruption);
  }

  player.current_pos = 1;
  const auto bobble = defense.snapshot(3, 1, 22, 2);
  const auto recovery = defense.snapshot(3, 1, 22, 0);
  EXPECT_TRUE(bobble.fielder_swapped_for_batter);
  EXPECT_TRUE(recovery.fielder_swapped_for_batter);
  EXPECT_FALSE(defense.snapshot(7, 7, 22, 0).fielder_swapped_for_batter);

  defense.newBatter();
  EXPECT_FALSE(defense.snapshot(3, 1, 22, 0).fielder_swapped_for_batter);
  EXPECT_TRUE(recovery.fielder_swapped_for_batter);
}

TEST(MSBFielder, UnknownRosterSlotDoesNotAddAPlayer)
{
  StatTracker::FielderTracker defense;
  const auto size = defense.fielder_map.size();
  EXPECT_FALSE(defense.snapshot(0xff, 1, 22, 0).fielder_swapped_for_batter);
  EXPECT_EQ(defense.fielder_map.size(), size);
}
