// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinQt/Config/LineupWidget.h"

#include <algorithm>
#include <optional>
#include <vector>

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "DolphinQt/QtUtils/ModalMessageBox.h"

namespace
{
enum Column
{
  COLUMN_CHARACTER,
  COLUMN_POSITION,
  COLUMN_BATS,
  COLUMN_THROWS,
  NUM_COLUMNS
};

QString CharacterName(const MSBRoster::Player& player)
{
  return player.char_id ?
             QString::fromStdString(MSBRoster::GetCharacterNames().at(*player.char_id)) :
             QString{};
}

void Flip(std::optional<u8>& hand)
{
  hand = hand == 1 ? 0 : 1;
}

std::vector<std::optional<u8>> SortedCharacters(const MSBRoster::Roster& roster)
{
  std::vector<std::optional<u8>> characters;
  for (const MSBRoster::Player& player : roster.players)
    characters.push_back(player.char_id);
  std::ranges::sort(characters);
  return characters;
}
}  // namespace

LineupWidget::LineupWidget(QWidget* parent) : QWidget(parent)
{
  m_facing = new QLabel;
  m_facing->setTextFormat(Qt::PlainText);

  m_table = new QTableWidget(static_cast<int>(MSBRoster::PLAYERS_PER_ROSTER), NUM_COLUMNS);
  m_table->setHorizontalHeaderLabels({tr("Character"), tr("Position"), tr("Bats"), tr("Throws")});
  m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
  m_table->setSelectionMode(QAbstractItemView::SingleSelection);
  m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  m_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_table->horizontalHeader()->setSectionsClickable(false);
  m_table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
  m_table->verticalHeader()->setSectionsMovable(true);
  m_table->verticalHeader()->setDefaultAlignment(Qt::AlignCenter);
  m_table->verticalHeader()->setToolTip(tr("Drag a number to change the batting order."));
  for (int i = 0; i < m_table->rowCount(); i++)
    CreateRow(i);
  m_table->resizeRowsToContents();
  m_table->resizeColumnsToContents();
  m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
  m_table->horizontalHeader()->setSectionResizeMode(COLUMN_CHARACTER, QHeaderView::Stretch);

  // Wide enough for the longest character name, with both marks
  int name_width = 0;
  for (const auto& [id, name] : MSBRoster::GetCharacterNames())
  {
    name_width = std::max(name_width, m_table->fontMetrics().horizontalAdvance(
                                          QString::fromStdString(name) + tr(" (C)") +
                                          QStringLiteral(" \u2605")));
  }
  constexpr int CELL_PADDING = 12;
  m_table->setMinimumWidth(name_width + CELL_PADDING + m_table->columnWidth(COLUMN_POSITION) +
                           m_table->columnWidth(COLUMN_BATS) +
                           m_table->columnWidth(COLUMN_THROWS) +
                           m_table->verticalHeader()->sizeHint().width() +
                           2 * m_table->frameWidth());
  m_table->setFixedHeight(m_table->verticalHeader()->length() +
                          m_table->horizontalHeader()->sizeHint().height() +
                          2 * m_table->frameWidth());

  m_up_button = new QPushButton(tr("Move Up"));
  m_down_button = new QPushButton(tr("Move Down"));
  m_reset_button = new QPushButton(tr("Reset"));
  m_reset_button->setToolTip(tr("Go back to the saved roster"));
  m_save_button = new QPushButton(tr("Save to Roster"));
  m_save_button->setToolTip(
      tr("Your changes only affect matches started from here, unless you save them."));

  auto* buttons = new QHBoxLayout;
  for (QPushButton* button : {m_up_button, m_down_button, m_reset_button, m_save_button})
  {
    button->setAutoDefault(false);
    buttons->addWidget(button);
  }

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_facing);
  layout->addWidget(m_table);
  layout->addLayout(buttons);

  // The header moves its own row. Put that back and move the player instead, once the header has
  // finished with the mouse. The table has to hear about both moves to keep its rows in place.
  connect(m_table->verticalHeader(), &QHeaderView::sectionMoved, this,
          [this](int, int from, int to) {
            if (m_restoring_header)
              return;
            QTimer::singleShot(0, this, [this, from, to] {
              m_restoring_header = true;
              m_table->verticalHeader()->moveSection(to, from);
              m_restoring_header = false;
              MovePlayer(from, to);
            });
          });
  connect(m_up_button, &QPushButton::clicked, this,
          [this] { MovePlayer(m_table->currentRow(), m_table->currentRow() - 1); });
  connect(m_down_button, &QPushButton::clicked, this,
          [this] { MovePlayer(m_table->currentRow(), m_table->currentRow() + 1); });
  connect(m_reset_button, &QPushButton::clicked, this, [this] {
    m_roster = m_saved;
    OnEdited();
  });
  connect(m_save_button, &QPushButton::clicked, this, &LineupWidget::OnSave);
  connect(m_table, &QTableWidget::currentCellChanged, this, &LineupWidget::Update);

  Update();
}

