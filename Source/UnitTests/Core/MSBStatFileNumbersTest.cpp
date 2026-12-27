// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <bit>
#include <locale>
#include <memory>
#include <sstream>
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
class MSBStatFileNumbers : public testing::Test
{
protected:
  static constexpr u8 AT_BAT = 0x1, START_MOVIE = 0x5;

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

  Core::System& m_system = Core::System::GetInstance();
  std::unique_ptr<StatTracker> m_tracker;
  std::string m_root;
  std::string m_old_user_path;
};

// Writes 1272.5 as 1.272,5, like German
class GroupedNumbers : public std::numpunct<char>
{
  char do_decimal_point() const override { return ','; }
  char do_thousands_sep() const override { return '.'; }
  std::string do_grouping() const override { return "\3"; }
};

class GlobalLocale
{
public:
  explicit GlobalLocale(const std::locale& locale) : m_old(std::locale::global(locale)) {}
  ~GlobalLocale() { std::locale::global(m_old); }

private:
  std::locale m_old;
};
}  // namespace

TEST_F(MSBStatFileNumbers, DoNotDependOnTheLocale)
{
  StartEvent();
  auto& event = m_tracker->m_game_info.getCurrentEvent();
  StatTracker::Pitch pitch{};
  pitch.ball_z_strike_vs_ball = std::bit_cast<u32>(-1.25f);
  StatTracker::Contact contact{};
  // Values that were never read would be written as nan
  for (auto* value : {&pitch.bat_contact_x_pos, &pitch.bat_contact_z_pos, &contact.charge_power_up,
                      &contact.charge_power_down, &contact.contact_absolute, &contact.ball_x_velo,
                      &contact.ball_y_velo, &contact.ball_z_velo, &contact.ball_contact_x_pos,
                      &contact.ball_contact_z_pos, &contact.ball_x_pos, &contact.ball_y_pos,
                      &contact.ball_max_height})
  {
    value->set_value(std::bit_cast<u32>(0.25f));
  }
  contact.type_of_contact.set_value(0);
  contact.horiz_angle.set_value(1272);
  contact.rng1.set_value(13102);
  contact.contact_quality.set_value(std::bit_cast<u32>(0.5f));
  contact.ball_z_pos.set_value(std::bit_cast<u32>(1272.5f));
  pitch.contact = contact;
  event.pitch = pitch;

  const auto stat_file = m_tracker->getStatJSON(false);
  const auto hud_file = m_tracker->getHUDJSON("1a", event, event, false);
  {
    const GlobalLocale locale(std::locale(std::locale::classic(), new GroupedNumbers));
    std::ostringstream stream;
    stream << 1272.5;
    ASSERT_EQ(stream.str(), "1.272,5");
    EXPECT_EQ(m_tracker->getStatJSON(false), stat_file);
    EXPECT_EQ(m_tracker->getHUDJSON("1a", event, event, false), hud_file);
  }

  picojson::value stats, hud;
  ASSERT_EQ(picojson::parse(stats, stat_file), "");
  ASSERT_EQ(picojson::parse(hud, hud_file), "");
  for (const auto& saved :
       {stats.get("Events").get(0).get("Pitch"), hud.get("Previous Event").get("Pitch")})
  {
    EXPECT_EQ(saved.get("Ball Position - Strikezone").get<double>(), -1.25);
    EXPECT_EQ(saved.get("Contact").get("Horiz Angle").to_str(), "1272");
    EXPECT_EQ(saved.get("Contact").get("RNG1").to_str(), "13102");
    EXPECT_EQ(saved.get("Contact").get("Contact Quality").get<double>(), 0.5);
    EXPECT_EQ(saved.get("Contact").get("Ball Landing Position - Z").get<double>(), 1272.5);
  }
}
