// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "Common/FileUtil.h"
#include "Core/MSB_Roster.h"

using MSBRoster::ProblemType;

namespace
{
constexpr u8 MARIO = 0;
constexpr u8 YOSHI = 6;
constexpr u8 NON_CAPTAIN = 7;

MSBRoster::Roster CompleteRoster()
{
  MSBRoster::Roster roster;
  roster.id = "abc123";
  roster.name = "Mushroom Mashers";
  roster.logo = 2;
  for (u8 i = 0; i < MSBRoster::PLAYERS_PER_ROSTER; i++)
  {
    MSBRoster::Player& player = roster.players[i];
    player.char_id = i;
    // Not the same as the batting order, so the two can't be confused
    player.fielding_position = (i + 3) % 9;
    player.batting_hand = i % 2;
    player.fielding_hand = (i + 1) % 2;
    player.superstar = i == 4;
    player.captain = i == 1;
  }
  return roster;
}

std::vector<ProblemType> ProblemTypes(const MSBRoster::Roster& roster)
{
  std::vector<ProblemType> types;
  for (const MSBRoster::Problem& problem : MSBRoster::GetProblems(roster))
    types.push_back(problem.type);
  return types;
}

std::string WithPlayers(const std::string& players)
{
  return R"({"Roster Format": 1, "ID": "a", "Name": "A", "Players": )" + players + "}";
}

// Laid out like StatTracker::getHUDJSON
std::string Hud(const std::string& home_player_8)
{
  std::string json = R"({"GameID": "1a2b", "Away Player": "Alice", "Home Player": "Bob",
                         "Away Logo": 20, "Home Logo": 23, "Inning": 3)";
  for (const std::string side : {"Away", "Home"})
  {
    for (int i = 0; i < 9; i++)
    {
      const std::string label = ", \"" + side + " Roster " + std::to_string(i) + "\": ";
      if (side == "Home" && i == 8)
      {
        if (!home_player_8.empty())
          json += label + home_player_8;
        continue;
      }
      const int char_id = side == "Away" ? i : i + 20;
      json += label + R"({"Team": "0", "RosterID": )" + std::to_string(i) +
              R"(, "CharID": )" + std::to_string(char_id) + R"(, "Superstar": )" +
              (i == 4 ? "1" : "0") + R"(, "Captain": )" + (i == 1 ? "1" : "0") +
              R"(, "Fielding Hand": 1, "Batting Hand": 0, "Fielding Position": )" +
              std::to_string((i + 3) % 9) + R"(, "Offensive Stats": {"Hits": 2}})";
    }
  }
  return json + "}";
}

constexpr char HUD_PLAYER[] =
    R"({"CharID": 28, "Superstar": 0, "Captain": 0, "Fielding Hand": 1, "Batting Hand": 0,
        "Fielding Position": 2})";

void ExpectRejected(const std::string& json)
{
  std::string error;
  EXPECT_FALSE(MSBRoster::FromJson(json, &error)) << json.substr(0, 200);
  EXPECT_FALSE(error.empty()) << json.substr(0, 200);
}

class MSBRosterFiles : public testing::Test
{
protected:
  void SetUp() override
  {
    m_old_path = File::GetUserPath(D_ROSTERS_IDX);
    m_temp_dir = File::CreateTempDir();
    ASSERT_FALSE(m_temp_dir.empty());
    File::SetUserPath(D_ROSTERS_IDX, m_temp_dir + "/");
  }

  void TearDown() override
  {
    File::SetUserPath(D_ROSTERS_IDX, m_old_path);
    if (!m_temp_dir.empty())
      File::DeleteDirRecursively(m_temp_dir);
  }

  std::string Write(const std::string& name, const std::string& contents)
  {
    const std::string path = m_temp_dir + "/" + name;
    EXPECT_TRUE(File::WriteStringToFile(path, contents));
    return path;
  }

  std::string m_temp_dir;
  std::string m_old_path;
};
}  // namespace

