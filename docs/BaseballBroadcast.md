# Baseball broadcast feed

Use this local feed with the [Stream Helper fork](https://github.com/Cjericho4/ProjectRioStreamHelper/blob/codex/league-import/docs/clone-maker.md).
Run one Rio process per user folder.
Keep the HUD directory private. The decoded game can include player names.

## Start a game

1. Start baseball once to create `HudFiles/broadcast.hud.json`.
2. Select that file in Stream Helper. Prepare the matching Broadcast folder.
3. Put a copy of the original starting HUD in `HudFiles/hud.json`. Keep the original outside the Rio folder.
4. Use Fast Reset from HUD. Check the club names and numbers at the first pitch.
5. For a rematch, load a fresh copy of the same starting HUD. Check for a new game ID.

Rio replaces the working HUD during play. Do not compute the starting hash from a live file.
Check the game image separately. Two images can use identical starting HUDs and game slots.

## Read the feed

Watch the parent directory. Read the complete file after a rename.
Each update replaces one snapshot. A slow reader can miss an event.
Use the stat report for a full game history.
The feed does not change the two existing HUD formats or the NetPlay protocol.

| Field | Meaning |
| --- | --- |
| `format` | Require `rio-broadcast-v1`. |
| `phase` | Use `waiting`, `frame` or `disconnected`. |
| `hudSha256` | On a frame, read the lowercase SHA-256 of the exact bytes that Rio parsed for Fast Reset. An empty string means no verified starting HUD. |
| `gameOver` | On a frame, use the Boolean from the game. Accept only true or false. |
| `hud` | On a frame, read the decoded HUD object for that event. Preserve the punctuation of `GameID`. |

Rio writes `waiting` at baseball startup and at the start of a game.
Rio writes a frame with each decoded event. These frames have `gameOver: false`.
When the game confirms a normal end, Rio publishes the last play again with `gameOver: true`.
This includes tied games. Check this field before you discard a repeated event number.
Keep the game ID, starting hash and roster checks active on the final snapshot.
A reader can receive the final snapshot without the preceding live version of the play.
Older feeds omit this field. Score rules cannot identify every tied finish.
Rio writes `disconnected` on a quit, on an orderly stop or when the tracker detects a NetPlay desync.
A crash can leave the last snapshot on disk. A pause in play can also stop updates.
Clear the overlay at the desk if the process exits without a stop signal.

## Check the score after a play

Use the team totals and both inning arrays from the same frame.
Replace all four values when a new frame arrives.
The final frame can change the score and keep the same event number.
Do not add the RBI to the score.

For a walk-off, compare the final frame with both game reports.
Check the winning run in the home inning array.
Check the same values in `hud.json` and `decoded.hud.json`.
The totals at the top of each report include the last play.
Each entry in `Events` keeps the score at the start of that play.

| Frame | Event | Away | Home | Home ninth | Game over |
| --- | --- | ---: | ---: | ---: | --- |
| Before the pitch | `191a` | 1 | 1 | 1 | false |
| Live update before the score changes | `191b` | 1 | 1 | 1 | false |
| Confirmed finish | `191b` | 1 | 2 | 2 | true |

The live update can already include the winning run.
Accept the final frame in either case.

## Verify the writer

Use a configured CMake build with tests enabled.

```sh
cmake --build build --target MSBBroadcastTest MSBFielderTest NetPlayChecksumTest dolphin-emu
ctest --test-dir build/Source/UnitTests -R '^(MSBBroadcast|MSBFielder|NetPlayChecksum)Test$' --output-on-failure
```

Check the hash against the manifest before the first pitch.
Use the Stream Helper replay check to test the browser sources.
Repeat a private game on both computers before a public broadcast.
