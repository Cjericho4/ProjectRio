// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace NativeAppearance
{
constexpr unsigned Unassigned = 9;
constexpr std::array<std::string_view, 3> Numbers{"07", "42", "99"};
using Slots = std::array<unsigned, 9>;

class Draft
{
public:
  Draft() { Reset(); }

  void Reset()
  {
    m_picks.fill(Unassigned);
    m_lineup.fill(Unassigned);
  }

  void Confirm(const Slots& characters)
  {
    for (unsigned i = 0; i < characters.size(); ++i)
      if (characters[i] != 2)
        m_picks[i] = Unassigned;
    for (unsigned i = 0; i < characters.size(); ++i)
    {
      if (characters[i] != 2 || m_picks[i] != Unassigned)
        continue;
      for (unsigned id = 0; id < Numbers.size(); ++id)
      {
        if (std::find(m_picks.begin(), m_picks.end(), id) == m_picks.end())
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

  unsigned Kit(unsigned roster) const
  {
    return roster < m_lineup.size() ? m_lineup[roster] : Unassigned;
  }

private:
  Slots m_picks;
  Slots m_lineup;
};

inline Draft draft;
inline bool active = false;

inline std::string Identity(unsigned team, unsigned roster, unsigned character)
{
  const unsigned kit = draft.Kit(roster);
  if (!active || team != 0 || character != 2 || kit >= Numbers.size())
    return {};
  const std::string number(Numbers[kit]);
  return "        \"LeaguePlayerID\": \"native-dk-" + number +
         "\",\n        \"JerseyNumber\": \"" + number + "\",\n";
}
}  // namespace NativeAppearance
