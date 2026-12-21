cmake_minimum_required(VERSION 3.16)
project(PBX VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Windows: link the GCC runtime statically so the .exe files run on any PC
# without extra DLLs (libgcc_s, libstdc++, libwinpthread)
if(MINGW)
  add_link_options(-static -static-libgcc -static-libstdc++)
endif()

add_subdirectory(src/compat)
add_subdirectory(src/lib/tslib)
add_subdirectory(src/lib/huskylib)
add_subdirectory(src/lib/smapi)
add_subdirectory(src/lib/pblib)
add_subdirectory(src/pb2)
add_subdirectory(src/lib/tswin)
add_subdirectory(src/bbs)
add_subdirectory(src/pex)
add_subdirectory(src/node)
add_subdirectory(src/procfg)

option(PBX_BUILD_TESTS "Build the PB-X test programs" ON)
if(PBX_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