TEST(MSBRoster, RoundTrip)
{
  const MSBRoster::Roster roster = CompleteRoster();
  std::string error;
  const auto loaded = MSBRoster::FromJson(MSBRoster::ToJson(roster), &error);
  ASSERT_TRUE(loaded) << error;

  EXPECT_EQ(loaded->format, MSBRoster::CURRENT_FORMAT);
  EXPECT_EQ(loaded->id, roster.id);
  EXPECT_EQ(loaded->name, roster.name);
  EXPECT_EQ(loaded->logo, roster.logo);
  ASSERT_EQ(loaded->players.size(), roster.players.size());
  for (size_t i = 0; i < roster.players.size(); i++)
  {
    EXPECT_EQ(loaded->players[i].char_id, roster.players[i].char_id);
    EXPECT_EQ(loaded->players[i].fielding_position, roster.players[i].fielding_position);
    EXPECT_EQ(loaded->players[i].batting_hand, roster.players[i].batting_hand);
    EXPECT_EQ(loaded->players[i].fielding_hand, roster.players[i].fielding_hand);
    EXPECT_EQ(loaded->players[i].superstar, roster.players[i].superstar);
    EXPECT_EQ(loaded->players[i].captain, roster.players[i].captain);
    EXPECT_TRUE(loaded->players[i].unknown_fields.empty());
  }
  EXPECT_TRUE(loaded->unknown_fields.empty());
  EXPECT_TRUE(MSBRoster::GetProblems(*loaded).empty());
}

TEST(MSBRoster, UniformsRoundTrip)
{
  MSBRoster::Roster roster = CompleteRoster();
  roster.texture_pack = {"Mashers jerseys", std::string(64, 'a')};
  roster.players[2].home_uniform = "Pinstripes";
  roster.players[2].away_uniform = "Grey (away)";

  std::string error;
  auto loaded = MSBRoster::FromJson(MSBRoster::ToJson(roster), &error);
  ASSERT_TRUE(loaded) << error;
  EXPECT_EQ(loaded->texture_pack.name, "Mashers jerseys");
  EXPECT_EQ(loaded->texture_pack.sha256, std::string(64, 'a'));
  EXPECT_EQ(loaded->players[2].home_uniform, "Pinstripes");
  EXPECT_EQ(loaded->players[2].away_uniform, "Grey (away)");
  EXPECT_EQ(loaded->players[3].home_uniform, "");
  EXPECT_TRUE(loaded->unknown_fields.empty());
  EXPECT_TRUE(loaded->players[2].unknown_fields.empty());
  EXPECT_EQ(MSBRoster::ToJson(*loaded), MSBRoster::ToJson(roster));

  // They're optional, and a roster without them is saved as before
  loaded->texture_pack = {};
  loaded->players[2].home_uniform.clear();
  loaded->players[2].away_uniform.clear();
  EXPECT_EQ(MSBRoster::ToJson(*loaded), MSBRoster::ToJson(CompleteRoster()));
}

TEST(MSBRoster, UnfinishedRoundTrip)
{
  std::string error;
  const auto loaded = MSBRoster::FromJson(MSBRoster::ToJson({}), &error);
  ASSERT_TRUE(loaded) << error;
  EXPECT_FALSE(loaded->logo);
  ASSERT_EQ(loaded->players.size(), MSBRoster::PLAYERS_PER_ROSTER);
  for (const MSBRoster::Player& player : loaded->players)
  {
    EXPECT_FALSE(player.char_id);
    EXPECT_FALSE(player.fielding_position);
    EXPECT_FALSE(player.batting_hand);
    EXPECT_FALSE(player.fielding_hand);
  }
}

