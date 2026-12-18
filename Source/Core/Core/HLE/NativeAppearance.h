// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "Core/ConfigManager.h"
#include "Core/Core.h"
#include "Core/HW/Memmap.h"
#include "NativeDraft.h"
#include "NativePackage.h"
#include "Core/GeckoCodeConfig.h"
#include "Core/PowerPC/PowerPC.h"
#include "Core/System.h"

namespace NativeAppearance
{
constexpr u32 ActorSetup = 0x80017814;
constexpr u32 Selection = 0x800625a4;
constexpr u32 SortEntry = 0x80066e78;
constexpr u32 SwapEntry = 0x800471f4;

inline bool Prepare()
{
  draft.Reset();
  active = SConfig::GetInstance().GetGameID() == "GYQE01" && Models().has_value();
  if (active)
    std::fprintf(stderr, "NativeDK ready %s\n", Models()->fingerprint.c_str());
  return active;
}

inline void Confirm(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  const auto& regs = system.GetPPCState().gpr;
  const unsigned action = regs[4] & 255;
  if (regs[3] != 0)
    return;
  if (action == 10 || action == 11)
    draft.Reset();
  if (action != 15 && action != 16 && action != 19)
    return;
  Slots characters;
  for (unsigned i = 0; i < characters.size(); ++i)
    characters[i] = system.GetMemory().Read_U8(0x803c6726 + i);
  draft.Confirm(characters);
  std::fprintf(stderr, "Draft action=%u team=0", action);
  for (const auto id : characters)
    std::fprintf(stderr, " %u", id);
  std::fprintf(stderr, "\n");
}

inline void Sort(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  const auto& regs = system.GetPPCState().gpr;
  // The retail loop has matched the first unused source at r5. r22 points to the new row.
  const u32 offset = regs[22] - 0x80354720;
  if (offset >= 36 || offset % 4 || system.GetMemory().Read_U32(SortEntry) != 0x7c1b28ae)
    return;
  const unsigned roster = offset / 4;
  draft.Sort(roster, regs[5]);
  std::fprintf(stderr, "Draft sort source=%u roster=%u kit=%u\n", regs[5], roster, draft.Kit(roster));
}

inline void Swap(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  const auto& regs = system.GetPPCState().gpr;
  const auto& mem = system.GetMemory();
  if ((regs[3] & 255) == 0 || (regs[4] & 255) != 0 || mem.Read_U32(SwapEntry) != 0x9421fe70)
    return;
  const unsigned from = mem.Read_U8(0x803cbccc);
  const unsigned to = mem.Read_U8(0x80336726) - 1u;
  const bool batting = mem.Read_U8(0x80336732) == 0;
  draft.Swap(from, to, batting);
  std::fprintf(stderr, "Draft swap %u %u batting=%d\n", from, to, batting);
}

inline void Apply(const Core::CPUThreadGuard& guard)
{
  auto& system = guard.GetSystem();
  auto& mem = system.GetMemory();
  const u32 rec = system.GetPPCState().gpr[3];
  if (rec < 0x80000000 || rec > 0x817ffd80 || mem.Read_U32(ActorSetup) != 0x9421ffd0 ||
      mem.Read_U8(rec + 0x252) != 2)
    return;

  const u32 team = mem.Read_U8(rec + 0x256);
  const u32 index = mem.Read_U8(rec + 0x257);
  const u32 body = mem.Read_U32(rec + 8);
  std::fprintf(stderr, "NativeDK team=%u roster=%u body=%08x ", team, index, body);
  const auto kit = draft.Kit(index);
  if (team == 0 && kit < Numbers.size() && body >= 0x80000000)
  {
    for (const auto& v : Models()->variants)
    {
      if (body > 0x81800000 - v.original.size())
        continue;
      u8* target = mem.GetPointerForRange(body, v.original.size());
      if (target && std::equal(v.original.begin(), v.original.end(), target))
      {
        std::copy(v.kits[kit].begin(), v.kits[kit].end(), target);
        std::fprintf(stderr, "applied=%zu kit=%u\n", v.original.size(), kit);
        return;
      }
    }
  }
  std::fprintf(stderr, "unchanged\n");
}
}  // namespace NativeAppearance
