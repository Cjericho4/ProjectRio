// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace MSBBroadcast
{
inline std::ostringstream JsonStream()
{
  std::ostringstream out;
  out.imbue(std::locale::classic());
  return out;
}

std::string StartingHudDigest(std::string_view bytes);
std::string Frame(std::string_view decoded, std::string_view digest, bool game_over = false);
bool Write(const std::string& path, std::string_view data);
void Publish(std::string_view data);

constexpr std::string_view Waiting = R"({"format":"rio-broadcast-v1","phase":"waiting"})";
constexpr std::string_view Disconnected = R"({"format":"rio-broadcast-v1","phase":"disconnected"})";
}  // namespace MSBBroadcast
