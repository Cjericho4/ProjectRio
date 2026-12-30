// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Network/Packet.hpp>

#include "Common/Config/Config.h"
#include "Common/FileUtil.h"
#include "Common/IniFile.h"
#include "Common/TagSet.h"
#include "Core/Config/GraphicsSettings.h"
#include "Core/GeckoCode.h"
#include "Core/GeckoCodeConfig.h"
#include "Core/MSB_NewMatch.h"
#include "Core/MSB_PlayerUniforms.h"
#include "Core/MSB_Roster.h"
#include "Core/NetPlayQuickMatch.h"

namespace
{
constexpr u8 DK = 2;

// Two copies of DK bat 1st and 5th with their own uniforms, and a third bats 9th without one.
MSBRoster::Roster MakeRoster()
{
  MSBRoster::Roster roster;
  roster.name = "Test";
  roster.texture_pack = {"Jerseys", ""};
  for (u8 i = 0; i < MSBRoster::PLAYERS_PER_ROSTER; i++)
  {
    MSBRoster::Player& player = roster.players[i];
    player.char_id = i % 4 == 0 ? DK : 20 + i;
    player.fielding_position = i;
    player.batting_hand = 0;
    player.fielding_hand = 0;
  }
  roster.players[0].captain = true;
  roster.players[0].home_uniform = "Stripes";
  roster.players[0].away_uniform = "Grey";
  roster.players[4].home_uniform = "Dots";
  return roster;
}

std::vector<u32> GetWords(const Gecko::GeckoCode& code)
{
  std::vector<u32> words;
  for (const Gecko::GeckoCode::Code& line : code.codes)
    words.insert(words.end(), {line.address, line.data});
  return words;
}

// The bytes after the lineup: whether it's active, the 18 markers and the padding
std::vector<u8> GetMarkers(const MSBPlayerUniforms::MatchUniforms& uniforms)
{
  const auto code = MSBPlayerUniforms::GenerateGeckoCode(uniforms);
  if (!code)
    return {};
  const std::vector<u32> words = GetWords(*code);
  EXPECT_EQ(words[0], 0xC20C0770u);
  EXPECT_EQ(words[1], code->codes.size() - 1);
  EXPECT_EQ(words[8], 0x554E4946u);
  std::vector<u8> bytes;
  for (size_t i = 10; i < 15; i++)
  {
    for (int shift = 24; shift >= 0; shift -= 8)
      bytes.push_back(static_cast<u8>(words[i] >> shift));
  }
  return bytes;
}

std::vector<Gecko::GeckoCode> LoadCodes()
{
  const Common::IniFile empty;
  return Gecko::LoadCodes(empty, empty, "GYQE01", true);
}

class PlayerUniformsCodes : public testing::Test
{
protected:
  void TearDown() override
  {
    Gecko::setFastResetFromHUD(false);
    Gecko::HUDState = {};
  }

  static void StartMatch(const MSBRoster::Roster& player1, const MSBRoster::Roster& player2)
  {
    const auto match = MSBNewMatch::Create(player1, player2, {});
    ASSERT_TRUE(match);
    Gecko::HUDState = *match;
    Gecko::setFastResetFromHUD(true);
  }
};
}  // namespace

TEST(MSBPlayerUniforms, MarkersFollowTheBattingOrder)
{
  const MSBRoster::Roster roster = MakeRoster();
  auto match = MSBNewMatch::Create(roster, roster, {});
  ASSERT_TRUE(match);
  EXPECT_EQ(MSBPlayerUniforms::GetUniform(match->uniforms.away, 0, true), "Grey");
  EXPECT_EQ(MSBPlayerUniforms::GetUniform(match->uniforms.away, 4, true),
            "Dots");  // No away uniform, so the home one
  EXPECT_EQ(MSBPlayerUniforms::GetUniform(match->uniforms.home, 0, false), "Stripes");
  EXPECT_EQ(GetMarkers(match->uniforms), (std::vector<u8>{1,                            //
                                                          1,  0, 0, 0, 5,  0, 0, 0, 0,  //
                                                          10, 0, 0, 0, 14, 0, 0, 0, 0,  //
                                                          0}));

  MSBRoster::Roster moved = roster;
  ASSERT_TRUE(MSBRoster::MovePlayer(&moved, 4, 1));
  match = MSBNewMatch::Create(moved, roster, {});
  ASSERT_TRUE(match);
  EXPECT_EQ(MSBPlayerUniforms::GetUniform(match->uniforms.away, 1, true), "Dots");
  EXPECT_EQ(GetMarkers(match->uniforms), (std::vector<u8>{1,                            //
                                                          1,  2, 0, 0, 0,  0, 0, 0, 0,  //
                                                          10, 0, 0, 0, 14, 0, 0, 0, 0,  //
                                                          0}));
}

