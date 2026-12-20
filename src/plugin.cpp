// GhostKeys.asi — Standalone VISE C++20 plugin for GTA VI (1.0.2.1)
// Compatible with larp-more-better (CNF/LMB) and any VISE host runtime (ABI 1.1+).
//
// Features (ported from ACDevkit/Kerosene src/nokey.cpp & src/trackers.cpp):
//   1. No Key Needed (Key Cloner bypass):
//        - VEHICLE::SET_VEHICLE_DOORS_LOCKED   (0xF8A2AA2669087595) -> 1 (unlocked)
//        - VEHICLE::_SET_VEHICLE_NEEDS_KEYS    (0xE0EF4FFB6A7C23C7) -> false (clears bit 13)
//        - VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS (0xEF7185CF3B34C7C6) -> false (clears bit 12)
//        - Optional: VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED (0xE645C63385285F13) -> false
//      Re-applied at 0.0 s, 1.0 s, and 4.0 s after vehicle entry.
//
//   2. Remove Tracker:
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
//   3. Session Car Pin (Save / Unsave):
//        - Toggles ENTITY::SET_ENTITY_AS_MISSION_ENTITY / SET_ENTITY_AS_NO_LONGER_NEEDED
//        - Displays a compact top-center HUD toast pill ("Current Car Saved" /
//          "Current Car Unsaved" / "Not in a vehicle") via VISE register_hud
//          (falls back to vise::subtitle::show when the overlay is unavailable).
//
// Controls & UI:
//   - Automatic mode defaults ON for unlock and tracker removal (~10 Hz vehicle entry poll).
//   - Manual unlock/tracker hotkey defaults to J (VK 0x4A; avoids CoastlineSpeedometer K,
//     larp F2/F5-F10/F12, and Kerosene F1/F3/F4/F11).
//   - Session car pin hotkey defaults to L (VK 0x4C).
//   - Optional config persistence via GhostKeys.ini next to GhostKeys.asi.
//   - Optional submenu inside vise-menu.asi ("Extensions & Custom Menus") when loaded.

#include <vise.hpp>
#include <vise_builtins.hpp>
#include <vise_game.hpp>

#include "tracker_presets.hpp"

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

} // extern "C"

namespace {

constexpr const char* kPluginName    = "GhostKeys";
constexpr const char* kPluginVersion = "1.0.0";
constexpr const char* kPluginAuthor  = "Standalone";
constexpr const char* kSubmenuId     = "ghost_keys";

// Verified GTA VI 1.0.2.1 constants (cross-checked against vise_game.hpp & vise_natives.hpp)
constexpr int32_t  kDefaultHotkeyVk      = 0x4A; // 'J' (avoids CoastlineSpeedometer 'K')
constexpr int32_t  kDefaultKeepHotkeyVk  = 0x4C; // 'L' (lock/save car for session)
constexpr int32_t  kDoorLockUnlocked     = vise::game::Vehicle::kDoorLockUnlocked;
constexpr uint32_t kTrackerSlotHash      = vise::game::Vehicle::kModSlotTracker; // 0x8C570222
constexpr std::array<uint32_t, 5> kTrackerItemHashes = {
    vise::game::Vehicle::kModTrackerBasic,     // 0x8BC8BE8D
    0x3A402C7Eu,                                // integrated_tracker
    vise::game::Vehicle::kModTrackerAdvanced,  // 0xBCD8A25F
    vise::game::Vehicle::kModTrackerMilitary,  // 0x6CFDDD3E
    0x2147F71Cu,                                // fifth tracker hash listed by VISE
};

// Timings matching ACDevkit/Kerosene (nokey.cpp & trackers.cpp)
constexpr std::array<double, 3> kUnlockScheduleS = {0.0, 1.0, 4.0};
constexpr double kTrackerInitDelayS  = 0.10;
constexpr double kTrackerRetryDelayS = 0.25;
constexpr double kTrackerLate1DelayS = 1.50;
constexpr double kTrackerLate2DelayS = 3.50; // 5.0 s total after removal
constexpr int    kTrackerMaxRemoves  = 4;
constexpr size_t kMaxJobs            = 16;
constexpr double kPollIntervalS      = 0.10;

// Compile-time verification that SDK native hashes match expected 1.0.2.1 hashes.
static_assert(vise::natives::VEHICLE::SET_VEHICLE_DOORS_LOCKED == 0xF8A2AA2669087595ULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_NEEDS_KEYS == 0xE0EF4FFB6A7C23C7ULL);
static_assert(vise::natives::VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS == 0xEF7185CF3B34C7C6ULL);
static_assert(vise::natives::VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED == 0xE645C63385285F13ULL);
static_assert(vise::natives::VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE == 0xBAF45734DD937C4EULL);
static_assert(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE == 0x5F92584040AFFA8BULL);
static_assert(vise::natives::VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE == 0xA94B764BC661FD57ULL);
static_assert(vise::natives::VEHICLE::_GET_POSSIBLE_PRESETS_FOR_VEHICLE == 0xC16C62D9131B10A7ULL);
static_assert(vise::natives::VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH == 0x6641A3E95C5A9BCFULL);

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
    bool told = false;
};

