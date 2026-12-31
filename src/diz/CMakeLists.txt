# descriptions from inside archives (docs/UPLOADS.md): what pbx and pbxdiz share, and pbxdiz
find_package(Threads REQUIRED)
add_library(dizcore STATIC dizcore.cpp oldzip.cpp rundiz.cpp)
target_include_directories(dizcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(dizcore PUBLIC miniz_pbx pb2 PRIVATE pbxnet)

add_executable(pbxdiz pbxdiz.cpp)
target_link_libraries(pbxdiz PRIVATE dizcore archive_pbx lhasa_pbx Threads::Threads)
