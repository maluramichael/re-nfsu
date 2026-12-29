# The version of a build in the form of the workflow: the tag without "v", else dev-<commit>, "+" with uncommitted changes of the code.
# Taken at configure time; the build scripts configure on every run. Prints it with: cmake -P cmake/Version.cmake
set(NFSU_VERSION "" CACHE STRING "Version of re-nfsu, empty: from git")
set(version "${NFSU_VERSION}")
# 0.0.0 was the default of older build folders, their cache still has it.
if(version STREQUAL "" OR version STREQUAL "0.0.0")
  set(version "0.0.0")
  get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
  find_package(Git QUIET)
  if(Git_FOUND AND EXISTS "${root}/.git")
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${root}" rev-parse HEAD
      RESULT_VARIABLE failed OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${root}" describe --tags --exact-match --match "v*"
      OUTPUT_VARIABLE tag OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    # Only what goes into the programs: a log file or a changed document does not make another game.
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${root}" status --porcelain -- CMakeLists.txt cmake app engine launcher setup
      OUTPUT_VARIABLE changes ERROR_QUIET)
    if(NOT failed)
      string(SUBSTRING "${commit}" 0 7 commit)
      set(version "dev-${commit}")
      if(tag)
        string(SUBSTRING "${tag}" 1 -1 version)
      endif()
      if(changes)
        string(APPEND version "+")
      endif()
    endif()
  endif()
endif()
if(CMAKE_SCRIPT_MODE_FILE)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${version}")
else()
  # A header and no compile definition: a new commit then rebuilds only the files that show the version.
  file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/nfsu_version.h"
    CONTENT "#pragma once\n#define NFSU_VERSION \"@version@\"\n" @ONLY)
  include_directories("${CMAKE_BINARY_DIR}/generated")
endif()
