#pragma once
#include "core/cpp_project.hpp"
#include "core/named_rule_check.hpp"
#include "core/named_rule_battery_check.hpp"
#include "core/open_battery_check.hpp"
#include "core/boolean_battery_check.hpp"
#include "core/reduction_check.hpp"
#include "core/integer_battery_check.hpp"
#include "core/cmake_graph_check.hpp"
#include "core/adjustment_project_check.hpp"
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

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lgaed::curriculum {
struct OutputCheck;
struct FreshExecution;
enum class RejectionOperation;
enum class ReportMode;
enum class AssertionMode;
struct OutputEvaluation;
struct Block;
}

namespace lgaed::windows {

// Provide an accurate Win32 policy-denial diagnostic without treating an
// unstarted executable as a failed student program or successful puzzle case.
[[nodiscard]] std::string cpp_launch_failure_message(std::uint32_t error,
    std::string_view executable_utf8, bool build_tool);

enum class CppPhaseStatus {
    not_started, completed, cancelled, timed_out, output_limit, launch_failed
};

struct CppPhaseResult {
    CppPhaseStatus status = CppPhaseStatus::not_started;
    std::optional<std::uint32_t> exit_code;
    // Exact bytes from separate redirected streams, including whitespace/CRLF.
    std::string stdout_bytes;
    std::string stderr_bytes;
    [[nodiscard]] bool succeeded() const noexcept {
        return status == CppPhaseStatus::completed && exit_code == std::uint32_t{0};
    }
    bool operator==(const CppPhaseResult&) const = default;
};

// A diagnostic objective compares two fresh compilation-only attempts. A zero
// line interval and empty code preserve diagnostics for an unrelated edit but
// cannot accredit a rejection. No executable is linked or run in this mode.
struct CppDiagnosticRequest {
    std::string control_source_utf8;
    std::string expected_error_code;
    std::uint32_t first_line = 0, last_line = 0;
    std::optional<curriculum::CppProjectDiagnostic> project;
    bool operator==(const CppDiagnosticRequest&) const = default;
};
struct CppCompilerDiagnostic {
    std::string code;
    std::filesystem::path source;
    std::uint32_t line = 0, column = 0;
    bool operator==(const CppCompilerDiagnostic&) const = default;
};
struct CppDiagnosticEvidence {
    CppPhaseResult control;
    std::vector<CppCompilerDiagnostic> errors;
    std::string source_sha256, control_sha256;
    bool expected_rejection = false;
    struct Unit {
        std::string source;
        CppPhaseResult phase;
    };
    std::vector<Unit> control_units, candidate_units;
    CppPhaseResult control_link, candidate_link;
};

struct CppRunRequest {
    std::uint64_t request_id = 0;
    std::uint64_t revision = 0;
    std::string source_utf8;
    std::string stdin_utf8;
    curriculum::CppProjectFiles project_files;
    std::vector<std::string> source_files;
    std::optional<curriculum::CmakeConfig> cmake;
    // Stable existing lesson draft identity; no student-visible pathname.
    std::string project_key;
    enum class Action {compile_run,configure,build,execute};
    Action action=Action::compile_run;
    // C++ runs under Windows/MSVC. Retain an explicit backend field for
    // source-bound proof contracts; no alternate compiler is supported.
    enum class Backend {native_msvc};
    Backend backend=Backend::native_msvc;
    std::filesystem::path projects_directory;
    std::chrono::milliseconds compile_timeout{60000};
    std::chrono::milliseconds execution_timeout{5000};
    std::size_t output_limit_bytes = 1024 * 1024;
    std::optional<CppDiagnosticRequest> diagnostic;
    // Opt-in, source-pinned diagnostic function review; never enabled by a
    // free laboratory or by a project without this reviewed C++ objective.
    std::optional<curriculum::RejectionOperation> rejection_probe;
    std::optional<curriculum::ReportMode> observation_probe;
    std::optional<curriculum::NamedRuleExecutionProbe> named_rule_probe;
    // A lesson-owned, opt-in, independent two-owner identity witness.
    std::optional<curriculum::CppIndexedUniqueTransferProbe> indexed_unique_transfer_probe;
    // A sealed root declaration may ask the Windows worker to compile three
    // independent move/copy programs, never the learner-visible extra cases.
    std::optional<curriculum::CppDefaultedMovePolicy> defaulted_move_policy_probe;
    std::optional<curriculum::CppIndependentCopyAssignmentPolicy> independent_copy_assignment_probe;
    std::optional<curriculum::CppMoveAssignmentInvariantPolicy> move_assignment_invariant_probe;
    std::optional<curriculum::CppArrayOwnerReadPolicy> array_owner_read_probe;
    std::optional<curriculum::CppArrayCopyMovePolicy> array_copy_move_probe;
    std::optional<curriculum::CppArrayReturnTakePolicy> array_return_take_probe;
    std::optional<curriculum::CppPolymorphicDestructionPolicy> polymorphic_destruction_probe;
    std::optional<curriculum::CppVirtualLifetimeDispatchPolicy> virtual_lifetime_probe;
    std::optional<curriculum::CppDerivedPreparationPolicy> derived_preparation_probe;
    std::optional<curriculum::CppAbstractInterfacePolicy> abstract_interface_probe;
    std::optional<curriculum::CppInterfaceCollectionPolicy> interface_collection_probe;
    std::optional<curriculum::CppPolymorphicClonePolicy> polymorphic_clone_probe;
    std::optional<curriculum::CppDualInterfacePolicy> dual_interface_probe;
    std::optional<curriculum::OpenBatteryProbeSpec> open_battery_probe;
    std::optional<curriculum::CppLocalIntCheck> local_int_check;
    std::optional<curriculum::CppLocalStringCheck> local_string_check;
    std::optional<curriculum::AssertionMode> assertion_mode;
    // Ordinary CMake builds and private probes do not need to parse the
    // entire generated target graph. Enable only for structure-aware checks.
    bool capture_cmake_graph = false;
    // The lesson loader supplies this immutable root-authored contract.
    // It travels with the specific request and cannot be graded from text.
    std::optional<curriculum::CmakeGraphRequirement> cmake_graph_check;
    std::optional<curriculum::BooleanBatterySpec> boolean_battery_probe;
    std::optional<curriculum::ReductionSpec> reduction_probe;
    std::optional<curriculum::IntegerBatterySpec> integer_battery_probe;
    // Captured before starting the checker. A later client run cannot promote
    // a checker whose request did not already carry its sealed prerequisite.
    std::string integer_battery_prerequisite;
    // A constructed component, client and battery are assessed together from
    // this immutable request; no prerequisite from another revision is used.
    std::optional<curriculum::AdjustmentProjectSpec> adjustment_project_probe;
    // Copied from the owner's sealed initial observation before this request
    // starts. A later faulty run cannot promote an already finished repair.
    std::string cmake_initial_observation_prerequisite;
    // Opt-in private stdin observations of the same compiled executable.
    // Last so previously published aggregate request initializers keep meaning.
    std::optional<curriculum::CppInputCheck> input_check;
    // Name-independent scalar roles have their own capture and receipt domain.
    std::optional<curriculum::CppLocalRoleCheck> local_role_check;
};
struct CppLocalRoleObservation {
    std::uint32_t role_index=0,probe_index=0;
    std::string instrumented_source_sha256;
    CppPhaseResult compilation,execution;
};
struct CppLocalRoleEvidence {
    std::vector<std::uint32_t> binding;
    std::vector<CppLocalRoleObservation> observations;
    std::string request_fingerprint,binding_fingerprint;
};
struct CppInputEvidence {
    std::string source_sha256, standard_input, executable_sha256;
    CppPhaseResult execution;
};
struct CppInputFunctionEvidence {
    std::string source_sha256, driver_sha256;
    CppPhaseResult compilation, execution;
};
struct CppInputProcedureEvidence {
    std::string source_sha256, driver_sha256, standard_input;
    CppPhaseResult compilation, execution;
};
struct CppLocalIntEvidence {
    std::string instrumented_source_sha256;
    CppPhaseResult compilation, execution;
};
struct CppLocalStringEvidence {
    std::string instrumented_source_sha256;
    CppPhaseResult compilation, execution;
};
struct CppRejectionProbe {
    std::string source_sha256;
    CppPhaseResult compilation, execution;
};

struct CppObservationProbe {
    std::string source_sha256, standard_input;
    CppPhaseResult compilation, execution;
};

struct CppAssertionProbe {
    std::string source_sha256, standard_input;
    CppPhaseResult compilation, execution;
};
struct CppNamedRuleProbe {
    std::string source_sha256, project_sha256;
    CppPhaseResult compilation, execution;
    // Produced with the actual private run. This authenticates resumable
    // rejection only; existing successful-probe predicates are unchanged.
    std::string review_request_fingerprint;
};
struct CppIndexedUniqueTransferEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppArrayReturnTakeEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppPolymorphicDestructionEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppVirtualLifetimeEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppDerivedPreparationEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppAbstractInterfaceEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppInterfaceCollectionEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppPolymorphicCloneEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppDualInterfaceEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppArrayCopyMoveEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppArrayOwnerReadEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppMoveAssignmentInvariantEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppIndependentCopyAssignmentEvidence {
    std::string driver_sha256, program_sha256, request_fingerprint;
    CppPhaseResult compilation, execution;
};
struct CppDefaultedMovePhaseEvidence {
    std::string driver_sha256;
    CppPhaseResult compilation, execution;
};
struct CppDefaultedMovePolicyEvidence {
    std::string program_sha256, request_fingerprint;
    std::array<CppDefaultedMovePhaseEvidence,3> phases;
};
struct CppNamedRuleConstantVariationProbe {
    std::size_t index=0;
    // The generated private driver and the complete varied program are both
    // regenerated from the authenticated original request before capture.
    CppNamedRuleProbe proof;
};
struct CppNamedRuleBatteryBaseline {
    std::string request_fingerprint, source_sha256;
    CppPhaseResult compilation, execution;
};
struct CppNamedRuleBatteryEvidence {
    std::string original_program_fingerprint;
    std::vector<curriculum::NamedRuleBatteryRun> runs;
    // For a single-file public trial with prepared stdin, independently run
    // the unchanged submitted program with empty stdin before mutating it.
    // Legacy empty-input batteries still compare directly to the public run.
    std::optional<CppNamedRuleBatteryBaseline> aggregate_baseline;
};
struct CppOpenBatteryEvidence {
    std::string original_project_fingerprint;
    std::vector<curriculum::OpenBatteryRun> runs;
};
struct CppBooleanBatteryEvidence {
    std::string original_program_fingerprint;
    std::vector<curriculum::BooleanBatteryRun> runs;
};
struct CppReductionEvidence {
    std::string original_program_fingerprint;
    std::vector<curriculum::ReductionRun> runs;
};
struct CppIntegerBatteryEvidence {
    std::string original_program_fingerprint;
    std::vector<curriculum::IntegerBatteryRun> runs;
};
struct CppAdjustmentProjectEvidence {
    std::string original_program_fingerprint;
    std::vector<curriculum::AdjustmentProjectRun> runs;
};

// Read-only CMake File API evidence, pinned to the submitted project/configuration.
// Build dependencies are distinct from actual linker library fragments. Neither
// a successful configure nor a matching stdout grants a curricular achievement.
struct CppCmakeTargetEvidence {
    std::string name, type, source_directory;
    std::vector<std::string> compiled_sources, build_dependencies, link_libraries, artifacts;
    // Observed author commands from a matching CMake configure, not
    // compiler defaults or a regex against arbitrary source text.
    bool explicit_cxx20 = false, explicit_extensions_off = false;
    // Actual C++ include paths from File API plus student commands executed
    // at configure time, not inferred from a successful build or stdout.
    std::vector<std::string> include_directories;
    std::vector<std::string> authored_public_include_directories;
    std::vector<std::string> authored_private_include_directories;
    std::vector<std::string> authored_compile_options;
    std::vector<std::string> effective_compile_options;
    // Every C++ compile group has a nonzero final MSVC warning level. Keep
    // command order for this fact; the historical option list is deduplicated.
    bool msvc_warnings_effective = false;
};
struct CppCmakeTargetListApplication {
    std::vector<std::string> targets;
    bool used_append=false;
};
struct CppCmakeGraphEvidence {
    std::string project_fingerprint, configuration_fingerprint, project_name;
    std::vector<CppCmakeTargetEvidence> targets;
    // New fields are appended so historical aggregate initializations stay valid.
    std::string minimum_cmake_version;
    std::vector<std::pair<std::string,std::string>> authored_option_defaults;
    std::vector<std::pair<std::string,std::string>> authored_status_messages;
    std::vector<CppCmakeTargetListApplication> authored_target_lists;
};
// This separately compiled result is bound to the OFF configuration fingerprint.
struct CppCmakeOptionProbe {
    std::uint64_t request_id=0,revision=0;
    std::string project_fingerprint,configuration_fingerprint,target_type,error_utf8;
    std::optional<std::string> executable;
    CppPhaseResult compilation,execution,configuration;
    std::optional<CppCmakeGraphEvidence> graph;
    // Bind the independently built OFF result to its actual private input,
    // action, revision and complete structural request, not the ON case.
    std::string request_fingerprint;
};
// Keep platform API names as aliases while the authored root contract lives
// in the curriculum core, independent of the Windows runner.
using CppCmakeRequiredTarget = curriculum::CmakeRequiredTarget;
using CppCmakeGraphRequirement = curriculum::CmakeGraphRequirement;
struct CppCmakeGraphVerdict {
    bool correct = false;
    std::string reason;
};
struct CppRunResult {
    std::uint64_t request_id = 0;
    std::uint64_t revision = 0;
    std::filesystem::path run_directory;
    CppPhaseResult compilation;
    CppPhaseResult execution;
    CppPhaseResult configuration;
    std::string project_fingerprint,configuration_fingerprint,target_type;
    std::optional<std::string> executable;
    std::filesystem::path artifact;
    std::string error_utf8;
    std::optional<CppCmakeGraphEvidence> cmake_graph;
    std::optional<CppCmakeOptionProbe> cmake_option_probe;
    std::optional<CppDiagnosticEvidence> diagnostic;
    std::optional<CppRejectionProbe> rejection_probe;
    std::optional<CppNamedRuleProbe> named_rule_probe;
    std::vector<CppLocalIntEvidence> local_int_evidence;
    std::string local_int_request_fingerprint;
    std::vector<CppLocalStringEvidence> local_string_evidence;
    std::string local_string_request_fingerprint;
    std::optional<CppIndexedUniqueTransferEvidence> indexed_unique_transfer_evidence;
    std::optional<CppDefaultedMovePolicyEvidence> defaulted_move_policy_evidence;
    std::optional<CppIndependentCopyAssignmentEvidence> independent_copy_assignment_evidence;
    std::optional<CppMoveAssignmentInvariantEvidence> move_assignment_invariant_evidence;
    std::optional<CppArrayOwnerReadEvidence> array_owner_read_evidence;
    std::optional<CppArrayCopyMoveEvidence> array_copy_move_evidence;
    std::optional<CppArrayReturnTakeEvidence> array_return_take_evidence;
    std::optional<CppPolymorphicDestructionEvidence> polymorphic_destruction_evidence;
    std::optional<CppVirtualLifetimeEvidence> virtual_lifetime_evidence;
    std::optional<CppDerivedPreparationEvidence> derived_preparation_evidence;
    std::optional<CppAbstractInterfaceEvidence> abstract_interface_evidence;
    std::optional<CppInterfaceCollectionEvidence> interface_collection_evidence;
    std::optional<CppPolymorphicCloneEvidence> polymorphic_clone_evidence;
    std::optional<CppDualInterfaceEvidence> dual_interface_evidence;
    std::optional<CppNamedRuleBatteryEvidence> named_rule_battery_evidence;
    std::string named_rule_battery_request_fingerprint;
    std::optional<CppOpenBatteryEvidence> open_battery_evidence;
    std::vector<CppObservationProbe> observation_probes;
    std::vector<CppAssertionProbe> assertion_probes;
    std::optional<CppBooleanBatteryEvidence> boolean_battery_evidence;
    std::string boolean_battery_request_fingerprint;
    std::optional<CppReductionEvidence> reduction_evidence;
    std::string reduction_request_fingerprint;
    std::optional<CppIntegerBatteryEvidence> integer_battery_evidence;
    std::string integer_battery_request_fingerprint;
    std::optional<CppAdjustmentProjectEvidence> adjustment_project_evidence;
    std::string adjustment_project_request_fingerprint;
    std::vector<CppNamedRuleConstantVariationProbe> named_rule_constant_variation_probes;
    std::string named_rule_constant_variation_request_fingerprint;
    std::string cmake_initial_observation_request_fingerprint;
    // Captured inside the verified CMake workspace while holding its lock,
    // before an eventual later revision can replace the generated executable.
    std::string cmake_artifact_fingerprint;
    // Presentation-only roots captured with this run. Never use shortened
    // diagnostics for compiler evidence, fingerprints, saved state or I/O.
    std::filesystem::path diagnostic_source_directory;
    std::filesystem::path diagnostic_control_source_directory;
    std::filesystem::path diagnostic_build_directory;
    std::string input_request_fingerprint, input_executable_sha256;
    std::vector<CppInputEvidence> input_evidence;
    std::optional<CppInputFunctionEvidence> input_function_evidence;
    std::optional<CppInputFunctionEvidence> input_interface_evidence;
    std::vector<CppInputProcedureEvidence> input_procedure_evidence;
    std::vector<CppInputProcedureEvidence> input_reference_evidence;
    std::optional<CppLocalRoleEvidence> local_role_evidence;
    std::string local_role_request_fingerprint;
    // Cleanup has one cumulative wait allowance per run, independent of the
    // number of private phases. A busy workspace is an infrastructure failure.
    std::chrono::milliseconds private_file_wait{};
    bool private_file_busy = false;
};
struct CppCmakeInitialObservationCapture {
    std::string request_fingerprint, component_fingerprint, artifact_fingerprint;
    bool warning_observed = false;
    bool failure_observed = false;
};
struct CppProjectAvailability {
    bool configured=false,built=false;
    std::string project_fingerprint,configuration_fingerprint,target_type;
    std::filesystem::path workspace,artifact;
};
// Structural evidence must belong to the same fresh compiled + executed
// revision and generated CMake configuration, never an old File API reply.
// It does not by itself grant a saved curriculum achievement.
[[nodiscard]] std::string cpp_local_int_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_local_string_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_local_role_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] CppCmakeGraphVerdict evaluate_cmake_graph(
    const CppRunRequest&, const CppRunResult&, const CppCmakeGraphRequirement&);

