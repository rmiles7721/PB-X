# pbxpost: posts texts in message areas (docs/POST.md)
add_executable(pbxpost pbxpost.cpp bbslist.cpp)
target_link_libraries(pbxpost PRIVATE pbxwebdata pbxftn)

# pbxmaint: nightly and weekly clean-up (docs/MAINT.md)
add_executable(pbxmaint pbxmaint.cpp)
target_link_libraries(pbxmaint PRIVATE pbxwebdata pbxftn)

# pbximport: a Mystic BBS board's users and messages into PB-X (docs/IMPORT.md)
add_executable(pbximport pbximport.cpp import_messages.cpp)
target_link_libraries(pbximport PRIVATE pbxwebdata pbxftn)
