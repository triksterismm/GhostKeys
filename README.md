![GhostKeys v1.1.0 Cover](assets/GhostKeys-v1.1.0-Cover.png)

# GhostKeys

*Keyless vehicle unlock, tracker removal & multi-car session saving `VISE` mod*

A single lightweight `.asi` plugin with no extra runtime dependencies.

## What It Does
- **No Key Needed** — Automatically unlocks vehicles, clears key/immobilizer flags, clears the stolen flag, and marks vehicles as owned when you get in.
- **Mission-Safe Mode** — Automatically pauses auto-bypass during active story missions (`vise::story::is_mission_active`, falling back to `population_type == 7` only if the story bridge is unavailable) so scripted interactions (such as **Moses's Slim Jim & WAiNK tutorial**) progress cleanly. Press **`J`** anytime if you want to bypass manually.
- **Auto Tracker Removal** — Automatically strips vehicle trackers when you enter a car.
- **Save Up to 3 Cars** — Press **`L`** while **inside** a vehicle to save it to the next open slot (1–3) for the session, or press **`L`** again inside that car to unpin it. Never unpins accidentally while on foot. When all 3 slots are full, an on-screen prompt asks you to press **`1`**, **`2`**, or **`3`** to choose which car to replace (or **`Esc` / `L`** to cancel).
- **Colored Parked Car Blips & Auto-Lock** — Shows a bright colored **`BLIP_CAR`** icon (**Gold / Cyan / Coral**) labeled **`<Car Name> (Slot N)`** once you exit and the car stops (hidden while driving), locks its doors on exit, and unlocks automatically when you walk back up. Blips use `BLIP_STYLE_SAFEHOUSE` (`0xFA79D23F`) as their base so they stay visible on the map, radar, and Safehouses filter even when the game's 8/8 pause-map filter-row list is full.
- **Extended Persistence & Appearance-Preserving Respawn** — Applies GTA VI's verified stay-loaded natives (`SET_VEHICLE_EXTENDED_REMOVAL_RANGE`, `_SET_VEHICLE_REMOVE_ON_CLEANUP`, `_SET_VEHICLE_TRACKED_FOR_PLAYER`), extending cull distance from ~`276 m` to **`600–947 m+`** in testing. If GTA VI still culls a parked saved car far away, GhostKeys keeps its blip and automatically respawns it (`VISE::_CREATE_VEHICLE`) within `180 m`, restoring captured mod items (paint, livery, trim, decals, wheels, etc. via `_ADD_MOD_ITEM_TO_VEHICLE` / `_REMOVE_MOD_ITEM_FROM_VEHICLE`) with hex-hash logging and delayed post-restore verification/retry.
- **Smart Toast Notifications** — Compact top-center toasts (`25px`, `3.0 s`) show the actual car name and slot (e.g., **`Sandking XL Saved (Slot 1/3)`**, **`PMP 700 Unpinned (Slot 2)`**), plus bypass/respawn/mission status feedback.

## Controls
| Key | Action |
| --- | --- |
| *(Automatic)* | Unlock & remove tracker on vehicle entry (paused in missions when `mission_safe=1`) |
| **`J`** | Manually trigger unlock + tracker removal (works anytime) |
| **`L`** | Save / unpin current car in slots 1–3 (must be inside a car) |
| **`1` / `2` / `3`** | Pick slot to replace when all 3 slots are full (`Esc` / `Backspace` / `L` cancels) |

*(Optional: If `vise-menu.asi` is installed, a **GhostKeys** submenu appears under Extensions & Custom Menus with **Save / Unpin Current Car**, per-slot **Unpin Slot 1–3** actions showing each car's name & distance, **Unpin All**, all toggles, and **Reload GhostKeys.ini**.)*

## Install
1. Close the game.
2. Download `GhostKeys-v1.1.0-win64.zip` from **Releases**.
3. Copy `GhostKeys.asi` into:
   ```text
   <larp-folder>\bin\plugins\GhostKeys.asi
   ```
4. *(Optional)* Copy `GhostKeys.ini` next to it to customize settings or hotkeys.

## Config (`GhostKeys.ini`)
```ini
[GhostKeys]
auto_unlock=1
auto_remove_tracker=1
mission_safe=1
clear_stolen=1
mark_owned=1
clear_hotwire=0
preset_fallback=0
show_toasts=1
saved_car_blips=1
blip_style=0xFA79D23F
auto_lock_saved=1
ext_removal_range=32767
disable_cleanup=1
track_for_player=1
stay_alive_timeout=0
hotkey_vk=0x4A
keep_hotkey_vk=0x4C
```

## Build From Source
Requires MSVC 2022, CMake, and Ninja:
```cmd
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Credits
- Unlock/tracker logic, preset table, and vehicle model name table adapted from [ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene).
- Built with the [VISE](https://github.com/letilav0/VISE) plugin SDK.
