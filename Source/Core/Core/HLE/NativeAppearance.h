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
#include "Core/NetPlayProto.h"
#include "Core/PowerPC/PowerPC.h"
#include "Core/System.h"

namespace NativeAppearance
{
constexpr u32 ActorSetup = 0x80017814;
struct Variant
{
  std::vector<u8> original;
  std::array<std::vector<u8>, 3> kits;
};

inline std::array<Variant, 2> variants;

inline bool Load(const std::string& path, size_t size, std::vector<u8>& data)
{
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in || in.tellg() != static_cast<std::streamoff>(size))
    return false;
  data.resize(size);
  in.seekg(0);
  return bool(in.read(reinterpret_cast<char*>(data.data()), size));
}

inline bool Prepare()
{
  const char* path = std::getenv("RIO_NATIVE_DK");
  if (!path || SConfig::GetInstance().GetGameID() != "GYQE01" || NetPlay::IsNetPlayRunning())
    return false;

  for (size_t i = 0; i < variants.size(); ++i)
  {
    auto& v = variants[i];
    const std::string ext = i ? ".near" : ".far";
    const size_t size = i ? 119736 : 60896;
    const std::string root = std::string(path) + "/";
    if (!Load(root + "original" + ext, size, v.original))
      return false;
    for (size_t j = 0; j < v.kits.size(); ++j)
    {
      if (!Load(root + "0-" + std::to_string(j) + ext, size, v.kits[j]) ||
          !std::equal(v.original.begin(), v.original.begin() + 20, v.kits[j].begin()))
        return false;
    }
  }
  std::fprintf(stderr, "NativeDK ready\n");
  return true;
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
  if (team == 0 && index < 3 && body >= 0x80000000)
  {
    for (const auto& v : variants)
    {
      if (body > 0x81800000 - v.original.size())
        continue;
      u8* target = mem.GetPointerForRange(body, v.original.size());
      if (target && std::equal(v.original.begin(), v.original.end(), target))
      {
        std::copy(v.kits[index].begin(), v.kits[index].end(), target);
        std::fprintf(stderr, "applied=%zu\n", v.original.size());
        return;
      }
    }
  }
  std::fprintf(stderr, "unchanged\n");
}
}  // namespace NativeAppearance
