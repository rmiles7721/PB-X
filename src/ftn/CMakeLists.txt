# PB-X FidoNet: library (addresses, settings, packets, ...) and tools
add_library(pbxftn STATIC ftnaddr.cpp ftncfg.cpp)
target_include_directories(pbxftn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pbxftn PUBLIC pbx_compat)

add_executable(pbxtoss pbxtoss.cpp)
target_link_libraries(pbxtoss PRIVATE pbxftn)
