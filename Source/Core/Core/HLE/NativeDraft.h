// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <string>

namespace NativeAppearance
{
constexpr unsigned Unassigned = 9;
using Slots = std::array<unsigned, 9>;

struct Player
{
  unsigned character = 255;
  std::string identity;
};
using Club = std::array<Player, 9>;

class Draft
{
public:
  Draft() { Reset(); }

  void Bind(const Club* club)
  {
    m_club = club;
    Reset();
  }

  void Reset()
  {
    m_picks.fill(Unassigned);
    m_lineup.fill(Unassigned);
  }

  void Confirm(const Slots& characters)
  {
    if (!m_club)
      return;
    for (unsigned i = 0; i < characters.size(); ++i)
      if (m_picks[i] != Unassigned && (*m_club)[m_picks[i]].character != characters[i])
        m_picks[i] = Unassigned;
    for (unsigned i = 0; i < characters.size(); ++i)
    {
      if (characters[i] == 255 || m_picks[i] != Unassigned)
        continue;
      for (unsigned id = 0; id < m_club->size(); ++id)
      {
        if ((*m_club)[id].character == characters[i] &&
            std::find(m_picks.begin(), m_picks.end(), id) == m_picks.end())
        {
          m_picks[i] = id;
          break;
        }
      }
    }
  }

  void Sort(unsigned roster, unsigned pick)
  {
    if (roster < m_lineup.size())
      m_lineup[roster] = pick < m_picks.size() ? m_picks[pick] : Unassigned;
  }

  void Swap(unsigned from, unsigned to, bool batting)
  {
    if (batting && from < m_lineup.size() && to < m_lineup.size())
      std::swap(m_lineup[from], m_lineup[to]);
  }

  unsigned Kit(unsigned roster, unsigned character) const
  {
    const unsigned kit = roster < m_lineup.size() ? m_lineup[roster] : Unassigned;
    return m_club && kit != Unassigned && (*m_club)[kit].character == character ? kit : Unassigned;
  }

  std::string Identity(unsigned roster, unsigned character) const
  {
    const auto id = Kit(roster, character);
    return id == Unassigned ? std::string{} : (*m_club)[id].identity;
  }

private:
  const Club* m_club = nullptr;
  Slots m_picks;
  Slots m_lineup;
};

inline std::array<Draft, 2> drafts;

inline std::string Identity(unsigned team, unsigned roster, unsigned character)
{
  return team < drafts.size() ? drafts[team].Identity(roster, character) : std::string{};
}
}  // namespace NativeAppearance
