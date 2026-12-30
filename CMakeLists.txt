cmake_minimum_required(VERSION 4.4.5)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use a build preset; in-source builds would mix generated files with imported content.")
endif()

include(cmake/WindowsCxxStandard.cmake)
set(CMAKE_USER_MAKE_RULES_OVERRIDE_CXX "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WindowsCxxStandard.cmake")
project(LearnGameAndEngineDev VERSION 0.1.0 LANGUAGES CXX RC)
include(cmake/NativeHeaderDependencies.cmake)

option(LGAED_STATE_IMPORT_QA_ONLY
    "Build only the four published native state-import regressions with the official Windows toolchain" OFF)
option(LGAED_NARRATION_PLAYER_QA_ONLY
    "Build only the three real Windows narration-player probes with the official Windows toolchain" OFF)
option(LGAED_READER_BUILD_QA_ONLY
    "Build the original curricular readers and run focused catalog, compiler and Win32 regressions without audio playback" OFF)
option(LGAED_READER_REVISION_QA_ONLY
    "Build only the live-file reader reload regression with real Windows controls and controlled PCM" OFF)
option(LGAED_READER_REVISION_REGRESSIONS_ONLY
    "Within ReaderRevision, run the seven close/reopen regressions without repeating live-file" OFF)
if(LGAED_READER_REVISION_REGRESSIONS_ONLY AND NOT LGAED_READER_REVISION_QA_ONLY)
    message(FATAL_ERROR "LGAED_READER_REVISION_REGRESSIONS_ONLY requires the ReaderRevision toolchain profile.")
endif()
option(LGAED_CATALOG_U1_QA_ONLY
    "Build only the complete native catalog and four U1 editor regressions with the official Windows toolchain" OFF)
option(LGAED_MATH_EDITORIAL_QA_ONLY
    "Within ReaderBuild, run only the real math-worker prompt revision and native/imported reader preservation test" OFF)
if(LGAED_MATH_EDITORIAL_QA_ONLY AND NOT LGAED_READER_BUILD_QA_ONLY)
    message(FATAL_ERROR "LGAED_MATH_EDITORIAL_QA_ONLY requires the ReaderBuild toolchain profile.")
endif()
option(LGAED_MATH_ORDERING_QA_ONLY
    "Within ReaderBuild, run only shared ordering authoring and real Win32/worker ordering controls" OFF)
if(LGAED_MATH_ORDERING_QA_ONLY AND
        (NOT LGAED_READER_BUILD_QA_ONLY OR LGAED_MATH_EDITORIAL_QA_ONLY))
    message(FATAL_ERROR "LGAED_MATH_ORDERING_QA_ONLY requires ReaderBuild without MathEditorial.")
endif()
option(LGAED_NARRATION_WORKER_QA_ONLY
    "Build and test real Spanish Kokoro synthesis and playback failure diagnostics without a reader or audio endpoint" OFF)
option(LGAED_CODE_SCOPE_QA_ONLY
    "Build only authenticated nested-code presentation and retirement contracts with the real Windows reader" OFF)
option(LGAED_CURRENT_READERS_QA_ONLY
    "Build and run the current U2L3/U2L5 readers and archived U2L5 scenario with real Kokoro playback" OFF)
option(LGAED_U12_READER_QA_ONLY
    "Build and run the three original U12L4 published-seventeen reader regressions with real Kokoro playback" OFF)
option(LGAED_U11_EDITORIAL_READER_QA_ONLY
    "Build and run the ten original published U11 editorial reader regressions with real Kokoro playback" OFF)
option(LGAED_COMPILER_HISTORICAL_READER_QA_ONLY
    "Build and run the fourteen original historical compiler reader regressions with real Kokoro playback" OFF)
option(LGAED_U6_DIAGNOSTIC_READER_QA_ONLY
    "Build and run the three original U6 diagnostic reader flows with real Kokoro playback" OFF)
set(_lgaed_qa_mode_count 0)
foreach(_mode LGAED_STATE_IMPORT_QA_ONLY LGAED_NARRATION_PLAYER_QA_ONLY
        LGAED_READER_BUILD_QA_ONLY LGAED_CATALOG_U1_QA_ONLY LGAED_READER_REVISION_QA_ONLY
        LGAED_NARRATION_WORKER_QA_ONLY LGAED_U12_READER_QA_ONLY
        LGAED_U11_EDITORIAL_READER_QA_ONLY LGAED_COMPILER_HISTORICAL_READER_QA_ONLY
        LGAED_U6_DIAGNOSTIC_READER_QA_ONLY LGAED_CURRENT_READERS_QA_ONLY LGAED_CODE_SCOPE_QA_ONLY)
    if(${_mode})
        math(EXPR _lgaed_qa_mode_count "${_lgaed_qa_mode_count} + 1")
    endif()
endforeach()
if(_lgaed_qa_mode_count GREATER 1)
    message(FATAL_ERROR "Select only one focused Windows QA mode in each build directory.")
endif()

include(cmake/VerifyNativeToolchain.cmake)
lgaed_verify_native_toolchain()
include(cmake/VerifyNativeDependencies.cmake)
lgaed_verify_native_dependencies()
if(_lgaed_qa_mode_count GREATER 0)
    include(cmake/WindowsStateImportQaTools.cmake)
    lgaed_select_windows_state_import_qa_tools()
else()
    include(cmake/WindowsRuntimeTools.cmake)
    lgaed_select_windows_runtime_tools()
endif()

include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "/Zc:__cplusplus")
unset(LGAED_CPP23_MODE_VERIFIED CACHE)
check_cxx_source_compiles([=[
#include <expected>
#include <utility>
static_assert(__cplusplus == 202302L && _MSVC_LANG == 202302L);
constexpr int language_probe() { if consteval { return 23; } else { return 0; } }
static_assert(language_probe() == 23);
int main() { std::expected<int,int> value = 23; return value.value() == 23 ? 0 : 1; }
]=] LGAED_CPP23_MODE_VERIFIED)
unset(CMAKE_REQUIRED_FLAGS)
if(NOT LGAED_CPP23_MODE_VERIFIED)
    message(FATAL_ERROR "The selected Windows compiler must provide the exact C++23 language profile and library.")
endif()
message(STATUS "Windows C++${CMAKE_CXX_STANDARD}: ${LGAED_CPP_STANDARD_OPTION}")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

get_filename_component(_lgaed_checkout_name "${CMAKE_SOURCE_DIR}" NAME)
if(_lgaed_checkout_name MATCHES "^LearnGameAndEngineDev-(Work|Codex)$")
    set(_lgaed_initial_profile "${CMAKE_MATCH_1}")
else()
    set(_lgaed_initial_profile "")
endif()
set(LGAED_DEFAULT_PROFILE "${_lgaed_initial_profile}" CACHE STRING "Default development data profile (Work or Codex)")
set_property(CACHE LGAED_DEFAULT_PROFILE PROPERTY STRINGS Work Codex)
if(NOT LGAED_DEFAULT_PROFILE MATCHES "^(Work|Codex)$")
    message(FATAL_ERROR "Select -DLGAED_DEFAULT_PROFILE=Work or Codex for this checkout.")
endif()

# The developer explicitly authorized C:/LGAED-Dep for this Windows
# project's dependencies. Replace any cached E:-drive path on local builds;
# only a disposable, GitHub-hosted CI runner may select its own temp root.
set(_lgaed_authorized_dependencies "C:/LGAED-Dep")
if("$ENV{GITHUB_ACTIONS}" STREQUAL "true" AND "$ENV{RUNNER_ENVIRONMENT}" STREQUAL "github-hosted")
    set(LGAED_DEP_ROOT "${_lgaed_authorized_dependencies}" CACHE PATH
        "LearnGameAndEngineDev dependency root (isolated CI may override)")
else()
    set(LGAED_DEP_ROOT "${_lgaed_authorized_dependencies}" CACHE PATH
        "User-authorized LearnGameAndEngineDev dependencies" FORCE)
endif()
file(TO_CMAKE_PATH "${LGAED_DEP_ROOT}" LGAED_DEP_ROOT)
file(TO_CMAKE_PATH "$ENV{VCToolsInstallDir}" LGAED_EDUCATIONAL_VC_ROOT)
file(TO_CMAKE_PATH "$ENV{WindowsSdkDir}" LGAED_EDUCATIONAL_SDK_ROOT)
set(LGAED_EDUCATIONAL_STRICT_MSVC false)
if("$ENV{LGAED_HOSTED_MSVC_QA}" STREQUAL "1")
    set(LGAED_EDUCATIONAL_STRICT_MSVC true)
endif()
configure_file(cmake/native_build_config.hpp.in generated/native_build_config.hpp @ONLY)

