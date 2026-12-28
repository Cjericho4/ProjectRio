// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>

struct BootParameters;
struct WindowSystemInfo;

namespace BootManager
{
bool BootCore(std::unique_ptr<BootParameters> parameters, const WindowSystemInfo& wsi);

// Hashes a Mario Superstar Baseball disc, unless BootParameters::Disc::rio_game_hash is already set,
// and remembers whether it's an original copy. If it isn't and a game mode is on, shows an alert and
// returns false. BootCore calls this too, so calling it earlier is optional.
// A saved hash is only used when no game mode is on.
bool CheckRioGameIsAllowed(BootParameters* boot);

// Synchronise Dolphin's configuration with the SYSCONF (which may have changed during emulation),
// and restore settings that were overriden by per-game INIs or for some other reason.
void RestoreConfig();
}  // namespace BootManager
