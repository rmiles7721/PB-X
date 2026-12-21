# PEX host: runs ProBoard's 16-bit PEX add-ons (see docs/PEX-HOST.md)
add_library(pex STATIC pex_loader.cpp cpu86.cpp pex_host.cpp pex_dos.cpp pex_msg.cpp pex_io.cpp)
target_include_directories(pex PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pex PUBLIC pbbs pbx_compat)

add_executable(pexinfo pexinfo.cpp)
target_link_libraries(pexinfo PRIVATE pex)

add_executable(run86 run86.cpp)
target_link_libraries(run86 PRIVATE pex)

add_executable(pexrun pexrun.cpp)
target_link_libraries(pexrun PRIVATE pex pb2)
