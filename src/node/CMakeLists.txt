# PB-X node program (pbx) and telnet server (pbxd)
add_library(pbxconn STATIC connection.cpp)
target_include_directories(pbxconn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pbxconn PUBLIC pbbs)
if(WIN32)
  target_link_libraries(pbxconn PUBLIC ws2_32)
endif()

add_executable(pbx pbx.cpp)
target_link_libraries(pbx PRIVATE pbxconn pex)

add_executable(pbxd pbxd.cpp)
target_link_libraries(pbxd PRIVATE pbxconn tswin_console)

add_executable(pbxipcheck pbxipcheck.cpp)
target_link_libraries(pbxipcheck PRIVATE pb2)

add_executable(pbxadduser pbxadduser.cpp)
target_link_libraries(pbxadduser PRIVATE pb2)
add_executable(pbxtext pbxtext.cpp)
target_link_libraries(pbxtext PRIVATE pb2)
