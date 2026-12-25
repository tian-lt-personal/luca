cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported; use a separate build directory.")
endif()

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
  list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(luca VERSION 0.1.0 LANGUAGES CXX)

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/Re2c.cmake")
add_subdirectory(luca)
add_subdirectory(cli)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
