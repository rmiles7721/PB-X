# pbxnet: network connection (TCP, TLS) and Internet message (RFC 5322 / MIME)
# code shared by pbxnews and pbxmail
add_library(pbxnet STATIC netconn.cpp article.cpp dns.cpp)
target_include_directories(pbxnet PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pbxnet PUBLIC mbedtls_pbx pb2)
if(WIN32)
  target_link_libraries(pbxnet PUBLIC ws2_32 iphlpapi)
endif()

# pbxnews - PB-X NewsLink (Usenet <-> message areas), run from an event
add_executable(pbxnews pbxnews.cpp nntp.cpp)
target_link_libraries(pbxnews PRIVATE pbbs pbxnet)