// The first nine markers are player 1's, whichever side that is
TEST(MSBPlayerUniforms, MarkersBelongToThePlayersAndNotTheSides)
{
  MSBRoster::Roster plain = MakeRoster();
  plain.players[0].home_uniform.clear();
  plain.players[4].home_uniform.clear();

  // Player 2 is away, where only the away uniform is left
  auto match = MSBNewMatch::Create(MakeRoster(), plain, {.player1_is_home = true});
  ASSERT_TRUE(match);
  EXPECT_EQ(MSBPlayerUniforms::GetUniform(match->uniforms.home, 0, false), "Stripes");
  EXPECT_EQ(MSBPlayerUniforms::GetUniform(match->uniforms.away, 0, true), "Grey");
  EXPECT_EQ(GetMarkers(match->uniforms), (std::vector<u8>{1,                           //
                                                          1,  0, 0, 0, 5, 0, 0, 0, 0,  //
                                                          10, 0, 0, 0, 0, 0, 0, 0, 0,  //
                                                          0}));

  // At home it doesn't count
  match = MSBNewMatch::Create(MakeRoster(), plain, {});
  ASSERT_TRUE(match);
  EXPECT_FALSE(MSBPlayerUniforms::GenerateGeckoCode({.home = match->uniforms.home}));
}

TEST(MSBPlayerUniforms, HostAndClientsNeedTheSameLineups)
{
  const MSBRoster::Roster roster = MakeRoster();
  const auto match = MSBNewMatch::Create(roster, roster, {});
  ASSERT_TRUE(match);
  const auto code = MSBPlayerUniforms::GenerateGeckoCode(match->uniforms);
  ASSERT_TRUE(code);

  // Other codes don't matter, even the original one, whose table isn't filled in
  std::vector<Gecko::GeckoCode::Code> host_codes = code->codes;
  for (size_t i : {5, 6, 7})
    host_codes[i] = {0, 0, ""};
  host_codes.insert(host_codes.end(), code->codes.begin(), code->codes.end());
  host_codes.push_back({0x04000000, 0x554E4946, ""});
  EXPECT_TRUE(MSBPlayerUniforms::HasSameMarkers(host_codes, match->uniforms));

  // The same places have a uniform, but someone else bats there
  MSBPlayerUniforms::MatchUniforms other = match->uniforms;
  std::swap(other.away.players[0].away_uniform, other.away.players[4].home_uniform);
  EXPECT_FALSE(MSBPlayerUniforms::HasSameMarkers(host_codes, other));
  other = match->uniforms;
  other.home.players[8].char_id = 9;
  EXPECT_FALSE(MSBPlayerUniforms::HasSameMarkers(host_codes, other));
  other = match->uniforms;
  other.home.players[8].home_uniform = "Dots";
  EXPECT_FALSE(MSBPlayerUniforms::HasSameMarkers(host_codes, other));

  EXPECT_FALSE(MSBPlayerUniforms::HasSameMarkers({}, match->uniforms));
  EXPECT_FALSE(MSBPlayerUniforms::HasSameMarkers(host_codes, {}));
  EXPECT_TRUE(MSBPlayerUniforms::HasSameMarkers({}, {}));
}

// The way that a match takes in netplay: the lobby's packet and then each client's own code
TEST(MSBPlayerUniforms, EveryClientMakesTheSameCode)
{
  NetPlay::QuickMatch host;
  NetPlay::QuickMatch::Players players;
  players[0].pid = 1;
  players[0].port = 1;
  players[1].pid = 2;
  players[1].port = 2;
  EXPECT_TRUE(host.SetEnabled(true));
  EXPECT_TRUE(host.SetPlayers(players));
  const std::string json = NetPlay::GetQuickMatchRosterJson(MakeRoster());
  EXPECT_TRUE(host.SetRoster(1, 0, json));
  EXPECT_TRUE(host.SetRoster(2, 1, json));

  sf::Packet packet;
  host.Write(packet);
  NetPlay::QuickMatch client;
  ASSERT_TRUE(client.Read(packet));

  const auto host_match = host.CreateMatch();
  const auto client_match = client.CreateMatch();
  ASSERT_TRUE(host_match && client_match);
  const auto host_code = MSBPlayerUniforms::GenerateGeckoCode(host_match->uniforms);
  ASSERT_TRUE(host_code);
  EXPECT_EQ(*host_code, *MSBPlayerUniforms::GenerateGeckoCode(client_match->uniforms));
  EXPECT_TRUE(MSBPlayerUniforms::HasSameMarkers(host_code->codes, client_match->uniforms));
}

