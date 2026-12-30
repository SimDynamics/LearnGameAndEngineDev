#pragma once

#include "core/course_edition.hpp"
#include "core/text_semantics.hpp"
#include "core/code_scope_presentation.hpp"
#include "core/rejection_diagnostic_facts.hpp"
#include "core/report_observation_check.hpp"
#include "core/assertion_runtime_check.hpp"
#include "core/named_rule_check.hpp"
#include "core/cpp_indexed_unique_transfer_probe.hpp"
#include "core/cpp_defaulted_move_policy_check.hpp"
#include "core/cpp_independent_copy_assignment_check.hpp"
#include "core/cpp_move_assignment_invariant_check.hpp"
#include "core/cpp_array_owner_read_check.hpp"
#include "core/cpp_array_copy_move_check.hpp"
#include "core/cpp_array_return_take_check.hpp"
#include "core/cpp_polymorphic_destruction_check.hpp"
#include "core/cpp_virtual_lifetime_dispatch_check.hpp"
#include "core/cpp_derived_preparation_check.hpp"
#include "core/cpp_abstract_interface_check.hpp"
#include "core/cpp_interface_collection_check.hpp"
#include "core/cpp_polymorphic_clone_check.hpp"
#include "core/cpp_dual_interface_check.hpp"
#include "core/cpp_local_int_probe.hpp"
#include "core/cpp_local_string_probe.hpp"
#include "core/cpp_input_probe.hpp"
#include "core/cpp_local_role_probe.hpp"
#include "core/open_battery_check.hpp"
#include "core/boolean_battery_check.hpp"
#include "core/reduction_check.hpp"
#include "core/integer_battery_check.hpp"
#include "core/adjustment_project_check.hpp"
#include "core/cmake_graph_check.hpp"
#include "core/cpp_project.hpp"
#include "core/image_resource.hpp"
#include "core/simulation.hpp"
#include "core/concept_diagram.hpp"

#include <algorithm>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lgaed::curriculum {

enum class BlockType { heading, paragraph, note, code, multiple_choice, output_prediction,
                       fill_code, order_code, cpp_compiler, inline_fill_code, drag_fill_code, math_puzzle, image, simulation, concept_diagram };
// Derived from validated lesson-level metadata, never stored in a historical
// editor block or its persisted response/fingerprint.
enum class CompilerWorkflowCheck {
    cmake_selective_recovery_v1,
    // Source-pinned, normal nonzero runtime with byte-exact stderr.
    // The original project and its persisted editor identity are untouched.
    exact_original_project_runtime_v1,
    semantic_rejection_boxes_v1,
    semantic_rejection_balance_v1,
    observation_complete_v1,
    observation_differences_v1,
    assertion_abort_wasi_v1,
    assertion_suppressed_wasi_v1,
    assertion_repaired_wasi_v1
};
enum class TextComparison { trimmed, exact, tokens };
enum class AnswerComparison { code, cpp_decimal_literal_value };

struct StatePosition {
    std::size_t page = 0;
    std::size_t block = 0;
    bool operator==(const StatePosition&) const = default;
};
struct StateAddress {
    std::size_t page = 0;
    std::size_t block = 0;
    std::string addition_namespace;
    std::string progress_page;
};
struct StatePage { std::string id; std::vector<std::string> blocks; };
struct StateFamily {
    std::string sha256;
    std::vector<StatePage> origin;
    std::map<std::string, std::string> signatures;
};
struct StateAddition {
    std::string id, sha256;
    StatePosition storage;
    std::string progress_page;
};
// Archived blocks retain their complete authored contract and original address.
// They are absent from pages/current and therefore never become a new activity.
struct StateRetirement { std::string id, page, next, raw_json, sha256; };
struct Emphasis {
    std::string text;
    std::size_t occurrence = 0;
    std::string style = "bold";
};
struct EmphasisRange { std::size_t start = 0, end = 0; std::string style; };
// Semantic source text uses UTF-8, but authored span offsets index UTF-16 positions.
// Presentation maps those positions to source bytes and displayed RichEdit glyphs.
// Pure, presentation-only search. Keep it independent of the compiler and
// lesson-evaluation translation unit so the native reader can reuse exactly
// the same ranges in a focused Win32 QA binary.
[[nodiscard]] inline std::vector<EmphasisRange> emphasis_ranges(std::string_view text, std::span<const Emphasis> entries) {
    std::vector<EmphasisRange> result;
    for (const auto& entry : entries) {
        if (entry.text.empty() || (entry.style != "bold" && entry.style != "italic" && entry.style != "bold_italic")) continue;
        std::vector<std::size_t> matches;
        auto offset = text.find(entry.text);
        while (offset != text.npos) { matches.push_back(offset); offset = text.find(entry.text, offset + 1); }
        std::optional<std::size_t> start;
        if (entry.occurrence && entry.occurrence <= matches.size()) start = matches[entry.occurrence - 1];
        else if (!entry.occurrence && matches.size() == 1) start = matches.front();
        if (start) result.push_back({*start, *start + entry.text.size(), entry.style});
    }
    std::ranges::sort(result, [](const auto& left, const auto& right) { return left.start < right.start || (left.start == right.start && left.end < right.end); });
    return result;
}

