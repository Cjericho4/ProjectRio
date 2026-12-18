# Use a league roster in the Rio draft

Use the native league branches of Clone Maker, Rio and Project Rio Stream Helper.
Use a private exhibition game and a USA retail disc (GYQE01).
Keep the models and game reports private.

## Build the package

1. Open two saved league clubs in Clone Maker. Use nine players per club.
2. Assign one permanent ID and one number to each player. Keep leading zeros.
3. Select **Tournament mode → Build tournament matchup → Include native draft package**.
4. Use the original USA disc. Send the player file to both players. Send the Broadcast folder to Stream Helper.
5. On each computer, select **Matchup files → Play league game**. Build and verify the player file.
6. Select **Launch in Rio**. Choose the league fork on the first launch.
7. Check the fingerprint in the Rio window. Use the original disc for NetPlay.

Clone Maker passes the local directory in `--native-league` and the expected digest in `--native-sha256`.
Rio reads the local package before it starts a game. It rejects an incomplete request or a digest mismatch.
The launcher opens the Rio window. It does not join or host a game.
For a manual test, set `RIO_NATIVE_LEAGUE` to the absolute models directory before starting Rio.

The exporter uses sourceCharId for the native character. It ignores the clone slot.
It uses the order of the players in each club for the draft.
Use edited Studio textures for any of the 54 characters.
Apply the team artwork first. Apply the side and player overrides next.
Check that the edited textures change both the near and far models.
Without painted files, use the club colors and player number on a fitted character.
Reject a player with neither artwork nor a fitted pattern.
See the [Clone Maker guide](https://github.com/Cjericho4/mssb-modding/blob/codex/native-dk/tools/clonemaker/docs/matchup/native-dk.md) for the supported patterns.
The package contains a league.json file and the local model files.

## Play

1. Leave Fast Reset off for the interactive draft.
2. Use the same fork revision and package on both peers.
3. Check the NativeLeague ready digest on each peer.
4. Enable All Duplicate Characters. Sync codes for NetPlay.
5. Use controller one for the manifest home club. Use controller two for the away club.
6. Draft the characters in the matchup. For each character, select the players in manifest order.
7. Check the lineup. Exchange two batters. Change two defensive positions.
8. Start the game. Check LeaguePlayerID and JerseyNumber in both HUDs.

The captain screen can block a duplicate captain.
Select a temporary captain. Draft the intended captain on the teammate screen.
Select that field slot. Press Start to promote the player.
Replace the temporary captain. Check all nine characters before you continue.

A club stays with its controller if the game reverses the batting sides.
The club keeps its selected uniform. The HUD uses the game side.
A pick takes the first free player for its character. Undo releases that player.
A batch selection supplies slot order only.
An unmatched pick has no league identity. Stream Helper requires all 18 for league artwork.

Close Rio to end the draft session. For a manual launch, remove RIO_NATIVE_LEAGUE before you restart Rio.
Restart both clients after any package change. Use only trusted local packages.
The NetPlay digest covers the manifest and each length-prefixed model in load order.
It checks peer agreement. It does not authenticate the package author.

## Verify identity

Read hud.json for the numeric character ID. Read broadcast.hud.json for the name.
Match each LeaguePlayerID to the corresponding row in Character Game Stats.
Check each roster index against the client logs for both model sizes.

The selection hook reads two nine-byte rosters at 0x803c6726.
The automatic sort at 0x80066e78 maps the source in r5 to a row at r22.
Each team has nine four-byte rows at 0x80354720.
The swap at 0x800471f4 moves batting identities. A defensive swap changes positions only.

See [LittleCoaks model setup](https://github.com/LittleCoaks/mssb-dtk/blob/2b2e7fd539e8d020a2c4cccef484146bbffbbad5/src/Unknown/model.c#L3498-L3585).
The hook at 0x80017814 runs before the game converts model offsets to pointers.
Register r3 points to the actor record. Read the body at offset 8.
Read character, team and roster index at offsets 0x252, 0x256 and 0x257.
Replace a model only if its complete source buffer matches.
Run NativeDraftTest for selection, sorting, undo, reset and both swap modes.

Use a live draft. Fast Reset, save states and late joins have no pick history.
The local stats files carry the league identity. The public Rio service has no league identity mapping.


## Model pool

The native NetPlay protocol uses `native-league-2` and the package digest.
Use the same Rio revision and the same package on each peer.
The game sizes its pool from the largest models in the retail roster.
The hook at 0x80018714 raises the far and near maxima in r4 and r31 as necessary.
The game rounds the sizes to 32 bytes. It allocates nine far slots and four near slots.
It reserves one extra cache for each view. The game also releases the pool.

At actor setup, read the pool base and length from the game.
Check both strides and the slot start. Exclude both caches.
Check that the original model matches the bytes in the slot.
Copy the fitted data before the game converts its relative offsets to pointers.
Accept insertions before the layout and the skin section. Keep the effects offset consistent.
Reject a change over 16 KiB per model or growth that is not a multiple of 32 bytes.

Run `NativeDraftTest` with `MSSB_TEST_NATIVE_DIR` set to the models folder.
Set `MSSB_TEST_NATIVE_DIGEST` to the value shown in Clone Maker.
The test checks the package and a mismatched digest.
Check the Rio log for `NativeLeague allocation` and each `applied` entry.
Investigate each `unmatched` entry before play.