// Read-only inspection. Never configures, builds, executes or rewrites a draft.
[[nodiscard]] CppProjectAvailability inspect_cpp_project(const CppRunRequest&);

// Bind an opt-in private identity witness to the exact student request.
// This is an internal frame, not a persisted answer or learner achievement.
[[nodiscard]] std::string cpp_indexed_unique_transfer_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_defaulted_move_policy_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_independent_copy_assignment_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_move_assignment_invariant_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_array_owner_read_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_array_copy_move_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_array_return_take_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_polymorphic_destruction_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_virtual_lifetime_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_derived_preparation_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_abstract_interface_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_interface_collection_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_polymorphic_clone_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_dual_interface_request_fingerprint(
    const CppRunRequest& request);
[[nodiscard]] std::string cpp_input_request_fingerprint(const CppRunRequest& request);

// Blocking adapter: invoke on an owned worker, never the window thread. A stop
// request kills the entire child job before returning. The caller rejects stale
// request/revision results. This is bounded execution, not a security sandbox.
[[nodiscard]] CppRunResult run_cpp(const CppRunRequest& request,
    std::stop_token stop = {});

// Reparse the captured compiler streams and verify both phases and the exact
// request/revision; a cached summary boolean is never execution evidence.
[[nodiscard]] bool expected_compile_diagnostic(const CppRunRequest&, const CppRunResult&);
// The same compilation-only capture can prove that the requested rejection
// was not obtained. Both control and candidate must have fully succeeded in
// the requested compile/link phase; technical/incomplete results have no grade.
[[nodiscard]] bool accepted_compile_diagnostic(const CppRunRequest&, const CppRunResult&);
[[nodiscard]] bool different_project_diagnostic(const CppRunRequest&, const CppRunResult&);
// Reconstruct the closed lesson objective from this exact visible snapshot.
// Unrelated edits retain diagnostics but leave the accreditation fields empty.
[[nodiscard]] CppDiagnosticRequest prepare_cpp_diagnostic_request(const curriculum::Block&, const CppRunRequest&);

