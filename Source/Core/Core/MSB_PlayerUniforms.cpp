// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Core/MSB_PlayerUniforms.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include <fmt/format.h>
#include <mbedtls/sha256.h>

#include "Common/FileSearch.h"
#include "Common/FileUtil.h"
#include "Common/Hash.h"
#include "Common/Logging/Log.h"
#include "Common/StringUtil.h"
#include "Common/Swap.h"
#include "Core/Config/GraphicsSettings.h"
#include "VideoCommon/HiresTextures.h"
#include "VideoCommon/OnScreenDisplay.h"

namespace MSBPlayerUniforms
{
namespace
{
constexpr char CODE_NAME[] = "Duplicate Character Textures (player uniforms)";

// VicklessFalcon's "Gecko Codes/Match/Duplicate Character Textures.c" with a marker table for the
// roster spots, compiled with CGecko. Update this when that file changes.
constexpr u32 DUPLICATE_TEXTURES_TEMPLATE[] = {
    0xC20C0770, 0x0000005E, 0x7C0802A6, 0x90010004, 0x9421FF00, 0xBC610008, 0x7C3E0B78, 0x48000021,
    0x554E4946, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x7FE802A6,
    0x48000019, 0xB8610008, 0x80010104, 0x38210100, 0x7C0803A6, 0x48000298, 0x80BE0008, 0x813E0000,
    0x80890004, 0xA0C50000, 0x70C3FFFF, 0x41820058, 0x7C661B78, 0x7CA92B78, 0x39000000, 0x7C6903A6,
    0x48000014, 0xB5090020, 0x39080001, 0x38C6FFFF, 0x42400034, 0x7D274B78, 0x81490004, 0x2C0A0000,
    0x4182000C, 0x7D4A2A14, 0x91490004, 0x81470008, 0x2C0A0000, 0x41A2FFD0, 0x7D4A2A14, 0x91470008,
    0x4BFFFFC4, 0x3C847FFF, 0x388487EC, 0x28040513, 0x4D810020, 0x60000000, 0x389F0000, 0x3D208036,
    0x6129F14C, 0x3940000D, 0x7D4903A6, 0x4800000C, 0x3929027C, 0x42400038, 0x7D284B78, 0x81490008,
    0x2C0A0000, 0x40A0FFEC, 0x814A0000, 0x7C0A2800, 0x40A2FFE0, 0x39400000, 0xA1290256, 0x2F890000,
    0x3CE08035, 0x60E73A90, 0x48000044, 0x4E800020, 0x7D290774, 0x4800004C, 0x89280259, 0x2C090001,
    0x40A20030, 0x89280254, 0x2C090009, 0x40820024, 0x2C0A0002, 0x4182001C, 0x7D275214, 0x89290101,
    0x71260080, 0x41A2FFCC, 0x394A0001, 0x41BEFFCC, 0x89480256, 0x2C0A0001, 0x4D810020, 0x89280257,
    0x2C090008, 0x4D810020, 0x88C80252, 0x1D0900A0, 0x1CEA05A0, 0x7D083A14, 0x3D088035, 0xA9083C04,
    0x7C064000, 0x4C820020, 0x89040008, 0x2C080000, 0x4082007C, 0x7D274B78, 0x39600000, 0x2C090000,
    0x408100DC, 0x3D808035, 0x618C3BE0, 0x1C0A05A0, 0x7D2903A6, 0x1D2800A0, 0x7D290214, 0x7D2C4A14,
    0xA9290024, 0x7CC94A78, 0x21290000, 0x7D6B0194, 0x39080001, 0x38E7FFFF, 0x4200FFDC, 0x2C0A0000,
    0x41820010, 0x2C0B0000, 0x418200A0, 0x396B0009, 0x2C0B0000, 0x4D820020, 0x2C030000, 0x4C810020,
    0x7CA72B78, 0x38C00000, 0x48000034, 0x1D4A0009, 0x7D445214, 0x7D2A4A14, 0x89690009, 0x4BFFFFD4,
    0x89280007, 0x7D2B4A14, 0x99280007, 0x38C60001, 0x38E70020, 0x7C033000, 0x4D820020, 0x81070004,
    0x2C080000, 0x41A2FFE8, 0x89240008, 0x2C090000, 0x41A2FFD0, 0x2C060000, 0x40A1FFC8, 0x7CA92B78,
    0x81490004, 0x7C085000, 0x41A2FFC4, 0x39290020, 0x7C093840, 0x4082FFEC, 0x4BFFFFA8, 0x2C0A0000,
    0x4D820020, 0x39600000, 0x39000000, 0x39400000, 0x3CE08035, 0x60E73BE0, 0x39200009, 0x7D2903A6,
    0x1D2A00A0, 0x7D274A14, 0xA9290024, 0x7CC94A78, 0x21290000, 0x7D080194, 0x394A0001, 0x4200FFE4,
    0x2C080000, 0x4082FF28, 0x4E800020, 0x4E800020, 0x60000000, 0x00000000,
};

// MARKER_TABLE in the code: u32 magic, u32 lineup, u8 active, u8 marker[18], u8 padding.
// The markers are player 1's batting order and then player 2's. 0 leaves the textures alone.
constexpr u32 TABLE_MAGIC = 0x554E4946;  // 'UNIF'
constexpr size_t TABLE_WORDS = 7;
// The code jumps over the table to its first instruction. No other code has both in a row.
constexpr u32 TABLE_BRANCH = 0x48000001 | (TABLE_WORDS * 4 + 4);
using Table = std::array<u32, TABLE_WORDS>;

// The lineup is only there to be compared: the same markers for other players would be another
// match.
Table MakeTable(const MatchUniforms& uniforms)
{
  std::array<u8, (TABLE_WORDS - 2) * sizeof(u32)> bytes{1};
  std::string lineup;
  size_t spot = 1;
  for (const bool is_away : {!uniforms.player1_is_home, uniforms.player1_is_home})
  {
    const MSBRoster::Roster& roster = is_away ? uniforms.away : uniforms.home;
    for (size_t i = 0; i < MSBRoster::PLAYERS_PER_ROSTER; i++, spot++)
    {
      const std::string uniform = GetUniform(roster, i, is_away);
      if (!uniform.empty())
        bytes[spot] = static_cast<u8>(spot);
      lineup += fmt::format("{}:{}\n", roster.players[i].char_id.value_or(0xFF), uniform);
    }
  }

  Table table{TABLE_MAGIC, Common::ComputeCRC32(lineup)};
  for (size_t i = 0; i < bytes.size(); i++)
    table[2 + i / 4] |= u32{bytes[i]} << (24 - 8 * (i % 4));
  return table;
}

bool HasUniforms(const MSBRoster::Roster& roster, bool is_away)
{
  for (size_t i = 0; i < MSBRoster::PLAYERS_PER_ROSTER; i++)
  {
    if (!GetUniform(roster, i, is_away).empty())
      return true;
  }
  return false;
}

bool HasUniforms(const MatchUniforms& uniforms)
{
  return HasUniforms(uniforms.away, true) || HasUniforms(uniforms.home, false);
}

// Finds the tables in the words of some codes. A player can have the original code too, and then
// its table isn't active.
std::vector<Table> FindTables(std::span<const u32> words)
{
  std::vector<Table> tables;
  for (size_t i = 1; i + TABLE_WORDS <= words.size(); i++)
  {
    if (words[i - 1] == TABLE_BRANCH && words[i] == TABLE_MAGIC)
      std::ranges::copy(words.subspan(i, TABLE_WORDS), tables.emplace_back().begin());
  }
  return tables;
}

MatchUniforms s_match;
bool s_match_was_loaded = false;

std::string GetUniformsFolder()
{
  return File::GetUserPath(D_LOAD_IDX) + "Uniforms/";
}

// Leaves out names that a roster couldn't have
std::vector<std::string> GetFolders(const std::string& parent)
{
  std::vector<std::string> names;
  if (!File::IsDirectory(parent))
    return names;
  for (const File::FSTEntry& entry : File::ScanDirectoryTree(parent, false).children)
  {
    if (entry.isDirectory && MSBRoster::IsPlainText(entry.virtualName))
      names.push_back(entry.virtualName);
  }
  std::ranges::sort(names);
  return names;
}

// Goes down one folder for each name. Rosters come from other people, so a name is only compared
// with the folders that are there, and never becomes a path itself.
std::optional<std::string> FindFolder(std::initializer_list<std::string> names)
{
  std::string path = GetUniformsFolder();
  for (const std::string& name : names)
  {
    const std::vector<std::string> folders = GetFolders(path);
    const auto folder = std::ranges::find(folders, name);
    if (folder == folders.end())
      return std::nullopt;
    path += *folder + '/';
  }
  return path;
}

std::optional<std::string> FindUniform(const std::string& texture_pack, u8 char_id,
                                       const std::string& uniform)
{
  return FindFolder({texture_pack, MSBRoster::GetCharacterNames().at(char_id), uniform});
}

// The pictures of a uniform: the name of the texture and the path
std::map<std::string, std::string> FindPictures(const std::string& folder)
{
  std::map<std::string, std::string> pictures;
  for (const std::string& path : Common::DoFileSearch({folder}, {".png", ".dds"}, true))
  {
    std::string name;
    SplitPath(path, nullptr, &name, nullptr);
    if (name.starts_with("tex1_"))
      pictures.try_emplace(name, path);
  }
  return pictures;
}

// Adds the pictures of a team to marked, and what's wrong with them to problems.
void FindTeamPictures(const MSBRoster::Roster& roster, bool is_away, u8 first_marker,
                      std::vector<MarkedTextures>* marked, std::vector<std::string>* problems)
{
  if (!HasUniforms(roster, is_away))
    return;

  const std::string& texture_pack = roster.texture_pack.name;
  const bool has_pack = FindFolder({texture_pack}).has_value();
  if (!has_pack)
  {
    problems->push_back(fmt::format(
        "The texture pack {} isn't installed, so {} has its normal textures.", texture_pack,
        MSBRoster::IsPlainText(roster.name) ? roster.name :
        is_away                             ? "Away" :
                                              "Home"));
  }

  bool is_complete = has_pack;
  for (size_t i = 0; i < MSBRoster::PLAYERS_PER_ROSTER; i++)
  {
    const std::string uniform = GetUniform(roster, i, is_away);
    const std::optional<u8> char_id = roster.players[i].char_id;
    if (uniform.empty() || !char_id)
      continue;

    // A marker without pictures is worth having too: it lets the normal texture packs work
    MarkedTextures& textures = marked->emplace_back();
    textures.marker = static_cast<u8>(first_marker + i);
    if (!has_pack)
      continue;
    if (const std::optional<std::string> folder = FindUniform(texture_pack, *char_id, uniform))
      textures.files = FindPictures(*folder);
    if (textures.files.empty())
    {
      problems->push_back(fmt::format("The texture pack {} has no {} for {}.", texture_pack,
                                      uniform, MSBRoster::GetCharacterNames().at(*char_id)));
      is_complete = false;
    }
  }

  if (is_complete && !roster.texture_pack.sha256.empty() &&
      roster.texture_pack.sha256 != GetChecksum(roster))
  {
    problems->push_back(fmt::format(
        "Your pictures in the texture pack {} aren't the ones that the roster was saved with.",
        texture_pack));
  }
}
}  // namespace

std::string GetUniform(const MSBRoster::Roster& roster, size_t player, bool is_away)
{
  // A uniform is only a name in a texture pack
  if (roster.texture_pack.name.empty())
    return {};
  const MSBRoster::Player& wearer = roster.players[player];
  return is_away && !wearer.away_uniform.empty() ? wearer.away_uniform : wearer.home_uniform;
}

std::optional<Gecko::GeckoCode> GenerateGeckoCode(const MatchUniforms& uniforms)
{
  if (!HasUniforms(uniforms))
    return std::nullopt;

  std::vector<u32> words(std::begin(DUPLICATE_TEXTURES_TEMPLATE),
                         std::end(DUPLICATE_TEXTURES_TEMPLATE));
  const auto table = std::ranges::adjacent_find(
      words, [](u32 first, u32 second) { return first == TABLE_BRANCH && second == TABLE_MAGIC; });
  if (table == words.end())
  {
    ERROR_LOG_FMT(COMMON, "Player uniforms: the gecko code has no marker table");
    return std::nullopt;
  }
  std::ranges::copy(MakeTable(uniforms), table + 1);

  Gecko::GeckoCode code;
  code.name = CODE_NAME;
  code.creator = "VicklessFalcon";
  code.enabled = true;
  code.built_in_code = true;
  for (size_t i = 0; i < words.size(); i += 2)
  {
    code.codes.push_back(
        {words[i], words[i + 1], fmt::format("{:08X} {:08X}", words[i], words[i + 1])});
  }
  return code;
}

bool IsUniformsCode(const Gecko::GeckoCode& code)
{
  return code.built_in_code && code.name == CODE_NAME;
}

bool HasSameMarkers(std::span<const Gecko::GeckoCode::Code> host_codes,
                    const MatchUniforms& uniforms)
{
  std::vector<u32> words;
  for (const Gecko::GeckoCode::Code& code : host_codes)
    words.insert(words.end(), {code.address, code.data});

  std::vector<Table> tables = FindTables(words);
  std::erase_if(tables, [](const Table& table) { return (table[2] >> 24) == 0; });
  if (!HasUniforms(uniforms))
    return tables.empty();
  return tables.size() == 1 && tables.front() == MakeTable(uniforms);
}

std::vector<std::string> GetTexturePacks()
{
  return GetFolders(GetUniformsFolder());
}

std::vector<std::string> GetUniforms(const std::string& texture_pack, u8 char_id)
{
  const auto folder = FindFolder({texture_pack, MSBRoster::GetCharacterNames().at(char_id)});
  return folder ? GetFolders(*folder) : std::vector<std::string>{};
}

std::string GetChecksum(const MSBRoster::Roster& roster)
{
  std::set<std::pair<u8, std::string>> uniforms;
  for (const MSBRoster::Player& player : roster.players)
  {
    for (const std::string& uniform : {player.home_uniform, player.away_uniform})
    {
      if (player.char_id && !uniform.empty())
        uniforms.emplace(*player.char_id, uniform);
    }
  }
  if (uniforms.empty())
    return {};

  mbedtls_sha256_context context;
  mbedtls_sha256_init(&context);
  mbedtls_sha256_starts_ret(&context, 0);
  // With the length first, so that it's clear where each one ends
  const auto add = [&context](const std::string& data) {
    const u64 size = Common::swap64(u64{data.size()});
    mbedtls_sha256_update_ret(&context, reinterpret_cast<const u8*>(&size), sizeof(size));
    mbedtls_sha256_update_ret(&context, reinterpret_cast<const u8*>(data.data()), data.size());
  };

  bool is_complete = true;
  for (const auto& [char_id, uniform] : uniforms)
  {
    const auto folder = FindUniform(roster.texture_pack.name, char_id, uniform);
    const auto pictures = folder ? FindPictures(*folder) : std::map<std::string, std::string>{};
    is_complete &= !pictures.empty();
    add(MSBRoster::GetCharacterNames().at(char_id));
    add(uniform);
    for (const auto& [name, path] : pictures)
    {
      std::string data;
      is_complete &= File::ReadFileToString(path, data);
      add(name);
      add(data);
    }
  }

  std::array<u8, 32> hash;
  mbedtls_sha256_finish_ret(&context, hash.data());
  mbedtls_sha256_free(&context);
  return is_complete ? Common::BytesToHexString(hash) : std::string{};
}

void StartMatch(const MatchUniforms& uniforms)
{
  s_match = HasUniforms(uniforms) ? uniforms : MatchUniforms{};
  s_match_was_loaded = false;

  std::vector<MarkedTextures> marked;
  std::vector<std::string> problems;
  if (HasUniforms(uniforms))
  {
    constexpr u8 PLAYER1 = 1;
    constexpr u8 PLAYER2 = PLAYER1 + MSBRoster::PLAYERS_PER_ROSTER;
    FindTeamPictures(uniforms.away, true, uniforms.player1_is_home ? PLAYER2 : PLAYER1, &marked,
                     &problems);
    FindTeamPictures(uniforms.home, false, uniforms.player1_is_home ? PLAYER1 : PLAYER2, &marked,
                     &problems);
    if (!Config::Get(Config::GFX_HIRES_TEXTURES))
      problems.push_back("The players' uniforms don't show, because Load Custom Textures is off.");
  }

  for (const MarkedTextures& textures : marked)
  {
    INFO_LOG_FMT(COMMON, "Player uniforms: marker {} has {} pictures", textures.marker,
                 textures.files.size());
  }
  for (const std::string& problem : problems)
  {
    WARN_LOG_FMT(COMMON, "Player uniforms: {}", problem);
    OSD::AddMessage(problem, OSD::Duration::VERY_LONG, OSD::Color::YELLOW);
  }
  HiresTexture::SetMarkedTextures(std::move(marked));
}

void Update(bool is_match_loaded)
{
  if (s_match_was_loaded && !is_match_loaded)
  {
    s_match = {};
    HiresTexture::RemoveMarkedPictures();
  }
  s_match_was_loaded = is_match_loaded;
}

const MatchUniforms& GetMatch()
{
  return s_match;
}
}  // namespace MSBPlayerUniforms
