// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinQt/Config/QuickMatchWidget.h"

#include <algorithm>
#include <string>
#include <utility>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>

#include "Core/MSB_NewMatch.h"

QuickMatchWidget::QuickMatchWidget(QWidget* parent) : QWidget(parent)
{
  m_player1 = new QComboBox;
  m_player2 = new QComboBox;
  for (QComboBox* player : {m_player1, m_player2})
  {
    // A long team name shouldn't stretch the window
    player->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    player->setMinimumContentsLength(16);
  }

  m_opponent = new QComboBox;
  m_opponent->addItem(tr("CPU"), 0);
  for (int port = 2; port <= 4; port++)
    m_opponent->addItem(tr("Controller %1").arg(port), port);

  m_home = new QComboBox;
  m_home->addItems({tr("Player 2"), tr("Player 1")});

  // The order of MSBNewMatch::Settings::stadium
  m_stadium = new QComboBox;
  m_stadium->addItems({tr("Mario Stadium"), tr("Bowser's Castle"), tr("Wario's Palace"),
                       tr("Yoshi's Park"), tr("Peach's Garden"), tr("DK's Jungle")});

  m_innings = new QComboBox;
  for (const int innings : {1, 3, 5, 7, 9})
    m_innings->addItem(QString::number(innings), innings);
  m_innings->setCurrentIndex(m_innings->count() - 1);

  m_star_skills = new QCheckBox(tr("Star skills"));
  m_star_skills->setChecked(true);
  m_mercy = new QCheckBox(tr("Mercy"));
  m_mercy->setChecked(true);

  auto* layout = new QFormLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addRow(tr("Player 1's roster:"), m_player1);
  layout->addRow(tr("Player 2's roster:"), m_player2);
  layout->addRow(tr("Player 2 is:"), m_opponent);
  layout->addRow(tr("Home team:"), m_home);
  layout->addRow(tr("Stadium:"), m_stadium);
  layout->addRow(tr("Innings:"), m_innings);
  layout->addRow(m_star_skills);
  layout->addRow(m_mercy);

  for (QComboBox* box : {m_player1, m_player2, m_opponent, m_home, m_stadium, m_innings})
    connect(box, &QComboBox::activated, this, &QuickMatchWidget::Changed);
  for (QCheckBox* box : {m_star_skills, m_mercy})
    connect(box, &QCheckBox::toggled, this, &QuickMatchWidget::Changed);

  ReloadRosters();
}

void QuickMatchWidget::ReloadRosters()
{
  const std::vector<MSBRoster::Roster> old_rosters = std::move(m_rosters);

  m_rosters = MSBRoster::LoadAll().rosters;
  std::erase_if(m_rosters, [](const MSBRoster::Roster& roster) {
    return roster.IsReadOnly() || !MSBRoster::GetProblems(roster).empty();
  });

  const auto update = [&](QComboBox* box, int default_index) {
    const int old_index = box->currentIndex();
    box->clear();
    for (const MSBRoster::Roster& roster : m_rosters)
      box->addItem(QString::fromStdString(roster.name));
    box->setEnabled(!m_rosters.empty());
    if (m_rosters.empty())
      return;

    int index = std::min(default_index, box->count() - 1);
    if (old_index >= 0)
    {
      // A copied file has the same ID, and a renamed roster has a new path
      const MSBRoster::Roster& old = old_rosters[old_index];
      auto it = std::ranges::find(m_rosters, old.path, &MSBRoster::Roster::path);
      if (it == m_rosters.end())
        it = std::ranges::find(m_rosters, old.id, &MSBRoster::Roster::id);
      if (it != m_rosters.end())
        index = static_cast<int>(it - m_rosters.begin());
    }
    box->setCurrentIndex(index);
  };
  update(m_player1, 0);
  update(m_player2, 1);
}

std::optional<MSBQuickMatchGameState> QuickMatchWidget::CreateMatch() const
{
  if (m_rosters.empty())
    return std::nullopt;

  MSBNewMatch::Settings settings;
  settings.stadium = static_cast<u8>(m_stadium->currentIndex());
  settings.innings = static_cast<u8>(m_innings->currentData().toUInt());
  settings.star_skills = m_star_skills->isChecked();
  settings.mercy = m_mercy->isChecked();
  settings.player1_is_home = m_home->currentIndex() == 1;
  const int port = m_opponent->currentData().toInt();
  settings.against_cpu = port == 0;
  if (port != 0)
    settings.player2_port = static_cast<u8>(port);

  return MSBNewMatch::Create(m_rosters[m_player1->currentIndex()],
                             m_rosters[m_player2->currentIndex()], settings);
}
