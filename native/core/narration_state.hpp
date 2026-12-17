#pragma once
#include "core/lesson_state.hpp"
#include "core/text_semantics.hpp"
#include <optional>
#include <vector>

namespace lgaed::narration {
inline constexpr const char* resume_domain="lesson_narration_resume_bounded_v1";
// Optional Windows evidence for the current segment in the same bounded slot.
// A zero prefix identifies an explicit preview without crediting any audio.
inline constexpr std::string_view passage_binding="passage-v2";
struct HeardPrefix {
    std::string fingerprint;
    std::int64_t microseconds=0,duration_microseconds=0;
    // Empty in original slots, a prior authenticated plan key during migration,
    // or passage_binding for evidence already owned by an individual passage.
    std::string recording_binding;
    bool operator==(const HeardPrefix&)const=default;
};
struct Position {
    std::int64_t segment=0, milliseconds=0, heard_through=0;
    bool finished=false;
    std::optional<HeardPrefix> heard_prefix;
    // Source-bound navigation admissions, earned either by an explicit forward
    // preview or by actually finishing a correct feedback sentence. These do
    // not claim that manually skipped PCM was heard and never replace the
    // recording-bound prefix/coarse listening evidence above.
    std::vector<std::string> feedback_admissions;
    // Visual navigation only. One bit per sentence in the current drag
    // response, in this exact script's order. Empty means ordinary prefix.
    std::string drag_progress;
    bool operator==(const Position&)const=default;
};
struct SemanticRegionProof {
    std::string owner,source,context,math_mode;
    std::optional<curriculum::TextSemantics> semantics;
    bool operator==(const SemanticRegionProof&)const=default;
};
struct SemanticPlanProof {
    std::string policy="windows-semantic-v2";
    std::vector<SemanticRegionProof> regions;
    bool operator==(const SemanticPlanProof&)const=default;
};
struct Bookmark { std::string key,stable;Position position;std::string page;
    std::optional<SemanticPlanProof> semantic_plan;
    bool operator==(const Bookmark&)const=default; };
struct History {
    std::vector<Bookmark> entries;
    std::string active_key,active_owner;
    bool operator==(const History&)const=default;
};
// Same bounded metadata and policy as Android's NarrationResumePolicy. Players
// are deliberately absent. Finishing retains a slot and releases ownership.
[[nodiscard]] History read_history(const state::StateData&);
void write_history(state::StateData&,const History&);
[[nodiscard]] std::optional<Position> restore(const History&,std::string_view key,std::size_t segments);
[[nodiscard]] History begin(History,std::string key,std::string owner,Position,std::string stable={},std::string page={});
[[nodiscard]] History checkpoint(History,std::string_view key,std::string_view owner,Position);
// A seek changes visual position, never evidence that feedback was listened to.
[[nodiscard]] Position seek(Position,std::int64_t segment,std::int64_t milliseconds);
[[nodiscard]] bool heard_prefix_matches(const Position&,std::string_view fingerprint,
                                      std::int64_t duration_microseconds) noexcept;
// A validated legacy certificate can describe an explicit forward preview
// without claiming that the gap was heard. Calling Play and confirming the
// current exercise/recording remain the reader's responsibilities.
[[nodiscard]] bool has_forward_preview_gap(const Position&,std::string_view fingerprint,
                                         std::int64_t duration_microseconds) noexcept;
}
