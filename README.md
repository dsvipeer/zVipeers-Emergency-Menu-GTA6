<div align="center">

# zVipeer's Emergency Menu

**Every police, sheriff, fire, ambulance and rescue vehicle of GTA VI, sorted by department and labelled.**

![A Belville Police Buffalo from the menu](images/cover.jpg)

</div>

293 setups of 50 vehicles for 43 services. Pick a department, pick a vehicle, press Enter. It arrives with that department's livery, lettering, light bar and equipment.

<div align="center">

![Spawning a Vice City Police Stanier and a Vice Beach Police Bison](images/preview.gif)

[Full preview video](https://github.com/dsvipeer/zVipeers-Emergency-Menu-GTA6/releases/download/v1.0/preview.mp4) (one minute, no sound)

![The menu](images/department.png)

### Police equipment, new in 1.1

![Changing the plate readers, antennas and searchlight of a Vice City Police Buffalo](images/equipment.gif)

[Full equipment video](https://github.com/dsvipeer/zVipeers-Emergency-Menu-GTA6/releases/download/v1.1/equipment.mp4) (half a minute, no sound)

![Plate readers on the roof and at the rear](images/equipment.jpg)

</div>

## What it does

- **By department:** police, sheriff, state and federal, fire, ambulance, coast and parks, military, private security
- **By vehicle:** the same list the other way round
- **Unmarked cars** in the colours the game gives them
- **Favourites** and the last 20 you spawned
- **Earlier vehicles:** keep them, replace the last one, or remove them all, with a limit you choose
- **The vehicle you sit in:** replace it on the spot with you inside, or leave it there
- **Where:** in front, beside, behind or on the nearest road, with extra distance and direction. Boats go to water, helicopters can start in the air
- **How:** get in, keep your speed, engine, emergency lights, siren sound, clean, full tank, yours, no key needed, invincible, tyres that cannot burst
- **My vehicle:** repair, wash, put upright, fill up, lights, siren sound, engine, invincible, unlock, remove the tracker, bring the last one, delete one or all
- **Equipment:** in My vehicle, choose plate readers, antennas, searchlight, dash camera and the gun rack in the trunk. See [the list](#equipment) for the vehicles
- **Emergency lights:** police vehicles flash with their light bar or hidden lights. Vehicles the game gives no such lights flash their head and tail lights; most helicopters, the police bicycle, the jet ski and the box trailer have nothing that can flash.

## You need

- GTA VI, build 1794606036. On another build the mod stays off.
- A launcher that loads DLL mods from a `mods` folder

Everything else is in the download, ScriptHook VI (`shvi_core.dll`) included. Single player only.

## Install

**[Download the latest version](https://github.com/dsvipeer/zVipeers-Emergency-Menu-GTA6/releases/latest)** and unzip it. Your **mods folder** is the one your launcher loads DLL mods from. Your **game folder** is the one with `game_scarlett_master.exe` in it.

1. Close the game and the launcher.
2. Copy the three files from `1 - MODS FOLDER` into your mods folder.
3. In your mods folder, open `shvi-game-dir.txt` with Notepad, replace the line with the path of your game folder, for example `D:\Games\GTA VI\game`, and save.
4. Copy the `shvi` folder from `2 - GAME FOLDER` into your game folder.
5. Start the game and load your story save. Once you can walk around, press **Pause**.

You should end up with this:

```
mods folder\EmergencyMenu.dll
mods folder\shvi_core.dll
mods folder\shvi-game-dir.txt
game folder\shvi\natives\1794606036.json
```

**Already using Chiev VI?** Keep your own `shvi_core.dll` and `shvi-game-dir.txt`. Copy `EmergencyMenu.dll` and the `shvi` folder, and let Windows replace `1794606036.json`: the one Chiev VI installs lacks most of the calls this mod uses.

No Pause key on your keyboard? Close the game, open `EmergencyMenu.ini` next to the DLL (make it if it is not there) and write `menu_key = ` with the Windows number of another key, for example `menu_key = 145` for Scroll Lock. You can also change it in the menu, on the Menu page.

## Keys

| Key | What it does |
|---|---|
| **Pause** | Opens and closes the menu |
| **Up / Down** | Move |
| **Left / Right** | Change a value or colour, or jump to the next heading |
| **Enter** | Spawn, open or switch |
| **Space** | Add to favourites or take off |
| **Backspace** | Back |
| **Tab** | Mouse on or off |

## Departments

| Kind | Service | Vehicles | Setups |
|---|---|---|---|
| Police | Vice City Police | 8 | 39 |
| Police | Vice Beach Police | 10 | 11 |
| Police | Vice-Dale Police | 16 | 30 |
| Police | Capri Police | 9 | 9 |
| Police | Hamlet Police | 3 | 5 |
| Police | Belville Police | 5 | 5 |
| Police | Key Lento Police | 3 | 9 |
| Police | Port Gellhorn Police | 4 | 7 |
| Police | Watson Bay Police | 4 | 5 |
| Police | Waning Sands Police | 1 | 1 |
| Police | Ambrosia Police | 6 | 7 |
| Police | Unmarked police | 16 | 24 |
| Sheriff | Kelly County Sheriff | 11 | 17 |
| Sheriff | Leonard County Sheriff | 14 | 18 |
| Sheriff | Lummox County Sheriff | 11 | 20 |
| Sheriff | Mariana County Sheriff | 11 | 15 |
| State and federal | Leonida Highway Patrol | 4 | 4 |
| State and federal | N.O.O.S.E. | 14 | 15 |
| State and federal | Liquor, Tobacco and Firearms | 1 | 1 |
| State and federal | Bureau of Supervision | 1 | 1 |
| State and federal | Department of Corrections | 2 | 2 |
| State and federal | Vice City Courthouse | 1 | 1 |
| Fire | Kelly County Fire | 1 | 1 |
| Fire | Leonard County Fire | 1 | 1 |
| Fire | Lummox County Fire | 1 | 1 |
| Fire | Mariana County Fire | 1 | 1 |
| Fire | Vice-Dale Fire Rescue | 2 | 2 |
| Fire | Vice City Airport | 2 | 2 |
| Ambulance | Vice City Ambulance | 1 | 1 |
| Ambulance | Vice-Dale Ambulance | 1 | 1 |
| Ambulance | Fast Pass EMS | 1 | 1 |
| Ambulance | Brooks Healthcare | 1 | 1 |
| Ambulance | Adams-Olson Medical Center | 1 | 1 |
| Coast, parks and wildlife | National Coast Guard | 7 | 8 |
| Coast, parks and wildlife | Vice Dale Ocean Rescue | 3 | 4 |
| Coast, parks and wildlife | National Park Rangers | 3 | 3 |
| Coast, parks and wildlife | Wildlife Conservation | 2 | 3 |
| Coast, parks and wildlife | Marshland Animal Park | 2 | 2 |
| Military | U.S. Army | 6 | 8 |
| Military | Military Police | 1 | 2 |
| Military | U.S. Air Force | 2 | 2 |
| Private security | Gruppe 6 | 1 | 1 |
| Private security | Bravo Security | 1 | 1 |

A few setups carry lettering that is in the game files but that the game never shows. They are marked "unused by the game".

## Equipment

Get in the vehicle, then **My vehicle > Equipment**. Left and Right change it, and the part appears after a second or two. The menu shows only what the vehicle has a place for. Police cars from the street work too.

| Vehicle | Plate readers | Antennas | Searchlight | Dash camera | Gun rack in the trunk |
|---|---|---|---|---|---|
| Vapid Lowline | Roof, rear or both | Two, four or six | Yes | Yes | One gun or two |
| Vapid Montagne | Roof, rear or both | Two, four or six | Yes | Yes | One gun or two |
| Declasse Granger | Roof, rear or both | Two, four or six | Yes | Yes | One gun or two |
| Dundreary Landstalker XL | Roof, rear or both | Two, four or six | Yes | Yes | One gun or two |
| Bravado Buffalo '19 | Roof, rear or both | Two, four or six | Yes | Yes | One gun or two |
| Vapid Stanier | Roof, rear or both | Two | Yes | Yes | One gun or two |
| Bravado Gauntlet Hellfire | Roof, rear or both | Two | Yes | Yes | One gun or two |
| Bravado Buffalo | | Two | Yes | | |
| Bravado Bison 1800 | | | Yes | Yes | |
| Bravado Bison 900 | | | | Yes | |

The other vehicles have no places for this equipment in the game. An unmarked Stanier with the civilian body takes only antennas and the gun rack.

## Problems

- **Nothing opens:** wait a minute in the game, then look at the last lines of `EmergencyMenu.log` next to the DLL:

  | The log says | What to do |
  |---|---|
  | There is no log | The launcher did not load the mod: wrong folder, or DLL mods are off in the launcher |
  | `shvi_core.dll (ScriptHook VI) is not loaded` | Put `shvi_core.dll` in the same folder as `EmergencyMenu.dll` |
  | `shvi_core.dll is loaded but has not started` | Correct the path in `shvi-game-dir.txt` |
  | `The full table of game calls is missing` | Copy `1794606036.json` into `shvi\natives` in the game folder |
  | `this game version is not known to the mod` | Your game is another build |
  | `menu ready` | It runs: press **Pause** |

  Still stuck? Open an issue with `EmergencyMenu.log` and `shvi\shvi.log` from the game folder.
- **Black instead of white (known issue):** some cars that should be white come out black, for example the Kelly County Bison 1800. There is no working fix for this right now.
- **Other wrong colours, rims or windows:** update to the latest version first. If a vehicle still looks wrong, please open an issue with its name in the menu, a picture and `EmergencyMenu.log`.
- **"Some parts did not fit":** shown for some vehicles, most of all the Granger. They can look complete all the same; it is not known yet whether the game leaves those parts off or only does not list them. If something is visibly missing, please open an issue with that log and a picture.

## Build it yourself

Visual Studio 2022 Build Tools with C++, then run `build.cmd`. It makes `out\EmergencyMenu.dll` and the tests in `out`.

## Licence and credits

GPL-3.0-or-later, see [LICENSE](LICENSE). The download includes `shvi_core.dll` and its table of game calls by the authors of [Chiev VI](https://github.com/Lechefdev/chiev-vi) (Lechefdev and contributors) and ScriptHook VI (modpapi): [scripthook-vi](scripthook-vi/README.md). The mod builds on ScriptHook VI / Chiev VI, WorldSmith Trainer VI, Kerosene and ViceHook: [LICENSES.md](LICENSES.md).
