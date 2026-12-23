// GhostKeys.asi — Standalone VISE C++20 plugin for GTA VI (1.0.2.1)
// Compatible with larp-more-better (CNF/LMB) and any VISE host runtime (ABI 1.1+).
//
// Features (unlock/tracker logic adapted from ACDevkit/Kerosene):
//   1. No Key Needed (Key Cloner bypass):
//        - VEHICLE::SET_VEHICLE_DOORS_LOCKED   (0xF8A2AA2669087595) -> 1 (unlocked)
//        - VEHICLE::_SET_VEHICLE_NEEDS_KEYS    (0xE0EF4FFB6A7C23C7) -> false (clears bit 13)
//        - VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS (0xEF7185CF3B34C7C6) -> false (clears bit 12)
//        - Optional: VEHICLE::SET_VEHICLE_IS_STOLEN (0x200DA36593CD037E) -> false
//        - Optional: VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER (0x12C6863A44A5C057) -> true
//        - Optional: VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED (0xE645C63385285F13) -> false
//      Re-applied at 0.0 s, 1.0 s, and 4.0 s after vehicle entry.
//
//   2. Mission-Safe Guard (fixes Moses Slim Jim / WAiNK & Recalibration softlocks):
//        - Checks vise::story::is_mission_active(host) (game mission flag + VISE flow jump)
//        - Checks ENTITY::GET_ENTITY_POPULATION_TYPE(veh) for cast/scene vehicles (7 or 8)
//          (Note: IS_ENTITY_A_MISSION_ENTITY is true for all ambient vehicles in GTA VI,
//           so it is intentionally NOT used.)
//        - Pauses automatic unlock, tracker removal, and stolen/owned mutations on mission
//          cars so scripted prompts (like Moses's Slim Jim tutorial) progress cleanly.
//        - Manual hotkey (J) always remains available on demand.
//
//   3. Remove Tracker:
//        - Checks slot 0x8C570222 (joaat("tracker")) via
//          VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE (0x5F92584040AFFA8B)
//        - Cross-checks fitted mod items via
//          VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE (0xA94B764BC661FD57) with VirtualQuery safety
//        - Removes fitted item, all 5 known tracker hashes, and slot hash via
//          VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE (0xBAF45734DD937C4E)
//        - Verifies at +0.25 s, then late checks at +1.5 s and +5.0 s (max 4 remove passes)
//        - Optional preset-swap fallback (OFF by default) using embedded Kerosene preset table
//          (584 tracked presets, 2,701 clean presets, 3 bodyless-preset guards)
//
//   4. Multi-Car Session Pinning (up to 3 slots):
//        - Press L while IN a car to save it into the next free slot (1..3) or unpin that
//          specific car if it is already saved. Never unpins while on foot.
//        - Optional map/radar blip per saved car (removed cleanly on unpin/despawn).
//        - Optional auto-lock on exit & automatic unlock when re-entering a saved car.
//        - Per-slot Unpin actions & Save/Unpin button inside vise-menu.asi.
//        - Compact top-center HUD toast notifications with vehicle name & slot number
//          (resolved from 327 GTA VI 1.0.2.1 model hashes via src/vehicle_names.hpp).

#include <vise.hpp>
#include <vise_builtins.hpp>
#include <vise_game.hpp>
#include <vise_story.hpp>

#include "tracker_presets.hpp"
#include "vehicle_names.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ---------------------------------------------------------------------------
// Optional `vise-menu.asi` C11 Extension ABI v1.2 (matches VISE sdk/examples)
// ---------------------------------------------------------------------------
extern "C" {

#define VISE_MENU_EXT_ABI_MAJOR 1
#define VISE_MENU_EXT_ABI_MINOR 2

typedef uint64_t vise_menu_ext_handle_t;
typedef void(VISE_CALL* vise_menu_action_fn)(void* user);
typedef void(VISE_CALL* vise_menu_toggle_fn)(void* user, int32_t enabled);
typedef void(VISE_CALL* vise_menu_int_fn)(void* user, int32_t value);
typedef void(VISE_CALL* vise_menu_float_fn)(void* user, float value);

typedef struct vise_menu_ext_v1 {
    uint32_t size;
    uint16_t abi_major;
    uint16_t abi_minor;

    vise_status_t(VISE_CALL* register_submenu)(
        const char* page_id, const char* title, const char* description,
        vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* unregister_submenu)(vise_menu_ext_handle_t handle);
    vise_status_t(VISE_CALL* register_action)(
        const char* page_id, const char* label, const char* description,
        vise_menu_action_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* register_toggle)(
        const char* page_id, const char* label, const char* description,
        int32_t initial_value, vise_menu_toggle_fn fn, void* user,
        vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* unregister_item)(vise_menu_ext_handle_t handle);
    vise_status_t(VISE_CALL* set_toggle_state)(vise_menu_ext_handle_t handle, int32_t enabled);
    int32_t(VISE_CALL* is_menu_open)(void);
    vise_status_t(VISE_CALL* register_int)(
        const char* page_id, const char* label, const char* description,
        int32_t initial_value, int32_t min_value, int32_t max_value, int32_t step,
        vise_menu_int_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* register_float)(
        const char* page_id, const char* label, const char* description,
        float initial_value, float min_value, float max_value, float step,
        vise_menu_float_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* register_list)(
        const char* page_id, const char* label, const char* description,
        const char* const* options, uint32_t option_count, int32_t initial_index,
        vise_menu_int_fn fn, void* user, vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* register_header)(
        const char* page_id, const char* label, vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* set_int)(vise_menu_ext_handle_t handle, int32_t value);
    vise_status_t(VISE_CALL* set_float)(vise_menu_ext_handle_t handle, float value);
    vise_status_t(VISE_CALL* set_list_index)(vise_menu_ext_handle_t handle, int32_t index);
    vise_status_t(VISE_CALL* register_info)(
        const char* page_id, const char* label, const char* text,
        vise_menu_ext_handle_t* out_handle);
    vise_status_t(VISE_CALL* set_info_text)(vise_menu_ext_handle_t handle, const char* text);
    vise_status_t(VISE_CALL* set_label)(vise_menu_ext_handle_t handle, const char* label);
    vise_status_t(VISE_CALL* set_description)(vise_menu_ext_handle_t handle, const char* description);
    vise_status_t(VISE_CALL* set_visible)(vise_menu_ext_handle_t handle, int32_t visible);
} vise_menu_ext_v1;

typedef const vise_menu_ext_v1*(VISE_CALL* vise_menu_get_ext_v1_fn)(void);

// Minimal exact prefix of VISE core's `vise_gameui_api_v1` up through
// `map_style_add` / `map_style_remove` (from letilav0/VISE core/include/vise/game_ui.hpp).
#define VISE_GAMEUI_MAP_STYLE_SPRITE_COLOR 0x1u
#define VISE_GAMEUI_MAP_STYLE_FRAME_COLOR  0x2u
#define VISE_GAMEUI_MAP_STYLE_SCALE        0x4u
#define VISE_GAMEUI_MAP_STYLE_CATEGORY     0x8u

typedef struct vise_gameui_map_style_v1 {
    uint32_t size;
    uint32_t flags;
    const char* name;
    uint32_t parent_style;
    uint32_t sprite;
    uint32_t sprite_color;
    uint32_t frame_color;
    float scale;
    uint32_t category;
} vise_gameui_map_style_v1;

typedef struct vise_gameui_map_row_v1 {
    uint32_t size;
    uint32_t flags;
    const char* name;
    const char* label;
    uint32_t parent;
    uint32_t reserved;
    const char* image_path;
    const uint8_t* rgba;
    uint32_t width;
    uint32_t height;
} vise_gameui_map_row_v1;

typedef struct vise_gameui_text_slice_v1 {
    uint32_t size;
    uint32_t version;
    uint32_t available;
    uint32_t reserved;
    void* ctx;
    void* _pad[55]; // status (#1) through page_update_buttons (#55)
    vise_status_t(VISE_CALL* text_key)(void* ctx, const char* text, uint32_t* out_hash);
    vise_status_t(VISE_CALL* text_key_release)(void* ctx, uint32_t hash);
    void* _pad_call[4]; // phone_call_show (#58) through phone_call_state (#61)
    vise_status_t(VISE_CALL* map_style_add)(void* ctx, const vise_gameui_map_style_v1* style, uint32_t* out_style);
    vise_status_t(VISE_CALL* map_style_remove)(void* ctx, uint32_t style);
    void* _pad_sprite[2]; // map_sprite_add (#64), map_sprite_remove (#65)
    vise_status_t(VISE_CALL* map_row_add)(void* ctx, const vise_gameui_map_row_v1* row, uint32_t* out_id);
    vise_status_t(VISE_CALL* map_row_remove)(void* ctx, uint32_t id);
} vise_gameui_text_slice_v1;

typedef int(VISE_CALL* vise_core_get_gameui_api_fn)(void* out_api, uint32_t api_size);

static_assert(sizeof(void*) == 8u, "Expected x64 pointer size");
static_assert(offsetof(vise_gameui_text_slice_v1, text_key) == 24u + 55u * 8u);
static_assert(offsetof(vise_gameui_text_slice_v1, text_key_release) == 24u + 56u * 8u);
static_assert(offsetof(vise_gameui_text_slice_v1, map_style_add) == 24u + 61u * 8u);
static_assert(offsetof(vise_gameui_text_slice_v1, map_style_remove) == 24u + 62u * 8u);
static_assert(offsetof(vise_gameui_text_slice_v1, map_row_add) == 24u + 65u * 8u);
static_assert(offsetof(vise_gameui_text_slice_v1, map_row_remove) == 24u + 66u * 8u);

} // extern "C"

namespace {

constexpr const char* kPluginName    = "GhostKeys";
constexpr const char* kPluginVersion = "1.1.0";
constexpr const char* kPluginAuthor  = "Standalone";
constexpr const char* kSubmenuId     = "ghost_keys";

// Verified GTA VI 1.0.2.1 constants (cross-checked against vise_game.hpp & vise_natives.hpp)
constexpr int32_t  kDefaultHotkeyVk      = 0x4A; // 'J'
constexpr int32_t  kDefaultKeepHotkeyVk  = 0x4C; // 'L' (save/unpin car for session)
constexpr uint32_t kBlipStylePersonalVeh = 0xD5287ECCu; // BLIP_STYLE_PERSONAL_VEHICLE (Personal map filter)
constexpr uint32_t kBlipStyleSafehouse   = 0xFA79D23Fu; // BLIP_STYLE_SAFEHOUSE (proven non-singleton base)
constexpr uint32_t kBlipStyleObjective   = 0x1857A152u; // STYLE_OBJECTIVE (non-singleton)
constexpr uint32_t kBlipStyleCar         = 0xAC6A6B7Bu; // BLIP_STYLE_CAR
constexpr uint32_t kBlipStyleGarage      = 0x138641C4u; // BLIP_STYLE_GARAGE
constexpr uint32_t kBlipSpriteCar        = 0x682549AAu; // BLIP_CAR (verified 1.0.2.1 sprite)
constexpr uint32_t kDefaultBlipStyle     = kBlipStyleSafehouse; // Proven rock-solid non-singleton base
constexpr float    kSavedCarBlipScale    = 1.15f;
constexpr std::array<uint32_t, 4> kBlipStyleChoices = {
    kBlipStyleSafehouse,
    kBlipStyleCar,
    kBlipStyleGarage,
    kBlipStyleObjective,
};
constexpr std::array<const char*, 4> kBlipStyleLabels = {
    "Colored Car (Safehouse Base)",
    "Car Style",
    "Garage Style",
    "Objective Style",
};

// High-contrast white car glyph on vivid colored frame plates (0xRRGGBB) per slot.
constexpr std::array<uint32_t, 3> kSlotFrameColorsRgb = {
    0xF5B82Eu, // Slot 1: bright gold/yellow
    0x2DB6FFu, // Slot 2: bright cyan/blue
    0xFF4D4Du, // Slot 3: bright coral/red
};
constexpr std::array<const char*, 3> kSlotStyleNames = {
    "ghostkeys_saved_slot_1",
    "ghostkeys_saved_slot_2",
    "ghostkeys_saved_slot_3",
};
constexpr size_t   kMaxSavedCars         = 3;
constexpr int      kMaxBlipRemoveRetries = 30;
constexpr int32_t  kDoorLockUnlocked     = vise::game::Vehicle::kDoorLockUnlocked;
constexpr int32_t  kDoorLockLocked       = vise::game::Vehicle::kDoorLockLocked;
constexpr uint32_t kTrackerSlotHash      = vise::game::Vehicle::kModSlotTracker; // 0x8C570222
constexpr std::array<uint32_t, 5> kTrackerItemHashes = {
    vise::game::Vehicle::kModTrackerBasic,     // 0x8BC8BE8D
    0x3A402C7Eu,                                // integrated_tracker
    vise::game::Vehicle::kModTrackerAdvanced,  // 0xBCD8A25F
    vise::game::Vehicle::kModTrackerMilitary,  // 0x6CFDDD3E
    0x2147F71Cu,                                // fifth tracker hash listed by VISE
};

// Entity population types in GTA VI 1.0.2.1 (verified by ACDevkit/Kerosene game.cpp)
// 1..5 = street/ambient population; 7 = story mission cast; 8 = scripted scene.
constexpr uint32_t kPopTypeMission = 7u;
constexpr uint32_t kPopTypeScene   = 8u;

// Timings matching ACDevkit/Kerosene (nokey.cpp & trackers.cpp)
constexpr std::array<double, 3> kUnlockScheduleS = {0.0, 1.0, 4.0};
constexpr double kTrackerInitDelayS  = 0.10;
constexpr double kTrackerRetryDelayS = 0.25;
constexpr double kTrackerLate1DelayS = 1.50;
constexpr double kTrackerLate2DelayS = 3.50; // 5.0 s total after removal
constexpr int    kTrackerMaxRemoves  = 4;
constexpr size_t kMaxJobs            = 16;
constexpr double kPollIntervalS      = 0.10;

// Toast accent categories & timing
constexpr int32_t kAccentSaved   = 1; // green
constexpr int32_t kAccentUnsaved = 2; // amber
constexpr int32_t kAccentInfo    = 3; // cyan/blue
constexpr int32_t kAccentWarn    = 4; // neutral gray/slate
constexpr int64_t kToastDurationMs   = 3000;
constexpr int64_t kReplaceTimeoutMs  = 12000;

// Compile-time verification that SDK native hashes match expected 1.0.2.1 hashes.
static_assert(vise::natives::VEHICLE::SET_VEHICLE_DOORS_LOCKED == 0xF8A2AA2669087595ULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_NEEDS_KEYS == 0xE0EF4FFB6A7C23C7ULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS == 0xEF7185CF3B34C7C6ULL);
static_assert(vise::natives::VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED == 0xE645C63385285F13ULL);
static_assert(vise::natives::VEHICLE::SET_VEHICLE_IS_STOLEN == 0x200DA36593CD037EULL);
static_assert(vise::natives::VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER == 0x12C6863A44A5C057ULL);
static_assert(vise::natives::VEHICLE::SET_VEHICLE_EXTENDED_REMOVAL_RANGE == 0xDC8C912209CD9763ULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_REMOVE_ON_CLEANUP == 0x045FA25F3C663376ULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_TRACKED_FOR_PLAYER == 0x965BAB901B3D392EULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_STAY_ALIVE_TIMEOUT == 0x422CD0CBFB0FA862ULL);
static_assert(vise::natives::VEHICLE::_IS_VEHICLE_TREATED_AS_MISSION == 0x12AA8DACC19C47DCULL);
static_assert(vise::natives::VEHICLE::IS_VEHICLE_STOPPED == 0x8CECADBE873CCEE5ULL);
static_assert(vise::natives::VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE == 0xBAF45734DD937C4EULL);
static_assert(vise::natives::VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE == 0xF8D9720AB9633C40ULL);
static_assert(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE == 0x5F92584040AFFA8BULL);
static_assert(vise::natives::VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE == 0xA94B764BC661FD57ULL);
static_assert(vise::natives::VEHICLE::_GET_POSSIBLE_PRESETS_FOR_VEHICLE == 0xC16C62D9131B10A7ULL);
static_assert(vise::natives::VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH == 0x6641A3E95C5A9BCFULL);
static_assert(vise::natives::ENTITY::GET_ENTITY_MODEL == 0x6DEF2C9A2589560CULL);
static_assert(vise::natives::ENTITY::GET_ENTITY_POPULATION_TYPE == 0x492847A4521D779DULL);
static_assert(vise::natives::MAP::BLIP_ADD_FOR_ENTITY == 0x2591839EDC08B3D0ULL);
static_assert(vise::natives::MAP::BLIP_ADD_FOR_COORDS == 0x09692FFDAAB262ACULL);
static_assert(vise::natives::MAP::SET_BLIP_COORDS == 0x1DC2B631B0098B0AULL);
static_assert(vise::natives::MAP::_BLIP_OVERRIDE_COLOUR == 0xB8122E322D15FD34ULL);
static_assert(vise::natives::MAP::SET_BLIP_SPRITE == 0xF812ADA38B08B2CDULL);
static_assert(vise::natives::MAP::_BLIP_SET_TEXT_BY_HASH == 0xDDBB343E2839E45EULL);
static_assert(vise::natives::MAP::REMOVE_BLIP == 0xB8555AB50D3C3625ULL);
static_assert(vise::natives::MAP::DOES_BLIP_EXIST == 0xBF7F4C4E327D05E8ULL);

// VISE built-in vehicle spawner (verified from letilav0/VISE core/include/vise/vehicle_create.hpp)
constexpr uint64_t kViseCreateVehicleHash = 0x5649534543525631ULL; // "VISECRV1" (u64,v3,f32->i32)
constexpr int32_t  kModelFlagVehicle      = 2;
constexpr float    kRespawnDistanceM      = 180.0f;
constexpr double   kMissingGraceS         = 1.0;
constexpr double   kModelLoadTimeoutS     = 10.0;
constexpr double   kFindSpawnTimeoutS     = 6.0;
constexpr double   kRespawnRetryCooldownS = 5.0;
constexpr int      kMaxRespawnAttempts    = 3;

// Distinct verified HUD colour hashes per saved car slot (1, 2, 3)
constexpr std::array<uint32_t, 3> kSlotBlipColors = {
    vise::game::Map::kColorYellow, // Slot 1: yellow (0x96085F9C)
    0x0490DEB3u,                   // Slot 2: objective pink/magenta (VISE gps-route.md)
    vise::game::Map::kColorRed,    // Slot 3: red (0x333FC632)
};

struct UnlockJob {
    vise::NativeHandle veh{};
    double born = 0.0;
    size_t next_idx = 0;
    bool loud = false;
};

struct TrackerJob {
    vise::NativeHandle veh{};
    int step = 0; // 0 = initial look, 1 = verify after removal, 2 = late look
    double at = 0.0;
    int removes = 0;
    int swaps = 0;
    int late = 0;
    bool saw_in_items = false;
    bool loud = false;
    bool combined_with_unlock = false;
    bool told = false;
};

struct TrackerLook {
    bool known = false;
    uint32_t item = 0;
    bool from_items = false;
};

struct SavedCar {
    vise::NativeHandle veh{};
    uint64_t model_hash = 0;
    std::string name;
    int32_t blip = 0;
    uint32_t blip_label_hash = 0;
    uint32_t blip_style_used = 0;
    bool blip_is_coord = false;
    vise::Vec3 blip_pos{};
    vise::Vec3 last_pos{};
    float last_heading_rad = 0.0f;
    float distance_m = -1.0f;
    int last_dist_bucket = -1;
    int max_dist_milestone_m = 0;
    double stopped_since_s = -1.0;
    double blip_created_s = -1.0;
    int blip_recreate_count = 0;
    bool is_parked = false;
    bool locked_on_exit = false;
    bool blip_collision_warned = false;
    bool blip_fail_logged = false;

