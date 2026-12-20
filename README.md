# GhostKeys

*Keyless vehicle unlock, auto tracker removal & session car pinning for **GTA VI `1.0.2.1`**.*

Lightweight compiled `.asi` plugin running on **[larp-more-better](https://github.com/larp-more-better/larp-more-better)** with **[VISE](https://github.com/letilav0/VISE)** (C ABI 1.1+, HUD toast uses ABI 1.4 `overlay_draw` with automatic subtitle fallback).

Ports the **No Key Needed (Key Cloner bypass)** and **Remove Tracker** utilities from **[ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene)** (`src/nokey.cpp`, `src/trackers.cpp`, `src/tracker_presets.inc`) and adds **Session Car Pinning** with a compact on-screen toast pill — all in a single statically-linked `.asi` binary with zero runtime dependencies (no VC++ Redistributable, no `vise-luau.asi`, no extra data files).

## Features

- **No Key Needed (Key Cloner Bypass)**
  - `VEHICLE::SET_VEHICLE_DOORS_LOCKED` (`0xF8A2AA2669087595`) → `1` (unlocked)
  - `VEHICLE::_SET_VEHICLE_NEEDS_KEYS` (`0xE0EF4FFB6A7C23C7`) → `false` (clears bit 13)
  - `VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS` (`0xEF7185CF3B34C7C6`) → `false` (clears bit 12)
  - Optional toggle: `VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED` (`0xE645C63385285F13`) → `false`
  - Re-applies at **0.0 s, 1.0 s, and 4.0 s** after entering a vehicle.
- **Remove Tracker**
  - Checks slot `0x8C570222` (`joaat("tracker")`) via `VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE` (`0x5F92584040AFFA8B`) and cross-checks fitted mod items via `VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE` (`0xA94B764BC661FD57`) using `VirtualQuery`-guarded reads.
  - Strips the fitted item, all 5 known tracker hashes (`0x8BC8BE8D`, `0x3A402C7E`, `0xBCD8A25F`, `0x6CFDDD3E`, `0x2147F71C`), and slot hash `0x8C570222` via `VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE` (`0xBAF45734DD937C4E`).
  - Re-checks at **+0.25 s**, **+1.5 s**, and **+5.0 s** (max 4 remove passes).
  - Optional **Preset Swap Fallback** (off by default) using the **embedded** Kerosene preset table (`584` tracked presets, `2,701` clean presets, `3` bodyless-preset guards).
- **Session Car Pinning (`Save` / `Unsave`)**
  - Toggle with **`L`** (`0x4C`) to pin the current vehicle for the session (`ENTITY::SET_ENTITY_AS_MISSION_ENTITY`) so it resists despawning, or release it (`ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED`).
  - Displays a compact rounded top-center toast pill (`Current Car Saved` with green outline, `Current Car Unsaved` with amber outline, or `Not in a vehicle` with gray outline) for **2.2 s** via VISE's `register_hud` overlay. Falls back automatically to `vise::subtitle::show` if the overlay is unavailable.
  - Switching directly from one pinned car to another releases the old car and only shows `Current Car Saved`.
- **Optional `vise-menu.asi` Integration**
  - Automatically registers a **GhostKeys** submenu under *Extensions & Custom Menus* if `vise-menu.asi` is loaded; runs headless otherwise.
- **Persistent Config (`GhostKeys.ini`)**
  - Optional INI beside `GhostKeys.asi` (defaults work without the file).

## Install (`larp-more-better` + `VISE`)

1. Close the game.
2. Copy `GhostKeys.asi` into your VISE plugins folder:
   ```text
   <larp-folder>\bin\plugins\GhostKeys.asi
   ```
3. *(Optional)* Copy `GhostKeys.ini` beside it if you want to edit defaults before launching.
4. Launch the game and check `bin\vise.log` for:
   ```text
   GhostKeys v1.0.0 initialized (auto_unlock=1, auto_tracker=1, hotkey=0x4A, presets=584/2701)
   ```

## Controls

| Action | Default Key | INI Key | Notes |
| --- | --- | --- | --- |
| Auto Unlock & Remove Tracker | Automatic | `auto_unlock`, `auto_remove_tracker` | ~10 Hz vehicle entry poll, both default ON |
| Manual Unlock + Remove Tracker | **`J`** (`0x4A`) | `hotkey_vk` | Foreground-checked; avoids CoastlineSpeedometer `K`, `larp` `F2`/`F5`–`F10`/`F12`, and Kerosene `F1`/`F3`/`F4`/`F11` |
| Pin / Release Vehicle (Session) | **`L`** (`0x4C`) | `keep_hotkey_vk` | Shows compact `Current Car Saved` / `Current Car Unsaved` toast pill |
| In-Game Menu | *(optional)* | — | *Extensions & Custom Menus → GhostKeys* when `vise-menu.asi` is installed |

## Configuration (`GhostKeys.ini`)

```ini
[GhostKeys]
auto_unlock=1
auto_remove_tracker=1
clear_hotwire=0
preset_fallback=0
hotkey_vk=0x4A
keep_hotkey_vk=0x4C
```

- All hotkeys accept Win32 virtual-key codes in hex (`0x4A`) or decimal (`74`).

## Build From Source (MSVC 2022 + CMake + Ninja)

```cmd
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Output: `build\out\GhostKeys.asi`

## Credits

- Unlock & tracker logic and preset table adapted from [ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene).
- Built against the [VISE](https://github.com/letilav0/VISE) header-only C++ plugin SDK.
