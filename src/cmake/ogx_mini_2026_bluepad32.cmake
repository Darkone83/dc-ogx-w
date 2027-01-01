# Apply the OGX-Mini 2026 Bluepad32 patches that its pinned fork doesn't contain.
# The .diff files are unmodified copies from Firmware/external/patches.
#
# - Switch: retry and time out each setup step, and sleep cleanly on request.
# - Output queue: the 32-slot queue dropped packets when full, including the
#   packet that stops rumble. The replacement holds about 270 rumble packets.
#
# Run after xbox_ble_security_gate.cmake extracts a clean tree and before the
# other overlays. That step deletes the marker whenever it rebuilds the tree.
function(dc_ogx_prepare_ogx_mini_2026_bluepad32 bluepad_dir)
    set(_marker "${bluepad_dir}/.dc_ogx_ogx_mini_2026_patches")
    set(_base "${bluepad_dir}/src/components/bluepad32")
    if(NOT EXISTS "${_marker}")
        # Without a ceiling, git finds the project repository above the build
        # directory, skips every path in the patch, and still reports success.
        get_filename_component(_ceiling "${bluepad_dir}" DIRECTORY)
        foreach(_name switch_enable_vibration switch_setup_robustness switch_request_sleep
                      switch_pair_imu switch_rumble_intensity output_ring_buffer)
            execute_process(
                COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${_ceiling}"
                        "${GIT_EXECUTABLE}" apply --ignore-whitespace
                        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/patches/bluepad32/bluepad32_${_name}.diff"
                WORKING_DIRECTORY "${bluepad_dir}"
                RESULT_VARIABLE _result ERROR_VARIABLE _error)
            if(NOT _result EQUAL 0)
                message(FATAL_ERROR "OGX-Mini 2026 patch ${_name} failed: ${_error}")
            endif()
        endforeach()
        file(WRITE "${_marker}" "applied\n")
    endif()
    dc_ogx_require_source_fragment("${_base}/include/uni_circular_buffer.h"
        "#define UNI_CIRCULAR_BUFFER_SIZE 4096" "OGX-Mini 2026 output queue")
    dc_ogx_require_source_fragment("${_base}/parser/uni_hid_parser_switch.c"
        "uni_hid_parser_switch_request_sleep" "OGX-Mini 2026 Switch setup")

    # Upstream drops a Classic link after 750 ms of silence. This firmware also
    # runs Wi-Fi on the same radio, so allow longer fades. The Bluetooth default
    # of 20 s would leave the console holding the last input for that long.
    math(EXPR _slots "${DC_OGX_BT_CLASSIC_SUPERVISION_MS} * 8 / 5")
    file(READ "${_base}/bt/uni_bt_bredr.c" _bredr)
    string(REGEX REPLACE "(#define OGXM_CLASSIC_LINK_SUPERVISION_TIMEOUT) [0-9]+" "\\1 ${_slots}"
        _bredr_new "${_bredr}")
    string(FIND "${_bredr_new}" "#define OGXM_CLASSIC_LINK_SUPERVISION_TIMEOUT ${_slots}" _found)
    if(_found EQUAL -1)
        message(FATAL_ERROR "Pinned Bluepad32 has no Classic supervision timeout")
    endif()
    if(NOT _bredr STREQUAL _bredr_new)
        file(WRITE "${_base}/bt/uni_bt_bredr.c" "${_bredr_new}")
    endif()
    message(STATUS "dc-ogx-w: OGX-Mini 2026 Bluepad32 patches verified")
endfunction()
