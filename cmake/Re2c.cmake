include_guard(DIRECTORY)

set(LUCA_RE2C_STDLIB_DIR "${CMAKE_CURRENT_LIST_DIR}/../tools/re2c/stdlib")

# re2c runs on the build host, including when the project is cross-compiled.
if(NOT RE2C_EXECUTABLE)
  string(TOLOWER "${CMAKE_HOST_SYSTEM_PROCESSOR}" _re2c_host_processor)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND
     _re2c_host_processor MATCHES "^(x86_64|amd64)$")
    set(RE2C_EXECUTABLE "${CMAKE_CURRENT_LIST_DIR}/../tools/linux/x86_64/re2c")
  elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows" AND
         _re2c_host_processor MATCHES "^(x86_64|amd64)$")
    get_filename_component(RE2C_EXECUTABLE "${CMAKE_CURRENT_LIST_DIR}/../tools/win32/amd64/re2c.exe" ABSOLUTE)
  else()
    message(FATAL_ERROR
      "No bundled re2c for host ${CMAKE_HOST_SYSTEM_NAME}/${CMAKE_HOST_SYSTEM_PROCESSOR}; "
      "set RE2C_EXECUTABLE to a host executable.")
  endif()
endif()
set(RE2C_EXECUTABLE "${RE2C_EXECUTABLE}" CACHE FILEPATH "Host re2c executable")

execute_process(
  COMMAND "${RE2C_EXECUTABLE}" --version
  RESULT_VARIABLE _re2c_result
  OUTPUT_VARIABLE RE2C_VERSION_STRING
  ERROR_VARIABLE _re2c_error
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_STRIP_TRAILING_WHITESPACE
)
if(NOT _re2c_result STREQUAL "0")
  message(FATAL_ERROR
    "Cannot run re2c at '${RE2C_EXECUTABLE}': ${_re2c_result} ${_re2c_error}")
endif()

if(NOT TARGET luca::re2c)
  add_executable(luca::re2c IMPORTED GLOBAL)
endif()
set_target_properties(luca::re2c PROPERTIES IMPORTED_LOCATION "${RE2C_EXECUTABLE}")

unset(_re2c_host_processor)
unset(_re2c_result)
unset(_re2c_error)
