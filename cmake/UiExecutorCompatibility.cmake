# A native configuration must not combine iiGUI and iiSDKCore binaries with
# different UiExecutor submission layouts. The probe is an isolated test
# executable: it creates no window and accesses no external service. Cross
# builds cannot execute the target probe and require target-side verification.
function(society_check_ui_executor_compatibility)
    if(CMAKE_CROSSCOMPILING)
        message(STATUS "Skipping native iiGUI/iiSDKCore execution ABI probe while cross-compiling")
        return()
    endif()
    try_run(run_result compile_result
        SOURCE_FROM_FILE ui_executor_abi.cpp "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tests/ui_executor_abi.cpp"
        CMAKE_FLAGS "-DCMAKE_CXX_STANDARD=23" "-DCMAKE_CXX_STANDARD_REQUIRED=ON"
        LINK_LIBRARIES iiGUI::iiGUI iiSDKCore::Runtime
        NO_CACHE
        COMPILE_OUTPUT_VARIABLE compile_output
        RUN_OUTPUT_VARIABLE run_output)
    if(NOT compile_result)
        message(FATAL_ERROR "Could not compile the iiGUI/iiSDKCore execution ABI probe:\n${compile_output}")
    endif()
    if(NOT "${run_result}" STREQUAL "0")
        message(FATAL_ERROR "iiGUI and the selected iiSDKCore execution ABI are incompatible; rebuild iiGUI against the selected iiSDKCore before building Society. Probe: ${run_output}")
    endif()
endfunction()

# iiNetwork also exchanges Core task tokens with the selected runtime. Admit
# and cancel a request without pumping the event loop, so no transfer starts.
# As with the UI probe, target-side verification is required for cross builds.
function(society_check_network_runtime_compatibility)
    if(CMAKE_CROSSCOMPILING)
        message(STATUS "Skipping native iiNetwork/iiSDKCore execution ABI probe while cross-compiling")
        return()
    endif()
    try_run(run_result compile_result
        SOURCE_FROM_FILE network_runtime_abi.cpp "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tests/network_runtime_abi.cpp"
        CMAKE_FLAGS "-DCMAKE_CXX_STANDARD=23" "-DCMAKE_CXX_STANDARD_REQUIRED=ON"
        LINK_LIBRARIES iiNetwork::iiNetwork iiSDKCore::Runtime
        NO_CACHE
        COMPILE_OUTPUT_VARIABLE compile_output
        RUN_OUTPUT_VARIABLE run_output)
    if(NOT compile_result)
        message(FATAL_ERROR "Could not compile the iiNetwork/iiSDKCore execution ABI probe:\n${compile_output}")
    endif()
    if(NOT "${run_result}" STREQUAL "0")
        message(FATAL_ERROR "iiNetwork and the selected iiSDKCore execution ABI are incompatible; rebuild iiNetwork against the selected iiSDKCore before building Society. Probe: ${run_output}")
    endif()
endfunction()
