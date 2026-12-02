# Authenticated output-label proposals use the published lesson bytes and the
# same revision helper used by authoring. The active curriculum is never edited.
function(lgaed_add_prediction_output_label_tests root)
    set(_label_dir "${CMAKE_CURRENT_BINARY_DIR}/test-fixtures/prediction-output-label")
    set(_label_files "${_label_dir}/before.json" "${_label_dir}/after.json" "${_label_dir}/chain.json" "${_label_dir}/manifest.json"
        "${_label_dir}/course.json" "${_label_dir}/unit.json")
    add_custom_command(OUTPUT ${_label_files}
        COMMAND "${Python3_EXECUTABLE}" -B "${root}/scripts/curriculum/output_label_fixture_source.py"
            --output-dir "${_label_dir}"
        DEPENDS "${root}/scripts/curriculum/output_label_fixture_source.py"
            "${root}/scripts/curriculum/stable_state_layout.py"
            "${root}/scripts/curriculum/output_label_revision.py"
            "${root}/scripts/curriculum/code_format_compat.py"
        COMMENT "Authenticating the original exact prediction and its paired output-label revision"
        VERBATIM)
    add_custom_target(lgaed_prediction_output_label_fixtures DEPENDS ${_label_files})
    add_dependencies(lgaed_exact_prediction_view_tests lgaed_prediction_output_label_fixtures lgaed_cpp_tool_host)
    add_test(NAME native.prediction_output_label_authoring
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
            -s "${root}/scripts/curriculum" -p test_output_label_revision.py -v)
    set_tests_properties(native.prediction_output_label_authoring PROPERTIES TIMEOUT 90)
    add_test(NAME native.prediction_output_label_revision
        COMMAND lgaed_exact_prediction_view_tests --output-label-revision "${_label_dir}")
    set_tests_properties(native.prediction_output_label_revision PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
endfunction()
