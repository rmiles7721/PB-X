# pbxpost: posts texts in message areas (docs/POST.md)
add_executable(pbxpost pbxpost.cpp)
target_link_libraries(pbxpost PRIVATE pbxwebdata)

# pbxmaint: nightly and weekly clean-up (docs/MAINT.md)
add_executable(pbxmaint pbxmaint.cpp)
target_link_libraries(pbxmaint PRIVATE pbxwebdata pbxftn)

# pbximport: Mystic BBS users into PB-X (docs/IMPORT.md)
add_executable(pbximport pbximport.cpp)
target_link_libraries(pbximport PRIVATE pbxwebdata)