struct TrackerLook {
    bool known = false;
    uint32_t item = 0;
    bool from_items = false;
};

struct PluginState {
    vise::Host host{nullptr};
    vise_handle_t tick_handle{};
    vise_handle_t hud_handle{};
    bool hud_registered = false;

    // Compact HUD toast state (shared between tick and overlay render thread)
    std::atomic<int32_t> toast_kind{0};      // 0=none, 1=Saved, 2=Unsaved, 3=Not in vehicle
    std::atomic<int64_t> toast_start_ms{0};
    std::atomic<int64_t> toast_expire_ms{0};

    // Persistent settings (mirrored to atomics for menu-thread safety)
    std::atomic<bool> auto_unlock{true};
    std::atomic<bool> auto_remove_tracker{true};
    std::atomic<bool> clear_hotwire{false};
    std::atomic<bool> preset_fallback{false};
    std::atomic<int32_t> hotkey_vk{kDefaultHotkeyVk};
    std::atomic<int32_t> keep_hotkey_vk{kDefaultKeepHotkeyVk};

    // Pending one-shot commands from menu callbacks
    std::atomic<uint32_t> pending_unlock{0};
    std::atomic<uint32_t> pending_tracker{0};
    std::atomic<uint32_t> pending_both{0};
    std::atomic<uint32_t> pending_save{0};

    // Script-tick state
    double now_s = 0.0;
    double poll_accum_s = 0.0;
    bool logged_offline = false;
    bool hotkey_was_down = false;
    bool keep_hotkey_was_down = false;
    vise::NativeHandle last_seen_veh{};
    vise::NativeHandle kept_veh{};
    uint32_t total_unlocks = 0;
    uint32_t total_trackers_removed = 0;
    std::string last_status = "Ready";
    std::string last_tracker_state = "N/A";
    std::string last_pushed_info;
    std::vector<UnlockJob> unlock_jobs;
    std::vector<TrackerJob> tracker_jobs;

