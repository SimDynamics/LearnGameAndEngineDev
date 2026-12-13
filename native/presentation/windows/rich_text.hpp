#pragma once

#include "core/lesson.hpp"
#include "core/text_semantics.hpp"

#include <windows.h>
#include <cstddef>
#include <utility>
#include <optional>
#include <span>
#include <vector>

namespace lgaed::presentation {
// Android sp at font scale 1 are logical pixels, not Windows points.
// A role is applied before syntax/emphasis/math formatting, never over it.
enum class RichTextRole { body, prompt, heading, lesson_title };
enum class RichTextReferenceRole { automatic, output, string };
// Authored, currently visible material only. Hidden answers/solutions never
// supply presentation context; these views do not change narration or state.
struct RichTextContext {
    std::string_view prose;
    std::string_view code;
    // A visible exercise can present deliberately invalid technical samples.
    // This adds a backdrop only, without claiming validity or changing ink.
    bool technical_sample = false;
    RichTextReferenceRole reference_role = RichTextReferenceRole::automatic;
    // Structured data may contain literal inline-markup characters.
    // Keep them visible without assigning them C++ or prose semantics.
    bool literal_display = false;
};
// Public question and alternatives only; explanatory answer sentences are not
// name samples. Never accepts or inspects a correct index or hidden feedback.
[[nodiscard]] bool rich_text_naming_choice_samples(std::string_view question,std::span<const std::string> options);
[[nodiscard]] RichTextReferenceRole rich_text_choice_reference_role(std::string_view question,std::string_view sample);
// All curricular text shares this minimum, including text in nested cards,
// code, output, formulas and authored labels. Nesting is not a text scale.
inline constexpr int curricular_body_sp = 18;
[[nodiscard]] constexpr LONG rich_text_height(RichTextRole role = RichTextRole::body) {
    return 15 * (role == RichTextRole::lesson_title ? 32 : role == RichTextRole::heading ? 23 : curricular_body_sp);
}
[[nodiscard]] inline int curricular_text_pixels(HWND window,int percentage=100) {
    return MulDiv(curricular_body_sp*percentage,static_cast<int>(GetDpiForWindow(window)),96*100);
}
[[nodiscard]] std::wstring wide(std::string_view utf8);
[[nodiscard]] std::string utf8(std::wstring_view text);
// RichEdit accepts zoom fractions only when both components are 1..64.
// Convert reader percentages to the exact fraction or closest valid ratio.
// Returns false if the control rejects the native EM_SETZOOM operation.
[[nodiscard]] bool set_rich_text_zoom(HWND edit,int percentage);
// Apply a presentation's alignment and normal line spacing to every native
// paragraph, not just the paragraph containing the current selection.
// Text, semantic spans, selection, viewport and Undo remain unchanged.
void set_rich_text_paragraph_layout(HWND edit,bool centered);
// Observes actual character geometry and zoom without changing selection,
// scroll, text, focus or Undo. Whitespace remains available for lesson gestures.
// Preserve the default pan policy; fullscreen entry also protects document
// spaces/tabs while leaving genuinely empty client space available.
[[nodiscard]] bool rich_text_hit_test(HWND edit,POINT point,bool include_whitespace=false);
// Plain editing preserves the original characters and exposes paragraph breaks as LF.
[[nodiscard]] std::string edit_text(HWND edit);
void set_edit_text(HWND edit, std::string_view text);
// Native displayed UTF-16 ranges decorated as curricular references. This is
// presentation metadata, not a font style, and is cleared when text is edited.
[[nodiscard]] std::vector<std::pair<std::size_t,std::size_t>> rich_text_reference_ranges(HWND edit);
[[nodiscard]] std::optional<curriculum::TextSemantics> rich_text_semantics(HWND edit);
// Exact native UTF-16 boundaries from the renderer that installed the text.
// Available for nonliteral projections, and invalidated on actual edits.
[[nodiscard]] std::optional<std::vector<std::size_t>> rich_text_reading_projection(HWND edit,std::string_view source);
// Reapply authoritative semantic ink/background after a verified native text
// transformation. A custom field ink colors ordinary text around editor-colored C++ spans.
// Fonts, emphasis, text, selection and layout stay unchanged.
void apply_rich_text_semantics(HWND edit,const curriculum::TextSemantics&,
    std::span<const std::size_t> source_to_native,RichTextRole role=RichTextRole::body,
    std::optional<COLORREF> field_ink={});
// Republish reference ownership after a verified native text transformation.
// The full monotone map uses native UTF-16 boundaries before/after conversion.
// Updates presentation metadata only, never text, formatting or editing state.
void map_rich_text_reference_ranges(HWND edit,
    std::span<const std::pair<std::size_t,std::size_t>> source_ranges,
    std::span<const std::size_t> source_to_native);
// Keep the RichEdit renderer/syntax colors, but accept only text from paste/drop.
// Idempotent; the HWND owns the callback and releases it when destroyed.
void use_plain_text_input(HWND edit);
// Empty editable RichEdit hint: never inserts text, participates in Undo or
// exposes a false value to narration. Only its synthetic empty-paragraph
// selection is collapsed; real document selection remains native.
void set_edit_hint(HWND edit, std::string_view text, COLORREF color = RGB(140,145,155), bool centered = false);
// Displayed and editable code retain full-width monospace indentation.
// Uses the HWND's optional reader_theme surface; untouched controls keep their
// system palette. Never changes text, selection, scroll or the undo history.
void style_cpp(HWND edit);
struct CppSyntaxInk { std::size_t start, end; COLORREF color; };
[[nodiscard]] std::vector<CppSyntaxInk> cpp_syntax_ink(HWND themed_field, std::wstring_view source);
// The field displays [first, last) of the original source after an optional prefix.
// Use the ordered ink of that source so a fragment can start inside a literal.
void style_cpp_slice(HWND edit, std::span<const CppSyntaxInk> ink, std::size_t first, std::size_t last,
    std::size_t target_offset = 0);
// Display-only inline delimiters are hidden unless literal_display is requested;
// original lesson strings remain untouched.
// Curricular references share the editor's syntax ink and a neutral background.
// Prose/output numbers use the mathematical foreground; citations retain ordinary
// styling. No automatic typographic underline is added.
void set_rich_text(HWND edit, std::string_view text,
    std::span<const curriculum::Emphasis> emphasis = {}, bool code = false,
    RichTextRole role = RichTextRole::body, std::string_view locale = "es",
    std::span<const std::pair<std::size_t,std::size_t>> mathematics = {}, RichTextContext context = {},
    const curriculum::TextSemantics* semantics=nullptr);
} // namespace lgaed::presentation
