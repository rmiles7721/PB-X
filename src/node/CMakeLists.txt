# PB-X node program (pbx) and telnet server (pbxd)
add_library(pbxconn STATIC connection.cpp petscii.cpp)
target_include_directories(pbxconn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pbxconn PUBLIC pbbs)
if(WIN32)
  target_link_libraries(pbxconn PUBLIC ws2_32)
endif()

add_executable(pbx pbx.cpp)
target_link_libraries(pbx PRIVATE pbxconn pex)

add_executable(pbxd pbxd.cpp pbxsecure.cpp pbxmqtt.cpp pbxmrc.cpp pbxmsp.cpp pbxwan.cpp pbxhooks.cpp)
target_link_libraries(pbxd PRIVATE pbxconn tswin_console ssh mbedtls_pbx mqttc pbxftn pbxnet)
target_compile_definitions(pbxd PRIVATE LIBSSH_STATIC)
target_include_directories(pbxd PRIVATE ${CMAKE_SOURCE_DIR}/src/ext/libssh/include ${CMAKE_BINARY_DIR}/src/ext/libssh/include)

add_executable(pbxipcheck pbxipcheck.cpp)
target_link_libraries(pbxipcheck PRIVATE pb2)

add_executable(pbxadduser pbxadduser.cpp)
target_link_libraries(pbxadduser PRIVATE pb2)
add_executable(pbxtext pbxtext.cpp)
target_link_libraries(pbxtext PRIVATE pb2)

# pbxjs: background scripts of JavaScript doors (docs/JAVASCRIPT.md)
add_executable(pbxjs pbxjs.cpp)
target_link_libraries(pbxjs PRIVATE pbbs)