    // Optional vise-menu.asi extension
    const vise_menu_ext_v1* menu_ext = nullptr;
    vise_menu_ext_handle_t submenu_handle = 0;
    std::vector<vise_menu_ext_handle_t> item_handles;
    vise_menu_ext_handle_t info_handle = 0;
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

constexpr int32_t kToastNone         = 0;
constexpr int32_t kToastSaved        = 1;
constexpr int32_t kToastUnsaved      = 2;
constexpr int32_t kToastNotInVehicle = 3;
constexpr int64_t kToastDurationMs   = 2200;

int64_t monotonic_ms() noexcept
{
#ifdef _WIN32
    return static_cast<int64_t>(::GetTickCount64());
#else
    return 0;
#endif
}

const char* toast_text(int32_t kind) noexcept
{
    switch (kind) {
    case kToastSaved:        return "Current Car Saved";
    case kToastUnsaved:      return "Current Car Unsaved";
    case kToastNotInVehicle: return "Not in a vehicle";
    default:                 return nullptr;
    }
}

void show_toast(PluginState& st, int32_t kind) noexcept
{
    const char* text = toast_text(kind);
    if (!text)
        return;
    if (st.hud_registered) {
        const int64_t now = monotonic_ms();
        st.toast_kind.store(kind, std::memory_order_relaxed);
        st.toast_start_ms.store(now, std::memory_order_relaxed);
        st.toast_expire_ms.store(now + kToastDurationMs, std::memory_order_release);
        return;
    }
    // Fallback if DX12 overlay is unavailable (still smaller than _SHOW_HINT box)
    (void)vise::subtitle::show(st.host, text, static_cast<int32_t>(kToastDurationMs));
}

void VISE_CALL on_hud_draw(void* user, const vise_draw_api_v1* draw)
{
    try {
        auto* st = static_cast<PluginState*>(user);
        if (!st || !draw || !draw->draw_rect || !draw->draw_rect_outline ||
            draw->viewport_width <= 0.0f || draw->viewport_height <= 0.0f) {
            return;
        }
        const int64_t expire = st->toast_expire_ms.load(std::memory_order_acquire);
        if (expire == 0)
            return;
        const int64_t now = monotonic_ms();
        if (now >= expire) {
            st->toast_expire_ms.store(0, std::memory_order_release);
            return;
        }
        const int32_t kind = st->toast_kind.load(std::memory_order_relaxed);
        const char* text = toast_text(kind);
        if (!text)
            return;

        const int64_t elapsed = now - st->toast_start_ms.load(std::memory_order_relaxed);
        const int64_t remaining = expire - now;
        float alpha = 1.0f;
        if (elapsed < 120) {
            alpha = std::clamp(static_cast<float>(elapsed) / 120.0f, 0.0f, 1.0f);
        } else if (remaining < 400) {
            alpha = std::clamp(static_cast<float>(remaining) / 400.0f, 0.0f, 1.0f);
        }

        const vise_str_view_t view{text, std::strlen(text)};
        const bool has_px = draw->size >= offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*) &&
                            draw->draw_text_px != nullptr && draw->measure_text_px != nullptr;
        float tw = 0.0f;
        float th = 0.0f;
        constexpr float kFontPx = 18.0f;
        constexpr float kFontScale = 1.0f;
        if (has_px) {
            draw->measure_text_px(draw->ctx, view, kFontPx, VISE_TEXT_WEIGHT_SEMIBOLD, &tw, &th);
        } else if (draw->measure_text) {
            draw->measure_text(draw->ctx, view, kFontScale, &tw, &th);
        } else {
            tw = static_cast<float>(view.len) * 9.0f;
            th = 18.0f;
        }
        if (tw <= 0.0f || th <= 0.0f)
            return;

        constexpr float kPadX = 14.0f;
        constexpr float kPadY = 7.0f;
        const float box_w = tw + kPadX * 2.0f;
        const float box_h = th + kPadY * 2.0f;
        const float x = (draw->viewport_width - box_w) * 0.5f;
        const float y = 26.0f;

        // Accent color: green = saved, amber = unsaved, gray = warning
        float ar = 0.65f, ag = 0.68f, ab = 0.72f;
        if (kind == kToastSaved) {
            ar = 0.30f; ag = 0.85f; ab = 0.48f;
        } else if (kind == kToastUnsaved) {
            ar = 0.95f; ag = 0.68f; ab = 0.28f;
        }

        draw->draw_rect(draw->ctx, x, y, box_w, box_h, 0.06f, 0.07f, 0.09f, 0.82f * alpha, 8.0f);
        draw->draw_rect_outline(draw->ctx, x, y, box_w, box_h, ar, ag, ab, 0.70f * alpha, 8.0f, 1.25f);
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

void load_ini(PluginState& st) noexcept
{
#ifdef _WIN32
    if (!st.has_ini_path)
        return;
    const wchar_t* sec = L"GhostKeys";
    st.auto_unlock.store(
        ::GetPrivateProfileIntW(sec, L"auto_unlock", 1, st.ini_path) != 0,
        std::memory_order_relaxed);
    st.auto_remove_tracker.store(
        ::GetPrivateProfileIntW(sec, L"auto_remove_tracker", 1, st.ini_path) != 0,
        std::memory_order_relaxed);
    st.clear_hotwire.store(
        ::GetPrivateProfileIntW(sec, L"clear_hotwire", 0, st.ini_path) != 0,
        std::memory_order_relaxed);
    st.preset_fallback.store(
        ::GetPrivateProfileIntW(sec, L"preset_fallback", 0, st.ini_path) != 0,
        std::memory_order_relaxed);

    wchar_t vk_buf[32]{};
    ::GetPrivateProfileStringW(sec, L"hotkey_vk", L"0x4A", vk_buf, 32, st.ini_path);
    wchar_t* end = nullptr;
    const unsigned long parsed = std::wcstoul(vk_buf, &end, 0);
    if (end != vk_buf && parsed >= 1 && parsed <= 254) {
        st.hotkey_vk.store(static_cast<int32_t>(parsed), std::memory_order_relaxed);
    }

    wchar_t keep_buf[32]{};
    ::GetPrivateProfileStringW(sec, L"keep_hotkey_vk", L"0x4C", keep_buf, 32, st.ini_path);
    wchar_t* keep_end = nullptr;
    const unsigned long keep_parsed = std::wcstoul(keep_buf, &keep_end, 0);
    if (keep_end != keep_buf && keep_parsed >= 1 && keep_parsed <= 254) {
        st.keep_hotkey_vk.store(static_cast<int32_t>(keep_parsed), std::memory_order_relaxed);
    }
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
    ::WritePrivateProfileStringW(
        sec, L"auto_unlock", st.auto_unlock.load(std::memory_order_relaxed) ? L"1" : L"0", st.ini_path);
    ::WritePrivateProfileStringW(
        sec, L"auto_remove_tracker",
        st.auto_remove_tracker.load(std::memory_order_relaxed) ? L"1" : L"0", st.ini_path);
    ::WritePrivateProfileStringW(
        sec, L"clear_hotwire", st.clear_hotwire.load(std::memory_order_relaxed) ? L"1" : L"0", st.ini_path);
    ::WritePrivateProfileStringW(
        sec, L"preset_fallback", st.preset_fallback.load(std::memory_order_relaxed) ? L"1" : L"0", st.ini_path);
    wchar_t vk_buf[16]{};
    std::swprintf(vk_buf, 16, L"0x%02X", static_cast<unsigned>(st.hotkey_vk.load(std::memory_order_relaxed)));
    ::WritePrivateProfileStringW(sec, L"hotkey_vk", vk_buf, st.ini_path);
    wchar_t keep_buf[16]{};
    std::swprintf(keep_buf, 16, L"0x%02X", static_cast<unsigned>(st.keep_hotkey_vk.load(std::memory_order_relaxed)));
    ::WritePrivateProfileStringW(sec, L"keep_hotkey_vk", keep_buf, st.ini_path);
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
        // Require any readable page protection bit.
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
// Vehicle helpers (script tick only)
// ---------------------------------------------------------------------------

bool vehicle_exists(const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    return veh.valid() && vise::game::Vehicle(inv, veh).exists();
}

vise::NativeHandle current_vehicle(const vise::game::NativeInvoker& inv) noexcept
{
    const auto ped = vise::game::Player::local(inv).ped();
    if (!ped.valid())
        return {};
    const auto ped_h = ped.handle();
    const auto in_veh = inv.call<vise::NativeHandle>(
        vise::natives::PED::GET_VEHICLE_PED_IS_USING, ped_h, false);
    if (vehicle_exists(inv, in_veh))
        return in_veh;
    const auto ent_veh = inv.call<vise::NativeHandle>(
        vise::natives::PED::GET_VEHICLE_PED_IS_USING, ped_h, true);
    if (vehicle_exists(inv, ent_veh))
        return ent_veh;
    return {};
}

// ---------------------------------------------------------------------------
// Feature 1: Unlock / Key Cloner bypass
// ---------------------------------------------------------------------------

bool apply_unlock(const vise::game::NativeInvoker& inv, vise::NativeHandle veh) noexcept
{
    if (!vehicle_exists(inv, veh))
        return false;
    const vise::game::Vehicle v(inv, veh);
    const bool ok_lock = v.set_doors_locked(kDoorLockUnlocked);
    const bool ok_a = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_NEEDS_KEYS, veh, false);
    const bool ok_b = inv.invoke_void(vise::natives::VEHICLE::_SET_VEHICLE_NEVER_UNLOCKS, veh, false);
    if (g_state.clear_hotwire.load(std::memory_order_relaxed)) {
        (void)inv.invoke_void(vise::natives::VEHICLE::SET_VEHICLE_NEEDS_TO_BE_HOTWIRED, veh, false);
    }
    return ok_lock && ok_a && ok_b;
}

void queue_unlock(PluginState& st, vise::NativeHandle veh, bool loud)
{
    if (!veh.valid())
        return;
    st.unlock_jobs.erase(
        std::remove_if(st.unlock_jobs.begin(), st.unlock_jobs.end(),
                       [&](const UnlockJob& j) { return same_handle(j.veh, veh); }),
        st.unlock_jobs.end());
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

void queue_tracker_removal(PluginState& st, vise::NativeHandle veh, bool loud)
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
            const bool ok = apply_unlock(inv, j.veh);
            if (j.next_idx == 0) {
                if (ok) {
                    ++st.total_unlocks;
                    st.last_status = "Unlocked (no key needed)";
                    log_fmt(st.host, VISE_LOG_INFO,
                            "GhostKeys: %s",
                            j.loud ? "vehicle unlocked manually (key cloner bypassed)"
                                   : "vehicle unlocked (lock=1, immobilizer cleared)");
                } else {
                    st.last_status = "Unlock failed";
                    log_fmt(st.host, VISE_LOG_WARN, "GhostKeys: unlock failed (natives unavailable)");
                }
            }
            ++j.next_idx;
            if (!ok || j.next_idx >= kUnlockScheduleS.size())
                done = true;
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
            TrackerLook l = look_tracker(inv, j.veh);
            if (l.from_items)
                j.saw_in_items = true;
            if (!l.known && j.saw_in_items && j.step != 0)
                l.known = true;
            const bool tracked = l.item != 0u;

            if (same_handle(j.veh, st.last_seen_veh)) {
                if (!l.known) {
                    st.last_tracker_state = "Unknown";
                } else if (tracked) {
                    std::array<char, 32> hex{};
                    std::snprintf(hex.data(), hex.size(), "Fitted (0x%08X)", l.item);
                    st.last_tracker_state = hex.data();
                } else {
                    st.last_tracker_state = "None";
                }
            }

            if (j.step == 0 || j.step == 2) {
                if (l.known && !tracked) {
                    if (j.step == 0 && j.loud && !j.told) {
                        st.last_status = "No tracker fitted";
                        log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: no tracker fitted");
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
                    if (!j.told) {
                        log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s", st.last_status.c_str());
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
                } else if (tracked && j.removes < 3) {
                    (void)remove_tracker_items(inv, j.veh, l.item);
                    ++j.removes;
                    j.at = st.now_s + 0.50;
                } else {
                    if (tracked) {
                        std::array<char, 64> msg{};
                        std::snprintf(msg.data(), msg.size(), "Tracker refused (0x%08X)", l.item);
                        st.last_status = msg.data();
                        log_fmt(st.host, VISE_LOG_WARN, "GhostKeys: %s", st.last_status.c_str());
                    } else {
                        st.last_status = j.swaps > 0 ? "Preset swap done (unverified)"
                                                     : "Remove tracker sent (unverified)";
                        log_fmt(st.host, VISE_LOG_INFO, "GhostKeys: %s", st.last_status.c_str());
                    }
                    done = true;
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

void VISE_CALL on_toggle_auto_unlock(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->auto_unlock.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_auto_tracker(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->auto_remove_tracker.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_hotwire(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->clear_hotwire.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save.fetch_add(1u, std::memory_order_release);
    }
}

void VISE_CALL on_toggle_preset_fallback(void* user, int32_t enabled)
{
    if (auto* st = static_cast<PluginState*>(user)) {
        st->preset_fallback.store(enabled != 0, std::memory_order_relaxed);
        st->pending_save.fetch_add(1u, std::memory_order_release);
    }
}

void update_menu_status(PluginState& st) noexcept
{
    if (!st.menu_attached || st.info_handle == 0 || !st.menu_ext)
        return;
    const vise_menu_ext_v1* ext = resolve_menu_ext();
    if (!ext || ext != st.menu_ext || !has_info_api(ext))
        return;
    std::array<char, 160> buf{};
    std::snprintf(buf.data(), buf.size(), "%s | Tracker: %s | %u unlocked, %u removed",
                  st.last_status.c_str(), st.last_tracker_state.c_str(),
                  st.total_unlocks, st.total_trackers_removed);
    if (st.last_pushed_info != buf.data()) {
        st.last_pushed_info = buf.data();
        ext->set_info_text(st.info_handle, st.last_pushed_info.c_str());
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
            "Unlock cars without the Key Cloner and remove vehicle trackers.", &sub) != VISE_OK ||
        sub == 0) {
        return false;
    }

    st.menu_ext = ext;
    st.submenu_handle = sub;
    st.item_handles.clear();

    auto track = [&](vise_menu_ext_handle_t h) {
        if (h != 0)
            st.item_handles.push_back(h);
    };

    vise_menu_ext_handle_t h = 0;
    if (has_info_api(ext) &&
        ext->register_info(kSubmenuId, "Status", "Ready", &h) == VISE_OK) {
        st.info_handle = h;
        track(h);
    }
    if (ext->register_action(
            kSubmenuId, "Unlock + Remove Tracker",
            "Immediately unlock the current vehicle and strip its tracker (default hotkey: J).",
            &on_action_both, &st, &h) == VISE_OK) {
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
    if (ext->register_toggle(
            kSubmenuId, "Auto Unlock (Bypass Key Cloner)",
            "Automatically unlock cars when entering them.",
            st.auto_unlock.load(std::memory_order_relaxed) ? 1 : 0,
            &on_toggle_auto_unlock, &st, &h) == VISE_OK) {
        track(h);
    }
    if (ext->register_toggle(
            kSubmenuId, "Auto Remove Tracker",
            "Automatically remove trackers when entering cars.",
            st.auto_remove_tracker.load(std::memory_order_relaxed) ? 1 : 0,
            &on_toggle_auto_tracker, &st, &h) == VISE_OK) {
        track(h);
    }
    if (ext->register_toggle(
            kSubmenuId, "Also Clear Hotwire Flag",
            "Also call SET_VEHICLE_NEEDS_TO_BE_HOTWIRED(veh, false).",
            st.clear_hotwire.load(std::memory_order_relaxed) ? 1 : 0,
            &on_toggle_hotwire, &st, &h) == VISE_OK) {
        track(h);
    }
    if (ext->register_toggle(
            kSubmenuId, "Preset Swap Fallback",
            "Apply a tracker-free preset if direct tracker removal is refused.",
            st.preset_fallback.load(std::memory_order_relaxed) ? 1 : 0,
            &on_toggle_preset_fallback, &st, &h) == VISE_OK) {
        track(h);
    }

    st.menu_attached = true;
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
    st.info_handle = 0;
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
                        "GhostKeys: vise-menu.asi not detected; running headless (hotkey=0x%02X)",
                        static_cast<unsigned>(st->hotkey_vk.load(std::memory_order_relaxed)));
            }
        }

        if (st->pending_save.exchange(0u, std::memory_order_acq_rel) > 0u) {
            save_ini(*st);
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
            return;
        }

        // Rising-edge manual hotkey check
        const bool key_down = is_key_down(st->hotkey_vk.load(std::memory_order_relaxed));
        const bool key_edge = key_down && !st->hotkey_was_down;
        st->hotkey_was_down = key_down;

        // Rising-edge keep/release car hotkey (default: L = 0x4C)
        const bool keep_down = is_key_down(st->keep_hotkey_vk.load(std::memory_order_relaxed));
        const bool keep_edge = keep_down && !st->keep_hotkey_was_down;
        st->keep_hotkey_was_down = keep_down;

        if (keep_edge) {
            auto release_kept = [&](const char* reason, bool notify) {
                if (!st->kept_veh.valid())
                    return;
                if (vehicle_exists(inv, st->kept_veh)) {
                    alignas(16) vise::NativeHandle h = st->kept_veh;
                    (void)inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED, &h);
                }
                st->kept_veh = {};
                st->last_status = "Car released";
                log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: %s", reason);
                if (notify) {
                    show_toast(*st, kToastUnsaved);
                }
            };

            const auto veh = current_vehicle(inv);
            if (veh.valid()) {
                if (st->kept_veh.valid() && same_handle(veh, st->kept_veh)) {
                    release_kept("kept car released (can despawn normally)", true);
                } else {
                    if (st->kept_veh.valid()) {
                        release_kept("previous kept car released", false);
                    }
                    alignas(16) vise::NativeHandle h = veh;
                    (void)inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_AS_MISSION_ENTITY, h, true, true);
                    st->kept_veh = veh;
                    st->last_status = "Car pinned (session)";
                    log_fmt(st->host, VISE_LOG_INFO,
                            "GhostKeys: car pinned for this session (press L again to release)");
                    show_toast(*st, kToastSaved);
                }
            } else if (st->kept_veh.valid()) {
                release_kept("kept car released (on foot)", true);
            } else {
                st->last_status = "Not in a vehicle";
                log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: get into a vehicle to pin it");
                show_toast(*st, kToastNotInVehicle);
            }
        }

        // Clear stale kept handle if the vehicle was destroyed or deleted
        if (st->kept_veh.valid() && st->poll_accum_s >= kPollIntervalS && !vehicle_exists(inv, st->kept_veh)) {
            st->kept_veh = {};
            log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: kept car no longer exists; cleared");
        }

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
                    queue_tracker_removal(*st, veh, true);
            } else {
                st->last_status = "Not in a vehicle";
                log_fmt(st->host, VISE_LOG_INFO, "GhostKeys: get into a vehicle first");
            }
        }

        // Periodic vehicle entry detection (~10 Hz)
        if (st->poll_accum_s >= kPollIntervalS) {
            st->poll_accum_s = 0.0;
            const auto veh = current_vehicle(inv);
            if (veh.valid()) {
                if (!same_handle(veh, st->last_seen_veh)) {
                    st->last_seen_veh = veh;
                    st->last_tracker_state = "Checking...";
                    if (st->auto_unlock.load(std::memory_order_relaxed))
                        queue_unlock(*st, veh, false);
                    if (st->auto_remove_tracker.load(std::memory_order_relaxed))
                        queue_tracker_removal(*st, veh, false);
                }
            } else {
                st->last_seen_veh = {};
                st->last_tracker_state = "N/A";
            }
        }

        tick_unlock_jobs(*st, inv);
        tick_tracker_jobs(*st, inv);
        update_menu_status(*st);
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
        g_state.last_seen_veh = {};
        g_state.total_unlocks = 0;
        g_state.total_trackers_removed = 0;
        g_state.last_status = "Ready";
        g_state.last_tracker_state = "N/A";
        g_state.last_pushed_info.clear();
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
        g_state.toast_kind.store(kToastNone, std::memory_order_relaxed);
        g_state.toast_start_ms.store(0, std::memory_order_relaxed);
        g_state.toast_expire_ms.store(0, std::memory_order_relaxed);
        if (api.has_capability("overlay_draw")) {
            vise_handle_t hud_h{};
            if (api.register_hud(&on_hud_draw, &g_state, &hud_h) == VISE_OK && vise_handle_valid(hud_h)) {
                g_state.hud_handle = hud_h;
                g_state.hud_registered = true;
            }
        }

        (void)try_attach_menu(g_state);

        log_fmt(api, VISE_LOG_INFO,
                "GhostKeys v%s initialized (auto_unlock=%d, auto_tracker=%d, hotkey=0x%02X, presets=%zu/%zu)",
                kPluginVersion,
                g_state.auto_unlock.load(std::memory_order_relaxed) ? 1 : 0,
                g_state.auto_remove_tracker.load(std::memory_order_relaxed) ? 1 : 0,
                static_cast<unsigned>(g_state.hotkey_vk.load(std::memory_order_relaxed)),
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
