// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstdlib>
#include <gtest/gtest.h>

#include "Core/HLE/HLE.h"

#include "Core/HLE/NativeDraft.h"
#include "Core/HLE/NativeModel.h"

namespace NativeAppearance
{
TEST(NativeDraft, RejectIncompleteLaunch)
{
  EXPECT_FALSE(HLE::LoadNativeLeague("", std::string(64, 'a')));
  EXPECT_FALSE(HLE::LoadNativeLeague("models", ""));
}

TEST(NativeDraft, LocalCloneMakerPackage)
{
  const char* folder = std::getenv("MSSB_TEST_NATIVE_DIR");
  const char* digest = std::getenv("MSSB_TEST_NATIVE_DIGEST");
  if (!folder && !digest)
    GTEST_SKIP() << "Set MSSB_TEST_NATIVE_DIR and MSSB_TEST_NATIVE_DIGEST for a local league game.";
  ASSERT_NE(folder, nullptr);
  ASSERT_NE(digest, nullptr);
  ASSERT_TRUE(HLE::LoadNativeLeague(folder, digest));
  std::string wrong = digest;
  wrong[0] = wrong[0] == '0' ? '1' : '0';
  EXPECT_FALSE(HLE::LoadNativeLeague(folder, wrong));
}

TEST(NativeDraft, SlotBoundsExcludeBothCachesAndUnalignedAddresses)
{
  const u32 base = 0x80500000;
  constexpr u32 far_size = 78016;
  constexpr u32 near_size = 156576;
  ModelPool pool{base, 10 * far_size + 5 * near_size, {far_size, near_size}};
  for (u32 i = 0; i < 9; ++i)
    EXPECT_EQ(pool.Capacity(base + i * far_size), far_size);
  for (u32 i = 0; i < 4; ++i)
    EXPECT_EQ(pool.Capacity(base + 9 * far_size + i * near_size), near_size);
  EXPECT_EQ(pool.Capacity(base - 32), 0u);
  EXPECT_EQ(pool.Capacity(base + 32), 0u);
  EXPECT_EQ(pool.Capacity(base + 9 * far_size + 4 * near_size), 0u);
  EXPECT_EQ(pool.Capacity(base + pool.length - far_size), 0u);
  EXPECT_EQ(pool.Capacity(base + pool.length), 0u);
  pool.base = MemEnd - 32;
  EXPECT_EQ(pool.Capacity(pool.base), 0u);
  pool.base = base;
  pool.length -= 32;
  EXPECT_EQ(pool.Capacity(base), 0u);
  pool.strides = {0xffffffe0, 0xffffffe0};
  EXPECT_EQ(pool.Capacity(base), 0u);
}

TEST(NativeDraft, RelocatedModelSections)
{
  std::array<u8, 192> source{};
  source[3] = 32;
  source[7] = 64;
  source[11] = 96;
  source[15] = 128;
  source[19] = 160;
  EXPECT_TRUE(CompatibleLayout(source, source));
  std::array<u8, 256> fitted{};
  fitted[3] = 32;
  fitted[7] = 96;
  fitted[11] = 128;
  fitted[15] = 192;
  fitted[19] = 224;
  EXPECT_TRUE(CompatibleLayout(source, fitted));
  fitted[19] = 160;
  EXPECT_FALSE(CompatibleLayout(source, fitted));
  source[19] = fitted[19] = 0;
  EXPECT_TRUE(CompatibleLayout(source, fitted));
  EXPECT_FALSE(CompatibleLayout(fitted, source));
  EXPECT_FALSE(CompatibleLayout(source, std::span(fitted).first(255)));
  fitted[11] = 96;
  EXPECT_FALSE(CompatibleLayout(source, fitted));
  fitted[11] = 128;
  fitted[15] = 160;
  EXPECT_FALSE(CompatibleLayout(source, fitted));
}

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
