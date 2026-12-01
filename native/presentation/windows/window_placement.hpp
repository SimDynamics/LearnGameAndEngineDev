#pragma once

#include "core/lesson_state.hpp"
#include <windows.h>
#include <optional>
#include <span>
#include <string>

namespace lgaed::presentation {
struct WindowMonitor {
    std::string device;
    RECT bounds{};
    RECT work{};
    bool primary=false;
};
struct SavedWindowPlacement {
    std::string monitor;
    // Physical-pixel offsets within the saved monitor's work area. They are
    // independent of the desktop origin and may be negative before clamping.
    RECT normal{};
    RECT monitor_bounds{};
    UINT dpi=96;
    bool maximized=false;
};
struct ResolvedWindowPlacement {
    std::size_t monitor_index=0;
    // Win32 workspace coordinates, for SetWindowPlacement (not SetWindowPos).
    WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
};
[[nodiscard]] std::optional<SavedWindowPlacement> load_window_placement(const state::StateData&);
void save_window_placement(state::StateData&,const SavedWindowPlacement&);
[[nodiscard]] std::optional<SavedWindowPlacement> capture_window_placement(HWND root,bool previously_maximized=false);
// Pure placement policy, also exercised with synthetic multi-monitor layouts.
[[nodiscard]] std::optional<ResolvedWindowPlacement> resolve_window_placement(
    const SavedWindowPlacement&,std::span<const WindowMonitor>,UINT target_dpi);
// Moves an initially hidden root onto its saved/available monitor, obtains that
// HWND's current DPI and prepares its final normal/maximized placement. Does not
// show or activate it. Apply the returned value with SetWindowPlacement once.
[[nodiscard]] std::optional<WINDOWPLACEMENT> prepare_window_placement(HWND root,const state::StateData&);
}