add_library(lgaed_host_options INTERFACE)
target_compile_definitions(lgaed_host_options INTERFACE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_compile_options(lgaed_host_options INTERFACE /utf-8 /W4 /permissive- /Zc:__cplusplus /EHsc)
target_include_directories(lgaed_host_options INTERFACE
    "${CMAKE_SOURCE_DIR}/native"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_executable(lgaed_cpp_tool_host native/platform/windows/cpp_tool_host.cpp)
target_link_libraries(lgaed_cpp_tool_host PRIVATE lgaed_host_options user32)
set_target_properties(lgaed_cpp_tool_host PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

add_library(lgaed_core STATIC native/core/profile.cpp native/core/compile_check.cpp native/core/lesson.cpp native/core/lesson_state.cpp native/core/lesson_page_reach.cpp native/core/text_semantics.cpp native/core/cpp_project.cpp native/core/image_resource.cpp native/core/simulation.cpp
    native/core/catalog.cpp native/core/audio_schedule.cpp native/core/learning_flow.cpp native/core/view_preferences.cpp native/core/narration_state.cpp native/core/scientific_calculator.cpp native/core/smo.cpp native/core/smo_native.cpp)
target_link_libraries(lgaed_core PUBLIC lgaed_host_options)

add_library(lgaed_platform_windows STATIC
    native/platform/windows/environment.cpp
    native/platform/windows/profile_migration.cpp
    native/platform/windows/content_loader.cpp
    native/platform/windows/bibliography_revision.cpp
    native/platform/windows/narration_preferences.cpp
    native/platform/windows/catalog_loader.cpp
    native/platform/windows/audio_generation.cpp
    native/platform/windows/narration_worker.cpp
    native/platform/windows/narration_cpu_policy.cpp
    native/platform/windows/narration_player.cpp
    native/platform/windows/system_speech.cpp
    native/platform/windows/system_speech_process.cpp
    native/platform/windows/state_store.cpp
    native/platform/windows/android_import.cpp
    native/platform/windows/cpp_project_history.cpp
    native/platform/windows/cpp_runner.cpp
    native/platform/windows/cpp_semantics.cpp
    native/platform/windows/compiler_completion.cpp)
# The curricular loader is a large C++23 translation unit. Without /bigobj,
# MSVC can exhaust the classic COFF section limit (C1128) in Debug builds.
# Scope the flag to this source, not the whole project or student programs.
set_source_files_properties(native/platform/windows/content_loader.cpp
    PROPERTIES COMPILE_OPTIONS "/bigobj")
# The runner's many independently verified C++23 probes also exceed the
# classic COFF section ceiling under some MSVC Debug toolsets.
set_source_files_properties(native/platform/windows/cpp_runner.cpp
    PROPERTIES COMPILE_OPTIONS "/bigobj")
target_link_libraries(lgaed_platform_windows PUBLIC lgaed_core lgaed_host_options)
add_dependencies(lgaed_platform_windows lgaed_cpp_tool_host)
target_link_libraries(lgaed_platform_windows PRIVATE shell32 shlwapi sapi ole32 oleaut32 advapi32 windowsapp runtimeobject bcrypt xmllite version)

# Reuse the same real Windows state-test executable for full builds and the
# ReaderBuild/StateImport QA profiles. These three focused CLI modes read the
# currently published lessons, generate only private QA state, and need no
# presentation library or historical compiler fixture files.
function(lgaed_add_compiler_guidance_state_target)
    if(TARGET lgaed_compiler_guidance_state_tests)
        return()
    endif()
    add_executable(lgaed_compiler_guidance_state_tests
        native/platform/windows/compiler_guidance_state_tests.cpp
        native/platform/windows/math_matching_text_state_tests.cpp
        native/platform/windows/indexed_unique_transfer_state_tests.cpp
        native/platform/windows/defaulted_move_policy_state_tests.cpp
        native/platform/windows/independent_copy_assignment_state_tests.cpp
        native/platform/windows/move_assignment_invariant_state_tests.cpp
        native/platform/windows/array_owner_read_state_tests.cpp
        native/platform/windows/array_copy_move_state_tests.cpp
        native/platform/windows/array_return_take_state_tests.cpp
        native/platform/windows/polymorphic_destruction_state_tests.cpp
        native/platform/windows/virtual_lifetime_dispatch_state_tests.cpp
        native/platform/windows/derived_preparation_state_tests.cpp
        native/platform/windows/abstract_interface_state_tests.cpp
        native/platform/windows/interface_collection_state_tests.cpp
        native/platform/windows/polymorphic_clone_state_tests.cpp
        native/platform/windows/dual_interface_state_tests.cpp)
    target_link_libraries(lgaed_compiler_guidance_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    # Keep the explicit offline recovery utility independent of the portable
    # compiler-guidance fixture and its intentionally closed source list.
    add_executable(lgaed_u3l4_storage_recovery_tests
        native/platform/windows/u3l4_storage_recovery_tests.cpp)
    target_link_libraries(lgaed_u3l4_storage_recovery_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.u3l4_storage_recovery
        COMMAND lgaed_u3l4_storage_recovery_tests --self-test)
    set_tests_properties(native.u3l4_storage_recovery PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
endfunction()

# Execute the actual Windows loader, compiler-completion and StateStore
# contracts for U2 variables in isolated QA profiles. The source-only
# GCC/Clang/hosted-MSVC probes cannot replace these native integration tests.
function(lgaed_add_local_variable_state_tests)
    if(TARGET lgaed_local_int_state_tests)
        return()
    endif()
    add_executable(lgaed_local_int_state_tests
        native/platform/windows/local_int_state_tests.cpp)
    target_link_libraries(lgaed_local_int_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.local_int_state COMMAND lgaed_local_int_state_tests)
    set_tests_properties(native.local_int_state PROPERTIES
        TIMEOUT 180 RUN_SERIAL TRUE)

    add_executable(lgaed_local_string_state_tests
        native/platform/windows/local_string_state_tests.cpp)
    target_link_libraries(lgaed_local_string_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.local_string_state COMMAND lgaed_local_string_state_tests)
    set_tests_properties(native.local_string_state PROPERTIES
        TIMEOUT 360 RUN_SERIAL TRUE)
    include("${CMAKE_SOURCE_DIR}/cmake/InputDependencyTests.cmake")
    lgaed_add_input_dependency_state_tests("${CMAKE_SOURCE_DIR}")
    lgaed_add_local_role_state_tests("${CMAKE_SOURCE_DIR}")
    lgaed_add_local_dependency_receipt_tests("${CMAKE_SOURCE_DIR}")
    add_custom_target(lgaed_local_variable_state_qa_targets
        DEPENDS lgaed_local_int_state_tests lgaed_local_string_state_tests
            lgaed_input_dependency_state_tests lgaed_input_probe_tests
            lgaed_local_role_state_tests lgaed_local_role_probe_tests
            lgaed_local_dependency_receipt_tests)
endfunction()

# Shared native integration probe for all fourteen P3 source owners. Unlike
# independent C++ fixtures, this opens every opt-in through both Windows
# lesson loaders, then verifies cross-lesson receipts and saved drafts in one
# isolated StateStore profile. Run in focused and full Windows test builds.
function(lgaed_add_p3_ownership_shared_state_target)
    if(TARGET lgaed_p3_ownership_authoring_state_tests)
        return()
    endif()
    add_executable(lgaed_p3_ownership_authoring_state_tests
        native/platform/windows/p3_ownership_authoring_state_tests.cpp)
    target_link_libraries(lgaed_p3_ownership_authoring_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.p3_ownership_shared_state
        COMMAND lgaed_p3_ownership_authoring_state_tests)
    set_tests_properties(native.p3_ownership_shared_state
        PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
endfunction()

function(lgaed_add_named_rule_source_tests)
    if(TARGET lgaed_named_rule_check_tests)
        return()
    endif()
    add_executable(lgaed_named_rule_check_tests native/core/named_rule_check_tests.cpp)
    target_link_libraries(lgaed_named_rule_check_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.named_rule_source COMMAND lgaed_named_rule_check_tests)
    set_tests_properties(native.named_rule_source PROPERTIES TIMEOUT 30)
endfunction()

function(lgaed_add_cpp_expression_repair_tests)
    if(TARGET lgaed_cpp_expression_repair_tests)
        return()
    endif()
    add_executable(lgaed_cpp_expression_repair_tests
        native/core/cpp_expression_repair_tests.cpp)
    target_link_libraries(lgaed_cpp_expression_repair_tests PRIVATE lgaed_host_options)
    add_test(NAME native.cpp_expression_repair COMMAND lgaed_cpp_expression_repair_tests)
    set_tests_properties(native.cpp_expression_repair PROPERTIES TIMEOUT 30)
endfunction()

# Keep diagnostic semantics available in both local Windows test profiles.
function(lgaed_add_rejection_diagnostic_facts_tests)
    if(TARGET lgaed_rejection_diagnostic_facts_tests)
        return()
    endif()
    add_executable(lgaed_rejection_diagnostic_facts_tests
        native/core/rejection_diagnostic_facts_tests.cpp)
    target_link_libraries(lgaed_rejection_diagnostic_facts_tests PRIVATE lgaed_host_options)
    add_test(NAME native.rejection_diagnostic_facts COMMAND lgaed_rejection_diagnostic_facts_tests)
    set_tests_properties(native.rejection_diagnostic_facts PROPERTIES TIMEOUT 30)
endfunction()

# The import/player modes still build the complete production core/platform
# libraries and their original test translation units. Neither configures
# presentation, shader assets or the synthesis runtime, which these probes do
# not use. All native toolchain/dependency/C++23 checks remain mandatory.
if(LGAED_STATE_IMPORT_QA_ONLY OR LGAED_NARRATION_PLAYER_QA_ONLY)
    include(CTest)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "Focused Windows QA requires BUILD_TESTING=ON.")
    endif()
    if(LGAED_STATE_IMPORT_QA_ONLY)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        include(cmake/StateImportTests.cmake)
        lgaed_add_state_import_tests("${CMAKE_CURRENT_BINARY_DIR}/qa/state-import")
        # The three real-lesson CLI paths use no fixture files from the full
        # guidance suite. Run them here against the same native StateStore,
        # full/progress loaders and immutable historical owners.
        lgaed_add_p3_ownership_shared_state_target()
        lgaed_add_compiler_guidance_state_target()
        lgaed_add_local_variable_state_tests()
        add_test(NAME native.math_matching_text_live
            COMMAND lgaed_compiler_guidance_state_tests --math-matching-text-live)
        add_test(NAME native.general_choice_live
            COMMAND lgaed_compiler_guidance_state_tests --general-choice-live)
        add_test(NAME native.identifier_rename_live
            COMMAND lgaed_compiler_guidance_state_tests --identifier-rename-live)
        add_test(NAME native.indexed_unique_transfer_state_live
            COMMAND lgaed_compiler_guidance_state_tests --indexed-unique-transfer-state-live)
        add_test(NAME native.defaulted_move_policy_state_live
            COMMAND lgaed_compiler_guidance_state_tests --defaulted-move-policy-state-live)
        add_test(NAME native.independent_copy_assignment_state_live
            COMMAND lgaed_compiler_guidance_state_tests --independent-copy-assignment-state-live)
        add_test(NAME native.move_assignment_invariant_state_live
            COMMAND lgaed_compiler_guidance_state_tests --move-assignment-invariant-state-live)
        add_test(NAME native.array_owner_read_state_live
            COMMAND lgaed_compiler_guidance_state_tests --array-owner-read-state-live)
        add_test(NAME native.array_copy_move_state_live
            COMMAND lgaed_compiler_guidance_state_tests --array-copy-move-state-live)
        add_test(NAME native.array_return_take_state_live
            COMMAND lgaed_compiler_guidance_state_tests --array-return-take-state-live)
        add_test(NAME native.polymorphic_destruction_state_live
            COMMAND lgaed_compiler_guidance_state_tests --polymorphic-destruction-state-live)
        add_test(NAME native.virtual_lifetime_state_live
            COMMAND lgaed_compiler_guidance_state_tests --virtual-lifetime-state-live)
        add_test(NAME native.derived_preparation_state_live
            COMMAND lgaed_compiler_guidance_state_tests --derived-preparation-state-live)
        add_test(NAME native.abstract_interface_state_live
            COMMAND lgaed_compiler_guidance_state_tests --abstract-interface-state-live)
        add_test(NAME native.interface_collection_state_live
            COMMAND lgaed_compiler_guidance_state_tests --interface-collection-state-live)
        add_test(NAME native.polymorphic_clone_state_live
            COMMAND lgaed_compiler_guidance_state_tests --polymorphic-clone-state-live)
        add_test(NAME native.dual_interface_state_live
            COMMAND lgaed_compiler_guidance_state_tests --dual-interface-state-live)
        set_tests_properties(native.math_matching_text_live
            native.general_choice_live native.identifier_rename_live
            native.indexed_unique_transfer_state_live
            native.defaulted_move_policy_state_live
            native.independent_copy_assignment_state_live
            native.move_assignment_invariant_state_live
            native.array_owner_read_state_live
            native.array_copy_move_state_live
            native.array_return_take_state_live
            native.polymorphic_destruction_state_live
            native.virtual_lifetime_state_live
            native.derived_preparation_state_live
            native.abstract_interface_state_live
            native.interface_collection_state_live
            native.polymorphic_clone_state_live
            native.dual_interface_state_live
            PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
        # The remaining guidance modes still require fixtures from the full
        # native configuration; the StateImport profile does not run those modes.
        message(STATUS "Focused native import QA: historical suites and exact runtime stderr; no application, reader or audio verification.")
    else()
        include(cmake/NarrationPlayerTests.cmake)
        lgaed_add_narration_player_tests("${CMAKE_CURRENT_BINARY_DIR}/qa/narration-player")
        message(STATUS "Focused native narration-player QA: two real Windows playback probes and one failure diagnostic; no synthesis, application or reader verification.")
    endif()
    return()
endif()

if(LGAED_NARRATION_WORKER_QA_ONLY)
    include(CTest)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "Focused narration-worker QA requires BUILD_TESTING=ON.")
    endif()
    if(NOT IS_DIRECTORY "${LGAED_NARRATION_RESOURCES}" OR NOT IS_DIRECTORY "${LGAED_ENGLISH_RESOURCES}")
        message(FATAL_ERROR "Focused narration-worker QA requires existing authenticated Kokoro and English resource directories.")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    include(cmake/NarrationRuntime.cmake)
    lgaed_add_narration_runtime(NarrationHost)
    include(cmake/NarrationWorkerTests.cmake)
    lgaed_add_narration_worker_tests()
    add_test(NAME native.simulation_narration COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_curriculum_visible_semantics.py"
        CurriculumVisibleSemanticsTest.test_simulation_prepares_only_static_authored_fields_not_future_states)
    set_tests_properties(native.simulation_narration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    lgaed_add_concept_diagram_narration_test()
    set_tests_properties(native.narration_spanish_pcm PROPERTIES
        ENVIRONMENT "LGAED_REQUIRE_NEW_SPANISH_SYNTHESIS=1")
    include(cmake/NarrationPlayerTests.cmake)
    lgaed_add_narration_player_failure_test()
    message(STATUS "Focused narration-worker QA: native worker, Spanish PCM and real player failure diagnostic; no successful playback or reader verification.")
    return()
endif()

include(cmake/CurricularWindows.cmake)

if(LGAED_READER_REVISION_QA_ONLY)
    include(CTest)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "LGAED_READER_REVISION_QA_ONLY requires BUILD_TESTING=ON.")
    endif()
    include(cmake/ReaderRevisionTests.cmake)
    if(LGAED_READER_REVISION_REGRESSIONS_ONLY)
        lgaed_add_reader_revision_tests("${CMAKE_SOURCE_DIR}"
            insert insert-forward retire-insert reorder prose other-page unheard-negative)
        message(STATUS "Focused reader revision regressions: seven close/reopen scenarios with real Windows controls and PCM playback; live-file is verified separately.")
    else()
        lgaed_add_reader_revision_tests("${CMAKE_SOURCE_DIR}" live-file worker-recovery)
        message(STATUS "Focused reader revision QA: automatic live-file reload, first pending passage, real editor history and Windows PCM playback; no neural voice quality claim.")
    endif()
    return()
endif()

# One production model and native control, shared by ReaderBuild and the app.
function(lgaed_add_simulation_tests)
    add_executable(lgaed_simulation_tests native/core/simulation_tests.cpp)
    target_link_libraries(lgaed_simulation_tests PRIVATE lgaed_core)
    add_test(NAME native.simulation_model COMMAND lgaed_simulation_tests)
    add_executable(lgaed_simulation_view_tests native/presentation/windows/simulation_view_tests.cpp)
    target_link_libraries(lgaed_simulation_view_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.simulation_view COMMAND lgaed_simulation_view_tests "${CMAKE_CURRENT_BINARY_DIR}/simulation-captures")
    add_executable(lgaed_simulation_lesson_tests native/presentation/windows/simulation_lesson_tests.cpp)
    target_link_libraries(lgaed_simulation_lesson_tests PRIVATE lgaed_curricular_windows)
    target_compile_definitions(lgaed_simulation_lesson_tests PRIVATE LGAED_FOR_PREVIEW=L"${CMAKE_SOURCE_DIR}/docs/examples/for_visual_lesson.json")
    add_test(NAME native.simulation_lesson COMMAND lgaed_simulation_lesson_tests
        "${CMAKE_SOURCE_DIR}/docs/examples/array_runs_simulation.json"
        "${CMAKE_SOURCE_DIR}/native/presentation/windows/fixtures/simulation_state_layout.json"
        "${CMAKE_SOURCE_DIR}/docs/examples/array_runs_empty_text_simulation.json"
        "${CMAKE_SOURCE_DIR}/docs/examples/for_execution_trace_lesson.json"
        "${CMAKE_CURRENT_BINARY_DIR}/simulation-captures")
    add_test(NAME native.simulation_step_card_wheel COMMAND lgaed_simulation_lesson_tests
        --step-card-wheel
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__repeticion_y_terminacion/lesson_construir_un_proceso_de_recarga.json")
    set_tests_properties(native.simulation_step_card_wheel PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME native.simulation_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_simulation.py)
    # Focused Windows QA: build the native model, UI and lesson tests without
    # compiling or launching the complete application.
    add_custom_target(lgaed_simulation_qa_targets
        DEPENDS lgaed_simulation_tests lgaed_simulation_view_tests lgaed_simulation_lesson_tests)
    set_tests_properties(native.simulation_model native.simulation_authoring PROPERTIES TIMEOUT 30)
    set_tests_properties(native.simulation_view native.simulation_lesson PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
endfunction()

# Keep reader gesture and diagnostic checks independent of the graphics app.
function(lgaed_add_reader_interaction_tests)
    # These modes exercise the production curricular controls in hidden Win32
    # hosts. They do not need the application, SMO shaders or audio synthesis.
    add_executable(lgaed_code_gutter_wheel_tests native/presentation/windows/code_gutter_tests.cpp)
    target_link_libraries(lgaed_code_gutter_wheel_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.code_gutter_wheel COMMAND lgaed_code_gutter_wheel_tests --wheel-zoom)
    add_executable(lgaed_lesson_scroll_tests native/presentation/windows/lesson_view_tests.cpp)
    target_link_libraries(lgaed_lesson_scroll_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.reader_interaction COMMAND lgaed_lesson_scroll_tests --scroll-repaint)
    add_executable(lgaed_diagnostic_path_tests native/presentation/windows/compile_diagnostic_view_tests.cpp)
    target_link_libraries(lgaed_diagnostic_path_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.diagnostic_paths COMMAND lgaed_diagnostic_path_tests --diagnostic-paths)
    set_tests_properties(native.code_gutter_wheel native.reader_interaction native.diagnostic_paths
        PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_custom_target(lgaed_reader_interaction_qa_targets DEPENDS
        lgaed_code_gutter_wheel_tests lgaed_lesson_scroll_tests lgaed_diagnostic_path_tests)
endfunction()

# Keep these authoring checks available in both local Windows QA profiles.
# They use disposable documents and never rewrite published lesson assets.
function(lgaed_add_order_editorial_authoring_tests)
    add_test(NAME native.order_equivalence_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_order_equivalence_authoring.py)
    set_tests_properties(native.order_equivalence_authoring PROPERTIES TIMEOUT 30)
    add_test(NAME native.ordinary_explanation_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_ordinary_explanation_revision.py)
    set_tests_properties(native.ordinary_explanation_authoring PROPERTIES TIMEOUT 120)
endfunction()

# Keep the selective History contract available in both local Windows QA
# profiles. Fixtures come from a pinned complete publication and authenticated
# authoring operations, and are written only inside the build directory.
function(lgaed_add_selective_recovery_tests)
    add_executable(lgaed_cpp_history_training_tests
        native/platform/windows/cpp_history_training_tests.cpp)
    target_link_libraries(lgaed_cpp_history_training_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.cpp_history_training COMMAND lgaed_cpp_history_training_tests)
    set_tests_properties(native.cpp_history_training PROPERTIES TIMEOUT 40)

    add_test(NAME native.p2_u3_workflow_authoring COMMAND ${_lgaed_state_fixture_python}
        -m unittest discover -s "${CMAKE_SOURCE_DIR}/scripts/curriculum"
        -p test_p2_u3_workflow_declaration.py)
    set_tests_properties(native.p2_u3_workflow_authoring PROPERTIES TIMEOUT 120)

    set(_selective_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective")
    set(_selective_fixtures
        "${_selective_fixture_dir}/u3-selective.before.json"
        "${_selective_fixture_dir}/u3-selective.after.json"
        "${_selective_fixture_dir}/u3-selective.reordered.json"
        "${_selective_fixture_dir}/u3-aggregate.before.json"
        "${_selective_fixture_dir}/u3-aggregate.adopted.json"
        "${_selective_fixture_dir}/u3-current.json"
        "${_selective_fixture_dir}/manifest.json")
    add_custom_command(OUTPUT ${_selective_fixtures}
        COMMAND ${_lgaed_state_fixture_python}
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/selective_recovery_fixture_source.py"
            --output-dir "${_selective_fixture_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/selective_recovery_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/published_adoption_fixtures.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/published_adoption_pins.json"
            "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/comprobaciones_repetibles/lesson_reorganizar_la_descripcion_conservando_el_comprobador.json"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/code_format_compat.py"
        COMMENT "Authenticating the U3 selective-recovery lesson and individual-case proposal"
        VERBATIM)
    add_custom_target(lgaed_selective_recovery_fixtures DEPENDS ${_selective_fixtures})
    add_dependencies(lgaed_cpp_project_view_tests lgaed_selective_recovery_fixtures)
    add_test(NAME native.cpp_project_u3_selective_individual
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-selective-individual "${_selective_fixture_dir}/u3-selective.after.json")
    set_tests_properties(native.cpp_project_u3_selective_individual
        PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    set(_cotizaciones_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/cotizaciones-continuity")
    set(_cotizaciones_files "${_cotizaciones_dir}/before.json" "${_cotizaciones_dir}/after.json")
    add_custom_command(OUTPUT ${_cotizaciones_files}
        COMMAND ${_lgaed_state_fixture_python}
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/cotizaciones_continuity_fixture.py"
            --output-dir "${_cotizaciones_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/cotizaciones_continuity_fixture.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        VERBATIM)
    add_custom_target(lgaed_cotizaciones_continuity_fixtures DEPENDS ${_cotizaciones_files})
    add_dependencies(lgaed_cpp_project_view_tests lgaed_cotizaciones_continuity_fixtures)
    add_test(NAME native.cpp_project_u2_cotizaciones_continuity
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u2-cotizaciones-continuity "${_cotizaciones_dir}/after.json")
    set_tests_properties(native.cpp_project_u2_cotizaciones_continuity PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
endfunction()

# Shared by the complete application test configuration and the focused real
# math-worker QA. Fixtures are pinned Git publications plus an in-memory
# authoring proposal; this never rewrites the curricular lesson.
function(lgaed_add_math_prompt_editorial_test)
    set(_math_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/assetcheck-prompt")
    set(_math_before "${_math_fixture_dir}/assetcheck-prompt-before.json")
    set(_math_after "${_math_fixture_dir}/assetcheck-prompt-after.json")
    add_custom_command(OUTPUT "${_math_before}" "${_math_after}"
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/math_prompt_fixture_source.py"
            --output-dir "${_math_fixture_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/math_prompt_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        COMMENT "Authenticating the original AssetCheck math prompt and its explicit editorial proposal"
        VERBATIM)
    add_custom_target(lgaed_math_prompt_editorial_fixture DEPENDS "${_math_before}" "${_math_after}")
    add_dependencies(lgaed_editorial_matching_view_tests lgaed_math_prompt_editorial_fixture lgaed_narration_runtime)
    add_test(NAME native.assetcheck_prompt_editorial COMMAND lgaed_editorial_matching_view_tests
        --assetcheck-prompt "${_math_before}" "${_math_after}")
    set_tests_properties(native.assetcheck_prompt_editorial PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)

    set(_table_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/math-multi-input-feedback")
    set(_table_fixtures
        "${_table_fixture_dir}/before.json" "${_table_fixture_dir}/first.json"
        "${_table_fixture_dir}/second.json" "${_table_fixture_dir}/tampered.json")
    add_custom_command(OUTPUT ${_table_fixtures}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_math_multi_input_feedback_revision.py"
            --output-dir "${_table_fixture_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_math_multi_input_feedback_revision.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        COMMENT "Generating successive numeric table feedback revisions"
        VERBATIM)
    add_custom_target(lgaed_math_multi_input_feedback_fixture DEPENDS ${_table_fixtures})
    add_dependencies(lgaed_editorial_matching_view_tests lgaed_math_multi_input_feedback_fixture)
    add_test(NAME native.math_multi_input_feedback_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_math_multi_input_feedback_revision.py)
    add_test(NAME native.math_multi_input_feedback_editorial
        COMMAND lgaed_editorial_matching_view_tests --multi-input-feedback "${_table_fixture_dir}")
    set_tests_properties(native.math_multi_input_feedback_authoring PROPERTIES TIMEOUT 30)
    set_tests_properties(native.math_multi_input_feedback_editorial PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
endfunction()

# Keep the original three-editor reader regression on its immutable publication.
# The current two-editor flows retain their own registration and learner state.
function(lgaed_add_archived_required_compiler_reader_test)
    set(_u2l5_archive_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u2l5-archived-reader")
    set(_u2l5_archive "${_u2l5_archive_dir}/lesson_enteros_y_aproximaciones.json")
    set(_u2l5_archive_manifest "${_u2l5_archive_dir}/manifest.json")
    add_custom_command(OUTPUT "${_u2l5_archive}" "${_u2l5_archive_manifest}"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/u2l5_archived_reader_fixture_source.py"
            --output-dir "${_u2l5_archive_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u2l5_archived_reader_fixture_source.py"
        COMMENT "Authenticating the original U2L5 reader publication from local Git history"
        VERBATIM)
    add_custom_target(lgaed_u2l5_archived_reader_fixture
        DEPENDS "${_u2l5_archive}" "${_u2l5_archive_manifest}")
    add_dependencies(lgaed_lesson_reader_tests lgaed_u2l5_archived_reader_fixture)
    add_test(NAME native.archived_required_compiler_reader
        COMMAND lgaed_lesson_reader_tests --archived-required-compiler "${_u2l5_archive}")
    # Restore the original reader scenario's bounded budget; phase idle guards
    # remain inside the test. This is separate from the two-publication case.
    set_tests_properties(native.archived_required_compiler_reader PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)
endfunction()

if(LGAED_CODE_SCOPE_QA_ONLY OR LGAED_CURRENT_READERS_QA_ONLY OR LGAED_U12_READER_QA_ONLY OR LGAED_U11_EDITORIAL_READER_QA_ONLY
        OR LGAED_COMPILER_HISTORICAL_READER_QA_ONLY OR LGAED_U6_DIAGNOSTIC_READER_QA_ONLY)
    include(CTest)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "Focused curricular reader QA requires BUILD_TESTING=ON.")
    endif()
    if(NOT IS_DIRECTORY "${LGAED_NARRATION_RESOURCES}" OR NOT IS_DIRECTORY "${LGAED_ENGLISH_RESOURCES}")
        message(FATAL_ERROR "Focused curricular reader QA requires existing authenticated Kokoro and English resource directories.")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    include(cmake/NarrationRuntime.cmake)
    lgaed_add_narration_runtime(NarrationHost)
    if(NOT LGAED_CODE_SCOPE_QA_ONLY)
        lgaed_add_curricular_reader_test_targets()
    endif()
    if(LGAED_CODE_SCOPE_QA_ONLY)
        include(cmake/CodeScopeTests.cmake)
        lgaed_add_code_scope_tests()
        message(STATUS "Focused code-scope QA: exact baseline and original owner, nested native controls, source-preserving authoring/retirement contracts and real mathematical validation/Kokoro playback.")
    elseif(LGAED_CURRENT_READERS_QA_ONLY)
        add_dependencies(lgaed_lesson_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
        add_test(NAME native.curricular_color_reader COMMAND lgaed_lesson_reader_tests --curricular-colors)
        set_tests_properties(native.curricular_color_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
        add_test(NAME native.required_compiler_reader COMMAND lgaed_lesson_reader_tests --required-compiler)
        # Both publications execute their two editors and replay real narration.
        # The observed first editor alone took 184 s; per-phase idle guards remain.
        set_tests_properties(native.required_compiler_reader PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE)
        lgaed_add_archived_required_compiler_reader_test()
        message(STATUS "Focused current reader QA: both original U2L3/U2L5 flows plus the archived U2L5 reader scenario, real Kokoro playback and MSVC execution.")
    elseif(LGAED_U12_READER_QA_ONLY)
        add_dependencies(lgaed_lesson_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
        include(cmake/U12PublishedReaderTests.cmake)
        lgaed_add_u12_published_reader_tests()
        message(STATUS "Focused U12 reader QA: three original published-seventeen reader phases with real Kokoro playback.")
    elseif(LGAED_U11_EDITORIAL_READER_QA_ONLY)
        add_dependencies(lgaed_lesson_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
        include(cmake/StateImportTests.cmake)
        include(cmake/U11EditorialReaderTests.cmake)
        lgaed_add_u11_editorial_reader_tests()
        message(STATUS "Focused U11 editorial reader QA: ten original published assignment/remainder phases with real Kokoro playback.")
    elseif(LGAED_COMPILER_HISTORICAL_READER_QA_ONLY)
        add_dependencies(lgaed_u11_declarations_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
        include(cmake/StateImportTests.cmake)
        include(cmake/CompilerHistoricalReaderTests.cmake)
        lgaed_add_compiler_historical_reader_tests()
        message(STATUS "Focused compiler historical reader QA: fourteen original U11/U12 phases with real compilation and Kokoro playback.")
    else()
        include(cmake/CompilerContractFixtures.cmake)
        include(cmake/U6DiagnosticReaderTests.cmake)
        lgaed_add_u6_diagnostic_reader_tests()
        message(STATUS "Focused U6 diagnostic reader QA: three original flows covering twelve diagnostics with real compilation and Kokoro playback.")
    endif()
    message(STATUS "Focused curricular reader QA requires an active Windows render endpoint; no application, shaders or numerical backends are configured.")
    return()
endif()

# The focused reader profile executes the same catalog test as the full build.
# Its historical inputs retain the existing exporters, paths and immutable pins.
function(lgaed_add_catalog_history_fixtures)
    set(LGAED_RETIREMENT_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u1-d1933ed")
    set(LGAED_RETIREMENT_FIXTURES
        "${LGAED_RETIREMENT_FIXTURE_DIR}/lesson_primer_programa_y_salida.json"
        "${LGAED_RETIREMENT_FIXTURE_DIR}/lesson_texto_secuencia_y_formato.json"
        "${LGAED_RETIREMENT_FIXTURE_DIR}/lesson_fuente_compilacion_y_diagnostico.json")
    add_custom_command(OUTPUT ${LGAED_RETIREMENT_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/curriculum/retirement_fixture_source.py"
            --output-dir "${LGAED_RETIREMENT_FIXTURE_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/retirement_fixture_source.py"
        COMMENT "Verifying immutable pre-retirement U1 test fixtures from local d1933ed"
        VERBATIM)
    add_custom_target(lgaed_retirement_fixtures DEPENDS ${LGAED_RETIREMENT_FIXTURES})
    # Read-only fixture of the latest Work/main edition at its pinned commit.
    # No published curriculum or profile is modified or silently synchronized.
    set(LGAED_MAIN_U1_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u1-main-befa8bf9")
    set(LGAED_MAIN_U1_FILES
        "${LGAED_MAIN_U1_DIR}/lesson_primer_programa_y_salida.json"
        "${LGAED_MAIN_U1_DIR}/lesson_texto_secuencia_y_formato.json"
        "${LGAED_MAIN_U1_DIR}/lesson_fuente_compilacion_y_diagnostico.json"
        "${LGAED_MAIN_U1_DIR}/lesson_resolver_probar_y_recuperar.json")
    add_custom_command(OUTPUT ${LGAED_MAIN_U1_FILES}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/u1_main_edition_fixture_source.py"
            --output-dir "${LGAED_MAIN_U1_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u1_main_edition_fixture_source.py"
        COMMENT "Verify immutable U1 edition at Work/main befa8bf9"
        VERBATIM)
    add_custom_target(lgaed_main_u1_fixtures DEPENDS ${LGAED_MAIN_U1_FILES})
    set(LGAED_DIAGNOSTIC_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/diagnostics-7862f10")
    set(LGAED_DIAGNOSTIC_FIXTURES
        "${LGAED_DIAGNOSTIC_FIXTURE_DIR}/lesson_consultas_const_y_objetos_constantes.json"
        "${LGAED_DIAGNOSTIC_FIXTURE_DIR}/lesson_valores_por_defecto_con_significado.json"
        "${LGAED_DIAGNOSTIC_FIXTURE_DIR}/lesson_argumentos_con_tipos_que_expresan_su_funcion.json")
    add_custom_command(OUTPUT ${LGAED_DIAGNOSTIC_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/diagnostic_fixture_source.py"
            --output-dir "${LGAED_DIAGNOSTIC_FIXTURE_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/diagnostic_fixture_source.py"
        COMMENT "Verifying immutable pre-diagnostic fixtures from local 7862f10"
        VERBATIM)
    add_custom_target(lgaed_diagnostic_fixtures DEPENDS ${LGAED_DIAGNOSTIC_FIXTURES})
endfunction()

function(lgaed_add_catalog_test)
    add_executable(lgaed_catalog_tests native/core/catalog_tests.cpp)
    target_link_libraries(lgaed_catalog_tests PRIVATE lgaed_platform_windows)
    add_dependencies(lgaed_catalog_tests lgaed_retirement_fixtures lgaed_diagnostic_fixtures)
    add_test(NAME native.catalog COMMAND lgaed_catalog_tests)
    # Full/progress loading of the expanded real catalog precedes the active
    # edition, three-language navigation and scoped reset checks. Keep a bounded
    # budget; the executable flushes phase timings to diagnose any stalled run.
    set_tests_properties(native.catalog PROPERTIES TIMEOUT 90)
endfunction()

# Reuse the exact U1 editor targets, fixtures and regression modes in
# ReaderBuild and the focused catalog/U1 profile. ReaderBuild keeps its
# separate gesture registrations.
function(lgaed_add_u1_editor_tests)
    add_executable(lgaed_lesson_view_tests
        native/presentation/windows/lesson_view_tests.cpp)
    target_link_libraries(lgaed_lesson_view_tests PRIVATE lgaed_curricular_windows)
    add_dependencies(lgaed_lesson_view_tests lgaed_retirement_fixtures lgaed_main_u1_fixtures)
    # The core U1 tests verify that every active editor has independent
    # response and draft storage, including Work's new edition additions.
    add_executable(lgaed_lesson_tests native/core/lesson_tests.cpp)
    target_link_libraries(lgaed_lesson_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_lesson_tests lgaed_retirement_fixtures lgaed_main_u1_fixtures)
    add_test(NAME native.u1_editor_contracts COMMAND lgaed_lesson_tests --u1-editor-contracts)
    set_tests_properties(native.u1_editor_contracts PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME native.u1_main_editor_contracts
        COMMAND lgaed_lesson_tests --u1-main-editor-contracts)
    set_tests_properties(native.u1_main_editor_contracts PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    # Retain every original compiler and activate the ninth on Work's edition.
    add_test(NAME native.u1_editor_edition
        COMMAND lgaed_lesson_view_tests --u1-compiler-edition)
    set_tests_properties(native.u1_editor_edition PROPERTIES TIMEOUT 480 RUN_SERIAL TRUE)
    add_test(NAME native.u1_main_editor_execution
        COMMAND lgaed_lesson_view_tests --u1-main-compiler-edition)
    set_tests_properties(native.u1_main_editor_execution PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
endfunction()

if(LGAED_CATALOG_U1_QA_ONLY)
    include(CTest)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "LGAED_CATALOG_U1_QA_ONLY requires BUILD_TESTING=ON.")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    lgaed_add_catalog_history_fixtures()
    lgaed_add_catalog_test()
    lgaed_add_u1_editor_tests()
    message(STATUS "Focused catalog/U1 QA: complete published catalog and all four original U1 editor regressions; no audio playback.")
    return()
endif()

# Course editions use new curricular owners; the same production controls
# verify isolation in the full application build and focused ReaderBuild.
function(lgaed_add_course_edition_tests)
    set(_edition_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/course-edition")
    set(_edition_fixture_manifest "${_edition_fixture_dir}/manifest.json")
    add_custom_command(OUTPUT "${_edition_fixture_manifest}"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/course_edition_fixture_source.py"
            --output-dir "${_edition_fixture_dir}"
        BYPRODUCTS
            "${_edition_fixture_dir}/content/es/programming/courses.json"
            "${_edition_fixture_dir}/legacy-course.json"
            "${_edition_fixture_dir}/content/es/programming/qa_edition/course_qa_edition.json"
            "${_edition_fixture_dir}/content/es/programming/qa_edition/original/unit_original.json"
            "${_edition_fixture_dir}/content/es/programming/qa_edition/original/lesson_primera.json"
            "${_edition_fixture_dir}/content/es/programming/qa_edition/edition_es_1__inicio/unit_edition_es_1__inicio.json"
            "${_edition_fixture_dir}/content/es/programming/qa_edition/edition_es_1__inicio/lesson_primera.json"
            "${_edition_fixture_dir}/content/es/programming/qa_edition/edition_es_1__inicio/lesson_segunda.json"
            "${_edition_fixture_dir}/content/es/programming/qa_other/course_qa_other.json"
            "${_edition_fixture_dir}/content/es/programming/qa_other/independiente/unit_independiente.json"
            "${_edition_fixture_dir}/content/es/programming/qa_other/independiente/lesson_primera.json"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/course_edition_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/course_edition.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/image_resources.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/simulation.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/bibliography_revision.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/code_format_compat.py"
        COMMENT "Preparing isolated course-edition fixtures with the production authoring contract"
        VERBATIM)
    add_custom_target(lgaed_course_edition_fixtures DEPENDS "${_edition_fixture_manifest}")
    add_executable(lgaed_course_edition_tests native/platform/windows/course_edition_tests.cpp)
    target_link_libraries(lgaed_course_edition_tests PRIVATE lgaed_curricular_windows)
    add_dependencies(lgaed_course_edition_tests lgaed_course_edition_fixtures)
    add_test(NAME native.course_edition COMMAND lgaed_course_edition_tests "${_edition_fixture_dir}")
    add_test(NAME native.course_edition_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_course_edition.py)
    set_tests_properties(native.course_edition PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    set_tests_properties(native.course_edition_authoring PROPERTIES TIMEOUT 30)

    # The three-publication regression uses the existing production authoring
    # generator and the existing --publication-history native entry point.
    # Register it in both local ReaderBuild and the full pinned Windows build.
    set(_publication_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/publication-history")
    set(_publication_outputs)
    foreach(_fixture v1.json v2.json v3.json math-v1.json math-v2.json math-v3.json
            math-copy.json math-copy-update.json
            choice-v1.json choice-v2.json choice-v3.json choice-v4.json choice-reused.json
            u4l10-choice-v1.json u4l10-choice-v2.json u4l10-choice-v3.json
            u6l3-format-v1.json u6l3-format-v2.json u6l3-published.json u6l3-reworded.json
            images/cajas/inicial/capacidad.png images/cajas/revisada/capacidad.png)
        list(APPEND _publication_outputs "${_publication_fixture_dir}/${_fixture}")
    endforeach()
    set(_publication_sources)
    foreach(_module publication_history_fixture publication_history stable_state_layout
            course_edition exact_math_json identifier_rename_compat output_label_revision
            reading_code_recovery catalog_layout text_semantics image_resources simulation
            concept_diagram bibliography_revision code_format_compat code_scope_presentations format_batch_history windows_cpp_ci)
        list(APPEND _publication_sources "${CMAKE_SOURCE_DIR}/scripts/curriculum/${_module}.py")
    endforeach()
    add_custom_command(OUTPUT ${_publication_outputs}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/publication_history_fixture.py"
            "${_publication_fixture_dir}"
        DEPENDS ${_publication_sources}
            "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__repeticion_y_terminacion/lesson_construir_un_proceso_de_recarga.json"
        COMMENT "Preparing isolated curricular publications, choice histories and their physical resources"
        VERBATIM)
    add_custom_target(lgaed_publication_history_fixtures DEPENDS ${_publication_outputs})
    add_dependencies(lgaed_course_edition_tests lgaed_publication_history_fixtures)
    add_test(NAME native.publication_history
        COMMAND lgaed_course_edition_tests --publication-history "${_publication_fixture_dir}")
    add_test(NAME native.publication_history_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_publication_history.py)
    set_tests_properties(native.publication_history native.publication_history_authoring
        PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
endfunction()

# Real Windows loader QA for a newly authored optional explanation combined
# with physical C++ spacing. Fixtures are synthetic and live only under the
# preset build tree. Register the same test in ReaderBuild and full Windows QA.
function(lgaed_add_optional_prose_format_tests)
    set(_optional_prose_source
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/optional_prose_format_fixture_source.py")
    set(_optional_prose_dir
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/optional-prose-format")
    # The generator creates a complete before/after pair and twelve negative
    # contracts. Every file is an output: removing any one must regenerate the
    # entire fixture set before CTest (including incremental Windows builds).
    set(_optional_prose_files)
    foreach(_optional_prose_name IN ITEMS
            before after missing-mark stale-mark changed-answer changed-code
            missing-drag-mark stale-drag-mark changed-drag-answer changed-drag-template
            blank-nel-explanation blank-nel-question blank-nel-drag-explanation
            blank-unmarked-drag-explanation)
        list(APPEND _optional_prose_files
            "${_optional_prose_dir}/optional-prose.${_optional_prose_name}.json")
    endforeach()
    add_custom_command(
        OUTPUT ${_optional_prose_files}
        COMMAND "${Python3_EXECUTABLE}" -B "${_optional_prose_source}"
            --output-dir "${_optional_prose_dir}"
        DEPENDS "${_optional_prose_source}"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/code_format_compat.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        COMMENT "Authenticating optional prose and lexical C++ format QA"
        VERBATIM)
    add_custom_target(lgaed_optional_prose_format_fixtures
        DEPENDS ${_optional_prose_files})
    add_executable(lgaed_optional_prose_format_tests
        native/platform/windows/optional_prose_format_tests.cpp)
    target_link_libraries(lgaed_optional_prose_format_tests PRIVATE
        lgaed_curricular_windows)
    add_dependencies(lgaed_optional_prose_format_tests
        lgaed_optional_prose_format_fixtures)
    add_test(NAME native.optional_prose_format
        COMMAND lgaed_optional_prose_format_tests "${_optional_prose_dir}")
    set_tests_properties(native.optional_prose_format
        PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
endfunction()

# Reuse the same authenticated U9 option revision in the full build and
# ReaderBuild. The real hidden lesson view does not require audio synthesis.
function(lgaed_add_general_choice_editorial_tests)
    add_test(NAME native.general_choice_editorial_authoring
        COMMAND ${_lgaed_state_fixture_python} -m unittest discover
            -s "${CMAKE_SOURCE_DIR}/scripts/curriculum"
            -p test_general_choice_editorial.py)
    set_tests_properties(native.general_choice_editorial_authoring PROPERTIES TIMEOUT 45)
    set(LGAED_GENERAL_CHOICE_EDITORIAL_QA_SOURCE
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_general_choice_editorial.py")
    set(LGAED_GENERAL_CHOICE_EDITORIAL_QA_ORIGINAL
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/general-choice-editorial/u9-original.json")
    set(LGAED_GENERAL_CHOICE_EDITORIAL_QA_REVISED
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/general-choice-editorial/u9-reviewed.json")
    set(LGAED_GENERAL_CHOICE_EDITORIAL_QA_MARKED
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/general-choice-editorial/u9-reviewed-marked.json")
    set(LGAED_GENERAL_CHOICE_EDITORIAL_QA_UNMARKED_PREVIOUS
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/general-choice-editorial/u9-reviewed-new-mark-from-unmarked.json")
    # Three snapshots use the same pinned published U9 source. The fourth
    # deliberately removes one prior semantic marker in an isolated QA copy
    # before authoring a new one; no live curricular asset is rewritten.
    add_custom_command(
        OUTPUT "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_ORIGINAL}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_REVISED}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_MARKED}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_UNMARKED_PREVIOUS}"
        COMMAND ${_lgaed_state_fixture_python} "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_SOURCE}"
            --write-original "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_ORIGINAL}"
        COMMAND ${_lgaed_state_fixture_python} "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_SOURCE}"
            --write-reviewed "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_REVISED}"
        COMMAND ${_lgaed_state_fixture_python} "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_SOURCE}"
            --write-reviewed-marked "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_MARKED}"
        COMMAND ${_lgaed_state_fixture_python} "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_SOURCE}"
            --write-reviewed-new-mark-from-unmarked "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_UNMARKED_PREVIOUS}"
        DEPENDS "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_SOURCE}"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/editorial_fixture_history.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/code_format_compat.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        COMMENT "Authenticating historical U9 choice, revision and UTF-16 reading fixtures"
        VERBATIM)
    add_custom_target(lgaed_general_choice_editorial_fixture
        DEPENDS "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_ORIGINAL}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_REVISED}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_MARKED}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_UNMARKED_PREVIOUS}")
    add_executable(lgaed_general_choice_editorial_tests
        native/platform/windows/general_choice_editorial_tests.cpp)
    target_link_libraries(lgaed_general_choice_editorial_tests PRIVATE lgaed_curricular_windows)
    add_dependencies(lgaed_general_choice_editorial_tests
        lgaed_general_choice_editorial_fixture)
    add_test(NAME native.general_choice_editorial
        COMMAND lgaed_general_choice_editorial_tests
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_ORIGINAL}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_REVISED}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_UNMARKED_PREVIOUS}")
    set_tests_properties(native.general_choice_editorial PROPERTIES TIMEOUT 100)
    include("${CMAKE_SOURCE_DIR}/cmake/GeneralChoiceProseTests.cmake")
    lgaed_add_general_choice_prose_tests("${CMAKE_SOURCE_DIR}")
    include("${CMAKE_SOURCE_DIR}/cmake/ReaderRevisionTests.cmake")
    lgaed_add_reader_revision_tests("${CMAKE_SOURCE_DIR}")
    add_executable(lgaed_general_choice_editorial_view_tests
        native/presentation/windows/general_choice_editorial_view_tests.cpp)
    target_link_libraries(lgaed_general_choice_editorial_view_tests
        PRIVATE lgaed_curricular_windows)
    set(_first_hint_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3l5-first-hint-revision")
    set(_first_hint_files)
    foreach(_variant before middle after wrong-index wrong-source
            guides-first option-first guides-middle option-middle interleaved
            missing-introduction wrong-guide-owner)
        set(_course "${_first_hint_dir}/${_variant}/es/programming/cpp_fundamentals")
        set(_unit "${_course}/edition_es_1__expresiones_y_decisiones")
        list(APPEND _first_hint_files
            "${_course}/course_cpp_fundamentals.json"
            "${_unit}/unit_edition_es_1__expresiones_y_decisiones.json"
            "${_unit}/lesson_combinar_condiciones.json")
    endforeach()
    add_custom_command(OUTPUT ${_first_hint_files}
        COMMAND ${_lgaed_state_fixture_python}
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/first_hint_revision_fixture.py"
            --output-dir "${_first_hint_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/first_hint_revision_fixture.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        COMMENT "Authenticating the six-page U3L5 first-hint predecessor and two QA editions"
        VERBATIM)
    add_custom_target(lgaed_first_hint_revision_fixture DEPENDS ${_first_hint_files})
    set(_multi_choice_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3l4-choice-epochs")
    set(_multi_choice_files)
    foreach(_variant before first three later)
        set(_course "${_multi_choice_dir}/${_variant}/es/programming/cpp_fundamentals")
        set(_unit "${_course}/edition_es_1__expresiones_y_decisiones")
        list(APPEND _multi_choice_files
            "${_course}/course_cpp_fundamentals.json"
            "${_unit}/unit_edition_es_1__expresiones_y_decisiones.json"
            "${_unit}/lesson_alternativas_y_fronteras.json")
    endforeach()
    add_custom_command(OUTPUT ${_multi_choice_files}
        COMMAND ${_lgaed_state_fixture_python}
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/multi_choice_revision_fixture.py"
            --output-dir "${_multi_choice_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/multi_choice_revision_fixture.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/first_hint_revision_fixture.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        COMMENT "Authenticating U3L4 three option labels and a later same-index edition"
        VERBATIM)
    add_custom_target(lgaed_multi_choice_revision_fixture DEPENDS ${_multi_choice_files})
    add_dependencies(lgaed_general_choice_editorial_view_tests
        lgaed_general_choice_editorial_fixture lgaed_first_hint_revision_fixture
        lgaed_multi_choice_revision_fixture)
    # Focused native QA: compile only the two Windows hosts and the pinned
    # editorial fixtures, not the application or unrelated test executables.
    add_custom_target(lgaed_general_choice_editorial_qa_targets
        DEPENDS lgaed_general_choice_editorial_tests
                lgaed_general_choice_editorial_view_tests)
    add_test(NAME native.general_choice_editorial_reader
        COMMAND lgaed_general_choice_editorial_view_tests
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_MARKED}"
            "${LGAED_GENERAL_CHOICE_EDITORIAL_QA_UNMARKED_PREVIOUS}"
            "${_first_hint_dir}" "${_multi_choice_dir}")
    set_tests_properties(native.general_choice_editorial_reader
        PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
endfunction()

# The same open-program checks run in the focused Windows gate and the full
# application build. Fixtures extend the original lesson only in isolated QA.
function(lgaed_add_open_battery_runtime_test)
    add_executable(lgaed_open_battery_check_tests
        native/core/open_battery_check_tests.cpp)
    target_link_libraries(lgaed_open_battery_check_tests
        PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.open_battery COMMAND lgaed_open_battery_check_tests)
    add_test(NAME native.open_battery_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_open_battery_contract.py)
    set_tests_properties(native.open_battery native.open_battery_authoring
        PROPERTIES TIMEOUT 30)
    if(NOT TARGET lgaed_cpp_runner_tests)
        add_executable(lgaed_cpp_runner_tests
            native/platform/windows/cpp_runner_tests.cpp)
        target_link_libraries(lgaed_cpp_runner_tests
            PRIVATE lgaed_platform_windows lgaed_host_options)
    endif()
    add_test(NAME native.open_battery_runner COMMAND lgaed_cpp_runner_tests --open-battery
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/comprobaciones_repetibles/lesson_integrar_un_proyecto_y_sostener_su_evidencia.json")
    set_tests_properties(native.open_battery_runner PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    add_executable(lgaed_open_battery_runtime_tests
        native/platform/windows/open_battery_runtime_tests.cpp)
    target_link_libraries(lgaed_open_battery_runtime_tests
        PRIVATE lgaed_curricular_windows)
    add_test(NAME native.open_battery_runtime COMMAND lgaed_open_battery_runtime_tests
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/comprobaciones_repetibles/lesson_integrar_un_proyecto_y_sostener_su_evidencia.json")
    set_tests_properties(native.open_battery_runtime
        PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE)
    add_test(NAME native.open_battery_active_runtime COMMAND lgaed_open_battery_runtime_tests --active
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/comprobaciones_repetibles/lesson_integrar_un_proyecto_y_sostener_su_evidencia.json")
    set_tests_properties(native.open_battery_active_runtime
        PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
endfunction()

function(lgaed_add_integer_battery_tests)
    add_executable(lgaed_integer_battery_check_tests
        native/core/integer_battery_check_tests.cpp)
    target_link_libraries(lgaed_integer_battery_check_tests
        PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.integer_battery COMMAND lgaed_integer_battery_check_tests)
    set_tests_properties(native.integer_battery PROPERTIES TIMEOUT 30)
    add_executable(lgaed_integer_battery_runtime_tests
        native/platform/windows/integer_battery_runtime_tests.cpp)
    target_link_libraries(lgaed_integer_battery_runtime_tests
        PRIVATE lgaed_curricular_windows)
    add_test(NAME native.integer_battery_runtime COMMAND lgaed_integer_battery_runtime_tests
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/comprobaciones_repetibles/lesson_bateria_como_segundo_consumidor.json")
    set_tests_properties(native.integer_battery_runtime
        PROPERTIES TIMEOUT 1200 RUN_SERIAL TRUE)
endfunction()

function(lgaed_add_reduction_tests)
    add_executable(lgaed_reduction_check_tests
        native/core/reduction_check_tests.cpp)
    target_link_libraries(lgaed_reduction_check_tests
        PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.reduction COMMAND lgaed_reduction_check_tests)
    set_tests_properties(native.reduction PROPERTIES TIMEOUT 30)
    add_executable(lgaed_reduction_runtime_tests
        native/platform/windows/reduction_runtime_tests.cpp)
    target_link_libraries(lgaed_reduction_runtime_tests
        PRIVATE lgaed_curricular_windows)
    add_test(NAME native.reduction_runtime COMMAND lgaed_reduction_runtime_tests
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/evidencia_y_diagnostico/lesson_reducir_codigo_sin_borrar_el_fallo.json")
    set_tests_properties(native.reduction_runtime
        PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
endfunction()

function(lgaed_add_boolean_battery_tests)
    add_executable(lgaed_boolean_battery_check_tests
        native/core/boolean_battery_check_tests.cpp)
    target_link_libraries(lgaed_boolean_battery_check_tests
        PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.boolean_battery COMMAND lgaed_boolean_battery_check_tests)
    set_tests_properties(native.boolean_battery PROPERTIES TIMEOUT 30)
    add_executable(lgaed_boolean_battery_runtime_tests
        native/platform/windows/boolean_battery_runtime_tests.cpp)
    target_link_libraries(lgaed_boolean_battery_runtime_tests
        PRIVATE lgaed_curricular_windows)
    add_test(NAME native.boolean_battery_runtime COMMAND lgaed_boolean_battery_runtime_tests
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/evidencia_y_diagnostico/lesson_versiones_del_fuente_y_del_ejecutable.json")
    set_tests_properties(native.boolean_battery_runtime
        PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
endfunction()

# Preserve navigation arrivals independently from newly added reading content.
# The same core and real Win32 tests run in ordinary builds and focused CI.
function(lgaed_add_page_reach_revision_tests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(lgaed_lesson_page_reach_tests native/core/lesson_page_reach_tests.cpp)
    target_link_libraries(lgaed_lesson_page_reach_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.lesson_page_reach COMMAND lgaed_lesson_page_reach_tests)
    set_tests_properties(native.lesson_page_reach PROPERTIES TIMEOUT 30)
    set(_page_reach_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3l5-page-reach-revision")
    set(_page_reach_files "${_page_reach_dir}/before.json" "${_page_reach_dir}/after.json"
        "${_page_reach_dir}/headings.json"
        "${_page_reach_dir}/u3l6-before.json" "${_page_reach_dir}/u3l6-headings-23.json"
        "${_page_reach_dir}/u3l6-heading-6.json" "${_page_reach_dir}/u3l6-course.json"
        "${_page_reach_dir}/u3l6-unit.json"
        "${_page_reach_dir}/u4l2-before.json"
        "${_page_reach_dir}/finish-theory-before.json" "${_page_reach_dir}/finish-theory-after.json")
    add_custom_command(OUTPUT ${_page_reach_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/page_reach_revision_fixture.py"
            --output-dir "${_page_reach_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/page_reach_revision_fixture.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/code_format_compat.py"
        COMMENT "Authenticating U3L5 navigation and U3L6 completion after additive reading revisions"
        VERBATIM)
    add_custom_target(lgaed_page_reach_revision_fixture DEPENDS ${_page_reach_files})
    set(_recovery_dir "${CMAKE_CURRENT_BINARY_DIR}/u3l8")
    set(_recovery_lesson "es/programming/cpp_fundamentals/edition_es_1__expresiones_y_decisiones/lesson_construir_decisiones_desde_un_problema.json")
    set(_recovery_files)
    foreach(_variant IN ITEMS published original repaired)
        list(APPEND _recovery_files "${_recovery_dir}/${_variant}/${_recovery_lesson}")
    endforeach()
    add_custom_command(OUTPUT ${_recovery_files}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/reading_code_recovery_fixture.py"
            --output-dir "${_recovery_dir}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/reading_code_recovery_fixture.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/reading_code_recovery.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/native/core/reading_code_recovery_approvals.inc"
        COMMENT "Reconstructing and authenticating the two U3L8 reading-code manifests"
        VERBATIM)
    add_custom_target(lgaed_reading_code_recovery_fixture DEPENDS ${_recovery_files})
    add_executable(lgaed_page_reach_revision_view_tests
        native/presentation/windows/page_reach_revision_view_tests.cpp
        native/presentation/windows/catalog_view.cpp)
    target_link_libraries(lgaed_page_reach_revision_view_tests PRIVATE lgaed_curricular_windows)
    add_dependencies(lgaed_page_reach_revision_view_tests
        lgaed_page_reach_revision_fixture lgaed_reading_code_recovery_fixture lgaed_cpp_tool_host)
    add_test(NAME native.lesson_page_reach_revision
        COMMAND lgaed_page_reach_revision_view_tests "${_page_reach_dir}")
    set_tests_properties(native.lesson_page_reach_revision PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.catalog_lesson_reopen
        COMMAND lgaed_page_reach_revision_view_tests --catalog-lesson-reopen
            "${_page_reach_dir}/u4l2-before.json" "${CMAKE_SOURCE_DIR}/app/src/main/assets/content")
    set_tests_properties(native.catalog_lesson_reopen PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.reading_code_recovery_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest -v test_reading_code_recovery)
    set_tests_properties(native.reading_code_recovery_authoring PROPERTIES TIMEOUT 120
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/scripts/curriculum")
    add_test(NAME native.reading_code_recovery_reader
        COMMAND lgaed_page_reach_revision_view_tests --code-reading-recovery "${_recovery_dir}")
    set_tests_properties(native.reading_code_recovery_reader PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
endfunction()

# Preserve native window geometry across application sessions and keep the
# existing frame/fullscreen regressions available without SMO shader builds.
function(lgaed_add_window_placement_tests)
    add_executable(lgaed_window_placement_tests
        native/presentation/windows/window_placement_tests.cpp
        native/presentation/windows/window_placement.cpp)
    target_link_libraries(lgaed_window_placement_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.window_placement COMMAND lgaed_window_placement_tests)
    set_tests_properties(native.window_placement PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)

    add_executable(lgaed_window_frame_tests
        native/presentation/windows/window_frame_tests.cpp
        native/presentation/windows/window_frame.cpp)
    target_link_libraries(lgaed_window_frame_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.window_frame COMMAND lgaed_window_frame_tests)
    set_tests_properties(native.window_frame PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE)

    add_executable(lgaed_window_activation_focus_tests native/presentation/windows/window_activation_focus_tests.cpp)
    target_link_libraries(lgaed_window_activation_focus_tests PRIVATE lgaed_host_options user32 comctl32)
    target_include_directories(lgaed_window_activation_focus_tests PRIVATE "${CMAKE_SOURCE_DIR}/native")
    add_test(NAME native.window_activation_focus COMMAND lgaed_window_activation_focus_tests)
    set_tests_properties(native.window_activation_focus PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE)

    add_executable(lgaed_window_fullscreen_tests
        native/presentation/windows/window_fullscreen_tests.cpp
        native/presentation/windows/window_fullscreen.cpp)
    target_link_libraries(lgaed_window_fullscreen_tests PRIVATE
        lgaed_host_options user32 comctl32)
    add_test(NAME native.window_fullscreen COMMAND lgaed_window_fullscreen_tests)
    set_tests_properties(native.window_fullscreen PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE)

    if(LGAED_READER_BUILD_QA_ONLY)
        # Compile the actual startup/shutdown integration as well as the test
        # host, without building unrelated graphics shaders or voice resources.
        # Normal application builds already compile and link this source.
        add_library(lgaed_window_placement_app_compile OBJECT
            native/presentation/windows/main.cpp)
        target_link_libraries(lgaed_window_placement_app_compile PRIVATE lgaed_host_options)
        add_dependencies(lgaed_window_placement_tests lgaed_window_placement_app_compile)
    endif()
endfunction()

# The queued mouse checks isolate app, native-oracle and puzzle sequences.
# Including the diagnostic controls, up to 295 gaps honor GetDoubleClickTime
# (at most 5 seconds), requiring up to 1475 seconds plus the existing UI work.
# Keep the same bounded budget wherever the matrix runs; the tests retain
# the system's existing mouse settings.
set(LGAED_NATIVE_MOUSE_QA_TIMEOUT 1800)

# Exercise activity expansion through the production controls while retaining
# text selection, local zoom and each mathematical canvas's own gestures.
# ReaderBuild links the same math control without a narration-runtime build;
# normal BUILD_TESTING reuses its existing math target and dependencies.
function(lgaed_add_activity_fullscreen_tests)
    if(NOT TARGET lgaed_math_puzzle_view_tests)
        add_executable(lgaed_math_puzzle_view_tests
            native/presentation/windows/math_puzzle_view_tests.cpp)
        target_link_libraries(lgaed_math_puzzle_view_tests PRIVATE lgaed_curricular_windows)
    endif()
    add_test(NAME native.activity_fullscreen
        COMMAND lgaed_lesson_view_tests --activity-fullscreen)
    add_test(NAME native.math_activity_fullscreen
        COMMAND lgaed_math_puzzle_view_tests --activity-fullscreen)
    set_tests_properties(native.activity_fullscreen
        PROPERTIES TIMEOUT ${LGAED_NATIVE_MOUSE_QA_TIMEOUT} RUN_SERIAL TRUE)
    set_tests_properties(native.math_activity_fullscreen
        PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
endfunction()

if(LGAED_READER_BUILD_QA_ONLY)
    include(CTest)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "LGAED_READER_BUILD_QA_ONLY requires BUILD_TESTING=ON.")
    endif()
    if(LGAED_MATH_ORDERING_QA_ONLY)
        if(NOT IS_DIRECTORY "${LGAED_NARRATION_RESOURCES}" OR NOT IS_DIRECTORY "${LGAED_ENGLISH_RESOURCES}")
            message(FATAL_ERROR "Math ordering QA requires the existing authenticated worker resource directories.")
        endif()
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        include(cmake/NarrationRuntime.cmake)
        lgaed_add_narration_runtime(NarrationHost)
        add_executable(lgaed_math_puzzle_view_tests native/presentation/windows/math_puzzle_view_tests.cpp)
        target_link_libraries(lgaed_math_puzzle_view_tests PRIVATE lgaed_curricular_windows)
        add_dependencies(lgaed_math_puzzle_view_tests lgaed_narration_runtime)
        add_test(NAME native.math_ordering_authoring
            COMMAND "${Python3_EXECUTABLE}" -B -m unittest -v
                test_editorial_and_shared_math_contract.MathOrderingContractTest)
        set_tests_properties(native.math_ordering_authoring PROPERTIES TIMEOUT 60
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/scripts/curriculum")
        add_test(NAME native.math_ordering
            COMMAND lgaed_math_puzzle_view_tests --ordering)
        set_tests_properties(native.math_ordering PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
        message(STATUS "Focused math ordering QA: real Windows controls, original worker evaluator and exact retained order; no audio playback.")
        return()
    endif()
    if(LGAED_MATH_EDITORIAL_QA_ONLY)
        if(NOT IS_DIRECTORY "${LGAED_NARRATION_RESOURCES}" OR NOT IS_DIRECTORY "${LGAED_ENGLISH_RESOURCES}")
            message(FATAL_ERROR "Math editorial QA requires the existing authenticated worker resource directories.")
        endif()
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        include(cmake/NarrationRuntime.cmake)
        lgaed_add_narration_runtime(NarrationHost)
        add_executable(lgaed_editorial_matching_view_tests native/presentation/windows/editorial_matching_view_tests.cpp)
        target_link_libraries(lgaed_editorial_matching_view_tests PRIVATE lgaed_curricular_windows)
        lgaed_add_math_prompt_editorial_test()
        message(STATUS "Focused math editorial QA: real worker, native/imported state and reader archives; no audio playback.")
        return()
    endif()
    lgaed_add_curricular_reader_test_targets()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    lgaed_add_simulation_tests()
    lgaed_add_reader_interaction_tests()
    # The revision-queue selector uses only isolated catalogs and controlled
    # transport; unlike the general coordinator suite it loads no voice model.
    add_executable(lgaed_audio_generation_tests native/platform/windows/audio_generation_tests.cpp)
    target_link_libraries(lgaed_audio_generation_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.audio_generation_revision_queue COMMAND lgaed_audio_generation_tests
        --revision-queue "${Python3_EXECUTABLE}" "C:/LGAED-QA/audio-generation-revision-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.audio_generation_revision_queue PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    lgaed_add_order_editorial_authoring_tests()
    include(cmake/StateImportTests.cmake)
    lgaed_add_catalog_history_fixtures()
    lgaed_add_u1_editor_tests()
    # Run the real-control menu/scroll cases before costly compiler probes.
    # A failing gesture must report its native diagnostics immediately.
    # These modes do not launch the app or synthesize/play narration.
    add_test(NAME native.lesson_scroll_render COMMAND lgaed_lesson_view_tests --scroll-repaint)
    add_test(NAME native.lesson_header_compact COMMAND lgaed_lesson_view_tests --lesson-header)
    add_test(NAME native.compiler_optional_feedback COMMAND lgaed_lesson_view_tests --optional-compiler-feedback)
    set_tests_properties(native.lesson_header_compact native.compiler_optional_feedback PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.lesson_menu COMMAND lgaed_lesson_view_tests --lesson-menu)
    add_test(NAME native.lesson_keyboard_navigation COMMAND lgaed_lesson_view_tests --lesson-keyboard)
    set_tests_properties(native.lesson_keyboard_navigation PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.lesson_optional_order_help
        COMMAND lgaed_lesson_view_tests --order-help)
    set_tests_properties(native.lesson_menu
        PROPERTIES TIMEOUT ${LGAED_NATIVE_MOUSE_QA_TIMEOUT} RUN_SERIAL TRUE)
    set_tests_properties(native.lesson_scroll_render native.lesson_optional_order_help
        PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE)
    lgaed_add_catalog_test()
    lgaed_add_course_edition_tests()
    lgaed_add_general_choice_editorial_tests()
    lgaed_add_page_reach_revision_tests()
    lgaed_add_window_placement_tests()
    lgaed_add_activity_fullscreen_tests()
    lgaed_add_optional_prose_format_tests()
    include("${CMAKE_SOURCE_DIR}/cmake/NestedCmakeFormatTests.cmake")
    lgaed_add_nested_cmake_format_tests("${CMAKE_SOURCE_DIR}")
    # Local Windows authoring QA compiles only two focused native readers.
    # Their fixture-producing dependencies are retained by the executables.
    add_custom_target(lgaed_curriculum_edition_qa
        DEPENDS lgaed_course_edition_tests lgaed_optional_prose_format_tests)
    lgaed_add_boolean_battery_tests()
    lgaed_add_reduction_tests()
    lgaed_add_integer_battery_tests()
    lgaed_add_open_battery_runtime_test()
    lgaed_add_semantic_retirement_view_test()
    lgaed_add_compiler_case_order_view_test()
    lgaed_add_p3_ownership_shared_state_target()
    lgaed_add_compiler_guidance_state_target()
    add_test(NAME native.math_matching_text_live
        COMMAND lgaed_compiler_guidance_state_tests --math-matching-text-live)
    set_tests_properties(native.math_matching_text_live
        PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.general_choice_live
        COMMAND lgaed_compiler_guidance_state_tests --general-choice-live)
    add_test(NAME native.identifier_rename_live
        COMMAND lgaed_compiler_guidance_state_tests --identifier-rename-live)
    add_test(NAME native.indexed_unique_transfer_state_live
        COMMAND lgaed_compiler_guidance_state_tests --indexed-unique-transfer-state-live)
    add_test(NAME native.defaulted_move_policy_state_live
        COMMAND lgaed_compiler_guidance_state_tests --defaulted-move-policy-state-live)
    add_test(NAME native.independent_copy_assignment_state_live
        COMMAND lgaed_compiler_guidance_state_tests --independent-copy-assignment-state-live)
    add_test(NAME native.move_assignment_invariant_state_live
        COMMAND lgaed_compiler_guidance_state_tests --move-assignment-invariant-state-live)
    add_test(NAME native.array_owner_read_state_live
        COMMAND lgaed_compiler_guidance_state_tests --array-owner-read-state-live)
    add_test(NAME native.array_copy_move_state_live
        COMMAND lgaed_compiler_guidance_state_tests --array-copy-move-state-live)
    add_test(NAME native.array_return_take_state_live
        COMMAND lgaed_compiler_guidance_state_tests --array-return-take-state-live)
    add_test(NAME native.polymorphic_destruction_state_live
        COMMAND lgaed_compiler_guidance_state_tests --polymorphic-destruction-state-live)
    add_test(NAME native.virtual_lifetime_state_live
        COMMAND lgaed_compiler_guidance_state_tests --virtual-lifetime-state-live)
    add_test(NAME native.derived_preparation_state_live
        COMMAND lgaed_compiler_guidance_state_tests --derived-preparation-state-live)
    add_test(NAME native.abstract_interface_state_live
        COMMAND lgaed_compiler_guidance_state_tests --abstract-interface-state-live)
    add_test(NAME native.interface_collection_state_live
        COMMAND lgaed_compiler_guidance_state_tests --interface-collection-state-live)
    add_test(NAME native.polymorphic_clone_state_live
        COMMAND lgaed_compiler_guidance_state_tests --polymorphic-clone-state-live)
    add_test(NAME native.dual_interface_state_live
        COMMAND lgaed_compiler_guidance_state_tests --dual-interface-state-live)
    set_tests_properties(native.general_choice_live native.identifier_rename_live
        native.indexed_unique_transfer_state_live native.defaulted_move_policy_state_live
        native.independent_copy_assignment_state_live
        native.move_assignment_invariant_state_live
        native.array_owner_read_state_live
        native.array_copy_move_state_live
        native.array_return_take_state_live
        native.polymorphic_destruction_state_live
        native.virtual_lifetime_state_live
        native.derived_preparation_state_live
        native.abstract_interface_state_live
        native.interface_collection_state_live
        native.polymorphic_clone_state_live
        native.dual_interface_state_live
        PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    # Run the real Win32 compiler view against thirteen authored inputs.
    # Exactly the first must unlock navigation; all others remain optional.
    add_executable(lgaed_compiler_first_case_view_tests
        native/presentation/windows/compiler_first_case_view_tests.cpp)
    target_link_libraries(lgaed_compiler_first_case_view_tests PRIVATE
        lgaed_curricular_windows)
    add_test(NAME native.compiler_puzzles COMMAND lgaed_compiler_first_case_view_tests)
    set_tests_properties(native.compiler_puzzles PROPERTIES TIMEOUT 210 RUN_SERIAL TRUE)
    # Preserve authored code indentation and optional decorative cards without
    # modifying any historical JSON, reference or saved response.
    add_executable(lgaed_code_format_compat_tests native/core/code_format_compat_tests.cpp)
    target_link_libraries(lgaed_code_format_compat_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.code_format_compat COMMAND lgaed_code_format_compat_tests)
    set_tests_properties(native.code_format_compat PROPERTIES TIMEOUT 30)
    include(cmake/UnterminatedSourceFormatTests.cmake)
    lgaed_add_unterminated_source_format_tests("${CMAKE_SOURCE_DIR}")
    include(cmake/CompilerReviewContinuityTests.cmake)
    lgaed_add_compiler_review_continuity_tests("${CMAKE_SOURCE_DIR}")
    lgaed_add_named_rule_source_tests()
    lgaed_add_cpp_expression_repair_tests()
    lgaed_add_rejection_diagnostic_facts_tests()
    # Read-only CMake File API graph: a duplicated library source and a
    # real target_link_libraries() can print identical stdout but differ in
    # generated target types, source ownership and linker dependencies.
    add_executable(lgaed_cpp_cmake_runner_tests
        native/platform/windows/cpp_cmake_runner_tests.cpp)
    target_link_libraries(lgaed_cpp_cmake_runner_tests PRIVATE lgaed_platform_windows)
    # This QA program keeps many independent CppRunResult objects alive in
    # one comprehensive main. MSVC's default 1 MiB process stack can be
    # exhausted before the first CMake check begins; no application target
    # needs this larger reserve. Keep the actual graph evaluation unchanged.
    if(MSVC)
        target_link_options(lgaed_cpp_cmake_runner_tests PRIVATE "/STACK:8388608")
    endif()
    add_test(NAME native.cpp_cmake_graph
        COMMAND lgaed_cpp_cmake_runner_tests --graph)
    # Includes authentic fixed-report counterexamples for both repair owners.
    set_tests_properties(native.cpp_cmake_graph PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    # Exercise the source-evidence prerequisite on four real, historically
    # mapped U3 editors, without changing their authored JSON contracts.
    add_executable(lgaed_named_rule_runtime_tests
        native/platform/windows/named_rule_runtime_tests.cpp)
    target_link_libraries(lgaed_named_rule_runtime_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.named_rule_runtime COMMAND lgaed_named_rule_runtime_tests
        "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/comprobaciones_repetibles/lesson_nombrar_reglas_y_separar_acuerdos.json")
    set_tests_properties(native.named_rule_runtime PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    # Compile and execute four real U3L6/U3L8 original student editors
    # against native MSVC with independent stdout/stderr and semantic probes.
    # The original JSON remains untouched: the reviewed root declaration is
    # injected only into the isolated QA lesson in memory.
    add_executable(lgaed_u3_runtime_semantics_tests
        native/platform/windows/u3_runtime_semantics_tests.cpp)
    target_link_libraries(lgaed_u3_runtime_semantics_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.u3_runtime_semantics COMMAND lgaed_u3_runtime_semantics_tests)
    set_tests_properties(native.u3_runtime_semantics PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    # A personal Windows development build does not require Google Play
    # or a saved entitlement to keep checking exercises with zero lives.
    add_executable(lgaed_premium_windows_tests native/core/premium_windows_tests.cpp)
    target_link_libraries(lgaed_premium_windows_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.premium_windows COMMAND lgaed_premium_windows_tests)
    set_tests_properties(native.premium_windows PROPERTIES TIMEOUT 30)
    add_executable(lgaed_order_spacing_contract_tests native/core/order_spacing_contract_tests.cpp)
    target_link_libraries(lgaed_order_spacing_contract_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.order_spacing_contract COMMAND lgaed_order_spacing_contract_tests)
    set_tests_properties(native.order_spacing_contract PROPERTIES TIMEOUT 30)
    add_executable(lgaed_order_code_whitespace_view_tests
        native/presentation/windows/order_code_view_tests.cpp native/presentation/windows/app.manifest)
    target_link_libraries(lgaed_order_code_whitespace_view_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.order_code_whitespace_view
        COMMAND lgaed_order_code_whitespace_view_tests --whitespace)
    set_tests_properties(native.order_code_whitespace_view PROPERTIES TIMEOUT 60)
    # Compile the full RichEdit test translation unit and execute independent
    # native hit geometry without desktop-color assertions on the CI runner.
    add_executable(lgaed_rich_text_tests native/presentation/windows/rich_text_tests.cpp
        native/presentation/windows/rich_text.cpp native/presentation/windows/reader_theme.cpp)
    target_link_libraries(lgaed_rich_text_tests PRIVATE lgaed_platform_windows lgaed_host_options
        user32 gdi32 uxtheme ole32 oleaut32 comctl32 uuid)
    add_test(NAME native.rich_text_hit_geometry COMMAND lgaed_rich_text_tests --native-hit-geometry)
    set_tests_properties(native.rich_text_hit_geometry PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
    # Run the real native edit/scroll and gutter regression on the same
    # isolated Windows runner that builds the curricular reading controls.
    add_executable(lgaed_code_editor_viewport_tests
        native/presentation/windows/code_editor_viewport_tests.cpp)
    target_link_libraries(lgaed_code_editor_viewport_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.code_editor_viewport COMMAND lgaed_code_editor_viewport_tests)
    set_tests_properties(native.code_editor_viewport PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(lgaed_code_editor_tests native/presentation/windows/code_editor_tests.cpp)
    target_link_libraries(lgaed_code_editor_tests PRIVATE lgaed_curricular_windows)
    add_test(NAME native.code_editor COMMAND lgaed_code_editor_tests)
    set_tests_properties(native.code_editor PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    # The original reader tests are still only compiled. The history UI test
    # exercises the actual Win32 record/compare/restore dialogs, without
    # creating an app profile or evaluating learner completion.
    add_executable(lgaed_cpp_project_view_tests native/presentation/windows/cpp_project_view_tests.cpp)
    target_link_libraries(lgaed_cpp_project_view_tests PRIVATE lgaed_curricular_windows)
    lgaed_add_selective_recovery_tests()
    add_test(NAME native.cpp_project_internal_dialogs
        COMMAND lgaed_cpp_project_view_tests "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history" --internal-dialogs)
    set_tests_properties(native.cpp_project_internal_dialogs PROPERTIES TIMEOUT 90)
    # Load the published U3 editor through the production Win32 lesson view.
    # This focused QA uses its own profile; unrelated prerequisite pages are
    # not artificially marked complete or silently granted to the student.
    add_test(NAME native.cpp_project_u3_selective_lesson
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-selective
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_selective_lesson PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # The original full thirteen-page lesson must still block a fresh user
    # from jumping over prior multiple-choice and compiler requirements.
    add_test(NAME native.cpp_project_u3_original_gates
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-gates
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_original_gates PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    # U2L3 has a closed runtime diagnostic: exact stderr and normal exit 2.
    # Inject only a root declaration into an isolated in-memory original.
    add_test(NAME native.cpp_project_u2_exact_eof
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u2-exact-eof
            "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/programming_practice_tools/construccion_reproducible/lesson_opciones_y_revision_de_la_configuracion.json")
    set_tests_properties(native.cpp_project_u2_exact_eof PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    # The curricular declaration must preserve the original owner's stored keys.
    # The root field is injected only into memory until Work publishes it.
    add_test(NAME native.cpp_project_u3_declaration
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-declaration
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_declaration PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    # Exercise the full native History interaction with the root declaration
    # active in an in-memory curriculum, preserving the original JSON.
    add_test(NAME native.cpp_project_u3_declared_selective
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-selective-declared
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_declared_selective PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # An isolated student must solve actual early U3 questions before
    # reaching the first CMake editor; later U3 pages remain gated.
    add_test(NAME native.cpp_project_u3_original_prerequisites
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-prerequisites
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_original_prerequisites PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    # Original pages 1-5: genuine checked questions and an edited CMake
    # project with two targets executed before any later page is permitted.
    add_test(NAME native.cpp_project_u3_first_cmake
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-first-cmake
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_first_cmake PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # Continue without synthetic progress: the original next ordering, question,
    # failing source and repaired CMake test are all exercised in one reader.
    add_test(NAME native.cpp_project_u3_first_cmake_repair
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-first-cmake-repair
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_first_cmake_repair PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # Verify the real page-seven failure/repair and page-nine nested lotes
    # CMake projects before permitting the published History editor.
    add_test(NAME native.cpp_project_u3_real_history_gate
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-real-history-gate
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_real_history_gate PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # Full original thirteen-page student path, no synthetic completions:
    # the same editor records/compares/restores History, then checks final pages.
    add_test(NAME native.cpp_project_u3_entire_original
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-entire-original
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.before.json")
    set_tests_properties(native.cpp_project_u3_entire_original PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # The same original lesson with additive structure requirements must
    # reject a flat build and accept the actual child from its Win32 editor.
    add_test(NAME native.cpp_project_u3_cmake_structure
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-cmake-structure
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-aggregate.adopted.json")
    set_tests_properties(native.cpp_project_u3_cmake_structure PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # Independently exercise the actual active publication, not a synthetic
    # rewrite of the historical complete-lesson evidence.
    add_test(NAME native.cpp_project_u3_current_history
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history"
            --u3-selective-current
            "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u3-selective/u3-current.json")
    set_tests_properties(native.cpp_project_u3_current_history PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    # Regression for other C++ activities with multiple independent inputs:
    # correct-but-partial answers must not display U3 History instructions.
    add_test(NAME native.cpp_project_other_cpp_multicase
        COMMAND lgaed_cpp_project_view_tests
            "${CMAKE_CURRENT_BINARY_DIR}/qa/cpp-project-history" --other-cases)
    set_tests_properties(native.cpp_project_other_cpp_multicase PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    message(STATUS "Focused reader, catalog, compiler and Win32 regressions with authenticated historical fixtures; no audio playback, synthesis runtime or application build.")
    return()
endif()

# Author-time shader compiler: deliberately independent of presentation, which
# consumes its outputs. Shader optimization/IEEE flags are identical in every
# host build configuration; Debug does not turn these kernels into /Od shaders.
add_executable(lgaed_smo_shader_compile native/tools/smo_shader_compile.cpp)
target_link_libraries(lgaed_smo_shader_compile PRIVATE lgaed_host_options d3dcompiler bcrypt)
set_target_properties(lgaed_smo_shader_compile PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
# Optimized HLSL compilation can be expensive. Use this Windows host's CPU and
# available memory, keeping a 4 GiB budget per compiler and at most eight jobs.
# Small hosts retain a conservative limit; shader flags remain IEEE-strict/O3.
cmake_host_system_information(RESULT _lgaed_threads QUERY NUMBER_OF_LOGICAL_CORES)
cmake_host_system_information(RESULT _lgaed_available_memory QUERY AVAILABLE_PHYSICAL_MEMORY)
math(EXPR _lgaed_cpu_shader_jobs "${_lgaed_threads} / 2")
math(EXPR _lgaed_memory_shader_jobs "${_lgaed_available_memory} / 4096")
set(_lgaed_shader_jobs 8)
foreach(_limit _lgaed_cpu_shader_jobs _lgaed_memory_shader_jobs)
    if(${_limit} LESS _lgaed_shader_jobs)
        set(_lgaed_shader_jobs "${${_limit}}")
    endif()
endforeach()
if(_lgaed_shader_jobs LESS 1)
    set(_lgaed_shader_jobs 1)
endif()
set(LGAED_SHADER_COMPILE_JOBS "${_lgaed_shader_jobs}" CACHE STRING "Concurrent optimized HLSL compiler processes")
if(NOT LGAED_SHADER_COMPILE_JOBS MATCHES "^[1-9][0-9]*$" OR LGAED_SHADER_COMPILE_JOBS GREATER 32)
    message(FATAL_ERROR "LGAED_SHADER_COMPILE_JOBS must be an integer from 1 to 32.")
endif()
set_property(GLOBAL APPEND PROPERTY JOB_POOLS "smo_hlsl_compile=${LGAED_SHADER_COMPILE_JOBS}")
message(STATUS "Optimized HLSL compiler jobs: ${LGAED_SHADER_COMPILE_JOBS}")

# Pure numerical references can be verified without preparing graphics assets
# or creating a GPU device. The application links these same implementations.
add_library(lgaed_smo_arithmetic STATIC
    native/presentation/windows/smo_rule_contract.cpp
    native/presentation/windows/smo_duodecimal.cpp
    native/presentation/windows/smo_float12.cpp
    native/presentation/windows/smo_numeric_scene_reference.cpp)
target_link_libraries(lgaed_smo_arithmetic PUBLIC lgaed_core lgaed_host_options)

add_executable(lgaed_system_speech_host native/platform/windows/system_speech_host_main.cpp)
target_link_libraries(lgaed_system_speech_host PRIVATE lgaed_platform_windows)
set_target_properties(lgaed_system_speech_host PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

add_library(lgaed_presentation_windows STATIC
    native/presentation/windows/window_frame.cpp
    native/presentation/windows/window_placement.cpp
    native/presentation/windows/catalog_view.cpp
    native/presentation/windows/tools_view.cpp
    native/presentation/windows/graphics_view.cpp
    native/presentation/windows/smo_view.cpp
    native/presentation/windows/smo_benchmark.cpp
    native/presentation/windows/smo_compute_d3d11.cpp
    native/presentation/windows/smo_compute_d3d12.cpp
    native/presentation/windows/smo_compute_vulkan.cpp
    native/presentation/windows/smo_compute_opengl.cpp
    native/presentation/windows/smo_scene.cpp
    native/presentation/windows/smo_scene_reference.cpp
    native/presentation/windows/smo_rule_gpu.cpp
    native/presentation/windows/smo_duodecimal_scene.cpp
    native/presentation/windows/smo_duodecimal_gpu.cpp
    native/presentation/windows/smo_program_gpu.cpp
    native/presentation/windows/smo_native_gpu.cpp
    native/presentation/windows/smo_native_render.cpp
    native/presentation/windows/smo_program_render.cpp
    native/presentation/windows/smo_program_shaders.cpp
    native/presentation/windows/smo_program_session.cpp
    native/presentation/windows/smo_radix_ablation.cpp
    native/presentation/windows/smo_lazy_task.cpp
    native/presentation/windows/smo_subdivision_task.cpp
    native/presentation/windows/audio_course_view.cpp
    native/presentation/windows/narration_licenses.cpp)
target_link_libraries(lgaed_presentation_windows PUBLIC
    lgaed_curricular_windows lgaed_platform_windows lgaed_smo_arithmetic lgaed_host_options user32 gdi32 gdiplus d3d11 d3d12 dxgi d3dcompiler shell32 ole32 oleacc advapi32 comctl32 comdlg32 uuid uxtheme dwmapi)
add_executable(lgaed_smo_compile native/tools/smo_compile.cpp)
target_link_libraries(lgaed_smo_compile PRIVATE lgaed_presentation_windows)
set_target_properties(lgaed_smo_compile PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
include(cmake/SmoSceneShaders.cmake)
lgaed_prepare_smo_shaders(lgaed_presentation_windows)
# Integrated laboratory tasks use the same existing compute backends and
# author-time shader verification as the rest of the SMO laboratory.
lgaed_compile_smo_hlsl_family(lgaed_presentation_windows smo_lazy_task SMO_LAZY_MODE lazy_mode 11 LGAED_SMO_LAZY_HLSL_SHADER_ROOT
    SHARED_CS50 smo_lazy_task.inc)
lgaed_compile_smo_hlsl_family(lgaed_presentation_windows smo_subdivision_task SMO_SUBDIVISION_STAGE subdivision_stage 7 LGAED_SMO_SUBDIVISION_HLSL_SHADER_ROOT
    SHARED_CS50 smo_float12.inc smo_subdivision_task.inc)
get_target_property(_lgaed_task_glslc lgaed_presentation_windows LGAED_SMO_GLSLC)
if(_lgaed_task_glslc)
    lgaed_compile_smo_family(lgaed_presentation_windows "${_lgaed_task_glslc}" smo_lazy_task SMO_LAZY_MODE lazy_mode 11 LGAED_SMO_LAZY_SHADER_ROOT
        smo_lazy_task.inc)
    lgaed_compile_smo_family(lgaed_presentation_windows "${_lgaed_task_glslc}" smo_subdivision_task SMO_SUBDIVISION_STAGE subdivision_stage 7 LGAED_SMO_SUBDIVISION_SHADER_ROOT
        smo_float12.inc smo_subdivision_task.inc)
endif()
add_executable(LearnGameAndEngineDev WIN32
    native/presentation/windows/main.cpp
    native/presentation/windows/app_audio_revision_qa.cpp
    native/presentation/windows/app.manifest)
target_link_libraries(LearnGameAndEngineDev PRIVATE
    lgaed_presentation_windows)
# The normal native build prepares the shared linguistic runtime too. Its
# source/hash check is idempotent and never synthesizes or replaces recordings.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(cmake/NarrationRuntime.cmake)
lgaed_add_narration_runtime(Application)
add_dependencies(LearnGameAndEngineDev lgaed_narration_runtime)
add_dependencies(LearnGameAndEngineDev lgaed_system_speech_host)
set_target_properties(LearnGameAndEngineDev PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

include(CTest)
option(LGAED_BUILD_SMO_RENDER_REFERENCE_TESTS
    "Build and register the optional cached/uncached SMO render benchmarks by default" OFF)
if(BUILD_TESTING)
    lgaed_add_named_rule_source_tests()
    add_executable(lgaed_prediction_output_tests native/core/prediction_output_tests.cpp)
    target_link_libraries(lgaed_prediction_output_tests PRIVATE lgaed_core)
    add_test(NAME native.prediction_output_endings COMMAND lgaed_prediction_output_tests)
    set_tests_properties(native.prediction_output_endings PROPERTIES TIMEOUT 20)
    lgaed_add_simulation_tests()
    lgaed_add_reader_interaction_tests()
    lgaed_add_order_editorial_authoring_tests()
    lgaed_add_cpp_expression_repair_tests()
    lgaed_add_rejection_diagnostic_facts_tests()
    include(cmake/StateImportTests.cmake)
    lgaed_add_curricular_reader_test_targets()
    lgaed_add_semantic_retirement_view_test()
    lgaed_add_compiler_case_order_view_test()
    add_executable(lgaed_text_semantics_tests native/core/text_semantics_tests.cpp)
    target_link_libraries(lgaed_text_semantics_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.text_semantics COMMAND lgaed_text_semantics_tests)
    add_executable(lgaed_text_semantics_loader_tests native/platform/windows/text_semantics_loader_tests.cpp)
    target_link_libraries(lgaed_text_semantics_loader_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.text_semantics_loader COMMAND lgaed_text_semantics_loader_tests)
    add_executable(lgaed_curricular_image_tests native/presentation/windows/curricular_image_view_tests.cpp)
    target_link_libraries(lgaed_curricular_image_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.curricular_images COMMAND lgaed_curricular_image_tests)
    set_tests_properties(native.curricular_images PROPERTIES TIMEOUT 60)
    add_test(NAME native.curricular_image_contract COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_image_resources.py)
    set_tests_properties(native.curricular_image_contract PROPERTIES TIMEOUT 30)
    add_test(NAME native.initial_v2_family_contract COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_initial_v2_family.py)
    set_tests_properties(native.initial_v2_family_contract PROPERTIES TIMEOUT 30)
    add_test(NAME curriculum.bibliography_archive COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_bibliography_archive.py)
    set_tests_properties(curriculum.bibliography_archive PROPERTIES TIMEOUT 30)
    add_test(NAME curriculum.bibliography_revision COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_bibliography_revision.py)
    set_tests_properties(curriculum.bibliography_revision PROPERTIES TIMEOUT 30)
    set(LGAED_BIBLIOGRAPHY_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/bibliography-06d31ba-v2")
    set(LGAED_BIBLIOGRAPHY_FIXTURES "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}/manifest.json"
        "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}/predicate-cases.json")
    foreach(_lesson IN ITEMS caracteres_y_valores_logicos conversiones_y_deduccion enteros_y_aproximaciones)
        list(APPEND LGAED_BIBLIOGRAPHY_FIXTURES
            "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}/before-lesson_${_lesson}.json"
            "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}/after-lesson_${_lesson}.json")
    endforeach()
    add_custom_command(OUTPUT ${LGAED_BIBLIOGRAPHY_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/bibliography_fixture_source.py"
            --output-dir "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/bibliography_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/bibliography_revision.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_bibliography_revision.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Authenticating isolated bibliography revision proposals from local Git"
        VERBATIM)
    add_custom_target(lgaed_bibliography_fixtures DEPENDS ${LGAED_BIBLIOGRAPHY_FIXTURES})
    add_executable(lgaed_bibliography_revision_tests native/platform/windows/bibliography_revision_tests.cpp)
    target_link_libraries(lgaed_bibliography_revision_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_bibliography_revision_tests lgaed_bibliography_fixtures)
    add_test(NAME native.bibliography_revision COMMAND lgaed_bibliography_revision_tests "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}")
    set_tests_properties(native.bibliography_revision PROPERTIES TIMEOUT 30)
    add_executable(lgaed_bibliography_view_tests native/presentation/windows/bibliography_view_tests.cpp)
    target_link_libraries(lgaed_bibliography_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_bibliography_view_tests lgaed_bibliography_fixtures)
    add_test(NAME native.bibliography_view COMMAND lgaed_bibliography_view_tests "${LGAED_BIBLIOGRAPHY_FIXTURE_DIR}")
    set_tests_properties(native.bibliography_view PROPERTIES TIMEOUT 60)
    add_executable(lgaed_compiler_feedback_source_tests native/platform/windows/compiler_feedback_source_tests.cpp)
    target_link_libraries(lgaed_compiler_feedback_source_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.compiler_feedback_source COMMAND lgaed_compiler_feedback_source_tests)
    lgaed_add_p3_ownership_shared_state_target()
    lgaed_add_compiler_guidance_state_target()
    lgaed_add_local_variable_state_tests()
    lgaed_add_local_dependency_view_tests("${CMAKE_SOURCE_DIR}" lgaed_presentation_windows)
    add_dependencies(lgaed_local_variable_state_qa_targets lgaed_local_dependency_view_tests)
    add_test(NAME native.compiler_guidance_state COMMAND lgaed_compiler_guidance_state_tests)
    set_tests_properties(native.compiler_guidance_state PROPERTIES TIMEOUT 30)
    add_test(NAME native.compiler_review_guidance_priority COMMAND lgaed_compiler_guidance_state_tests --review-priority)
    set_tests_properties(native.compiler_review_guidance_priority PROPERTIES TIMEOUT 30)
    add_test(NAME native.u12l24_authored_compiler_guides COMMAND lgaed_compiler_guidance_state_tests --authored-l24-guides)
    set_tests_properties(native.u12l24_authored_compiler_guides PROPERTIES TIMEOUT 30)
    # Exercise the separately compiled matching-text implementation, not just
    # its link dependency. The regression uses a private QA copy and does not
    # mutate the authored U5L13 lesson or any student state.
    add_test(NAME native.math_matching_text_live
        COMMAND lgaed_compiler_guidance_state_tests --math-matching-text-live)
    set_tests_properties(native.math_matching_text_live PROPERTIES TIMEOUT 60)
    add_test(NAME native.general_choice_live
        COMMAND lgaed_compiler_guidance_state_tests --general-choice-live)
    add_test(NAME native.identifier_rename_live
        COMMAND lgaed_compiler_guidance_state_tests --identifier-rename-live)
    add_test(NAME native.indexed_unique_transfer_state_live
        COMMAND lgaed_compiler_guidance_state_tests --indexed-unique-transfer-state-live)
    add_test(NAME native.defaulted_move_policy_state_live
        COMMAND lgaed_compiler_guidance_state_tests --defaulted-move-policy-state-live)
    add_test(NAME native.independent_copy_assignment_state_live
        COMMAND lgaed_compiler_guidance_state_tests --independent-copy-assignment-state-live)
    add_test(NAME native.move_assignment_invariant_state_live
        COMMAND lgaed_compiler_guidance_state_tests --move-assignment-invariant-state-live)
    add_test(NAME native.array_owner_read_state_live
        COMMAND lgaed_compiler_guidance_state_tests --array-owner-read-state-live)
    add_test(NAME native.array_copy_move_state_live
        COMMAND lgaed_compiler_guidance_state_tests --array-copy-move-state-live)
    add_test(NAME native.array_return_take_state_live
        COMMAND lgaed_compiler_guidance_state_tests --array-return-take-state-live)
    add_test(NAME native.polymorphic_destruction_state_live
        COMMAND lgaed_compiler_guidance_state_tests --polymorphic-destruction-state-live)
    add_test(NAME native.virtual_lifetime_state_live
        COMMAND lgaed_compiler_guidance_state_tests --virtual-lifetime-state-live)
    add_test(NAME native.derived_preparation_state_live
        COMMAND lgaed_compiler_guidance_state_tests --derived-preparation-state-live)
    add_test(NAME native.abstract_interface_state_live
        COMMAND lgaed_compiler_guidance_state_tests --abstract-interface-state-live)
    add_test(NAME native.interface_collection_state_live
        COMMAND lgaed_compiler_guidance_state_tests --interface-collection-state-live)
    add_test(NAME native.polymorphic_clone_state_live
        COMMAND lgaed_compiler_guidance_state_tests --polymorphic-clone-state-live)
    add_test(NAME native.dual_interface_state_live
        COMMAND lgaed_compiler_guidance_state_tests --dual-interface-state-live)
    set_tests_properties(native.general_choice_live native.identifier_rename_live
        native.indexed_unique_transfer_state_live native.defaulted_move_policy_state_live
        native.independent_copy_assignment_state_live
        native.move_assignment_invariant_state_live
        native.array_owner_read_state_live
        native.array_copy_move_state_live
        native.array_return_take_state_live
        native.polymorphic_destruction_state_live
        native.virtual_lifetime_state_live
        native.derived_preparation_state_live
        native.abstract_interface_state_live
        native.interface_collection_state_live
        native.polymorphic_clone_state_live
        native.dual_interface_state_live
        PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME curriculum.compiler_guidance_projection COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_compiler_guidance_projection.py)
    add_executable(lgaed_text_semantic_projection_tests native/presentation/windows/text_semantic_projection_tests.cpp)
    target_link_libraries(lgaed_text_semantic_projection_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.text_semantic_projection COMMAND lgaed_text_semantic_projection_tests)
    add_executable(lgaed_text_semantic_feedback_tests native/presentation/windows/text_semantic_feedback_tests.cpp)
    target_link_libraries(lgaed_text_semantic_feedback_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.text_semantic_feedback COMMAND lgaed_text_semantic_feedback_tests)
    add_executable(lgaed_narration_semantic_state_tests native/core/narration_semantic_state_tests.cpp)
    target_link_libraries(lgaed_narration_semantic_state_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.narration_semantic_state COMMAND lgaed_narration_semantic_state_tests)
    add_executable(lgaed_narration_recording_identity_tests native/presentation/windows/narration_recording_identity_tests.cpp)
    target_link_libraries(lgaed_narration_recording_identity_tests PRIVATE lgaed_host_options)
    add_test(NAME native.narration_recording_identity COMMAND lgaed_narration_recording_identity_tests)
    add_executable(lgaed_positional_reading_archive_tests native/core/positional_reading_archive_tests.cpp)
    target_link_libraries(lgaed_positional_reading_archive_tests PRIVATE lgaed_host_options)
    add_test(NAME native.positional_reading_archive COMMAND lgaed_positional_reading_archive_tests)
    add_executable(lgaed_narration_file_access_tests native/platform/windows/narration_file_access_tests.cpp)
    target_link_libraries(lgaed_narration_file_access_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.narration_file_access COMMAND lgaed_narration_file_access_tests)
    set_tests_properties(native.narration_file_access PROPERTIES TIMEOUT 30)
    add_test(NAME native.text_semantics_plan COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_text_semantics.py)
    add_test(NAME native.character_speech COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_character_speech.py)
    add_test(NAME native.curriculum_visible_semantics COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_curriculum_visible_semantics.py)
    add_test(NAME native.math_feedback_sources COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_math_feedback_sources.py)
    add_test(NAME native.curriculum_region_identity COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_curriculum_region_identity.py)
    add_test(NAME curriculum.text_semantics COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_text_semantics.py)
    # These focused contracts never create windows or access user input/audio.
    add_executable(lgaed_lesson_entry_policy_tests native/core/lesson_entry_policy_tests.cpp)
    target_link_libraries(lgaed_lesson_entry_policy_tests PRIVATE lgaed_host_options)
    add_test(NAME native.lesson_entry_policy COMMAND lgaed_lesson_entry_policy_tests)
    set_tests_properties(native.lesson_entry_policy PROPERTIES TIMEOUT 30)
    lgaed_add_page_reach_revision_tests()
    include(cmake/CompilerContractFixtures.cmake)
    add_executable(lgaed_u6_diagnostic_source_tests native/core/u6_diagnostic_source_tests.cpp)
    target_link_libraries(lgaed_u6_diagnostic_source_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_u6_diagnostic_source_tests lgaed_compiler_contract_fixtures)
    add_test(NAME native.u6_diagnostic_sources COMMAND lgaed_u6_diagnostic_source_tests)
    set_tests_properties(native.u6_diagnostic_sources PROPERTIES TIMEOUT 30)
    add_executable(lgaed_u6_diagnostic_loader_tests native/core/u6_diagnostic_loader_tests.cpp)
    target_link_libraries(lgaed_u6_diagnostic_loader_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_u6_diagnostic_loader_tests lgaed_compiler_contract_fixtures)
    add_test(NAME native.u6_diagnostic_loader COMMAND lgaed_u6_diagnostic_loader_tests)
    set_tests_properties(native.u6_diagnostic_loader PROPERTIES TIMEOUT 60)
    add_test(NAME native.u6_diagnostic_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u6_project_diagnostic.py)
    set_tests_properties(native.u6_diagnostic_authoring PROPERTIES TIMEOUT 60)
    add_executable(lgaed_u6_diagnostic_runner_tests native/platform/windows/u6_diagnostic_runner_tests.cpp)
    target_link_libraries(lgaed_u6_diagnostic_runner_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_u6_diagnostic_runner_tests lgaed_cpp_tool_host lgaed_compiler_contract_fixtures)
    foreach(u6_diagnostic IN ITEMS
        u6-difference-unselected-definition u6-difference-conflicting-return u6-difference-missing-header
        u6-envelopes-missing-header u6-envelopes-missing-declaration u6-envelopes-unselected-definitions u6-envelopes-duplicate-definition
        u6-series-unknown-call u6-series-unselected-definitions u6-series-duplicate-definition
        u6-shelf-unselected-definition u6-shelf-conflicting-return)
        add_test(NAME native.${u6_diagnostic} COMMAND lgaed_u6_diagnostic_runner_tests ${u6_diagnostic})
        set_tests_properties(native.${u6_diagnostic} PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME native.configurable_project_diagnostics COMMAND lgaed_u6_diagnostic_runner_tests --generic
        "C:/LGAED-QA/project-diagnostics-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.configurable_project_diagnostics PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    include(cmake/U6DiagnosticReaderTests.cmake)
    lgaed_add_u6_diagnostic_reader_tests()
    add_executable(lgaed_u12l26_exit_tests native/platform/windows/u12l26_exit_tests.cpp)
    target_link_libraries(lgaed_u12l26_exit_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_u12l26_exit_tests lgaed_cpp_tool_host lgaed_compiler_contract_fixtures)
    add_test(NAME native.u12l26_intentional_exit COMMAND lgaed_u12l26_exit_tests)
    set_tests_properties(native.u12l26_intentional_exit PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.u12l26_exit_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u12l26_intentional_exit.py)
    set_tests_properties(native.u12l26_exit_authoring PROPERTIES TIMEOUT 60)
    add_executable(lgaed_crt_output_variant_tests native/platform/windows/crt_output_variant_tests.cpp)
    target_link_libraries(lgaed_crt_output_variant_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_crt_output_variant_tests lgaed_cpp_tool_host lgaed_compiler_contract_fixtures)
    add_test(NAME native.crt_output_variant COMMAND lgaed_crt_output_variant_tests)
    add_executable(lgaed_crt_feedback_state_tests native/platform/windows/crt_feedback_state_tests.cpp)
    target_link_libraries(lgaed_crt_feedback_state_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_crt_feedback_state_tests lgaed_compiler_contract_fixtures)
    add_test(NAME native.crt_feedback_state COMMAND lgaed_crt_feedback_state_tests)
    add_test(NAME native.crt_output_contracts COMMAND lgaed_crt_output_variant_tests --contracts-only)
    add_executable(lgaed_compiler_diagnostic_review_tests native/platform/windows/compiler_diagnostic_review_tests.cpp)
    target_link_libraries(lgaed_compiler_diagnostic_review_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_compiler_diagnostic_review_tests lgaed_cpp_tool_host)
    add_test(NAME native.compiler_diagnostic_review COMMAND lgaed_compiler_diagnostic_review_tests)
    add_test(NAME native.compiler_diagnostic_review_real COMMAND lgaed_compiler_diagnostic_review_tests --real)
    add_test(NAME native.compiler_diagnostic_rejection_budget COMMAND lgaed_compiler_diagnostic_review_tests --rejection-model)
    add_test(NAME native.compiler_interrupted_review COMMAND lgaed_compiler_diagnostic_review_tests --interrupted)
    add_test(NAME native.compiler_edited_feedback COMMAND lgaed_compiler_diagnostic_review_tests --edited-feedback)
    set_tests_properties(native.compiler_edited_feedback PROPERTIES TIMEOUT 30)
    set_tests_properties(native.compiler_diagnostic_review_real PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(native.crt_output_variant PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.crt_output_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_crt_output_variant.py)
    set_tests_properties(native.crt_output_authoring PROPERTIES TIMEOUT 60)
    add_executable(lgaed_reading_gate_policy_tests native/presentation/windows/reading_gate_policy_tests.cpp)
    target_link_libraries(lgaed_reading_gate_policy_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.reading_gate_policy COMMAND lgaed_reading_gate_policy_tests)
    add_executable(lgaed_narration_legacy_policy_tests native/presentation/windows/narration_legacy_policy_tests.cpp)
    target_link_libraries(lgaed_narration_legacy_policy_tests PRIVATE lgaed_core)
    add_test(NAME native.narration_legacy_policy COMMAND lgaed_narration_legacy_policy_tests)
    set_tests_properties(native.narration_legacy_policy PROPERTIES TIMEOUT 30)
    add_executable(lgaed_narration_policy_bridge_tests native/platform/windows/narration_policy_bridge_tests.cpp)
    target_link_libraries(lgaed_narration_policy_bridge_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_narration_policy_bridge_tests lgaed_narration_runtime)
    add_test(NAME native.narration_policy_bridge COMMAND lgaed_narration_policy_bridge_tests)
    set_tests_properties(native.narration_policy_bridge PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.narration_prose_inference_bridge COMMAND lgaed_narration_policy_bridge_tests --prose-inference)
    set_tests_properties(native.narration_prose_inference_bridge PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(lgaed_curricular_output_roles_tests native/presentation/windows/curricular_output_roles_tests.cpp)
    target_link_libraries(lgaed_curricular_output_roles_tests PRIVATE lgaed_presentation_windows lgaed_host_options)
    add_test(NAME native.curricular_output_roles COMMAND lgaed_curricular_output_roles_tests)
    add_executable(lgaed_intentional_exit_tests native/platform/windows/intentional_exit_tests.cpp)
    target_link_libraries(lgaed_intentional_exit_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_intentional_exit_tests lgaed_cpp_tool_host)
    add_test(NAME native.intentional_exit_execution COMMAND lgaed_intentional_exit_tests)
    add_test(NAME native.intentional_exit_contract COMMAND lgaed_lesson_tests --intentional-exit-code)
    add_test(NAME native.compiler_recheck_contract COMMAND lgaed_lesson_tests --compiler-recheck)
    add_executable(lgaed_u12_compiler_batch_tests native/platform/windows/u12_compiler_batch_tests.cpp)
    target_link_libraries(lgaed_u12_compiler_batch_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_u12_compiler_batch_tests lgaed_cpp_tool_host)
    add_test(NAME native.u12_compiler_batch COMMAND lgaed_u12_compiler_batch_tests)
    set_tests_properties(native.u12_compiler_batch PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.u12_ordinary_guides COMMAND lgaed_u12_compiler_batch_tests --ordinary-guides)
    set_tests_properties(native.u12_ordinary_guides PROPERTIES TIMEOUT 45)
    add_test(NAME native.u12_late_ordinary_guides COMMAND lgaed_u12_compiler_batch_tests --late-ordinary-guides)
    set_tests_properties(native.u12_late_ordinary_guides PROPERTIES TIMEOUT 45)
    add_test(NAME native.u12_final_ordinary_guides COMMAND lgaed_u12_compiler_batch_tests --final-ordinary-guides)
    set_tests_properties(native.u12_final_ordinary_guides PROPERTIES TIMEOUT 45)
    add_test(NAME native.u12_loading_compiler_batch COMMAND lgaed_u12_compiler_batch_tests --loading-state)
    set_tests_properties(native.u12_loading_compiler_batch PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_test(NAME native.u12_final_compiler_batch COMMAND lgaed_u12_compiler_batch_tests --final-compiler-batch)
    set_tests_properties(native.u12_final_compiler_batch PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_test(NAME native.u12_output_speech COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_u12_output_speech.py)
    add_test(NAME native.output_data_policy_versions COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_output_data_policy_versions.py)
    set_tests_properties(native.output_data_policy_versions PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.u12_insertion_extraction_math COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_programming_math_bridge.py
        -k ProgrammingInsertionExtractionMathBridgeTest)
    add_test(NAME native.u12_loading_state_math COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_programming_math_bridge.py
        -k ProgrammingLoadingStateMathBridgeTest)
    set_tests_properties(native.u12_loading_state_math PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.u12_final_integrator_matching COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_programming_math_bridge.py
        -k ProgrammingFinalIntegratorMatchingBridgeTest)
    set_tests_properties(native.u12_final_integrator_matching PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.u12_current_compiler_guide_plans COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_text_semantics.py
        -k test_current_l25_l26_compiler_guides_keep_native_prepared_identity)
    set_tests_properties(native.u12_current_compiler_guide_plans PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    set_tests_properties(native.u12_output_speech native.u12_insertion_extraction_math PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.intentional_exit_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_output_exit_code_contract.py)
    add_test(NAME native.programming_math_contracts COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_programming_math_bridge.py)
    set_tests_properties(native.intentional_exit_execution PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    set_tests_properties(native.reading_gate_policy native.curricular_output_roles
        native.intentional_exit_contract native.compiler_recheck_contract native.intentional_exit_authoring native.programming_math_contracts
        PROPERTIES TIMEOUT 60)
    add_test(NAME native.narration_english_pack COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/narration" -p test_prepare_english_ai_pack.py)
    add_test(NAME native.narration_distribution_contract COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/narration" -p test_verify_windows_distribution.py)
    add_test(NAME native.narration_distribution COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/scripts/narration/verify_windows_distribution.py"
        --runtime "${CMAKE_SOURCE_DIR}/out/narration/runtime.json")
    add_test(NAME native.first_unit_manifest_export COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/narration" -p test_export_first_unit_windows.py)
    add_test(NAME native.first_unit_dora_pack COMMAND "${Python3_EXECUTABLE}" -m unittest
        test_worker.HistoricalDoraPackTest)
    set_tests_properties(native.first_unit_dora_pack PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/native/narration/worker" TIMEOUT 180)
    set_tests_properties(native.narration_english_pack native.narration_distribution_contract
        native.narration_distribution native.first_unit_manifest_export PROPERTIES TIMEOUT 60)
    add_executable(lgaed_technical_context_view_tests native/presentation/windows/technical_context_view_tests.cpp)
    target_link_libraries(lgaed_technical_context_view_tests PRIVATE lgaed_presentation_windows)
    add_executable(lgaed_remainder_context_view_tests native/presentation/windows/remainder_context_view_tests.cpp)
    target_link_libraries(lgaed_remainder_context_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.remainder_technical_context COMMAND lgaed_remainder_context_view_tests)
    set_tests_properties(native.remainder_technical_context PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_dependencies(lgaed_technical_context_view_tests lgaed_work_exact_editorial_fixtures)
    add_test(NAME native.technical_context_view COMMAND lgaed_technical_context_view_tests)
    set_tests_properties(native.technical_context_view PROPERTIES TIMEOUT 120)
    add_test(NAME native.console_string_context_view COMMAND lgaed_technical_context_view_tests --console-string-references)
    set_tests_properties(native.console_string_context_view PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.duplication_code_mention COMMAND lgaed_technical_context_view_tests --duplication-revision
        "${LGAED_WORK_EXACT_EDITORIAL_DIR}/duplication-before.json" "${LGAED_WORK_EXACT_EDITORIAL_DIR}/duplication-after.json")
    add_test(NAME native.remainder_exception_editorial COMMAND lgaed_technical_context_view_tests --remainder-revision
        "${LGAED_WORK_EXACT_EDITORIAL_DIR}/remainder-before.json" "${LGAED_WORK_EXACT_EDITORIAL_DIR}/remainder-after.json")
    set_tests_properties(native.duplication_code_mention native.remainder_exception_editorial PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.u11_remainder_editorial_fixtures COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u11_remainder_editorial_fixtures.py)
    set_tests_properties(native.u11_remainder_editorial_fixtures PROPERTIES TIMEOUT 60)
    set(LGAED_U11_ASSIGNMENT_EDITORIAL_DIR "${CMAKE_CURRENT_BINARY_DIR}/u11-assignment-editorials")
    set(LGAED_U11_ASSIGNMENT_EDITORIAL_FIXTURES
        "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/assignment-before.json"
        "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/assignment-after.json"
        "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/manifest.json")
    add_custom_command(OUTPUT ${LGAED_U11_ASSIGNMENT_EDITORIAL_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u11_assignment_editorial_fixture_source.py"
            --output-dir "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u11_assignment_editorial_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying immutable U11L20 editorial fixtures from local Git publications"
        VERBATIM)
    add_custom_target(lgaed_u11_assignment_editorial_fixtures DEPENDS ${LGAED_U11_ASSIGNMENT_EDITORIAL_FIXTURES})
    add_test(NAME native.u11_assignment_import_fixtures COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u11_assignment_import_fixtures.py)
    set_tests_properties(native.u11_assignment_import_fixtures PROPERTIES TIMEOUT 60)
    add_executable(lgaed_u11_assignment_editorial_view_tests native/presentation/windows/u11_assignment_editorial_view_tests.cpp)
    target_link_libraries(lgaed_u11_assignment_editorial_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_u11_assignment_editorial_view_tests lgaed_u11_assignment_editorial_fixtures)
    add_test(NAME native.u11_assignment_editorial_view COMMAND lgaed_u11_assignment_editorial_view_tests
        "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/assignment-before.json" "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/assignment-after.json")
    set_tests_properties(native.u11_assignment_editorial_view PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.u11_assignment_editorial_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u11_assignment_editorials.py)
    set_tests_properties(native.u11_assignment_editorial_authoring PROPERTIES TIMEOUT 120)
    set(LGAED_U11_SESSION_EDITORIAL_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u11-session-editorial")
    set(LGAED_U11_SESSION_EDITORIAL_FIXTURES
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-before.json"
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-after.json"
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/manifest.json")
    add_custom_command(OUTPUT ${LGAED_U11_SESSION_EDITORIAL_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u11_session_editorial_fixture_source.py"
            --output-dir "${LGAED_U11_SESSION_EDITORIAL_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u11_session_editorial_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying the immutable U11L22 literal-spacing editorial pair from local Git"
        VERBATIM)
    set(LGAED_U11_SESSION_CURRENT_EDITORIAL_FIXTURES
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-current-before.json"
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-current-after.json"
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/manifest-current.json")
    add_custom_command(OUTPUT ${LGAED_U11_SESSION_CURRENT_EDITORIAL_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u11_session_editorial_fixture_source.py"
            --output-dir "${LGAED_U11_SESSION_EDITORIAL_DIR}" --current
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u11_session_editorial_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying the current U11L22 literal-spacing pair without replacing historical fixtures"
        VERBATIM)
    add_custom_target(lgaed_u11_session_editorial_fixtures DEPENDS
        ${LGAED_U11_SESSION_EDITORIAL_FIXTURES} ${LGAED_U11_SESSION_CURRENT_EDITORIAL_FIXTURES})
    add_dependencies(lgaed_technical_context_view_tests lgaed_u11_session_editorial_fixtures)
    add_test(NAME native.u11_session_literal_view COMMAND lgaed_technical_context_view_tests --literal-spacing-revision
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-before.json" "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-after.json")
    set_tests_properties(native.u11_session_literal_view PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.u11_session_literal_current_view COMMAND lgaed_technical_context_view_tests --literal-spacing-revision
        "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-current-before.json" "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-current-after.json")
    set_tests_properties(native.u11_session_literal_current_view PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.u11_session_literal_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u11_session_editorials.py)
    set_tests_properties(native.u11_session_literal_authoring PROPERTIES TIMEOUT 120)
    set(LGAED_U12_APPEND_HYPOTHESIS_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u12-append-hypothesis")
    set(LGAED_U12_APPEND_HYPOTHESIS_FIXTURES
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/before.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/after.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/current-before.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/current-after.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/suffix-before.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/suffix-after.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/final-before.json"
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/final-after.json")
    add_custom_command(OUTPUT ${LGAED_U12_APPEND_HYPOTHESIS_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_append_hypothesis_fixture_source.py"
            --output-dir "${LGAED_U12_APPEND_HYPOTHESIS_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_append_hypothesis_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying historical and integrated U12L3 question fixtures without editing curriculum"
        VERBATIM)
    add_custom_target(lgaed_u12_append_hypothesis_fixtures DEPENDS ${LGAED_U12_APPEND_HYPOTHESIS_FIXTURES})
    add_test(NAME native.u12_append_hypothesis_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u12_append_hypothesis.py)
    set_tests_properties(native.u12_append_hypothesis_authoring PROPERTIES TIMEOUT 90)
    set(LGAED_U12_COMPOSED_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u12-composed-output")
    set(LGAED_U12_COMPOSED_OUTPUT_FIXTURES
        "${LGAED_U12_COMPOSED_OUTPUT_DIR}/before.json"
        "${LGAED_U12_COMPOSED_OUTPUT_DIR}/after.json"
        "${LGAED_U12_COMPOSED_OUTPUT_DIR}/manifest.json")
    add_custom_command(OUTPUT ${LGAED_U12_COMPOSED_OUTPUT_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_output_fixture_source.py"
            --output-dir "${LGAED_U12_COMPOSED_OUTPUT_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_output_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_feedback_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying the published U12L4 positional lesson and its first stable-layout adoption"
        VERBATIM)
    add_custom_target(lgaed_u12_composed_output_fixtures DEPENDS ${LGAED_U12_COMPOSED_OUTPUT_FIXTURES})
    set(LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u12-composed-output-current")
    set(LGAED_U12_COMPOSED_OUTPUT_CURRENT_FIXTURES
        "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/before.json"
        "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/after.json"
        "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/manifest.json")
    add_custom_command(OUTPUT ${LGAED_U12_COMPOSED_OUTPUT_CURRENT_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_output_fixture_source.py"
            --current-output-dir "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_output_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_feedback_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/text_semantics.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying the original positional U12L4 lesson against its complete fifteen-revision publication"
        VERBATIM)
    add_custom_target(lgaed_u12_composed_output_current_fixtures DEPENDS ${LGAED_U12_COMPOSED_OUTPUT_CURRENT_FIXTURES})
    add_test(NAME native.u12_composed_output_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u12_composed_output_fixtures.py)
    set_tests_properties(native.u12_composed_output_authoring PROPERTIES TIMEOUT 90)
    set(LGAED_U12_COMPOSED_FEEDBACK_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u12-composed-feedback")
    set(LGAED_U12_COMPOSED_FEEDBACK_FIXTURES
        "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/before.json"
        "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/after.json"
        "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/manifest.json")
    add_custom_command(OUTPUT ${LGAED_U12_COMPOSED_FEEDBACK_FIXTURES}
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_feedback_fixture_source.py"
            --output-dir "${LGAED_U12_COMPOSED_FEEDBACK_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/u12_composed_feedback_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/validar_json_programacion.py"
        COMMENT "Verifying the closed U12L4 feedback and hypothesis proposal without editing active curriculum"
        VERBATIM)
    add_custom_target(lgaed_u12_composed_feedback_fixtures DEPENDS ${LGAED_U12_COMPOSED_FEEDBACK_FIXTURES})
    add_test(NAME native.u12_composed_feedback_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_u12_composed_feedback.py)
    set_tests_properties(native.u12_composed_feedback_authoring PROPERTIES TIMEOUT 90)
    lgaed_add_window_placement_tests()
    add_executable(lgaed_exact_prediction_view_tests native/presentation/windows/exact_prediction_view_tests.cpp)
    target_link_libraries(lgaed_exact_prediction_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.exact_prediction_view COMMAND lgaed_exact_prediction_view_tests)
    set_tests_properties(native.exact_prediction_view PROPERTIES TIMEOUT 90)
    include(cmake/PredictionOutputLabelTests.cmake)
    lgaed_add_prediction_output_label_tests("${CMAKE_SOURCE_DIR}")
    add_test(NAME native.prediction_final_newline
        COMMAND lgaed_exact_prediction_view_tests --optional-final-newline)
    set_tests_properties(native.prediction_final_newline PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.u11_precision_prediction COMMAND lgaed_exact_prediction_view_tests --u11-precision)
    set_tests_properties(native.u11_precision_prediction PROPERTIES TIMEOUT 60)
    add_test(NAME native.prepared_input_predictions COMMAND lgaed_exact_prediction_view_tests --prepared-input)
    add_test(NAME native.active_edition_prepared_input_predictions
        COMMAND lgaed_exact_prediction_view_tests --prepared-input-active-edition)
    set_tests_properties(native.prepared_input_predictions native.active_edition_prepared_input_predictions
        PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_executable(lgaed_u11_names_integration_view_tests native/presentation/windows/u11_names_integration_view_tests.cpp)
    target_link_libraries(lgaed_u11_names_integration_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_u11_names_integration_view_tests lgaed_cpp_tool_host)
    add_test(NAME native.u11_names_integration_view COMMAND lgaed_u11_names_integration_view_tests)
    set_tests_properties(native.u11_names_integration_view PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_executable(lgaed_u11_names_reader_tests native/presentation/windows/u11_names_reader_tests.cpp)
    target_link_libraries(lgaed_u11_names_reader_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_u11_names_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
    add_test(NAME native.u11_names_reader COMMAND lgaed_u11_names_reader_tests)
    set_tests_properties(native.u11_names_reader PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_dependencies(lgaed_u11_declarations_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
    add_test(NAME native.u11_declarations_reader COMMAND lgaed_u11_declarations_reader_tests)
    set_tests_properties(native.u11_declarations_reader PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_test(NAME native.u11_assignment_compiler_reader COMMAND lgaed_u11_declarations_reader_tests --assignments)
    set_tests_properties(native.u11_assignment_compiler_reader PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_test(NAME native.u11_compiler_reader_entry_setup COMMAND lgaed_u11_declarations_reader_tests --entry-setup)
    set_tests_properties(native.u11_compiler_reader_entry_setup PROPERTIES TIMEOUT 30)
    add_test(NAME native.u11_constants_compiler_reader COMMAND lgaed_u11_declarations_reader_tests --constants)
    set_tests_properties(native.u11_constants_compiler_reader PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    add_executable(lgaed_legacy_response_view_tests native/presentation/windows/legacy_response_view_tests.cpp)
    target_link_libraries(lgaed_legacy_response_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.legacy_response_view COMMAND lgaed_legacy_response_view_tests)
    set_tests_properties(native.legacy_response_view PROPERTIES TIMEOUT 60)
    add_executable(lgaed_curricular_emphasis_view_tests native/presentation/windows/curricular_emphasis_view_tests.cpp)
    target_link_libraries(lgaed_curricular_emphasis_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.curricular_emphasis COMMAND lgaed_curricular_emphasis_view_tests)
    set_tests_properties(native.curricular_emphasis PROPERTIES TIMEOUT 60)
    add_executable(lgaed_editorial_matching_view_tests native/presentation/windows/editorial_matching_view_tests.cpp)
    target_link_libraries(lgaed_editorial_matching_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.editorial_matching_view COMMAND lgaed_editorial_matching_view_tests)
    set_tests_properties(native.editorial_matching_view PROPERTIES TIMEOUT 120)
    add_test(NAME native.u11_domain_matching_revision COMMAND lgaed_editorial_matching_view_tests --u11-domain)
    set_tests_properties(native.u11_domain_matching_revision PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.editorial_matching_fixture_source COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_editorial_matching_fixture_source.py)
    set_tests_properties(native.editorial_matching_fixture_source PROPERTIES TIMEOUT 30)
    set(LGAED_EDITORIAL_MATCHING_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u9-cbd9a38")
    set(LGAED_EDITORIAL_MATCHING_FIXTURE "${LGAED_EDITORIAL_MATCHING_FIXTURE_DIR}/lesson_construir_y_comprobar_un_modelo_de_pedidos.json")
    add_custom_command(OUTPUT "${LGAED_EDITORIAL_MATCHING_FIXTURE}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/curriculum/editorial_matching_fixture_source.py"
            --output-dir "${LGAED_EDITORIAL_MATCHING_FIXTURE_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/editorial_matching_fixture_source.py"
        COMMENT "Verifying immutable U9 editorial matching fixture from local cbd9a38"
        VERBATIM)
    add_custom_target(lgaed_editorial_matching_fixture DEPENDS "${LGAED_EDITORIAL_MATCHING_FIXTURE}")
    add_dependencies(lgaed_editorial_matching_view_tests lgaed_editorial_matching_fixture lgaed_narration_runtime)
    lgaed_add_math_prompt_editorial_test()
    add_executable(lgaed_curricular_order_view_tests native/presentation/windows/curricular_order_view_tests.cpp)
    target_link_libraries(lgaed_curricular_order_view_tests PRIVATE lgaed_presentation_windows)
    foreach(order_case RANGE 0 13)
        add_test(NAME native.curricular_order_view.${order_case}
            COMMAND lgaed_curricular_order_view_tests --case ${order_case})
        set_tests_properties(native.curricular_order_view.${order_case}
            PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    endforeach()
    lgaed_add_catalog_history_fixtures()
    add_test(NAME native.diagnostic_fixture_source COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_diagnostic_fixture_source.py)
    set_tests_properties(native.diagnostic_fixture_source PROPERTIES TIMEOUT 30)
    set(LGAED_EDITORIAL_RETURN_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/editorial-return-1fe0975")
    set(LGAED_EDITORIAL_RETURN_FIXTURE "${LGAED_EDITORIAL_RETURN_FIXTURE_DIR}/lesson_estado_asignacion_y_copia.json")
    set(LGAED_EDITORIAL_RETURN_INTERMEDIATE_FIXTURE "${LGAED_EDITORIAL_RETURN_FIXTURE_DIR}/lesson_estado_asignacion_y_copia-df2f9fa.json")
    add_custom_command(OUTPUT "${LGAED_EDITORIAL_RETURN_FIXTURE}" "${LGAED_EDITORIAL_RETURN_INTERMEDIATE_FIXTURE}"
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/scripts/curriculum/editorial_return_fixture_source.py"
            --output-dir "${LGAED_EDITORIAL_RETURN_FIXTURE_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/editorial_return_fixture_source.py"
        COMMENT "Verifying immutable U2L3 editorial return fixtures from local 1fe0975 and df2f9fa"
        VERBATIM)
    add_custom_target(lgaed_editorial_return_fixture DEPENDS "${LGAED_EDITORIAL_RETURN_FIXTURE}" "${LGAED_EDITORIAL_RETURN_INTERMEDIATE_FIXTURE}")
    add_test(NAME native.editorial_return_authoring COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_editorial_return.py)
    set_tests_properties(native.editorial_return_authoring PROPERTIES TIMEOUT 120)
    add_test(NAME native.editorial_return_fixture_source COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_editorial_return_fixture_source.py)
    set_tests_properties(native.editorial_return_fixture_source PROPERTIES TIMEOUT 60)
    add_test(NAME native.work_exact_editorials COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_work_exact_editorials.py)
    set_tests_properties(native.work_exact_editorials PROPERTIES TIMEOUT 120)
    add_executable(lgaed_editorial_return_tests native/core/editorial_return_tests.cpp)
    target_link_libraries(lgaed_editorial_return_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_editorial_return_tests lgaed_editorial_return_fixture)
    add_test(NAME native.editorial_return COMMAND lgaed_editorial_return_tests)
    set_tests_properties(native.editorial_return PROPERTIES TIMEOUT 120)
    add_executable(lgaed_editorial_return_view_tests native/presentation/windows/editorial_return_view_tests.cpp)
    target_link_libraries(lgaed_editorial_return_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_editorial_return_view_tests lgaed_editorial_return_fixture lgaed_narration_runtime)
    add_test(NAME native.editorial_return_view COMMAND lgaed_editorial_return_view_tests)
    set_tests_properties(native.editorial_return_view PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    set(LGAED_ORDER_LINE_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/order-lines")
    add_custom_command(OUTPUT "${LGAED_ORDER_LINE_FIXTURE_DIR}/manifest.json"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/curriculum/order_line_fixture_source.py"
            --output-dir "${LGAED_ORDER_LINE_FIXTURE_DIR}"
        DEPENDS "${CMAKE_SOURCE_DIR}/scripts/curriculum/order_line_fixture_source.py"
            "${CMAKE_SOURCE_DIR}/scripts/curriculum/stable_state_layout.py"
        COMMENT "Verifying immutable order-line migration fixtures from local aa230c"
        VERBATIM)
    add_custom_target(lgaed_order_line_fixtures DEPENDS "${LGAED_ORDER_LINE_FIXTURE_DIR}/manifest.json")
    add_executable(lgaed_smo_lazy_task_tests native/presentation/windows/smo_lazy_task_tests.cpp)
    target_link_libraries(lgaed_smo_lazy_task_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_lazy_task COMMAND lgaed_smo_lazy_task_tests)
    add_executable(lgaed_smo_subdivision_task_tests native/presentation/windows/smo_subdivision_task_tests.cpp)
    target_link_libraries(lgaed_smo_subdivision_task_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_subdivision_task COMMAND lgaed_smo_subdivision_task_tests)
    set_tests_properties(native.smo_lazy_task native.smo_subdivision_task PROPERTIES TIMEOUT 90)
    add_executable(lgaed_smo_task_view_tests native/presentation/windows/smo_task_view_tests.cpp)
    target_link_libraries(lgaed_smo_task_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_integrated_task_view COMMAND lgaed_smo_task_view_tests)
    set_tests_properties(native.smo_integrated_task_view PROPERTIES TIMEOUT 60)
    add_custom_target(lgaed_smo_integrated_tasks DEPENDS lgaed_smo_lazy_task_tests lgaed_smo_subdivision_task_tests lgaed_smo_task_view_tests lgaed_smo_view_tests)
    add_executable(lgaed_audio_schedule_tests native/core/audio_schedule_tests.cpp)
    target_link_libraries(lgaed_audio_schedule_tests PRIVATE lgaed_core)
    add_test(NAME native.audio_schedule COMMAND lgaed_audio_schedule_tests)
    add_test(NAME native.background_narration_plan COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/native/narration/worker/test_background_plan.py")
    set_tests_properties(native.background_narration_plan PROPERTIES TIMEOUT 240)
    add_executable(lgaed_narration_cpu_policy_tests native/platform/windows/narration_cpu_policy_tests.cpp)
    target_link_libraries(lgaed_narration_cpu_policy_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.narration_cpu_policy COMMAND lgaed_narration_cpu_policy_tests)
    set_tests_properties(native.narration_cpu_policy PROPERTIES TIMEOUT 30)
    add_executable(lgaed_audio_generation_tests native/platform/windows/audio_generation_tests.cpp)
    target_link_libraries(lgaed_audio_generation_tests PRIVATE lgaed_platform_windows)
    add_dependencies(lgaed_audio_generation_tests lgaed_narration_runtime lgaed_system_speech_host)
    add_test(NAME native.audio_generation COMMAND lgaed_audio_generation_tests "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME native.audio_generation_revision_queue COMMAND lgaed_audio_generation_tests
        --revision-queue "${Python3_EXECUTABLE}" "C:/LGAED-QA/audio-generation-revision-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.audio_generation_revision_queue PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(lgaed_system_speech_background_tests native/platform/windows/system_speech_background_tests.cpp)
    target_link_libraries(lgaed_system_speech_background_tests PRIVATE lgaed_platform_windows)
    add_dependencies(lgaed_system_speech_background_tests lgaed_system_speech_host)
    add_test(NAME native.system_speech_background COMMAND lgaed_system_speech_background_tests)
    set_tests_properties(native.system_speech_background PROPERTIES TIMEOUT 90)
    add_executable(lgaed_audio_generation_real_tests native/platform/windows/audio_generation_real_tests.cpp)
    target_link_libraries(lgaed_audio_generation_real_tests PRIVATE lgaed_platform_windows)
    add_dependencies(lgaed_audio_generation_real_tests lgaed_system_speech_host lgaed_narration_runtime)
    add_test(NAME native.audio_generation_real COMMAND lgaed_audio_generation_real_tests)
    set_tests_properties(native.audio_generation_real PROPERTIES TIMEOUT 240)
    add_test(NAME native.app_audio_revision COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/windows/test_app_audio_revision.py"
        --executable $<TARGET_FILE:LearnGameAndEngineDev>)
    set_tests_properties(native.app_audio_revision PROPERTIES TIMEOUT 3600 RUN_SERIAL TRUE LABELS "real_audio;application")
    add_test(NAME native.app_published_cold_play COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/windows/test_app_audio_revision.py"
        --scenario cold-published --rate 3 --executable $<TARGET_FILE:LearnGameAndEngineDev>)
    set_tests_properties(native.app_published_cold_play PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE LABELS "real_audio;streaming;application")
    add_test(NAME native.app_manual_feedback_resume COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/windows/test_app_manual_feedback.py"
        --executable $<TARGET_FILE:LearnGameAndEngineDev>)
    set_tests_properties(native.app_manual_feedback_resume
        PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE LABELS "real_audio;reader_revision;application")
    add_test(NAME native.audio_storage_ledger COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_audio_storage_ledger.py")
    set_tests_properties(native.audio_storage_ledger PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.app_audio_order_oracle COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/windows/test_app_audio_order_oracle.py")
    set_tests_properties(native.app_audio_order_oracle PROPERTIES TIMEOUT 30)
    add_test(NAME native.app_audio_qa_transport COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/windows/test_app_audio_qa_transport.py")
    set_tests_properties(native.app_audio_qa_transport PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
    set_tests_properties(native.audio_generation PROPERTIES TIMEOUT 90)
    add_executable(lgaed_narration_shutdown_tests native/platform/windows/narration_shutdown_tests.cpp)
    target_link_libraries(lgaed_narration_shutdown_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.narration_shutdown COMMAND lgaed_narration_shutdown_tests "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(native.narration_shutdown PROPERTIES TIMEOUT 20)
    add_executable(lgaed_narration_preferences_tests native/platform/windows/narration_preferences_tests.cpp)
    target_link_libraries(lgaed_narration_preferences_tests PRIVATE lgaed_platform_windows)
    add_dependencies(lgaed_narration_preferences_tests lgaed_narration_runtime)
    add_test(NAME native.narration_preferences COMMAND lgaed_narration_preferences_tests)
    add_executable(lgaed_scrollbar_tests native/presentation/windows/scrollbar_tests.cpp)
    target_link_libraries(lgaed_scrollbar_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.scrollbars COMMAND lgaed_scrollbar_tests)
    add_test(NAME native.custom_viewport_scrollbar_policy COMMAND lgaed_scrollbar_tests --custom-viewport-policy)
    set_tests_properties(native.custom_viewport_scrollbar_policy PROPERTIES TIMEOUT 30)
    # Includes visible CodeEditor formatting frames and real H/V thumb tracking.
    set_tests_properties(native.scrollbars PROPERTIES TIMEOUT 120)
    add_executable(lgaed_native_menu_tests native/presentation/windows/native_menu_tests.cpp)
    target_link_libraries(lgaed_native_menu_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.native_menu COMMAND lgaed_native_menu_tests)
    set_tests_properties(native.native_menu PROPERTIES TIMEOUT 30)
    add_executable(lgaed_view_preferences_tests native/core/view_preferences_tests.cpp)
    target_link_libraries(lgaed_view_preferences_tests PRIVATE lgaed_core)
    add_test(NAME native.view_preferences COMMAND lgaed_view_preferences_tests)
    add_executable(lgaed_attempt_ledger_tests native/core/attempt_ledger_tests.cpp)
    target_link_libraries(lgaed_attempt_ledger_tests PRIVATE lgaed_core)
    add_test(NAME native.attempt_ledger COMMAND lgaed_attempt_ledger_tests)
    add_executable(lgaed_learning_flow_tests native/core/learning_flow_tests.cpp)
    target_link_libraries(lgaed_learning_flow_tests PRIVATE lgaed_core)
    add_test(NAME native.learning_flow COMMAND lgaed_learning_flow_tests)
    add_executable(lgaed_attempt_indicator_tests native/presentation/windows/attempt_indicator_tests.cpp
        native/presentation/windows/icons.cpp)
    target_link_libraries(lgaed_attempt_indicator_tests PRIVATE lgaed_host_options user32 gdi32 gdiplus)
    add_test(NAME native.attempt_indicator COMMAND lgaed_attempt_indicator_tests)
    set_tests_properties(native.attempt_indicator PROPERTIES TIMEOUT 30)
    add_executable(lgaed_card_list_tests native/presentation/windows/card_list_tests.cpp)
    target_link_libraries(lgaed_card_list_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.card_list COMMAND lgaed_card_list_tests)
    set_tests_properties(native.card_list PROPERTIES TIMEOUT 30)
    add_executable(lgaed_reader_shortcut_focus_tests native/presentation/windows/reader_shortcut_focus_tests.cpp)
    target_link_libraries(lgaed_reader_shortcut_focus_tests PRIVATE lgaed_host_options user32 comctl32)
    add_test(NAME native.reader_shortcut_focus COMMAND lgaed_reader_shortcut_focus_tests)
    set_tests_properties(native.reader_shortcut_focus PROPERTIES TIMEOUT 30)
    add_executable(lgaed_code_editor_viewport_tests native/presentation/windows/code_editor_viewport_tests.cpp)
    target_link_libraries(lgaed_code_editor_viewport_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.code_editor_viewport COMMAND lgaed_code_editor_viewport_tests)
    set_tests_properties(native.code_editor_viewport PROPERTIES TIMEOUT 120)
    add_executable(lgaed_code_gutter_tests native/presentation/windows/code_gutter_tests.cpp)
    target_link_libraries(lgaed_code_gutter_tests PRIVATE lgaed_presentation_windows dwmapi)
    add_test(NAME native.code_gutter COMMAND lgaed_code_gutter_tests)
    set_tests_properties(native.code_gutter PROPERTIES TIMEOUT 30)
    add_executable(lgaed_code_gutter_lifecycle_tests native/presentation/windows/code_gutter_lifecycle_tests.cpp)
    target_link_libraries(lgaed_code_gutter_lifecycle_tests PRIVATE lgaed_presentation_windows dwmapi)
    add_test(NAME native.code_gutter_lifecycle COMMAND lgaed_code_gutter_lifecycle_tests)
    set_tests_properties(native.code_gutter_lifecycle PROPERTIES TIMEOUT 30)
    add_executable(lgaed_audio_course_view_tests native/presentation/windows/audio_course_view_tests.cpp)
    target_link_libraries(lgaed_audio_course_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.audio_course_view COMMAND lgaed_audio_course_view_tests "C:/LGAED-QA/audio-course-view-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.audio_course_view PROPERTIES TIMEOUT 40)
    add_executable(lgaed_settings_view_tests native/presentation/windows/settings_view_tests.cpp)
    target_link_libraries(lgaed_settings_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_settings_view_tests lgaed_narration_runtime)
    add_test(NAME native.settings_view COMMAND lgaed_settings_view_tests --case controls)
    add_test(NAME native.settings_profile_location COMMAND lgaed_settings_view_tests --case profile-location)
    add_test(NAME native.settings_scrollbar_paint COMMAND lgaed_settings_view_tests --case scrollbar-paint)
    set_tests_properties(native.settings_scrollbar_paint PROPERTIES TIMEOUT 40 RUN_SERIAL TRUE)
    set_tests_properties(native.settings_profile_location PROPERTIES TIMEOUT 45)
    add_test(NAME native.settings_save_failure COMMAND lgaed_settings_view_tests --case save-failure)
    set_tests_properties(native.settings_save_failure PROPERTIES TIMEOUT 30)
    add_test(NAME native.narration_licenses COMMAND lgaed_settings_view_tests --case licenses)
    set_tests_properties(native.settings_view native.narration_licenses PROPERTIES TIMEOUT 40)
    add_executable(lgaed_internal_window_tests native/presentation/windows/internal_window_tests.cpp)
    target_link_libraries(lgaed_internal_window_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.internal_navigation COMMAND lgaed_internal_window_tests)
    set_tests_properties(native.internal_navigation PROPERTIES TIMEOUT 40)
    add_executable(lgaed_lesson_composition_tests native/presentation/windows/lesson_composition_tests.cpp)
    target_link_libraries(lgaed_lesson_composition_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_lesson_composition_tests lgaed_narration_runtime)
    add_test(NAME native.lesson_composition COMMAND lgaed_lesson_composition_tests)
    set_tests_properties(native.lesson_composition PROPERTIES TIMEOUT 120)
    add_executable(lgaed_lesson_editor_mount_tests native/presentation/windows/lesson_editor_mount_tests.cpp)
    target_link_libraries(lgaed_lesson_editor_mount_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.lesson_editor_mount COMMAND lgaed_lesson_editor_mount_tests)
    set_tests_properties(native.lesson_editor_mount PROPERTIES TIMEOUT 180)
    add_test(NAME native.lesson_caption_initial COMMAND lgaed_lesson_editor_mount_tests --caption-first)
    set_tests_properties(native.lesson_caption_initial PROPERTIES TIMEOUT 45)
    add_test(NAME native.prediction_newline_visible COMMAND lgaed_lesson_editor_mount_tests --prediction-newline)
    add_test(NAME native.active_edition_prediction_newline_visible
        COMMAND lgaed_lesson_editor_mount_tests --prediction-newline-active-edition)
    set_tests_properties(native.prediction_newline_visible native.active_edition_prediction_newline_visible
        PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE)
    add_executable(lgaed_curricular_input_lab_tests native/presentation/windows/curricular_input_lab_tests.cpp)
    target_link_libraries(lgaed_curricular_input_lab_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.curricular_input_lab COMMAND lgaed_curricular_input_lab_tests)
    add_test(NAME native.active_edition_curricular_input_lab
        COMMAND lgaed_curricular_input_lab_tests --active-edition)
    set_tests_properties(native.curricular_input_lab native.active_edition_curricular_input_lab
        PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    include("${CMAKE_SOURCE_DIR}/cmake/NamedRuleFeedbackTests.cmake")
    lgaed_add_named_rule_feedback_tests("${CMAKE_SOURCE_DIR}")
    include("${CMAKE_SOURCE_DIR}/cmake/InputDependencyTests.cmake")
    lgaed_add_u2l9_input_view_history_tests("${CMAKE_SOURCE_DIR}")
    add_test(NAME native.curricular_stdout_transport COMMAND lgaed_curricular_input_lab_tests --u3-stdout)
    set_tests_properties(native.curricular_stdout_transport PROPERTIES TIMEOUT 180)
    add_test(NAME native.curricular_u3_combinations COMMAND lgaed_curricular_input_lab_tests --u3-combinations)
    set_tests_properties(native.curricular_u3_combinations PROPERTIES TIMEOUT 240)
    add_executable(lgaed_choice_revision_view_tests native/presentation/windows/choice_revision_view_tests.cpp)
    target_link_libraries(lgaed_choice_revision_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.choice_revision_view COMMAND lgaed_choice_revision_view_tests)
    set_tests_properties(native.choice_revision_view PROPERTIES TIMEOUT 180)
    add_test(NAME native.u11_consult_choice_revision_view COMMAND lgaed_choice_revision_view_tests --u11-consult)
    set_tests_properties(native.u11_consult_choice_revision_view PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    lgaed_add_general_choice_editorial_tests()
    lgaed_add_optional_prose_format_tests()
    include("${CMAKE_SOURCE_DIR}/cmake/NestedCmakeFormatTests.cmake")
    lgaed_add_nested_cmake_format_tests("${CMAKE_SOURCE_DIR}")
    include("${CMAKE_SOURCE_DIR}/cmake/SpecialSourceFormatTests.cmake")
    lgaed_add_special_source_format_tests("${CMAKE_SOURCE_DIR}")
    include("${CMAKE_SOURCE_DIR}/cmake/EditionSourceTests.cmake")
    lgaed_add_edition_source_tests("${CMAKE_SOURCE_DIR}" lgaed_presentation_windows)
    lgaed_add_boolean_battery_tests()
    lgaed_add_reduction_tests()
    lgaed_add_integer_battery_tests()
    lgaed_add_open_battery_runtime_test()
    add_executable(lgaed_compile_diagnostic_view_tests native/presentation/windows/compile_diagnostic_view_tests.cpp)
    target_link_libraries(lgaed_compile_diagnostic_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.compile_diagnostic_view COMMAND lgaed_compile_diagnostic_view_tests)
    set_tests_properties(native.compile_diagnostic_view PROPERTIES TIMEOUT 240)

    add_executable(lgaed_private_file_recovery_tests native/presentation/windows/private_file_recovery_tests.cpp)
    target_link_libraries(lgaed_private_file_recovery_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_private_file_recovery_tests lgaed_cpp_tool_host)
    add_test(NAME native.private_file_recovery COMMAND lgaed_private_file_recovery_tests
        "C:/LGAED-QA/private-file-recovery-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.private_file_recovery PROPERTIES RUN_SERIAL TRUE TIMEOUT 180)

    add_executable(lgaed_operation_sequence_tests native/platform/windows/operation_sequence_tests.cpp)
    target_link_libraries(lgaed_operation_sequence_tests PRIVATE lgaed_presentation_windows lgaed_host_options)
    add_dependencies(lgaed_operation_sequence_tests lgaed_cpp_tool_host)
    add_executable(lgaed_procedure_tests native/platform/windows/procedure_tests.cpp)
    target_link_libraries(lgaed_procedure_tests PRIVATE lgaed_presentation_windows lgaed_host_options)
    add_dependencies(lgaed_procedure_tests lgaed_cpp_tool_host)
    set(operation_qa "C:/LGAED-QA/operation-sequence-${LGAED_DEFAULT_PROFILE}")
    set(procedure_examples "${CMAKE_SOURCE_DIR}/scripts/curriculum/procedure_examples")
    add_test(NAME native.procedure_plan_authoring COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_procedure.py")
    add_test(NAME native.procedure_reuse COMMAND lgaed_procedure_tests
        "${procedure_examples}/reuse" "${operation_qa}/procedure-reuse")
    add_test(NAME native.procedure_nested COMMAND lgaed_procedure_tests
        "${procedure_examples}/nested" "${operation_qa}/procedure-nested")
    add_test(NAME native.procedure_nested_reader COMMAND lgaed_procedure_tests
        "${procedure_examples}/nested" "${operation_qa}/procedure-nested-reader" --reader --only omite)
    set(procedure_projects "${procedure_examples}/projects")
    set(procedure_history "${CMAKE_SOURCE_DIR}/app/src/main/assets/content/es/programming/cpp_fundamentals/funciones_y_contratos")
    add_test(NAME native.procedure_projects COMMAND lgaed_procedure_tests
        "${procedure_projects}" "${operation_qa}/procedure-projects")
    add_test(NAME native.procedure_namespaces COMMAND lgaed_procedure_tests
        "${procedure_examples}/namespaces" "${operation_qa}/procedure-namespaces")
    add_test(NAME native.procedure_turns COMMAND lgaed_procedure_tests
        "${procedure_examples}/turns" "${operation_qa}/procedure-turns")
    add_test(NAME native.procedure_hybrid COMMAND lgaed_procedure_tests
        "${procedure_examples}/hybrid" "${operation_qa}/procedure-hybrid")
    add_test(NAME native.procedure_client COMMAND lgaed_procedure_tests
        "${procedure_examples}/client" "${operation_qa}/procedure-client")
    add_test(NAME native.procedure_client_project COMMAND lgaed_procedure_tests
        "${procedure_examples}/client_project" "${operation_qa}/procedure-client-project")
    add_test(NAME native.procedure_headers COMMAND lgaed_procedure_tests
        "${procedure_examples}/headers" "${operation_qa}/procedure-headers")
    add_test(NAME native.procedure_headers_reader COMMAND lgaed_procedure_tests
        "${procedure_examples}/headers" "${operation_qa}/procedure-headers-reader"
        --reader --only declaracion_en_otra_cabecera)
    add_test(NAME native.procedure_origins COMMAND lgaed_procedure_tests
        "${procedure_examples}/origins" "${operation_qa}/procedure-origins")
    add_test(NAME native.procedure_origins_reader COMMAND lgaed_procedure_tests
        "${procedure_examples}/origins" "${operation_qa}/procedure-origins-reader"
        --reader --only copia_equivalente)
    add_test(NAME native.procedure_identities COMMAND lgaed_procedure_tests
        "${procedure_examples}/identities" "${operation_qa}/procedure-identities")
    add_test(NAME native.procedure_flow COMMAND lgaed_procedure_tests
        "${procedure_examples}/flow" "${operation_qa}/procedure-flow")
    add_test(NAME native.procedure_project_reader COMMAND lgaed_procedure_tests
        "${procedure_projects}" "${operation_qa}/procedure-project-reader" --reader --only copia)
    add_test(NAME native.procedure_interfaces COMMAND lgaed_procedure_tests
        "${procedure_projects}" "${operation_qa}/procedure-interfaces"
        --manifest "${procedure_projects}/interfaces.json"
        --historical "${procedure_history}/lesson_interfaces_cabeceras_y_programas_con_varios_archivos.json")
    add_test(NAME native.procedure_construction COMMAND lgaed_procedure_tests
        "${procedure_projects}" "${operation_qa}/procedure-construction"
        --manifest "${procedure_projects}/construction.json"
        --historical "${procedure_history}/lesson_construir_un_proyecto_desde_su_interfaz.json")
    set_tests_properties(native.procedure_reuse native.procedure_nested native.procedure_nested_reader
        native.procedure_projects native.procedure_project_reader native.procedure_interfaces native.procedure_construction
        native.procedure_namespaces native.procedure_flow native.procedure_turns native.procedure_hybrid
        native.procedure_client native.procedure_client_project native.procedure_headers native.procedure_headers_reader
        native.procedure_identities native.procedure_origins native.procedure_origins_reader
        PROPERTIES RUN_SERIAL TRUE TIMEOUT 2400)
    set(operation_fixture "${operation_qa}/fixtures")
    add_test(NAME native.operation_sequence_authoring COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_operation_sequence.py")
    add_test(NAME native.operation_sequence_fixture COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/operation_sequence_fixture_source.py" "${operation_fixture}")
    set_tests_properties(native.operation_sequence_fixture PROPERTIES FIXTURES_SETUP operation_sequence_data)
    add_test(NAME native.operation_sequence COMMAND lgaed_operation_sequence_tests
        "${operation_fixture}" "${operation_qa}/matrix")
    add_test(NAME native.operation_sequence_reader COMMAND lgaed_operation_sequence_tests
        "${operation_fixture}" "${operation_qa}/reader" --reader)
    set_tests_properties(native.operation_sequence native.operation_sequence_reader PROPERTIES
        FIXTURES_REQUIRED operation_sequence_data RUN_SERIAL TRUE TIMEOUT 2400)
    set(flow_fixture "${operation_qa}/function-flow")
    add_test(NAME native.function_flow_authoring COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_function_flow.py")
    add_test(NAME native.function_flow_fixture COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/function_flow_fixture_source.py" "${flow_fixture}")
    set_tests_properties(native.function_flow_fixture PROPERTIES FIXTURES_SETUP function_flow_data)
    add_test(NAME native.function_flow COMMAND lgaed_operation_sequence_tests
        "${flow_fixture}" "${operation_qa}/flow-matrix" --flow)
    add_test(NAME native.function_flow_reader COMMAND lgaed_operation_sequence_tests
        "${flow_fixture}" "${operation_qa}/flow-reader" --flow --reader)
    set_tests_properties(native.function_flow native.function_flow_reader PROPERTIES
        FIXTURES_REQUIRED function_flow_data RUN_SERIAL TRUE TIMEOUT 2400)
    set(digit_fixture "${operation_qa}/digit-flow")
    add_test(NAME native.digit_flow_authoring COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_digit_flow.py")
    add_test(NAME native.digit_flow_fixture COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/digit_flow_fixture_source.py" "${digit_fixture}")
    set_tests_properties(native.digit_flow_fixture PROPERTIES FIXTURES_SETUP digit_flow_data)
    add_test(NAME native.digit_flow COMMAND lgaed_operation_sequence_tests
        "${digit_fixture}" "${operation_qa}/digit-matrix" --digits)
    add_test(NAME native.digit_flow_reader COMMAND lgaed_operation_sequence_tests
        "${digit_fixture}" "${operation_qa}/digit-reader" --digits --reader)
    set_tests_properties(native.digit_flow native.digit_flow_reader PROPERTIES
        FIXTURES_REQUIRED digit_flow_data RUN_SERIAL TRUE TIMEOUT 2400)
    set(level_fixture "${operation_qa}/level-flow")
    add_test(NAME native.level_flow_authoring COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_level_flow.py")
    add_test(NAME native.level_flow_fixture COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/scripts/curriculum/level_flow_fixture_source.py" "${level_fixture}")
    set_tests_properties(native.level_flow_fixture PROPERTIES FIXTURES_SETUP level_flow_data)
    add_test(NAME native.level_flow COMMAND lgaed_operation_sequence_tests
        "${level_fixture}" "${operation_qa}/level-matrix" --levels)
    add_test(NAME native.level_flow_reader COMMAND lgaed_operation_sequence_tests
        "${level_fixture}" "${operation_qa}/level-reader" --levels --reader)
    set_tests_properties(native.level_flow native.level_flow_reader PROPERTIES
        FIXTURES_REQUIRED level_flow_data RUN_SERIAL TRUE TIMEOUT 2400)
    set(_diagnostic_qa_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/edition-diagnostics")
    set(_diagnostic_authoring "${CMAKE_SOURCE_DIR}/scripts/curriculum/test_project_diagnostic_publication.py")
    add_test(NAME native.project_diagnostic_authoring COMMAND "${Python3_EXECUTABLE}" -B "${_diagnostic_authoring}")
    add_test(NAME native.project_diagnostic_fixtures COMMAND "${Python3_EXECUTABLE}" -B "${_diagnostic_authoring}"
        --fixtures "${_diagnostic_qa_dir}")
    set_tests_properties(native.project_diagnostic_fixtures PROPERTIES FIXTURES_SETUP edition_diagnostics)
    add_dependencies(lgaed_compile_diagnostic_view_tests lgaed_cpp_tool_host)
    add_test(NAME native.project_diagnostic_edition COMMAND lgaed_compile_diagnostic_view_tests
        --edition-projects "${_diagnostic_qa_dir}")
    set_tests_properties(native.project_diagnostic_edition PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE
        FIXTURES_REQUIRED edition_diagnostics)
    add_executable(lgaed_cpp_diagnostic_runner_tests native/platform/windows/cpp_diagnostic_runner_tests.cpp)
    target_link_libraries(lgaed_cpp_diagnostic_runner_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.cpp_diagnostic_runner COMMAND lgaed_cpp_diagnostic_runner_tests)
    set_tests_properties(native.cpp_diagnostic_runner PROPERTIES TIMEOUT 240)
    add_executable(lgaed_compiler_revision_view_tests native/presentation/windows/compiler_revision_view_tests.cpp)
    target_link_libraries(lgaed_compiler_revision_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.compiler_revision_view COMMAND lgaed_compiler_revision_view_tests)
    set_tests_properties(native.compiler_revision_view PROPERTIES TIMEOUT 120)
    add_test(NAME native.u11_late_compiler_revision_view COMMAND lgaed_compiler_revision_view_tests --u11-late)
    set_tests_properties(native.u11_late_compiler_revision_view PROPERTIES TIMEOUT 120)
    add_test(NAME native.u11_starter_compiler_revision_view COMMAND lgaed_compiler_revision_view_tests --u11-starter)
    set_tests_properties(native.u11_starter_compiler_revision_view PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(lgaed_cpp_fill_view_tests native/presentation/windows/cpp_fill_view_tests.cpp)
    target_link_libraries(lgaed_cpp_fill_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.cpp_fill_view COMMAND lgaed_cpp_fill_view_tests)
    set_tests_properties(native.cpp_fill_view PROPERTIES TIMEOUT 40)
    add_executable(lgaed_order_code_view_tests native/presentation/windows/order_code_view_tests.cpp
        native/presentation/windows/app.manifest)
    target_link_libraries(lgaed_order_code_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.order_code_view COMMAND lgaed_order_code_view_tests)
    set_tests_properties(native.order_code_view PROPERTIES TIMEOUT 40)
    add_test(NAME native.order_code_whitespace_view
        COMMAND lgaed_order_code_view_tests --whitespace)
    set_tests_properties(native.order_code_whitespace_view PROPERTIES TIMEOUT 60)
    add_dependencies(lgaed_lesson_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
    add_dependencies(lgaed_lesson_reader_tests lgaed_u11_assignment_editorial_fixtures)
    add_dependencies(lgaed_lesson_reader_tests lgaed_u11_session_editorial_fixtures)
    add_dependencies(lgaed_lesson_reader_tests lgaed_u12_append_hypothesis_fixtures)
    add_dependencies(lgaed_lesson_reader_tests lgaed_u12_composed_output_fixtures)
    add_dependencies(lgaed_lesson_reader_tests lgaed_u12_composed_output_current_fixtures)
    add_dependencies(lgaed_lesson_reader_tests lgaed_u12_composed_feedback_fixtures)
    add_test(NAME native.u12_composed_feedback_reader COMMAND lgaed_lesson_reader_tests --u12-composed-feedback
        "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/before.json" "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/after.json")
    set_tests_properties(native.u12_composed_feedback_reader PROPERTIES TIMEOUT 480 RUN_SERIAL TRUE)
    foreach(composed_question_phase RANGE 0 1)
        add_test(NAME native.u12_composed_question_reader_${composed_question_phase}
            COMMAND lgaed_lesson_reader_tests --u12-composed-question
                "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/before.json" "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/after.json"
                "${composed_question_phase}")
        set_tests_properties(native.u12_composed_question_reader_${composed_question_phase} PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    endforeach()
    foreach(composed_output_phase RANGE 0 2)
        add_test(NAME native.u12_composed_output_reader_${composed_output_phase}
            COMMAND lgaed_lesson_reader_tests --u12-composed-output
                "${LGAED_U12_COMPOSED_OUTPUT_DIR}/before.json" "${LGAED_U12_COMPOSED_OUTPUT_DIR}/after.json"
                "${composed_output_phase}")
        set_tests_properties(native.u12_composed_output_reader_${composed_output_phase} PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
        add_test(NAME native.u12_composed_output_current_reader_${composed_output_phase}
            COMMAND lgaed_lesson_reader_tests --u12-composed-output-current
                "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/before.json" "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/after.json"
                "${composed_output_phase}")
        set_tests_properties(native.u12_composed_output_current_reader_${composed_output_phase} PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    endforeach()
    include(cmake/U12PublishedReaderTests.cmake)
    lgaed_add_u12_published_reader_tests()
    foreach(hypothesis_reader_phase RANGE 0 1)
        add_test(NAME native.u12_append_hypothesis_reader_${hypothesis_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u12-append-hypothesis
                "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/after.json"
                "${hypothesis_reader_phase}")
        set_tests_properties(native.u12_append_hypothesis_reader_${hypothesis_reader_phase} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
        add_test(NAME native.u12_append_hypothesis_current_reader_${hypothesis_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u12-append-hypothesis-current
                "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/current-before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/current-after.json"
                "${hypothesis_reader_phase}")
        set_tests_properties(native.u12_append_hypothesis_current_reader_${hypothesis_reader_phase} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
        add_test(NAME native.u12_append_hypothesis_suffix_reader_${hypothesis_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u12-append-hypothesis-suffix
                "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/suffix-before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/suffix-after.json"
                "${hypothesis_reader_phase}")
        set_tests_properties(native.u12_append_hypothesis_suffix_reader_${hypothesis_reader_phase} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
        add_test(NAME native.u12_append_hypothesis_final_reader_${hypothesis_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u12-append-hypothesis-final
                "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/final-before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/final-after.json"
                "${hypothesis_reader_phase}")
        set_tests_properties(native.u12_append_hypothesis_final_reader_${hypothesis_reader_phase} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME native.u12_file_roundtrip_reader COMMAND lgaed_lesson_reader_tests --u12-file-roundtrip-reader)
    set_tests_properties(native.u12_file_roundtrip_reader PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.u12_file_append_reader COMMAND lgaed_lesson_reader_tests --u12-file-append-reader)
    set_tests_properties(native.u12_file_append_reader PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.u12_file_repairs_reader COMMAND lgaed_lesson_reader_tests --u12-file-repairs-reader)
    set_tests_properties(native.u12_file_repairs_reader PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    foreach(file_format_page RANGE 0 2)
        add_test(NAME native.u12_file_format_reader_${file_format_page}
            COMMAND lgaed_lesson_reader_tests --u12-file-format-reader ${file_format_page})
        set_tests_properties(native.u12_file_format_reader_${file_format_page} PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)
    endforeach()
    foreach(session_reader_phase RANGE 0 1)
        add_test(NAME native.u11_session_literal_reader_${session_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u11-literal-spacing-revision
                "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-before.json"
                "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-after.json" ${session_reader_phase})
        set_tests_properties(native.u11_session_literal_reader_${session_reader_phase} PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
        add_test(NAME native.u11_session_literal_current_reader_${session_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u11-literal-spacing-revision
                "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-current-before.json"
                "${LGAED_U11_SESSION_EDITORIAL_DIR}/session-current-after.json" ${session_reader_phase})
        set_tests_properties(native.u11_session_literal_current_reader_${session_reader_phase} PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    endforeach()
    foreach(assignment_reader_phase RANGE 0 1)
        add_test(NAME native.u11_assignment_editorial_reader_${assignment_reader_phase}
            COMMAND lgaed_lesson_reader_tests --u11-assignment-revision
                "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/assignment-before.json"
                "${LGAED_U11_ASSIGNMENT_EDITORIAL_DIR}/assignment-after.json" ${assignment_reader_phase})
        set_tests_properties(native.u11_assignment_editorial_reader_${assignment_reader_phase} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    endforeach()
    include(cmake/U11EditorialReaderTests.cmake)
    lgaed_add_u11_editorial_reader_tests()
    add_test(NAME native.curricular_color_reader COMMAND lgaed_lesson_reader_tests --curricular-colors)
    set_tests_properties(native.curricular_color_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_executable(lgaed_current_reference_reader_tests native/presentation/windows/current_reference_reader_tests.cpp)
    target_link_libraries(lgaed_current_reference_reader_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_current_reference_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
    add_test(NAME native.current_reference_reader COMMAND lgaed_current_reference_reader_tests)
    set_tests_properties(native.current_reference_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_executable(lgaed_equality_count_reader_tests native/presentation/windows/equality_count_reader_tests.cpp)
    target_link_libraries(lgaed_equality_count_reader_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_equality_count_reader_tests lgaed_narration_runtime lgaed_cpp_tool_host)
    add_test(NAME native.equality_count_reader COMMAND lgaed_equality_count_reader_tests)
    set_tests_properties(native.equality_count_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    foreach(inline_case RANGE 1 9)
        add_test(NAME native.current_inline_feedback_${inline_case}
            COMMAND lgaed_lesson_reader_tests --current-inline-feedback ${inline_case})
        set_tests_properties(native.current_inline_feedback_${inline_case} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    endforeach()
    include(cmake/ConceptDiagramTests.cmake)
    lgaed_add_concept_diagram_tests()
    add_test(NAME native.lesson_reader COMMAND lgaed_lesson_reader_tests)
    add_test(NAME native.reader_page_synthesis_order COMMAND lgaed_lesson_reader_tests --synthesis-order)
    add_test(NAME native.reader_vector_steps COMMAND lgaed_lesson_reader_tests --vector-steps)
    set_tests_properties(native.reader_vector_steps PROPERTIES TIMEOUT 650 RUN_SERIAL TRUE LABELS "real_audio;reader_revision")
    add_test(NAME native.reader_recharge_final_transition COMMAND lgaed_lesson_reader_tests --recharge-final-transition)
    set_tests_properties(native.reader_recharge_final_transition PROPERTIES TIMEOUT 480 RUN_SERIAL TRUE LABELS "real_audio;reader_revision")
    add_test(NAME native.reader_published_cold_play COMMAND lgaed_lesson_reader_tests --published-cold-play 3)
    set_tests_properties(native.reader_published_cold_play
        PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE LABELS "real_audio;streaming")
    set_tests_properties(native.reader_page_synthesis_order
        PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE LABELS "real_audio;page_revision")
    foreach(_rate IN ITEMS 1 2 3)
        add_test(NAME native.reader_saldo_feedback_${_rate}x COMMAND lgaed_lesson_reader_tests --saldo-feedback ${_rate})
        add_test(NAME native.reader_saldo_published_${_rate}x COMMAND lgaed_lesson_reader_tests --saldo-published ${_rate})
        set_tests_properties(native.reader_saldo_feedback_${_rate}x native.reader_saldo_published_${_rate}x
            PROPERTIES TIMEOUT 1800 RUN_SERIAL TRUE LABELS "real_audio;reader_revision")
    endforeach()
    add_test(NAME native.reader_saldo_published_live_3x
        COMMAND lgaed_lesson_reader_tests --saldo-published-live 3 em_santa)
    set_tests_properties(native.reader_saldo_published_live_3x
        PROPERTIES TIMEOUT 1800 RUN_SERIAL TRUE LABELS "real_audio;streaming;reader_revision")
    add_test(NAME native.reader_manual_forward_latest_feedback
        COMMAND lgaed_lesson_reader_tests --manual-forward-latest-feedback)
    set_tests_properties(native.reader_manual_forward_latest_feedback
        PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE LABELS "real_audio;reader_revision")
    # Includes full real playback for the added prerequisite/bookmark cases.
    # Its foreground-focus scenario also owns the desktop during this test.
    set_tests_properties(native.lesson_reader PROPERTIES TIMEOUT 480 RUN_SERIAL TRUE)
    add_test(NAME native.reader_state_compatibility COMMAND lgaed_lesson_reader_tests --state-compatibility)
    set_tests_properties(native.reader_state_compatibility PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.reader_missing_recording COMMAND lgaed_lesson_reader_tests --missing-recording)
    set_tests_properties(native.reader_missing_recording PROPERTIES TIMEOUT 90)
    add_test(NAME native.reader_changed_recording COMMAND lgaed_lesson_reader_tests --changed-recording)
    set_tests_properties(native.reader_changed_recording PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME native.narration_speed_shortcuts COMMAND lgaed_lesson_reader_tests --rates)
    set_tests_properties(native.narration_speed_shortcuts PROPERTIES TIMEOUT 90)
    add_test(NAME native.narration_reader_suspend COMMAND lgaed_lesson_reader_tests --suspend "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(native.narration_reader_suspend PROPERTIES TIMEOUT 90)
    add_test(NAME native.narration_seek_shortcuts COMMAND lgaed_lesson_reader_tests --seek-keys)
    set_tests_properties(native.narration_seek_shortcuts PROPERTIES TIMEOUT 90)
    add_test(NAME native.compiler_reader_focus COMMAND lgaed_lesson_reader_tests --compiler-focus)
    set_tests_properties(native.compiler_reader_focus PROPERTIES TIMEOUT 90)
    add_test(NAME native.required_compiler_reader COMMAND lgaed_lesson_reader_tests --required-compiler)
    set_tests_properties(native.required_compiler_reader PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE)
    lgaed_add_archived_required_compiler_reader_test()
    add_test(NAME native.cpp_numeric_reader COMMAND lgaed_lesson_reader_tests --cpp-numeric-context)
    set_tests_properties(native.cpp_numeric_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.cpp_parenthesis_reader COMMAND lgaed_lesson_reader_tests --cpp-parenthesis-context)
    set_tests_properties(native.cpp_parenthesis_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.u11_domain_revision_reader COMMAND lgaed_lesson_reader_tests --u11-domain-revision)
    add_test(NAME native.u11_domain_race_reader COMMAND lgaed_lesson_reader_tests --u11-domain-race)
    add_test(NAME native.u11_consult_revision_reader COMMAND lgaed_lesson_reader_tests --u11-consult-revision)
    set_tests_properties(native.u11_consult_revision_reader PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
    set_tests_properties(native.u11_domain_revision_reader native.u11_domain_race_reader PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    include(cmake/NarrationPlayerTests.cmake)
    lgaed_add_narration_player_tests("${CMAKE_SOURCE_DIR}/out/qa/narration-playback-rate")
    add_test(NAME native.dependent_puzzle_reader COMMAND lgaed_lesson_reader_tests --dependent-puzzles)
    set_tests_properties(native.dependent_puzzle_reader PROPERTIES TIMEOUT 150)
    add_test(NAME native.integrated_u1_reader COMMAND lgaed_lesson_reader_tests --integrated-u1)
    set_tests_properties(native.integrated_u1_reader PROPERTIES TIMEOUT 150)
    add_test(NAME native.integrated_order_reader COMMAND lgaed_lesson_reader_tests --integrated-order)
    set_tests_properties(native.integrated_order_reader PROPERTIES TIMEOUT 180)
    add_test(NAME native.reader_escape_resume COMMAND lgaed_lesson_reader_tests --escape-resume)
    set_tests_properties(native.reader_escape_resume PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.reader_reordered_cards COMMAND lgaed_lesson_reader_tests --reordered-cards)
    set_tests_properties(native.reader_reordered_cards PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.integrated_matching_reader COMMAND lgaed_lesson_reader_tests --integrated-matching)
    set_tests_properties(native.integrated_matching_reader PROPERTIES TIMEOUT 180)
    add_executable(lgaed_curricular_fraction_view_tests native/presentation/windows/curricular_fraction_view_tests.cpp)
    target_link_libraries(lgaed_curricular_fraction_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_curricular_fraction_view_tests lgaed_narration_runtime)
    add_test(NAME native.curricular_fraction COMMAND lgaed_curricular_fraction_view_tests)
    set_tests_properties(native.curricular_fraction PROPERTIES TIMEOUT 120)
    add_test(NAME native.math_fraction_worker COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_math_bridge.py"
        WindowsMathBridgeTest.test_11_original_auto_typesetting_preserves_utf16_source_and_operators
        WindowsMathBridgeTest.test_12_current_curricular_fractions_keep_complete_utf16_units
        WindowsMathBridgeTest.test_13_windows_fraction_repair_preserves_protected_sources
        WindowsMathBridgeTest.test_14_fraction_repair_keeps_binary_minus_outside_and_unary_minus_inside)
    set_tests_properties(native.math_fraction_worker PROPERTIES TIMEOUT 30)
    add_executable(lgaed_math_puzzle_view_tests native/presentation/windows/math_puzzle_view_tests.cpp)
    target_link_libraries(lgaed_math_puzzle_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_math_puzzle_view_tests lgaed_narration_runtime)
    add_executable(lgaed_math_rigid_angle_view_tests native/presentation/windows/math_rigid_angle_view_tests.cpp)
    target_link_libraries(lgaed_math_rigid_angle_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_math_rigid_angle_view_tests lgaed_narration_runtime)
    add_test(NAME native.math_rigid_angle_view COMMAND lgaed_math_rigid_angle_view_tests)
    set_tests_properties(native.math_rigid_angle_view PROPERTIES TIMEOUT 120)
    add_executable(lgaed_math_narration_plan_tests native/presentation/windows/math_narration_plan_tests.cpp)
    target_link_libraries(lgaed_math_narration_plan_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_math_narration_plan_tests lgaed_narration_runtime)
    add_test(NAME native.math_narration_plan COMMAND lgaed_math_narration_plan_tests)
    set_tests_properties(native.math_narration_plan PROPERTIES TIMEOUT 120)
    add_test(NAME native.math_numeric_table COMMAND lgaed_math_puzzle_view_tests --numeric-table)
    add_test(NAME native.math_matching_review COMMAND lgaed_math_puzzle_view_tests --matching-review)
    set_tests_properties(native.math_matching_review PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME native.math_puzzle_view COMMAND lgaed_math_puzzle_view_tests)
    add_test(NAME native.math_internal_viewport COMMAND lgaed_math_puzzle_view_tests --internal-viewport)
    set_tests_properties(native.math_internal_viewport PROPERTIES TIMEOUT 120)
    set_tests_properties(native.math_puzzle_view PROPERTIES TIMEOUT 180)
    add_test(NAME native.math_technical_locale COMMAND lgaed_math_puzzle_view_tests --locale-technical)
    set_tests_properties(native.math_technical_locale PROPERTIES TIMEOUT 45)
    add_executable(lgaed_segment_transport_view_tests native/presentation/windows/segment_transport_view_tests.cpp)
    target_link_libraries(lgaed_segment_transport_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_segment_transport_view_tests lgaed_narration_runtime)
    add_test(NAME native.segment_transport_view COMMAND lgaed_segment_transport_view_tests)
    set_tests_properties(native.segment_transport_view PROPERTIES TIMEOUT 120)
    add_test(NAME native.segment_transport_worker COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_segment_transport.py")
    set_tests_properties(native.segment_transport_worker PROPERTIES TIMEOUT 60)
    add_executable(lgaed_math_expression_editor_tests native/presentation/windows/math_expression_editor_tests.cpp)
    target_link_libraries(lgaed_math_expression_editor_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_math_expression_editor_tests lgaed_narration_runtime)
    add_test(NAME native.math_expression_editor COMMAND lgaed_math_expression_editor_tests)
    set_tests_properties(native.math_expression_editor PROPERTIES TIMEOUT 90)
    include(cmake/NarrationWorkerTests.cmake)
    lgaed_add_narration_worker_tests()
    add_test(NAME native.narration_page_revision COMMAND lgaed_narration_worker_tests
        --page-revision "C:/LGAED-QA/narration-page-revision-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.narration_page_revision PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE LABELS "real_audio;page_revision")
    add_test(NAME native.narration_finite_page COMMAND lgaed_narration_worker_tests
        --finite-page "C:/LGAED-QA/narration-finite-page-${LGAED_DEFAULT_PROFILE}")
    set_tests_properties(native.narration_finite_page PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE LABELS "real_audio;page_revision")
    add_test(NAME native.windows_symbol_speech COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_windows_symbol_speech.py")
    set_tests_properties(native.windows_symbol_speech PROPERTIES TIMEOUT 180)
    add_test(NAME native.spanish_prose_boundaries COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_spanish_prose_boundaries.py")
    set_tests_properties(native.spanish_prose_boundaries PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.spanish_prose_g2p COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_spanish_prose_g2p.py")
    set_tests_properties(native.spanish_prose_g2p PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.semantic_source_envelopes COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_semantic_source_envelopes.py")
    set_tests_properties(native.semantic_source_envelopes PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.cpp_numeric_context COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_cpp_numeric_context.py")
    set_tests_properties(native.cpp_numeric_context PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.cpp_parenthesis_context COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/native/narration/worker/test_cpp_parenthesis_context.py")
    set_tests_properties(native.cpp_parenthesis_context PROPERTIES TIMEOUT 360 RUN_SERIAL TRUE)
    add_test(NAME native.math_editor_worker COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/native/narration/worker/test_math_editor.py")
    add_test(NAME native.math_calculator_task COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/native/narration/worker/test_calculator_task.py")
    add_test(NAME native.worker_dependencies COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/native/narration/worker" -p test_worker_dependencies.py)
    add_executable(lgaed_system_speech_tests native/platform/windows/system_speech_tests.cpp)
    target_link_libraries(lgaed_system_speech_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.system_speech COMMAND lgaed_system_speech_tests "${CMAKE_SOURCE_DIR}/out/qa/system-speech")
    set_tests_properties(native.system_speech PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
    add_executable(lgaed_reading_shade_tests native/presentation/windows/reading_shade_tests.cpp)
    target_link_libraries(lgaed_reading_shade_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.reading_shade COMMAND lgaed_reading_shade_tests)
    set_tests_properties(native.reading_shade PROPERTIES TIMEOUT 30)
    add_executable(lgaed_calculator_tests native/core/scientific_calculator_tests.cpp)
    target_link_libraries(lgaed_calculator_tests PRIVATE lgaed_core)
    add_test(NAME native.calculator COMMAND lgaed_calculator_tests)
    add_executable(lgaed_tools_view_tests native/presentation/windows/tools_view_tests.cpp)
    target_link_libraries(lgaed_tools_view_tests PRIVATE lgaed_presentation_windows)
    add_executable(lgaed_graphics_view_tests native/presentation/windows/graphics_view_tests.cpp)
    target_link_libraries(lgaed_graphics_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.graphics_view COMMAND lgaed_graphics_view_tests)
    set_tests_properties(native.graphics_view PROPERTIES TIMEOUT 60)
    add_executable(lgaed_smo_tests native/core/smo_tests.cpp)
    target_link_libraries(lgaed_smo_tests PRIVATE lgaed_core)
    add_test(NAME native.smo COMMAND lgaed_smo_tests)
    add_executable(lgaed_smo_native_tests native/core/smo_native_tests.cpp)
    target_link_libraries(lgaed_smo_native_tests PRIVATE lgaed_core)
    add_test(NAME native.smo_native_compiler COMMAND lgaed_smo_native_tests)
    set_tests_properties(native.smo_native_compiler PROPERTIES TIMEOUT 30)
    add_test(NAME native.smo_compiler_cli COMMAND lgaed_smo_compile "${CMAKE_SOURCE_DIR}/native/smo_native_integer.smo")
    add_test(NAME native.smo_compiler_graphics_cli COMMAND lgaed_smo_compile "${CMAKE_SOURCE_DIR}/native/smo_triangle.smo" --profile graphics)
    set_tests_properties(native.smo_compiler_cli PROPERTIES TIMEOUT 30)
    set_tests_properties(native.smo_compiler_graphics_cli PROPERTIES TIMEOUT 30)
    add_executable(lgaed_smo_native_gpu_tests native/presentation/windows/smo_native_gpu_tests.cpp)
    target_link_libraries(lgaed_smo_native_gpu_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_native_gpu COMMAND lgaed_smo_native_gpu_tests)
    set_tests_properties(native.smo_native_gpu PROPERTIES TIMEOUT 90)
    add_executable(lgaed_smo_native_real_tests native/core/smo_native_real_tests.cpp)
    target_link_libraries(lgaed_smo_native_real_tests PRIVATE lgaed_core)
    add_test(NAME native.smo_native_real COMMAND lgaed_smo_native_real_tests)
    set_tests_properties(native.smo_native_real PROPERTIES TIMEOUT 30)
    add_executable(lgaed_smo_native_real_gpu_tests native/presentation/windows/smo_native_real_gpu_tests.cpp)
    target_link_libraries(lgaed_smo_native_real_gpu_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_native_real_gpu COMMAND lgaed_smo_native_real_gpu_tests)
    set_tests_properties(native.smo_native_real_gpu PROPERTIES TIMEOUT 120)
    add_executable(lgaed_smo_native_radix_tests native/presentation/windows/smo_native_radix_tests.cpp)
    target_link_libraries(lgaed_smo_native_radix_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_native_radix COMMAND lgaed_smo_native_radix_tests)
    set_tests_properties(native.smo_native_radix PROPERTIES TIMEOUT 90)
    add_executable(lgaed_smo_native_performance_tests native/presentation/windows/smo_native_performance_tests.cpp)
    target_link_libraries(lgaed_smo_native_performance_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_native_performance COMMAND lgaed_smo_native_performance_tests)
    set_tests_properties(native.smo_native_performance PROPERTIES TIMEOUT 90)
    add_executable(lgaed_smo_native_render_performance_tests EXCLUDE_FROM_ALL native/presentation/windows/smo_native_render_performance_tests.cpp)
    target_link_libraries(lgaed_smo_native_render_performance_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_smo_native_render_performance_tests smo_native_render_dxbc_reference)
    if(TARGET smo_native_render_spirv_reference)
        add_dependencies(lgaed_smo_native_render_performance_tests smo_native_render_spirv_reference)
    endif()
    add_executable(lgaed_smo_f12_render_performance_tests EXCLUDE_FROM_ALL native/presentation/windows/smo_f12_render_performance_tests.cpp)
    target_link_libraries(lgaed_smo_f12_render_performance_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_smo_f12_render_performance_tests smo_program_render_dxbc_reference)
    if(TARGET smo_program_render_spirv_reference)
        add_dependencies(lgaed_smo_f12_render_performance_tests smo_program_render_spirv_reference)
    endif()
    if(LGAED_BUILD_SMO_RENDER_REFERENCE_TESTS)
        set_target_properties(lgaed_smo_native_render_performance_tests lgaed_smo_f12_render_performance_tests
            PROPERTIES EXCLUDE_FROM_ALL FALSE)
        add_test(NAME native.smo_native_render_performance COMMAND lgaed_smo_native_render_performance_tests)
        add_test(NAME native.smo_f12_render_performance COMMAND lgaed_smo_f12_render_performance_tests)
        set_tests_properties(native.smo_native_render_performance native.smo_f12_render_performance PROPERTIES TIMEOUT 90)
    endif()
    add_custom_target(lgaed_smo_performance_tests DEPENDS
        lgaed_smo_native_performance_tests lgaed_smo_native_render_performance_tests lgaed_smo_f12_render_performance_tests lgaed_smo_native_radix_tests)
    add_executable(lgaed_smo_view_tests native/presentation/windows/smo_view_tests.cpp)
    target_link_libraries(lgaed_smo_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_internal_info COMMAND lgaed_smo_view_tests --internal-info)
    set_tests_properties(native.smo_internal_info PROPERTIES TIMEOUT 60)
    add_test(NAME native.smo_triangle COMMAND lgaed_smo_view_tests triangle)
    add_test(NAME native.smo_cube COMMAND lgaed_smo_view_tests cube)
    add_test(NAME native.smo_triangle_f12 COMMAND lgaed_smo_view_tests triangle f12)
    add_test(NAME native.smo_cube_f12 COMMAND lgaed_smo_view_tests cube f12)
    set_tests_properties(native.smo native.smo_triangle native.smo_cube PROPERTIES TIMEOUT 60)
    set_tests_properties(native.smo_triangle_f12 native.smo_cube_f12 PROPERTIES TIMEOUT 60)
    add_executable(lgaed_smo_benchmark_tests native/presentation/windows/smo_benchmark_tests.cpp)
    target_link_libraries(lgaed_smo_benchmark_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_benchmark COMMAND lgaed_smo_benchmark_tests)
    set_tests_properties(native.smo_benchmark PROPERTIES TIMEOUT 120)
    add_executable(lgaed_smo_sustained_tests native/presentation/windows/smo_sustained_tests.cpp)
    target_link_libraries(lgaed_smo_sustained_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_sustained COMMAND lgaed_smo_sustained_tests)
    set_tests_properties(native.smo_sustained PROPERTIES TIMEOUT 60)
    add_executable(lgaed_smo_rule_gpu_tests native/presentation/windows/smo_rule_gpu_tests.cpp)
    target_link_libraries(lgaed_smo_rule_gpu_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_rules_gpu COMMAND lgaed_smo_rule_gpu_tests)
    set_tests_properties(native.smo_rules_gpu PROPERTIES TIMEOUT 60)
    add_executable(lgaed_smo_rule_laws_tests native/core/smo_rule_laws_tests.cpp)
    target_link_libraries(lgaed_smo_rule_laws_tests PRIVATE lgaed_smo_arithmetic)
    add_test(NAME native.smo_rule_laws COMMAND lgaed_smo_rule_laws_tests)
    set_tests_properties(native.smo_rule_laws PROPERTIES TIMEOUT 30)
    add_executable(lgaed_smo_power_laws_tests native/core/smo_power_laws_tests.cpp)
    target_link_libraries(lgaed_smo_power_laws_tests PRIVATE lgaed_smo_arithmetic)
    add_test(NAME native.smo_power_laws COMMAND lgaed_smo_power_laws_tests)
    set_tests_properties(native.smo_power_laws PROPERTIES TIMEOUT 30)
    # Research kernels are explicit QA targets, never extra application startup
    # work. Enable this option only to include their brief WARP checks in CTest.
    option(LGAED_BUILD_SMO_EXPLORATION_TESTS "Include isolated SMO exploration GPU tests in the normal build/CTest" OFF)
    add_executable(lgaed_smo_scale12_experiment_tests EXCLUDE_FROM_ALL
        native/presentation/windows/smo_scale12_experiment.cpp
        native/presentation/windows/smo_scale12_experiment_tests.cpp)
    target_link_libraries(lgaed_smo_scale12_experiment_tests PRIVATE lgaed_presentation_windows)
    lgaed_compile_smo_hlsl_family(lgaed_smo_scale12_experiment_tests smo_scale12 SMO_SCALE12_STAGE scale12_stage 4 LGAED_SMO_SCALE12_HLSL_SHADER_ROOT
        SHARED_CS50 smo_float12.inc smo_scale12_experiment.inc)
    add_executable(lgaed_smo_rule_application_tests EXCLUDE_FROM_ALL
        native/presentation/windows/smo_rule_application_tests.cpp)
    target_link_libraries(lgaed_smo_rule_application_tests PRIVATE lgaed_presentation_windows)
    lgaed_compile_smo_hlsl_family(lgaed_smo_rule_application_tests smo_rule_application APP_MODE application_mode 3 LGAED_SMO_APPLICATION_HLSL_SHADER_ROOT
        SHARED_CS50 smo_arithmetic.inc smo_rule_application.inc)
    get_target_property(_lgaed_experiment_glslc lgaed_presentation_windows LGAED_SMO_GLSLC)
    if(_lgaed_experiment_glslc)
        target_compile_definitions(lgaed_smo_scale12_experiment_tests PRIVATE LGAED_HAS_VULKAN=1)
        target_compile_definitions(lgaed_smo_rule_application_tests PRIVATE LGAED_HAS_VULKAN=1)
        lgaed_compile_smo_family(lgaed_smo_scale12_experiment_tests "${_lgaed_experiment_glslc}" smo_scale12 SMO_SCALE12_STAGE scale12_stage 4 LGAED_SMO_SCALE12_SHADER_ROOT
            smo_float12.inc smo_scale12_experiment.inc)
        lgaed_compile_smo_family(lgaed_smo_rule_application_tests "${_lgaed_experiment_glslc}" smo_rule_application APP_MODE application_mode 3 LGAED_SMO_APPLICATION_SHADER_ROOT
            smo_arithmetic.inc smo_rule_application.inc)
    endif()
    add_custom_target(lgaed_smo_exploration_tests DEPENDS lgaed_smo_rule_laws_tests lgaed_smo_power_laws_tests
        lgaed_smo_scale12_experiment_tests lgaed_smo_rule_application_tests)
    if(LGAED_BUILD_SMO_EXPLORATION_TESTS)
        set_target_properties(lgaed_smo_scale12_experiment_tests lgaed_smo_rule_application_tests PROPERTIES EXCLUDE_FROM_ALL FALSE)
        add_test(NAME native.smo_scale12_experiment COMMAND lgaed_smo_scale12_experiment_tests)
        add_test(NAME native.smo_rule_applications COMMAND lgaed_smo_rule_application_tests)
        set_tests_properties(native.smo_scale12_experiment native.smo_rule_applications PROPERTIES TIMEOUT 90)
    endif()
    add_executable(lgaed_smo_duodecimal_tests native/presentation/windows/smo_duodecimal_gpu_tests.cpp)
    target_link_libraries(lgaed_smo_duodecimal_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_duodecimal COMMAND lgaed_smo_duodecimal_tests)
    set_tests_properties(native.smo_duodecimal PROPERTIES TIMEOUT 60)
    add_executable(lgaed_smo_float12_cpu_tests native/presentation/windows/smo_float12_cpu_tests.cpp)
    target_link_libraries(lgaed_smo_float12_cpu_tests PRIVATE lgaed_smo_arithmetic)
    add_test(NAME native.smo_float12_cpu COMMAND lgaed_smo_float12_cpu_tests)
    set_tests_properties(native.smo_float12_cpu PROPERTIES TIMEOUT 30)
    add_test(NAME native.smo_float12_gpu COMMAND lgaed_smo_duodecimal_tests float12)
    add_executable(lgaed_smo_program_gpu_tests native/presentation/windows/smo_program_gpu_tests.cpp)
    target_link_libraries(lgaed_smo_program_gpu_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_program_gpu COMMAND lgaed_smo_program_gpu_tests)
    set_tests_properties(native.smo_program_gpu PROPERTIES TIMEOUT 120)
    add_executable(lgaed_smo_radix_ablation_tests native/presentation/windows/smo_radix_ablation_tests.cpp)
    target_link_libraries(lgaed_smo_radix_ablation_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.smo_radix_ablation COMMAND lgaed_smo_radix_ablation_tests)
    set_tests_properties(native.smo_radix_ablation PROPERTIES TIMEOUT 90)
    set_tests_properties(native.smo_float12_gpu PROPERTIES TIMEOUT 60)
    add_dependencies(lgaed_tools_view_tests lgaed_narration_runtime)
    add_test(NAME native.tools_view COMMAND lgaed_tools_view_tests)
    add_test(NAME native.calculator_internal_window COMMAND lgaed_tools_view_tests --calculator-window)
    set_tests_properties(native.calculator_internal_window PROPERTIES TIMEOUT 120)
    set_tests_properties(native.tools_view PROPERTIES TIMEOUT 90)
    lgaed_add_catalog_test()
    lgaed_add_course_edition_tests()
    # The standard Windows desktop preset uses the same narrow QA target as
    # ReaderBuild; it must not compile the entire UI or launch the student app.
    add_custom_target(lgaed_curriculum_edition_qa
        DEPENDS lgaed_course_edition_tests lgaed_optional_prose_format_tests)
    add_executable(lgaed_catalog_view_tests native/presentation/windows/catalog_view_tests.cpp)
    target_link_libraries(lgaed_catalog_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.catalog_view COMMAND lgaed_catalog_view_tests)
    # Traverses complete catalogues/progress in three languages and a live
    # lesson; allow headroom alongside the Debug playback/math integrations.
    set_tests_properties(native.catalog_view PROPERTIES TIMEOUT 90)
    add_executable(lgaed_narration_state_tests native/core/narration_state_tests.cpp)
    target_link_libraries(lgaed_narration_state_tests PRIVATE lgaed_core)
    add_test(NAME native.narration_state COMMAND lgaed_narration_state_tests)
    add_executable(lgaed_profile_tests native/core/profile_tests.cpp)
    target_link_libraries(lgaed_profile_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.profile COMMAND lgaed_profile_tests)
    add_executable(lgaed_profile_migration_tests native/platform/windows/profile_migration_tests.cpp)
    target_link_libraries(lgaed_profile_migration_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.profile_migration COMMAND lgaed_profile_migration_tests "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(native.profile_migration PROPERTIES TIMEOUT 45)
    add_executable(lgaed_profile_session_tests native/platform/windows/profile_session_tests.cpp)
    target_link_libraries(lgaed_profile_session_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.profile_session COMMAND lgaed_profile_session_tests "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(native.profile_session PROPERTIES TIMEOUT 30)
    add_test(NAME native.window_smoke
        COMMAND LearnGameAndEngineDev --profile "${LGAED_DEFAULT_PROFILE}"
        --qa-instance "ctest-${CMAKE_BUILD_TYPE}" --smoke-test)
    set_tests_properties(native.window_smoke PROPERTIES TIMEOUT 20)
    add_executable(lgaed_lesson_tests native/core/lesson_tests.cpp)
    target_link_libraries(lgaed_lesson_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_lesson_tests lgaed_compiler_contract_fixtures)
    add_dependencies(lgaed_lesson_tests lgaed_u11_session_editorial_fixtures)
    add_dependencies(lgaed_lesson_tests lgaed_u12_append_hypothesis_fixtures)
    add_dependencies(lgaed_lesson_tests lgaed_u12_composed_output_fixtures)
    add_dependencies(lgaed_lesson_tests lgaed_u12_composed_output_current_fixtures)
    add_dependencies(lgaed_lesson_tests lgaed_u12_composed_feedback_fixtures)
    add_test(NAME native.u1_editor_contracts COMMAND lgaed_lesson_tests --u1-editor-contracts)
    set_tests_properties(native.u1_editor_contracts PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME native.u12_composed_feedback_contract COMMAND lgaed_lesson_tests --u12-composed-feedback
        "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/before.json" "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/after.json")
    set_tests_properties(native.u12_composed_feedback_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.u12_composed_output_contract COMMAND lgaed_lesson_tests --u12-composed-output
        "${LGAED_U12_COMPOSED_OUTPUT_DIR}/before.json" "${LGAED_U12_COMPOSED_OUTPUT_DIR}/after.json")
    set_tests_properties(native.u12_composed_output_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.u12_composed_output_current_contract COMMAND lgaed_lesson_tests --u12-composed-output-current
        "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/before.json" "${LGAED_U12_COMPOSED_OUTPUT_CURRENT_DIR}/after.json")
    set_tests_properties(native.u12_composed_output_current_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.u12_append_hypothesis_contract COMMAND lgaed_lesson_tests --u12-append-hypothesis
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/after.json")
    set_tests_properties(native.u12_append_hypothesis_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.u12_append_hypothesis_current_contract COMMAND lgaed_lesson_tests --u12-append-hypothesis-current
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/current-before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/current-after.json")
    set_tests_properties(native.u12_append_hypothesis_current_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.u12_append_hypothesis_suffix_contract COMMAND lgaed_lesson_tests --u12-append-hypothesis-suffix
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/suffix-before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/suffix-after.json")
    set_tests_properties(native.u12_append_hypothesis_suffix_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.u12_append_hypothesis_final_contract COMMAND lgaed_lesson_tests --u12-append-hypothesis-final
        "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/final-before.json" "${LGAED_U12_APPEND_HYPOTHESIS_DIR}/final-after.json")
    set_tests_properties(native.u12_append_hypothesis_final_contract PROPERTIES TIMEOUT 60)
    add_test(NAME native.lesson_contract COMMAND lgaed_lesson_tests)
    if(NOT TARGET lgaed_cpp_runner_tests)
        add_executable(lgaed_cpp_runner_tests native/platform/windows/cpp_runner_tests.cpp)
        target_link_libraries(lgaed_cpp_runner_tests PRIVATE lgaed_platform_windows lgaed_host_options)
    endif()
    add_test(NAME native.cpp_runner COMMAND lgaed_cpp_runner_tests)
    set_tests_properties(native.cpp_runner PROPERTIES TIMEOUT 180)
    add_executable(lgaed_cpp_project_tests native/core/cpp_project_tests.cpp)
    target_link_libraries(lgaed_cpp_project_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.cpp_project COMMAND lgaed_cpp_project_tests)
    set_tests_properties(native.cpp_project PROPERTIES TIMEOUT 30)
    add_executable(lgaed_cpp_cmake_runner_tests native/platform/windows/cpp_cmake_runner_tests.cpp)
    target_link_libraries(lgaed_cpp_cmake_runner_tests PRIVATE lgaed_platform_windows)
    # The full native test uses the same large, independent CMake QA program.
    if(MSVC)
        target_link_options(lgaed_cpp_cmake_runner_tests PRIVATE "/STACK:8388608")
    endif()
    add_test(NAME native.cpp_cmake_runner COMMAND lgaed_cpp_cmake_runner_tests)
    set_tests_properties(native.cpp_cmake_runner PROPERTIES TIMEOUT 180)
    add_executable(lgaed_cpp_project_history_tests native/platform/windows/cpp_project_history_tests.cpp)
    target_link_libraries(lgaed_cpp_project_history_tests PRIVATE lgaed_platform_windows)
    add_test(NAME native.cpp_project_history COMMAND lgaed_cpp_project_history_tests "${CMAKE_SOURCE_DIR}/out/qa/cpp-project-history")
    set_tests_properties(native.cpp_project_history PROPERTIES TIMEOUT 40)
    add_executable(lgaed_cpp_project_view_tests native/presentation/windows/cpp_project_view_tests.cpp)
    target_link_libraries(lgaed_cpp_project_view_tests PRIVATE lgaed_presentation_windows)
    lgaed_add_selective_recovery_tests()
    add_executable(lgaed_cmake_curricular_targets_tests native/presentation/windows/cmake_curricular_targets_tests.cpp)
    target_link_libraries(lgaed_cmake_curricular_targets_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_cmake_curricular_targets_tests lgaed_cpp_tool_host)
    foreach(cmake_case RANGE 1 7)
        add_test(NAME native.cmake_curricular_targets_${cmake_case}
            COMMAND lgaed_cmake_curricular_targets_tests ${cmake_case})
        set_tests_properties(native.cmake_curricular_targets_${cmake_case} PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME native.cpp_project_view COMMAND lgaed_cpp_project_view_tests "${CMAKE_SOURCE_DIR}/out/qa/cpp-project-history")
    add_test(NAME native.cpp_project_internal_dialogs COMMAND lgaed_cpp_project_view_tests "${CMAKE_SOURCE_DIR}/out/qa/cpp-project-history" --internal-dialogs)
    set_tests_properties(native.cpp_project_internal_dialogs PROPERTIES TIMEOUT 90)
    set_tests_properties(native.cpp_project_view PROPERTIES TIMEOUT 120)
    include(cmake/CompilerHistoricalReaderTests.cmake)
    lgaed_add_compiler_historical_reader_tests()
    add_test(NAME native.compiler_import_fixtures COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/scripts/curriculum" -p test_compiler_import_fixtures.py)
    set_tests_properties(native.compiler_import_fixtures PROPERTIES TIMEOUT 120)
    lgaed_add_state_import_tests("${CMAKE_SOURCE_DIR}/out/qa/state")
    add_test(NAME native.u11_names_state_import COMMAND lgaed_state_tests "${CMAKE_SOURCE_DIR}/out/qa/state"
        --u11-names "${LGAED_U11_NAMES_BEFORE_FILE}")
    set_tests_properties(native.u11_names_state_import PROPERTIES TIMEOUT 120)
    add_test(NAME native.state_import COMMAND lgaed_state_tests "${CMAKE_SOURCE_DIR}/out/qa/state")
    add_test(NAME native.compiler_review_state COMMAND lgaed_state_tests "${CMAKE_SOURCE_DIR}/out/qa/state" --compiler-reviews)
    set_tests_properties(native.compiler_review_state PROPERTIES TIMEOUT 60)
    add_test(NAME native.u11_starter_state_import COMMAND lgaed_state_tests "${CMAKE_SOURCE_DIR}/out/qa/state" --u11-starter)
    add_test(NAME native.u11_consult_choice_state_import COMMAND lgaed_state_tests "${CMAKE_SOURCE_DIR}/out/qa/state" --u11-consult)
    set_tests_properties(native.u11_consult_choice_state_import PROPERTIES TIMEOUT 120)
    add_test(NAME native.remainder_editorial_state_import COMMAND lgaed_state_tests "${CMAKE_SOURCE_DIR}/out/qa/state"
        --remainder-editorial "${LGAED_WORK_EXACT_EDITORIAL_DIR}/remainder-before.json")
    set_tests_properties(native.remainder_editorial_state_import PROPERTIES TIMEOUT 120)
    add_executable(lgaed_code_format_compat_tests native/core/code_format_compat_tests.cpp)
    target_link_libraries(lgaed_code_format_compat_tests PRIVATE lgaed_core lgaed_host_options)
    add_test(NAME native.code_format_compat COMMAND lgaed_code_format_compat_tests)
    set_tests_properties(native.code_format_compat PROPERTIES TIMEOUT 30)
    include(cmake/UnterminatedSourceFormatTests.cmake)
    lgaed_add_unterminated_source_format_tests("${CMAKE_SOURCE_DIR}")
    include(cmake/CompilerReviewContinuityTests.cmake)
    lgaed_add_compiler_review_continuity_tests("${CMAKE_SOURCE_DIR}")
    add_executable(lgaed_rich_text_tests native/presentation/windows/rich_text_tests.cpp
        native/presentation/windows/rich_text.cpp native/presentation/windows/reader_theme.cpp)
    target_link_libraries(lgaed_rich_text_tests PRIVATE lgaed_platform_windows lgaed_host_options user32 gdi32 uxtheme ole32 oleaut32 comctl32 uuid)
    add_test(NAME native.rich_text COMMAND lgaed_rich_text_tests)
    add_test(NAME native.rich_text_hit_geometry COMMAND lgaed_rich_text_tests --native-hit-geometry)
    set_tests_properties(native.rich_text_hit_geometry PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
    add_test(NAME native.curricular_text_roles COMMAND lgaed_rich_text_tests --curricular-roles)
    set_tests_properties(native.curricular_text_roles PROPERTIES TIMEOUT 60)
    add_test(NAME native.unmarked_prose_roles COMMAND lgaed_rich_text_tests --unmarked-prose)
    set_tests_properties(native.unmarked_prose_roles PROPERTIES TIMEOUT 30)
    add_test(NAME native.technical_background COMMAND lgaed_rich_text_tests --technical-background
        "${CMAKE_SOURCE_DIR}/out/qa/technical-background.bmp")
    set_tests_properties(native.technical_background PROPERTIES TIMEOUT 45)
    add_test(NAME native.technical_text_stress COMMAND lgaed_rich_text_tests --technical-stress)
    set_tests_properties(native.technical_text_stress PROPERTIES TIMEOUT 45)
    add_test(NAME native.technical_text_android_parity COMMAND lgaed_rich_text_tests --android-parity
        "${CMAKE_SOURCE_DIR}/native/presentation/windows/fixtures/technical_ranges_android.tsv"
        "${CMAKE_SOURCE_DIR}/out/qa/jvm-technical/native-mismatches.tsv")
    set_tests_properties(native.technical_text_android_parity PROPERTIES TIMEOUT 45)
    add_test(NAME native.technical_text_reference_sources COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/presentation/windows/test_support/generate_technical_ranges_fixture.py" --verify)
    add_executable(lgaed_code_editor_tests native/presentation/windows/code_editor_tests.cpp)
    target_link_libraries(lgaed_code_editor_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.code_editor COMMAND lgaed_code_editor_tests)
    set_tests_properties(native.code_editor PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_executable(lgaed_editing_bar_tests native/presentation/windows/editing_bar_tests.cpp)
    target_link_libraries(lgaed_editing_bar_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.editing_bar COMMAND lgaed_editing_bar_tests)
    set_tests_properties(native.editing_bar PROPERTIES TIMEOUT 20)
    add_executable(lgaed_lesson_view_tests native/presentation/windows/lesson_view_tests.cpp)
    target_link_libraries(lgaed_lesson_view_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_lesson_view_tests lgaed_narration_runtime)
    add_dependencies(lgaed_lesson_view_tests LearnGameAndEngineDev)
    # The focused hidden-control check needs neither the app executable nor
    # the narration runtime used by other lesson-view scenarios.
    add_executable(lgaed_curricular_inline_feedback_tests native/presentation/windows/lesson_view_tests.cpp)
    target_compile_definitions(lgaed_curricular_inline_feedback_tests PRIVATE LGAED_INLINE_FEEDBACK_ONLY=1)
    target_link_libraries(lgaed_curricular_inline_feedback_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_curricular_inline_feedback_tests lgaed_retirement_fixtures)
    add_test(NAME native.lesson_view COMMAND lgaed_lesson_view_tests)
    set_tests_properties(native.lesson_view PROPERTIES TIMEOUT ${LGAED_NATIVE_MOUSE_QA_TIMEOUT})
    add_test(NAME native.compiler_pointer_scroll COMMAND lgaed_lesson_view_tests --compiler-scroll)
    set_tests_properties(native.compiler_pointer_scroll PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME native.u12_file_roundtrip_view COMMAND lgaed_lesson_view_tests --u12-file-roundtrip)
    set_tests_properties(native.u12_file_roundtrip_view PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.u12_file_append_view COMMAND lgaed_lesson_view_tests --u12-file-append)
    set_tests_properties(native.u12_file_append_view PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.u12_file_repairs_view COMMAND lgaed_lesson_view_tests --u12-file-repairs)
    set_tests_properties(native.u12_file_repairs_view PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_dependencies(lgaed_lesson_view_tests lgaed_u12_composed_feedback_fixtures)
    add_test(NAME native.u12_composed_feedback_view COMMAND lgaed_lesson_view_tests --u12-composed-feedback
        "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/before.json" "${LGAED_U12_COMPOSED_FEEDBACK_DIR}/after.json")
    set_tests_properties(native.u12_composed_feedback_view PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME native.lesson_caret COMMAND lgaed_lesson_view_tests --caret)
    set_tests_properties(native.lesson_caret PROPERTIES TIMEOUT 180)
    add_test(NAME native.lesson_scroll_render COMMAND lgaed_lesson_view_tests --scroll-repaint)
    add_test(NAME native.lesson_header_compact COMMAND lgaed_lesson_view_tests --lesson-header)
    add_test(NAME native.compiler_optional_feedback COMMAND lgaed_lesson_view_tests --optional-compiler-feedback)
    set_tests_properties(native.lesson_header_compact native.compiler_optional_feedback PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME native.lesson_scroll_motion COMMAND lgaed_lesson_view_tests --scroll-motion)
    set_tests_properties(native.lesson_scroll_motion PROPERTIES TIMEOUT 45)
    set_tests_properties(native.lesson_scroll_render PROPERTIES TIMEOUT 45)
    add_test(NAME native.lesson_texto_secuencia COMMAND lgaed_lesson_view_tests --texto-secuencia)
    set_tests_properties(native.lesson_texto_secuencia PROPERTIES TIMEOUT 150)
    add_test(NAME native.lesson_texto_restauracion COMMAND lgaed_lesson_view_tests --texto-restauracion)
    set_tests_properties(native.lesson_texto_restauracion PROPERTIES TIMEOUT 150)
    add_test(NAME native.lesson_navigation_geometry COMMAND lgaed_lesson_view_tests --navigation-geometry)
    set_tests_properties(native.lesson_navigation_geometry PROPERTIES TIMEOUT 180)
    add_test(NAME native.compiler_puzzles COMMAND lgaed_lesson_view_tests --compiler-puzzles)
    set_tests_properties(native.compiler_puzzles PROPERTIES TIMEOUT 150)
    add_test(NAME native.u1_editor_edition
        COMMAND lgaed_lesson_view_tests --u1-compiler-edition)
    set_tests_properties(native.u1_editor_edition PROPERTIES TIMEOUT 480 RUN_SERIAL TRUE)
    add_test(NAME native.lesson_optional_order_help
        COMMAND lgaed_lesson_view_tests --order-help)
    set_tests_properties(native.lesson_optional_order_help PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE)
    add_test(NAME native.stderr_objective COMMAND lgaed_lesson_view_tests --stderr-objective)
    set_tests_properties(native.stderr_objective PROPERTIES TIMEOUT 90)
    add_test(NAME native.lesson_menu COMMAND lgaed_lesson_view_tests --lesson-menu)
    add_test(NAME native.lesson_keyboard_navigation COMMAND lgaed_lesson_view_tests --lesson-keyboard)
    set_tests_properties(native.lesson_keyboard_navigation PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    set_tests_properties(native.lesson_menu PROPERTIES TIMEOUT ${LGAED_NATIVE_MOUSE_QA_TIMEOUT})
    add_test(NAME native.u11_editorial COMMAND lgaed_lesson_view_tests --u11-editorial)
    set_tests_properties(native.u11_editorial PROPERTIES TIMEOUT 120)
    add_test(NAME native.narration_repaint COMMAND lgaed_lesson_view_tests --narration-repaint)
    set_tests_properties(native.narration_repaint PROPERTIES TIMEOUT 60)
    add_test(NAME native.curricular_inline_feedback COMMAND lgaed_curricular_inline_feedback_tests --inline-feedback)
    set_tests_properties(native.curricular_inline_feedback PROPERTIES TIMEOUT 120)
    add_test(NAME native.compiler_editor_height COMMAND lgaed_lesson_view_tests --compiler-height)
    set_tests_properties(native.compiler_editor_height PROPERTIES TIMEOUT 60)
    add_test(NAME native.dependent_puzzles COMMAND lgaed_lesson_view_tests --dependent-puzzles)
    set_tests_properties(native.dependent_puzzles PROPERTIES TIMEOUT 150)
    foreach(partition RANGE 0 3)
        add_test(NAME native.current_dependent_puzzles.${partition} COMMAND lgaed_lesson_view_tests --current-dependent-puzzles ${partition} 4)
        set_tests_properties(native.current_dependent_puzzles.${partition} PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    endforeach()
    lgaed_add_activity_fullscreen_tests()
    add_executable(lgaed_programming_composition_tests native/presentation/windows/programming_composition_tests.cpp)
    target_link_libraries(lgaed_programming_composition_tests PRIVATE lgaed_presentation_windows)
    add_dependencies(lgaed_programming_composition_tests lgaed_narration_runtime)
    foreach(locale IN ITEMS es en fr)
        foreach(partition RANGE 0 15)
            add_test(NAME native.programming_composition_${locale}_${partition} COMMAND lgaed_programming_composition_tests ${locale} ${partition} 16)
            set_tests_properties(native.programming_composition_${locale}_${partition} PROPERTIES TIMEOUT 180)
        endforeach()
    endforeach()
    add_executable(lgaed_import_view_tests native/presentation/windows/import_view_tests.cpp)
    target_link_libraries(lgaed_import_view_tests PRIVATE lgaed_presentation_windows)
    add_test(NAME native.import_view COMMAND lgaed_import_view_tests)
    set_tests_properties(native.import_view PROPERTIES TIMEOUT 180)
    foreach(fixture_consumer IN ITEMS lgaed_lesson_tests lgaed_state_tests
            lgaed_lesson_reader_tests lgaed_lesson_view_tests lgaed_import_view_tests)
        add_dependencies(${fixture_consumer} lgaed_retirement_fixtures)
    endforeach()
    foreach(fixture_consumer IN ITEMS lgaed_lesson_tests lgaed_state_tests
            lgaed_compile_diagnostic_view_tests)
        add_dependencies(${fixture_consumer} lgaed_diagnostic_fixtures)
    endforeach()
    foreach(fixture_consumer IN ITEMS lgaed_lesson_tests lgaed_lesson_state_tests lgaed_state_tests
            lgaed_lesson_composition_tests)
        if(TARGET ${fixture_consumer})
            add_dependencies(${fixture_consumer} lgaed_order_line_fixtures)
        endif()
    endforeach()
    add_custom_target(lgaed_curricular_color_checks DEPENDS LearnGameAndEngineDev
        lgaed_rich_text_tests lgaed_reading_shade_tests lgaed_technical_context_view_tests lgaed_remainder_context_view_tests
        lgaed_lesson_reader_tests lgaed_current_reference_reader_tests lgaed_cpp_fill_view_tests
        lgaed_math_puzzle_view_tests lgaed_window_frame_tests lgaed_window_activation_focus_tests
        lgaed_window_fullscreen_tests lgaed_catalog_view_tests)
    add_custom_target(lgaed_compiler_revision_checks DEPENDS LearnGameAndEngineDev
        lgaed_lesson_tests lgaed_state_tests lgaed_compiler_revision_view_tests
        lgaed_lesson_reader_tests lgaed_choice_revision_view_tests lgaed_exact_prediction_view_tests)
    add_custom_target(lgaed_work_revision_checks DEPENDS LearnGameAndEngineDev
        lgaed_technical_context_view_tests lgaed_remainder_context_view_tests lgaed_editorial_matching_view_tests lgaed_lesson_tests lgaed_state_tests
        lgaed_rich_text_tests lgaed_reading_shade_tests lgaed_lesson_reader_tests)
    add_custom_target(lgaed_cpp_narration_checks DEPENDS LearnGameAndEngineDev
        lgaed_lesson_reader_tests lgaed_narration_worker_tests lgaed_math_narration_plan_tests
        lgaed_audio_course_view_tests lgaed_audio_generation_tests lgaed_audio_generation_real_tests)
    add_custom_target(lgaed_math_label_reader_checks DEPENDS LearnGameAndEngineDev
        lgaed_lesson_reader_tests lgaed_lesson_tests lgaed_state_tests
        lgaed_editorial_matching_view_tests lgaed_editorial_return_view_tests)
    add_custom_target(lgaed_u11_names_checks DEPENDS LearnGameAndEngineDev
        lgaed_u11_names_integration_view_tests lgaed_u11_names_reader_tests
        lgaed_u11_declarations_reader_tests lgaed_lesson_tests lgaed_state_tests)
    add_custom_target(lgaed_u11_assignment_checks DEPENDS LearnGameAndEngineDev
        lgaed_u11_assignment_editorial_view_tests lgaed_lesson_reader_tests lgaed_u11_declarations_reader_tests
        lgaed_lesson_tests lgaed_state_tests)
    add_custom_target(lgaed_u11_session_literal_checks DEPENDS LearnGameAndEngineDev
        lgaed_technical_context_view_tests lgaed_lesson_reader_tests lgaed_lesson_tests)
    add_custom_target(lgaed_cpp23_checks DEPENDS LearnGameAndEngineDev
        lgaed_cpp_runner_tests lgaed_cpp_project_tests lgaed_cpp_cmake_runner_tests
        lgaed_cpp_diagnostic_runner_tests lgaed_lesson_tests lgaed_lesson_view_tests
        lgaed_smo_tests lgaed_smo_native_tests lgaed_smo_native_real_tests lgaed_smo_native_real_gpu_tests
        lgaed_narration_worker_tests lgaed_math_narration_plan_tests)
    add_custom_target(lgaed_curricular_reader_checks DEPENDS LearnGameAndEngineDev
        lgaed_equality_count_reader_tests lgaed_editorial_return_tests lgaed_editorial_return_view_tests)
    add_custom_target(lgaed_editorial_return_checks DEPENDS
        LearnGameAndEngineDev lgaed_editorial_return_tests lgaed_editorial_return_view_tests
        lgaed_lesson_tests lgaed_state_tests lgaed_catalog_tests
        lgaed_lesson_reader_tests lgaed_current_reference_reader_tests lgaed_narration_worker_tests)
    add_custom_target(lgaed_windows_settings_checks DEPENDS
        lgaed_current_reference_reader_tests
        lgaed_math_narration_plan_tests lgaed_cmake_curricular_targets_tests
        lgaed_scrollbar_tests lgaed_math_rigid_angle_view_tests lgaed_lesson_composition_tests
        lgaed_narration_state_tests
        LearnGameAndEngineDev lgaed_internal_window_tests lgaed_settings_view_tests
        lgaed_lesson_reader_tests lgaed_lesson_view_tests lgaed_reader_shortcut_focus_tests
        lgaed_audio_course_view_tests lgaed_tools_view_tests lgaed_cpp_project_view_tests
        lgaed_math_puzzle_view_tests lgaed_math_expression_editor_tests lgaed_smo_view_tests
        lgaed_audio_schedule_tests lgaed_audio_generation_tests lgaed_audio_generation_real_tests
        lgaed_system_speech_tests lgaed_system_speech_background_tests
        lgaed_narration_cpu_policy_tests lgaed_narration_shutdown_tests
        lgaed_narration_preferences_tests lgaed_profile_tests lgaed_profile_migration_tests lgaed_profile_session_tests)
    # Native zoom regression: build only the six affected Win32 test hosts,
    # not the full application executable. CTest selection is kept in the
    # local Windows script, independent of CI or curricular authoring.
    add_custom_target(lgaed_text_zoom_qa_targets DEPENDS
        lgaed_rich_text_tests
        lgaed_cpp_fill_view_tests
        lgaed_order_code_view_tests
        lgaed_math_puzzle_view_tests
        lgaed_simulation_view_tests
        lgaed_simulation_lesson_tests)
endif()

install(TARGETS LearnGameAndEngineDev lgaed_cpp_tool_host lgaed_system_speech_host RUNTIME DESTINATION bin)
install(FILES native/assets/fonts/NotoSerif-Regular.ttf native/assets/fonts/NotoSerif-Italic.ttf
    native/assets/fonts/NOTICE.txt native/assets/fonts/DroidSansMono.ttf
    native/assets/fonts/DroidSansMono-NOTICE.txt DESTINATION bin/fonts)
message(STATUS "Development profile: ${LGAED_DEFAULT_PROFILE}; build and install trees belong to this checkout.")

if(BUILD_TESTING)
    add_executable(lgaed_inline_presentation_tests native/presentation/windows/inline_presentation_tests.cpp)
    target_link_libraries(lgaed_inline_presentation_tests PRIVATE lgaed_presentation_windows)
    set_target_properties(lgaed_inline_presentation_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
    add_test(NAME native.inline_presentation COMMAND lgaed_inline_presentation_tests)
endif()

if(BUILD_TESTING)
    add_executable(lgaed_lesson_text_display_tests native/presentation/windows/lesson_text_display_tests.cpp)
    target_link_libraries(lgaed_lesson_text_display_tests PRIVATE lgaed_presentation_windows)
    set_target_properties(lgaed_lesson_text_display_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
    add_test(NAME native.lesson_text_color COMMAND lgaed_lesson_text_display_tests color)
    add_test(NAME native.order_text_bounds COMMAND lgaed_lesson_text_display_tests geometry)
endif()

