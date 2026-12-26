// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "UICommon/GameFile.h"

TEST(NetPlayName, FindsTheGameID)
{
  using UICommon::GetGameIDFromNetPlayName;
  EXPECT_EQ(GetGameIDFromNetPlayName("Mario Superstar Baseball (GYQE01)"), "GYQE01");
  EXPECT_EQ(GetGameIDFromNetPlayName("Mario Golf: Toadstool Tour (GFTE01)"), "GFTE01");
  EXPECT_EQ(GetGameIDFromNetPlayName("Mario Golf: Toadstool Tour (GFTE01, Revision 1)"), "GFTE01");

  // Mods
  EXPECT_EQ(GetGameIDFromNetPlayName("Superstar Baseball with more characters (GYQE01)"), "GYQE01");
  EXPECT_EQ(GetGameIDFromNetPlayName("My mod (beta) (GYQE01, Revision 1)"), "GYQE01");
  EXPECT_EQ(GetGameIDFromNetPlayName("Not golf (GFTE01) (GYQE01)"), "GYQE01");
  EXPECT_EQ(GetGameIDFromNetPlayName(" (GYQE01)"), "GYQE01");

  // Not made by GetNetPlayName, or without an ID
  for (const char* name : {"", "UNKNOWN", "GYQE01", "(GYQE01)", "Name (GYQE01", "Name (GYQE01) x",
                           "Name (GYQE01) ", ")", " ()", " ("})
  {
    EXPECT_EQ(GetGameIDFromNetPlayName(name), "") << name;
  }
}
