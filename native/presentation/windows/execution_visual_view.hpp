#pragma once

#include "presentation/windows/simulation_view.hpp"

namespace lgaed::presentation {
bool is_execution_visual(curriculum::SimulationViewMode mode);

class ExecutionVisualView {
public:
    ExecutionVisualView(HWND parent,const curriculum::SimulationSpec&,SimulationCallbacks);
    ~ExecutionVisualView();
    [[nodiscard]] HWND window() const;
    [[nodiscard]] int height_for_width(int width);
    void set_text_scale(int percentage);
    [[nodiscard]] std::vector<SimulationReadingRegion> reading_regions() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
