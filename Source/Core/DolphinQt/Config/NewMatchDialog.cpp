// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinQt/Config/NewMatchDialog.h"

#include <optional>
#include <utility>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPushButton>

#include "Core/MSB_NewMatch.h"

NewMatchDialog::NewMatchDialog(std::vector<MSBRoster::Roster> rosters, QWidget* parent)
    : QDialog(parent), m_rosters(std::move(rosters))
{
  setWindowTitle(tr("Test Game"));
  setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

  m_player1 = new QComboBox;
  m_player2 = new QComboBox;
  for (const MSBRoster::Roster& roster : m_rosters)
  {
    m_player1->addItem(QString::fromStdString(roster.name));
    m_player2->addItem(QString::fromStdString(roster.name));
  }
  if (m_player2->count() > 1)
    m_player2->setCurrentIndex(1);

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

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText(tr("Start Game"));
  connect(buttons, &QDialogButtonBox::accepted, this, &NewMatchDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &NewMatchDialog::reject);

  auto* layout = new QFormLayout(this);
  layout->addRow(tr("Player 1"), m_player1);
  layout->addRow(tr("Player 2"), m_player2);
  layout->addRow(tr("Player 2 is"), m_opponent);
  layout->addRow(tr("Home team"), m_home);
  layout->addRow(tr("Stadium"), m_stadium);
  layout->addRow(tr("Innings"), m_innings);
  layout->addRow(m_star_skills);
  layout->addRow(m_mercy);
  layout->addRow(buttons);
}

void NewMatchDialog::accept()
{
  const int player1 = m_player1->currentIndex();
  const int player2 = m_player2->currentIndex();
  if (player1 < 0 || player2 < 0)
    return;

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

  const std::optional<MSBQuickMatchGameState> match =
      MSBNewMatch::Create(m_rosters[player1], m_rosters[player2], settings);
  if (!match)
    return;
  m_match = *match;
  QDialog::accept();
}
