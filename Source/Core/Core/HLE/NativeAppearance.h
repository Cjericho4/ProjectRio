// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cstdio>

#include "Core/ConfigManager.h"
#include "Core/Core.h"
#include "Core/HW/Memmap.h"
#include "Core/PowerPC/PowerPC.h"
#include "Core/System.h"
#include "NativeDraft.h"
#include "NativePackage.h"

namespace NativeAppearance
{
constexpr u32 SizePool = 0x80018714;
constexpr u32 ActorSetup = 0x80017814;
constexpr u32 Selection = 0x800625a4;
constexpr u32 SortEntry = 0x80066e78;
constexpr u32 SwapEntry = 0x800471f4;

inline bool Prepare()
{
  const bool active = SConfig::GetInstance().GetGameID() == "GYQE01" && Models().has_value();
  for (size_t i = 0; i < drafts.size(); ++i)
    drafts[i].Bind(active ? &Models()->clubs[i] : nullptr);
  if (active)
    std::fprintf(stderr, "NativeLeague ready %s\n", Models()->fingerprint.c_str());
  return active;
}

inline void Confirm(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  const auto& regs = system.GetPPCState().gpr;
  const unsigned action = regs[4] & 255;
  const unsigned team = regs[3] & 255;
  if (team >= drafts.size())
    return;
  if (action == 10 || action == 11)
    drafts[team].Reset();
  if (action != 15 && action != 16 && action != 19)
    return;
  Slots characters;
  for (unsigned i = 0; i < characters.size(); ++i)
    characters[i] = system.GetMemory().Read_U8(0x803c6726 + team * 9 + i);
  drafts[team].Confirm(characters);
}

inline void Sort(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  const auto& regs = system.GetPPCState().gpr;
  // The retail loop has matched the first unused source at r5. r22 points to the new row.
  const u32 offset = regs[22] - 0x80354720;
  if (offset >= 72 || offset % 4 || system.GetMemory().Read_U32(SortEntry) != 0x7c1b28ae)
    return;
  const unsigned team = offset / 36;
  const unsigned roster = offset % 36 / 4;
  drafts[team].Sort(roster, regs[5]);
  std::fprintf(stderr, "Draft sort team=%u source=%u roster=%u\n", team, regs[5], roster);
}

inline void Swap(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  const auto& regs = system.GetPPCState().gpr;
  const auto& mem = system.GetMemory();
  const unsigned team = regs[4] & 255;
  if ((regs[3] & 255) == 0 || team >= drafts.size() || mem.Read_U32(SwapEntry) != 0x9421fe70)
    return;
  const unsigned from = mem.Read_U8(0x803cbccc + team);
  const unsigned to = mem.Read_U8(0x80336726 + team) - 1u;
  const bool batting = mem.Read_U8(0x80336732 + team) == 0;
  drafts[team].Swap(from, to, batting);
  std::fprintf(stderr, "Draft swap team=%u %u %u batting=%d\n", team, from, to, batting);
}

inline void Reserve(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  auto& mem = system.GetMemory();
  // GYQE01 rev 0 rounds r4 (far) and r31 (near) up to 32 before allocating the pool.
  if (!Models() || mem.Read_U32(SizePool) != 0x3804001f ||
      mem.Read_U32(SizePool + 4) != 0x389f001f || mem.Read_U32(0x80018740) != 0x48094891)
    return;
  auto& regs = system.GetPPCState().gpr;
  const auto sizes = Models()->sizes;
  regs[4] = std::max(regs[4], sizes.far_bytes);
  regs[31] = std::max(regs[31], sizes.near_bytes);
  std::fprintf(stderr, "NativeLeague allocation far=%u near=%u\n", regs[4], regs[31]);
}

inline void Apply(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  auto& mem = system.GetMemory();
  const u32 rec = system.GetPPCState().gpr[3];
  if (rec < 0x80000000 || rec > 0x817ffd80 || mem.Read_U32(ActorSetup) != 0x9421ffd0)
    return;

  const unsigned character = mem.Read_U8(rec + 0x252);
  const unsigned team = mem.Read_U8(rec + 0x256);
  const unsigned index = mem.Read_U8(rec + 0x257);
  const u32 body = mem.Read_U32(rec + 8);
  if (team >= drafts.size() || body < 0x80000000)
    return;
  const auto kit = drafts[team].Kit(index, character);
  if (kit == Unassigned)
    return;
  constexpr u32 animation = 0x8036e548;
  const ModelPool pool{mem.Read_U32(animation + 0x2c8c), mem.Read_U32(animation + 0x2d64),
                       {mem.Read_U32(animation + 0x2d40), mem.Read_U32(animation + 0x2d58)}};
  const auto capacity = pool.Capacity(body);
  const auto& originals = Models()->originals.at(character);
  for (size_t view = 0; view < originals.size(); ++view)
  {
    const auto& src = originals[view];
    const auto& model = Models()->kits[team][kit][view];
    if (src.size() > capacity || model.size() > capacity)
      continue;
    u8* target = mem.GetPointerForRange(body, capacity);
    if (target && std::equal(src.begin(), src.end(), target))
    {
      std::copy(model.begin(), model.end(), target);
      std::fprintf(stderr, "NativeLeague team=%u roster=%u kit=%u applied=%zu\n", team, index, kit,
                   model.size());
      return;
    }
  }
  std::fprintf(stderr, "NativeLeague team=%u roster=%u kit=%u unmatched capacity=%u\n", team, index, kit, capacity);
}
}  // namespace NativeAppearance
