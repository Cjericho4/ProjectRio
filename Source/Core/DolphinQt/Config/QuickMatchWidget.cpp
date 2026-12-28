// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinQt/Config/QuickMatchWidget.h"

#include <algorithm>
#include <string>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include "Core/MSB_NewMatch.h"
#include "DolphinQt/Config/LineupWidget.h"

QuickMatchWidget::QuickMatchWidget(QWidget* parent) : QWidget(parent)
{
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

  auto* settings = new QFormLayout;
  settings->addRow(tr("Player 2 is:"), m_opponent);
  settings->addRow(tr("Home team:"), m_home);
  settings->addRow(tr("Stadium:"), m_stadium);
  settings->addRow(tr("Innings:"), m_innings);
  settings->addRow(m_star_skills);
  settings->addRow(m_mercy);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addLayout(settings);

  for (size_t i = 0; i < m_teams.size(); i++)
  {
    Team& team = m_teams[i];
    team.roster = new QComboBox;
    // A long team name shouldn't stretch the window
    team.roster->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    team.roster->setMinimumContentsLength(16);
    team.lineup = new LineupWidget;

    auto* label = new QLabel(i == 0 ? tr("Player 1:") : tr("Player 2:"));
    label->setBuddy(team.roster);
    auto* top = new QHBoxLayout;
    top->addWidget(label);
    top->addWidget(team.roster, 1);

    auto* column = new QVBoxLayout;
    column->addLayout(top);
    column->addWidget(team.lineup);
    column->addStretch();
    layout->addSpacing(12);
    layout->addLayout(column, 1);

    connect(team.roster, &QComboBox::activated, this, [this, &team](int index) {
      // Choosing the same roster again shouldn't lose the changes to it
      if (m_rosters[index].path == team.lineup->GetSavedRoster().path)
        return;
      team.lineup->SetSavedRoster(m_rosters[index]);
      UpdateOpponents();
      emit Changed();
    });
    connect(team.lineup, &LineupWidget::Changed, this, [this] {
      UpdateOpponents();
      emit Changed();
    });
    connect(team.lineup, &LineupWidget::RosterSaved, this, [this] {
      ReloadRosters();
      emit Changed();
      emit RosterSaved();
    });
  }

  for (QComboBox* box : {m_opponent, m_home, m_stadium, m_innings})
    connect(box, &QComboBox::activated, this, &QuickMatchWidget::Changed);
  for (QCheckBox* box : {m_star_skills, m_mercy})
    connect(box, &QCheckBox::toggled, this, &QuickMatchWidget::Changed);

  ReloadRosters();
}

void QuickMatchWidget::ReloadRosters()
{
  m_rosters = MSBRoster::LoadAll().rosters;
  std::erase_if(m_rosters, [](const MSBRoster::Roster& roster) {
    return roster.IsReadOnly() || !MSBRoster::GetProblems(roster).empty();
  });

  for (size_t i = 0; i < m_teams.size(); i++)
  {
    const auto [box, lineup] = m_teams[i];
    box->clear();
    for (const MSBRoster::Roster& roster : m_rosters)
      box->addItem(QString::fromStdString(roster.name));
    box->setEnabled(!m_rosters.empty());
    if (m_rosters.empty())
    {
      lineup->SetSavedRoster({});
      continue;
    }

    // A copied file has the same ID, and a renamed roster has a new path
    const MSBRoster::Roster& old = lineup->GetSavedRoster();
    auto it = std::ranges::find(m_rosters, old.path, &MSBRoster::Roster::path);
    if (it == m_rosters.end())
      it = std::ranges::find(m_rosters, old.id, &MSBRoster::Roster::id);
    if (it != m_rosters.end())
    {
      lineup->UpdateSavedRoster(*it);
    }
    else
    {
      it = m_rosters.begin() + std::min(i, m_rosters.size() - 1);
      lineup->SetSavedRoster(*it);
    }
    box->setCurrentIndex(static_cast<int>(it - m_rosters.begin()));
  }
  UpdateOpponents();
}

void QuickMatchWidget::UpdateOpponents()
{
  m_teams[0].lineup->SetOpponent(m_teams[1].lineup->GetRoster());
  m_teams[1].lineup->SetOpponent(m_teams[0].lineup->GetRoster());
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

  return MSBNewMatch::Create(m_teams[0].lineup->GetRoster(), m_teams[1].lineup->GetRoster(),
                             settings);
}
