// Copyright 2026 Project Rio
// SPDX-License-Identifier: GPL-2.0-or-later

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <picojson.h>

#include "Common/MsgHandler.h"
#include "Common/TagSet.h"

#include "Core/Boot/Boot.h"
#include "Core/BootManager.h"
#include "Core/Core.h"
#include "Core/MSB_StatTracker.h"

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
  hash.code_hash = {0x9e, 0x23, 0x65, 0xa5, 0x4b, 0x77, 0x49, 0x3c, 0x9a, 0x10,
                    0xa5, 0x90, 0x63, 0xe5, 0x2f, 0x33, 0x2f, 0x1b, 0x4f, 0xe7};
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
    Core::SetRunningGameHash(OriginalHash());
  }

  void TearDown() override
  {
    Core::SetTagSet(std::nullopt, false);
    Core::SetRunningGameHash(std::nullopt);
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
  EXPECT_FALSE(Core::GetRunningGameHash().has_value());
  EXPECT_EQ(s_alerts, 1);
}

TEST_F(RioGameCheck, SavedHashIsUsedWithoutGameMode)
{
  BootParameters boot = MakeBoot(FakeDisc{}.Build(), OriginalHash());
  std::get<BootParameters::Disc>(boot.parameters).rio_game_hash_is_saved = true;
  EXPECT_TRUE(BootManager::CheckRioGameIsAllowed(&boot));
  ASSERT_TRUE(Core::GetRunningGameHash().has_value());
  EXPECT_EQ(Core::GetRunningGameHash()->game_hash, OriginalHash().game_hash);
  // So that a game mode picked now doesn't count
  EXPECT_FALSE(Core::IsRunningOriginalGame());
  EXPECT_EQ(s_alerts, 0);
}

TEST_F(RioGameCheck, SavedHashIsNotTrustedWithGameMode)
{
  TurnOnGameMode();
  // The disc is modified, but the saved hash says it isn't
  BootParameters boot = MakeBoot(FakeDisc{}.Build(), OriginalHash());
  std::get<BootParameters::Disc>(boot.parameters).rio_game_hash_is_saved = true;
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

TEST_F(RioGameCheck, StatFileHasHashes)
{
  const auto read = [](bool decoded) {
    StatTracker tracker;
    tracker.init();
    picojson::value json;
    EXPECT_EQ(picojson::parse(json, tracker.getStatJSON(decoded)), "");
    return std::pair(json.get("Code Hash").to_str(), json.get("Game Hash").to_str());
  };
  const std::pair<std::string, std::string> original{"9e2365a54b77493c9a10a59063e52f332f1b4fe7",
                                                     "71445b8b8835f9269d63558922f745b84663de77"};

  Core::SetRunningGameHash(OriginalHash());
  EXPECT_EQ(read(false), original);
  EXPECT_EQ(read(true), original);

  Core::SetRunningGameHash(std::nullopt);
  EXPECT_EQ(read(false), (std::pair<std::string, std::string>{}));
}
