if(NOT DEFINED expected_exit_code)
    message(FATAL_ERROR "expected_exit_code is required")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/vnm_terminal_cmake_script_helpers.cmake")

if(NOT DEFINED expected_output_regex)
    message(FATAL_ERROR "expected_output_regex is required")
endif()

vnm_terminal_script_command_args(command_args)

vnm_terminal_script_expect_process_exit("${expected_exit_code}")

set(combined_output "${stdout_text}\n${stderr_text}")
if(NOT combined_output MATCHES "${expected_output_regex}")
    message(FATAL_ERROR
        "expected output to match ${expected_output_regex}\n"
        "stdout:\n${stdout_text}\n"
        "stderr:\n${stderr_text}")
endif()
