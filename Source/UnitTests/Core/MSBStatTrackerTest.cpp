// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <memory>
#include <string>

#include <gtest/gtest.h>
#include <picojson.h>

#include "Common/Config/Config.h"
#include "Common/FileSearch.h"
#include "Common/FileUtil.h"
#include "Core/Core.h"
#include "Core/HW/Memmap.h"
#include "Core/MSB_StatTracker.h"
#include "Core/PowerPC/MMU.h"
#include "Core/PowerPC/PowerPC.h"
#include "Core/System.h"

namespace
{
// Plays a game by writing the state of the game to emulated memory. The tracker reads it the same
// way it does in a real game. The game is offline against the CPU, so it's never submitted.
class MSBStatTracker : public testing::Test
{
protected:
  static constexpr u8 AT_BAT = 0x1, START_MOVIE = 0x5, NEXT_BATTER = 0x7, MVP_SCREEN = 0xE;
  static constexpr u8 NO_RESULT = 0, STRIKEOUT = 1, WALK = 2, HOME_RUN = 0xA;
  static constexpr u8 HOME = 1;

  void SetUp() override
  {
    m_root = File::CreateTempDir();
    ASSERT_FALSE(m_root.empty());
    m_old_user_path = File::GetUserPath(D_USER_IDX);
    File::SetUserPath(D_USER_IDX, m_root + "/");
    for (const auto index : {D_HUDFILES_IDX, D_MSSBFILES_IDX, D_STATELOGGER_IDX})
      File::CreateFullPath(File::GetUserPath(index));

    Config::Init();
    Core::DeclareAsCPUThread();
    m_system.GetMemory().Init();
    auto& ppc_state = m_system.GetPPCState();
    ppc_state.msr.DR = 1;
    ppc_state.spr[SPR_DBAT0U] = 0x80001fff;
    ppc_state.spr[SPR_DBAT0L] = 0x00000002;
    m_system.GetMMU().DBATUpdated();

    m_tracker = std::make_unique<StatTracker>();
    m_tracker->init();
    Write8(aPlayer1Port, 0);
    Write8(aPlayer2Port, 4);
    Write32(aFieldingTeam_P1P2, 1);
    Write8(aInningsSelected, 3);
    Write8(aAB_Inning, 1);
    for (u8 team = 0; team < 2; ++team)
    {
      for (u8 slot = 0; slot < 9; ++slot)
        SetPosition(team, slot, slot);
    }

    // The tracker starts to record at the first at bat of a match that played the start movie
    Write16(aLoadedRel, static_cast<u16>(Core::RelNumber::InGame));
    Write8(aGameControlStateCurr, START_MOVIE);
    Tick();
    ASSERT_EQ(m_tracker->m_game_state, GAME_STATE::PREGAME);
    Write8(aGameHasStarted, 1);
    Tick();
    ASSERT_EQ(m_tracker->m_game_state, GAME_STATE::INGAME);
  }

  void TearDown() override
  {
    m_tracker.reset();
    auto& ppc_state = m_system.GetPPCState();
    ppc_state.msr.DR = 0;
    ppc_state.spr[SPR_DBAT0U] = 0;
    ppc_state.spr[SPR_DBAT0L] = 0;
    m_system.GetMemory().Shutdown();
    Core::UndeclareAsCPUThread();
    Config::Shutdown();
    File::SetUserPath(D_USER_IDX, m_old_user_path);
    File::DeleteDirRecursively(m_root);
  }

  void Write8(u32 address, u8 value) { m_system.GetMemory().Write_U8(value, address & 0x3FFFFFFF); }
  void Write16(u32 address, u16 value)
  {
    m_system.GetMemory().Write_U16(value, address & 0x3FFFFFFF);
  }
  void Write32(u32 address, u32 value)
  {
    m_system.GetMemory().Write_U32(value, address & 0x3FFFFFFF);
  }

  void SetPosition(u8 team, u8 slot, u8 position)
  {
    Write32(aBattingOrderAndPosition_Away + (team * 10 + slot) * cRoster_Offset +
                cBattingOrderAndPosition_Offset,
            position);
  }

  void Tick()
  {
    const Core::CPUThreadGuard guard(m_system);
    m_tracker->lookForTriggerEvents(guard);
  }