struct OutputReviewFeedback { std::vector<std::string> outputs; std::string text; };
enum class StandardErrorExpectation { ignored, non_blank };
struct OutputCase {
    std::string standard_input;
    std::vector<std::string> outputs;
    std::string explanation;
    std::vector<OutputReviewFeedback> review_feedback;
    std::optional<std::string> executable;
    StandardErrorExpectation standard_error = StandardErrorExpectation::ignored;
    // Omission keeps the historical successful-process objective.
    int exit_code = 0;
    // New optional byte-exact runtime stderr goal; absent keeps legacy behavior.
    std::optional<std::string> standard_error_exact;
    // Generated by a reviewed Spanish U3L6 root declaration only.
    // The fourth balance case accepts independently checked student-chosen pairs.
    bool balance_three_pairs = false;
};
// Only identical *evaluated requirements* may reuse an old execution receipt.
// Explanations and guidance can change without changing the evidence; an
// absent, added or changed exact stderr constraint cannot inherit old credit.
inline bool same_output_case_requirements(const OutputCase& left, const OutputCase& right) {
    return left.standard_input == right.standard_input
        && left.outputs == right.outputs
        && left.executable == right.executable
        && left.standard_error == right.standard_error
        && left.standard_error_exact == right.standard_error_exact
        && left.balance_three_pairs == right.balance_three_pairs
        && left.exit_code == right.exit_code;
}
struct OutputCheck {
    TextComparison input_comparison = TextComparison::exact;
    std::vector<OutputCase> cases;
    // A semantic runtime goal requires calculated facts, source isolation and
    // a separate genuine compile/run of the supplied std::ostream& function.
    std::optional<RejectionOperation> rejection_operation;
    std::optional<ReportMode> observation_report;
    std::optional<AssertionMode> assertion_check;
    bool open_battery_check = false; // Independent project mutations decide the result.
    // A separately authenticated bool(int,int) battery may intentionally
    // find a defect in its preserved published function.
    std::optional<BooleanBatteryPublishedResult> boolean_battery_result;
    // A reproduction proves reduction, preserved stateful calls and an
    // observed computed result; a successful exit alone cannot accredit it.
    bool reduction_check = false;
    // A CMake integer battery proves each comparison and its diagnostic.
    bool integer_battery_check = false;
    // Null permits any witnessed normal nonzero return; otherwise exact.
    std::optional<std::uint32_t> integer_battery_failure_exit_code{1};
    // One captured project proves its component, client and complete battery.
    bool adjustment_project_check = false;
};
// A receipt for an unchanged case cannot prove a newly introduced semantic
// runtime objective. Prose, explanation and choice hints do not affect this
// equivalence; private probes, compiler behavior and input matching do.
inline bool same_output_check_runtime_requirements(
        const OutputCheck& earlier,const OutputCheck& current) {
    return earlier.input_comparison==current.input_comparison &&
        earlier.rejection_operation==current.rejection_operation &&
        earlier.observation_report==current.observation_report &&
        earlier.assertion_check==current.assertion_check &&
        earlier.open_battery_check==current.open_battery_check &&
        earlier.boolean_battery_result==current.boolean_battery_result &&
        earlier.reduction_check==current.reduction_check &&
        earlier.integer_battery_check==current.integer_battery_check &&
        earlier.integer_battery_failure_exit_code==
            current.integer_battery_failure_exit_code &&
        earlier.adjustment_project_check==current.adjustment_project_check;
}
// New projects describe the single change needed for an independent control
// build. Legacy goals continue to use their authenticated recipes.
struct ProjectDiagnosticGoal {
    std::string source, symbol, actual, expected, header, declaration;
    std::vector<std::string> symbols;
    bool operator==(const ProjectDiagnosticGoal&) const = default;
};
struct CompileCheck {
    std::string diagnostic, explanation;
    std::optional<ProjectDiagnosticGoal> project;
    bool operator==(const CompileCheck&) const = default;
};
struct CompileDiagnosticSource {
    std::string control_source, candidate_source;
    std::size_t first_line = 0, last_line = 0;
    std::string expected_msvc_error;
    std::optional<CppProjectDiagnostic> project;
};
// One historical grouped ordering refined into independently movable lines.
// The complete original block remains provenance, never another active puzzle.
struct OrderRefinement {
    std::string id, raw_json, sha256, representation_signature;
    std::vector<std::string> original_fragments;
    std::vector<std::size_t> original_correct_order;
    std::vector<std::vector<std::size_t>> groups;
};
// One explicitly reviewed option revision. The complete old block owns the
// historical selection; current attempts use a separate representation.
struct ChoiceRevision {
    std::string id, raw_json, sha256, representation_signature;
    std::vector<std::string> original_options, original_review_feedback_options;
    std::string original_question, original_explanation, original_review_feedback;
    std::optional<std::size_t> original_correct_index;
    // A text-only option revision retains the exact authored descriptor of
    // the ORIGINAL wording. New UTF-16 spans may point elsewhere and must
    // never be rebound onto historical speech or previous listening progress.
    // Null means the option had no descriptor in its published predecessor.
    std::optional<std::size_t> general_option_index;
    std::optional<TextSemantics> original_option_text_semantics;
};
// An authenticated stdout-label rewrite keeps historical correct responses at
// their original storage address. New attempts use only Block::answers.
struct OutputLabelRevision {
    std::string id, raw_json, before_sha256, after_sha256, history_sha256;
    std::size_t editorial_index = 0;
    std::vector<std::string> original_answers;
};
// An exact reviewed compiler contract expansion retains its complete original
// and independent execution proofs; old success never proves the new checks.
struct CompilerReferenceRevision {
    std::string id, raw_json, sha256, current_payload;
};
struct CompilerRevision {
    std::string id, raw_json, sha256, previous_payload, current_payload;
    std::string previous_initial_code;
    // Computed only from a closed reviewed starter expansion, never authored
    // metadata. It lets an existing draft obtain the added calls separately.
    std::optional<std::string> starter_append;
    OutputCheck previous_output_check;
    std::vector<CompilerReferenceRevision> references;
};
// A pure permutation keeps every complete case and its original owner. Each
// record authenticates one exact editorial predecessor, never a new activity.
struct CompilerCaseOrderRevision {
    std::string id, raw_json, after_raw_json, sha256, record_sha256, history_sha256;
    std::size_t editorial_index = 0;
    std::vector<std::size_t> order; // New position -> preceding position.
    std::string previous_initial_code;
    CppProjectFiles previous_project_files;
    OutputCheck previous_output_check;
    std::optional<std::string> previous_source_format_initial_code;
    std::optional<CppProjectFiles> previous_source_format_project_files;
    std::map<std::string,TextSemantics> previous_case_text_semantics;
    // Derived from the last authenticated client-source transition, if any.
    std::string previous_client_epoch;
    // Runtime-only derivation of the unchanged root graph contract against
    // this authenticated predecessor, never an authored or stored field.
    std::optional<CmakeGraphRequirement> previous_cmake_graph_check;
};
// A separately authored source adaptation changes one existing compiled file
// or one CMake recipe. The two authored modalities are mutually exclusive.
// The loader derives its complete after-source and formatting provenance; no
// draft is rewritten when a lesson adopts this publication.
struct CompilerClientRevision {
    std::string path, revised_initial_code;
    CppProjectFiles revised_project_files;
    std::optional<std::string> revised_source_format_initial_code;
    std::optional<CppProjectFiles> revised_source_format_project_files;
    bool cmake_recipe = false;
};
// Ordinary replacements change only outputCheck.cases. The explicit client
// modality also owns a source epoch, distinct from every earlier execution.
// Complete before/after archives retain all historical views.
struct CompilerCaseRevision {
    std::string id, raw_json, after_raw_json, sha256, record_sha256, history_sha256;
    std::size_t editorial_index = 0;
    std::string previous_initial_code;
    CppProjectFiles previous_project_files;
    OutputCheck previous_output_check, revised_output_check;
    std::optional<std::string> previous_source_format_initial_code;
    std::optional<CppProjectFiles> previous_source_format_project_files;
    std::map<std::string,TextSemantics> previous_case_text_semantics, revised_case_text_semantics;
    std::string previous_client_epoch, revised_client_epoch;
    std::optional<CompilerClientRevision> client_revision;
    // A recipe can revise an editor whose objective is attached at the lesson
    // root. Its raw archive has no outputCheck to replace that runtime goal.
    bool preserves_root_output_check = false;
    // A client review may change a protected source. Each endpoint must keep
    // the graph hashes derived from its own complete authenticated project.
    std::optional<CmakeGraphRequirement> previous_cmake_graph_check;
    std::optional<CmakeGraphRequirement> revised_cmake_graph_check;
};
// Derived only from a complete, closed mathematical label review. This is
// reading provenance, never another authored field or response identity.
struct MathLabelRevision {
    std::string region_key, previous_text, current_text;
    bool operator==(const MathLabelRevision&) const = default;
};
struct Block {
    BlockType type{};
    std::string stable_id, id, text, question, code, initial_code, language;
    std::string explanation, review_feedback, raw_json;
    // The exact published math source owns saved answers and evaluation. The
    // current raw_json and prompt remain the visible, authored presentation.
    std::string math_evaluation_raw_json;
    std::string code_template, prompt, math_type;
    std::optional<ImageResource> image;
    std::vector<Emphasis> emphasis;
    std::map<std::string,TextSemantics> text_semantics;
    // Explicit lesson-level reading containers. They never change the original
    // mathematical source, response identity, validators or stored fingerprint.
    std::vector<CodeScopePresentation> code_scope_presentations;
    std::vector<std::string> options, answers, fragments;
    std::vector<std::string> choices;
    std::vector<std::string> review_feedback_options;
    std::vector<std::vector<std::string>> answer_alternatives;
    std::optional<std::size_t> correct_index;
    std::vector<std::size_t> correct_order;
    // Presentation-only root declaration. The optional visual separator cards
    // never enter fragments, correct_order, order_representation_frame,
    // exercise_key, persisted answer, or the historical stateLayout.
    std::size_t optional_order_separators = 0;
    // Reviewed, source-bound independent fragments may exchange only their
    // canonical positions. This is supplied by the native loader, not JSON,
    // and does not change the stored representation or historical answer key.
    std::vector<std::vector<std::size_t>> order_equivalence_groups;
    // Authenticated formatting-only provenance. Visible/compiled code is the
    // current source, while these exact historical bytes retain old receipt
    // and order-representation identities. No student draft is rewritten.
    std::optional<std::string> source_format_original_initial_code;
    std::optional<CppProjectFiles> source_format_original_project_files;
    std::optional<std::vector<std::string>> source_format_original_fragments;
    std::optional<OrderRefinement> order_refinement;
    std::optional<ChoiceRevision> choice_revision;
    std::vector<OutputLabelRevision> output_label_revisions;
    std::optional<CompilerRevision> compiler_revision;
    std::vector<CompilerCaseOrderRevision> compiler_case_order_revisions;
    std::vector<CompilerCaseRevision> compiler_case_revisions;
    std::optional<CompilerWorkflowCheck> compiler_workflow_check;
    // Lesson-root source prerequisite. It is checked before any case receipt
    // and keeps the original editor payload, answers and stable identity.
    std::optional<NamedRuleSourceCheck> named_rule_source_check;
    // Only a fresh independent identity witness can accredit this root goal.
    std::optional<CppIndexedUniqueTransferProbe> indexed_unique_transfer_probe;
    // Independently compiled class policy, selected only by original v2 root.
    std::optional<CppDefaultedMovePolicy> defaulted_move_policy_probe;
    // Opt-in independent semantics for the original copy-assignment body.
    std::optional<CppIndependentCopyAssignmentPolicy> independent_copy_assignment_probe;
    // Authored, original-owner semantics for a move-assignment method body.
    std::optional<CppMoveAssignmentInvariantPolicy> move_assignment_invariant_probe;
    // Original owner, two editable bodies, independent padded array probe.
    std::optional<CppArrayOwnerReadPolicy> array_owner_read_probe;
    // Opt-in copy/move of unique array with owner/count semantics.
    std::optional<CppArrayCopyMovePolicy> array_copy_move_probe;
    // Independent source-bound contract for two external ownership functions.
    std::optional<CppArrayReturnTakePolicy> array_return_take_probe;
    // Source-bound three-body virtual destruction, factory and owner proof.
    std::optional<CppPolymorphicDestructionPolicy> polymorphic_destruction_probe;
    std::optional<CppVirtualLifetimeDispatchPolicy> virtual_lifetime_probe;
    // Independent property for preparing a complete derived owner before replacement.
    std::optional<CppDerivedPreparationPolicy> derived_preparation_probe;
    // Typed abstract-interface/factory/consumer contract with four editable bodies.
    std::optional<CppAbstractInterfacePolicy> abstract_interface_probe;
    std::optional<CppInterfaceCollectionPolicy> interface_collection_probe;
    std::optional<CppPolymorphicClonePolicy> polymorphic_clone_probe;
    std::optional<CppDualInterfacePolicy> dual_interface_probe;
    // Authored at lesson root: hidden local-int dependency verification.
    // Old output receipts alone do not prove this new semantic criterion.
    std::optional<CppLocalIntCheck> local_int_check;
    // Independent, original-owner text-variable dependence; never credited by stdout alone.
    std::optional<CppLocalStringCheck> local_string_check;
    // The root declares this open CMake battery without changing its
    // previously published block or saved student draft identity.
    std::optional<OpenBatteryProbeSpec> open_battery_probe;
    std::optional<BooleanBatterySpec> boolean_battery_probe;
    std::optional<ReductionSpec> reduction_probe;
    std::optional<IntegerBatterySpec> integer_battery_probe;
    // Authored at the lesson root; a new structural proof does not inherit
    // earlier stdout-only receipts or change the existing editor identity.
    std::optional<CmakeGraphRequirement> cmake_graph_check;
    std::optional<MathLabelRevision> math_label_revision;
    TextComparison output_comparison = TextComparison::trimmed;
    AnswerComparison answer_comparison = AnswerComparison::code;
    std::optional<OutputCheck> output_check;
    std::optional<CompileCheck> compile_check;
    // Derived only from the reviewed U12L20 CRT-equivalent output expansion.
    // Both byte alternatives are evaluated; the original logical objective
    // retains its identity and previously earned execution receipts.
    std::optional<std::string> crt_output_original;
    std::optional<std::string> standard_input;
    CppProjectFiles project_files;
    std::vector<std::string> source_files;
    std::optional<CmakeConfig> cmake;
    StateAddress address;
    std::optional<AdjustmentProjectSpec> adjustment_project_probe;
    // Runtime-only provenance. Empty preserves all legacy objective bytes.
    // Each explicit client revision creates its own execution-receipt scope.
    std::string compiler_client_epoch;
    // Exploration has its own stable block identity and never stores an answer.
    std::optional<SimulationSpec> simulation;
    std::optional<ConceptDiagramSpec> concept_diagram;
    // Private stdin executions retain the original public cases and receipts.
    std::optional<CppInputCheck> input_check;
    std::vector<std::string> required_procedures;
    // Authored semantic roles select student locals without prescribing names.
    std::optional<CppLocalRoleCheck> local_role_check;
    // Canonical fingerprint of a validated step card used to restore narrated progress.
    std::string reading_step_digest;
    // Ordered answer representations for this stable activity in earlier
    // published editions. The original response and later attempts remain
    // separately addressable even when the current options are reordered.
    std::vector<std::shared_ptr<const Block>> previous_assessments;
    // Optional author-declared identities of the visible multiple-choice options.
    // Empty denotes a legacy representation, never implicit positional consent.
    std::vector<std::string> option_ids;
};
// Reserved IDs refer to the exact options of the publication immediately
// preceding the first explicit identity declaration for this block.
[[nodiscard]] inline std::string legacy_choice_option_id(std::size_t index) {
    return "legacy_option_"+std::to_string(index);
}
// Both templates come from the authenticated loader. Admit a saved pre-format
// source without rewriting its bytes or relaxing the permitted repair.
[[nodiscard]] inline bool assertion_source_allowed(const Block& block,
        AssertionMode mode,std::string_view candidate) {
    if(!block.output_check||block.output_check->assertion_check!=mode)return false;
    return assertion_source_allowed(mode,block.initial_code,candidate)||
        (block.source_format_original_initial_code&&
         assertion_source_allowed(mode,*block.source_format_original_initial_code,candidate));
}
struct Page {
    std::string stable_id;
    std::vector<Block> blocks;
    // Explicit authored narration metadata, resolved with the lesson fallback.
    // An absent value means the reader's preference remains authoritative.
    std::optional<std::string> narration_language;
};
// Presentation-only relationships, authored at the lesson root so no historical
// block fingerprint, answer or storage slot changes when a reference is linked.
struct ReferenceAfter { std::string activity; std::vector<std::string> blocks; };
// Compiler and puzzle dependencies use the same stable compiler owners and
// completion evidence as references. They allocate no new progress slots.
struct ActivityAfter { std::string activity; std::vector<std::string> prerequisites; };
// A before-retirement reading snapshot is archival provenance, never a second
// active lesson. Full pages retain wording as well as the old visibility graph.
struct StateRetirementHistory {
    std::vector<std::string> retired;
    std::vector<StatePage> current;
    std::vector<Page> pages;
    bool compiler_puzzles_required = false;
    std::vector<ReferenceAfter> reference_after;
    std::vector<ActivityAfter> activity_after;
    std::string raw_json, sha256;
    // Legacy snapshots did not record an overlay. A present null records its
    // exact absence; a present object owns these root and per-block fields.
    // Neither form may borrow authoring from the current lesson.
    bool has_text_semantics = false;
    std::map<std::string,TextSemantics> text_semantics;
    // New snapshots bind their exact publication to an authenticated global
    // editorial prefix. Absence retains the legacy interpretation unchanged.
    std::optional<std::size_t> editorial_prefix;
};
// Authenticated presentation before one explicit editorial return. It is
// archival reading provenance, never another active activity or state slot.
struct StateEditorialReturn { std::string id, previous_raw_json; };
// A closed text-only review reconstructed from an actual earlier editorial
// prefix. It supplies reading provenance, never an activity or response slot.
struct StateReadingRevision {
    std::size_t editorial_prefix = 0;
    std::map<std::string, std::string> previous_blocks;
    // Only a closed, authenticated first adoption can bridge the original
    // positional page identity. Ordinary editorial archives keep stable IDs.
    bool positional_page_identity = false;
    // A bibliography archive retains authoritative authoring separately from
    // the block payload; null means that field really was unmarked.
    std::map<std::string,std::optional<TextSemantics>> previous_explanation_semantics;
    bool bibliography_only = false;
};
// A complete positional page authenticated against a closed publication pair.
// Original blocks retain their old native compiler identities; current_owners
// only maps their narration back to today's anchors. Neither becomes an active
// activity, an authored history format or an adopted execution receipt.
struct StatePositionalReadingPage {
    std::size_t page = 0;
    std::vector<std::string> current_owners;
    Page original;
};
struct SourceFormatRevision {
    std::string id, raw_json, sha256;
};
// Authenticated source-only C++ identifier revision. The historical block is
// kept as a complete archival snapshot, never a second response or draft.
// Native loading restores its old names before any existing source-format
// projection when checking the immutable state signature.
struct IdentifierRenameRevision {
    std::string id, raw_json, before_sha256, after_sha256;
};
struct MathTextRevision {
    std::string id, field, raw_json, sha256;
    std::optional<TextSemantics> semantic_before;
};
// Text-only review of an existing math_matching_drag response. Grading,
// source/target IDs, card counts and historical response address stay fixed.
// The current authored strings remain visible; the raw original is used for
// exact matching evaluation and old text-semantic reading origins.
struct MathMatchingTextRevision {
    std::string id, raw_json, before_sha256, after_sha256;
    std::size_t editorial_index = 0;
};
struct PublicationReadingEpoch {
    std::string digest;
    std::vector<std::string> changed_blocks;
    std::vector<StatePage> previous_pages, pages;
};
struct StateLayout {
    int version = 0;
    std::string locale;
    std::vector<StatePage> origin, current;
    std::map<std::string,std::string> page_successors, block_successors;
    bool has_publication_history = false;
    std::set<std::string> revised_payloads;
    std::vector<PublicationReadingEpoch> publication_epochs;
    std::map<std::string, StateFamily> family;
    std::vector<StateAddition> additions;
    std::map<std::string, std::string> signatures;
    std::string lineage, legacy_lineage;
    std::string raw_json;
    std::vector<StateRetirement> retired;
    std::vector<StateRetirementHistory> retirement_history;
    std::vector<OrderRefinement> order_refinements;
    std::vector<SourceFormatRevision> source_format_revisions;
    std::vector<IdentifierRenameRevision> identifier_rename_revisions;
    std::vector<MathTextRevision> math_text_revisions;
    std::vector<MathMatchingTextRevision> math_matching_text_revisions;
    std::vector<ChoiceRevision> choice_revisions;
    std::vector<OutputLabelRevision> output_label_revisions;
    std::vector<CompilerRevision> compiler_revisions;
    std::vector<CompilerCaseOrderRevision> compiler_case_order_revisions;
    std::vector<CompilerCaseRevision> compiler_case_revisions;
    std::vector<StateEditorialReturn> editorial_returns;
    std::vector<StateReadingRevision> reading_revisions;
    std::vector<StatePositionalReadingPage> positional_reading_pages;
    // Computed by the loader; ordinary state preparation does not reparse JSON.
    bool has_editorial_returns = false;
    // Complete, loader-authenticated alternative to the recovered addition
    // manifest. Keys are immutable addition ordinals, not display positions.
    std::map<std::size_t, std::string> published_reading_code_signatures;
};
struct Lesson {
    std::string id, title, locale, raw_json;
    std::filesystem::path source_path;
    std::string catalog_domain;
    std::vector<Page> pages;
    StateLayout state_layout;
    std::vector<ReferenceAfter> reference_after;
    std::vector<ActivityAfter> activity_after;
    std::optional<std::string> narration_language;
    std::vector<Block> retired_blocks;
    bool compiler_puzzles_required = false;
    // Exact lesson-owned public strings; paths are rooted at the lesson and
    // have no invented block identity or effect on stored exercise addresses.
    std::map<std::string,TextSemantics> text_semantics;
    std::optional<CourseEdition> course_edition;
    // Runtime-only result of validating an exact courseEditionSource copy.
    // This identifies reviewed content, never a response/draft/receipt owner.
    struct AuthenticatedSource {
        std::string lesson_id, path, document_sha256;
        bool operator==(const AuthenticatedSource&) const = default;
    };
    std::optional<AuthenticatedSource> course_edition_source;
};