TEST(MSBRoster, KeepsUnknownFields)
{
  std::string error;
  const auto loaded = MSBRoster::FromJson(
      R"({"Roster Format": 1, "ID": "a", "Name": "A", "Bench": [{"CharID": 3}],
          "Players": [{"CharID": 6, "Texture": "retro"}]})",
      &error);
  ASSERT_TRUE(loaded) << error;

  picojson::value saved;
  ASSERT_EQ(picojson::parse(saved, MSBRoster::ToJson(*loaded)), "");
  EXPECT_EQ(saved.get("Bench").serialize(), R"([{"CharID":3}])");
  EXPECT_EQ(saved.get("Players").get(0).get("Texture").to_str(), "retro");
  EXPECT_EQ(saved.get("Players").get(0).get("CharID").get<double>(), 6);
}

TEST(MSBRoster, NewerFormatIsReadOnly)
{
  std::string error;
  // Players is a type this version can't read, which is why the number went up.
  auto loaded = MSBRoster::FromJson(
      R"({"Roster Format": 2, "ID": "a", "Name": "From the future", "Players": "?"})", &error);
  ASSERT_TRUE(loaded) << error;
  EXPECT_TRUE(loaded->IsReadOnly());
  EXPECT_EQ(loaded->name, "From the future");
  EXPECT_FALSE(MSBRoster::Save(&*loaded));
}

TEST(MSBRoster, RejectsBadFiles)
{
  for (const char* json : {"", "{", "[]", "null", "\"text\"", "{}", R"({"Roster Format": 1e999})",
                           R"({"Roster Format": "1", "Players": []})",
                           R"({"Roster Format": 0, "Players": []})", R"({"Roster Format": 1})",
                           R"({"Roster Format": 1, "Players": {}})",
                           R"({"Roster Format": 1, "Name": 5, "Players": []})",
                           R"({"Roster Format": 1, "ID": [], "Players": []})",
                           R"({"Roster Format": 1, "Logo": 48, "Players": []})"})
  {
    ExpectRejected(json);
  }
  ExpectRejected(std::string(100000, '['));
  ExpectRejected(WithPlayers("[{},{},{},{},{},{},{},{},{},{}]"));
  ExpectRejected(WithPlayers("[5]"));
  ExpectRejected(WithPlayers(R"([{"Captain": 1}, {"Captain": 1}])"));
}

TEST(MSBRoster, RejectsBadPlayerValues)
{
  for (const char* key : {"CharID", "Fielding Position", "Batting Hand", "Fielding Hand",
                          "Superstar", "Captain"})
  {
    for (const char* value : {"54", "-1", "0.5", "256", "1e30", "\"1\"", "null", "true", "[]", "{}"})
      ExpectRejected(WithPlayers("[{\"" + std::string(key) + "\": " + value + "}]"));
  }
}

TEST(MSBRoster, RejectsBadUniforms)
{
  const std::string long_name(MSBRoster::MAX_TEXT_LENGTH + 1, 'a');
  for (const std::string& value :
       {std::string("5"), std::string("null"), std::string("[]"), "\"" + long_name + "\"",
        std::string(R"("two\nlines")"), std::string(R"("\u0000")"), std::string(R"("\u007f")")})
  {
    ExpectRejected(WithPlayers("[{\"Home Uniform\": " + value + "}]"));
    ExpectRejected(WithPlayers("[{\"Away Uniform\": " + value + "}]"));
    for (const char* key : {"Name", "SHA256"})
    {
      ExpectRejected(R"({"Roster Format": 1, "Players": [], "Texture Pack": {")" +
                     std::string(key) + "\": " + value + "}}");
    }
  }
  ExpectRejected(R"({"Roster Format": 1, "Players": [], "Texture Pack": "Mashers"})");
}

TEST(MSBRoster, AcceptsTheLimits)
{
  std::string error;
  EXPECT_TRUE(MSBRoster::FromJson(
      R"({"Roster Format": 1, "Logo": 47, "Players": [{"CharID": 53, "Fielding Position": 8}]})",
      &error))
      << error;
}

