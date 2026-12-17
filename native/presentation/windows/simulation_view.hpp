#pragma once

#include "core/simulation.hpp"
#include "core/text_semantics.hpp"
#include <windows.h>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lgaed::presentation {

struct SimulationCallbacks {
    std::function<void()> changed;
    std::function<void()> layout_changed;
    std::function<std::optional<LRESULT>(HWND,UINT,WPARAM,LPARAM)> passive_gesture;
    // Table cells have fresh RichEdit formatting after a responsive layout change.
    std::function<void(HWND)> table_formatted;
};
enum class StepCardReadingScript { current, with_console_output, with_labels, with_repeated_variables };
struct SimulationReadingRegion {
    std::string key,source_text;
    HWND target = nullptr;
    bool passive_label = false;
    // Native UTF-16 intervals whose concatenation is the spoken source.
    // An empty list uses the full control.
    std::vector<std::pair<std::size_t,std::size_t>> spoken_ranges{};
    bool read_as_text=false;
    std::optional<curriculum::TextSemantics> text_semantics{};
    // The same spoken column prefix is displayed inline only in stacked layout.
    std::size_t column_prefix_length=0;
};

// The native view selects immutable states calculated by the core model.
// Exploration changes neither exercise responses nor lesson achievements.
class SimulationView {
public:
    SimulationView(HWND parent,const curriculum::SimulationSpec& spec,std::string locale,
        SimulationCallbacks callbacks = {},
        const std::map<std::string,curriculum::TextSemantics>& semantics = {});
    ~SimulationView();
    SimulationView(const SimulationView&) = delete;
    SimulationView& operator=(const SimulationView&) = delete;
    [[nodiscard]] HWND window() const;
    [[nodiscard]] int height_for_width(int width);
    void set_text_scale(int percentage);
    [[nodiscard]] std::size_t step_index() const;
    [[nodiscard]] std::size_t step_count() const;
    [[nodiscard]] bool go_to_step(std::size_t index,bool notify_change=true);
    // Current array-cell geometry; read-only for native hit tests.
    [[nodiscard]] std::optional<RECT> cell_bounds_in_canvas(std::size_t index) const;
    // Currently visible histogram card for the ORIGINAL group index (not
    // its filtered slot); clipped to the scrolled chart viewport.
    [[nodiscard]] std::optional<RECT> frequency_card_bounds_in_canvas(
        std::size_t group_index) const;
    void reset();
    // Older card scripts are used only to identify saved bookmarks.
    [[nodiscard]] std::vector<SimulationReadingRegion> reading_regions(
        StepCardReadingScript script=StepCardReadingScript::current) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lgaed::presentation