TEST_F(PlayerUniformsCodes, NoUniformMeansNoCode)
{
  EXPECT_TRUE(std::ranges::none_of(LoadCodes(), MSBPlayerUniforms::IsUniformsCode));

  MSBRoster::Roster plain = MakeRoster();
  for (MSBRoster::Player& player : plain.players)
  {
    player.home_uniform.clear();
    player.away_uniform.clear();
  }
  StartMatch(plain, plain);
  EXPECT_TRUE(std::ranges::none_of(LoadCodes(), MSBPlayerUniforms::IsUniformsCode));

  // A uniform without a texture pack can't be found
  MSBRoster::Roster no_pack = MakeRoster();
  no_pack.texture_pack = {};
  StartMatch(no_pack, no_pack);
  EXPECT_TRUE(std::ranges::none_of(LoadCodes(), MSBPlayerUniforms::IsUniformsCode));

  StartMatch(plain, MakeRoster());
  EXPECT_EQ(std::ranges::count_if(LoadCodes(), MSBPlayerUniforms::IsUniformsCode), 1);
  Gecko::setFastResetFromHUD(false);
  EXPECT_TRUE(std::ranges::none_of(LoadCodes(), MSBPlayerUniforms::IsUniformsCode));
}

TEST_F(PlayerUniformsCodes, WorkInAGameMode)
{
  StartMatch(MakeRoster(), MakeRoster());
  std::vector<Gecko::GeckoCode> codes = LoadCodes();
  Gecko::GeckoCode own;
  own.name = "One of the player's own codes";
  own.enabled = true;
  own.codes.push_back({0x04001000, 1, "04001000 00000001"});
  codes.push_back(own);

  // Without a Game Mode, all enabled codes run
  std::vector<Gecko::GeckoCode> active = Gecko::SelectActiveCodes(codes, std::nullopt);
  EXPECT_EQ(std::ranges::count_if(active, MSBPlayerUniforms::IsUniformsCode), 1);
  EXPECT_EQ(std::ranges::count(active, own), 1);

  // A Game Mode has its own codes and turns the player's off. The built-in ones stay on.
  Tag::Tag tag;
  tag.gecko_code = "C20C0770 00000001\n60000000 00000000\n";
  Tag::TagSet game_mode(1, "Test mode", {tag});
  active = Gecko::SelectActiveCodes(codes, game_mode.gecko_codes_string());
  EXPECT_EQ(std::ranges::count(active, own), 0);
  EXPECT_TRUE(std::ranges::any_of(active, [](const Gecko::GeckoCode& code) {
    return !code.built_in_code && code.codes.size() == 2 && code.codes[0].address == 0xC20C0770;
  }));
  // Last, so that a Game Mode's code at the same address doesn't replace it
  ASSERT_FALSE(active.empty());
  EXPECT_TRUE(MSBPlayerUniforms::IsUniformsCode(active.back()));
  EXPECT_EQ(std::ranges::count_if(active, MSBPlayerUniforms::IsUniformsCode), 1);
}

namespace
{
class PlayerUniformsFiles : public testing::Test
{
protected:
  void SetUp() override
  {
    m_temp_dir = File::CreateTempDir();
    ASSERT_FALSE(m_temp_dir.empty());
    m_old_path = File::GetUserPath(D_LOAD_IDX);
    File::SetUserPath(D_LOAD_IDX, m_temp_dir + "/");
    Config::Init();
    Config::SetCurrent(Config::GFX_HIRES_TEXTURES, true);

    Write("Jerseys/DK/Stripes/tex1_64x64_0123456789abcdef_14.png", "a");
    Write("Jerseys/DK/Stripes/shoes/tex1_32x32_0123456789abcdef_14.dds", "b");
    Write("Jerseys/DK/Stripes/preview.png", "c");
    Write("Jerseys/DK/Grey/tex1_64x64_0123456789abcdef_14.png", "d");
    Write("Jerseys/DK/Dots/tex1_64x64_0123456789abcdef_14.png", "e");
    Write("Jerseys/Toad(R)/Cap/tex1_64x64_0123456789abcdef_14.png", "f");
  }