// Keep capture and the shared curriculum evaluator byte-exact. At the Windows
// boundary, also accept CRT text-mode CRLF for authored LF-only output goals.
// Explicit CR, spaces and the presence of a final newline remain significant.
[[nodiscard]] curriculum::OutputEvaluation evaluate_cpp_output_check(
    const curriculum::OutputCheck&, const curriculum::FreshExecution&, std::uint64_t current_revision);

// Capture only the completed phases belonging to this exact request/revision.
// A normal nonzero process code is distinct from cancellation, timeout, launch
// failure, output overflow or an abnormal Windows termination. No UI is used.
[[nodiscard]] curriculum::FreshExecution capture_cpp_execution(
    const CppRunRequest&, const CppRunResult&);
// Ephemeral proof binding used again when a captured execution is consumed.
// It does not change any existing persisted program or CMake receipt frame.
[[nodiscard]] std::string cpp_boolean_battery_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_named_rule_battery_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_named_rule_review_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_named_rule_constant_variation_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_reduction_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_integer_battery_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_adjustment_project_request_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_cmake_graph_request_fingerprint(const CppRunRequest&);
// The component normalizes only the permitted expression file to its original
// bytes. The build description, other files, target and configuration remain
// exact, while source revision/input/action are intentionally not part of it.
[[nodiscard]] std::string cpp_cmake_initial_observation_component_fingerprint(const CppRunRequest&);
[[nodiscard]] std::string cpp_cmake_initial_observation_request_fingerprint(const CppRunRequest&);
// A Build may supply only its real warning; an Execute may supply only its
// observed original failure. Completion joins them only for the same bound
// component and artifact. No phases or diagnostics are synthesized here.
[[nodiscard]] std::optional<CppCmakeInitialObservationCapture>
capture_cpp_cmake_initial_observation(const CppRunRequest&, const CppRunResult&);
// Stable client provenance includes all project paths and all protected file
// bytes. Only the editable test file's contents are omitted from this frame.
[[nodiscard]] std::string cpp_integer_battery_component_fingerprint(const CppRunRequest&);

} // namespace lgaed::windows

