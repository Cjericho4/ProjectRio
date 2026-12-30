// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include "Common/CommonTypes.h"
#include "Core/GeckoCode.h"
#include "Core/MSB_Roster.h"

// Custom textures that belong to a player on a roster instead of to a character.
//
// Every copy of a character uses the same textures in the game, and different characters share some
// of theirs. So when a match has uniforms, Rio adds a version of the Duplicate Character Textures
// code that marks the textures of each player with a uniform. The marker comes from the player's
// place on the roster.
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
}  // namespace MSBPlayerUniforms
