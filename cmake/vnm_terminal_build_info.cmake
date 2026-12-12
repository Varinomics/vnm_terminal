function(vnm_terminal_git_summary out_commit out_modified repo_dir)
    set(commit "unknown")
    set(modified OFF)

    if(repo_dir AND EXISTS "${repo_dir}")
        execute_process(
            COMMAND git -C "${repo_dir}" status
                --porcelain=v2 --branch --no-ahead-behind --untracked-files=all
            RESULT_VARIABLE git_result
            OUTPUT_VARIABLE git_status
            ERROR_QUIET)
        if(git_result EQUAL 0)
            # An unborn branch reports "(initial)" but can already have changes.
            if(git_status MATCHES "(^|\n)# branch\\.oid ([0-9a-f]+)(\n|$)")
                set(commit "${CMAKE_MATCH_2}")
            endif()
        elseif(git_result MATCHES "^[0-9]+$")
            # HEAD can still be available when Git cannot read the index.
            execute_process(
                COMMAND git -C "${repo_dir}" rev-parse --is-inside-work-tree --verify HEAD
                RESULT_VARIABLE head_result
                OUTPUT_VARIABLE git_head
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
            if(head_result EQUAL 0 AND git_head MATCHES "^true\n([0-9a-f]+)$")
                set(commit "${CMAKE_MATCH_1}")
            endif()
            # A Git without the branch status options can still report changes.
            if(git_head MATCHES "^true(\n|$)")
                execute_process(
                    COMMAND git -C "${repo_dir}" status --porcelain --untracked-files=all
                    RESULT_VARIABLE git_result
                    OUTPUT_VARIABLE git_status
                    ERROR_QUIET)
            endif()
        endif()
        if(git_result EQUAL 0 AND git_status MATCHES "(^|\n)[^#\n]")
            set(modified ON)
        endif()
    endif()

    set(${out_commit} "${commit}" PARENT_SCOPE)
    set(${out_modified} "${modified}" PARENT_SCOPE)
endfunction()

function(vnm_terminal_build_info_line out_var component_name commit modified)
    set(line "${component_name}: ${commit}")
    if(modified)
        string(APPEND line " (modified files present)")
    endif()

    set(${out_var} "${line}" PARENT_SCOPE)
endfunction()

function(vnm_terminal_build_provenance_text
    out_var
    build_date
    environment_policy_provider
    terminal_dir
    surface_dir
    chrome_dir)
    vnm_terminal_git_summary(
        terminal_commit
        terminal_modified
        "${terminal_dir}")
    vnm_terminal_git_summary(
        surface_commit
        surface_modified
        "${surface_dir}")
    vnm_terminal_git_summary(
        chrome_commit
        chrome_modified
        "${chrome_dir}")

    vnm_terminal_build_info_line(
        terminal_line
        "vnm_terminal"
        "${terminal_commit}"
        "${terminal_modified}")
    vnm_terminal_build_info_line(
        surface_line
        "vnm_terminal_surface"
        "${surface_commit}"
        "${surface_modified}")
    vnm_terminal_build_info_line(
        chrome_line
        "vnm_qml_chrome"
        "${chrome_commit}"
        "${chrome_modified}")

    string(CONCAT text
        "Build date: ${build_date}\n"
        "Environment policy: ${environment_policy_provider}\n"
        "${terminal_line}\n${surface_line}\n${chrome_line}")
    set(${out_var} "${text}" PARENT_SCOPE)
endfunction()

function(vnm_terminal_cxx_string_literal out_var value)
    string(REPLACE "\\" "\\\\" escaped "${value}")
    string(REPLACE "\"" "\\\"" escaped "${escaped}")
    string(REPLACE "\n" "\\n" escaped "${escaped}")

    set(${out_var} "\"${escaped}\"" PARENT_SCOPE)
endfunction()
