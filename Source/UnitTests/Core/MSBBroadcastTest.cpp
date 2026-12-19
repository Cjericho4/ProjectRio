// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "Common/FileUtil.h"
#include "Core/MSBBroadcast.h"
#include "Core/MSB_StatTracker.h"

TEST(MSBBroadcast, DigestIdentifiesTheOriginalBytes)
{
  EXPECT_EQ(MSBBroadcast::StartingHudDigest("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_NE(MSBBroadcast::StartingHudDigest("{}\r\n"), MSBBroadcast::StartingHudDigest("{}\n"));
}

TEST(MSBBroadcast, ReplaceLiveFrameWithSessionBoundary)
{
  const auto directory = File::CreateTempDir();
  ASSERT_FALSE(directory.empty());
  const auto path = directory + "/broadcast.hud.json";
  const auto frame = MSBBroadcast::Frame(R"({"GameID":"1,234"})", "digest");
  EXPECT_EQ(frame, R"({"format":"rio-broadcast-v1","phase":"frame","gameOver":false,"hudSha256":"digest","hud":{"GameID":"1,234"}})");
  for (std::string_view data : {MSBBroadcast::Waiting, std::string_view(frame),
                                MSBBroadcast::Disconnected, MSBBroadcast::Waiting})
  {
    ASSERT_TRUE(MSBBroadcast::Write(path, data));
    std::string contents;
    ASSERT_TRUE(File::ReadFileToString(path, contents));
    EXPECT_EQ(data, contents);
    EXPECT_FALSE(File::Exists(File::GetTempFilenameForAtomicWrite(path)));
  }
  const auto blocked = directory + "/blocked";
  ASSERT_TRUE(File::CreateDir(blocked));
  EXPECT_FALSE(MSBBroadcast::Write(blocked, frame));
  EXPECT_FALSE(File::Exists(File::GetTempFilenameForAtomicWrite(blocked)));
  EXPECT_TRUE(File::IsDirectory(blocked));
  File::DeleteDirRecursively(directory);
}

TEST(MSBBroadcast, TiedLastPlayRequiresConfirmedEnd)
{
  constexpr auto hud = R"({"GameID":"42","Event Num":"147b","Away Score":0,"Home Score":0})";
  const auto live = MSBBroadcast::Frame(hud, "digest");
  const auto final = MSBBroadcast::Frame(hud, "digest", true);
  EXPECT_NE(live, final);
  EXPECT_EQ(final, R"({"format":"rio-broadcast-v1","phase":"frame","gameOver":true,"hudSha256":"digest","hud":{"GameID":"42","Event Num":"147b","Away Score":0,"Home Score":0}})");
}

TEST(MSBBroadcast, NumericFieldsIgnoreHostLocale)
{
  struct Grouping : std::numpunct<char>
  {
    char do_thousands_sep() const override { return ','; }
    std::string do_grouping() const override { return "\3"; }
  };
  const auto old = std::locale::global(std::locale(std::locale::classic(), new Grouping));
  auto out = MSBBroadcast::JsonStream();
  std::locale::global(old);
  out << 3353170838u;
  EXPECT_EQ(out.str(), "3353170838");
}

namespace
{
class ScoreboardTest : public testing::Test
{
protected:
  void SetUp() override
  {
    ASSERT_FALSE(directory.empty());
    File::SetUserPath(D_HUDFILES_IDX, directory);
    auto& game = tracker.m_game_info;
    game.game_id = 42;
    game.innings_selected = 9;
    game.away_port = game.team0_port = 0;
    game.home_port = game.team1_port = 1;
    game.team0_captain_roster_loc = game.team1_captain_roster_loc = 0;
    game.event_num = 191;
    auto& event = game.events[game.event_num];
    event.event_num = game.event_num;
    event.inning = 9;
    event.half_inning = 1;
    event.outs = 2;
    event.num_outs_during_play.set_value(0);
    event.runner_batter.emplace();
    game.scoreboard.away = game.scoreboard.away_innings[4] = 1;
    game.scoreboard.home = game.scoreboard.home_innings[8] = 1;
    event.scoreboard = game.scoreboard;
  }

  void TearDown() override
  {
    File::SetUserPath(D_HUDFILES_IDX, previous_directory);
    if (!directory.empty())
      File::DeleteDirRecursively(directory);
  }

  picojson::value Read(const std::string& file)
  {
    std::string data;
    EXPECT_TRUE(File::ReadFileToString(directory + "/" + file, data));
    picojson::value result;
    EXPECT_EQ(picojson::parse(result, data), "");
    return result;
  }

  const std::string previous_directory = File::GetUserPath(D_HUDFILES_IDX);
  const std::string directory = File::CreateTempDir();
  StatTracker tracker{};
};
}  // namespace

TEST_F(ScoreboardTest, WalkOffRefreshesTheSameEventAndPreservesHistory)
{
  auto& game = tracker.m_game_info;
  auto& event = game.getCurrentEvent();
  tracker.publishHUD(StatTracker::HUDPhase::BeforePlay);
  const auto before = Read("broadcast.hud.json");
  EXPECT_EQ(before.get("hud").get("Event Num").to_str(), "191a");
  EXPECT_EQ(before.get("hud").get("Home Score").to_str(), "1");

  event.rbi = 1;
  event.result_of_atbat = 7;
  game.previous_state = event;
  tracker.publishHUD(StatTracker::HUDPhase::AfterPlay);
  const auto live = Read("broadcast.hud.json");
  EXPECT_EQ(live.get("gameOver").to_str(), "false");
  EXPECT_EQ(live.get("hud").get("Event Num").to_str(), "191b");
  EXPECT_EQ(live.get("hud").get("Home Score").to_str(), "1");

  game.scoreboard.home = game.scoreboard.home_innings[8] = 2;
  tracker.publishHUD(StatTracker::HUDPhase::Final);
  const auto final = Read("broadcast.hud.json");
  EXPECT_EQ(final.get("gameOver").to_str(), "true");
  EXPECT_EQ(final.get("hud"), Read("decoded.hud.json"));
  for (const auto& hud : {final.get("hud"), Read("hud.json")})
  {
    EXPECT_EQ(hud.get("Event Num").to_str(), "191b");
    EXPECT_EQ(hud.get("Away Score").to_str(), "1");
    EXPECT_EQ(hud.get("Home Score").to_str(), "2");
    EXPECT_EQ(hud.get("Away Inning Scores").serialize(), "[0,0,0,0,1,0,0,0,0]");
    EXPECT_EQ(hud.get("Home Inning Scores").serialize(), "[0,0,0,0,0,0,0,0,2]");
    EXPECT_EQ(hud.get("Previous Event").get("RBI").to_str(), "1");
  }

  for (bool decoded : {false, true})
  {
    picojson::value report;
    ASSERT_EQ(picojson::parse(report, tracker.getStatJSON(decoded)), "");
    EXPECT_EQ(report.get("Home Score").to_str(), "2");
    EXPECT_EQ(report.get("Events").get(0).get("Home Score").to_str(), "1");
  }
  EXPECT_EQ(event.scoreboard.home_innings[8], 1);
}

TEST_F(ScoreboardTest, AwayRunsUpdateBeforeTheNextPitch)
{
  auto& game = tracker.m_game_info;
  game.getCurrentEvent().half_inning = 0;
  game.scoreboard.home_innings[8] = 0;
  game.scoreboard.home_innings[7] = 1;
  game.getCurrentEvent().scoreboard = game.scoreboard;
  game.scoreboard.away = 4;
  game.scoreboard.away_innings[8] = 3;
  tracker.publishHUD(StatTracker::HUDPhase::AfterPlay);
  const auto live = Read("broadcast.hud.json");
  EXPECT_EQ(live.get("gameOver").to_str(), "false");
  EXPECT_EQ(live.get("hud").get("Away Score").to_str(), "4");
  EXPECT_EQ(live.get("hud").get("Away Inning Scores").get(8).to_str(), "3");
  EXPECT_EQ(game.getCurrentEvent().scoreboard.away, 1);
}

TEST_F(ScoreboardTest, FinalDoesNotCountAnExtraInningRunTwice)
{
  auto& game = tracker.m_game_info;
  game.getCurrentEvent().inning = 10;
  game.getCurrentEvent().rbi = 1;
  game.previous_state = game.getCurrentEvent();
  game.scoreboard.home = 2;
  game.scoreboard.home_innings[9] = 1;
  tracker.publishHUD(StatTracker::HUDPhase::AfterPlay);
  const auto live = Read("broadcast.hud.json");
  tracker.publishHUD(StatTracker::HUDPhase::Final);
  const auto final = Read("broadcast.hud.json");
  EXPECT_EQ(live.get("hud"), final.get("hud"));
  EXPECT_EQ(final.get("hud").get("Home Score").to_str(), "2");
  EXPECT_EQ(final.get("hud").get("Home Inning Scores").serialize(), "[0,0,0,0,0,0,0,0,1,1]");
}

TEST_F(ScoreboardTest, DisconnectSuppressesFinal)
{
  tracker.m_game_info.broadcast_disconnected = true;
  tracker.publishHUD(StatTracker::HUDPhase::Final);
  EXPECT_FALSE(File::Exists(directory + "/broadcast.hud.json"));
}
