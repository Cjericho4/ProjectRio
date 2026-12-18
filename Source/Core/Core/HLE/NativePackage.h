// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <mbedtls/sha256.h>
#include <picojson.h>

#include "Common/CommonTypes.h"
#include "Common/Version.h"
#include "NativeDraft.h"
#include "NativeModel.h"

namespace NativeAppearance
{
using Views = std::array<std::vector<u8>, 2>;
struct Package
{
  std::array<Club, 2> clubs;
  std::map<unsigned, Views> originals;
  std::array<std::array<Views, 9>, 2> kits;
  ModelSizes sizes;
  std::string fingerprint;
};

inline bool IsLeagueId(const std::string& id)
{
  if (id.size() != 36 || id[14] != '4' ||
      std::string_view("89ab").find(id[19]) == std::string_view::npos)
    return false;
  for (size_t i = 0; i < id.size(); ++i)
  {
    if (i == 8 || i == 13 || i == 18 || i == 23)
    {
      if (id[i] != '-')
        return false;
    }
    else if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f')))
      return false;
  }
  return true;
}

inline std::optional<Package> LoadPackage(const std::string& root)
{
  Package pkg;
  std::vector<u8> bytes;
  const auto load = [&](const std::string& name, std::vector<u8>& data, size_t limit) {
    std::ifstream in(root + "/" + name, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 20 || in.tellg() > static_cast<std::streamoff>(limit))
      return false;
    data.resize(static_cast<size_t>(in.tellg()));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()), data.size()))
      return false;
    for (unsigned shift = 0; shift < 32; shift += 8)
      bytes.push_back(static_cast<u8>(data.size() >> shift));
    bytes.insert(bytes.end(), data.begin(), data.end());
    return true;
  };
  std::vector<u8> json;
  if (!load("league.json", json, 65536))
    return {};
  picojson::value doc;
  const auto field = [](const picojson::value& obj, const char* key) {
    return obj.is<picojson::object>() && obj.get(key).is<std::string>() ?
               obj.get(key).get<std::string>() : std::string{};
  };
  if (!picojson::parse(doc, std::string(json.begin(), json.end())).empty() ||
      field(doc, "format") != "mssb-native-league-v1" || !doc.get("teams").is<picojson::array>())
    return {};
  const auto& teams = doc.get("teams").get<picojson::array>();
  if (teams.size() != pkg.clubs.size())
    return {};
  std::set<std::string> ids;
  for (size_t t = 0; t < teams.size(); ++t)
  {
    const auto& team = teams[t];
    const auto team_id = field(team, "teamId");
    const auto abbr = field(team, "abbreviation");
    if (!IsLeagueId(team_id) || !ids.insert(team_id).second || abbr.empty() ||
        !team.get("players").is<picojson::array>())
      return {};
    const auto& players = team.get("players").get<picojson::array>();
    if (players.size() != pkg.clubs[t].size())
      return {};
    for (size_t i = 0; i < players.size(); ++i)
    {
      const auto& p = players[i];
      const auto id = field(p, "playerId");
      const auto number = field(p, "number");
      const auto name = field(p, "displayName");
      if (!IsLeagueId(id) || !ids.insert(id).second || name.empty() || number.empty() ||
          number.size() > 3 || number.find_first_not_of("0123456789") != std::string::npos ||
          !p.get("sourceCharId").is<double>())
        return {};
      const double c = p.get("sourceCharId").get<double>();
      if (!(c >= 0 && c < 54 && c == std::floor(c)))
        return {};
      const unsigned character = static_cast<unsigned>(c);
      picojson::object meta;
      meta["LeaguePlayerID"] = picojson::value(id);
      meta["LeagueTeamID"] = picojson::value(team_id);
      meta["LeaguePlayerName"] = picojson::value(name);
      meta["LeagueClub"] = picojson::value(abbr);
      meta["LeagueCharID"] = picojson::value(c);
      meta["JerseyNumber"] = picojson::value(number);
      const auto encoded = picojson::value(meta).serialize();
      pkg.clubs[t][i] = {character, encoded.substr(1, encoded.size() - 2) + ",\n"};
      for (unsigned j = 0; j < 2; ++j)
      {
        const std::string ext = j ? ".near" : ".far";
        auto& src = pkg.originals[character][j];
        auto& kit = pkg.kits[t][i][j];
        if (src.empty() && !load("source-" + std::to_string(character) + ext, src, MaxSourceBytes))
          return {};
        if (!load(std::to_string(t) + "-" + std::to_string(i) + ext, kit,
                  src.size() + MaxGrowth) ||
            !CompatibleLayout(src, kit))
          return {};
        auto& size = j ? pkg.sizes.near_bytes : pkg.sizes.far_bytes;
        size = std::max(size, static_cast<u32>(kit.size()));
      }
    }
  }
  std::array<u8, 32> hash{};
  if (mbedtls_sha256_ret(bytes.data(), bytes.size(), hash.data(), 0))
    return {};
  constexpr char hex[] = "0123456789abcdef";
  for (const u8 byte : hash)
  {
    pkg.fingerprint += hex[byte >> 4];
    pkg.fingerprint += hex[byte & 15];
  }
  return pkg;
}

inline std::optional<Package>& SessionModels()
{
  static auto models = []() -> std::optional<Package> {
    const char* path = std::getenv("RIO_NATIVE_LEAGUE");
    if (!path || !*path)
      return {};
    auto package = LoadPackage(path);
    if (!package)
      std::fprintf(stderr, "Invalid native league package\n");
    return package;
  }();
  return models;
}

inline const std::optional<Package>& Models()
{
  return SessionModels();
}

inline std::string NetPlayVersion()
{
  const auto& pkg = Models();
  return Common::GetScmRevGitStr() + (pkg ? "/native-league-2/" + pkg->fingerprint : "");
}
}  // namespace NativeAppearance
