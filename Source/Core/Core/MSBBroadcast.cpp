// SPDX-License-Identifier: GPL-2.0-or-later

#include "Core/MSBBroadcast.h"

#include <array>
#include <fmt/format.h>
#include <mbedtls/sha256.h>

#include "Common/CommonPaths.h"
#include "Common/FileUtil.h"
#include "Common/IOFile.h"
#include "Common/Logging/Log.h"

namespace MSBBroadcast
{
std::string StartingHudDigest(std::string_view bytes)
{
  std::array<u8, 32> hash;
  if (mbedtls_sha256_ret(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), hash.data(), 0))
    return {};
  std::string digest;
  for (u8 byte : hash)
    digest += fmt::format("{:02x}", byte);
  return digest;
}

std::string Frame(std::string_view decoded, std::string_view digest, bool game_over)
{
  return fmt::format(
      R"({{"format":"rio-broadcast-v1","phase":"frame","gameOver":{},"hudSha256":"{}","hud":{}}})",
      game_over, digest, decoded);
}

bool Write(const std::string& path, std::string_view data)
{
  const auto temporary = File::GetTempFilenameForAtomicWrite(path);
  File::IOFile file(temporary, "wb");
  if (!file)
    return false;
  const bool written = file.WriteString(data);
  if (file.Close() && written && File::Rename(temporary, path))
    return true;
  File::Delete(temporary);
  return false;
}

void Publish(std::string_view data)
{
  if (!Write(File::GetUserPath(D_HUDFILES_IDX) + "broadcast.hud.json", data))
    ERROR_LOG_FMT(COMMON, "Could not publish the baseball broadcast feed");
}
}  // namespace MSBBroadcast