TEST(MSBRoster, ShortPlayerListLeavesTheRestEmpty)
{
  std::string error;
  const auto none = MSBRoster::FromJson(WithPlayers("[]"), &error);
  ASSERT_TRUE(none) << error;
  EXPECT_EQ(none->players.size(), MSBRoster::PLAYERS_PER_ROSTER);

  const auto one = MSBRoster::FromJson(WithPlayers(R"([{"CharID": 6}])"), &error);
  ASSERT_TRUE(one) << error;
  EXPECT_EQ(one->players.size(), MSBRoster::PLAYERS_PER_ROSTER);
  EXPECT_EQ(one->players[0].char_id, YOSHI);
}

TEST(MSBRoster, ReadsBothTeamsFromHud)
{
  const auto teams = MSBRoster::TeamsFromHud(Hud(HUD_PLAYER));
  ASSERT_TRUE(teams);
  EXPECT_EQ((*teams)[0].player, "Alice");
  EXPECT_EQ((*teams)[1].player, "Bob");
  EXPECT_EQ((*teams)[0].roster.logo, 20);
  EXPECT_EQ((*teams)[1].roster.logo, 23);

  for (u8 i = 0; i < MSBRoster::PLAYERS_PER_ROSTER; i++)
  {
    EXPECT_EQ((*teams)[1].roster.players[i].char_id, i + 20);
    const MSBRoster::Player& player = (*teams)[0].roster.players[i];
    EXPECT_EQ(player.char_id, i);
    EXPECT_EQ(player.fielding_position, (i + 3) % 9);
    EXPECT_EQ(player.batting_hand, 0);
    EXPECT_EQ(player.fielding_hand, 1);
    EXPECT_EQ(player.superstar, i == 4);
    EXPECT_EQ(player.captain, i == 1);
    // The player's stats don't belong in a saved roster
    EXPECT_TRUE(player.unknown_fields.empty());
  }

  // Only the name is missing
  EXPECT_EQ(ProblemTypes((*teams)[0].roster), std::vector{ProblemType::NoName});
}

TEST(MSBRoster, RejectsBadHuds)
{
  EXPECT_FALSE(MSBRoster::TeamsFromHud(""));
  EXPECT_FALSE(MSBRoster::TeamsFromHud("{}"));  // Written before the first inning
  EXPECT_FALSE(MSBRoster::TeamsFromHud(Hud(HUD_PLAYER).substr(0, 500)));
  EXPECT_FALSE(MSBRoster::TeamsFromHud(Hud("")));
  EXPECT_FALSE(MSBRoster::TeamsFromHud(Hud("5")));
  EXPECT_FALSE(MSBRoster::TeamsFromHud(Hud("{}")));
  EXPECT_FALSE(MSBRoster::TeamsFromHud(Hud(R"({"CharID": 54})")));
  EXPECT_FALSE(MSBRoster::TeamsFromHud(Hud(R"({"CharID": "Mario"})")));
}

TEST(MSBRoster, ReportsProblems)
{
  using Types = std::vector<ProblemType>;
  EXPECT_EQ(ProblemTypes(CompleteRoster()), Types{});

  MSBRoster::Roster roster = CompleteRoster();
  roster.name.clear();
  EXPECT_EQ(ProblemTypes(roster), Types{ProblemType::NoName});

  roster = CompleteRoster();
  roster.players[5].char_id.reset();
  roster.players[6].char_id.reset();
  EXPECT_EQ(MSBRoster::GetProblems(roster),
            (std::vector<MSBRoster::Problem>{{ProblemType::MissingCharacters, 2}}));

  roster = CompleteRoster();
  roster.players[0].batting_hand.reset();
  EXPECT_EQ(MSBRoster::GetProblems(roster),
            (std::vector<MSBRoster::Problem>{{ProblemType::MissingHands, 1}}));

  roster = CompleteRoster();
  roster.players[0].fielding_position.reset();
  EXPECT_EQ(MSBRoster::GetProblems(roster),
            (std::vector<MSBRoster::Problem>{{ProblemType::EmptyPosition, 3}}));

  roster.players[0].fielding_position = 4;
  EXPECT_EQ(MSBRoster::GetProblems(roster),
            (std::vector<MSBRoster::Problem>{{ProblemType::EmptyPosition, 3},
                                             {ProblemType::DuplicatePosition, 4}}));

  roster = CompleteRoster();
  roster.players[1].captain = false;
  EXPECT_EQ(ProblemTypes(roster), Types{ProblemType::NoCaptain});

  roster.players[7].captain = true;
  EXPECT_EQ(MSBRoster::GetProblems(roster),
            (std::vector<MSBRoster::Problem>{
                {ProblemType::CharacterCantCaptain, NON_CAPTAIN}}));
}

