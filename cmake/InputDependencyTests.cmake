# Shared, isolated QA for root-authored input and scalar roles. Product and hosted
# Windows builds use the same original runner, loader and StateStore sources.
function(lgaed_add_input_dependency_state_tests source_root)
    if(TARGET lgaed_input_dependency_state_tests)
        return()
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_input_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u2l9-input")
    add_custom_command(OUTPUT "${_input_fixture_dir}/before.json"
            "${_input_fixture_dir}/after.json" "${_input_fixture_dir}/manifest.json"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/input_dependency_fixture_source.py"
            --output-dir "${_input_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/input_dependency_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
        VERBATIM)
    add_custom_target(lgaed_input_dependency_fixtures
        DEPENDS "${_input_fixture_dir}/before.json"
            "${_input_fixture_dir}/after.json" "${_input_fixture_dir}/manifest.json")
    add_executable(lgaed_input_dependency_state_tests
        "${source_root}/native/platform/windows/input_dependency_state_tests.cpp")
    target_link_libraries(lgaed_input_dependency_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_input_dependency_state_tests lgaed_input_dependency_fixtures)
    set(_extended_input_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/continued-input")
    set(_extended_input_files)
    foreach(_lesson IN ITEMS u2l10 u3l1 u3l2)
        foreach(_file IN ITEMS before.json after.json manifest.json)
            list(APPEND _extended_input_files "${_extended_input_dir}/${_lesson}/${_file}")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${_extended_input_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/input_dependency_fixture_source.py"
            --extended-input --output-dir "${_extended_input_dir}"
        DEPENDS "${source_root}/scripts/curriculum/input_dependency_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
        VERBATIM)
    add_custom_target(lgaed_continued_input_fixtures DEPENDS ${_extended_input_files})
    add_dependencies(lgaed_input_dependency_state_tests lgaed_continued_input_fixtures)
    add_test(NAME native.input_extension
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/check_input_extension.py"
            "$<TARGET_FILE:lgaed_input_dependency_state_tests>")
    set_tests_properties(native.input_extension PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)
    add_test(NAME native.input_dependency_state
        COMMAND lgaed_input_dependency_state_tests "${_input_fixture_dir}")
    set_tests_properties(native.input_dependency_state PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)
    add_test(NAME native.continued_input_dependency_state
        COMMAND lgaed_input_dependency_state_tests --extended-input "${_extended_input_dir}")
    set_tests_properties(native.continued_input_dependency_state PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)

    add_executable(lgaed_input_probe_tests
        "${source_root}/native/core/cpp_input_probe_tests.cpp")
    target_include_directories(lgaed_input_probe_tests PRIVATE "${source_root}/native")
    target_link_libraries(lgaed_input_probe_tests PRIVATE lgaed_host_options)
    add_test(NAME native.input_probe COMMAND lgaed_input_probe_tests)
    set_tests_properties(native.input_probe PROPERTIES TIMEOUT 20)
    add_executable(lgaed_early_return_check_tests
        "${source_root}/native/core/cpp_early_return_check_tests.cpp")
    target_include_directories(lgaed_early_return_check_tests PRIVATE "${source_root}/native")
    target_link_libraries(lgaed_early_return_check_tests PRIVATE lgaed_host_options)
    add_test(NAME native.early_return_check COMMAND lgaed_early_return_check_tests)
    add_test(NAME native.u6l3_input_functions COMMAND lgaed_input_dependency_state_tests --u6l3-functions)
    set_tests_properties(native.u6l3_input_functions PROPERTIES TIMEOUT 420 RUN_SERIAL TRUE)
    add_executable(lgaed_procedure_check_tests
        "${source_root}/native/core/cpp_procedure_check_tests.cpp")
    target_include_directories(lgaed_procedure_check_tests PRIVATE "${source_root}/native")
    target_link_libraries(lgaed_procedure_check_tests PRIVATE lgaed_host_options)
    add_test(NAME native.procedure_check COMMAND lgaed_procedure_check_tests)
    set(_procedure_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u6l4-procedure")
    add_custom_command(OUTPUT "${_procedure_fixture_dir}/before.json" "${_procedure_fixture_dir}/after.json"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/procedure_fixture_source.py"
            --output-dir "${_procedure_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/procedure_fixture_source.py"
            "${source_root}/scripts/curriculum/format_batch_history.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
            "${source_root}/scripts/curriculum/publication_history.py"
        VERBATIM)
    add_custom_target(lgaed_procedure_fixtures
        DEPENDS "${_procedure_fixture_dir}/before.json" "${_procedure_fixture_dir}/after.json")
    add_dependencies(lgaed_input_dependency_state_tests lgaed_procedure_fixtures)
    add_test(NAME native.u6l4_procedure_state
        COMMAND lgaed_input_dependency_state_tests --u6l4-procedures "${_procedure_fixture_dir}")
    set_tests_properties(native.u6l4_procedure_state PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    foreach(_reference_test IN ITEMS function_signature_check read_reference_usage_check reference_sequence_check guarded_usage_check)
        add_executable(lgaed_${_reference_test}_tests
            "${source_root}/native/core/cpp_${_reference_test}_tests.cpp")
        target_include_directories(lgaed_${_reference_test}_tests PRIVATE "${source_root}/native")
        target_link_libraries(lgaed_${_reference_test}_tests PRIVATE lgaed_host_options)
        add_test(NAME native.${_reference_test} COMMAND lgaed_${_reference_test}_tests)
    endforeach()
    set(_reference_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u6-references")
    set(_reference_fixture_files
        "${_reference_fixture_dir}/u6l5/before.json" "${_reference_fixture_dir}/u6l5/after.json"
        "${_reference_fixture_dir}/u6l6/before.json" "${_reference_fixture_dir}/u6l6/after.json")
    add_custom_command(OUTPUT ${_reference_fixture_files}
        COMMAND "${Python3_EXECUTABLE}" -B "${source_root}/scripts/curriculum/reference_fixture_source.py"
            --output-dir "${_reference_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/reference_fixture_source.py"
            "${source_root}/scripts/curriculum/format_batch_history.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
            "${source_root}/scripts/curriculum/publication_history.py"
        VERBATIM)
    add_custom_target(lgaed_reference_fixtures DEPENDS ${_reference_fixture_files})
    add_dependencies(lgaed_input_dependency_state_tests lgaed_reference_fixtures)
    add_test(NAME native.u6l5_reference_state
        COMMAND lgaed_input_dependency_state_tests --u6-reference-state "${_reference_fixture_dir}/u6l5" 5)
    add_test(NAME native.u6l6_reference_state
        COMMAND lgaed_input_dependency_state_tests --u6-reference-state "${_reference_fixture_dir}/u6l6" 6)
    set_tests_properties(native.u6l5_reference_state native.u6l6_reference_state PROPERTIES TIMEOUT 1200 RUN_SERIAL TRUE)
    add_test(NAME native.reference_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_reference_authoring.py -v)
    add_test(NAME native.procedure_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_procedure_authoring.py -v)
    set_tests_properties(native.procedure_authoring PROPERTIES TIMEOUT 60)
    add_test(NAME native.input_dependency_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_input_dependency_authoring.py -v)
    set_tests_properties(native.input_dependency_authoring PROPERTIES TIMEOUT 60)
endfunction()

function(lgaed_add_local_role_state_tests source_root)
    if(TARGET lgaed_local_role_state_tests)
        return()
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_role_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u2l10-local-roles")
    add_custom_command(OUTPUT "${_role_fixture_dir}/before.json"
            "${_role_fixture_dir}/after.json" "${_role_fixture_dir}/manifest.json"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/local_role_fixture_source.py"
            --output-dir "${_role_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/local_role_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
        VERBATIM)
    add_custom_target(lgaed_local_role_fixtures
        DEPENDS "${_role_fixture_dir}/before.json"
            "${_role_fixture_dir}/after.json" "${_role_fixture_dir}/manifest.json")
    add_executable(lgaed_local_role_state_tests
        "${source_root}/native/platform/windows/local_role_state_tests.cpp")
    target_link_libraries(lgaed_local_role_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_local_role_state_tests lgaed_local_role_fixtures)
    add_test(NAME native.current_u2l10_local_role_state
        COMMAND lgaed_local_role_state_tests "${_role_fixture_dir}")
    set_tests_properties(native.current_u2l10_local_role_state PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE)
    add_executable(lgaed_local_role_probe_tests
        "${source_root}/native/core/cpp_local_role_probe_tests.cpp")
    target_include_directories(lgaed_local_role_probe_tests PRIVATE "${source_root}/native")
    target_link_libraries(lgaed_local_role_probe_tests PRIVATE lgaed_host_options)
    add_test(NAME native.local_role_probe COMMAND lgaed_local_role_probe_tests)
    set_tests_properties(native.local_role_probe PROPERTIES TIMEOUT 30)
    add_test(NAME native.local_role_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_local_role_probe_authoring.py -v)
    set_tests_properties(native.local_role_authoring PROPERTIES TIMEOUT 90)
endfunction()

# Current and archived Win32 controls preserve authenticated publications,
# including the same-page reference, without disabling their mandatory case.
function(lgaed_add_u2l9_input_view_history_tests source_root)
    if(TARGET lgaed_u2l9_view_history_fixtures)
        return()
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_u2l9_history_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/u2l9-view-history")
    set(_u2l9_history_file "${_u2l9_history_dir}/u2l9-archived.json")
    set(_u2l9_same_page_file "${_u2l9_history_dir}/u2l9-same-page.json")
    add_custom_command(OUTPUT "${_u2l9_history_file}"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/u2l9_history_fixture_source.py"
            --output-dir "${_u2l9_history_dir}"
        DEPENDS "${source_root}/scripts/curriculum/u2l9_history_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
        VERBATIM)
    add_custom_command(OUTPUT "${_u2l9_same_page_file}"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/u2l9_history_fixture_source.py"
            --output-dir "${_u2l9_history_dir}" --same-page
        DEPENDS "${source_root}/scripts/curriculum/u2l9_history_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
        VERBATIM)
    add_custom_target(lgaed_u2l9_view_history_fixtures
        DEPENDS "${_u2l9_history_file}" "${_u2l9_same_page_file}")
    add_dependencies(lgaed_curricular_input_lab_tests lgaed_u2l9_view_history_fixtures)
    add_dependencies(lgaed_exact_prediction_view_tests lgaed_u2l9_view_history_fixtures)
    add_test(NAME native.curricular_input_lab_history
        COMMAND lgaed_curricular_input_lab_tests --u2l9-history "${_u2l9_history_file}")
    add_test(NAME native.curricular_input_lab_same_page
        COMMAND lgaed_curricular_input_lab_tests --u2l9-same-page "${_u2l9_same_page_file}")
    add_test(NAME native.prepared_input_predictions_history
        COMMAND lgaed_exact_prediction_view_tests --prepared-input-history "${_u2l9_history_file}")
    set_tests_properties(native.curricular_input_lab_history PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    set_tests_properties(native.curricular_input_lab_same_page PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    set_tests_properties(native.prepared_input_predictions_history PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
endfunction()

# Preserve stdout-era history while adopting only fully sealed private v1
# receipts. This uses the production Windows runner and an isolated StateStore.
function(lgaed_add_local_dependency_receipt_tests source_root)
    if(TARGET lgaed_local_dependency_receipt_tests)
        return()
    endif()
    add_executable(lgaed_local_dependency_receipt_tests
        "${source_root}/native/platform/windows/local_dependency_receipt_tests.cpp")
    target_link_libraries(lgaed_local_dependency_receipt_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_test(NAME native.local_dependency_receipts
        COMMAND lgaed_local_dependency_receipt_tests)
    set_tests_properties(native.local_dependency_receipts
        PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
endfunction()

# Exercise the real reader across all sixteen variable/input owners in nine
# authenticated lessons. Only private QA copies receive the new declarations.
# Keep presentation out of the StateImport-only configuration.
function(lgaed_add_local_dependency_view_tests source_root presentation_target)
    if(TARGET lgaed_local_dependency_view_tests)
        return()
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_view_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/local-dependency-view")
    set(_view_fixture_files "${_view_fixture_dir}/manifest.json")
    foreach(_lesson IN ITEMS u2l1 u2l2 u2l3 u2l7 u2l8 u2l9 u2l10 u3l1 u3l2)
        foreach(_file IN ITEMS before.json after.json)
            list(APPEND _view_fixture_files "${_view_fixture_dir}/${_lesson}/${_file}")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${_view_fixture_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/local_dependency_view_fixture_source.py"
            --output-dir "${_view_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/local_dependency_view_fixture_source.py"
            "${source_root}/scripts/curriculum/code_format_compat.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
            "${source_root}/scripts/curriculum/local_scalar_fixture_source.py"
            "${source_root}/scripts/curriculum/input_dependency_fixture_source.py"
            "${source_root}/scripts/curriculum/local_role_fixture_source.py"
        VERBATIM)
    add_custom_target(lgaed_local_dependency_view_fixtures DEPENDS ${_view_fixture_files})
    add_executable(lgaed_local_dependency_view_tests
        "${source_root}/native/presentation/windows/local_dependency_view_tests.cpp")
    target_link_libraries(lgaed_local_dependency_view_tests
        PRIVATE ${presentation_target} lgaed_host_options)
    add_dependencies(lgaed_local_dependency_view_tests lgaed_local_dependency_view_fixtures)
    foreach(_lesson IN ITEMS u2l1 u2l2 u2l3 u2l7 u2l8 u2l9 u2l10 u3l1 u3l2)
        add_test(NAME native.local_dependency_view_${_lesson}
            COMMAND lgaed_local_dependency_view_tests "${_view_fixture_dir}/manifest.json" "${_lesson}")
        set_tests_properties(native.local_dependency_view_${_lesson}
            PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME native.local_dependency_view_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_local_dependency_view_authoring.py -v)
    set_tests_properties(native.local_dependency_view_authoring PROPERTIES TIMEOUT 120)

    # Separate complete U3 publications exercise append-only joint observations
    # without changing the nine historical manifests or their sixteen owners.
    # Derive an immutable output namespace from the exporter contract. A new
    # contract must coexist with earlier fixtures, never overwrite their bytes.
    # Reconfigure when any of the same declared inputs changes so Ninja also
    # receives the new output paths before attempting fixture generation.
    set(_joint_fixture_dependencies
        "${source_root}/scripts/curriculum/joint_local_int_fixture_source.py"
        "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
        "${source_root}/scripts/curriculum/stable_state_layout.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${_joint_fixture_dependencies})
    set(_joint_fixture_contract "joint-local-int/v2\n")
    foreach(_joint_fixture_dependency IN LISTS _joint_fixture_dependencies)
        file(SHA256 "${_joint_fixture_dependency}" _joint_fixture_dependency_sha256)
        string(APPEND _joint_fixture_contract "${_joint_fixture_dependency_sha256}\n")
    endforeach()
    string(SHA256 _joint_fixture_contract_sha256 "${_joint_fixture_contract}")
    set(_joint_fixture_dir
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/joint-local-int-${_joint_fixture_contract_sha256}")
    set(_joint_fixture_files "${_joint_fixture_dir}/manifest.json")
    foreach(_lesson IN ITEMS u3l5 u3l7 u3l8)
        foreach(_file IN ITEMS before.json after.json)
            list(APPEND _joint_fixture_files "${_joint_fixture_dir}/${_lesson}/${_file}")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${_joint_fixture_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/joint_local_int_fixture_source.py"
            --output-dir "${_joint_fixture_dir}"
        DEPENDS ${_joint_fixture_dependencies}
        VERBATIM)
    add_custom_target(lgaed_joint_local_int_fixtures DEPENDS ${_joint_fixture_files})
    add_dependencies(lgaed_local_dependency_view_tests lgaed_joint_local_int_fixtures)
    add_test(NAME native.joint_local_int_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_joint_local_int_fixture_source.py -v)
    set_tests_properties(native.joint_local_int_authoring PROPERTIES TIMEOUT 120)
    add_test(NAME native.joint_local_int_view
        COMMAND lgaed_local_dependency_view_tests --joint-local-int "${_joint_fixture_dir}/manifest.json")
    set_tests_properties(native.joint_local_int_view PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    add_test(NAME native.joint_local_int_admission_view
        COMMAND lgaed_local_dependency_view_tests --joint-local-int
            "${_joint_fixture_dir}/manifest.json" u3l5)
    set_tests_properties(native.joint_local_int_admission_view PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)

    # Eight independently pinned current input owners adopt their own private
    # plans. Keep both earlier exports and all eighteen historical owners intact.
    set(_decision_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/input-decisions")
    set(_decision_fixture_files "${_decision_fixture_dir}/manifest.json")
    foreach(_lesson IN ITEMS u3l3 u3l4 u3l5 u3l6 u3l7 u3l8 u4l1 u4l2)
        foreach(_file IN ITEMS before.json after.json)
            list(APPEND _decision_fixture_files "${_decision_fixture_dir}/${_lesson}/${_file}")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${_decision_fixture_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/input_decision_fixture_source.py"
            --output-dir "${_decision_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/input_decision_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
        VERBATIM)
    add_custom_target(lgaed_input_decision_fixtures DEPENDS ${_decision_fixture_files})
    add_dependencies(lgaed_local_dependency_view_tests lgaed_input_decision_fixtures)
    foreach(_lesson IN ITEMS u3l3 u3l4 u3l5 u3l6 u3l7 u3l8 u4l1 u4l2)
        add_test(NAME native.input_decisions_view_${_lesson}
            COMMAND lgaed_local_dependency_view_tests --input-decisions
                "${_decision_fixture_dir}/manifest.json" "${_lesson}")
        set_tests_properties(native.input_decisions_view_${_lesson}
            PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME native.input_decision_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_input_decision_authoring.py -v)
    set_tests_properties(native.input_decision_authoring PROPERTIES TIMEOUT 120)

    # The active Spanish edition uses distinct owners and its own immutable export.
    set(_active_loop_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/active-loop-input")
    set(_active_loop_files "${_active_loop_dir}/manifest.json")
    foreach(_lesson IN ITEMS u4l1 u4l2)
        foreach(_file IN ITEMS before.json after.json)
            list(APPEND _active_loop_files "${_active_loop_dir}/${_lesson}/${_file}")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${_active_loop_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/input_decision_fixture_source.py"
            --active-loops --output-dir "${_active_loop_dir}"
        DEPENDS "${source_root}/scripts/curriculum/input_decision_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
        VERBATIM)
    add_custom_target(lgaed_active_loop_fixtures DEPENDS ${_active_loop_files})
    add_dependencies(lgaed_local_dependency_view_tests lgaed_active_loop_fixtures)
    foreach(_lesson IN ITEMS u4l1 u4l2)
        add_test(NAME native.active_loop_input_view_${_lesson}
            COMMAND lgaed_local_dependency_view_tests --active-loops
                "${_active_loop_dir}/manifest.json" "${_lesson}")
        set_tests_properties(native.active_loop_input_view_${_lesson}
            PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    endforeach()

    # A new omission witness extends one authenticated repair without changing
    # its three published probes or any of the older fixture exports.
    set(_arithmetic_fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/guarded-arithmetic")
    set(_arithmetic_fixture_files "${_arithmetic_fixture_dir}/manifest.json"
        "${_arithmetic_fixture_dir}/u3l6/before.json" "${_arithmetic_fixture_dir}/u3l6/after.json")
    add_custom_command(OUTPUT ${_arithmetic_fixture_files}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${source_root}/scripts/curriculum/short_circuit_fixture_source.py"
            --output-dir "${_arithmetic_fixture_dir}"
        DEPENDS "${source_root}/scripts/curriculum/short_circuit_fixture_source.py"
            "${source_root}/scripts/curriculum/diagnostic_fixture_source.py"
            "${source_root}/scripts/curriculum/stable_state_layout.py"
        VERBATIM)
    add_custom_target(lgaed_guarded_arithmetic_fixtures DEPENDS ${_arithmetic_fixture_files})
    add_dependencies(lgaed_local_dependency_view_tests lgaed_guarded_arithmetic_fixtures)
    add_executable(lgaed_guarded_arithmetic_core_tests
        "${source_root}/native/core/cpp_local_int_probe_tests.cpp")
    target_include_directories(lgaed_guarded_arithmetic_core_tests PRIVATE "${source_root}/native")
    target_link_libraries(lgaed_guarded_arithmetic_core_tests PRIVATE lgaed_host_options)
    add_test(NAME native.guarded_arithmetic_core COMMAND lgaed_guarded_arithmetic_core_tests)
    set_tests_properties(native.guarded_arithmetic_core PROPERTIES TIMEOUT 30)
    add_executable(lgaed_guarded_arithmetic_state_tests
        "${source_root}/native/platform/windows/guarded_arithmetic_state_tests.cpp")
    target_link_libraries(lgaed_guarded_arithmetic_state_tests
        PRIVATE lgaed_platform_windows lgaed_host_options)
    add_dependencies(lgaed_guarded_arithmetic_state_tests lgaed_guarded_arithmetic_fixtures)
    add_test(NAME native.guarded_arithmetic_state
        COMMAND lgaed_guarded_arithmetic_state_tests "${_arithmetic_fixture_dir}/manifest.json")
    set_tests_properties(native.guarded_arithmetic_state PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME native.guarded_arithmetic_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${source_root}/scripts/curriculum" -p test_local_arithmetic_authoring.py -v)
    set_tests_properties(native.guarded_arithmetic_authoring PROPERTIES TIMEOUT 120)
    add_test(NAME native.guarded_arithmetic_view
        COMMAND lgaed_local_dependency_view_tests --guarded-arithmetic
            "${_arithmetic_fixture_dir}/manifest.json")
    set_tests_properties(native.guarded_arithmetic_view PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)

    # Active edition QA has four independent, immutable fixture namespaces.
    # Preserve every historical export and exercise only the selected lesson.
    _lgaed_add_active_dependency_view_fixture("${source_root}"
        active-local-dependency local_dependency_view_fixture_source.py
        --active-dependencies active_local_dependency_view
        "u2l1;u2l2;u2l3;u2l7;u2l8;u2l9;u2l10;u3l1;u3l2"
        input_dependency_fixture_source.py local_role_fixture_source.py
        local_scalar_fixture_source.py)
    _lgaed_add_active_dependency_view_fixture("${source_root}"
        active-input-decisions input_decision_fixture_source.py
        --active-input-decisions active_input_decisions_view
        "u3l3;u3l4;u3l5;u3l6;u3l7;u3l8")
    _lgaed_add_active_dependency_view_fixture("${source_root}"
        active-joint-local-int joint_local_int_fixture_source.py
        --active-joint-local-int active_joint_local_int_view "u3l5;u3l7;u3l8")
    _lgaed_add_active_dependency_view_fixture("${source_root}"
        active-guarded-arithmetic short_circuit_fixture_source.py
        --active-guarded-arithmetic active_guarded_arithmetic_view "u3l6")
endfunction()

# Include the full validator import closure, including stable_state_layout's
# dynamic imports, in reconfiguration, the namespace digest and build inputs.
# Changing any contract dependency selects new paths instead of overwriting QA.
function(_lgaed_add_active_dependency_view_fixture source_root fixture_namespace
        exporter mode test_prefix lessons)
    set(_active_fixture_dependencies "${source_root}/scripts/curriculum/${exporter}")
    foreach(_module IN ITEMS stable_state_layout.py diagnostic_fixture_source.py
            identifier_rename_compat.py code_format_compat.py text_semantics.py
            image_resources.py simulation.py bibliography_revision.py course_edition.py
            code_scope_presentations.py math_matching_text_compat.py ${ARGN})
        list(APPEND _active_fixture_dependencies "${source_root}/scripts/curriculum/${_module}")
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${_active_fixture_dependencies})
    set(_active_fixture_contract "${fixture_namespace}/v1\n--active\n${mode}\n${test_prefix}\n${lessons}\n")
    foreach(_dependency IN LISTS _active_fixture_dependencies)
        file(SHA256 "${_dependency}" _dependency_sha256)
        get_filename_component(_dependency_name "${_dependency}" NAME)
        string(APPEND _active_fixture_contract "${_dependency_name}:${_dependency_sha256}\n")
    endforeach()
    string(SHA256 _active_fixture_contract_sha256 "${_active_fixture_contract}")
    set(_active_fixture_dir
        "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/${fixture_namespace}-${_active_fixture_contract_sha256}")
    set(_active_fixture_files "${_active_fixture_dir}/manifest.json")
    foreach(_lesson IN LISTS lessons)
        foreach(_file IN ITEMS before.json after.json)
            list(APPEND _active_fixture_files "${_active_fixture_dir}/${_lesson}/${_file}")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${_active_fixture_files}
        COMMAND "${Python3_EXECUTABLE}" -B "${source_root}/scripts/curriculum/${exporter}"
            --active --output-dir "${_active_fixture_dir}"
        DEPENDS ${_active_fixture_dependencies}
        VERBATIM)
    add_custom_target(lgaed_${test_prefix}_fixtures DEPENDS ${_active_fixture_files})
    add_dependencies(lgaed_local_dependency_view_tests lgaed_${test_prefix}_fixtures)
    foreach(_lesson IN LISTS lessons)
        add_test(NAME native.${test_prefix}_${_lesson}
            COMMAND lgaed_local_dependency_view_tests "${mode}"
                "${_active_fixture_dir}/manifest.json" "${_lesson}")
        set_tests_properties(native.${test_prefix}_${_lesson}
            PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    endforeach()
endfunction()