  void TearDown() override
  {
    MSBPlayerUniforms::StartMatch({});
    Config::Shutdown();
    File::SetUserPath(D_LOAD_IDX, m_old_path);
    File::DeleteDirRecursively(m_temp_dir);
  }

  void Write(const std::string& path, const std::string& contents)
  {
    const std::string full_path = m_temp_dir + "/Uniforms/" + path;
    ASSERT_TRUE(File::CreateFullPath(full_path));
    ASSERT_TRUE(File::WriteStringToFile(full_path, contents));
  }

  std::string m_temp_dir;
  std::string m_old_path;
};
}  // namespace

TEST_F(PlayerUniformsFiles, FindsTheFolders)
{
  using Names = std::vector<std::string>;
  Write("Jerseys/DK/" + std::string(65, 'a') + "/tex1_64x64_0123456789abcdef_14.png", "too long");
  EXPECT_EQ(MSBPlayerUniforms::GetTexturePacks(), Names{"Jerseys"});
  EXPECT_EQ(MSBPlayerUniforms::GetUniforms("Jerseys", DK), (Names{"Dots", "Grey", "Stripes"}));
  EXPECT_EQ(MSBPlayerUniforms::GetUniforms("Jerseys", 13), Names{"Cap"});
  EXPECT_EQ(MSBPlayerUniforms::GetUniforms("Jerseys", 0), Names{});

  // Names from other people never become a path
  for (const char* name : {"", ".", "..", "Jerseys/", "../Uniforms/Jerseys", "Other"})
    EXPECT_EQ(MSBPlayerUniforms::GetUniforms(name, DK), Names{}) << name;
}

TEST_F(PlayerUniformsFiles, ChecksumCoversThePicturesInUse)
{
  MSBRoster::Roster roster = MakeRoster();
  const std::string checksum = MSBPlayerUniforms::GetChecksum(roster);
  EXPECT_EQ(checksum.size(), 64u);

  // The lineup doesn't matter, and neither do other uniforms and files
  ASSERT_TRUE(MSBRoster::MovePlayer(&roster, 0, 7));
  Write("Jerseys/Toad(R)/Cap/tex1_64x64_0123456789abcdef_14.png", "changed");
  Write("Jerseys/DK/Stripes/preview.png", "changed");
  EXPECT_EQ(MSBPlayerUniforms::GetChecksum(roster), checksum);

  // The away uniform counts at home too
  Write("Jerseys/DK/Grey/tex1_64x64_0123456789abcdef_14.png", "changed");
  EXPECT_NE(MSBPlayerUniforms::GetChecksum(roster), checksum);
  Write("Jerseys/DK/Grey/tex1_64x64_0123456789abcdef_14.png", "d");
  EXPECT_EQ(MSBPlayerUniforms::GetChecksum(roster), checksum);
  Write("Jerseys/DK/Dots/tex1_16x16_0123456789abcdef_14.png", "new");
  EXPECT_NE(MSBPlayerUniforms::GetChecksum(roster), checksum);

  roster.players[0].home_uniform = "Missing";
  EXPECT_EQ(MSBPlayerUniforms::GetChecksum(roster), "");
  EXPECT_EQ(MSBPlayerUniforms::GetChecksum({}), "");
}

TEST_F(PlayerUniformsFiles, UniformsLastUntilTheGameIsBackInItsMenus)
{
  // A game that's stopped during a match doesn't affect the next one
  for (int i = 0; i < 2; i++)
  {
    MSBPlayerUniforms::StartMatch({MakeRoster(), MakeRoster(), false});
    MSBPlayerUniforms::Update(false);
    EXPECT_EQ(MSBPlayerUniforms::GetMatch().home.players[0].home_uniform, "Stripes");
    MSBPlayerUniforms::Update(true);
    EXPECT_EQ(MSBPlayerUniforms::GetMatch().home.players[0].home_uniform, "Stripes");
  }

  MSBPlayerUniforms::Update(false);
  EXPECT_EQ(MSBPlayerUniforms::GetMatch().home.players[0].home_uniform, "");
}
