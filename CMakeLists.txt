cmake_minimum_required(VERSION 3.16)
project(PBX VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_subdirectory(src/compat)
add_subdirectory(src/lib/tslib)
add_subdirectory(src/lib/msgapi)
add_subdirectory(src/lib/pblib)

option(PBX_BUILD_TESTS "Build the PB-X test programs" ON)
if(PBX_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
