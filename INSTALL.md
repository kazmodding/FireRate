# Installing FireRate

> **0.6.1 (2026-12-26):** works with BGS - Better Gun Sounds. BGS played one bang for a whole run of rounds when a gun fired on every frame; FireRate now makes it play one per round (`src/bgs.inc`, in memory only, BGS's file isn't changed). New slider **Better Gun Sounds Volume**, saved in BGS's own `.ini` (`src/bgsvol.inc`). Shots are now counted by the game's shooting flag: 0.6.0 counted ammo and missed some, so Measured read too low. The Shot Detection option is gone.
>
> **0.6.0 (2026-12-26):** the sliders now set the game's own time between shots in memory (`src/rates.inc`), for all 18 listed weapons, slower or faster than the game. The old trigger-holding limiter, the group defaults, Add Weapon in Hand and the memory, trace and sound tests are gone; anything below about them describes 0.5.3 (`src/old`). Offline tests: `test/`.

## What you need

- LarpCity with ViceHook in `Larp\mods`. Your setup already has this.
- Kerosene 0.10.0 or newer, if you want the in-game menu. You have 0.12.1. Without Kerosene, FireRate still
  works, and you change its settings in `FireRate.ini`.
- Nothing else. The `.asi` already contains everything it needs to run.

## Install

1. Close the game.
2. Run `build.cmd` in the `FireRate` folder. This updates `build\FireRate.asi` and `build\FireRate.ini`.
   You can skip this step if they're already up to date.
3. Copy both files into `Larp\mods\`. They go in the same folder as `Kerosene.asi` and `ViceHook.dll`, not in
   a subfolder.
4. Start the game with `series-x.cmd` or `series-s.cmd`.
5. Wait up to 30 seconds after the game loads, then open Kerosene with **F4** and go to
   **Addons > Fire Rate**.

## Check that it works

1. Hold an assault rifle. A box appears in the bottom right showing:
   - the weapon's hash and name
   - `target ... rpm` and `measured ... rpm`
   - how shots are being seen
2. Fire a long burst. **Measured** should settle close to **Target**.
3. Switch **Limiter** off in the menu and fire again. Measured now shows the game's own rate.

If something is wrong, open `Larp\mods\ViceHook.log` and look for lines starting with `[FireRate]` or
`addon firerate`:

| You see | What to do |
|---|---|
| No `[FireRate]` lines at all | The `.asi` isn't in `Larp\mods`, or the game was already running when you copied it. Restart the game |
| `native ... not found in this game: FireRate stops` | The game build is different. Send me that line |
| No *Fire Rate* under Addons | Look for `addon firerate` in the log, and check that Kerosene's Settings > Advanced > Addon Settings has it switched on |
| The box says `(not in the list)` | That weapon's hash isn't in `FireRate.ini` yet. Send me the hash |
| Measured stays at the game's rate even with Limiter on | In Advanced, switch **Firing Block Argument** and test again |

## Update

Close the game and copy only the new `FireRate.asi` into `Larp\mods`. Keep your `FireRate.ini`, since it holds
your rates.

## Uninstall

1. Close the game.
2. Delete `FireRate.asi` and `FireRate.ini` from `Larp\mods`.
3. If `Larp\mods\Kerosene\addons\firerate\` exists, delete it too. It only holds an empty folder that Kerosene
   may have made.

FireRate changes no game files or saves, so nothing else needs to be undone.