TEST(MSBRoster, NoticesDuplicateCharacters)
{
  MSBRoster::Roster roster = CompleteRoster();
  EXPECT_FALSE(MSBRoster::HasDuplicateCharacters(roster));
  roster.players[8].char_id = MARIO;
  EXPECT_TRUE(MSBRoster::HasDuplicateCharacters(roster));
  // Empty places aren't duplicates of each other
  EXPECT_FALSE(MSBRoster::HasDuplicateCharacters({}));
}

TEST(MSBRoster, SetPositionSwaps)
{
  MSBRoster::Roster roster = CompleteRoster();
  const std::optional<u8> first = roster.players[0].fielding_position;
  const std::optional<u8> second = roster.players[1].fielding_position;

  MSBRoster::SetPosition(&roster, 0, second);
  EXPECT_EQ(roster.players[0].fielding_position, second);
  EXPECT_EQ(roster.players[1].fielding_position, first);
  EXPECT_TRUE(MSBRoster::GetProblems(roster).empty());

  // Staying put changes nothing
  MSBRoster::SetPosition(&roster, 0, second);
  EXPECT_EQ(roster.players[0].fielding_position, second);
  EXPECT_TRUE(MSBRoster::GetProblems(roster).empty());

  MSBRoster::SetPosition(&roster, 0, std::nullopt);
  EXPECT_FALSE(roster.players[0].fielding_position.has_value());
  EXPECT_EQ(roster.players[1].fielding_position, first);
}

TEST(MSBRoster, MovePlayerShiftsTheOthers)
{
  const auto order = [](const MSBRoster::Roster& roster) {
    std::vector<int> characters;
    for (const MSBRoster::Player& player : roster.players)
      characters.push_back(*player.char_id);
    return characters;
  };

  MSBRoster::Roster roster = CompleteRoster();
  EXPECT_TRUE(MSBRoster::MovePlayer(&roster, 1, 4));
  EXPECT_EQ(order(roster), (std::vector<int>{0, 2, 3, 4, 1, 5, 6, 7, 8}));
  // The rest of the player comes along
  EXPECT_TRUE(roster.players[4].captain);
  EXPECT_EQ(roster.players[4].fielding_position, 4);

  EXPECT_TRUE(MSBRoster::MovePlayer(&roster, 4, 1));
  EXPECT_EQ(MSBRoster::ToJson(roster), MSBRoster::ToJson(CompleteRoster()));

  EXPECT_FALSE(MSBRoster::MovePlayer(&roster, 0, -1));
  EXPECT_FALSE(MSBRoster::MovePlayer(&roster, 8, 9));
  EXPECT_FALSE(MSBRoster::MovePlayer(&roster, 3, 3));
  EXPECT_EQ(MSBRoster::ToJson(roster), MSBRoster::ToJson(CompleteRoster()));
}

TEST(MSBRoster, UniformsMoveWithThePlayer)
{
  MSBRoster::Roster roster = CompleteRoster();
  roster.players[1].home_uniform = "Pinstripes";
  roster.players[1].away_uniform = "Grey";

  EXPECT_TRUE(MSBRoster::MovePlayer(&roster, 1, 4));
  EXPECT_EQ(roster.players[1].home_uniform, "");
  EXPECT_EQ(roster.players[4].home_uniform, "Pinstripes");
  EXPECT_EQ(roster.players[4].away_uniform, "Grey");

  MSBRoster::SetPosition(&roster, 4, u8{0});
  EXPECT_EQ(roster.players[4].home_uniform, "Pinstripes");
}

