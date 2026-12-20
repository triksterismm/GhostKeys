# GhostKeys

*Keyless vehicle unlock, tracker removal & session car saving `VISE` mod*

A single lightweight `.asi` plugin with no extra runtime dependencies.

## What It Does
- **No Key Needed** — Automatically unlocks vehicles and clears key/immobilizer flags when you get in.
- **Auto Tracker Removal** — Automatically strips vehicle trackers when you enter a car.
- **Save Current Car** — Press **`L`** to keep the car you're in from despawning for the session (shows a small **`Current Car Saved`** / **`Current Car Unsaved`** toast).

## Demo


https://github.com/user-attachments/assets/4a566626-afd3-461b-9ad9-c8e19f1c830c


## Controls
| Key | Action |
| --- | --- |
| *(Automatic)* | Unlock & remove tracker on vehicle entry |
| **`J`** | Manually trigger unlock + tracker removal |
| **`L`** | Save / unsave current car for the session |

*(Optional: If `vise-menu.asi` is installed, a **GhostKeys** submenu appears under Extensions & Custom Menus.)*

## Install
1. Close the game.
2. Download `GhostKeys-v1.0.0-win64.zip` from **Releases**.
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
clear_hotwire=0
preset_fallback=0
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
- Unlock/tracker logic & preset table adapted from [ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene).
- Built with the [VISE](https://github.com/letilav0/VISE) plugin SDK.
