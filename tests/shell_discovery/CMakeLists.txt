cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(vnm_terminal_shell_discovery_tests LANGUAGES CXX)
    enable_testing()
    add_subdirectory(../../shells shells)
endif()

add_executable(vnm_terminal_shell_discovery_tests shell_discovery_tests.cpp)
target_link_libraries(vnm_terminal_shell_discovery_tests PRIVATE
    vnm_terminal::vnm_terminal_default_shell)
set_target_properties(vnm_terminal_shell_discovery_tests PROPERTIES AUTOMOC OFF)
add_test(NAME vnm_terminal_shell_discovery_tests COMMAND vnm_terminal_shell_discovery_tests)
set_tests_properties(vnm_terminal_shell_discovery_tests PROPERTIES TIMEOUT 30)