// Only explicit, fully validated source provenance can carry a closed review
// into a new edition. All progress identities continue to use lesson.id.
[[nodiscard]] inline bool reviewed_source_owner(const Lesson& lesson,const Block& block,
        std::string_view source_lesson,std::string_view source_owner) {
    return block.stable_id==source_owner&&
        (lesson.id==source_lesson||
         (lesson.course_edition&&lesson.course_edition_source&&
          lesson.course_edition_source->lesson_id==source_lesson));
}

// Preserves the identities of existing stdout objectives while allowing the
// separately authored compile-time diagnostic contract to gate the same flow.
[[nodiscard]] bool has_compiler_objective(const Block&);
// Accepts only one reviewed statement inserted at a statement boundary in main.
// The remaining C++ tokens must be the initial source; comments/spacing may vary.
[[nodiscard]] std::optional<CompileDiagnosticSource> prepare_compile_diagnostic_source(const Block&, std::string_view candidate);
[[nodiscard]] std::optional<CompileDiagnosticSource> prepare_project_compile_diagnostic_source(
    const Block&,const CppProjectFiles& candidate_files,const std::vector<std::string>& candidate_sources);
void validate_reference_relationships(const Lesson&);
void validate_activity_relationships(const Lesson&);
[[nodiscard]] std::optional<StatePosition> stable_block_position(const Lesson&, std::string_view stable_id);
// Pure lookup used by catalog progress and lesson navigation alike. Keep it
// adjacent to the state-layout definition so small portable catalog binaries
// do not need to link the unrelated compiler-evaluation lesson component.
[[nodiscard]] inline bool retired_block(const Lesson& lesson, std::string_view stable_id) {
    return std::ranges::any_of(lesson.state_layout.retired,
        [&](const auto& entry) { return entry.id == stable_id; });
}
// Resolve an archived reader anchor without rewriting its historical bookmark.
[[nodiscard]] std::optional<StatePosition> active_block_successor(const Lesson&, std::string_view stable_id);
[[nodiscard]] std::optional<StatePosition> reference_activity(const Lesson&, const Block& reference);
[[nodiscard]] std::vector<StatePosition> activity_prerequisites(const Lesson&, const Block& activity);
// A source compiler remains a reader/advance gate for a dependent puzzle,
// including paths through other compilers. Isolated legacy compiler chains do
// not become mandatory, and historical progress counters retain their owners.
[[nodiscard]] bool compiler_is_puzzle_prerequisite(const Lesson&, const Block& compiler);
// Deterministic framing of the authored objective, independent of prose or an
// imported exercise response. The platform hashes this with the executed draft.
[[nodiscard]] std::string reference_objective_frame(const Lesson&, const Block& activity);
// Execution view of an authenticated predecessor. Root prerequisites remain
// current; historical case guidance owns only its archived semantic fields.
// Complete reading versions use their own retirementHistory overlay instead.
[[nodiscard]] Block compiler_case_order_previous_block(
    const Block&, const CompilerCaseOrderRevision&);
