cmake_minimum_required(VERSION 3.30)
project(vnm_terminal_controls_tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(BUILD_TESTING OFF CACHE BOOL "Dependency test suites" FORCE)
set(VNM_TERMINAL_BUILD_STANDALONE_APP OFF CACHE BOOL "" FORCE)
set(VNM_TERMINAL_APP_SUPPORT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(VNM_TERMINAL_SURFACE_BUILD_TESTING OFF CACHE BOOL "" FORCE)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Qml Quick QuickLayouts QuickControls2 QuickShapes Test)
get_filename_component(terminal "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_subdirectory("${terminal}" terminal)
enable_testing()

qt_add_executable(vnm_terminal_controls_tests controls_tests.cpp)
target_link_libraries(vnm_terminal_controls_tests PRIVATE vnm_terminal::vnm_terminal_controls Qt6::Test)
add_test(NAME vnm_terminal_controls_tests COMMAND vnm_terminal_controls_tests)

# The original native tests exercise the unchanged Surface constructors and
# QML resources through the same extracted controls target.
qt_add_executable(vnm_terminal_native_controls_tests ../terminal_app/app_support_tests.cpp)
target_compile_definitions(vnm_terminal_native_controls_tests PRIVATE
    VNM_QML_CONTENTS_DISCARDED=$<CONFIG:Release>)
target_include_directories(vnm_terminal_native_controls_tests PRIVATE "${terminal}/src")
target_link_libraries(vnm_terminal_native_controls_tests PRIVATE
    vnm_terminal::vnm_terminal_app_support vnm::fonts Qt6::Test)
add_test(NAME vnm_terminal_native_controls_tests COMMAND vnm_terminal_native_controls_tests)

qt_add_executable(vnm_terminal_palette_contract_tests
    "${VNM_TERMINAL_SURFACE_SOURCE_DIR}/tests/terminal_canvas_renderer/terminal_canvas_contract_tests.cpp")
target_link_libraries(vnm_terminal_palette_contract_tests PRIVATE
    vnm_terminal_surface::vnm_terminal_surface_renderer)
target_include_directories(vnm_terminal_palette_contract_tests PRIVATE
    "${VNM_TERMINAL_SURFACE_SOURCE_DIR}/tests")
add_test(NAME vnm_terminal_palette_contract_tests COMMAND vnm_terminal_palette_contract_tests)

set_tests_properties(vnm_terminal_controls_tests vnm_terminal_native_controls_tests
    vnm_terminal_palette_contract_tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1;QT_QUICK_CONTROLS_STYLE=Basic"
    TIMEOUT 90)

set(LOGONOMIC_TERMINAL_SEARCH_TEST_MODULE "" CACHE FILEPATH "Optional native owner integration tests")
if(LOGONOMIC_TERMINAL_SEARCH_TEST_MODULE)
    include("${LOGONOMIC_TERMINAL_SEARCH_TEST_MODULE}")
endif()
