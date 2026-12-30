// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Common/CommonTypes.h"
#include "Core/GeckoCode.h"
#include "Core/MSB_Roster.h"

// Custom textures that belong to a player on a roster instead of to a character.
//
// Every copy of a character uses the same textures in the game, and different characters share some
// of theirs. So when a match has uniforms, Rio adds a version of the Duplicate Character Textures
// code that marks the textures of each player with a uniform. The marker comes from the player's
// place on the roster.
//
// The pictures are plain texture files in Load/Uniforms/<texture pack>/<character>/<uniform>/, for
// example "Load/Uniforms/Jerseys/DK/Stripes/tex1_128x128_0123456789abcdef_14.png". They're named
// like any custom texture for the unchanged game, and the characters as in MSBRoster. Everyone
// needs their own copy. Without it, the players have their normal textures.
namespace MSBPlayerUniforms
{
// The two teams of a match. Batting order is also the order of the rosters in the game, because
// Boot To Match builds them that way.
struct MatchUniforms
{
  MSBRoster::Roster away;
  MSBRoster::Roster home;
  bool player1_is_home = false;
};

// The uniform that a player wears in a match, or an empty string.
std::string GetUniform(const MSBRoster::Roster& roster, size_t player, bool is_away);

// The code for a match, or nullopt if nobody has a uniform. It only depends on the lineups, so it's
// the same for everyone in a netplay match, whether they have the pictures or not.
std::optional<Gecko::GeckoCode> GenerateGeckoCode(const MatchUniforms& uniforms);
bool IsUniformsCode(const Gecko::GeckoCode& code);
// For netplay: whether the host's codes mark the same players as this client would.
bool HasSameMarkers(std::span<const Gecko::GeckoCode::Code> host_codes,
                    const MatchUniforms& uniforms);

// The folders on this computer
std::vector<std::string> GetTexturePacks();
std::vector<std::string> GetUniforms(const std::string& texture_pack, u8 char_id);
// The SHA-256 of all pictures that a roster uses, or an empty string if one of its uniforms is
// missing.
std::string GetChecksum(const MSBRoster::Roster& roster);

// When a game boots. Finds the pictures, and tells the player about the ones that are missing.
void StartMatch(const MatchUniforms& uniforms);
// After each frame. The uniforms end when the game goes from the match back to its menus, where the
// next one can have other players in the same places.
void Update(bool is_match_loaded);
// Without any uniforms when there's no match
const MatchUniforms& GetMatch();
}  // namespace MSBPlayerUniforms
