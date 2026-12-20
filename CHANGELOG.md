# Changelog

## v1.0.0
- Initial public release of **GhostKeys** (formerly developed as `KeyAndTracker`).
- **Auto Unlock (Key Cloner bypass)** and **Auto Remove Tracker** enabled by default (~10 Hz vehicle entry poll), with embedded `584` tracked / `2,701` clean preset table.
- Manual unlock + tracker removal trigger on **`J`** (`0x4A`, avoids CoastlineSpeedometer `K`).
- **Session Car Pinning** on **`L`** (`0x4C`, configurable via `keep_hotkey_vk`) with a compact top-center HUD toast pill (`Current Car Saved` / `Current Car Unsaved` / `Not in a vehicle`, 2.2 s, automatic subtitle fallback when overlay is unavailable).
- Optional `vise-menu.asi` submenu integration and `GhostKeys.ini` persistence.
