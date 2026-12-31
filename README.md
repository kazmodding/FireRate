<div align="center">

![FIRE RATE: a character in a red cap fires a rifle beside an off-road car](docs/title.jpg)

# FireRate

**Set how fast each automatic weapon fires in GTA VI story mode.**

A ViceHook plugin with its own page in [Kerosene](https://kerosene.gg)'s menu · offline only

![Version](https://img.shields.io/badge/version-0.7.1-blue)
![Game](https://img.shields.io/badge/game-1.0.2.1-lightgrey)
![Kerosene](https://img.shields.io/badge/Kerosene-0.10.0%2B-orange)
![License](https://img.shields.io/badge/license-GPL--3.0-green)

</div>

---

## About

The game decides how fast every weapon fires. FireRate gives 18 automatic weapons a slider in rounds per minute, so you can match the
real gun, slow it down, or speed it up.

It changes the game's own time between shots, so the weapon really fires at the new pace. The change is made in memory only: no
game file or save is touched, and switching it off puts the game's rates back. Out of the box every weapon fires as it does in the
game, until you move its slider.

> **You need a gun sound mod too: [BGS - Better Gun Sounds](https://github.com/Kepyyy/BGS-Better-Gun-Sounds), or
> [Realistic Guns by Back2Back](https://github.com/FnafguyBE/realistic-guns-by-back2back).** The game's own full-auto sound
> keeps its original pace whatever rate you set, so the shots you hear wouldn't match the shots you fire. Both mods play their own sound
> for each shot instead. FireRate finds out which one you have. Use one of them, not both.

## Features

- **A slider for each weapon:** 6 assault rifles, 8 SMGs, 2 LMGs and 2 automatic pistols, up to 1500 rpm. Set one to 0 to leave
  that weapon at the game's own rate.
- **Changes while you play:** move a slider and fire. Your rates are saved, and set again after you load a save.
- **On and off as you like:** one switch for everything, and one for each group of weapons.
- **Finds your gun sound mod by itself:** it knows BGS and Realistic Guns, shows only the rows of the one you have, and tells you when
  both are on. It looks once, when Kerosene starts, and again when you reload the plugins.
- **A bang for every round:** at high rates and low frame rates, BGS by itself plays one bang for several rounds. FireRate makes it play
  one for each. Realistic Guns counts the rounds itself.
- **Only one gunshot at a time:** with Realistic Guns, the game's own gunshots are silenced, so you hear only the mod's. BGS does this by
  itself.
- **A volume slider** for the sound mod you have.
- **Measured rate:** the menu shows the rate you set and the rate of your last burst. An on-screen box can show them too. It's off by
  default.
- **Frame Compensation:** the game only fires on whole frames, which slows guns down. This can make up for part of it. It's at 0% by
  default, as in the game.
- **No hotkeys**, so it can't clash with other mods' keys.

## Requirements

- GTA VI, Xbox Series build **1.0.2.1**, story mode
- **LarpCity with ViceHook** (tested on LarpCity 1.4.0 with ViceHook 0.33.0). Other layers are untested.
- **One gun sound mod:**
  - **[BGS - Better Gun Sounds](https://github.com/Kepyyy/BGS-Better-Gun-Sounds) 1.1.0**, the one FireRate is tested with. FireRate
    leaves BGS versions it doesn't recognise as they are.
  - or **[Realistic Guns by Back2Back](https://github.com/FnafguyBE/realistic-guns-by-back2back) 11.25**, which needs
    [VISE](https://github.com/letilav0/VISE). New in 0.7.1 and tried in one session of play so far. The fastest guns (W-10, ES18, K17
    MCD, PD-90 and Heathen) are **not yet tested** with it.
- **[Kerosene](https://kerosene.gg) 0.10.0 or newer** for the menu page (tested on 0.14.5 and 0.15.0). Without Kerosene FireRate
  still works, and you set the rates in `FireRate.ini`.

## Install

1. Close the game.
2. Install BGS - Better Gun Sounds: copy what is in the `plugins` folder of its download into your `mods` folder, the one with
   `ViceHook.dll` in it. (Or install Realistic Guns the way its own page says.)
3. Download the latest release of FireRate and copy what is in its `mods` folder, `FireRate.asi` and `FireRate.ini`, into the same `mods`
   folder. Don't put them in a subfolder. You can also [build it yourself](#build-from-source).
4. **Turn your headphones down.** The sound mod can be loud until you've set its volume.
5. Start the game, load your save and wait about 10 seconds.
6. Open Kerosene's menu with **F4** and go to **Addons > Fire Rate**. **Status** should say `ready (13 of 13 tables)`, and **Gun Sound
   Mod** on the **Advanced** page should name your sound mod. With BGS, **Better Gun Sounds** below it says `a bang for every round`.
   With Realistic Guns, **Realistic Guns** there says `the game's own shots are silent` once you have drawn a gun.
7. Set the volume of the sound mod, take out a listed weapon, move its slider and fire a long burst. **Measured** shows the result.

**To update,** close the game and replace only `FireRate.asi`. Your rates are in `FireRate.ini`, so keep that file.

## Uninstall

1. Close the game.
2. Delete `FireRate.asi` and `FireRate.ini` from `mods`.

The game goes back to its own rates. BGS works without FireRate, and keeps the last volume you set: to change it, edit the `volume` line
in `BGS - Better Gun Sounds.ini`. To remove BGS too, delete the items named `BGS - Better Gun Sounds` from `mods`.

## The menu

**F4 > Addons > Fire Rate**

| Row | What it does |
|---|---|
| Change Fire Rates | The main switch. Off: the game's own rates |
| Overlay | The box in the bottom right with the target and measured rate: Off (the default), While Holding a Gun, or Always |
| Gun Sound Mods | Only there when BGS and Realistic Guns are both on: you would hear every shot twice, so keep one |
| Better Gun Sounds Volume | 0 to 100%, saved in BGS's own settings file. Only there with BGS |
| Realistic Guns Volume | The volume of its own menu, in steps of 10. It takes a moment to get there. Only there with Realistic Guns |
| Assault Rifles, SMGs, LMGs, Automatic Pistols | A page for each group, with its own switch and a slider for each weapon |
| Weapon, Target, Measured | The weapon in your hand, the rate you set and the rate of your last burst |
| Status | Whether the game's fire rates were found in memory |
| Advanced | The gun sound mod that was found, Better Gun Sounds: Every Round (with BGS), Realistic Guns: Mute the Game's Shots (with Realistic Guns), Frame Compensation, and Log Shots |

Changes work at once and are written to `FireRate.ini` a second later. Kerosene's **Turn Everything Off** also switches FireRate off,
for that session only.

## Weapons

The default is the game's own rate, to the nearest 25. The real guns are guesses for the game's fictional ones.

| Weapon | Based on | Default (rpm) |
|---|---|---:|
| **Assault rifles** | | |
| Duke 556 | M16 | 700 |
| Kozlov Hind | AK pattern | 600 |
| Kozlov KZ-59 | AK pattern | 600 |
| AdB FRA | FN rifle | 650 |
| Hillinger Heathen | | 900 |
| Vom Feuer VF-G1 | G36 pattern | 750 |
| **SMGs** | | |
| AdB PD-90 | P90 | 900 |
| Vom Feuer VF5 | MP5 | 800 |
| Vom Feuer VF5C | MP5K | 800 |
| BZI Vatra | | 950 |
| Wortham W-10 | | 1100 |
| Zhang Wu Type 9 | | 900 |
| Schlamm DW-9 | | 1000 |
| Deever Tech DSG | | 900 |
| **LMGs** | | |
| Goodwin LMG 6 | | 600 |
| AdB M350 | | 600 |
| **Automatic pistols** | | |
| Klose K17 MCD | Glock with an auto switch | 850 |
| Girardi ES18 | | 1200 |

In play, the Heathen and the ES18 fired in bursts of three, so their **Measured** rate includes the pauses and reads below **Target**. The
K17 MCD stayed near 700 rpm at about 22 fps, even with its slider at 1200.

## Good to know

- **Your frame rate limits the choice.** The game fires on whole frames, so the real rate is your frames per second x 60, divided by
  a whole number. By default you get the first one at or below the rate you set, as in the game. **Frame Compensation** at 50% gets you
  the nearest one instead, so some guns then fire faster:

  | Frame rate | Rates the game can really fire at |
  |---|---|
  | 60 fps | 1800, 1200, 900, 720, 600, 514, 450 rpm... |
  | 30 fps | 1800, 900, 600, 450, 360 rpm... |
  | 20 fps | 1200, 600, 400, 300 rpm... |

- **Other people are affected too.** The game keeps one rate for each class of weapon, so everyone's guns of that class fire at the
  rate you set.
- **Only the weapons above can be changed.** Any other gun keeps the game's rate.
- **Realistic Guns skips a round that comes less than 45 ms after the last one,** and FireRate can't change that. With **Frame
  Compensation** at 0%, the default, no round comes that soon up to about 1300 rpm. With it at 50% and 21 to 27 fps, guns set above
  about 825 rpm lose some of their bangs. (Worked out from both mods' rules, not yet heard in the game.) `ViceHook.log` says after each
  burst how many rounds were that close together.
- **With Realistic Guns, explosions, launchers and guns on vehicles can be heard twice.** FireRate only silences gunshots. The mod brings
  silent game files for the rest, which need the Runtime VFS part of VISE.
- **The End key** switches BGS off and on, and opens the menu of Realistic Guns.

## If something is wrong

Open `ViceHook.log` in your `mods` folder and look for the lines with `[FireRate]`.

| You see | What it means |
|---|---|
| No `[FireRate]` lines | `FireRate.asi` isn't in `mods`, or it was copied while the game was running. Restart the game |
| `native ... not found in this game: FireRate stops` | This game build isn't supported |
| Status says `the game's rates were not found` | This game build may be different, or another mod changed the same data |
| `(not in the list)` | FireRate has no rate for that weapon |
| Measured is below Target | Usually the frame rate, see above. You can also try **Frame Compensation** at 50% |
| The shots you hear don't match the shots you fire | The sound mod is missing, or the BGS version isn't known. The **Advanced** page says which |
| Two bangs for every shot | BGS and Realistic Guns are both on: remove one of them. Or **Mute the Game's Shots** is off, see the **Advanced** page |
| Realistic Guns can't be heard | Its volume may be low, or the game's own shots cover it: see **Realistic Guns** on the **Advanced** page |

## Build from source

Windows, with Visual Studio Build Tools 2022 (*Desktop development with C++*). Run:

```
build.cmd
```

It writes `FireRate.asi` and `FireRate.ini` to `build\`. Nothing else is needed: Kerosene's addon header is in `include\`, and
ViceHook's functions are looked up when the game starts. `build.cmd` can also use MinGW-w64, but that hasn't been tried with this
version.

- `src\FireRate.cpp`: settings, menu and overlay
- `src\rates.inc`: finds and changes the game's time between shots
- `src\soundmod.inc`: which gun sound mod is on, and its menu rows
- `src\bgs.inc` and `src\bgsvol.inc`: Better Gun Sounds
- `src\rguns.inc`: Realistic Guns
- `src\gameshots.inc`: silences the game's own gunshots under Realistic Guns
- `src\files.inc`: reading and replacing small text files
- `src\old\`: earlier versions
- `test\`: tests that run outside the game

## Credits

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and its contributors, for the menu.
- [BGS - Better Gun Sounds](https://github.com/Kepyyy/BGS-Better-Gun-Sounds) by Kepyyy, for the sound of every shot, and for the way it tells
  the game's gunshots from other sounds, which `src\gameshots.inc` uses too.
- [Realistic Guns by Back2Back](https://github.com/FnafguyBE/realistic-guns-by-back2back), the other sound mod it knows. Nothing of it is included or changed.
- ViceHook and LarpCity, which FireRate runs on.

## License

[GPL-3.0-or-later](LICENSE). Kerosene's addon header in `include\` keeps its own [MIT licence](include/LICENSE-kerosene_addon.txt),
and so does the part taken from BGS - Better Gun Sounds ([MIT licence](LICENSE-BGS.txt)).

A fan project, not affiliated with Rockstar Games or Take-Two Interactive.
