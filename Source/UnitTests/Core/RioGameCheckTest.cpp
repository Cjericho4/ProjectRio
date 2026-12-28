// Copyright 2026 Project Rio
// SPDX-License-Identifier: GPL-2.0-or-later

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "Common/MsgHandler.h"
#include "Common/TagSet.h"

#include "Core/Boot/Boot.h"
#include "Core/BootManager.h"
#include "Core/Core.h"

#include "DiscIO/RioGameHash.h"
#include "DiscIO/VolumeDisc.h"

#include "../DiscIO/FakeGameDisc.h"

namespace
{
int s_alerts = 0;

bool CountAlert(const char*, const char*, bool, Common::MsgType)
{
  ++s_alerts;
  return true;
}

// The hash of the original game, so that a made-up disc can stand in for it
DiscIO::RioGameHash OriginalHash()
{
  DiscIO::RioGameHash hash;
  hash.status = DiscIO::RioGameHash::Status::Complete;
  hash.game_hash = {0x71, 0x44, 0x5b, 0x8b, 0x88, 0x35, 0xf9, 0x26, 0x9d, 0x63,
                    0x55, 0x89, 0x22, 0xf7, 0x45, 0xb8, 0x46, 0x63, 0xde, 0x77};
  return hash;
}

BootParameters MakeBoot(std::vector<u8> data, std::optional<DiscIO::RioGameHash> hash = {})
{
  return BootParameters(
      BootParameters::Disc{"game.iso",
                           DiscIO::CreateDisc(std::make_unique<MemoryBlobReader>(std::move(data))),
                           {},
                           hash});
}

class RioGameCheck : public testing::Test
{
protected:
  void SetUp() override
  {
    s_alerts = 0;
    Common::RegisterMsgAlertHandler(CountAlert);
    // Players can turn these off, and it must not hide the reason a game didn't start
    Common::SetEnableAlert(false);
    Core::SetTagSet(std::nullopt, false);
    // Left over from the last game
    Core::SetRunningOriginalGame(true);
  }

  void TearDown() override
  {
    Core::SetTagSet(std::nullopt, false);
    Core::SetRunningOriginalGame(false);
    Common::SetEnableAlert(true);
    Common::RegisterMsgAlertHandler(nullptr);
  }

  static void TurnOnGameMode() { Core::SetTagSet(Tag::TagSet(1, "Test mode", {}), false); }
};
}  // namespace

TEST_F(RioGameCheck, ModifiedGameBootsWithoutGameMode)
{
  BootParameters boot = MakeBoot(FakeDisc{}.Build());
  EXPECT_TRUE(BootManager::CheckRioGameIsAllowed(&boot));
  EXPECT_FALSE(Core::IsRunningOriginalGame());
  EXPECT_EQ(s_alerts, 0);
}

TEST_F(RioGameCheck, ModifiedGameIsBlockedWithGameMode)
{
  TurnOnGameMode();
  BootParameters boot = MakeBoot(FakeDisc{}.Build());
  EXPECT_FALSE(BootManager::CheckRioGameIsAllowed(&boot));
  EXPECT_FALSE(Core::IsRunningOriginalGame());
  EXPECT_EQ(s_alerts, 1);
}

TEST_F(RioGameCheck, UnreadableGameIsBlockedWithGameMode)
{
  TurnOnGameMode();
  FakeDisc disc;
  disc.aaaa_name = "bbbb.dat";
  BootParameters boot = MakeBoot(disc.Build());
  EXPECT_FALSE(BootManager::CheckRioGameIsAllowed(&boot));
  EXPECT_EQ(s_alerts, 1);
}

TEST_F(RioGameCheck, OriginalGameBootsWithGameMode)
{
  TurnOnGameMode();
  BootParameters boot = MakeBoot(FakeDisc{}.Build(), OriginalHash());
  EXPECT_TRUE(BootManager::CheckRioGameIsAllowed(&boot));
  EXPECT_TRUE(Core::IsRunningOriginalGame());
  EXPECT_EQ(s_alerts, 0);
}

TEST_F(RioGameCheck, RiivolutionPatchesCountAsModified)
{
  TurnOnGameMode();
  BootParameters boot = MakeBoot(FakeDisc{}.Build(), OriginalHash());
  boot.riivolution_patches.emplace_back();
  EXPECT_FALSE(BootManager::CheckRioGameIsAllowed(&boot));
  EXPECT_FALSE(Core::IsRunningOriginalGame());
  EXPECT_EQ(s_alerts, 1);
}

TEST_F(RioGameCheck, OtherGamesAreNotChecked)
{
  TurnOnGameMode();
  std::vector<u8> disc = FakeDisc{}.Build();
  std::memcpy(disc.data(), "GFTE01", 6);
  BootParameters boot = MakeBoot(std::move(disc));
  EXPECT_TRUE(BootManager::CheckRioGameIsAllowed(&boot));
  EXPECT_FALSE(std::get<BootParameters::Disc>(boot.parameters).rio_game_hash.has_value());
  EXPECT_FALSE(Core::IsRunningOriginalGame());
  EXPECT_EQ(s_alerts, 0);
}
