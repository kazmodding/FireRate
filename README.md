# FireRate 0.6.1

> **0.6.1 (2026-12-26):** works with BGS - Better Gun Sounds. BGS played one bang for a whole run of rounds when a gun fired on every frame; FireRate now makes it play one per round (`src/bgs.inc`, in memory only, BGS's file isn't changed). New slider **Better Gun Sounds Volume**, saved in BGS's own `.ini` (`src/bgsvol.inc`). Shots are now counted by the game's shooting flag: 0.6.0 counted ammo and missed some, so Measured read too low. The Shot Detection option is gone.
>
> **0.6.0 (2026-12-26):** the sliders now set the game's own time between shots in memory (`src/rates.inc`), for all 18 listed weapons, slower or faster than the game. The old trigger-holding limiter, the group defaults, Add Weapon in Hand and the memory, trace and sound tests are gone; anything below about them describes 0.5.3 (`src/old`). Offline tests: `test/`.

A ViceHook plugin for GTA VI under LarpCity. It brings automatic weapons down to realistic rates of fire.
Each weapon gets its own rounds-per-minute value. Assault rifles, SMGs, LMGs and automatic pistols each
have their own group, and you can switch each group on or off.

You adjust it in Kerosene's menu, under **F4 > Addons > Fire Rate**. Settings are saved in `FireRate.ini`.
FireRate has no hotkeys.

## How it works

Each frame the plugin checks which weapon you hold. If that weapon has a rate set and its group is on,
after every shot it holds the trigger back (`DISABLE_PLAYER_FIRING`) until `60000 / rpm` milliseconds
have passed. It doesn't patch memory or change any game files.

- It can only make a weapon slower than the game's own rate, never faster.
- The timing is rounded to frames. At 60 fps a frame is about 16.7 ms and a 600 rpm shot interval is
  100 ms. Frame Compensation keeps the rounding from slowing weapons more than you asked.
- It works only for you, the player. NPCs keep the game's rates.
- The limiter runs on its own through ViceHook. Without Kerosene it still works, and you set it in
  `FireRate.ini` instead (with the game closed).

## The Kerosene menu (F4 > Addons > Fire Rate)

| Row | What it does |
|---|---|
| Limiter | Master switch |
| Overlay | The box in the bottom right: Off, While Holding a Gun, or Always |
| Assault Rifles, SMGs, LMGs, Automatic Pistols | One page per group: **Limit This Group**, **Default for Unlisted** (the rate for a weapon the game puts in this group that has no row of its own), then one row per weapon, 0 to 1500 rpm in steps of 25 (0 leaves that weapon at the game's own rate). Each row's description names the real gun it's based on and its hash |
| Weapon / Target / Measured | The weapon in your hand, the rate it's held to (its own row, or its group's default), and the rate of your last burst |
| Add Weapon in Hand | Gives the weapon you hold a row of its own in its group, starting at the group's default |
| Advanced | Shot Detection, Frame Compensation, Firing Block Argument, Log Shots |

Changes take effect immediately. They're written to `FireRate.ini` when you close the menu, or a second
after your last change. Kerosene's *Settings > Turn Everything Off* switches the limiter off for the
current session only; your saved setting doesn't change.

## Requirements

- LarpCity with ViceHook 0.3.x or newer in `Larp\mods`. Your setup already has this.
- Game build 1794606036 (Xbox Series 1.0.2.1). On any other build FireRate stops and writes the reason to
  `ViceHook.log`.
- Kerosene 0.10.0 or newer for the menu page. You have 0.12.1. FireRate also works without Kerosene.
- To build it: Visual Studio Build Tools (the C++ workload) or MinGW-w64 `g++`. Players need nothing extra:
  the C runtime is built into the `.asi`.

## Build

Run `build.cmd`. It writes `build\FireRate.asi` and `build\FireRate.ini`. It needs only
`include\kerosene_addon.h` (Kerosene's add-on header, MIT licence beside it). It doesn't need `ViceHook.lib`:
the plugin looks up ViceHook's functions when the game starts.

## Install

1. Close the game.
2. Copy `build\FireRate.asi` and `build\FireRate.ini` into `Larp\mods\`, next to `Kerosene.asi` and
   `ViceHook.dll`.
3. Start the game (or press Insert in game to reload plugins). Kerosene finds add-ons within 30 seconds of starting. Open F4 > Addons > Fire Rate.
4. To check it loaded, look in `Larp\mods\ViceHook.log` for lines starting with `[FireRate]` and
   `addon firerate`.

When you update FireRate, copy only the new `FireRate.asi`. Keep your `FireRate.ini`, since it holds your
rates.

## Uninstall

1. Close the game.
2. Delete `FireRate.asi` and `FireRate.ini` from `Larp\mods\`.
3. If Kerosene made an empty `mods\Kerosene\addons\firerate\` folder, you can delete it too. FireRate keeps
   nothing there.

## The Insert key

Insert is ViceHook's own "reload every plugin" key, not FireRate's. FireRate adds no keys of its own.

## Compatibility

- **LarpCity:** FireRate has no keys, so it can't clash with LarpCity's F2 and F5-F10, Kerosene's F4 or
  ViceHook's backtick and Insert.
- **Kerosene and HeavyWeight:** neither touches fire rate. If Kerosene's infinite-ammo option is on, the ammo
  count stops dropping, and FireRate falls back to the game's "is shooting" flag to see shots.

## Tuning

1. Hold a gun. The overlay shows its hash, target and measured rate. The menu shows the same under
   Weapon in Hand.
2. If it says "not in the list", the weapon still gets its group's default when it's an assault rifle, SMG
   or machine gun. To set its own rate, use **Add Weapon in Hand** in the menu.
3. To measure the game's own rate, switch Limiter off and fire a burst.

## Not tested yet

These are the first things to check in game:

- Whether the weapon hash the game reports matches the hashes in `Kerosene\weapons.txt`. The overlay
  shows it.
- Whether `DISABLE_PLAYER_FIRING` really holds the trigger back. If Measured never drops below the game's
  rate, switch Firing Block Argument.
- Whether the ammo count drops on each shot. The overlay's "shot detect" line shows this.

## Weapon hashes

The game reports the brand-and-model hash of the weapon in your hand. That's the "Duke 556" line in
`Kerosene\weapons.txt` (`0x298D4E30`), not "Duke 556 Assault Rifle" (`0x54BE4720`). A line in `FireRate.ini`
can hold several hashes, as `0xA/0xB = rpm`. The first is the weapon and the rest are aliases. Each time
you draw a gun, `ViceHook.log` gets a `[FireRate] holding 0x...` line with its hash, name, game group and
target rate.
