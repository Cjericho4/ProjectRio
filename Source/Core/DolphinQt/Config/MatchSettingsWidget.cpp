// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinQt/Config/MatchSettingsWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QSignalBlocker>

MatchSettingsWidget::MatchSettingsWidget(bool choose_opponent, QWidget* parent) : QWidget(parent)
{
  auto* layout = new QFormLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);

  if (choose_opponent)
  {
    m_opponent = new QComboBox;
    m_opponent->addItem(tr("CPU"), 0);
    for (int port = 2; port <= 4; port++)
      m_opponent->addItem(tr("Controller %1").arg(port), port);
    layout->addRow(tr("Player 2 is:"), m_opponent);
    connect(m_opponent, &QComboBox::activated, this, &MatchSettingsWidget::Changed);
  }

  m_home = new QComboBox;
  m_home->addItems({tr("Player 2"), tr("Player 1")});
  // A long player name shouldn't stretch the window
  m_home->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_home->setMinimumContentsLength(12);

  // The order of MSBNewMatch::Settings::stadium
  m_stadium = new QComboBox;
  m_stadium->addItems({tr("Mario Stadium"), tr("Bowser's Castle"), tr("Wario's Palace"),
                       tr("Yoshi's Park"), tr("Peach's Garden"), tr("DK's Jungle")});

  m_innings = new QComboBox;
  for (const int innings : {1, 3, 5, 7, 9})
    m_innings->addItem(QString::number(innings), innings);

  m_star_skills = new QCheckBox(tr("Star skills"));
  m_mercy = new QCheckBox(tr("Mercy"));

  layout->addRow(tr("Home team:"), m_home);
  layout->addRow(tr("Stadium:"), m_stadium);
  layout->addRow(tr("Innings:"), m_innings);
  layout->addRow(m_star_skills);
  layout->addRow(m_mercy);

  SetSettings({});

  for (QComboBox* box : {m_home, m_stadium, m_innings})
    connect(box, &QComboBox::activated, this, &MatchSettingsWidget::Changed);
  for (QCheckBox* box : {m_star_skills, m_mercy})
    connect(box, &QCheckBox::toggled, this, &MatchSettingsWidget::Changed);
}

MSBNewMatch::Settings MatchSettingsWidget::GetSettings() const
{
  MSBNewMatch::Settings settings;
  settings.stadium = static_cast<u8>(m_stadium->currentIndex());
  settings.innings = static_cast<u8>(m_innings->currentData().toUInt());
  settings.star_skills = m_star_skills->isChecked();
  settings.mercy = m_mercy->isChecked();
  settings.player1_is_home = m_home->currentIndex() == 1;
  if (m_opponent)
  {
    const int port = m_opponent->currentData().toInt();
    settings.against_cpu = port == 0;
    if (port != 0)
      settings.player2_port = static_cast<u8>(port);
  }
  return settings;
}

void MatchSettingsWidget::SetSettings(const MSBNewMatch::Settings& settings)
{
  const QSignalBlocker blocker(this);
  m_stadium->setCurrentIndex(settings.stadium);
  m_innings->setCurrentIndex(m_innings->findData(static_cast<int>(settings.innings)));
  m_star_skills->setChecked(settings.star_skills);
  m_mercy->setChecked(settings.mercy);
  m_home->setCurrentIndex(settings.player1_is_home ? 1 : 0);
}

void MatchSettingsWidget::SetPlayerNames(const QString& player1, const QString& player2)
{
  m_home->setItemText(0, player2);
  m_home->setItemText(1, player1);
}
