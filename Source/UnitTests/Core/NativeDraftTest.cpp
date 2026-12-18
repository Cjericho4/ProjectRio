// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "Core/HLE/NativeDraft.h"

namespace NativeAppearance
{
TEST(NativeDraft, PickOrderAcrossBothSides)
{
  std::array<Club, 2> clubs;
  std::array<Draft, 2> teams;
  for (unsigned t = 0; t < teams.size(); ++t)
  {
    for (unsigned i = 0; i < clubs[t].size(); ++i)
      clubs[t][i] = {2, std::to_string(t) + "-" + std::to_string(i)};
    teams[t].Bind(&clubs[t]);
    Slots picks{0, 255, 2, 255, 255, 255, 255, 255, 255};
    teams[t].Confirm(picks);
    picks[1] = 2;
    teams[t].Confirm(picks);
    picks.fill(2);
    teams[t].Confirm(picks);
    for (unsigned i = 0; i < picks.size(); ++i)
      teams[t].Sort(i, i);
  }
  EXPECT_EQ(teams[0].Identity(2, 2), "0-0");
  EXPECT_EQ(teams[1].Identity(2, 2), "1-0");
  teams[0].Swap(1, 2, true);
  teams[1].Swap(1, 2, false);
  EXPECT_EQ(teams[0].Identity(2, 2), "0-1");
  EXPECT_EQ(teams[1].Identity(2, 2), "1-0");
  EXPECT_EQ(teams[1].Identity(8, 2), "1-8");
  EXPECT_TRUE(teams[0].Identity(8, 3).empty());
  EXPECT_TRUE(teams[0].Identity(9, 2).empty());
  teams[0].Bind(nullptr);
  EXPECT_TRUE(teams[0].Identity(1, 2).empty());
  EXPECT_EQ(teams[1].Identity(1, 2), "1-1");
}

TEST(NativeDraft, SortUndoAndUnmatchedCharacters)
{
  Club club{};
  club[0] = {1, "captain"};
  club[1] = {2, "first"};
  club[2] = {2, "second"};
  club[3] = {5, "other"};
  Draft state;
  state.Bind(&club);
  Slots picks{1, 2, 5, 2, 255, 255, 255, 255, 255};
  state.Confirm(picks);
  picks[1] = 255;
  state.Confirm(picks);
  picks[6] = 2;
  state.Confirm(picks);
  picks[4] = 2;
  state.Confirm(picks);
  state.Sort(0, 3);
  state.Sort(1, 6);
  state.Sort(2, 0);
  state.Sort(3, 2);
  state.Sort(4, 4);
  EXPECT_EQ(state.Identity(0, 2), "second");
  EXPECT_EQ(state.Identity(1, 2), "first");
  EXPECT_EQ(state.Identity(2, 1), "captain");
  EXPECT_EQ(state.Identity(3, 5), "other");
  EXPECT_TRUE(state.Identity(4, 2).empty());
  state.Swap(0, 255, true);
  EXPECT_EQ(state.Kit(0, 2), 2u);
  state.Reset();
  state.Sort(0, 3);
  EXPECT_TRUE(state.Identity(0, 2).empty());
}
}  // namespace NativeAppearance