[[nodiscard]] Block compiler_case_revision_previous_block(
    const Block&, const CompilerCaseRevision&);
[[nodiscard]] Block compiler_case_revision_after_block(
    const Block&, const CompilerCaseRevision&);
// Fragments and their canonical permutation only; prose and view placement do
// not change an ordering draft's representation. The platform hashes this frame.
[[nodiscard]] std::string order_representation_frame(const Block&);
[[nodiscard]] std::string choice_representation_frame(const Block&);

// Only an authenticated prompt revision supplies an alternate evaluation
// source. All callers share this fallback to the ordinary authored JSON.
[[nodiscard]] std::string_view math_evaluation_source(const Block&);

// These keys deliberately retain the Android lesson identity and original slots.
[[nodiscard]] std::string exercise_key(const Lesson&, const Block&);
[[nodiscard]] std::string draft_key(std::string_view route_id, const Lesson&, const Block&);
[[nodiscard]] std::size_t storage_page(const Lesson&, std::size_t display_page);
[[nodiscard]] std::size_t display_page(const Lesson&, std::size_t storage_page);

struct AnswerEvaluation { bool correct = false; std::string feedback; };
[[nodiscard]] std::string incorrect_feedback(const Block&,std::optional<std::size_t> selected={});
[[nodiscard]] AnswerEvaluation evaluate_text_answer(const Block&, std::string_view answer);
[[nodiscard]] AnswerEvaluation evaluate_choice(const Block&, std::size_t option);
[[nodiscard]] AnswerEvaluation evaluate_order(const Block&, std::span<const std::size_t> order);
[[nodiscard]] AnswerEvaluation evaluate_hole_answers(const Block&, std::span<const std::string> answers);
[[nodiscard]] AnswerEvaluation evaluate_drag_answers(const Block&, std::span<const std::size_t> choices);
[[nodiscard]] std::string normalize_cpp_answer(std::string_view answer);
[[nodiscard]] bool uses_single_line_answer(const Block&);

