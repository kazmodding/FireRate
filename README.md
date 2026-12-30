<div align="center">

![FIRE RATE: a character in a red cap fires a rifle beside an off-road car](docs/title.jpg)

# FireRate

**Set how fast each automatic weapon fires in GTA VI story mode.**

A ViceHook plugin with its own page in [Kerosene](https://kerosene.gg)'s menu · offline only

![Version](https://img.shields.io/badge/version-0.6.2-blue)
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

> **You need [BGS - Better Gun Sounds](https://github.com/Kepyyy/BGS-Better-Gun-Sounds) too.** The game's own full-auto sound keeps its
> original pace whatever rate you set, so the shots you hear wouldn't match the shots you fire. BGS plays its own sound for each shot
> instead, and FireRate keeps the two together.

## Features

- **A slider for each weapon:** 6 assault rifles, 8 SMGs, 2 LMGs and 2 automatic pistols, up to 1500 rpm. Set one to 0 to leave
  that weapon at the game's own rate.
- **Changes while you play:** move a slider and fire. Your rates are saved, and set again after you load a save.
- **On and off as you like:** one switch for everything, and one for each group of weapons.
- **A bang for every round:** at high rates and low frame rates, BGS by itself plays one bang for several rounds. FireRate makes it play
  one for each.
- **Better Gun Sounds Volume:** a slider for how loud BGS is.
- **Measured rate:** the menu shows the rate you set and the rate of your last burst. An on-screen box can show them too. It's off by
  default.
- **Frame Compensation:** the game only fires on whole frames, which slows guns down. This can make up for part of it. It's at 0% by
  default, as in the game.
- **No hotkeys**, so it can't clash with other mods' keys.

## Requirements

- GTA VI, Xbox Series build **1.0.2.1**, story mode
- **LarpCity with ViceHook** (tested on LarpCity 1.4.0 with ViceHook 0.33.0). Other layers are untested.
- **[BGS - Better Gun Sounds](https://github.com/Kepyyy/BGS-Better-Gun-Sounds) 1.1.0.** FireRate leaves BGS versions it doesn't
  recognise as they are.
- **[Kerosene](https://kerosene.gg) 0.10.0 or newer** for the menu page (tested on 0.14.5 and 0.15.0). Without Kerosene FireRate
  still works, and you set the rates in `FireRate.ini`.

## Install

1. Close the game.
2. Install BGS - Better Gun Sounds: copy what is in the `plugins` folder of its download into your `mods` folder, the one with
   `ViceHook.dll` in it.
3. Download the latest release of FireRate and copy what is in its `mods` folder, `FireRate.asi` and `FireRate.ini`, into the same `mods`
   folder. Don't put them in a subfolder. You can also [build it yourself](#build-from-source).
4. **Turn your headphones down.** BGS can be loud until you've set its volume.
5. Start the game, load your save and wait about 10 seconds.
6. Open Kerosene's menu with **F4** and go to **Addons > Fire Rate**. **Status** should say `ready (13 of 13 tables)`, and **Better Gun
   Sounds** on the **Advanced** page should say `a bang for every round`.
7. Set **Better Gun Sounds Volume**, take out a listed weapon, move its slider and fire a long burst. **Measured** shows the result.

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
| Better Gun Sounds Volume | 0 to 100%, saved in BGS's own settings file. Only there when BGS is installed |
| Assault Rifles, SMGs, LMGs, Automatic Pistols | A page for each group, with its own switch and a slider for each weapon |
| Weapon, Target, Measured | The weapon in your hand, the rate you set and the rate of your last burst |
| Status | Whether the game's fire rates were found in memory |
| Advanced | Better Gun Sounds: Every Round, Frame Compensation, and Log Shots |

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

## If something is wrong

Open `ViceHook.log` in your `mods` folder and look for the lines with `[FireRate]`.

| You see | What it means |
|---|---|
| No `[FireRate]` lines | `FireRate.asi` isn't in `mods`, or it was copied while the game was running. Restart the game |
| `native ... not found in this game: FireRate stops` | This game build isn't supported |
| Status says `the game's rates were not found` | This game build may be different, or another mod changed the same data |
| `(not in the list)` | FireRate has no rate for that weapon |
| Measured is below Target | Usually the frame rate, see above. You can also try **Frame Compensation** at 50% |
| The shots you hear don't match the shots you fire | BGS is missing or its version isn't known. **Better Gun Sounds** on the **Advanced** page says which |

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
- `src\bgs.inc` and `src\bgsvol.inc`: Better Gun Sounds
- `src\old\`: earlier versions
- `test\`: tests that run outside the game

## Credits

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and its contributors, for the menu.
- [BGS - Better Gun Sounds](https://github.com/Kepyyy/BGS-Better-Gun-Sounds) by Kepyyy, for the sound of every shot.
- ViceHook and LarpCity, which FireRate runs on.

## License

[GPL-3.0-or-later](LICENSE). Kerosene's addon header in `include\` keeps its own [MIT licence](include/LICENSE-kerosene_addon.txt).

A fan project, not affiliated with Rockstar Games or Take-Two Interactive.
