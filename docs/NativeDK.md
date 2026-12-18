# Verify three native DK jerseys offline

Use a private profile and a local USA retail disc (GYQE01).
Build the model files with the native_dk example in Clone Maker at bf626b0.
Set RIO_NATIVE_DK to the absolute output directory for this process only.
Use trusted local files. The prototype loads complete models into game memory.
Keep the files private.

Use Fast Reset from HUD. Set team 0 slots 0, 1 and 2 to native character 2.
Assign unique fielding positions. Keep the captain in another slot.
Watch the first three batters. Check for 07, 42 and 99 in that order.
Check each raw HUD entry and event against its roster ID.
Remove RIO_NATIVE_DK from the environment to disable the experiment.

## Trace the model

See [LittleCoaks model setup](https://github.com/LittleCoaks/mssb-dtk/blob/2b2e7fd539e8d020a2c4cccef484146bbffbbad5/src/Unknown/model.c#L3498-L3585).
The hook runs at 0x80017814 before the game converts the model offsets to pointers.
Register r3 points to the actor record.
Read the model pointer at offset 8, character at 0x252, team at 0x256 and roster index at 0x257.
Match the full original buffer before replacing it with a fitted model of the same length.

Expect 119736 bytes for a close view and 60896 bytes for a distant view.
The game can reuse the close buffer across consecutive batters.
Check for separate buffers when three DKs take the field.
The hook writes only to the model buffer. It leaves roster and game statistics intact.

## Scope

The experiment uses fixed team and roster assignments. It does not track draft order.
Use an offline game. The hook stays disabled during NetPlay.
The test harness uses CPU play and Fast Reset. The fork changes only the model setup.