TEST(MSBRoster, SetCharacter)
{
  MSBRoster::Player player = CompleteRoster().players[1];
  player.home_uniform = "Pinstripes";
  player.away_uniform = "Grey";
  player.unknown_fields["Player ID"] = picojson::value("id");
  player.unknown_fields["Player Name"] = picojson::value("Alpha");
  player.unknown_fields["Texture"] = picojson::value("retro");

  // The same character is still the same player
  MSBRoster::SetCharacter(&player, player.char_id);
  EXPECT_EQ(player.home_uniform, "Pinstripes");
  EXPECT_TRUE(player.unknown_fields.contains("Player ID"));

  MSBRoster::SetCharacter(&player, NON_CAPTAIN);
  EXPECT_EQ(player.char_id, NON_CAPTAIN);
  EXPECT_EQ(player.fielding_position, 4);
  EXPECT_EQ(player.batting_hand, MSBRoster::GetDefaultBattingHand(NON_CAPTAIN));
  EXPECT_FALSE(player.captain);
  EXPECT_EQ(player.home_uniform, "");
  EXPECT_EQ(player.away_uniform, "");
  EXPECT_FALSE(player.unknown_fields.contains("Player ID"));
  EXPECT_FALSE(player.unknown_fields.contains("Player Name"));
  EXPECT_TRUE(player.unknown_fields.contains("Texture"));

  MSBRoster::SetCharacter(&player, std::nullopt);
  EXPECT_FALSE(player.char_id);
  EXPECT_FALSE(player.batting_hand);
}

TEST(MSBRoster, GameData)
{
  EXPECT_EQ(MSBRoster::GetCharacterNames().size(), 54u);
  EXPECT_EQ(MSBRoster::GetPositionNames().size(), 9u);
  EXPECT_EQ(MSBRoster::GetLogoNames().size(), 48u);
  EXPECT_EQ(MSBRoster::GetPositionNames().at(5), "SS");

  int captains = 0;
  for (const auto& [id, name] : MSBRoster::GetCharacterNames())
    captains += MSBRoster::CanBeCaptain(id) ? 1 : 0;
  EXPECT_EQ(captains, 12);
}

TEST_F(MSBRosterFiles, SaveLoadDelete)
{
  MSBRoster::Roster second = CompleteRoster();
  second.id.clear();
  second.name = "beta";
  ASSERT_TRUE(MSBRoster::Save(&second));
  EXPECT_FALSE(second.id.empty());
  EXPECT_FALSE(second.path.empty());

  MSBRoster::Roster first;
  first.name = "Alpha: \"the\" <best>/\\ \xC3\xA9";
  ASSERT_TRUE(MSBRoster::Save(&first));
  EXPECT_NE(first.id, second.id);

  MSBRoster::LoadResult loaded = MSBRoster::LoadAll();
  EXPECT_TRUE(loaded.errors.empty());
  ASSERT_EQ(loaded.rosters.size(), 2u);
  EXPECT_EQ(loaded.rosters[0].name, first.name);
  EXPECT_EQ(loaded.rosters[1].name, "beta");

  // Renaming keeps the id, and moves the file instead of leaving the old one
  MSBRoster::Roster renamed = loaded.rosters[1];
  renamed.name = "Aardvarks";
  ASSERT_TRUE(MSBRoster::Save(&renamed));
  loaded = MSBRoster::LoadAll();
  ASSERT_EQ(loaded.rosters.size(), 2u);
  EXPECT_EQ(loaded.rosters[0].name, "Aardvarks");
  EXPECT_EQ(loaded.rosters[0].id, second.id);

  ASSERT_TRUE(MSBRoster::Delete(renamed));
  loaded = MSBRoster::LoadAll();
  ASSERT_EQ(loaded.rosters.size(), 1u);
  EXPECT_EQ(loaded.rosters[0].name, first.name);
}