    // Virtualized persistence: keep blip and respawn if GTA VI culls the car far away.
    bool is_virtualized = false;
    double missing_since_s = -1.0;
    int respawn_stage = 0; // 0=idle, 1=loading model / queueing spawn, 2=finding spawned handle
    double respawn_started_s = 0.0;
    double respawn_cooldown_until_s = 0.0;
    int respawn_attempts = 0;
    bool model_requested = false;
    std::vector<vise::NativeHandle> existing_vehs;
    std::vector<uint32_t> saved_mod_items; // Paint, livery, trim, decals, wheels, etc. (trackers excluded)
    bool pending_appearance_verify = false;
    double appearance_verify_at_s = 0.0;
    int appearance_retries = 0;
};

struct PendingBlipRemoval {
    int32_t blip = 0;
    int attempts = 0;
};

struct SlotCallbackCtx {
    struct PluginState* state = nullptr;
    size_t slot = 0;
};

struct PluginState {
    vise::Host host{nullptr};
    vise_handle_t tick_handle{};
    vise_handle_t hud_handle{};
    bool hud_registered = false;

    // Compact HUD toast state (shared between tick and overlay render thread)
    std::mutex toast_mu;
    std::array<char, 96> toast_buf{};
    std::atomic<int32_t> toast_accent{0};
    std::atomic<int64_t> toast_start_ms{0};
    std::atomic<int64_t> toast_expire_ms{0};

    // Interactive "All 3 slots full — replace which car?" overlay prompt state
    std::mutex replace_mu;
    std::array<std::array<char, 96>, 6> replace_lines{};
    std::atomic<int64_t> replace_expire_ms{0};
    vise::NativeHandle replace_veh{};
    uint64_t replace_hash = 0;
    std::string replace_name;
    bool replace_active = false;
    std::array<bool, 3> replace_digit_was_down{};
    bool replace_cancel_was_down = false;

    // Persistent settings (mirrored to atomics for menu-thread safety)
    std::atomic<bool> auto_unlock{true};
    std::atomic<bool> auto_remove_tracker{true};
    std::atomic<bool> mission_safe{true};
    std::atomic<bool> clear_stolen{true};
    std::atomic<bool> mark_owned{true};
    std::atomic<bool> clear_hotwire{false};
    std::atomic<bool> preset_fallback{false};
    std::atomic<bool> show_toasts{true};
    std::atomic<bool> saved_car_blips{true};
    std::atomic<bool> auto_lock_saved{true};
    std::atomic<uint32_t> blip_style{kDefaultBlipStyle};
    std::atomic<int32_t> ext_removal_range{32767};
    std::atomic<bool> disable_cleanup{true};
    std::atomic<bool> track_for_player{true};
    std::atomic<bool> stay_alive_timeout{false};
    std::atomic<int32_t> hotkey_vk{kDefaultHotkeyVk};
    std::atomic<int32_t> keep_hotkey_vk{kDefaultKeepHotkeyVk};

    // Pending one-shot commands from menu callbacks
    std::atomic<uint32_t> pending_unlock{0};
    std::atomic<uint32_t> pending_tracker{0};
    std::atomic<uint32_t> pending_both{0};
    std::atomic<uint32_t> pending_save_car{0};
    std::atomic<uint32_t> pending_unpin_all{0};
    std::atomic<uint32_t> pending_unpin_mask{0};
    std::atomic<uint32_t> pending_save_ini{0};
    std::atomic<uint32_t> pending_reload_ini{0};

    // Script-tick state
    double now_s = 0.0;
    double poll_accum_s = 0.0;
    bool logged_offline = false;
    bool hotkey_was_down = false;
    bool keep_hotkey_was_down = false;
    bool mission_toast_shown = false;
    bool last_mission_active = false;
    bool last_was_seated = false;
    bool blip_singleton_detected = false;
    bool menu_dirty = true;
    vise::NativeHandle last_seen_veh{};
    std::array<SavedCar, kMaxSavedCars> saved_cars{};
    uint32_t custom_map_row_id = 0;
    bool custom_map_row_attempted = false;
    std::array<uint32_t, kMaxSavedCars> custom_slot_styles{};
    std::array<uint32_t, kMaxSavedCars> custom_slot_parents{};
    std::array<uint32_t, kMaxSavedCars> custom_slot_categories{};
    std::vector<PendingBlipRemoval> pending_blip_removals;
    uint32_t total_unlocks = 0;
    uint32_t total_trackers_removed = 0;
    std::string last_status = "Ready";
    std::string last_tracker_state = "N/A";
    std::string last_pushed_info;
    std::array<std::string, kMaxSavedCars> last_slot_labels;
    std::vector<UnlockJob> unlock_jobs;
    std::vector<TrackerJob> tracker_jobs;

    // Optional vise-menu.asi extension
    const vise_menu_ext_v1* menu_ext = nullptr;
    vise_menu_ext_handle_t submenu_handle = 0;
    std::vector<vise_menu_ext_handle_t> item_handles;
    vise_menu_ext_handle_t info_handle = 0;
    vise_menu_ext_handle_t action_both_handle = 0;
    vise_menu_ext_handle_t action_save_handle = 0;
    std::array<vise_menu_ext_handle_t, kMaxSavedCars> slot_handles{};
    vise_menu_ext_handle_t unpin_all_handle = 0;
    std::array<SlotCallbackCtx, kMaxSavedCars> slot_ctxs{};

    // Toggle handles for syncing after INI reload
    vise_menu_ext_handle_t tog_mission_safe = 0;
    vise_menu_ext_handle_t tog_auto_unlock = 0;
    vise_menu_ext_handle_t tog_auto_tracker = 0;
    vise_menu_ext_handle_t tog_auto_lock_saved = 0;
    vise_menu_ext_handle_t tog_saved_blips = 0;
    vise_menu_ext_handle_t tog_show_toasts = 0;
    vise_menu_ext_handle_t tog_clear_stolen = 0;
    vise_menu_ext_handle_t tog_mark_owned = 0;
    vise_menu_ext_handle_t tog_hotwire = 0;
    vise_menu_ext_handle_t tog_preset_fallback = 0;
    vise_menu_ext_handle_t list_blip_style = 0;

    bool menu_attached = false;
    bool menu_gave_up = false;
    double menu_retry_elapsed = 0.0;

#ifdef _WIN32
    wchar_t ini_path[MAX_PATH]{};
    bool has_ini_path = false;
#endif
};

PluginState g_state{};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void log_fmt(const vise::Host& host, vise_log_level_t level, const char* fmt, ...) noexcept
{
    if (!host)
        return;
    std::array<char, 256> buf{};
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(buf.data(), buf.size(), fmt, args);
    va_end(args);
    if (n <= 0)
        return;
    const size_t len = static_cast<size_t>(n) < buf.size() ? static_cast<size_t>(n) : buf.size() - 1u;
    host.log(level, std::string_view(buf.data(), len));
}

int64_t monotonic_ms() noexcept
{
#ifdef _WIN32
    return static_cast<int64_t>(::GetTickCount64());
#else
    return 0;
#endif
}

void show_toast_str(PluginState& st, int32_t accent, const char* text) noexcept
{
    if (!text || text[0] == '\0')
        return;
    if (!st.show_toasts.load(std::memory_order_relaxed))
        return;
    if (st.hud_registered) {
        {
            std::lock_guard<std::mutex> lock(st.toast_mu);
            std::snprintf(st.toast_buf.data(), st.toast_buf.size(), "%s", text);
        }
        const int64_t now = monotonic_ms();
        st.toast_accent.store(accent, std::memory_order_relaxed);
        st.toast_start_ms.store(now, std::memory_order_relaxed);
        st.toast_expire_ms.store(now + kToastDurationMs, std::memory_order_release);
        return;
    }
    // Fallback if DX12 overlay is unavailable
    (void)vise::subtitle::show(st.host, text, static_cast<int32_t>(kToastDurationMs));
}

void show_toast_fmt(PluginState& st, int32_t accent, const char* fmt, ...) noexcept
{
    if (!st.show_toasts.load(std::memory_order_relaxed))
        return;
    std::array<char, 96> buf{};
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(buf.data(), buf.size(), fmt, args);
    va_end(args);
    if (n <= 0)
        return;
    show_toast_str(st, accent, buf.data());
}

void VISE_CALL on_hud_draw(void* user, const vise_draw_api_v1* draw)
{
    try {
        auto* st = static_cast<PluginState*>(user);
        if (!st || !draw || !draw->draw_rect || !draw->draw_rect_outline ||
            draw->viewport_width <= 0.0f || draw->viewport_height <= 0.0f) {
            return;
        }
        const int64_t now = monotonic_ms();
        const bool has_px = draw->size >= offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*) &&
                            draw->draw_text_px != nullptr && draw->measure_text_px != nullptr;

        // Interactive replace-slot prompt takes priority at top-center while active.
        const int64_t rep_expire = st->replace_expire_ms.load(std::memory_order_acquire);
        if (rep_expire != 0) {
            if (now >= rep_expire) {
                st->replace_expire_ms.store(0, std::memory_order_release);
            } else {
                std::array<std::array<char, 96>, 6> lines{};
                {
                    std::lock_guard<std::mutex> lock(st->replace_mu);
                    lines = st->replace_lines;
                }
                constexpr float kTitlePx = 26.0f;
                constexpr float kLinePx = 22.0f;
                constexpr float kPadX = 24.0f;
                constexpr float kPadY = 16.0f;
                constexpr float kRowGap = 8.0f;

                float max_w = 0.0f;
                float total_h = 0.0f;
                std::array<float, 6> line_h{};
                for (size_t i = 0; i < lines.size(); ++i) {
                    lines[i][lines[i].size() - 1] = '\0';
                    const size_t len = std::strlen(lines[i].data());
                    if (len == 0)
                        continue;
                    const vise_str_view_t lv{lines[i].data(), len};
                    float lw = 0.0f;
                    float lh = 0.0f;
                    const float px = (i == 0) ? kTitlePx : kLinePx;
                    const int32_t wt = (i == 0) ? VISE_TEXT_WEIGHT_BOLD : VISE_TEXT_WEIGHT_SEMIBOLD;
                    if (has_px) {
                        draw->measure_text_px(draw->ctx, lv, px, wt, &lw, &lh);
                    } else if (draw->measure_text) {
                        draw->measure_text(draw->ctx, lv, (i == 0) ? 1.40f : 1.20f, &lw, &lh);
                    } else {
                        lw = static_cast<float>(len) * 11.5f;
                        lh = px;
                    }
                    line_h[i] = lh;
                    if (lw > max_w)
                        max_w = lw;
                    total_h += lh + (i + 1 < lines.size() ? kRowGap : 0.0f);
                }

                if (max_w > 0.0f && total_h > 0.0f) {
                    const float box_w = max_w + kPadX * 2.0f;
                    const float box_h = total_h + kPadY * 2.0f;
                    const float x = (draw->viewport_width - box_w) * 0.5f;
                    const float y = 34.0f;
                    draw->draw_rect(draw->ctx, x, y, box_w, box_h, 0.05f, 0.06f, 0.09f, 0.92f, 12.0f);
                    draw->draw_rect_outline(draw->ctx, x, y, box_w, box_h, 0.95f, 0.68f, 0.28f, 0.85f, 12.0f, 2.0f);

                    float cy = y + kPadY;
                    for (size_t i = 0; i < lines.size(); ++i) {
                        const size_t len = std::strlen(lines[i].data());
                        if (len == 0)
                            continue;
                        const vise_str_view_t lv{lines[i].data(), len};
                        float r = 0.95f, g = 0.96f, b = 0.98f, a = 1.0f;
                        if (i == 0) {
                            r = 0.98f; g = 0.78f; b = 0.36f;
                        } else if (i == 1) {
                            r = 0.45f; g = 0.90f; b = 0.58f;
                        } else if (i == 5) {
                            r = 0.70f; g = 0.73f; b = 0.78f; a = 0.90f;
                        }
                        if (has_px) {
                            draw->draw_text_px(draw->ctx, x + kPadX, cy, lv,
                                               (i == 0) ? kTitlePx : kLinePx,
                                               (i == 0) ? VISE_TEXT_WEIGHT_BOLD : VISE_TEXT_WEIGHT_SEMIBOLD,
                                               r, g, b, a, VISE_TEXT_ALIGN_LEFT);
                        } else if (draw->draw_text) {
                            draw->draw_text(draw->ctx, x + kPadX, cy, lv,
                                            (i == 0) ? 1.40f : 1.20f, r, g, b, a,
                                            VISE_TEXT_ALIGN_LEFT);
                        }
                        cy += line_h[i] + kRowGap;
                    }
                    return;
                }
            }
        }

        const int64_t expire = st->toast_expire_ms.load(std::memory_order_acquire);
        if (expire == 0)
            return;
        if (now >= expire) {
            st->toast_expire_ms.store(0, std::memory_order_release);
            return;
        }

        std::array<char, 96> text_copy{};
        {
            std::lock_guard<std::mutex> lock(st->toast_mu);
            text_copy = st->toast_buf;
        }
        text_copy[text_copy.size() - 1] = '\0';
        const size_t text_len = std::strlen(text_copy.data());
        if (text_len == 0)
            return;

        const int64_t elapsed = now - st->toast_start_ms.load(std::memory_order_relaxed);
        const int64_t remaining = expire - now;
        float alpha = 1.0f;
        if (elapsed < 120) {
            alpha = std::clamp(static_cast<float>(elapsed) / 120.0f, 0.0f, 1.0f);
        } else if (remaining < 400) {
            alpha = std::clamp(static_cast<float>(remaining) / 400.0f, 0.0f, 1.0f);
        }

        const vise_str_view_t view{text_copy.data(), text_len};
        float tw = 0.0f;
        float th = 0.0f;
        constexpr float kFontPx = 25.0f;
        constexpr float kFontScale = 1.35f;
        if (has_px) {
            draw->measure_text_px(draw->ctx, view, kFontPx, VISE_TEXT_WEIGHT_SEMIBOLD, &tw, &th);
        } else if (draw->measure_text) {
            draw->measure_text(draw->ctx, view, kFontScale, &tw, &th);
        } else {
            tw = static_cast<float>(view.len) * 13.0f;
            th = 25.0f;
        }
        if (tw <= 0.0f || th <= 0.0f)
            return;

        constexpr float kPadX = 22.0f;
        constexpr float kPadY = 12.0f;
        const float box_w = tw + kPadX * 2.0f;
        const float box_h = th + kPadY * 2.0f;
        const float x = (draw->viewport_width - box_w) * 0.5f;
        const float y = 34.0f;

        const int32_t accent = st->toast_accent.load(std::memory_order_relaxed);
        float ar = 0.65f, ag = 0.68f, ab = 0.72f;
        if (accent == kAccentSaved) {
            ar = 0.30f; ag = 0.85f; ab = 0.48f;
        } else if (accent == kAccentUnsaved) {
            ar = 0.95f; ag = 0.68f; ab = 0.28f;
        } else if (accent == kAccentInfo) {
            ar = 0.38f; ag = 0.76f; ab = 0.98f;
        }

        draw->draw_rect(draw->ctx, x, y, box_w, box_h, 0.06f, 0.07f, 0.09f, 0.86f * alpha, 11.0f);
        draw->draw_rect_outline(draw->ctx, x, y, box_w, box_h, ar, ag, ab, 0.78f * alpha, 11.0f, 1.85f);
        if (has_px) {
            draw->draw_text_px(draw->ctx, x + kPadX, y + kPadY, view, kFontPx,
                               VISE_TEXT_WEIGHT_SEMIBOLD, 0.96f, 0.97f, 0.98f, alpha,
                               VISE_TEXT_ALIGN_LEFT);
        } else if (draw->draw_text) {
            draw->draw_text(draw->ctx, x + kPadX, y + kPadY, view, kFontScale,
                            0.96f, 0.97f, 0.98f, alpha, VISE_TEXT_ALIGN_LEFT);
        }
    } catch (...) {
        // Never allow C++ exceptions across the VISE C11 ABI boundary.
    }
}

bool is_known_tracker(uint32_t hash) noexcept
{
    return std::find(kTrackerItemHashes.begin(), kTrackerItemHashes.end(), hash) !=
           kTrackerItemHashes.end();
}

bool same_handle(vise::NativeHandle a, vise::NativeHandle b) noexcept
{
    return vise::game::handles_equal(a, b);
}

bool is_menu_ext_compatible(const vise_menu_ext_v1* ext) noexcept
{
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, is_menu_open) &&
           ext->abi_major == VISE_MENU_EXT_ABI_MAJOR;
}

bool has_info_api(const vise_menu_ext_v1* ext) noexcept
{
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, set_visible) + sizeof(ext->set_visible) &&
           ext->register_info != nullptr && ext->set_info_text != nullptr;
}

bool has_label_api(const vise_menu_ext_v1* ext) noexcept
{
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, set_label) + sizeof(ext->set_label) &&
           ext->set_label != nullptr;
}

bool has_visible_api(const vise_menu_ext_v1* ext) noexcept
{
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, set_visible) + sizeof(ext->set_visible) &&
           ext->set_visible != nullptr;
}

bool has_header_api(const vise_menu_ext_v1* ext) noexcept
{
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, register_header) + sizeof(ext->register_header) &&
           ext->register_header != nullptr;
}

