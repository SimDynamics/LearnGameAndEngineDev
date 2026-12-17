#pragma once

#include "platform/windows/environment.hpp"
#include "core/text_semantics.hpp"
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lgaed::curriculum { struct Lesson; }
namespace lgaed::state { struct StateData; }

namespace lgaed::presentation {

struct LessonPageState {
    std::size_t index = 0, count = 0;
    bool can_previous = false, can_next = false;
    std::string lesson_id, page_id, locale;
    std::string narration_scope,narration_page_identity,narration_language;
    std::string lesson_title;
    // Advances only after this live view adopts another validated source file.
    std::uint64_t content_revision = 0;
    // A previously correct mathematical answer is being rechecked internally.
    // This is temporary verification, not a new unanswered student exercise.
    bool narration_verification_pending = false;
};
// A validated source snapshot for the page-wide narration revision. Keep this
// separate from the frequently queried navigation state: source JSON can be
// large and changes only when the view adopts another curriculum publication.
struct LessonNarrationSource {
    std::string raw_json,reading_context,content_language;
    std::size_t page = 0;
};
struct LessonOptionsSnapshot {
    std::size_t current_page = 0,page_count = 0;
    // Ordered zero-based indices admitted by the existing navigation gates.
    std::vector<std::size_t> available_pages;
    bool finish_visible = false,finish_enabled = false;
};
enum class LessonOptionAction { import_android_state,page_top,page_bottom,finish };
// Every spoken field of a visible simulation step shares this identity. The
// source digest prevents a revised simulation from inheriting another trace.
struct LessonReadingStep {
    std::string card_key;
    std::size_t index = 0, count = 0;
    std::string source_digest;
    // Browsing a simulation is independent of any listening receipt.
    [[nodiscard]] std::string selection_key() const { return "step-card/"+card_key+"/"+source_digest; }
    [[nodiscard]] std::optional<std::size_t> selected_frame(const state::StateData& data) const;
    bool operator==(const LessonReadingStep&) const = default;
};
struct LessonReadingRegion {
    std::string key, source_text;
    HWND target = nullptr;
    std::size_t block_index = std::numeric_limits<std::size_t>::max();
    bool feedback = false, correct = false, is_exercise = false, solved = false;
    // Spoken Android heading, anchored to its compact visual language caption.
    // It has no invented word map onto that differently written caption.
    bool passive_label = false;
    // Stable component identity survives removal of preceding visual controls.
    std::string anchor, retired_successor;
    bool required_compiler = false;
    // Presentation context is explicit; it never rewrites the visible source.
    // An authored mathematical mode takes precedence over the technical domain.
    std::string reading_context = "auto", math_mode = "auto";
    std::optional<curriculum::TextSemantics> text_semantics;
    // Private reconstruction of the preceding reader, which used the root
    // mode even when the rendered component declared another mode.
    std::optional<std::string> previous_math_mode;
    bool compiler_guidance = false;
    // Code-scope program lines are visual sources, not narration stops.
    // Prose mentions of instructions keep their authored reading semantics.
    bool silent_code = false;
    std::optional<LessonReadingStep> reading_step;
    // UTF-16 ranges in the control that correspond to this region’s spoken source.
    std::vector<std::pair<std::size_t,std::size_t>> spoken_ranges;
    // A spoken column caption is also displayed in the stacked table layout.
    std::size_t column_prefix_length = 0;
    // Nonempty only for the movable rows and headings of one drag response.
    std::string drag_group;
};
// Earlier stable owners permitted to contribute authenticated narration to
// this page after a publication split, move, or merge.
struct LessonPublicationPage {
    std::string page_identity, owner_prefix, target_prefix;
    std::vector<std::string> block_ids, retained_blocks;
    bool retain_title = false;
    std::size_t revision = 0;
};
struct LessonReadingArchive {
    std::string page_identity;
    std::vector<LessonReadingRegion> regions;
    // Exact region keys whose authenticated semantic revision needs new audio.
    // Unchanged earlier passages retain their own compatible pause.
    std::vector<std::string> revised_regions;
    // Closed first-adoption provenance maps a positional pause into its own
    // revised passage, rather than replaying every earlier editorial change.
    bool positional_page_identity = false;
    // Revisit only the changed sentence of an authenticated bibliography
    // archive, retaining a real compatible pause earlier in that same guide.
    bool bibliography_only = false;
};
struct LessonViewHooks {
    std::string lesson_label = "Lección";
    std::function<void(HWND)> back_to_catalog, content_changed, before_page_change, before_destroy;
    std::function<void(HWND,std::size_t,bool)> feedback_changed;
    std::function<void(HWND)> reader_requested, language_requested, attempts_requested, settings_requested;
    std::function<void(HWND)> lesson_completed;
    std::function<std::shared_ptr<void>(std::stop_token)> priority_work;
    std::function<std::string(std::string_view,std::string_view,std::string_view,std::stop_token)> validate_math;
    std::function<std::string(std::string_view)> math_editor_request;
    std::function<void(HWND,HWND)> calculator_requested;
    // Catalog identity and ordinals are supplied together by the navigation
    // owner. Standalone lessons keep the existing label without invented totals.
    std::string course_title;
    std::size_t course_number = 0;
    std::size_t unit_number = 0, unit_count = 0, lesson_number = 0, lesson_count = 0;
    std::size_t course_count = 0;
    std::function<std::filesystem::path()> current_source;
    std::function<curriculum::Lesson(const std::filesystem::path&)> load_source;
};
// Page actions share exactly the gates used by gestures and the native Pages
// menu. These messages carry no fake/hidden navigation controls.
inline constexpr UINT lesson_page_query_message = WM_APP + 180;
inline constexpr UINT lesson_page_navigate_message = WM_APP + 181;
inline constexpr UINT lesson_reading_regions_message = WM_APP + 182;
inline constexpr UINT lesson_view_hooks_message = WM_APP + 183;
inline constexpr UINT lesson_reader_bar_message = WM_APP + 184;
inline constexpr UINT lesson_state_read_message = WM_APP + 185;
inline constexpr UINT lesson_preferences_update_message = WM_APP + 186;
inline constexpr UINT lesson_narration_source_message = WM_APP + 191;
inline constexpr UINT lesson_options_query_message = WM_APP + 189;
inline constexpr UINT lesson_options_action_message = WM_APP + 190;
[[nodiscard]] LessonPageState lesson_page_state(HWND window);
[[nodiscard]] LessonNarrationSource lesson_narration_source(HWND window);
[[nodiscard]] bool navigate_lesson_view(HWND window,std::size_t page);
// The integrated lesson settings page observes these actions without changing
// progress. Navigate with navigate_lesson_view; return to the lesson before
// invoking import/scroll/finish so their existing surfaces and guards remain.
[[nodiscard]] LessonOptionsSnapshot lesson_options_snapshot(HWND window);
[[nodiscard]] bool invoke_lesson_option(HWND window,LessonOptionAction action);
// Back first dismisses the current transient surface, then uses the existing
// catalog callback. It never changes page/reading history on its own.
[[nodiscard]] bool navigate_lesson_back(HWND window);
// Run before IsDialogMessage. Each physical Enter checks or advances once;
// multiline editors keep their normal newline behavior.
[[nodiscard]] bool dispatch_lesson_enter(MSG& message);
// Dispatch before dialog/translation using actual keyboard focus, never hover.
// Ctrl+Windows+Numpad digits commit once on modifier release; Alt+Left/Right
// moves one page outside text editors, using the ordinary prerequisite gates.
[[nodiscard]] bool dispatch_lesson_navigation(HWND lesson,const MSG& message);
void cancel_lesson_navigation(HWND lesson);
[[nodiscard]] std::vector<LessonReadingRegion> lesson_reading_regions(HWND window);
// Rebuild the earlier card labels only to recognize bookmarks saved on them.
[[nodiscard]] std::vector<LessonReadingRegion> previous_step_card_lesson_reading_regions(HWND window);
// The intermediate script omitted captions but still read each visible console output.
[[nodiscard]] std::vector<LessonReadingRegion> previous_step_card_output_lesson_reading_regions(HWND window);
[[nodiscard]] std::vector<LessonReadingRegion> previous_step_card_variable_lesson_reading_regions(HWND window);
// Restore the frame before rebuilding the narration script. The reader owns
// that refresh; ordinary simulation navigation still notifies its listeners.
[[nodiscard]] bool show_lesson_reading_step(HWND window,std::string_view card_key,std::size_t step);
// Reconstructs only the previous Windows script for exact bookmark migration.
// These regions are never used for playback or visual shading.
[[nodiscard]] std::vector<LessonReadingRegion> legacy_lesson_reading_regions(HWND window);
// Exact prior script before Android code-heading narration was restored.
[[nodiscard]] std::vector<LessonReadingRegion> pre_caption_lesson_reading_regions(HWND window);
// Reconstructs an archived pre-retirement script for bookmark migration only.
[[nodiscard]] std::vector<LessonReadingRegion> retired_lesson_reading_regions(HWND window);
// Each retirement batch retains its exact prior page identity and script.
// Archived text is used only to prove a stored bookmark, never for playback.
[[nodiscard]] std::vector<LessonReadingArchive> retired_lesson_reading_archives(HWND window);
[[nodiscard]] std::vector<LessonPublicationPage> publication_lesson_reading_pages(HWND window);
// Authenticated earlier prose, cumulatively reverted in reverse editorial
// order. This is bookmark evidence only; playback uses current regions.
[[nodiscard]] std::vector<LessonReadingArchive> editorial_lesson_reading_archives(HWND window);
void set_lesson_view_hooks(HWND window,LessonViewHooks hooks);
// The caller owns the reader bar. It must be a child of the lesson view; the
// bar overlays the viewport, as on Android; it never reserves a footer.
void attach_lesson_reader_bar(HWND window,HWND reader_bar,int logical_height);
void set_lesson_attempts_state(HWND window,int available,int maximum,double progress,bool premium);
[[nodiscard]] state::StateData read_lesson_state(HWND window);
void update_lesson_preferences(HWND window,const std::function<void(state::StateData&)>& update);

// A native child window owns the lesson, controls and its cancellable execution worker.
// Content is read directly from the existing JSON; no second curriculum is generated.
[[nodiscard]] HWND create_lesson_view(HWND parent, const WindowsEnvironment& environment,
                                     const std::filesystem::path& content_root);
// A loaded model can also be supplied by a catalog or another trusted content adapter.
[[nodiscard]] HWND create_lesson_view(HWND parent, const WindowsEnvironment& environment,
                                     curriculum::Lesson lesson,LessonViewHooks hooks = {});
[[nodiscard]] bool flush_lesson_view(HWND window);

} // namespace lgaed::presentation