// A technical failure/stale execution is never an educational answer. An
// explicitly authored normal nonzero exit can be part of the requested result.
// No heart ledger is involved.
// Independent of the public OutputVerdict. Only an authenticated contradiction
// can consume an attempt. A missing observation remains retryable.
enum class ProcedureVerdict { not_applicable, accredited, contradicted, insufficient };
struct FreshExecution {
    std::uint64_t source_revision = 0;
    bool compilation_succeeded = false;
    bool execution_succeeded = false;
    int exit_code = -1;
    std::string standard_input, standard_output;
    std::optional<std::string> executable;
    // Runtime stderr only. Build diagnostics never enter this field.
    std::string standard_error;
    // The process runner, not stdout or a stored answer, authenticates normal
    // completion. execution_succeeded retains its historical zero-exit meaning.
    bool execution_completed = false;
    bool rejection_probe_correct = false;
    bool report_probe_correct = false;
    bool named_rule_probe_correct = false;
    bool indexed_unique_transfer_probe_correct = false;
    std::string indexed_unique_transfer_request_fingerprint;
    bool defaulted_move_policy_probe_correct = false;
    std::string defaulted_move_policy_request_fingerprint;
    bool independent_copy_assignment_probe_correct = false;
    std::string independent_copy_assignment_request_fingerprint;
    bool move_assignment_invariant_probe_correct = false;
    std::string move_assignment_invariant_request_fingerprint;
    bool array_owner_read_probe_correct = false;
    std::string array_owner_read_request_fingerprint;
    bool array_copy_move_probe_correct = false;
    std::string array_copy_move_request_fingerprint;
    bool array_return_take_probe_correct = false;
    std::string array_return_take_request_fingerprint;
    bool polymorphic_destruction_probe_correct = false;
    std::string polymorphic_destruction_request_fingerprint;
    bool virtual_lifetime_probe_correct = false;
    std::string virtual_lifetime_request_fingerprint;
    bool derived_preparation_probe_correct = false;
    std::string derived_preparation_request_fingerprint;
    bool abstract_interface_probe_correct = false;
    std::string abstract_interface_request_fingerprint;
    bool interface_collection_probe_correct = false;
    std::string interface_collection_request_fingerprint;
    bool polymorphic_clone_probe_correct = false;
    std::string polymorphic_clone_request_fingerprint;
    bool dual_interface_probe_correct = false;
    std::string dual_interface_request_fingerprint;
    bool local_int_check_correct = false;
    std::string local_int_check_feedback;
    std::string local_int_request_fingerprint;
    bool local_string_check_correct = false;
    std::string local_string_check_feedback;
    std::string local_string_request_fingerprint;
    bool open_battery_probe_correct = false;
    bool cmake_graph_correct = false;
    bool assertion_abort_verified = false;
    bool assertion_repair_probes_correct = false;
    bool boolean_battery_probe_correct = false;
    std::string boolean_battery_probe_feedback;
    // A private normal-termination witness authenticates the complete Win32
    // exit value for this objective, including legitimate nonzero values.
    std::optional<std::uint32_t> boolean_battery_exit_code;
    std::string boolean_battery_request_fingerprint;
    bool reduction_probe_correct = false;
    std::string reduction_probe_feedback;
    std::string reduction_request_fingerprint;
    bool integer_battery_probe_correct = false;
    bool integer_battery_client_correct = false;
    std::string integer_battery_probe_feedback;
    std::optional<std::uint32_t> integer_battery_exit_code;
    std::string integer_battery_request_fingerprint;
    bool adjustment_project_probe_correct = false;
    std::string adjustment_project_probe_feedback;
    std::string adjustment_project_request_fingerprint;
    bool named_rule_battery_correct = false;
    std::string named_rule_battery_feedback;
    std::string named_rule_battery_request_fingerprint;
    std::string named_rule_constant_variation_request_fingerprint;
    std::string named_rule_constant_variation_feedback;
    // Live CMake evidence is bound to its complete request. This does not
    // replace or change any persisted historical completion receipt.
    std::string cmake_graph_request_fingerprint{};
    bool input_check_correct = false;
    std::string input_check_feedback;
    std::string input_request_fingerprint;
    bool local_role_check_correct = false;
    std::string local_role_check_feedback;
    std::string local_role_request_fingerprint;
    // A source-protected private probe actually compiled and its process
    // completed. This binds resumable rejection feedback, never an approval.
    // Missing evidence, launch failures, cancellation and timeouts stay empty.
    // Process completion does not assert a normal return from the private main.
    std::string private_probe_review_fingerprint;
    ProcedureVerdict procedure_verdict = ProcedureVerdict::not_applicable;
    std::string procedure_reason;
};
enum class OutputVerdict { unavailable, correct, incorrect };
struct OutputEvaluation {
    OutputVerdict verdict = OutputVerdict::unavailable;
    std::string feedback;
    bool stdout_correct = false;
    bool stderr_correct = false;
    bool exit_code_correct = true;
    std::string feedback_path;
};
[[nodiscard]] OutputEvaluation evaluate_output_check(
    const OutputCheck&, const FreshExecution&, std::uint64_t current_revision);

} // namespace lgaed::curriculum