bool has_description_api(const vise_menu_ext_v1* ext) noexcept
{
    return ext != nullptr &&
           ext->size >= offsetof(vise_menu_ext_v1, set_description) + sizeof(ext->set_description) &&
           ext->set_description != nullptr;
}

std::string format_vk_name(int32_t vk)
{
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= 0x70 && vk <= 0x87) {
        std::array<char, 8> buf{};
        std::snprintf(buf.data(), buf.size(), "F%d", vk - 0x6F);
        return std::string(buf.data());
    }
    std::array<char, 16> buf{};
    std::snprintf(buf.data(), buf.size(), "0x%02X", static_cast<unsigned>(vk));
    return std::string(buf.data());
}

const vise_menu_ext_v1* resolve_menu_ext() noexcept
{
#ifdef _WIN32
    HMODULE mod = ::GetModuleHandleW(L"vise-menu.asi");
    if (!mod)
        return nullptr;
    const auto fn = reinterpret_cast<vise_menu_get_ext_v1_fn>(
        ::GetProcAddress(mod, "vise_menu_get_ext_v1"));
    if (!fn)
        return nullptr;
    const vise_menu_ext_v1* ext = fn();
    return is_menu_ext_compatible(ext) ? ext : nullptr;
#else
    return nullptr;
#endif
}

// ---------------------------------------------------------------------------
// INI config next to GhostKeys.asi (Win32)
// ---------------------------------------------------------------------------

void init_ini_path(PluginState& st) noexcept
{
#ifdef _WIN32
    HMODULE self = nullptr;
    if (!::GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&init_ini_path), &self) ||
        !self) {
        return;
    }
    wchar_t path[MAX_PATH]{};
    const DWORD len = ::GetModuleFileNameW(self, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH)
        return;
    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (!slash)
        slash = std::wcsrchr(path, L'/');
    if (!slash)
        return;
    const wchar_t* kFileName = L"GhostKeys.ini";
    const size_t name_len = std::wcslen(kFileName);
    const size_t dir_len = static_cast<size_t>(slash - path + 1);
    if (dir_len + name_len + 1 >= MAX_PATH)
        return;
    std::wmemcpy(st.ini_path, path, dir_len);
    std::wmemcpy(st.ini_path + dir_len, kFileName, name_len + 1);
    st.has_ini_path = true;
#else
    (void)st;
#endif
}

#ifdef _WIN32
int32_t read_ini_vk(const wchar_t* ini_path, const wchar_t* key, const wchar_t* def_str, int32_t def_vk) noexcept
{
    wchar_t buf[32]{};
    ::GetPrivateProfileStringW(L"GhostKeys", key, def_str, buf, 32, ini_path);
    wchar_t* end = nullptr;
    const unsigned long parsed = std::wcstoul(buf, &end, 0);
    if (end != buf && parsed >= 1 && parsed <= 254)
        return static_cast<int32_t>(parsed);
    return def_vk;
}

uint32_t read_ini_hex_u32(const wchar_t* ini_path, const wchar_t* key, const wchar_t* def_str, uint32_t def_val) noexcept
{
    wchar_t buf[32]{};
    ::GetPrivateProfileStringW(L"GhostKeys", key, def_str, buf, 32, ini_path);
    wchar_t* end = nullptr;
    const unsigned long parsed = std::wcstoul(buf, &end, 0);
    if (end != buf && parsed != 0u)
        return static_cast<uint32_t>(parsed);
    return def_val;
}
#endif

void load_ini(PluginState& st) noexcept
{
#ifdef _WIN32
    if (!st.has_ini_path)
        return;
    const wchar_t* sec = L"GhostKeys";
    st.auto_unlock.store(::GetPrivateProfileIntW(sec, L"auto_unlock", 1, st.ini_path) != 0,
                         std::memory_order_relaxed);
    st.auto_remove_tracker.store(::GetPrivateProfileIntW(sec, L"auto_remove_tracker", 1, st.ini_path) != 0,
                                 std::memory_order_relaxed);
    st.mission_safe.store(::GetPrivateProfileIntW(sec, L"mission_safe", 1, st.ini_path) != 0,
                          std::memory_order_relaxed);
    st.clear_stolen.store(::GetPrivateProfileIntW(sec, L"clear_stolen", 1, st.ini_path) != 0,
                          std::memory_order_relaxed);
    st.mark_owned.store(::GetPrivateProfileIntW(sec, L"mark_owned", 1, st.ini_path) != 0,
                        std::memory_order_relaxed);
    st.clear_hotwire.store(::GetPrivateProfileIntW(sec, L"clear_hotwire", 0, st.ini_path) != 0,
                           std::memory_order_relaxed);
    st.preset_fallback.store(::GetPrivateProfileIntW(sec, L"preset_fallback", 0, st.ini_path) != 0,
                             std::memory_order_relaxed);
    st.show_toasts.store(::GetPrivateProfileIntW(sec, L"show_toasts", 1, st.ini_path) != 0,
                         std::memory_order_relaxed);
    st.saved_car_blips.store(::GetPrivateProfileIntW(sec, L"saved_car_blips", 1, st.ini_path) != 0,
                             std::memory_order_relaxed);
    st.auto_lock_saved.store(::GetPrivateProfileIntW(sec, L"auto_lock_saved", 1, st.ini_path) != 0,
                             std::memory_order_relaxed);
    st.blip_style.store(read_ini_hex_u32(st.ini_path, L"blip_style", L"0xFA79D23F", kDefaultBlipStyle),
                        std::memory_order_relaxed);
    int32_t ext_range = static_cast<int32_t>(
        ::GetPrivateProfileIntW(sec, L"ext_removal_range", 32767, st.ini_path));
    if (ext_range < 0)
        ext_range = 0;
    else if (ext_range > 32767)
        ext_range = 32767;
    st.ext_removal_range.store(ext_range, std::memory_order_relaxed);
    st.disable_cleanup.store(::GetPrivateProfileIntW(sec, L"disable_cleanup", 1, st.ini_path) != 0,
                             std::memory_order_relaxed);
    st.track_for_player.store(::GetPrivateProfileIntW(sec, L"track_for_player", 1, st.ini_path) != 0,
                              std::memory_order_relaxed);
    st.stay_alive_timeout.store(::GetPrivateProfileIntW(sec, L"stay_alive_timeout", 0, st.ini_path) != 0,
                                std::memory_order_relaxed);
    st.hotkey_vk.store(read_ini_vk(st.ini_path, L"hotkey_vk", L"0x4A", kDefaultHotkeyVk),
                       std::memory_order_relaxed);
    st.keep_hotkey_vk.store(read_ini_vk(st.ini_path, L"keep_hotkey_vk", L"0x4C", kDefaultKeepHotkeyVk),
                            std::memory_order_relaxed);
#else
    (void)st;
#endif
}

void save_ini(const PluginState& st) noexcept
{
#ifdef _WIN32
    if (!st.has_ini_path)
        return;
    const wchar_t* sec = L"GhostKeys";
    auto write_bool = [&](const wchar_t* key, const std::atomic<bool>& val) {
        ::WritePrivateProfileStringW(
            sec, key, val.load(std::memory_order_relaxed) ? L"1" : L"0", st.ini_path);
    };
    write_bool(L"auto_unlock", st.auto_unlock);
    write_bool(L"auto_remove_tracker", st.auto_remove_tracker);
    write_bool(L"mission_safe", st.mission_safe);
    write_bool(L"clear_stolen", st.clear_stolen);
    write_bool(L"mark_owned", st.mark_owned);
    write_bool(L"clear_hotwire", st.clear_hotwire);
    write_bool(L"preset_fallback", st.preset_fallback);
    write_bool(L"show_toasts", st.show_toasts);
    write_bool(L"saved_car_blips", st.saved_car_blips);
    write_bool(L"auto_lock_saved", st.auto_lock_saved);
    write_bool(L"disable_cleanup", st.disable_cleanup);
    write_bool(L"track_for_player", st.track_for_player);
    write_bool(L"stay_alive_timeout", st.stay_alive_timeout);

    wchar_t int_buf[16]{};
    std::swprintf(int_buf, 16, L"%d", st.ext_removal_range.load(std::memory_order_relaxed));
    ::WritePrivateProfileStringW(sec, L"ext_removal_range", int_buf, st.ini_path);

    wchar_t hex_buf[16]{};
    std::swprintf(hex_buf, 16, L"0x%08X", static_cast<unsigned>(st.blip_style.load(std::memory_order_relaxed)));
    ::WritePrivateProfileStringW(sec, L"blip_style", hex_buf, st.ini_path);

    std::swprintf(hex_buf, 16, L"0x%02X", static_cast<unsigned>(st.hotkey_vk.load(std::memory_order_relaxed)));
    ::WritePrivateProfileStringW(sec, L"hotkey_vk", hex_buf, st.ini_path);

    std::swprintf(hex_buf, 16, L"0x%02X", static_cast<unsigned>(st.keep_hotkey_vk.load(std::memory_order_relaxed)));
    ::WritePrivateProfileStringW(sec, L"keep_hotkey_vk", hex_buf, st.ini_path);
#else
    (void)st;
#endif
}

// ---------------------------------------------------------------------------
// Foreground-safe key edge detection (dynamically resolves user32.dll)
// ---------------------------------------------------------------------------

bool is_foreground_process() noexcept
{
#ifdef _WIN32
    const HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32)
        return false;
    using GetForegroundWindowFn = HWND(WINAPI*)();
    using GetWindowThreadProcessIdFn = DWORD(WINAPI*)(HWND, LPDWORD);
    const auto get_fg = reinterpret_cast<GetForegroundWindowFn>(
        ::GetProcAddress(user32, "GetForegroundWindow"));
    const auto get_pid = reinterpret_cast<GetWindowThreadProcessIdFn>(
        ::GetProcAddress(user32, "GetWindowThreadProcessId"));
    if (!get_fg || !get_pid)
        return false;
    HWND hwnd = get_fg();
    if (!hwnd)
        return false;
    DWORD pid = 0;
    get_pid(hwnd, &pid);
    return pid == ::GetCurrentProcessId();
#else
    return false;
#endif
}

bool is_key_down(int vk) noexcept
{
#ifdef _WIN32
    if (vk < 1 || vk > 254 || !is_foreground_process())
        return false;
    const HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32)
        return false;
    using GetAsyncKeyStateFn = SHORT(WINAPI*)(int);
    const auto fn = reinterpret_cast<GetAsyncKeyStateFn>(
        ::GetProcAddress(user32, "GetAsyncKeyState"));
    return fn != nullptr && (fn(vk) & 0x8000) != 0;
#else
    (void)vk;
    return false;
#endif
}

// ---------------------------------------------------------------------------
// Safe managed-array reader (matches Kerosene src/vehpresets.cpp)
// ---------------------------------------------------------------------------

bool readable_range(uint64_t ptr, size_t bytes) noexcept
{
#ifdef _WIN32
    if (ptr < 0x10000ULL || ptr + bytes < ptr)
        return false;
    const uint64_t end = ptr + bytes;
    for (uint64_t page = ptr & ~0xFFFULL; page < end; page += 0x1000ULL) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!::VirtualQuery(reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(page)), &mbi, sizeof(mbi)))
            return false;
        if (mbi.State != MEM_COMMIT)
            return false;
        if ((mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
            return false;
        constexpr DWORD kReadableMask = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                                        PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                                        PAGE_EXECUTE_WRITECOPY;
        if ((mbi.Protect & kReadableMask) == 0)
            return false;
    }
    return true;
#else
    (void)ptr;
    (void)bytes;
    return false;
#endif
}

bool read_managed_hash_array(
    const vise::game::NativeInvoker& inv,
    uint64_t native_hash,
    vise::NativeHandle veh,
    std::vector<uint32_t>& out) noexcept
{
    out.clear();
    if (!inv.ready() || !veh.valid())
        return false;
    alignas(16) uint64_t out_buf[8]{};
    if (!inv.invoke_void(native_hash, veh, static_cast<void*>(out_buf)))
        return false;
    const uint64_t arr = out_buf[0];
    if (arr == 0)
        return false;
    if (!readable_range(arr, 0x28))
        return false;
    const uint64_t count = reinterpret_cast<const uint64_t*>(static_cast<uintptr_t>(arr))[2];
    if (count == 0)
        return true;
    if (count > 1024 || !readable_range(arr + 0x28, static_cast<size_t>(count) * sizeof(uint32_t)))
        return false;
    const auto* hashes = reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(arr + 0x28));
    out.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        if (hashes[i] != 0u)
            out.push_back(hashes[i]);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Vehicle, name, blip & saved-slot helpers (script tick only)
// ---------------------------------------------------------------------------

bool vehicle_exists(const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    return veh.valid() && vise::game::Vehicle(inv, veh).exists();
}

vise::NativeHandle current_vehicle(const vise::game::NativeInvoker& inv,
                                   bool* out_seated = nullptr) noexcept
{
    if (out_seated)
        *out_seated = false;
    const auto ped = vise::game::Player::local(inv).ped();
    if (!ped.valid())
        return {};
    const auto ped_h = ped.handle();
    const auto in_veh = inv.call<vise::NativeHandle>(
        vise::natives::PED::GET_VEHICLE_PED_IS_USING, ped_h, false);
    if (vehicle_exists(inv, in_veh)) {
        if (out_seated)
            *out_seated = true;
        return in_veh;
    }
    const auto ent_veh = inv.call<vise::NativeHandle>(
        vise::natives::PED::GET_VEHICLE_PED_IS_USING, ped_h, true);
    if (vehicle_exists(inv, ent_veh))
        return ent_veh;
    return {};
}

std::string resolve_vehicle_name(const vise::game::NativeInvoker& inv, vise::NativeHandle veh,
                                 uint64_t* out_hash = nullptr)
{
    const uint64_t hash = vehicle_exists(inv, veh) ? vise::game::Entity(inv, veh).model_hash() : 0u;
    if (out_hash)
        *out_hash = hash;
    if (hash != 0u) {
        if (const char* name = vehicle_names::find(hash))
            return std::string(name);
        std::array<char, 24> hex{};
        std::snprintf(hex.data(), hex.size(), "Vehicle 0x%04X", static_cast<unsigned>(hash & 0xFFFFu));
        return std::string(hex.data());
    }
    return "Vehicle";
}

bool is_slot_occupied(const SavedCar& s) noexcept
{
    return s.veh.valid() || s.is_virtualized;
}

int find_saved_slot(const PluginState& st, vise::NativeHandle veh) noexcept
{
    if (!veh.valid())
        return -1;
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        if (st.saved_cars[i].veh.valid() && same_handle(st.saved_cars[i].veh, veh))
            return static_cast<int>(i);
    }
    return -1;
}

int first_empty_slot(const PluginState& st) noexcept
{
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        if (!is_slot_occupied(st.saved_cars[i]))
            return static_cast<int>(i);
    }
    return -1;
}

size_t saved_car_count(const PluginState& st) noexcept
{
    size_t count = 0;
    for (const auto& s : st.saved_cars) {
        if (is_slot_occupied(s))
            ++count;
    }
    return count;
}

void snapshot_nearby_vehicles(const vise::game::NativeInvoker& inv, vise::Vec3 pos, float radius,
                              std::vector<vise::NativeHandle>& out)
{
    out.clear();
    const int32_t itemset = inv.call<int32_t>(vise::natives::ITEMSETS::CREATE_ITEMSET, true);
    if (itemset == 0)
        return;
    if (inv.call<bool>(vise::natives::ITEMSETS::IS_ITEMSET_VALID, itemset)) {
        const int32_t count = inv.call<int32_t>(
            vise::natives::ENTITY::_GET_ENTITIES_NEAR_POINT, pos, radius, itemset, kModelFlagVehicle);
        const int32_t limit = count > 64 ? 64 : count;
        for (int32_t i = 0; i < limit; ++i) {
            const int32_t item = inv.call<int32_t>(
                vise::natives::ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET, i, itemset);
            const auto vh = inv.call<vise::NativeHandle>(
                vise::natives::MISC::_GET_VEHICLE_FROM_INDEXED_ITEM, item);
            if (vh.valid())
                out.push_back(vh);
        }
    }
    (void)inv.invoke_void(vise::natives::ITEMSETS::DESTROY_ITEMSET, itemset);
}

bool handle_in_list(const std::vector<vise::NativeHandle>& list, vise::NativeHandle h) noexcept
{
    for (const auto& item : list) {
        if (same_handle(item, h))
            return true;
    }
    return false;
}

vise::NativeHandle find_newly_spawned_vehicle(
    const vise::game::NativeInvoker& inv, vise::Vec3 pos, uint64_t target_model,
    const std::vector<vise::NativeHandle>& exclude)
{
    std::vector<vise::NativeHandle> current;
    snapshot_nearby_vehicles(inv, pos, 20.0f, current);
    for (const auto& vh : current) {
        if (!handle_in_list(exclude, vh) && vehicle_exists(inv, vh)) {
            if (vise::game::Entity(inv, vh).model_hash() == target_model)
                return vh;
        }
    }
    for (const auto& vh : current) {
        if (!handle_in_list(exclude, vh) && vehicle_exists(inv, vh))
            return vh;
    }
    return {};
}

void release_slot_model(const vise::game::NativeInvoker& inv, SavedCar& sc) noexcept
{
    if (sc.model_requested && sc.model_hash != 0u) {
        (void)vise::game::Streaming(inv).release_model(sc.model_hash);
    }
    sc.model_requested = false;
    sc.existing_vehs.clear();
}

void remove_blip_safe(PluginState& st, const vise::game::NativeInvoker& inv, int32_t& blip)
{
    if (blip == 0)
        return;
    const vise::game::Map map(inv);
    int32_t handle = blip;
    blip = 0;
    if (!map.does_blip_exist(handle))
        return;
    (void)map.remove_blip(handle);
    // MAP::REMOVE_BLIP only removes a blip created by the calling game script;
    // VISE ticks can run under multiple scripts, so retry on subsequent ticks if it persists.
    if (handle != 0 && map.does_blip_exist(handle)) {
        st.pending_blip_removals.push_back(PendingBlipRemoval{handle, 0});
    }
}

