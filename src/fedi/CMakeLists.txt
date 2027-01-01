# PB-X on the fediverse (docs/FEDIVERSE.md): what pbxweb and pbxfedi share, and pbxfedi
add_library(pbxfedicore STATIC fedicore.cpp)
target_include_directories(pbxfedicore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src/addons/tgrelay)
target_link_libraries(pbxfedicore PUBLIC pbbs pbxnet pbxftn)
add_executable(pbxfedi pbxfedi.cpp ${CMAKE_SOURCE_DIR}/src/ftn/scanner.cpp ${CMAKE_SOURCE_DIR}/src/addons/tgrelay/http.cpp)
target_link_libraries(pbxfedi PRIVATE pbxfedicore)
if(WIN32)
  target_link_libraries(pbxfedi PRIVATE winhttp)
endif()
