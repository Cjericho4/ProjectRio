// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

#include <QDialog>

#include "Core/MSB_GenerateQuickMatchSetupGeckoCode.h"
#include "Core/MSB_Roster.h"

class QCheckBox;
class QComboBox;

// Sets up a local match between two saved rosters. A test of starting games without the menus, until
// the netplay lobby can do it.
class NewMatchDialog final : public QDialog
{
  Q_OBJECT
public:
  // rosters are the ones to choose from, which have to be complete
  explicit NewMatchDialog(std::vector<MSBRoster::Roster> rosters, QWidget* parent = nullptr);

  // Only once the dialog was accepted
  const MSBQuickMatchGameState& GetMatch() const { return m_match; }

  void accept() override;

private:
  std::vector<MSBRoster::Roster> m_rosters;
  MSBQuickMatchGameState m_match;

  QComboBox* m_player1;
  QComboBox* m_player2;
  QComboBox* m_opponent;
  QComboBox* m_home;
  QComboBox* m_stadium;
  QComboBox* m_innings;
  QCheckBox* m_star_skills;
  QCheckBox* m_mercy;
};