void tick_pending_blip_removals(PluginState& st, const vise::game::NativeInvoker& inv)
{
    if (st.pending_blip_removals.empty())
        return;
    const vise::game::Map map(inv);
    for (size_t i = 0; i < st.pending_blip_removals.size();) {
        PendingBlipRemoval& p = st.pending_blip_removals[i];
        bool done = !map.does_blip_exist(p.blip);
        if (!done) {
            int32_t h = p.blip;
            (void)map.remove_blip(h);
            if (h == 0 || !map.does_blip_exist(p.blip)) {
                done = true;
            } else if (++p.attempts >= kMaxBlipRemoveRetries) {
                log_fmt(st.host, VISE_LOG_WARN,
                        "GhostKeys: failed to remove blip %d after %d attempts", p.blip, p.attempts);
                done = true;
            }
        }
        if (done) {
            st.pending_blip_removals.erase(
                st.pending_blip_removals.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

void check_blip_collision(PluginState& st, const vise::game::Map& map, size_t new_idx, int32_t new_blip) noexcept
{
    if (new_blip == 0)
        return;
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        if (i == new_idx || !is_slot_occupied(st.saved_cars[i]) || st.saved_cars[i].blip == 0)
            continue;
        if (st.saved_cars[i].blip == new_blip || !map.does_blip_exist(st.saved_cars[i].blip)) {
            if (!st.blip_singleton_detected) {
                st.blip_singleton_detected = true;
                log_fmt(st.host, VISE_LOG_WARN,
                        "GhostKeys: blip style 0x%08X replaced/invalidated slot %zu blip %d (new slot %zu blip %d); pausing auto-recreate to prevent flicker",
                        static_cast<unsigned>(st.blip_style.load(std::memory_order_relaxed)),
                        i + 1, st.saved_cars[i].blip, new_idx + 1, new_blip);
            }
            if (st.saved_cars[i].blip == new_blip)
                st.saved_cars[i].blip = 0;
        }
    }
}

float vec3_dist(vise::Vec3 a, vise::Vec3 b) noexcept
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

vise_gameui_text_slice_v1 resolve_gameui_text_api() noexcept
{
    vise_gameui_text_slice_v1 api{};
#ifdef _WIN32
    HMODULE mod = ::GetModuleHandleW(L"vise_core.dll");
    if (!mod)
        return api;
    const auto fn = reinterpret_cast<vise_core_get_gameui_api_fn>(
        ::GetProcAddress(mod, "vise_core_get_gameui_api"));
    if (!fn)
        return api;
    if (!fn(&api, static_cast<uint32_t>(sizeof(api)))) {
        api = {};
        return api;
    }
    if (api.version != 1u || api.available == 0u ||
        api.size < sizeof(vise_gameui_text_slice_v1) ||
        api.text_key == nullptr || api.text_key_release == nullptr) {
        api = {};
    }
#endif
    return api;
}

void release_blip_label(uint32_t& label_hash) noexcept
{
    if (label_hash == 0u)
        return;
    const vise_gameui_text_slice_v1 ui = resolve_gameui_text_api();
    if (ui.text_key_release) {
        (void)ui.text_key_release(ui.ctx, label_hash);
    }
    label_hash = 0u;
}

void release_custom_slot_styles(PluginState& st) noexcept
{
    const vise_gameui_text_slice_v1 ui = resolve_gameui_text_api();
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        if (st.custom_slot_styles[i] != 0u && ui.map_style_remove != nullptr) {
            (void)ui.map_style_remove(ui.ctx, st.custom_slot_styles[i]);
        }
        st.custom_slot_styles[i] = 0u;
        st.custom_slot_parents[i] = 0u;
        st.custom_slot_categories[i] = 0u;
    }
    if (st.custom_map_row_id != 0u && ui.map_row_remove != nullptr) {
        (void)ui.map_row_remove(ui.ctx, st.custom_map_row_id);
    }
    st.custom_map_row_id = 0u;
    st.custom_map_row_attempted = false;
}

uint32_t ensure_custom_slot_style(PluginState& st, size_t slot_idx, uint32_t requested_parent,
                                  bool& out_is_custom) noexcept
{
    out_is_custom = false;
    if (slot_idx >= kMaxSavedCars)
        return requested_parent;

    // Always keep a valid stock parent style and omit custom map-row category by default:
    // on GTA VI 1.0.2.1 saves whose pause-map filter list is already full (8/8), VISE cannot
    // append custom rows ("holds 8 rows in room for 8, needs 9"). Omitting parent_style hides
    // the blip from all stock filters AND the radar. Keeping BLIP_STYLE_SAFEHOUSE guarantees
    // all 3 vivid colored car blips stay visible on the map, radar, and Safehouses filter.
    constexpr uint32_t category = 0u;
    const uint32_t parent_to_use = requested_parent != 0u ? requested_parent : kBlipStyleSafehouse;

    if (st.custom_slot_styles[slot_idx] != 0u &&
        st.custom_slot_parents[slot_idx] == parent_to_use &&
        st.custom_slot_categories[slot_idx] == category) {
        out_is_custom = true;
        return st.custom_slot_styles[slot_idx];
    }

    const vise_gameui_text_slice_v1 ui = resolve_gameui_text_api();
    if (!ui.map_style_add)
        return requested_parent;

    if (st.custom_slot_styles[slot_idx] != 0u && ui.map_style_remove) {
        (void)ui.map_style_remove(ui.ctx, st.custom_slot_styles[slot_idx]);
        st.custom_slot_styles[slot_idx] = 0u;
        st.custom_slot_parents[slot_idx] = 0u;
        st.custom_slot_categories[slot_idx] = 0u;
    }

    vise_gameui_map_style_v1 spec{};
    spec.size = static_cast<uint32_t>(sizeof(spec));
    spec.flags = VISE_GAMEUI_MAP_STYLE_SPRITE_COLOR |
                 VISE_GAMEUI_MAP_STYLE_FRAME_COLOR |
                 VISE_GAMEUI_MAP_STYLE_SCALE;
    spec.name = kSlotStyleNames[slot_idx % kSlotStyleNames.size()];
    spec.parent_style = parent_to_use;
    spec.sprite = kBlipSpriteCar;
    // Color the car glyph itself (Gold/Cyan/Coral) with a dark backing plate so it pops clearly.
    spec.sprite_color = kSlotFrameColorsRgb[slot_idx % kSlotFrameColorsRgb.size()];
    spec.frame_color = 0x161A22u;
    spec.scale = kSavedCarBlipScale;
    spec.category = category;

    uint32_t out_hash = 0u;
    const vise_status_t status = ui.map_style_add(ui.ctx, &spec, &out_hash);
    if (status == VISE_OK && out_hash != 0u) {
        st.custom_slot_styles[slot_idx] = out_hash;
        st.custom_slot_parents[slot_idx] = parent_to_use;
        st.custom_slot_categories[slot_idx] = category;
        out_is_custom = true;
        log_fmt(st.host, VISE_LOG_INFO,
                "GhostKeys: registered colored car blip style 0x%08X for slot %zu (parent=0x%08X, cat=0x%08X, sprite=0x%06X, frame=0x%06X)",
                static_cast<unsigned>(out_hash), slot_idx + 1,
                static_cast<unsigned>(parent_to_use),
                static_cast<unsigned>(category),
                static_cast<unsigned>(spec.sprite_color),
                static_cast<unsigned>(spec.frame_color));
        return out_hash;
    }
    log_fmt(st.host, VISE_LOG_WARN,
            "GhostKeys: map_style_add(%s, parent=0x%08X, cat=0x%08X) returned %d",
            spec.name, static_cast<unsigned>(parent_to_use),
            static_cast<unsigned>(category), static_cast<int>(status));
    return requested_parent;
}

int32_t create_saved_car_blip(PluginState& st, const vise::game::NativeInvoker& inv,
                              size_t slot_idx, vise::NativeHandle veh, vise::Vec3 pos,
                              uint32_t style, bool& out_is_coord, uint32_t& out_label_hash,
                              uint32_t& out_effective_style, bool& out_used_custom) noexcept
{
    out_is_coord = false;
    out_label_hash = 0u;
    bool using_custom_style = false;
    uint32_t effective_style = ensure_custom_slot_style(st, slot_idx, style, using_custom_style);
    const vise::game::Map map(inv);
    // Try entity-attached blip first when live; use coord-based blip for virtualized cars
    // or when BLIP_ADD_FOR_ENTITY returns 0 for a style on GTA VI 1.0.2.1.
    int32_t b = veh.valid() ? map.add_blip_for_entity(effective_style, veh) : 0;
    if (b == 0) {
        b = map.add_blip_for_coords(effective_style, pos);
        if (b != 0)
            out_is_coord = true;
    }
    // If the custom style failed to spawn a blip, fall back once to proven BLIP_STYLE_SAFEHOUSE.
    if (b == 0 && using_custom_style) {
        b = map.add_blip_for_coords(kBlipStyleSafehouse, pos);
        if (b != 0) {
            out_is_coord = true;
            using_custom_style = false;
            effective_style = kBlipStyleSafehouse;
        }
    }
    out_effective_style = effective_style;
    out_used_custom = using_custom_style;
    if (b != 0) {
        if (!using_custom_style) {
            // Legacy fallback when VISE map_style_add is unavailable: swap sprite & tint.
            (void)map.set_blip_sprite(b, kBlipSpriteCar, true);
            const uint32_t color = kSlotBlipColors[slot_idx % kSlotBlipColors.size()];
            (void)inv.call<bool>(vise::natives::MAP::_BLIP_OVERRIDE_COLOUR, b, true, color);
            (void)map.set_blip_scale(b, kSavedCarBlipScale);
        }

        // Set custom pause-map tooltip label to "<Car Name> (Slot N)" via VISE's text_key hook
        // so the blip never says "Safehouse".
        const vise_gameui_text_slice_v1 ui = resolve_gameui_text_api();
        if (ui.text_key) {
            std::array<char, 96> label{};
            const std::string& car_name = st.saved_cars[slot_idx].name;
            std::snprintf(label.data(), label.size(), "%s (Slot %zu)",
                          car_name.empty() ? "Saved Car" : car_name.c_str(), slot_idx + 1);
            uint32_t hash = 0u;
            if (ui.text_key(ui.ctx, label.data(), &hash) == VISE_OK && hash != 0u) {
                if (inv.invoke_void(vise::natives::MAP::_BLIP_SET_TEXT_BY_HASH, b, hash)) {
                    out_label_hash = hash;
                } else {
                    (void)ui.text_key_release(ui.ctx, hash);
                }
            }
        }
    } else if (!st.saved_cars[slot_idx].blip_fail_logged) {
        st.saved_cars[slot_idx].blip_fail_logged = true;
        log_fmt(st.host, VISE_LOG_WARN,
                "GhostKeys: failed to create blip for slot %zu (%s) with style 0x%08X (entity & coord both returned 0)",
                slot_idx + 1, st.saved_cars[slot_idx].name.c_str(), static_cast<unsigned>(effective_style));
    }
    return b;
}

void ensure_saved_car_blips(PluginState& st, const vise::game::NativeInvoker& inv)
{
    const bool want_blips = st.saved_car_blips.load(std::memory_order_relaxed);
    const uint32_t style = st.blip_style.load(std::memory_order_relaxed);
    const vise::game::Map map(inv);
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        SavedCar& slot = st.saved_cars[i];
        if (!is_slot_occupied(slot)) {
            if (slot.blip != 0)
                remove_blip_safe(st, inv, slot.blip);
            release_blip_label(slot.blip_label_hash);
            continue;
        }
        // Only show the saved car blip when the car is parked/stopped (or virtualized)
        // and the player is not driving it.
        const bool player_in_car = !slot.is_virtualized && st.last_was_seated &&
                                   st.last_seen_veh.valid() && same_handle(st.last_seen_veh, slot.veh);
        const bool should_show = want_blips && (slot.is_parked || slot.is_virtualized) && !player_in_car;
        if (!should_show) {
            if (slot.blip != 0) {
                remove_blip_safe(st, inv, slot.blip);
                release_blip_label(slot.blip_label_hash);
                slot.blip_style_used = 0;
                slot.blip_is_coord = false;
                slot.blip_created_s = -1.0;
                slot.blip_recreate_count = 0;
                st.menu_dirty = true;
            }
            continue;
        }
        // Recreate blip if the user switched blip style.
        if (slot.blip != 0 && slot.blip_style_used != style) {
            remove_blip_safe(st, inv, slot.blip);
            release_blip_label(slot.blip_label_hash);
            slot.blip_style_used = 0;
            slot.blip_is_coord = false;
            slot.blip_created_s = -1.0;
            slot.blip_recreate_count = 0;
            slot.blip_fail_logged = false;
        }
        // Give newly created blips a 1.5 s settle window before checking DOES_BLIP_EXIST,
        // and cap automatic recreates at 3 per parked cycle to avoid blip spam loops.
        const bool settled = (slot.blip_created_s < 0.0) || (st.now_s - slot.blip_created_s >= 1.5);
        const bool need_blip = (slot.blip == 0) ||
                               (settled && slot.blip_recreate_count < 3 && !map.does_blip_exist(slot.blip));
        if (need_blip) {
            if (st.blip_singleton_detected && slot.blip_style_used == style)
                continue;
            if (slot.is_virtualized || vehicle_exists(inv, slot.veh)) {
                const bool was_recreate = (slot.blip != 0);
                const int32_t prev_blip = slot.blip;
                release_blip_label(slot.blip_label_hash);
                const vise::Vec3 pos = slot.is_virtualized ||
                                       slot.last_pos.x != 0.0f || slot.last_pos.y != 0.0f || slot.last_pos.z != 0.0f
                                           ? slot.last_pos
                                           : vise::game::Entity(inv, slot.veh).coords(false);
                bool is_coord = false;
                uint32_t label_hash = 0u;
                uint32_t effective_style = style;
                bool used_custom = false;
                const vise::NativeHandle blip_veh = slot.is_virtualized ? vise::NativeHandle{} : slot.veh;
                const int32_t b = create_saved_car_blip(
                    st, inv, i, blip_veh, pos, style, is_coord, label_hash, effective_style, used_custom);
                if (b != 0) {
                    slot.blip = b;
                    slot.blip_label_hash = label_hash;
                    slot.blip_style_used = style;
                    slot.blip_is_coord = is_coord;
                    slot.blip_pos = pos;
                    slot.blip_created_s = st.now_s;
                    if (was_recreate)
                        ++slot.blip_recreate_count;
                    slot.blip_fail_logged = false;
                    st.menu_dirty = true;
                    if (was_recreate) {
                        log_fmt(st.host, VISE_LOG_INFO,
                                "GhostKeys: recreated %s blip %d (prev=%d missing, retry=%d/3, style=0x%08X, custom=%d, label=0x%08X) for parked slot %zu (%s)",
                                is_coord ? "coord" : "entity", b, prev_blip, slot.blip_recreate_count,
                                static_cast<unsigned>(effective_style), used_custom ? 1 : 0,
                                static_cast<unsigned>(label_hash), i + 1, slot.name.c_str());
                    } else {
                        log_fmt(st.host, VISE_LOG_INFO,
                                "GhostKeys: attached %s blip %d (style=0x%08X, custom=%d, label=0x%08X) to parked slot %zu (%s)",
                                is_coord ? "coord" : "entity", b,
                                static_cast<unsigned>(effective_style), used_custom ? 1 : 0,
                                static_cast<unsigned>(label_hash), i + 1, slot.name.c_str());
                    }
                    check_blip_collision(st, map, i, b);
                }
            }
        } else if (slot.blip_is_coord && vec3_dist(slot.last_pos, slot.blip_pos) >= 2.0f) {
            if (inv.call<bool>(vise::natives::MAP::SET_BLIP_COORDS, slot.blip, slot.last_pos)) {
                slot.blip_pos = slot.last_pos;
            }
        }
    }
}

void format_distance(float dist_m, std::array<char, 24>& out) noexcept
{
    if (dist_m < 0.0f || !std::isfinite(dist_m)) {
        out[0] = '\0';
        return;
    }
    if (dist_m >= 1000.0f) {
        std::snprintf(out.data(), out.size(), " (%.1fkm)", static_cast<double>(dist_m) / 1000.0);
    } else {
        std::snprintf(out.data(), out.size(), " (%dm)", static_cast<int>(std::round(dist_m)));
    }
}

int blip_style_index(uint32_t style) noexcept
{
    for (size_t i = 0; i < kBlipStyleChoices.size(); ++i) {
        if (kBlipStyleChoices[i] == style)
            return static_cast<int>(i);
    }
    return 0;
}

void apply_persistence_flags(const PluginState& st, const vise::game::NativeInvoker& inv,
                             vise::NativeHandle veh, size_t slot_idx, const std::string& name,
                             const char* reason) noexcept
{
    if (!vehicle_exists(inv, veh))
        return;
    const bool ok_mission = inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_AS_MISSION_ENTITY, veh, true, true);
    const int32_t ext_range = st.ext_removal_range.load(std::memory_order_relaxed);
    const bool do_no_cleanup = st.disable_cleanup.load(std::memory_order_relaxed);
    const bool do_tracked = st.track_for_player.load(std::memory_order_relaxed);
    const bool do_stay_alive = st.stay_alive_timeout.load(std::memory_order_relaxed);

    const char* ext_res = "skip";
    if (ext_range > 0) {
        ext_res = inv.invoke_void(vise::natives::VEHICLE::SET_VEHICLE_EXTENDED_REMOVAL_RANGE, veh, ext_range)
                      ? "ok"
                      : "fail";
    }
    const char* cleanup_res = "skip";
    if (do_no_cleanup) {
        cleanup_res = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_REMOVE_ON_CLEANUP, veh, false)
                          ? "ok"
                          : "fail";
    }
    const char* tracked_res = "skip";
    if (do_tracked) {
        tracked_res = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_TRACKED_FOR_PLAYER, veh, true)
                          ? "ok"
                          : "fail";
    }
    const char* stay_res = "skip";
    if (do_stay_alive) {
        stay_res = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_STAY_ALIVE_TIMEOUT, veh)
                       ? "ok"
                       : "fail";
    }
    log_fmt(st.host, VISE_LOG_INFO,
            "GhostKeys: persistence (%s) slot %zu (%s): mission=%s ext(%d)=%s no_cleanup=%s tracked=%s stay_alive=%s",
            reason ? reason : "pin", slot_idx + 1, name.c_str(),
            ok_mission ? "ok" : "fail", ext_range, ext_res, cleanup_res, tracked_res, stay_res);
}

void clear_persistence_flags(const PluginState& st, const vise::game::NativeInvoker& inv,
                             vise::NativeHandle veh) noexcept
{
    if (!vehicle_exists(inv, veh))
        return;
    if (st.ext_removal_range.load(std::memory_order_relaxed) > 0) {
        (void)inv.invoke_void(vise::natives::VEHICLE::SET_VEHICLE_EXTENDED_REMOVAL_RANGE, veh, 0);
    }
    if (st.disable_cleanup.load(std::memory_order_relaxed)) {
        (void)inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_REMOVE_ON_CLEANUP, veh, true);
    }
    if (st.track_for_player.load(std::memory_order_relaxed)) {
        (void)inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_TRACKED_FOR_PLAYER, veh, false);
    }
    alignas(16) vise::NativeHandle h = veh;
    (void)inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED, &h);
}

