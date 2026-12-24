# pbxpost: posts texts in message areas (docs/POST.md)
add_executable(pbxpost pbxpost.cpp)
target_link_libraries(pbxpost PRIVATE pbxwebdata)
