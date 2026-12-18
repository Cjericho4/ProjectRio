// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <mbedtls/sha256.h>
#include "Common/CommonTypes.h"
#include "Common/Version.h"

namespace NativeAppearance
{
struct Variant
{
  std::vector<u8> original;
  std::array<std::vector<u8>, 3> kits;
};
struct Package
{
  std::array<Variant, 2> variants;
  std::string fingerprint;
};

inline std::optional<Package> LoadPackage()
{
  const char* path = std::getenv("RIO_NATIVE_DK");
  if (!path || !*path)
    return {};
  Package pkg;
  std::vector<u8> bytes;
  const std::string root = std::string(path) + "/";
  for (size_t i = 0; i < pkg.variants.size(); ++i)
  {
    auto& v = pkg.variants[i];
    const std::string ext = i ? ".near" : ".far";
    const size_t size = i ? 119736 : 60896;
    const auto load = [&](const std::string& name, std::vector<u8>& data) {
      std::ifstream in(root + name + ext, std::ios::binary | std::ios::ate);
      if (!in || in.tellg() != static_cast<std::streamoff>(size))
        return false;
      data.resize(size);
      in.seekg(0);
      if (!in.read(reinterpret_cast<char*>(data.data()), size))
        return false;
      bytes.insert(bytes.end(), data.begin(), data.end());
      return true;
    };
    if (!load("original", v.original))
      return {};
    for (size_t j = 0; j < v.kits.size(); ++j)
    {
      if (!load("0-" + std::to_string(j), v.kits[j]) ||
          !std::equal(v.original.begin(), v.original.begin() + 20, v.kits[j].begin()))
        return {};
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

inline const std::optional<Package>& Models()
{
  static const auto models = LoadPackage();
  return models;
}

inline std::string NetPlayVersion()
{
  const auto& pkg = Models();
  return Common::GetScmRevGitStr() + (pkg ? "/native-draft-1/" + pkg->fingerprint : "");
}
}  // namespace NativeAppearance
