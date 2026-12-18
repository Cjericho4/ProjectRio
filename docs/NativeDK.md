# Use a league roster in the Rio draft

Use the native league branches of Clone Maker, Rio and Project Rio Stream Helper.
Use a private exhibition game and a USA retail disc (GYQE01).
Keep the models and game reports private.

## Build the package

1. In Clone Maker, export a league matchup with nine players on each team.
2. Assign a permanent player ID and a number to each player. Keep leading zeros.
3. From the Clone Maker core directory, run the command below.
4. Use a new output directory. Keep the Broadcast folder for Stream Helper.

```sh
cargo run --locked --bin mssb-clone -- native-league retail.iso Broadcast/matchup.mssb.json models
```

The exporter uses sourceCharId for the native character. It ignores the clone slot.
It uses the order of the players in each club for the draft.
It builds both views of each jersey from the club colors and the player number.
It rejects a character without a fitted pattern.
The package contains a league.json file and the local model files.

## Play

1. Set RIO_NATIVE_LEAGUE to the absolute models directory before you start Rio.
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

Remove RIO_NATIVE_LEAGUE and restart Rio to disable this feature.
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
