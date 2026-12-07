cmake_minimum_required(VERSION 3.16)
find_package(Git QUIET)

set(version "unknown")
if(Git_FOUND AND EXISTS "${HAMOOPI_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --exact-match HEAD
        WORKING_DIRECTORY "${HAMOOPI_SOURCE_DIR}"
        OUTPUT_VARIABLE tag OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
    )
    if(NOT tag STREQUAL "")
        set(version "${tag}")
    else()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
            WORKING_DIRECTORY "${HAMOOPI_SOURCE_DIR}"
            OUTPUT_VARIABLE hash OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
        )
        if(NOT hash STREQUAL "")
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" rev-parse --abbrev-ref HEAD
                WORKING_DIRECTORY "${HAMOOPI_SOURCE_DIR}"
                OUTPUT_VARIABLE branch OUTPUT_STRIP_TRAILING_WHITESPACE
            )
            set(version "${branch}@${hash}")
        endif()
    endif()
endif()

set(title "HAMOOPI ${version}")
string(REPLACE "\\" "\\\\" HAMOOPI_TITLE_C "${title}")
string(REPLACE "\"" "\\\"" HAMOOPI_TITLE_C "${HAMOOPI_TITLE_C}")
string(REPLACE "?" "\\?" HAMOOPI_TITLE_C "${HAMOOPI_TITLE_C}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/build_version.h.in"
               "${HAMOOPI_VERSION_DIR}/build_version.h" @ONLY)

if(HAMOOPI_WEB_BUILD)
    string(REPLACE "&" "&amp;" HAMOOPI_TITLE_HTML "${title}")
    string(REPLACE "<" "&lt;" HAMOOPI_TITLE_HTML "${HAMOOPI_TITLE_HTML}")
    string(REPLACE ">" "&gt;" HAMOOPI_TITLE_HTML "${HAMOOPI_TITLE_HTML}")
    configure_file("${HAMOOPI_SOURCE_DIR}/platforms/wasm/shell.html"
                   "${HAMOOPI_VERSION_DIR}/shell.html" @ONLY)
endif()