void unpin_slot(PluginState& st, const vise::game::NativeInvoker& inv, size_t idx,
                bool notify, const char* reason_log)
{
    if (idx >= kMaxSavedCars)
        return;
    SavedCar& slot = st.saved_cars[idx];
    if (!is_slot_occupied(slot))
        return;

    const std::string car_name = slot.name.empty() ? "Vehicle" : slot.name;
    release_slot_model(inv, slot);
    if (slot.blip != 0)
        remove_blip_safe(st, inv, slot.blip);
    release_blip_label(slot.blip_label_hash);
    if (slot.veh.valid() && vehicle_exists(inv, slot.veh)) {
        if (slot.locked_on_exit) {
            (void)vise::game::Vehicle(inv, slot.veh).set_doors_locked(kDoorLockUnlocked);
        }
        clear_persistence_flags(st, inv, slot.veh);
    }

    slot = SavedCar{};
    st.menu_dirty = true;
    std::array<char, 96> msg{};
    std::snprintf(msg.data(), msg.size(), "%s Unpinned (Slot %zu)", car_name.c_str(), idx + 1);
    st.last_status = msg.data();
    log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s (slot %zu: %s)",
            reason_log ? reason_log : "car unpinned", idx + 1, car_name.c_str());
    if (notify) {
        show_toast_str(st, kAccentUnsaved, msg.data());
    }
}

void unpin_all_slots(PluginState& st, const vise::game::NativeInvoker& inv)
{
    size_t removed = 0;
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        if (is_slot_occupied(st.saved_cars[i])) {
            unpin_slot(st, inv, i, false, "unpinned all");
            ++removed;
        }
    }
    if (removed > 0) {
        st.last_status = "All saved cars unpinned";
        show_toast_fmt(st, kAccentUnsaved, "Unpinned %zu Saved Car%s", removed, removed == 1 ? "" : "s");
    }
}

void cancel_replace_prompt(PluginState& st, bool notify) noexcept
{
    if (!st.replace_active && st.replace_expire_ms.load(std::memory_order_relaxed) == 0)
        return;
    st.replace_active = false;
    st.replace_veh = {};
    st.replace_hash = 0;
    st.replace_name.clear();
    st.replace_digit_was_down.fill(false);
    st.replace_cancel_was_down = false;
    st.replace_expire_ms.store(0, std::memory_order_release);
    if (notify) {
        st.last_status = "Replace cancelled";
        st.menu_dirty = true;
        show_toast_str(st, kAccentWarn, "Replace Cancelled");
    }
}

std::string format_hash_list(const std::vector<uint32_t>& hashes, size_t max_items = 12)
{
    if (hashes.empty())
        return "[]";
    std::string out = "[";
    const size_t limit = std::min(hashes.size(), max_items);
    for (size_t i = 0; i < limit; ++i) {
        if (i > 0)
            out.push_back(',');
        std::array<char, 12> buf{};
        std::snprintf(buf.data(), buf.size(), "0x%08X", static_cast<unsigned>(hashes[i]));
        out += buf.data();
    }
    if (hashes.size() > max_items) {
        std::array<char, 24> more{};
        std::snprintf(more.data(), more.size(), ",+%zu more", hashes.size() - max_items);
        out += more.data();
    }
    out.push_back(']');
    return out;
}

void capture_vehicle_appearance(const PluginState& st, const vise::game::NativeInvoker& inv,
                                SavedCar& slot, vise::NativeHandle veh, size_t slot_idx)
{
    slot.saved_mod_items.clear();
    slot.pending_appearance_verify = false;
    slot.appearance_verify_at_s = 0.0;
    slot.appearance_retries = 0;
    if (!vehicle_exists(inv, veh))
        return;
    std::vector<uint32_t> items;
    if (!read_managed_hash_array(inv, vise::natives::VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE, veh, items)) {
        log_fmt(st.host, VISE_LOG_WARN,
                "GhostKeys: could not read mod items for slot %zu (%s); respawn will use default appearance",
                slot_idx + 1, slot.name.c_str());
        return;
    }
    slot.saved_mod_items.reserve(items.size());
    for (uint32_t h : items) {
        if (h == 0u || h == kTrackerSlotHash || is_known_tracker(h))
            continue;
        if (std::find(slot.saved_mod_items.begin(), slot.saved_mod_items.end(), h) ==
            slot.saved_mod_items.end()) {
            slot.saved_mod_items.push_back(h);
        }
    }
    const std::string list = format_hash_list(slot.saved_mod_items);
    log_fmt(st.host, VISE_LOG_INFO,
            "GhostKeys: captured %zu appearance mod item(s) for slot %zu (%s): %s",
            slot.saved_mod_items.size(), slot_idx + 1, slot.name.c_str(), list.c_str());
}

bool restore_vehicle_appearance(const PluginState& st, const vise::game::NativeInvoker& inv,
                                const SavedCar& slot, vise::NativeHandle veh, size_t slot_idx,
                                bool is_verify_retry)
{
    if (slot.saved_mod_items.empty() || !vehicle_exists(inv, veh))
        return true;

    std::vector<uint32_t> current;
    const bool read_ok = read_managed_hash_array(
        inv, vise::natives::VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE, veh, current);

    auto has_hash = [](const std::vector<uint32_t>& vec, uint32_t h) noexcept {
        return std::find(vec.begin(), vec.end(), h) != vec.end();
    };

    std::vector<uint32_t> added;
    std::vector<uint32_t> removed;
    std::vector<uint32_t> add_failed;

    // 1. Add saved items first (paint, livery, body/trim, wheels, tints) so slots never sit empty.
    for (uint32_t h : slot.saved_mod_items) {
        if (!read_ok || !has_hash(current, h)) {
            if (inv.invoke_void(vise::natives::VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE, veh, h))
                added.push_back(h);
            else
                add_failed.push_back(h);
        }
    }

    // 2. Remove extra items spawned by a random preset (e.g., company van livery/decals/roof rack).
    if (read_ok) {
        for (uint32_t h : current) {
            if (h != 0u && !has_hash(slot.saved_mod_items, h)) {
                if (inv.invoke_void(vise::natives::VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE, veh, h))
                    removed.push_back(h);
            }
        }
    }

    // 3. Immediate post-restore verification re-read.
    std::vector<uint32_t> after;
    const bool verify_read_ok = read_managed_hash_array(
        inv, vise::natives::VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE, veh, after);
    std::vector<uint32_t> missing;
    std::vector<uint32_t> extra;
    if (verify_read_ok) {
        for (uint32_t h : slot.saved_mod_items) {
            if (!has_hash(after, h))
                missing.push_back(h);
        }
        for (uint32_t h : after) {
            if (h != 0u && h != kTrackerSlotHash && !is_known_tracker(h) &&
                !has_hash(slot.saved_mod_items, h)) {
                extra.push_back(h);
            }
        }
    }

    const bool exact_ok = read_ok && verify_read_ok && missing.empty() && extra.empty() && add_failed.empty();
    const std::string added_s = format_hash_list(added);
    const std::string removed_s = format_hash_list(removed);
    if (exact_ok) {
        log_fmt(st.host, VISE_LOG_INFO,
                "GhostKeys: %s appearance for slot %zu (%s): saved=%zu added=%zu %s removed=%zu %s verified=ok",
                is_verify_retry ? "verified/retried" : "restored",
                slot_idx + 1, slot.name.c_str(), slot.saved_mod_items.size(),
                added.size(), added_s.c_str(), removed.size(), removed_s.c_str());
        return true;
    }

    const std::string missing_s = format_hash_list(missing);
    const std::string extra_s = format_hash_list(extra);
    size_t preset_count = 0;
    if (is_verify_retry && !missing.empty()) {
        std::vector<uint32_t> presets;
        if (read_managed_hash_array(inv, vise::natives::VEHICLE::_GET_POSSIBLE_PRESETS_FOR_VEHICLE, veh, presets))
            preset_count = presets.size();
    }
    log_fmt(st.host, VISE_LOG_WARN,
            "GhostKeys: %s appearance for slot %zu (%s): saved=%zu added=%zu %s removed=%zu %s missing=%s extra=%s add_failed=%zu (read=%s/%s%s)",
            is_verify_retry ? "retry" : "restored",
            slot_idx + 1, slot.name.c_str(), slot.saved_mod_items.size(),
            added.size(), added_s.c_str(), removed.size(), removed_s.c_str(),
            missing_s.c_str(), extra_s.c_str(), add_failed.size(),
            read_ok ? "ok" : "fail", verify_read_ok ? "ok" : "fail",
            (is_verify_retry && preset_count > 0) ? ", possible_presets_present" : "");
    return false;
}

void pin_car_in_slot(PluginState& st, const vise::game::NativeInvoker& inv, size_t slot_idx,
                     vise::NativeHandle veh, uint64_t model_hash, const std::string& name,
                     const char* replaced_name = nullptr)
{
    apply_persistence_flags(st, inv, veh, slot_idx, name, "pin");

    SavedCar& slot = st.saved_cars[slot_idx];
    slot.veh = veh;
    slot.model_hash = model_hash;
    slot.name = name;
    capture_vehicle_appearance(st, inv, slot, veh, slot_idx);
    slot.blip = 0;
    slot.blip_style_used = 0;
    slot.blip_is_coord = false;
    const vise::Vec3 pos = vise::game::Entity(inv, veh).coords(false);
    slot.blip_pos = pos;
    slot.last_pos = pos;
    slot.last_heading_rad = vise::game::Entity(inv, veh).heading_rad();
    slot.distance_m = 0.0f;
    slot.last_dist_bucket = 0;
    slot.max_dist_milestone_m = 0;
    slot.stopped_since_s = -1.0;
    slot.blip_created_s = -1.0;
    slot.blip_recreate_count = 0;
    slot.is_parked = false;
    slot.locked_on_exit = false;
    slot.blip_collision_warned = false;
    slot.blip_fail_logged = false;
    slot.is_virtualized = false;
    slot.missing_since_s = -1.0;
    slot.respawn_stage = 0;
    slot.respawn_started_s = 0.0;
    slot.respawn_cooldown_until_s = 0.0;
    slot.respawn_attempts = 0;
    slot.model_requested = false;
    slot.existing_vehs.clear();

    // Blip is added automatically by ensure_saved_car_blips() once the player exits
    // and the car comes to a stop, so it never follows the car while driving.

    st.menu_dirty = true;
    std::array<char, 96> msg{};
    if (replaced_name && replaced_name[0] != '\0') {
        std::snprintf(msg.data(), msg.size(), "%s Replaced %s (Slot %zu)",
                      name.c_str(), replaced_name, slot_idx + 1);
    } else {
        std::snprintf(msg.data(), msg.size(), "%s Saved (Slot %zu/%zu)",
                      name.c_str(), slot_idx + 1, kMaxSavedCars);
    }
    st.last_status = msg.data();
    log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s (hash=0x%016llX, blip=%d)",
            msg.data(), static_cast<unsigned long long>(model_hash), slot.blip);
    show_toast_str(st, kAccentSaved, msg.data());
}

void open_replace_prompt(PluginState& st, const vise::game::NativeInvoker& inv, vise::NativeHandle veh)
{
    uint64_t model_hash = 0;
    const std::string name = resolve_vehicle_name(inv, veh, &model_hash);
    st.replace_veh = veh;
    st.replace_hash = model_hash;
    st.replace_name = name;
    st.replace_active = true;
    // Snapshot current key state so held keys don't trigger immediately on open.
    st.replace_digit_was_down = {
        is_key_down(0x31) || is_key_down(0x61),
        is_key_down(0x32) || is_key_down(0x62),
        is_key_down(0x33) || is_key_down(0x63),
    };
    st.replace_cancel_was_down = is_key_down(0x1B) || is_key_down(0x08) ||
                                 is_key_down(st.keep_hotkey_vk.load(std::memory_order_relaxed));

    {
        std::lock_guard<std::mutex> lock(st.replace_mu);
        std::snprintf(st.replace_lines[0].data(), st.replace_lines[0].size(),
                      "All 3 Slots Full — Replace Which Car?");
        std::snprintf(st.replace_lines[1].data(), st.replace_lines[1].size(),
                      "New: %s", name.c_str());
        for (size_t i = 0; i < kMaxSavedCars; ++i) {
            std::array<char, 24> dist_buf{};
            format_distance(st.saved_cars[i].distance_m, dist_buf);
            std::snprintf(st.replace_lines[2 + i].data(), st.replace_lines[2 + i].size(),
                          "[%zu] Slot %zu: %s%s",
                          i + 1, i + 1, st.saved_cars[i].name.c_str(), dist_buf.data());
        }
        const std::string keep = format_vk_name(st.keep_hotkey_vk.load(std::memory_order_relaxed));
        std::snprintf(st.replace_lines[5].data(), st.replace_lines[5].size(),
                      "[1-3] Replace   [Esc / %s] Cancel", keep.c_str());
    }
    st.replace_expire_ms.store(monotonic_ms() + kReplaceTimeoutMs, std::memory_order_release);
    st.last_status = "Pick slot 1-3 to replace";
    st.menu_dirty = true;
    log_fmt(st.host, VISE_LOG_INFO,
            "GhostKeys: all 3 slots full; prompting user which car to replace with %s",
            name.c_str());
    if (!st.hud_registered) {
        (void)vise::subtitle::show(
            st.host, "Slots full! Press 1, 2, or 3 to replace (Esc to cancel)",
            static_cast<int32_t>(kReplaceTimeoutMs));
    }
}

void toggle_save_current_car(PluginState& st, const vise::game::NativeInvoker& inv)
{
    const auto veh = current_vehicle(inv);
    if (!veh.valid()) {
        // Prevent accidental on-foot unpinning of saved cars.
        const bool any_saved = saved_car_count(st) > 0;
        st.last_status = any_saved ? "Get in car to save/unpin" : "Not in a vehicle";
        log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s",
                any_saved ? "ignored L on foot (get in a car to save or unpin)"
                          : "get into a vehicle to save it");
        show_toast_str(st, kAccentWarn,
                       any_saved ? "Get in car to save/unpin" : "Not in a vehicle");
        return;
    }

    const int existing_slot = find_saved_slot(st, veh);
    if (existing_slot >= 0) {
        unpin_slot(st, inv, static_cast<size_t>(existing_slot), true, "saved car unpinned");
        return;
    }

    const int free_slot = first_empty_slot(st);
    if (free_slot < 0) {
        open_replace_prompt(st, inv, veh);
        return;
    }

    uint64_t model_hash = 0;
    const std::string name = resolve_vehicle_name(inv, veh, &model_hash);
    pin_car_in_slot(st, inv, static_cast<size_t>(free_slot), veh, model_hash, name);
}

// ---------------------------------------------------------------------------
// Mission-safety guard (fixes Moses Slim Jim / WAiNK & Recalibration)
// ---------------------------------------------------------------------------

bool should_skip_auto_bypass(const PluginState& st, const vise::game::NativeInvoker& inv,
                             vise::NativeHandle veh, const char** out_reason,
                             bool check_population_type = true) noexcept
{
    if (!st.mission_safe.load(std::memory_order_relaxed))
        return false;

    // 1. Check VISE story bridge mission flag (reads the 1.0.2.1 mission flag + flow jumps).
    const auto active = vise::story::is_mission_active(st.host);
    if (active.has_value()) {
        if (*active) {
            if (out_reason)
                *out_reason = "mission active";
            return true;
        }
        // Story bridge explicitly confirmed freeroam: don't falsely pause on player-owned/
        // garage/freeroam cars whose population_type is 8 (scene/scripted).
        return false;
    }

    // 2. Fallback (only if story bridge is unavailable): skip story-mission cast vehicles (7)
    //    when not player-pinned. Do NOT skip 8 (owned/garage/script-spawned cars use 8).
    if (check_population_type && find_saved_slot(st, veh) < 0 && vehicle_exists(inv, veh)) {
        const auto pop = inv.try_call<uint32_t>(vise::natives::ENTITY::GET_ENTITY_POPULATION_TYPE, veh);
        if (pop.has_value() && *pop == kPopTypeMission) {
            if (out_reason)
                *out_reason = "mission vehicle";
            return true;
        }
    }

    return false;
}

// ---------------------------------------------------------------------------
// Feature 1: Unlock / Key Cloner bypass + stolen/owned flags
// ---------------------------------------------------------------------------

bool apply_unlock(const PluginState& st, const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    if (!vehicle_exists(inv, veh))
        return false;
    const vise::game::Vehicle v(inv, veh);
    const bool ok_lock = v.set_doors_locked(kDoorLockUnlocked);
    const bool ok_a = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_NEEDS_KEYS, veh, false);
    const bool ok_b = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS, veh, false);
    if (st.clear_stolen.load(std::memory_order_relaxed)) {
        (void)inv.invoke_void(vise::natives::VEHICLE::SET_VEHICLE_IS_STOLEN, veh, false);
    }
    if (st.mark_owned.load(std::memory_order_relaxed)) {
        (void)inv.invoke_void(vise::natives::VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER, veh, true);
    }
    if (st.clear_hotwire.load(std::memory_order_relaxed)) {
        (void)inv.invoke_void(vise::natives::VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED, veh, false);
    }
    return ok_lock && ok_a && ok_b;
}

void cancel_unlock_jobs(PluginState& st, vise::NativeHandle veh)
{
    st.unlock_jobs.erase(
        std::remove_if(st.unlock_jobs.begin(), st.unlock_jobs.end(),
                       [&](const UnlockJob& j) { return same_handle(j.veh, veh); }),
        st.unlock_jobs.end());
}

void queue_unlock(PluginState& st, vise::NativeHandle veh, bool loud)
{
    if (!veh.valid())
        return;
    cancel_unlock_jobs(st, veh);
    if (st.unlock_jobs.size() >= kMaxJobs)
        st.unlock_jobs.erase(st.unlock_jobs.begin());
    st.unlock_jobs.push_back(UnlockJob{veh, st.now_s, 0, loud});
}

// ---------------------------------------------------------------------------
// Feature 2: Tracker detection & removal
// ---------------------------------------------------------------------------