TEST_F(MSBRosterFiles, FilesAreNamedAfterTheRoster)
{
  const auto file_names = [this] {
    std::vector<std::string> names;
    for (const File::FSTEntry& entry : File::ScanDirectoryTree(m_temp_dir, false).children)
      names.push_back(entry.virtualName);
    std::ranges::sort(names);
    return names;
  };
  using Names = std::vector<std::string>;

  MSBRoster::Roster roster = CompleteRoster();
  const auto rename = [&](const std::string& name) {
    roster.name = name;
    EXPECT_TRUE(MSBRoster::Save(&roster)) << name;
    EXPECT_TRUE(File::Exists(roster.path)) << name;
    return file_names();
  };

  EXPECT_EQ(rename("Mashers"), Names{"Mashers.json"});
  EXPECT_EQ(rename("Mashers"), Names{"Mashers.json"});
  EXPECT_EQ(rename("Caf\xC3\xA9"), Names{"Caf\xC3\xA9.json"});
  EXPECT_EQ(rename("MASHERS"), Names{"MASHERS.json"});
  // Only the case changes, which is the same file on Windows and Mac
  EXPECT_EQ(rename("Mashers"), Names{"Mashers.json"});
  EXPECT_EQ(rename("../a:b?"), Names{"_._a_b_.json"});
  EXPECT_EQ(rename("Con"), Names{"_Con.json"});
  EXPECT_EQ(rename("nul.team"), Names{"_nul.team.json"});
  EXPECT_EQ(rename("Console"), Names{"Console.json"});
  EXPECT_EQ(rename(""), Names{"Roster.json"});
  EXPECT_EQ(roster.id, "abc123");

  // Never replaces another file, even one that isn't a roster
  Write("Taken.json", "mine");
  EXPECT_EQ(rename("Taken"), (Names{"Taken (2).json", "Taken.json"}));
  EXPECT_EQ(rename("Taken"), (Names{"Taken (2).json", "Taken.json"}));
  MSBRoster::Roster other;
  other.name = "Taken";
  ASSERT_TRUE(MSBRoster::Save(&other));
  EXPECT_EQ(file_names(), (Names{"Taken (2).json", "Taken (3).json", "Taken.json"}));
  std::string contents;
  ASSERT_TRUE(File::ReadFileToString(m_temp_dir + "/Taken.json", contents));
  EXPECT_EQ(contents, "mine");
}

TEST_F(MSBRosterFiles, LeavesBadFilesAlone)
{
  const std::string path = Write("broken.json", "{ not json");
  Write("notes.txt", "not a roster");
  Write("good.json", MSBRoster::ToJson(CompleteRoster()));

  const MSBRoster::LoadResult loaded = MSBRoster::LoadAll();
  EXPECT_EQ(loaded.rosters.size(), 1u);
  ASSERT_EQ(loaded.errors.size(), 1u);

  std::string contents;
  ASSERT_TRUE(File::ReadFileToString(path, contents));
  EXPECT_EQ(contents, "{ not json");
}

TEST_F(MSBRosterFiles, CopiedFileGetsItsOwnId)
{
  const std::string json = MSBRoster::ToJson(CompleteRoster());
  // Sorts before the original, which still has to be the one that keeps its id
  Write("Mushroom Mashers - Copy.json", json);
  Write("Mushroom Mashers.json", json);

  const MSBRoster::LoadResult loaded = MSBRoster::LoadAll();
  ASSERT_EQ(loaded.rosters.size(), 2u);
  EXPECT_NE(loaded.rosters[0].id, loaded.rosters[1].id);
  for (const MSBRoster::Roster& roster : loaded.rosters)
    EXPECT_EQ(roster.id == "abc123", roster.path.ends_with("Mushroom Mashers.json"));

  // And it stays the same the next time
  const MSBRoster::LoadResult again = MSBRoster::LoadAll();
  ASSERT_EQ(again.rosters.size(), 2u);
  EXPECT_EQ(again.rosters[0].id, loaded.rosters[0].id);
  EXPECT_EQ(again.rosters[1].id, loaded.rosters[1].id);
}
