# Test native DK draft order

Use a private match. Use the USA retail disc (GYQE01).
Use the Clone Maker native_dk example at bf626b0 to build both sizes of each model.
Keep the files private. Use only trusted files.

## Start a match

1. Set RIO_NATIVE_DK to the absolute model directory before you start Rio.
2. Start both clients from the same fork revision. Check the NativeDK ready line in each log.
3. Compare the SHA-256 values. NetPlay checks the package and protocol during connection.
4. Enable All Duplicate Characters. Sync codes for NetPlay.
5. Start Exhibition Game. Select a non-DK captain for team 0.
6. Pick DK three times. Select the first DK in a later field slot than the second DK.
7. Complete both teams. Record the Draft sort lines.
8. Swap two DKs in the batting order. Move all three to the first three rows.
9. Exchange two defensive positions. Start the game.
10. Compare both HUD files after each plate appearance. Use the same event number.

Remove RIO_NATIVE_DK and restart Rio to disable the hook.
Restart both clients after you replace models.

## Check identity

The first three available kits are 07, 42 and 99. A pick uses the first free kit.
An undo releases that kit. Other picks keep their kits.
Read the pick index from the game sort at 0x80066e78.
Use the destination row as the roster index.
The batting order swap at 0x800471f4 exchanges the two identities.
A defensive swap changes positions only.

Read hud.json for the numeric character ID. Expect 2 for all three DKs.
Read broadcast.hud.json for the decoded character name. Expect DK.
Match each LeaguePlayerID and JerseyNumber to the same row in Character Game Stats.
Use the team port to identify the correct side. Team 0 can play at home or away.
Check that the other team has no native bindings.
Compare both model loads for each roster index. Kit indices 0, 1 and 2 mean 07, 42 and 99.

## Trace the model

See [LittleCoaks model setup](https://github.com/LittleCoaks/mssb-dtk/blob/2b2e7fd539e8d020a2c4cccef484146bbffbbad5/src/Unknown/model.c#L3498-L3585).
The hook runs at 0x80017814 before the game converts the model offsets to pointers.
Register r3 points to the actor record.
Read the model pointer at offset 8, character at 0x252, team at 0x256 and roster index at 0x257.
Match the original buffer before you copy a fitted model of the same length.
Expect 119736 bytes for a close view and 60896 bytes for a distant view.
The game can reuse a close buffer across consecutive batters.

## Limits

Use the interactive draft. Fast Reset skips the pick history.
A batch selection supplies slot order only.
This prototype binds three DKs on team 0. It uses local player IDs.
It does not create league accounts or change the Rio stats service.
Save states and late joins have no draft history.
Run NativeDraftTest for selection, undo, sort, swap, reset and identity checks.
