if(NOT DEFINED SOURCE_DIR OR NOT DEFINED OUTPUT_FILE)
  message(FATAL_ERROR "SOURCE_DIR and OUTPUT_FILE are required")
endif()

find_program(KFO_GIT_EXECUTABLE NAMES git)

set(KFO_BUILD_TAG "")
set(KFO_BUILD_DESCRIBE "")
set(KFO_BUILD_COMMIT "unknown")
set(KFO_BUILD_COMMIT_EPOCH 0)

if(KFO_GIT_EXECUTABLE)
  execute_process(
    COMMAND "${KFO_GIT_EXECUTABLE}" -C "${SOURCE_DIR}" describe --tags --abbrev=0
    RESULT_VARIABLE KFO_GIT_RESULT
    OUTPUT_VARIABLE KFO_BUILD_TAG
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(NOT KFO_GIT_RESULT EQUAL 0)
    set(KFO_BUILD_TAG "")
  endif()

  execute_process(
    COMMAND "${KFO_GIT_EXECUTABLE}" -C "${SOURCE_DIR}" describe --tags --always --dirty
    RESULT_VARIABLE KFO_GIT_RESULT
    OUTPUT_VARIABLE KFO_BUILD_DESCRIBE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(NOT KFO_GIT_RESULT EQUAL 0)
    set(KFO_BUILD_DESCRIBE "")
  endif()

  execute_process(
    COMMAND "${KFO_GIT_EXECUTABLE}" -C "${SOURCE_DIR}" rev-parse HEAD
    RESULT_VARIABLE KFO_GIT_RESULT
    OUTPUT_VARIABLE KFO_BUILD_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(NOT KFO_GIT_RESULT EQUAL 0)
    set(KFO_BUILD_COMMIT "unknown")
  endif()

  execute_process(
    COMMAND "${KFO_GIT_EXECUTABLE}" -C "${SOURCE_DIR}" show -s --format=%ct HEAD
    RESULT_VARIABLE KFO_GIT_RESULT
    OUTPUT_VARIABLE KFO_BUILD_COMMIT_EPOCH
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(NOT KFO_GIT_RESULT EQUAL 0 OR NOT KFO_BUILD_COMMIT_EPOCH MATCHES "^[0-9]+$")
    set(KFO_BUILD_COMMIT_EPOCH 0)
  endif()
endif()

if(KFO_BUILD_DESCRIBE STREQUAL "")
  set(KFO_BUILD_DESCRIBE "unknown")
endif()

function(kfo_escape_cpp OUTPUT_VAR VALUE)
  string(REPLACE "\\" "\\\\" VALUE "${VALUE}")
  string(REPLACE "\"" "\\\"" VALUE "${VALUE}")
  string(REPLACE "\n" "\\n" VALUE "${VALUE}")
  set(${OUTPUT_VAR} "${VALUE}" PARENT_SCOPE)
endfunction()

kfo_escape_cpp(KFO_BUILD_TAG_CPP "${KFO_BUILD_TAG}")
kfo_escape_cpp(KFO_BUILD_DESCRIBE_CPP "${KFO_BUILD_DESCRIBE}")
kfo_escape_cpp(KFO_BUILD_COMMIT_CPP "${KFO_BUILD_COMMIT}")

set(KFO_BUILD_INFO_CONTENT "#pragma once

#include <QtGlobal>

namespace BuildInfo {
inline constexpr const char *kTag = \"${KFO_BUILD_TAG_CPP}\";
inline constexpr const char *kDescribe = \"${KFO_BUILD_DESCRIBE_CPP}\";
inline constexpr const char *kCommit = \"${KFO_BUILD_COMMIT_CPP}\";
inline constexpr qint64 kCommitEpoch = ${KFO_BUILD_COMMIT_EPOCH};
}
")

get_filename_component(KFO_OUTPUT_DIR "${OUTPUT_FILE}" DIRECTORY)
file(MAKE_DIRECTORY "${KFO_OUTPUT_DIR}")
file(WRITE "${OUTPUT_FILE}.tmp" "${KFO_BUILD_INFO_CONTENT}")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OUTPUT_FILE}.tmp" "${OUTPUT_FILE}"
)
file(REMOVE "${OUTPUT_FILE}.tmp")