TrackerLook look_tracker(const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    TrackerLook r{};
    if (!vehicle_exists(inv, veh))
        return r;

    const uint32_t slot_item = vise::game::Vehicle(inv, veh).current_mod_in_slot(kTrackerSlotHash);
    if (slot_item != kTrackerSlotHash) {
        r.known = true;
        r.item = slot_item;
    }

    if (r.item == 0u) {
        std::vector<uint32_t> items;
        if (read_managed_hash_array(inv, vise::natives::VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE, veh, items)) {
            for (uint32_t h : items) {
                if (is_known_tracker(h)) {
                    r.known = true;
                    r.item = h;
                    r.from_items = true;
                    break;
                }
            }
        }
    }

    return r;
}

bool remove_tracker_items(
    const vise::game::NativeInvoker& inv, vise::NativeHandle veh, uint32_t seen_item) noexcept
{
    if (!vehicle_exists(inv, veh))
        return false;
    const vise::game::Vehicle v(inv, veh);
    bool any_ok = false;
    if (seen_item != 0u && !is_known_tracker(seen_item) && seen_item != kTrackerSlotHash) {
        any_ok = v.remove_mod_item(seen_item) || any_ok;
    }
    for (uint32_t h : kTrackerItemHashes) {
        any_ok = v.remove_mod_item(h) || any_ok;
    }
    any_ok = v.remove_mod_item(kTrackerSlotHash) || any_ok;
    return any_ok;
}

bool kit_may_track(const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    std::vector<uint32_t> possible;
    if (!read_managed_hash_array(inv, vise::natives::VEHICLE::_GET_POSSIBLE_PRESETS_FOR_VEHICLE, veh, possible))
        return false;
    for (uint32_t p : possible) {
        if (tracker_presets::is_tracker_preset(p))
            return true;
    }
    return false;
}

bool try_clean_preset_swap(const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    std::vector<uint32_t> possible;
    if (!read_managed_hash_array(inv, vise::natives::VEHICLE::_GET_POSSIBLE_PRESETS_FOR_VEHICLE, veh, possible) ||
        possible.empty()) {
        return false;
    }
    std::vector<uint32_t> clean;
    for (uint32_t p : possible) {
        if (tracker_presets::is_clean_preset(p) && !tracker_presets::is_bodyless_preset(p))
            clean.push_back(p);
    }
    if (clean.empty())
        return false;
    const uint32_t salt = static_cast<uint32_t>(veh.lo ^ (veh.lo >> 32));
    const uint32_t chosen = clean[salt % clean.size()];
    if (inv.invoke_void(vise::natives::VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH, veh, chosen)) {
        log_fmt(g_state.host, VISE_LOG_INFO, "GhostKeys: applied tracker-free preset 0x%08X", chosen);
        return true;
    }
    return false;
}

void queue_tracker_removal(PluginState& st, vise::NativeHandle veh, bool loud,
                           bool combined_with_unlock = false)
{
    if (!veh.valid())
        return;
    st.tracker_jobs.erase(
        std::remove_if(st.tracker_jobs.begin(), st.tracker_jobs.end(),
                       [&](const TrackerJob& j) { return same_handle(j.veh, veh); }),
        st.tracker_jobs.end());
    if (st.tracker_jobs.size() >= kMaxJobs)
        st.tracker_jobs.erase(st.tracker_jobs.begin());
    TrackerJob j{};
    j.veh = veh;
    j.at = st.now_s + (loud ? 0.0 : kTrackerInitDelayS);
    j.loud = loud;
    j.combined_with_unlock = combined_with_unlock;
    st.tracker_jobs.push_back(j);
}

// ---------------------------------------------------------------------------
// Job ticks
// ---------------------------------------------------------------------------

void tick_unlock_jobs(PluginState& st, const vise::game::NativeInvoker& inv)
{
    for (size_t i = 0; i < st.unlock_jobs.size();) {
        UnlockJob& j = st.unlock_jobs[i];
        bool done = !vehicle_exists(inv, j.veh);
        if (!done && st.now_s >= j.born + kUnlockScheduleS[j.next_idx]) {
            const char* skip_reason = nullptr;
            if (!j.loud && should_skip_auto_bypass(st, inv, j.veh, &skip_reason, false)) {
                st.last_status = "Paused (mission safe)";
                st.menu_dirty = true;
                log_fmt(st.host, VISE_LOG_INFO,
                        "GhostKeys: cancelled delayed unlock (%s) to protect mission progress",
                        skip_reason ? skip_reason : "mission safe");
                if (!st.mission_toast_shown) {
                    st.mission_toast_shown = true;
                    show_toast_str(st, kAccentWarn, "Paused (Mission Safe)");
                }
                done = true;
            } else {
                const bool ok = apply_unlock(st, inv, j.veh);
                if (j.next_idx == 0) {
                    if (ok) {
                        ++st.total_unlocks;
                        st.last_status = "Unlocked (no key needed)";
                        st.menu_dirty = true;
                        log_fmt(st.host, VISE_LOG_INFO,
                                "GhostKeys: %s",
                                j.loud ? "vehicle unlocked manually (key cloner bypassed)"
                                       : "vehicle unlocked (lock=1, immobilizer cleared)");
                        if (j.loud) {
                            const std::string name = resolve_vehicle_name(inv, j.veh);
                            show_toast_fmt(st, kAccentInfo, "Unlocked %s", name.c_str());
                        }
                    } else {
                        st.last_status = "Unlock failed";
                        st.menu_dirty = true;
                        log_fmt(st.host, VISE_LOG_WARN, "GhostKeys: unlock failed (natives unavailable)");
                        if (j.loud) {
                            show_toast_str(st, kAccentWarn, "Unlock Failed");
                        }
                    }
                }
                ++j.next_idx;
                if (!ok || j.next_idx >= kUnlockScheduleS.size())
                    done = true;
            }
        }
        if (done)
            st.unlock_jobs.erase(st.unlock_jobs.begin() + static_cast<std::ptrdiff_t>(i));
        else
            ++i;
    }
}

void tick_tracker_jobs(PluginState& st, const vise::game::NativeInvoker& inv)
{
    const bool allow_swap = st.preset_fallback.load(std::memory_order_relaxed);
    for (size_t i = 0; i < st.tracker_jobs.size();) {
        TrackerJob& j = st.tracker_jobs[i];
        bool done = !vehicle_exists(inv, j.veh);
        if (!done && st.now_s >= j.at) {
            const char* skip_reason = nullptr;
            if (!j.loud && should_skip_auto_bypass(st, inv, j.veh, &skip_reason, false)) {
                st.last_status = "Paused (mission safe)";
                st.last_tracker_state = "Skipped";
                st.menu_dirty = true;
                log_fmt(st.host, VISE_LOG_INFO,
                        "GhostKeys: cancelled delayed tracker removal (%s) to protect mission progress",
                        skip_reason ? skip_reason : "mission safe");
                if (!st.mission_toast_shown) {
                    st.mission_toast_shown = true;
                    show_toast_str(st, kAccentWarn, "Paused (Mission Safe)");
                }
                done = true;
            } else {
                TrackerLook l = look_tracker(inv, j.veh);
                if (l.from_items)
                    j.saw_in_items = true;
                if (!l.known && j.saw_in_items && j.step != 0)
                    l.known = true;
                const bool tracked = l.item != 0u;

                if (same_handle(j.veh, st.last_seen_veh)) {
                    std::string new_state;
                    if (!l.known) {
                        new_state = "Unknown";
                    } else if (tracked) {
                        std::array<char, 32> hex{};
                        std::snprintf(hex.data(), hex.size(), "Fitted (0x%08X)", l.item);
                        new_state = hex.data();
                    } else {
                        new_state = "None";
                    }
                    if (new_state != st.last_tracker_state) {
                        st.last_tracker_state = std::move(new_state);
                        st.menu_dirty = true;
                    }
                }

                if (j.step == 0 || j.step == 2) {
                    if (l.known && !tracked) {
                        if (j.step == 0 && j.loud && !j.told) {
                            st.last_status = "No tracker fitted";
                            st.menu_dirty = true;
                            log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: no tracker fitted");
                            if (j.combined_with_unlock) {
                                const std::string name = resolve_vehicle_name(inv, j.veh);
                                show_toast_fmt(st, kAccentInfo, "Unlocked %s (No Tracker)", name.c_str());
                            } else {
                                show_toast_str(st, kAccentInfo, "No Tracker Fitted");
                            }
                        }
                        j.told = true;
                        if (j.late < 2) {
                            j.at = st.now_s + (j.late++ == 0 ? kTrackerLate1DelayS : kTrackerLate2DelayS);
                            j.step = 2;
                        } else {
                            log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s",
                                    j.removes > 0 ? "tracker off (verified 5 s later)" : "no tracker");
                            done = true;
                        }
                    } else if (!l.known && j.step == 0 && !j.loud && allow_swap && !kit_may_track(inv, j.veh)) {
                        done = true;
                    } else if (j.removes >= kTrackerMaxRemoves) {
                        log_fmt(st.host, VISE_LOG_WARN,
                                "GhostKeys: tracker 0x%08X keeps returning after %d tries",
                                l.item, j.removes);
                        if (j.loud) {
                            if (j.combined_with_unlock) {
                                const std::string name = resolve_vehicle_name(inv, j.veh);
                                show_toast_fmt(st, kAccentWarn, "Unlocked %s • Tracker Returned", name.c_str());
                            } else {
                                show_toast_str(st, kAccentWarn, "Tracker Keeps Returning");
                            }
                        }
                        done = true;
                    } else {
                        if (tracked) {
                            log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: tracker 0x%08X detected%s",
                                    l.item, j.step == 2 ? " again" : "");
                        }
                        (void)remove_tracker_items(inv, j.veh, l.item);
                        ++j.removes;
                        j.step = 1;
                        j.at = st.now_s + kTrackerRetryDelayS;
                    }
                } else {
                    // step 1: verify after removal
                    if (l.known && !tracked) {
                        ++st.total_trackers_removed;
                        st.last_status = j.swaps > 0 ? "Tracker removed (preset swap)" : "Tracker removed";
                        st.menu_dirty = true;
                        if (!j.told) {
                            log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s", st.last_status.c_str());
                            if (j.combined_with_unlock) {
                                const std::string name = resolve_vehicle_name(inv, j.veh);
                                show_toast_fmt(st, kAccentSaved,
                                               j.swaps > 0 ? "Unlocked %s • Preset Swap"
                                                           : "Unlocked %s • Tracker Removed",
                                               name.c_str());
                            } else {
                                show_toast_str(st, kAccentSaved,
                                               j.swaps > 0 ? "Tracker Removed (Preset Swap)"
                                                           : "Tracker Removed");
                            }
                            j.told = true;
                        }
                        j.step = 2;
                        j.late = 1;
                        j.at = st.now_s + kTrackerLate1DelayS;
                    } else if (allow_swap && j.swaps == 0 && (tracked || kit_may_track(inv, j.veh))) {
                        ++j.swaps;
                        if (try_clean_preset_swap(inv, j.veh)) {
                            (void)remove_tracker_items(inv, j.veh, 0u);
                            j.at = st.now_s + kTrackerRetryDelayS;
                        } else {
                            j.at = st.now_s;
                        }
                    } else if (tracked && j.removes < kTrackerMaxRemoves) {
                        (void)remove_tracker_items(inv, j.veh, l.item);
                        ++j.removes;
                        j.at = st.now_s + 0.50;
                    } else {
                        if (tracked) {
                            std::array<char, 64> msg{};
                            std::snprintf(msg.data(), msg.size(), "Tracker refused (0x%08X)", l.item);
                            st.last_status = msg.data();
                            st.menu_dirty = true;
                            log_fmt(st.host, VISE_LOG_WARN, "GhostKeys: %s", st.last_status.c_str());
                            if (j.loud) {
                                if (j.combined_with_unlock) {
                                    const std::string name = resolve_vehicle_name(inv, j.veh);
                                    show_toast_fmt(st, kAccentWarn, "Unlocked %s • Tracker Refused", name.c_str());
                                } else {
                                    show_toast_str(st, kAccentWarn, "Tracker Removal Refused");
                                }
                            }
                        } else {
                            st.last_status = j.swaps > 0 ? "Preset swap done (unverified)"
                                                         : "Remove tracker sent (unverified)";
                            st.menu_dirty = true;
                            log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s", st.last_status.c_str());
                        }
                        done = true;
                    }
                }
            }
        }

        if (done)
            st.tracker_jobs.erase(st.tracker_jobs.begin() + static_cast<std::ptrdiff_t>(i));
        else
            ++i;
    }
}

// ---------------------------------------------------------------------------
// Optional vise-menu.asi integration callbacks (overlay thread: atomics only!)
// ---------------------------------------------------------------------------

void VISE_CALL on_action_both(void* user)
{
    if (auto* st = static_cast<PluginState*>(user))
        st->pending_both.fetch_add(1u, std::memory_order_release);
}

void VISE_CALL on_action_unlock(void* user)
{
    if (auto* st = static_cast<PluginState*>(user))
        st->pending_unlock.fetch_add(1u, std::memory_order_release);
}

void VISE_CALL on_action_tracker(void* user)
{
    if (auto* st = static_cast<PluginState*>(user))
        st->pending_tracker.fetch_add(1u, std::memory_order_release);
}

void VISE_CALL on_action_save_car(void* user)
{
    if (auto* st = static_cast<PluginState*>(user))
        st->pending_save_car.fetch_add(1u, std::memory_order_release);
}

void VISE_CALL on_action_unpin_slot(void* user)
{
    if (auto* ctx = static_cast<SlotCallbackCtx*>(user)) {
        if (ctx->state && ctx->slot < kMaxSavedCars) {
            ctx->state->pending_unpin_mask.fetch_or(1u << ctx->slot, std::memory_order_release);
        }
    }
}

void VISE_CALL on_action_unpin_all(void* user)
{
    if (auto* st = static_cast<PluginState*>(user))
        st->pending_unpin_all.fetch_add(1u, std::memory_order_release);
}

void VISE_CALL on_action_reload_ini(void* user)
{
    if (auto* st = static_cast<PluginState*>(user))
        st->pending_reload_ini.fetch_add(1u, std::memory_order_release);
}

