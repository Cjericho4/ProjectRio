// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <memory>
#include <string>

#include <gtest/gtest.h>
#include <picojson.h>

#include "Common/Config/Config.h"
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
class MSBFielderPositions : public testing::Test
{
protected:
  static constexpr u8 AT_BAT = 0x1, START_MOVIE = 0x5;
  static constexpr u8 PAUSED = static_cast<u8>(GAME_CONTROL_STATE::PAUSED);
  static constexpr u8 HOME = 1;
  static constexpr u8 PITCHER = 0, CATCHER = 1;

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

  // Pauses before the pitch, exchanges the home team's pitcher and catcher, and goes on
  void SwapInPauseMenu()
  {
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::WAITING_FOR_EVENT);
    Write8(aGameControlStateCurr, PAUSED);
    Tick();
    SetPosition(HOME, 0, CATCHER);
    SetPosition(HOME, 1, PITCHER);
    Write8(aAB_PitcherRosterID, 1);
    StartEvent();
  }

  void FinishPickoff(u8 outs_during_play)
  {
    Write8(aAB_SpecialLiveBallReason, 1);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::MONITOR_RUNNERS);
    Write8(aAB_SpecialLiveBallReason, 0);
    Write8(aAB_NumOutsDuringPlay, outs_during_play);
    // Don't let the tracker leave the event yet
    Write8(aGameControlStateCurr, 0x3);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::PLAY_OVER);
    Tick();
    ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::FINAL_RESULT);
  }

  picojson::value ReadJson(const std::string& path) const
  {
    std::string text;
    EXPECT_TRUE(File::ReadFileToString(path, text)) << path;
    picojson::value json;
    EXPECT_EQ(picojson::parse(json, text), "");
    return json;
  }

  const StatTracker::FielderInfo& Fielder(u8 slot) const
  {
    return m_tracker->m_fielder_tracker[HOME].fielder_map.at(slot);
  }

  Core::System& m_system = Core::System::GetInstance();
  std::unique_ptr<StatTracker> m_tracker;
  std::string m_root;
  std::string m_old_user_path;
};
}  // namespace

TEST_F(MSBFielderPositions, FirstUpdateAfterASwapHasTheNewPositions)
{
  StartEvent();
  SwapInPauseMenu();
  Write8(aAB_PitchThrown, 1);
  Tick();
  ASSERT_EQ(m_tracker->m_event_state, EVENT_STATE::PITCH_RESULT);

  const auto hud = ReadJson(File::GetUserPath(D_HUDFILES_IDX) + "hud.json");
  ASSERT_TRUE(hud.is<picojson::object>());
  EXPECT_EQ(hud.get("Event Num").to_str(), "0a");
  EXPECT_EQ(hud.get("Pitcher Roster Loc").get<double>(), 1);
  EXPECT_EQ(hud.get("Home Roster 0").get("Fielding Position").get<double>(), CATCHER);
  EXPECT_EQ(hud.get("Home Roster 1").get("Fielding Position").get<double>(), PITCHER);
  EXPECT_EQ(hud.get("Home Roster 2").get("Fielding Position").get<double>(), 2);

  // The pitch counts once, at the new position
  EXPECT_EQ(Fielder(0).pitch_count_by_position, (std::array<int, 9>{0, 1}));
  EXPECT_EQ(Fielder(1).pitch_count_by_position, (std::array<int, 9>{1, 0}));
  // The players are still marked as swapped during this at bat
  EXPECT_EQ(m_tracker->m_fielder_tracker[HOME].wasFielderSwappedForBatter(0), 1);
  EXPECT_EQ(m_tracker->m_fielder_tracker[HOME].wasFielderSwappedForBatter(2), 0);
}

TEST_F(MSBFielderPositions, PickoffAfterASwapCountsForTheNewPositions)
{
  StartEvent();
  SwapInPauseMenu();
  FinishPickoff(1);

  EXPECT_EQ(Fielder(0).batter_outs_by_position, (std::array<int, 9>{0, 1}));
  EXPECT_EQ(Fielder(1).batter_outs_by_position, (std::array<int, 9>{1, 0}));
}