  void StartEvent()
  {
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::INIT_EVENT);
    Write8(aGameControlStatePrev, 0);
    Write8(aGameControlStateCurr, AT_BAT);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::WAITING_FOR_EVENT);
    Write8(aGameControlStatePrev, AT_BAT);
  }

  // Each of these stops after the tracker wrote the update for the end of the event
  void FinishPitch(u8 result, u8 outs_during_play = 0)
  {
    Write8(aAB_PitchThrown, 1);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::PITCH_RESULT);
    Write8(aAB_MissedBall, 1);
    Tick();
    Write8(aAB_MissedBall, 0);
    FinishPlay(result, outs_during_play);
  }

  void FinishPickoff(u8 stale_result, u8 outs_during_play)
  {
    Write8(aAB_SpecialLiveBallReason, 1);
    Tick();
    FinishPlay(stale_result, outs_during_play);
  }

  void FinishPlay(u8 result, u8 outs_during_play)
  {
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::MONITOR_RUNNERS);
    Write8(aAB_PitchThrown, 0);
    Write8(aAB_SpecialLiveBallReason, 0);
    Write8(aAB_FinalResult, result);
    Write8(aAB_NumOutsDuringPlay, outs_during_play);
    // Don't let the tracker leave the event yet
    Write8(aGameControlStateCurr, 0x3);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::PLAY_OVER);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::FINAL_RESULT);
  }

  void Leave(u8 state)
  {
    Write8(aGameControlStateCurr, state);
    Tick();
  }

  void PlayBatter(u8 result, u8 next_state)
  {
    StartEvent();
    FinishPitch(result, result == STRIKEOUT);
    Leave(next_state);
  }

  // The number of batters that each home fielder faced at the position in the fielder's slot
  std::array<int, 9> HomeBatters() const
  {
    std::array<int, 9> result;
    for (u8 slot = 0; slot < 9; ++slot)
    {
      result[slot] =
          m_tracker->m_fielder_tracker[HOME].fielder_map.at(slot).batter_count_by_position[slot];
    }
    return result;
  }

  static std::array<int, 9> All(int count)
  {
    std::array<int, 9> result;
    result.fill(count);
    return result;
  }

  picojson::value ReadJson(const std::string& path) const
  {
    std::string text;
    EXPECT_TRUE(File::ReadFileToString(path, text)) << path;
    picojson::value json;
    EXPECT_EQ(picojson::parse(json, text), "");
    return json;
  }

  picojson::value Report() const
  {
    const auto files = Common::DoFileSearch({File::GetUserPath(D_MSSBFILES_IDX)}, {".json"}, false);
    for (const auto& file : files)
    {
      if (file.find("decoded.") != std::string::npos)
        return ReadJson(file);
    }
    ADD_FAILURE() << "No report";
    return {};
  }

  Core::System& m_system = Core::System::GetInstance();
  std::unique_ptr<StatTracker> m_tracker;
  std::string m_root;
  std::string m_old_user_path;
};
}  // namespace

TEST_F(MSBStatTracker, LastBatterCountsForEveryFielder)
{
  PlayBatter(STRIKEOUT, NEXT_BATTER);

  // Only the pitch that ends the plate appearance counts
  StartEvent();
  FinishPitch(NO_RESULT);
  Leave(0x3);
  EXPECT_EQ(HomeBatters(), All(1));

  StartEvent();
  FinishPitch(STRIKEOUT, 1);
  EXPECT_EQ(HomeBatters(), All(1));
  ASSERT_FALSE(m_tracker->shouldSubmitGame());
  Leave(MVP_SCREEN);
  ASSERT_EQ(m_tracker->m_game_state, GAME_STATE::ENDGAME_LOGGED);
  EXPECT_EQ(HomeBatters(), All(2));

  const auto report = Report();
  ASSERT_TRUE(report.is<picojson::object>());
  for (int slot = 0; slot < 9; ++slot)
  {
    const auto& batters = report.get("Character Game Stats")
                              .get("Home Roster " + std::to_string(slot))
                              .get("Defensive Stats")
                              .get("Batters Per Position");
    ASSERT_EQ(batters.get<picojson::array>().size(), 1u);
    EXPECT_EQ(batters.get(0).get(cPosition.at(slot)).get<double>(), 2);
  }
}

TEST_F(MSBStatTracker, WalkOffCountsTheBatterOnce)
{
  StartEvent();
  FinishPitch(HOME_RUN);
  Tick();
  Tick();
  EXPECT_EQ(HomeBatters(), All(0));
  ASSERT_FALSE(m_tracker->shouldSubmitGame());
  Write8(aEndOfGameFlag, 1);
  Tick();
  EXPECT_EQ(HomeBatters(), All(1));
}

TEST_F(MSBStatTracker, GameThatEndsOnTheBasesHasNoLastBatter)
{
  PlayBatter(WALK, NEXT_BATTER);

  // A runner is caught stealing during a pitch
  StartEvent();
  FinishPitch(NO_RESULT, 1);
  ASSERT_FALSE(m_tracker->shouldSubmitGame());
  Leave(MVP_SCREEN);
  ASSERT_EQ(m_tracker->m_game_state, GAME_STATE::ENDGAME_LOGGED);
  EXPECT_EQ(HomeBatters(), All(1));
}

TEST_F(MSBStatTracker, GameThatEndsOnAPickoffIgnoresTheLastResult)
{
  PlayBatter(WALK, NEXT_BATTER);

  StartEvent();
  FinishPickoff(WALK, 1);
  ASSERT_FALSE(m_tracker->shouldSubmitGame());
  Leave(MVP_SCREEN);
  ASSERT_EQ(m_tracker->m_game_state, GAME_STATE::ENDGAME_LOGGED);
  EXPECT_EQ(HomeBatters(), All(1));
}
