find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD WORKING_DIRECTORY "${SOURCE}"
  OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${GIT_EXECUTABLE}" describe --tags --exact-match HEAD WORKING_DIRECTORY "${SOURCE}"
  OUTPUT_VARIABLE tag OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=normal WORKING_DIRECTORY "${SOURCE}"
  OUTPUT_VARIABLE modified OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT tag MATCHES "^v?([0-9]+[.][0-9]+[.][0-9]+([-+][a-zA-Z0-9.+-]+)?)$")
  set(version "0.1.0-dev")
else()
  set(version "${CMAKE_MATCH_1}")
endif()
if(modified)
  string(APPEND version "+local")
endif()
file(CONFIGURE OUTPUT "${OUTPUT}" CONTENT "#pragma once\n#define LIVE_VERSION \"@version@\"\n#define LIVE_COMMIT \"@commit@\"\n" @ONLY)
