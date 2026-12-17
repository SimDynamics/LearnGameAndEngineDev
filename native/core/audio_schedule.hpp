#pragma once
#include "core/catalog.hpp"
#include <optional>
#include <span>

namespace lgaed::narration {
struct CurriculumAudioPage {
    curriculum::CatalogLocation location;
    std::filesystem::path asset;
    std::size_t page = 0;
    std::string language;
    // A conservative source scan token, not the final page/audio identity.
    // The worker's canonical page plan decides whether PCM really changes.
    std::string source_revision;
    std::string page_id;
    std::string reading_context="auto";
    bool operator==(const CurriculumAudioPage&) const = default;
};
// The foreground owns a concrete open page. From the selected catalogue level,
// finish the route in curricular order, wrap within it, then visit other routes.
// Only the home screen uses the saved turn. Cache hits consume no turn.
[[nodiscard]] std::vector<std::size_t> audio_schedule(std::span<const CurriculumAudioPage>,
    const curriculum::CatalogLocation&,std::optional<std::size_t> current_page,
    std::string_view next_route="programming");
}
