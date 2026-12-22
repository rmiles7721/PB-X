# pbxnews - PB-X NewsLink (Usenet <-> message areas), run from an event
add_executable(pbxnews pbxnews.cpp nntp.cpp netconn.cpp article.cpp)
target_link_libraries(pbxnews PRIVATE pbbs mbedtls_pbx)
if(WIN32)
  target_link_libraries(pbxnews PRIVATE ws2_32)
endif()
