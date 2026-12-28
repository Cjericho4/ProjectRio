// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <optional>
#include <vector>

#include <QWidget>

#include "Core/MSB_GenerateQuickMatchSetupGeckoCode.h"
#include "Core/MSB_Roster.h"

class QCheckBox;
class QComboBox;
class LineupWidget;

// The settings for a match between two saved rosters that starts without the menus. Each lineup can
// be changed for the match.
class QuickMatchWidget final : public QWidget
{
  Q_OBJECT
public:
  explicit QuickMatchWidget(QWidget* parent = nullptr);

  // Reads the Rosters folder again. Only complete rosters can be chosen. Keeps the ones already
  // chosen if they're still there.
  void ReloadRosters();
  bool HasRosters() const { return !m_rosters.empty(); }

  // Returns nullopt if there's no roster to play with.
  std::optional<MSBQuickMatchGameState> CreateMatch() const;

signals:
  // The user changed a setting or a lineup
  void Changed();
  // A lineup was saved to its roster's file
  void RosterSaved();

private:
  struct Team
  {
    QComboBox* roster;
    LineupWidget* lineup;
  };

  void UpdateOpponents();

  std::vector<MSBRoster::Roster> m_rosters;

  std::array<Team, 2> m_teams;  // Player 1 and player 2
  QComboBox* m_opponent;
  QComboBox* m_home;
  QComboBox* m_stadium;
  QComboBox* m_innings;
  QCheckBox* m_star_skills;
  QCheckBox* m_mercy;
};
