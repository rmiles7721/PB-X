# PB-X FidoNet: library (addresses, settings, packets, ...) and tools
add_library(pbxftn STATIC ftnaddr.cpp ftncfg.cpp ftnmsg.cpp ftnarc.cpp ftnout.cpp dupes.cpp areagroups.cpp)
target_include_directories(pbxftn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pbxftn PUBLIC pbx_compat miniz_pbx)

add_executable(pbxtoss pbxtoss.cpp tosser.cpp scanner.cpp areafix.cpp areareq.cpp tic.cpp autoarea.cpp nodelists.cpp netmailtool.cpp)
target_link_libraries(pbxtoss PRIVATE pbxftn pbbs)

add_executable(pbxbink pbxbink.cpp ftnxfer.cpp)
target_link_libraries(pbxbink PRIVATE pbxftn pbxnet)
add_dependencies(pbxbink pbxbinkd)

add_executable(pbxfreq pbxfreq.cpp)
target_link_libraries(pbxfreq PRIVATE pbxftn pbbs)