void LineupWidget::CreateRow(int index)
{
  Row& row = m_rows[index];

  row.position = new QComboBox;
  for (const auto& [id, name] : MSBRoster::GetPositionNames())
    row.position->addItem(QString::fromStdString(name), static_cast<uint>(id));
  // Scrolling over the lineup shouldn't change it
  row.position->installEventFilter(this);

  row.bats = new QPushButton(tr("Right"));
  row.throws = new QPushButton(tr("Right"));
  for (QPushButton* hand : {row.bats, row.throws})
  {
    hand->setAutoDefault(false);
    hand->setToolTip(tr("Click to switch hands"));
  }

  m_table->setItem(index, COLUMN_CHARACTER, new QTableWidgetItem);
  m_table->setCellWidget(index, COLUMN_POSITION, row.position);
  m_table->setCellWidget(index, COLUMN_BATS, row.bats);
  m_table->setCellWidget(index, COLUMN_THROWS, row.throws);

  connect(row.position, &QComboBox::activated, this, [this, index](int position) {
    MSBRoster::SetPosition(&m_roster, index, static_cast<u8>(position));
    OnEdited();
  });
  connect(row.bats, &QPushButton::clicked, this, [this, index] {
    Flip(m_roster.players[index].batting_hand);
    OnEdited();
  });
  connect(row.throws, &QPushButton::clicked, this, [this, index] {
    Flip(m_roster.players[index].fielding_hand);
    OnEdited();
  });
}

bool LineupWidget::eventFilter(QObject* object, QEvent* event)
{
  if (event->type() == QEvent::Wheel)
  {
    // Ignored so that the window around it scrolls instead
    event->ignore();
    return true;
  }
  return QWidget::eventFilter(object, event);
}

void LineupWidget::SetSavedRoster(const MSBRoster::Roster& roster)
{
  m_saved = roster;
  m_roster = roster;
  m_table->setCurrentCell(-1, -1);
  Update();
}

void LineupWidget::UpdateSavedRoster(const MSBRoster::Roster& roster)
{
  if (!HasChanges() || SortedCharacters(roster) != SortedCharacters(m_saved))
  {
    SetSavedRoster(roster);
    return;
  }

  // Only the lineup can be changed here, so everything else comes from the file
  MSBRoster::Roster changed = roster;
  changed.players = m_roster.players;
  m_saved = roster;
  m_roster = std::move(changed);
  Update();
}

void LineupWidget::SetOpponent(const MSBRoster::Roster& opponent)
{
  const auto pitcher =
      std::ranges::find(opponent.players, std::optional<u8>{0}, &MSBRoster::Player::fielding_position);
  if (pitcher == opponent.players.end())
  {
    m_facing->clear();
    return;
  }
  m_facing->setText((pitcher->fielding_hand == 1 ? tr("Facing %1, who throws left") :
                                                   tr("Facing %1, who throws right"))
                        .arg(CharacterName(*pitcher)));
}

bool LineupWidget::HasChanges() const
{
  return MSBRoster::ToJson(m_roster) != MSBRoster::ToJson(m_saved);
}

void LineupWidget::Update()
{
  const bool has_roster = !m_roster.path.empty();
  const bool has_changes = has_roster && HasChanges();

  for (size_t i = 0; i < m_rows.size(); i++)
  {
    const Row& row = m_rows[i];
    const MSBRoster::Player& player = m_roster.players[i];

    QString name = CharacterName(player);
    if (player.captain)
      name += tr(" (C)");
    if (player.superstar)
      name += QStringLiteral(" \u2605");
    m_table->item(static_cast<int>(i), COLUMN_CHARACTER)->setText(name);

    row.position->setCurrentIndex(player.fielding_position ? *player.fielding_position : -1);
    row.bats->setText(player.batting_hand == 1 ? tr("Left") : tr("Right"));
    row.throws->setText(player.fielding_hand == 1 ? tr("Left") : tr("Right"));
    row.bats->setAccessibleName(tr("%1 bats").arg(CharacterName(player)));
    row.throws->setAccessibleName(tr("%1 throws").arg(CharacterName(player)));
    row.bats->setAccessibleDescription(row.bats->text());
    row.throws->setAccessibleDescription(row.throws->text());
  }

  const int current = m_table->currentRow();
  m_table->setEnabled(has_roster);
  m_up_button->setEnabled(has_roster && current > 0);
  m_down_button->setEnabled(has_roster && current >= 0 && current < m_table->rowCount() - 1);
  m_reset_button->setEnabled(has_changes);
  m_save_button->setEnabled(has_changes);
}

void LineupWidget::OnEdited()
{
  Update();
  emit Changed();
}

void LineupWidget::MovePlayer(int from, int to)
{
  if (!MSBRoster::MovePlayer(&m_roster, from, to))
    return;
  m_table->selectRow(to);
  OnEdited();
}

void LineupWidget::OnSave()
{
  MSBRoster::Roster roster = m_roster;
  if (!MSBRoster::Save(&roster))
  {
    ModalMessageBox::warning(this, tr("Rosters"),
                             tr("The roster couldn't be saved. Check that Project Rio can write to "
                                "its user folder and that the disk isn't full."));
    return;
  }
  m_saved = roster;
  m_roster = roster;
  Update();
  emit RosterSaved();
}
