cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(vnm_terminal_shells LANGUAGES CXX)
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Core)
include(GNUInstallDirs)

add_library(vnm_terminal_default_shell STATIC
    ../include/vnm_terminal/default_shell.h
    ../include/vnm_terminal/shell_discovery.h
    ../include/vnm_terminal/internal/shell_discovery.h
    ../src/default_shell.cpp
    ../src/shell_discovery.cpp
)
add_library(vnm_terminal::vnm_terminal_default_shell ALIAS vnm_terminal_default_shell)
target_include_directories(vnm_terminal_default_shell PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
target_link_libraries(vnm_terminal_default_shell PUBLIC Qt6::Core)
target_compile_features(vnm_terminal_default_shell PUBLIC cxx_std_20)
set_target_properties(vnm_terminal_default_shell PROPERTIES AUTOMOC OFF)

if(MSVC)
    target_compile_options(vnm_terminal_default_shell PRIVATE /FS)
endif()
