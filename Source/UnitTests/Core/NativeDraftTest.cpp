// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "Core/HLE/NativeDraft.h"

namespace NativeAppearance
{
TEST(NativeDraft, ConfirmInSelectionOrderAndFollowBothMenus)
{
  Draft state;
  Slots picks{0, 255, 2, 255, 255, 255, 255, 255, 255};
  state.Confirm(picks);
  picks[1] = 2;
  state.Confirm(picks);
  picks[3] = 2;
  state.Confirm(picks);
  state.Sort(3, 1);
  state.Sort(4, 2);
  state.Sort(5, 3);
  EXPECT_EQ(state.Kit(3), 1u);
  EXPECT_EQ(state.Kit(4), 0u);
  state.Swap(3, 4, true);
  state.Swap(4, 0, true);
  state.Swap(3, 1, true);
  state.Swap(5, 2, true);
  state.Swap(2, 1, false);
  EXPECT_EQ(state.Kit(0), 1u);
  EXPECT_EQ(state.Kit(1), 0u);
  EXPECT_EQ(state.Kit(2), 2u);
  EXPECT_EQ(state.Kit(5), Unassigned);
}

TEST(NativeDraft, UndoDoesNotRenumberOtherPlayers)
{
  Draft state;
  Slots picks{0, 2, 2, 2, 255, 255, 255, 255, 255};
  state.Confirm(picks);
  picks[2] = 255;
  state.Confirm(picks);
  picks[5] = 2;
  state.Confirm(picks);
  picks[4] = 2;
  state.Confirm(picks);
  for (unsigned i = 0; i < picks.size(); ++i)
    state.Sort(i, i);
  EXPECT_EQ(state.Kit(1), 0u);
  EXPECT_EQ(state.Kit(2), Unassigned);
  EXPECT_EQ(state.Kit(3), 2u);
  EXPECT_EQ(state.Kit(5), 1u);
  EXPECT_EQ(state.Kit(4), Unassigned);
  state.Swap(3, 255, true);
  EXPECT_EQ(state.Kit(3), 2u);
  state.Reset();
  state.Sort(1, 1);
  EXPECT_EQ(state.Kit(1), Unassigned);
  EXPECT_EQ(state.Kit(255), Unassigned);
}

TEST(NativeDraft, BindStatsOnlyToTheSelectedTeamAndCharacter)
{
  draft.Reset();
  draft.Confirm({0, 2, 2, 2, 3, 3, 3, 3, 3});
  draft.Sort(0, 1);
  active = true;
  EXPECT_NE(Identity(0, 0, 2).find("native-dk-07"), std::string::npos);
  EXPECT_TRUE(Identity(1, 0, 2).empty());
  EXPECT_TRUE(Identity(0, 0, 3).empty());
  EXPECT_TRUE(Identity(0, 1, 2).empty());
  active = false;
  EXPECT_TRUE(Identity(0, 0, 2).empty());
  draft.Reset();
}
}  // namespace NativeAppearance
