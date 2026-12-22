# Changelog

## 0.2.12
- Career and My Team: leave the race after the start and load it again, and parc ferme is still there. Changed a locked row? You start from the pit lane again. Before, you started on the grid.

## 0.2.11
- The start lights wait for you at the pit exit again when the game takes your grid setup change late (for example after turning the addon on after qualifying). Before, the lights could go out while you were still driving down the pit lane.

## 0.2.10
- Turned the addon on after qualifying (career or Grand Prix)? The setup rows are no longer stuck grey in the race. The rows open, and the setup your car has then counts as your parc ferme setup: change a locked row and you start from the pit lane.

## 0.2.9
- Brazil, Austria and Monaco: the pit lane start now stops you at the pit exit lights, while the game still drives your car. Before, the car stopped further up the exit road after the game had handed it back to you, so it could fight you or get stuck.
- The pit exits built into the addon are always used now, so a wrong one learned on your PC can't take over.

## 0.2.8
- No more pit lane start left over from an earlier try at the same race. Loading a race again (a save, a game restart, Skip Formation Lap after a reload) now checks the setup you have: the qualifying setup = you start on the grid, a changed one = the pit lane.
- Once a race is under way, its parc ferme is over: a new Grand Prix at the same track starts clean.

## 0.2.7
- Restart Session in the race: changing a locked setup row after the restart now sends you to the pit lane too (before, it was missed and you started on the grid).
- Only your own car can get a pit lane start. Before, a pit lane start left over from an earlier race could land on an AI driver.

## 0.2.6
- Real pit exit launch: while you are held after lights out your clutch stays in, so you can sit in 1st on full power. When the pit exit opens the clutch drops and you launch out of the pit lane, like in real F1.
- No more creeping forward while you wait at the pit exit.

## 0.2.5
- Spa: the pit lane start now stops you at the pit exit and holds you through the start (before, you could leave the pit lane at lights out and lead the race).
- On tracks where the pit lane bends before the exit, the car stops at the exit line instead of just outside its garage.
- If a track falls back to the garage start, the start lights no longer wait for a car that never reaches the pit exit.

## 0.2.4
- Marked as not working with Manual Pit Lane: both take over your car in the pit lane, so the pit lane start broke with it on. The launcher now asks you to turn one of them off.

## 0.2.3
- No more disqualification for "parked for too long" while you wait at the pit exit. Once the pit exit opens you get the game's normal time to pull away.

## 0.2.2
- Works with the formation lap on: you do the formation lap with the field, then the pit lane start happens at the start lights (before, the pit lane start was skipped after a formation lap).

## 0.2.1
- After a red flag the race restarts from the grid for everyone, the pit lane starter too (before, you were sent to the pit lane again).

## 0.2.0
- Works with the F1 25 game update of 16 November 2026 (before, a pit lane start could leave the car stuck in its garage).
- New pit lane start: the game drives your car from the garage down the pit lane and it rolls gently to a stop at the pit exit.
- The start lights wait until you stand at the pit exit, so you watch the start from there.
- You stay held at the pit exit through the start; it opens a few seconds after the last car has passed.
- Your car keeps its gear on the way down the pit lane with the clutch out, so the engine drives it instead of revving on the limiter. The clutch prompt only shows once you stand at the line.
- On a track where the pit exit isn't known, the old garage start is used.
- One message when you break parc ferme (which rows you changed), instead of two.

## 0.1.3
- Tells Improved Car Setups (0.1.0 or newer) which setup rows are locked, so its setup screen can mark them.

## 0.1.2
- Cheaper memory checks with Swofty Launcher 1.9.30 or newer (fewer small hitches).

## 0.1.1
- Shows as tested on Steam in the launcher's Addon Browser, in the Utility category. Needs launcher 1.8.36 or newer.

## 0.1.0
- First release.
- The setup stays open after qualifying; changing a locked row means a pit lane start.
- Parc fermé starts when you first leave the pits in qualifying, and starts over when qualifying is restarted.
- A pit lane start begins in your garage: you drive out once the field has passed the pit exit.
- The pit lane start doesn't count as a pit stop.
- Parc fermé is kept if you quit the game between qualifying and the race, or quit the race and load it again.
- With Parc Fermé Rules off in the game's settings, the addon does nothing.