void VISE_CALL on_toggle_mission_safe(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->mission_safe.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_auto_unlock(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->auto_unlock.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_auto_tracker(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->auto_remove_tracker.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_auto_lock_saved(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->auto_lock_saved.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_saved_blips(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->saved_car_blips.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_show_toasts(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->show_toasts.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_clear_stolen(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->clear_stolen.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_mark_owned(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->mark_owned.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_hotwire(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->clear_hotwire.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_preset_fallback(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->preset_fallback.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save_ini.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_list_blip_style(void* user, int32_t index)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        if (index >= 0 && static_cast<size_t>(index) < kBlipStyleChoices.size()) {
            st->blip_style.store(kBlipStyleChoices[static_cast<size_t>(index)], std::memory_order_relaxed);
            st->blip_singleton_detected = false;
            st->pending_save_ini.fetch_add(1u, std::memory_order_release);
        }
    }
}

void sync_menu_toggles(PluginState& st) noexcept
{
    if (!st.menu_attached || !st.menu_ext || !st.menu_ext->set_toggle_state)
        return;
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (!ext || ext != st.menu_ext)
        return;
    auto sync = [&](vise_menu_ext_handle_t h, const std::atomic<bool>& val) {
        if (h != 0)
            ext->set_toggle_state(h, val.load(std::memory_order_relaxed) ? 1 : 0);
    };
    sync(st.tog_mission_safe, st.mission_safe);
    sync(st.tog_auto_unlock, st.auto_unlock);
    sync(st.tog_auto_tracker, st.auto_remove_tracker);
    sync(st.tog_auto_lock_saved, st.auto_lock_saved);
    sync(st.tog_saved_blips, st.saved_car_blips);
    sync(st.tog_show_toasts, st.show_toasts);
    sync(st.tog_clear_stolen, st.clear_stolen);
    sync(st.tog_mark_owned, st.mark_owned);
    sync(st.tog_hotwire, st.clear_hotwire);
    sync(st.tog_preset_fallback, st.preset_fallback);
    if (st.list_blip_style != 0 && ext->size >= offsetof(vise_menu_ext_v1, set_list_index) + sizeof(ext->set_list_index) &&
        ext->set_list_index != nullptr) {
        ext->set_list_index(st.list_blip_style, blip_style_index(st.blip_style.load(std::memory_order_relaxed)));
    }
}

void update_menu_status(PluginState& st) noexcept
{
    if (!st.menu_attached || !st.menu_ext || !st.menu_dirty)
        return;
    st.menu_dirty = false;

    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (!ext || ext != st.menu_ext)
        return;

    const size_t saved_count = saved_car_count(st);

    if (st.info_handle != 0 && has_info_api(ext)) {
        const char* ms_note = (st.mission_safe.load(std::memory_order_relaxed) && st.last_mission_active)
                                  ? " [Mission-Safe PAUSED]"
                                  : "";
        std::array<char, 224> buf{};
        std::snprintf(buf.data(), buf.size(),
                      "%s%s | Tracker: %s | Saved: %zu/%zu | %u unlocked, %u removed",
                      st.last_status.c_str(), ms_note, st.last_tracker_state.c_str(),
                      saved_count, kMaxSavedCars,
                      st.total_unlocks, st.total_trackers_removed);
        if (st.last_pushed_info != buf.data()) {
            st.last_pushed_info = buf.data();
            ext->set_info_text(st.info_handle, st.last_pushed_info.c_str());
        }
    }

    const bool can_label = has_label_api(ext);
    const bool can_desc = has_description_api(ext);
    const bool can_vis = has_visible_api(ext);
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        const vise_menu_ext_handle_t h = st.slot_handles[i];
        if (h == 0)
            continue;
        const bool occupied = is_slot_occupied(st.saved_cars[i]);
        std::array<char, 112> label{};
        if (occupied) {
            std::array<char, 24> dist_buf{};
            format_distance(st.saved_cars[i].distance_m, dist_buf);
            const char* state_tag = st.saved_cars[i].is_virtualized
                                        ? " [Parked]"
                                        : (st.saved_cars[i].locked_on_exit ? " [Locked]" : "");
            std::snprintf(label.data(), label.size(), "Unpin Slot %zu: %s%s%s",
                          i + 1, st.saved_cars[i].name.c_str(), dist_buf.data(), state_tag);
        } else {
            std::snprintf(label.data(), label.size(), "Slot %zu: (Empty)", i + 1);
        }
        if (can_label && st.last_slot_labels[i] != label.data()) {
            st.last_slot_labels[i] = label.data();
            ext->set_label(h, st.last_slot_labels[i].c_str());
            if (can_desc && occupied) {
                std::array<char, 144> desc{};
                std::snprintf(desc.data(), desc.size(),
                              "Unpin %s from slot %zu and remove its map blip (%s).",
                              st.saved_cars[i].name.c_str(), i + 1,
                              st.saved_cars[i].blip != 0 ? "blip active" : "no blip");
                ext->set_description(h, desc.data());
            }
        }
        if (can_vis) {
            ext->set_visible(h, occupied ? 1 : 0);
        }
    }

    if (st.unpin_all_handle != 0 && can_vis) {
        ext->set_visible(st.unpin_all_handle, saved_count >= 2 ? 1 : 0);
    }
}

void sync_menu_hotkey_descriptions(PluginState& st) noexcept
{
    if (!st.menu_attached || !st.menu_ext)
        return;
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (!ext || ext != st.menu_ext || !has_description_api(ext))
        return;
    const std::string hk = format_vk_name(st.hotkey_vk.load(std::memory_order_relaxed));
    const std::string keep = format_vk_name(st.keep_hotkey_vk.load(std::memory_order_relaxed));
    std::array<char, 128> buf{};
    if (st.action_both_handle != 0) {
        std::snprintf(buf.data(), buf.size(),
                      "Immediately unlock the current vehicle and strip its tracker (hotkey: %s).",
                      hk.c_str());
        ext->set_description(st.action_both_handle, buf.data());
    }
    if (st.action_save_handle != 0) {
        std::snprintf(buf.data(), buf.size(),
                      "Save the car you're in to an empty slot (1-3), or unpin it if saved (hotkey: %s).",
                      keep.c_str());
        ext->set_description(st.action_save_handle, buf.data());
    }
}

bool try_attach_menu(PluginState& st)
{
    if (st.menu_attached)
        return true;
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (!ext || !ext->register_submenu || !ext->register_action || !ext->register_toggle)
        return false;

    vise_menu_ext_handle_t sub = 0;
    if (ext->register_submenu(
            kSubmenuId, "GhostKeys",
            "Unlock cars without the Key Cloner, remove trackers, and save up to 3 cars.", &sub) != VISE_OK ||
        sub == 0) {
        return false;
    }

    st.menu_ext = ext;
    st.submenu_handle = sub;
    st.item_handles.clear();
    st.action_both_handle = 0;
    st.action_save_handle = 0;
    st.slot_handles.fill(0);
    st.unpin_all_handle = 0;
    st.last_slot_labels.fill({});
    st.last_pushed_info.clear();

    auto track = [&](vise_menu_ext_handle_t h) {
        if (h != 0)
            st.item_handles.push_back(h);
    };
    auto add_header = [&](const char* title) {
        vise_menu_ext_handle_t hh = 0;
        if (has_header_api(ext) && ext->register_header(kSubmenuId, title, &hh) == VISE_OK)
            track(hh);
    };
    auto add_toggle = [&](const char* label, const char* desc, const std::atomic<bool>& val,
                          vise_menu_toggle_fn fn, vise_menu_ext_handle_t& out_slot) {
        vise_menu_ext_handle_t th = 0;
        if (ext->register_toggle(
                kSubmenuId, label, desc,
                val.load(std::memory_order_relaxed) ? 1 : 0,
                fn, &st, &th) == VISE_OK) {
            out_slot = th;
            track(th);
        }
    };

    vise_menu_ext_handle_t h = 0;
    if (has_info_api(ext) &&
        ext->register_info(kSubmenuId, "Status", "Ready", &h) == VISE_OK) {
        st.info_handle = h;
        track(h);
    }

    if (ext->register_action(
            kSubmenuId, "Unlock + Remove Tracker",
            "Immediately unlock the current vehicle and strip its tracker.",
            &on_action_both, &st, &h) == VISE_OK) {
        st.action_both_handle = h;
        track(h);
    }
    if (ext->register_action(
            kSubmenuId, "Unlock Only (No Key)",
            "Set door lock to unlocked and clear both immobilizer bits.",
            &on_action_unlock, &st, &h) == VISE_OK) {
        track(h);
    }
    if (ext->register_action(
            kSubmenuId, "Remove Tracker Only",
            "Remove any fitted tracker from the current vehicle.",
            &on_action_tracker, &st, &h) == VISE_OK) {
        track(h);
    }

    add_header("Saved Cars (Max 3)");
    if (ext->register_action(
            kSubmenuId, "Save / Unpin Current Car",
            "Save the car you're in to an empty slot (1-3), or unpin it if already saved.",
            &on_action_save_car, &st, &h) == VISE_OK) {
        st.action_save_handle = h;
        track(h);
    }
    for (size_t i = 0; i < kMaxSavedCars; ++i) {
        st.slot_ctxs[i] = SlotCallbackCtx{&st, i};
        std::array<char, 40> label{};
        std::snprintf(label.data(), label.size(), "Slot %zu: (Empty)", i + 1);
        if (ext->register_action(
                kSubmenuId, label.data(),
                "Unpin this saved car and remove its map blip.",
                &on_action_unpin_slot, &st.slot_ctxs[i], &h) == VISE_OK) {
            st.slot_handles[i] = h;
            track(h);
            if (has_visible_api(ext))
                ext->set_visible(h, 0);
        }
    }
    if (ext->register_action(
            kSubmenuId, "Unpin All Saved Cars",
            "Release all currently saved cars and remove their map blips.",
            &on_action_unpin_all, &st, &h) == VISE_OK) {
        st.unpin_all_handle = h;
        track(h);
        if (has_visible_api(ext))
            ext->set_visible(h, 0);
    }

    add_header("Settings");
    add_toggle("Mission-Safe Mode",
               "Pause auto-bypass during missions & on mission cars (fixes Moses Slim Jim).",
               st.mission_safe, &on_toggle_mission_safe, st.tog_mission_safe);
    add_toggle("Auto Unlock (Bypass Key Cloner)",
               "Automatically unlock cars when entering them.",
               st.auto_unlock, &on_toggle_auto_unlock, st.tog_auto_unlock);
    add_toggle("Auto Remove Tracker",
               "Automatically remove trackers when entering cars.",
               st.auto_remove_tracker, &on_toggle_auto_tracker, st.tog_auto_tracker);
    add_toggle("Auto-Lock Saved Car on Exit",
               "Lock saved cars when you exit and unlock them when you return.",
               st.auto_lock_saved, &on_toggle_auto_lock_saved, st.tog_auto_lock_saved);
    add_toggle("Saved Car Map Blips",
               "Show a map/radar blip on each saved car.",
               st.saved_car_blips, &on_toggle_saved_blips, st.tog_saved_blips);
    if (ext->size >= offsetof(vise_menu_ext_v1, register_list) + sizeof(ext->register_list) &&
        ext->register_list != nullptr) {
        vise_menu_ext_handle_t lh = 0;
        if (ext->register_list(
                kSubmenuId, "Saved Car Blip Style",
                "Blip icon style for saved cars (both Safehouse and Objective support multiple cars).",
                kBlipStyleLabels.data(), static_cast<uint32_t>(kBlipStyleLabels.size()),
                blip_style_index(st.blip_style.load(std::memory_order_relaxed)),
                &on_list_blip_style, &st, &lh) == VISE_OK && lh != 0) {
            st.list_blip_style = lh;
            track(lh);
        }
    }
    add_toggle("Show Toast Notifications",
               "Display compact top-center status toasts (car name, slot, bypass status).",
               st.show_toasts, &on_toggle_show_toasts, st.tog_show_toasts);
    add_toggle("Clear Stolen Flag",
               "Clear SET_VEHICLE_IS_STOLEN when unlocking vehicles.",
               st.clear_stolen, &on_toggle_clear_stolen, st.tog_clear_stolen);
    add_toggle("Mark Car Owned",
               "Set SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(veh, true) when unlocking.",
               st.mark_owned, &on_toggle_mark_owned, st.tog_mark_owned);
    add_toggle("Also Clear Hotwire Flag",
               "Also call SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false).",
               st.clear_hotwire, &on_toggle_hotwire, st.tog_hotwire);
    add_toggle("Preset Swap Fallback",
               "Apply a tracker-free preset if direct tracker removal is refused.",
               st.preset_fallback, &on_toggle_preset_fallback, st.tog_preset_fallback);

    if (ext->register_action(
            kSubmenuId, "Reload GhostKeys.ini",
            "Re-read GhostKeys.ini settings and hotkeys without restarting the game.",
            &on_action_reload_ini, &st, &h) == VISE_OK) {
        track(h);
    }

    st.menu_attached = true;
    st.menu_dirty = true;
    sync_menu_hotkey_descriptions(st);
    log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: attached submenu to vise-menu.asi");
    return true;
}

void detach_menu(PluginState& st) noexcept
{
    if (!st.menu_attached)
        return;
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (ext && ext == st.menu_ext) {
        for (vise_menu_ext_handle_t h : st.item_handles) {
            if (ext->unregister_item && h != 0)
                ext->unregister_item(h);
        }
        if (ext->unregister_submenu && st.submenu_handle != 0)
            ext->unregister_submenu(st.submenu_handle);
    }
    st.item_handles.clear();
    st.action_both_handle = 0;
    st.action_save_handle = 0;
    st.slot_handles.fill(0);
    st.unpin_all_handle = 0;
    st.info_handle = 0;
    st.tog_mission_safe = 0;
    st.tog_auto_unlock = 0;
    st.tog_auto_tracker = 0;
    st.tog_auto_lock_saved = 0;
    st.tog_saved_blips = 0;
    st.tog_show_toasts = 0;
    st.tog_clear_stolen = 0;
    st.tog_mark_owned = 0;
    st.tog_hotwire = 0;
    st.tog_preset_fallback = 0;
    st.list_blip_style = 0;
    st.submenu_handle = 0;
    st.menu_ext = nullptr;
    st.menu_attached = false;
}

// ---------------------------------------------------------------------------
// Script tick callback (all native calls happen here)
// ---------------------------------------------------------------------------

void VISE_CALL on_tick(void* user, double dt_seconds)
{
    try {
        auto* st = static_cast<PluginState*>(user);
        if (!st || !st->host || !std::isfinite(dt_seconds) || dt_seconds <= 0.0)
            return;

        st->now_s += dt_seconds;
        st->poll_accum_s += dt_seconds;

        if (!st->menu_attached && !st->menu_gave_up) {
            st->menu_retry_elapsed += dt_seconds;
            if (!try_attach_menu(*st) && st->menu_retry_elapsed >= 5.0) {
                st->menu_gave_up = true;
                log_fmt(st->host, VISE_LOG_INFO,
                        "GhostKeys: vise-menu.asi not detected; running headless (hotkey=0x%02X, keep=0x%02X)",
                        static_cast<unsigned>(st->hotkey_vk.load(std::memory_order_relaxed)),
                        static_cast<unsigned>(st->keep_hotkey_vk.load(std::memory_order_relaxed)));
            }
        }

        if (st->pending_reload_ini.exchange(0u, std::memory_order_acq_rel) > 0u) {
            load_ini(*st);
            st->blip_singleton_detected = false;
            sync_menu_toggles(*st);
            sync_menu_hotkey_descriptions(*st);
            st->menu_dirty = true;
            log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: reloaded GhostKeys.ini");
            show_toast_str(*st, kAccentInfo, "GhostKeys.ini Reloaded");
        }

        if (st->pending_save_ini.exchange(0u, std::memory_order_acq_rel) > 0u) {
            save_ini(*st);
            st->menu_dirty = true;
        }

        const vise::game::NativeInvoker inv(st->host);
        if (!inv.ready()) {
            if (!st->logged_offline) {
                st->logged_offline = true;
                st->host.log(VISE_LOG_INFO,
                             "GhostKeys: tick active (offline mode, natives unavailable)");
            }
            st->pending_unlock.store(0u, std::memory_order_relaxed);
            st->pending_tracker.store(0u, std::memory_order_relaxed);
            st->pending_both.store(0u, std::memory_order_relaxed);
            st->pending_save_car.store(0u, std::memory_order_relaxed);
            st->pending_unpin_all.store(0u, std::memory_order_relaxed);
            st->pending_unpin_mask.store(0u, std::memory_order_relaxed);
            return;
        }

        // Rising-edge manual hotkey check (default: J = 0x4A)
        const bool key_down = is_key_down(st->hotkey_vk.load(std::memory_order_relaxed));
        const bool key_edge = key_down && !st->hotkey_was_down;
        st->hotkey_was_down = key_down;

        // Rising-edge save/unpin car hotkey (default: L = 0x4C)
        const bool keep_down = is_key_down(st->keep_hotkey_vk.load(std::memory_order_relaxed));
        const bool keep_edge = keep_down && !st->keep_hotkey_was_down;
        st->keep_hotkey_was_down = keep_down;

        // Handle interactive "All 3 slots full — replace which car?" prompt keys first.
        if (st->replace_active) {
            const int64_t rep_expire = st->replace_expire_ms.load(std::memory_order_acquire);
            if (rep_expire == 0 || monotonic_ms() >= rep_expire ||
                !vehicle_exists(inv, st->replace_veh)) {
                cancel_replace_prompt(*st, false);
            } else {
                bool replaced = false;
                for (size_t i = 0; i < kMaxSavedCars; ++i) {
                    const int top_vk = 0x31 + static_cast<int>(i);    // '1'..'3'
                    const int num_vk = 0x61 + static_cast<int>(i);    // NUMPAD1..NUMPAD3
                    const bool down = is_key_down(top_vk) || is_key_down(num_vk);
                    const bool edge = down && !st->replace_digit_was_down[i];
                    st->replace_digit_was_down[i] = down;
                    if (edge) {
                        const vise::NativeHandle new_veh = st->replace_veh;
                        const uint64_t new_hash = st->replace_hash;
                        const std::string new_name = st->replace_name;
                        const std::string old_name = st->saved_cars[i].name;
                        cancel_replace_prompt(*st, false);
                        unpin_slot(*st, inv, i, false, "replaced by new saved car");
                        pin_car_in_slot(*st, inv, i, new_veh, new_hash, new_name, old_name.c_str());
                        replaced = true;
                        break;
                    }
                }
                if (!replaced && st->replace_active) {
                    const bool cancel_down = is_key_down(0x1B) || is_key_down(0x08) || keep_down;
                    const bool cancel_edge = cancel_down && !st->replace_cancel_was_down;
                    st->replace_cancel_was_down = cancel_down;
                    if (cancel_edge) {
                        cancel_replace_prompt(*st, true);
                    }
                }
                // Consume L while prompt is open so it doesn't immediately reopen the prompt.
                (void)st->pending_save_car.exchange(0u, std::memory_order_acq_rel);
            }
        } else if (keep_edge || st->pending_save_car.exchange(0u, std::memory_order_acq_rel) > 0u) {
            toggle_save_current_car(*st, inv);
        }

        // Process menu unpin actions (dismissing any open replace prompt).
        if (st->pending_unpin_all.exchange(0u, std::memory_order_acq_rel) > 0u) {
            cancel_replace_prompt(*st, false);
            unpin_all_slots(*st, inv);
        }
        const uint32_t unpin_mask = st->pending_unpin_mask.exchange(0u, std::memory_order_acq_rel);
        if (unpin_mask != 0u) {
            cancel_replace_prompt(*st, false);
            for (size_t i = 0; i < kMaxSavedCars; ++i) {
                if ((unpin_mask & (1u << i)) != 0u) {
                    unpin_slot(*st, inv, i, true, "unpinned from menu");
                }
            }
        }

        // Manual unlock/tracker commands (always allowed even in missions)
        const bool want_both = st->pending_both.exchange(0u, std::memory_order_acq_rel) > 0u || key_edge;
        const bool want_unlock = st->pending_unlock.exchange(0u, std::memory_order_acq_rel) > 0u;
        const bool want_tracker = st->pending_tracker.exchange(0u, std::memory_order_acq_rel) > 0u;

        if (want_both || want_unlock || want_tracker) {
            const auto veh = current_vehicle(inv);
            if (veh.valid()) {
                st->last_seen_veh = veh;
                if (want_both || want_unlock)
                    queue_unlock(*st, veh, true);
                if (want_both || want_tracker)
                    queue_tracker_removal(*st, veh, true, want_both);
            } else {
                st->last_status = "Not in a vehicle";
                st->menu_dirty = true;
                log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: get into a vehicle first");
                show_toast_str(*st, kAccentWarn, "Not in a vehicle");
            }
        }

        // Periodic polling (~10 Hz): vehicle entry/exit, saved-car auto-lock, stale cleanup & blips
        if (st->poll_accum_s >= kPollIntervalS) {
            st->poll_accum_s = 0.0;

            // Reset mission-toast flag & refresh menu indicator when mission state changes.
            const auto m_active = vise::story::is_mission_active(st->host);
            const bool now_mission = m_active.has_value() && *m_active;
            if (st->last_mission_active != now_mission) {
                if (st->last_mission_active && !now_mission)
                    st->mission_toast_shown = false;
                st->last_mission_active = now_mission;
                st->menu_dirty = true;
            }

            const bool auto_lock_on = st->auto_lock_saved.load(std::memory_order_relaxed);

            // Track saved cars: update position/heading/distance, virtualize if GTA VI culls
            // a parked car far away (keeping its Saved Cars blip!), and respawn it when you return.
            const vise::Vec3 player_pos = saved_car_count(*st) > 0
                                              ? vise::game::Player::local(inv).coords(false)
                                              : vise::Vec3{};
            for (size_t i = 0; i < kMaxSavedCars; ++i) {
                SavedCar& sc = st->saved_cars[i];
                if (!is_slot_occupied(sc))
                    continue;

                if (!sc.is_virtualized) {
                    if (!vehicle_exists(inv, sc.veh)) {
                        if (sc.missing_since_s < 0.0)
                            sc.missing_since_s = st->now_s;
                        if (st->now_s - sc.missing_since_s >= kMissingGraceS) {
                            if (sc.model_hash != 0u) {
                                sc.is_virtualized = true;
                                sc.is_parked = true;
                                sc.veh = {};
                                sc.respawn_stage = 0;
                                sc.respawn_attempts = 0;
                                sc.respawn_cooldown_until_s = st->now_s + 2.0;
                                sc.blip_recreate_count = 0;
                                st->menu_dirty = true;
                                log_fmt(st->host, VISE_LOG_INFO,
                                        "GhostKeys: saved car in slot %zu (%s) culled at %.0fm; keeping blip & will respawn when you return",
                                        i + 1, sc.name.c_str(), static_cast<double>(sc.distance_m));
                            } else {
                                log_fmt(st->host, VISE_LOG_INFO,
                                        "GhostKeys: saved car in slot %zu (%s) no longer exists (no model hash); cleared",
                                        i + 1, sc.name.c_str());
                                if (sc.blip != 0)
                                    remove_blip_safe(*st, inv, sc.blip);
                                release_blip_label(sc.blip_label_hash);
                                sc = SavedCar{};
                                st->menu_dirty = true;
                            }
                        }
                    } else {
                        sc.missing_since_s = -1.0;
                        const vise::game::Entity ent(inv, sc.veh);
                        const vise::Vec3 car_pos = ent.coords(false);
                        const float moved_m = vec3_dist(car_pos, sc.last_pos);
                        sc.last_pos = car_pos;
                        sc.last_heading_rad = ent.heading_rad();
                        sc.distance_m = vec3_dist(player_pos, car_pos);
                        const int bucket = static_cast<int>(sc.distance_m / 5.0f);
                        if (bucket != sc.last_dist_bucket) {
                            sc.last_dist_bucket = bucket;
                            st->menu_dirty = true;
                        }
                        constexpr std::array<int, 7> kDistMilestones = {300, 450, 600, 800, 1000, 1500, 2000};
                        for (int m : kDistMilestones) {
                            if (sc.distance_m >= static_cast<float>(m) && sc.max_dist_milestone_m < m) {
                                sc.max_dist_milestone_m = m;
                                log_fmt(st->host, VISE_LOG_INFO,
                                        "GhostKeys: persistence check — slot %zu (%s) STILL ALIVE at %.0fm!",
                                        i + 1, sc.name.c_str(), static_cast<double>(sc.distance_m));
                            }
                        }
                        const auto stopped_opt = inv.try_call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOPPED, sc.veh);
                        const bool stopped = stopped_opt.has_value() ? *stopped_opt : (moved_m < 0.25f);
                        if (stopped && moved_m < 0.35f) {
                            if (sc.stopped_since_s < 0.0)
                                sc.stopped_since_s = st->now_s;
                            if (st->now_s - sc.stopped_since_s >= 0.45)
                                sc.is_parked = true;
                        } else {
                            sc.stopped_since_s = -1.0;
                            sc.is_parked = false;
                        }
                        if (!auto_lock_on && sc.locked_on_exit) {
                            (void)vise::game::Vehicle(inv, sc.veh).set_doors_locked(kDoorLockUnlocked);
                            sc.locked_on_exit = false;
                            st->menu_dirty = true;
                            log_fmt(st->host, VISE_LOG_INFO,
                                    "GhostKeys: unlocked saved car (%s, slot %zu) after auto-lock disabled",
                                    sc.name.c_str(), i + 1);
                        }
                        if (sc.pending_appearance_verify && st->now_s >= sc.appearance_verify_at_s) {
                            sc.pending_appearance_verify = false;
                            const bool ok = restore_vehicle_appearance(*st, inv, sc, sc.veh, i, true);
                            if (!ok && sc.appearance_retries < 2) {
                                ++sc.appearance_retries;
                                sc.pending_appearance_verify = true;
                                sc.appearance_verify_at_s = st->now_s + 1.0;
                            }
                        }
                    }
                } else {
                    // Virtualized saved car: keep updating distance and respawn when player approaches.
                    sc.distance_m = vec3_dist(player_pos, sc.last_pos);
                    const int bucket = static_cast<int>(sc.distance_m / 5.0f);
                    if (bucket != sc.last_dist_bucket) {
                        sc.last_dist_bucket = bucket;
                        st->menu_dirty = true;
                    }

                    const vise::game::Streaming streaming(inv);
                    if (sc.respawn_stage == 0) {
                        if (sc.distance_m <= kRespawnDistanceM &&
                            st->now_s >= sc.respawn_cooldown_until_s &&
                            sc.respawn_attempts < kMaxRespawnAttempts) {
                            if (streaming.request_model(sc.model_hash)) {
                                sc.model_requested = true;
                                sc.respawn_stage = 1;
                                sc.respawn_started_s = st->now_s;
                                snapshot_nearby_vehicles(inv, sc.last_pos, 20.0f, sc.existing_vehs);
                            } else {
                                sc.respawn_cooldown_until_s = st->now_s + kRespawnRetryCooldownS;
                            }
                        }
                    } else if (sc.respawn_stage == 1) {
                        if (streaming.has_model_loaded(sc.model_hash)) {
                            const auto taken = inv.try_call<int32_t>(
                                kViseCreateVehicleHash, sc.model_hash, sc.last_pos, sc.last_heading_rad);
                            if (taken.has_value() && *taken == 1) {
                                sc.respawn_stage = 2;
                                sc.respawn_started_s = st->now_s;
                            } else if (st->now_s - sc.respawn_started_s > kModelLoadTimeoutS) {
                                release_slot_model(inv, sc);
                                sc.respawn_stage = 0;
                                ++sc.respawn_attempts;
                                sc.respawn_cooldown_until_s = st->now_s + kRespawnRetryCooldownS;
                                log_fmt(st->host, VISE_LOG_WARN,
                                        "GhostKeys: spawn queue timed out for slot %zu (%s)",
                                        i + 1, sc.name.c_str());
                            }
                        } else if (st->now_s - sc.respawn_started_s > kModelLoadTimeoutS) {
                            release_slot_model(inv, sc);
                            sc.respawn_stage = 0;
                            ++sc.respawn_attempts;
                            sc.respawn_cooldown_until_s = st->now_s + kRespawnRetryCooldownS;
                            log_fmt(st->host, VISE_LOG_WARN,
                                    "GhostKeys: model load timed out for slot %zu (%s)",
                                    i + 1, sc.name.c_str());
                        }
                    } else if (sc.respawn_stage == 2) {
                        const vise::NativeHandle vh = find_newly_spawned_vehicle(
                            inv, sc.last_pos, sc.model_hash, sc.existing_vehs);
                        if (vh.valid()) {
                            apply_persistence_flags(*st, inv, vh, i, sc.name, "respawn");
                            const bool app_ok = restore_vehicle_appearance(*st, inv, sc, vh, i, false);
                            sc.pending_appearance_verify = !app_ok;
                            sc.appearance_verify_at_s = st->now_s + 0.5;
                            sc.appearance_retries = app_ok ? 0 : 1;
                            (void)inv.call<bool>(vise::natives::VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY, vh, true, 0, true);
                            (void)apply_unlock(*st, inv, vh);
                            if (auto_lock_on && sc.locked_on_exit) {
                                (void)vise::game::Vehicle(inv, vh).set_doors_locked(kDoorLockLocked);
                            }
                            if (st->auto_remove_tracker.load(std::memory_order_relaxed)) {
                                queue_tracker_removal(*st, vh, false);
                            }
                            release_slot_model(inv, sc);
                            sc.veh = vh;
                            sc.is_virtualized = false;
                            sc.missing_since_s = -1.0;
                            sc.max_dist_milestone_m = 0;
                            sc.respawn_stage = 0;
                            sc.respawn_attempts = 0;
                            sc.is_parked = true;
                            sc.stopped_since_s = st->now_s;
                            sc.blip_recreate_count = 0;
                            st->menu_dirty = true;
                            log_fmt(st->host, VISE_LOG_INFO,
                                    "GhostKeys: respawned saved car in slot %zu (%s) at parked spot",
                                    i + 1, sc.name.c_str());
                            show_toast_fmt(*st, kAccentSaved, "%s Restored (Slot %zu)",
                                           sc.name.c_str(), i + 1);
                        } else if (st->now_s - sc.respawn_started_s > kFindSpawnTimeoutS) {
                            release_slot_model(inv, sc);
                            sc.respawn_stage = 0;
                            ++sc.respawn_attempts;
                            sc.respawn_cooldown_until_s = st->now_s + kRespawnRetryCooldownS;
                            log_fmt(st->host, VISE_LOG_WARN,
                                    "GhostKeys: could not locate respawned car for slot %zu (%s)",
                                    i + 1, sc.name.c_str());
                        }
                    }
                }
            }

            const auto prev_veh = st->last_seen_veh;
            const bool prev_was_seated = st->last_was_seated;
            bool seated = false;
            const auto veh = current_vehicle(inv, &seated);

            // Auto-lock a saved car only if the player was actually seated inside before exiting.
            if (prev_veh.valid() && prev_was_seated &&
                (!veh.valid() || !same_handle(prev_veh, veh))) {
                const int prev_slot = find_saved_slot(*st, prev_veh);
                if (prev_slot >= 0 && auto_lock_on && vehicle_exists(inv, prev_veh)) {
                    cancel_unlock_jobs(*st, prev_veh);
                    SavedCar& sc = st->saved_cars[static_cast<size_t>(prev_slot)];
                    (void)vise::game::Vehicle(inv, prev_veh).set_doors_locked(kDoorLockLocked);
                    sc.locked_on_exit = true;
                    st->menu_dirty = true;
                    log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: auto-locked saved car (%s, slot %d)",
                            sc.name.c_str(), prev_slot + 1);
                    show_toast_fmt(*st, kAccentInfo, "%s Locked", sc.name.c_str());
                }
            }

            if (veh.valid()) {
                // Always unlock the player's own auto-locked saved car as they walk up / enter it.
                const int saved_slot = find_saved_slot(*st, veh);
                if (saved_slot >= 0) {
                    SavedCar& sc = st->saved_cars[static_cast<size_t>(saved_slot)];
                    if (sc.locked_on_exit) {
                        (void)vise::game::Vehicle(inv, veh).set_doors_locked(kDoorLockUnlocked);
                        sc.locked_on_exit = false;
                        st->menu_dirty = true;
                        log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: auto-unlocked saved car (%s, slot %d)",
                                sc.name.c_str(), saved_slot + 1);
                        show_toast_fmt(*st, kAccentInfo, "%s Unlocked", sc.name.c_str());
                    }
                }

                if (!same_handle(veh, st->last_seen_veh)) {
                    st->last_seen_veh = veh;
                    st->last_was_seated = seated;
                    st->last_tracker_state = "Checking...";
                    st->menu_dirty = true;

                    const char* skip_reason = nullptr;
                    if (should_skip_auto_bypass(*st, inv, veh, &skip_reason)) {
                        st->last_status = "Paused (mission safe)";
                        st->last_tracker_state = "Skipped";
                        st->menu_dirty = true;
                        log_fmt(st->host, VISE_LOG_INFO,
                                "GhostKeys: skipped auto-bypass (%s) to protect mission progress",
                                skip_reason ? skip_reason : "mission safe");
                        if (!st->mission_toast_shown) {
                            st->mission_toast_shown = true;
                            show_toast_str(*st, kAccentWarn, "Paused (Mission Safe)");
                        }
                    } else {
                        if (st->auto_unlock.load(std::memory_order_relaxed))
                            queue_unlock(*st, veh, false);
                        if (st->auto_remove_tracker.load(std::memory_order_relaxed))
                            queue_tracker_removal(*st, veh, false);
                    }
                } else if (seated) {
                    st->last_was_seated = true;
                }
            } else if (st->last_seen_veh.valid() || st->last_was_seated) {
                st->last_seen_veh = {};
                st->last_was_seated = false;
                st->last_tracker_state = "N/A";
                st->menu_dirty = true;
            }

            ensure_saved_car_blips(*st, inv);
            tick_pending_blip_removals(*st, inv);

            update_menu_status(*st);
        }

        tick_unlock_jobs(*st, inv);
        tick_tracker_jobs(*st, inv);
    } catch (...) {
        // Never allow C++ exceptions across the VISE C11 ABI boundary.
    }
}

} // namespace

// ---------------------------------------------------------------------------
// VISE ABI exports
// ---------------------------------------------------------------------------

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        const vise::Host api(host);
        if (const auto status = api.check(); status != VISE_OK)
            return status;
        if (g_state.host)
            return VISE_ERR_ALREADY_REGISTERED;
        if (!api.has_capability("script_tick"))
            return VISE_ERR_NOT_SUPPORTED;
        if (const auto status = vise::fill_info(info, kPluginName, kPluginVersion, kPluginAuthor);
            status != VISE_OK) {
            return status;
        }

        g_state.host = api;
        g_state.now_s = 0.0;
        g_state.poll_accum_s = 0.0;
        g_state.logged_offline = false;
        g_state.hotkey_was_down = false;
        g_state.keep_hotkey_was_down = false;
        g_state.mission_toast_shown = false;
        g_state.last_mission_active = false;
        g_state.last_was_seated = false;
        g_state.blip_singleton_detected = false;
        g_state.menu_dirty = true;
        g_state.last_seen_veh = {};
        for (auto& s : g_state.saved_cars)
            s = SavedCar{};
        g_state.custom_map_row_id = 0u;
        g_state.custom_map_row_attempted = false;
        g_state.custom_slot_styles.fill(0u);
        g_state.custom_slot_parents.fill(0u);
        g_state.custom_slot_categories.fill(0u);
        g_state.pending_blip_removals.clear();
        g_state.pending_unlock.store(0u, std::memory_order_relaxed);
        g_state.pending_tracker.store(0u, std::memory_order_relaxed);
        g_state.pending_both.store(0u, std::memory_order_relaxed);
        g_state.pending_save_car.store(0u, std::memory_order_relaxed);
        g_state.pending_unpin_all.store(0u, std::memory_order_relaxed);
        g_state.pending_unpin_mask.store(0u, std::memory_order_relaxed);
        g_state.pending_save_ini.store(0u, std::memory_order_relaxed);
        g_state.pending_reload_ini.store(0u, std::memory_order_relaxed);
        g_state.total_unlocks = 0;
        g_state.total_trackers_removed = 0;
        g_state.last_status = "Ready";
        g_state.last_tracker_state = "N/A";
        g_state.last_pushed_info.clear();
        g_state.last_slot_labels.fill({});
        g_state.unlock_jobs.clear();
        g_state.tracker_jobs.clear();
        g_state.menu_attached = false;
        g_state.menu_gave_up = false;
        g_state.menu_retry_elapsed = 0.0;

        init_ini_path(g_state);
        load_ini(g_state);

        vise_handle_t handle{};
        if (const auto status = api.register_tick(&on_tick, &g_state, &handle); status != VISE_OK) {
            g_state.host = vise::Host{nullptr};
            return status;
        }
        g_state.tick_handle = handle;

        g_state.hud_handle = vise_handle_t{0u, 0u};
        g_state.hud_registered = false;
        g_state.toast_accent.store(0, std::memory_order_relaxed);
        g_state.toast_start_ms.store(0, std::memory_order_relaxed);
        g_state.toast_expire_ms.store(0, std::memory_order_relaxed);
        g_state.replace_expire_ms.store(0, std::memory_order_relaxed);
        g_state.replace_active = false;
        g_state.replace_veh = {};
        g_state.replace_hash = 0;
        g_state.replace_name.clear();
        g_state.replace_digit_was_down.fill(false);
        g_state.replace_cancel_was_down = false;
        {
            std::lock_guard<std::mutex> lock(g_state.toast_mu);
            g_state.toast_buf.fill('\0');
        }
        {
            std::lock_guard<std::mutex> lock(g_state.replace_mu);
            for (auto& line : g_state.replace_lines)
                line.fill('\0');
        }
        if (api.has_capability("overlay_draw")) {
            vise_handle_t hud_h{};
            if (api.register_hud(&on_hud_draw, &g_state, &hud_h) == VISE_OK && vise_handle_valid(hud_h)) {
                g_state.hud_handle = hud_h;
                g_state.hud_registered = true;
            }
        }

        (void)try_attach_menu(g_state);

        log_fmt(api, VISE_LOG_INFO,
                "GhostKeys v%s initialized (mission_safe=%d, auto_unlock=%d, auto_tracker=%d, ext_range=%d, no_cleanup=%d, tracked=%d, stay_alive=%d, hotkey=0x%02X, keep=0x%02X, names=%zu, presets=%zu/%zu)",
                kPluginVersion,
                g_state.mission_safe.load(std::memory_order_relaxed) ? 1 : 0,
                g_state.auto_unlock.load(std::memory_order_relaxed) ? 1 : 0,
                g_state.auto_remove_tracker.load(std::memory_order_relaxed) ? 1 : 0,
                g_state.ext_removal_range.load(std::memory_order_relaxed),
                g_state.disable_cleanup.load(std::memory_order_relaxed) ? 1 : 0,
                g_state.track_for_player.load(std::memory_order_relaxed) ? 1 : 0,
                g_state.stay_alive_timeout.load(std::memory_order_relaxed) ? 1 : 0,
                static_cast<unsigned>(g_state.hotkey_vk.load(std::memory_order_relaxed)),
                static_cast<unsigned>(g_state.keep_hotkey_vk.load(std::memory_order_relaxed)),
                vehicle_names::kVehicleNames.size(),
                tracker_presets::kTrackerPresets.size(),
                tracker_presets::kCleanPresets.size());
        return VISE_OK;
    } catch (...) {
        g_state.host = vise::Host{nullptr};
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g_state.host || (host != nullptr && g_state.host.get() != host))
            return;

        detach_menu(g_state);

        // Best-effort cleanup of saved-car blips while host is still valid.
        const vise::game::NativeInvoker inv(g_state.host);
        if (inv.ready()) {
            const vise::game::Map map(inv);
            for (auto& s : g_state.saved_cars) {
                release_slot_model(inv, s);
                if (s.blip != 0 && map.does_blip_exist(s.blip)) {
                    (void)map.remove_blip(s.blip);
                }
                release_blip_label(s.blip_label_hash);
                s = SavedCar{};
            }
            for (auto& p : g_state.pending_blip_removals) {
                if (p.blip != 0 && map.does_blip_exist(p.blip)) {
                    (void)map.remove_blip(p.blip);
                }
            }
        } else {
            for (auto& s : g_state.saved_cars)
                s = SavedCar{};
        }
        g_state.pending_blip_removals.clear();

        g_state.replace_expire_ms.store(0, std::memory_order_relaxed);
        g_state.replace_active = false;
        release_custom_slot_styles(g_state);
        if (vise_handle_valid(g_state.hud_handle)) {
            (void)g_state.host.unregister_hud(g_state.hud_handle);
            g_state.hud_handle = vise_handle_t{0u, 0u};
            g_state.hud_registered = false;
        }

        if (vise_handle_valid(g_state.tick_handle)) {
            (void)g_state.host.unregister_tick(g_state.tick_handle);
            g_state.tick_handle = vise_handle_t{0u, 0u};
        }

        g_state.unlock_jobs.clear();
        g_state.tracker_jobs.clear();
        g_state.host.log(VISE_LOG_INFO, "GhostKeys: shutdown complete");
        g_state.host = vise::Host{nullptr};
    } catch (...) {
        g_state.host = vise::Host{nullptr};
    }
}
