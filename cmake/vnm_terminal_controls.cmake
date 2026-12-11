include_guard(GLOBAL)

# The original search and preference controls can present a remote terminal
# without constructing a local process or retained-history owner.
function(vnm_terminal_add_controls)
    if(TARGET vnm_terminal::vnm_terminal_controls)
        return()
    endif()
    foreach(dependency IN ITEMS vnm_terminal_surface::vnm_terminal_surface_renderer
            vnm_qml_chrome::vnm_qml_chrome vnm::fonts)
        if(NOT TARGET ${dependency})
            message(FATAL_ERROR "Terminal controls require the owning target ${dependency}")
        endif()
    endforeach()
    if(NOT COMMAND vnm_add_qml_resources)
        message(FATAL_ERROR "Terminal controls require the owning vnm_cmake QML resource helper")
    endif()
    get_filename_component(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    add_library(vnm_terminal_controls STATIC
        "${source}/src/app_settings.cpp"
        "${source}/src/terminal_display_settings.cpp"
        "${source}/src/terminal_search_model.cpp"
        "${source}/src/terminal_search_bar.cpp"
        "${source}/src/terminal_search_shortcuts.cpp"
        "${source}/src/terminal_settings_controller.cpp"
        "${source}/src/terminal_settings_model.cpp"
        "${source}/src/terminal_settings_window.cpp"
        "${source}/src/terminal_settings_dialog.cpp"
        "${source}/src/qml_chrome.cpp"
        "${source}/src/terminal_controls_resources.cpp"
        "${source}/include/vnm_terminal/app_support/terminal_search_model.h"
        "${source}/include/vnm_terminal/app_support/terminal_search_bar.h"
        "${source}/include/vnm_terminal/app_support/terminal_settings_controller.h"
        "${source}/include/vnm_terminal/app_support/terminal_settings_model.h"
        "${source}/include/vnm_terminal/app_support/terminal_settings_window.h"
        "${source}/include/vnm_terminal/app_support/terminal_settings_dialog.h"
        "${source}/include/vnm_terminal/app_support/qml_chrome.h")
    add_library(vnm_terminal::vnm_terminal_controls ALIAS vnm_terminal_controls)
    set_target_properties(vnm_terminal_controls PROPERTIES AUTOMOC ON)
    if(MSVC)
        target_compile_options(vnm_terminal_controls PRIVATE /FS)
    endif()
    target_compile_features(vnm_terminal_controls PUBLIC cxx_std_20)
    target_include_directories(vnm_terminal_controls
        PUBLIC "$<BUILD_INTERFACE:${source}/include>" "$<INSTALL_INTERFACE:include>"
        PRIVATE "${source}/src")
    target_link_libraries(vnm_terminal_controls PUBLIC
        vnm_terminal_surface::vnm_terminal_surface_renderer
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
        PRIVATE vnm_qml_chrome::vnm_qml_chrome vnm::fonts)
    set(qml_files)
    foreach(name IN ITEMS TerminalSettingsStyle TerminalSettingsScrollBar
            TerminalSettingsComboBox TerminalSettingsSpinBox TerminalSettingsSwitch
            TerminalSettingsProgressBar terminal_qml_chrome terminal_search_bar terminal_settings_window)
        set(file "${source}/qml/${name}.qml")
        set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}.qml")
        list(APPEND qml_files "${file}")
    endforeach()
    vnm_add_qml_resources(vnm_terminal_controls
        URI vnm_terminal VERSION 1.0 RESOURCE_PREFIX "/" GENERATE_QMLDIR
        QML_FILES ${qml_files})
endfunction()
