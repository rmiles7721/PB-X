# pbxqwk: QWK networking (docs/QWK.md)
add_executable(pbxqwk pbxqwk.cpp ../news/article.cpp)
target_include_directories(pbxqwk PRIVATE ../news ../ftn)
target_link_libraries(pbxqwk PRIVATE pbbs pbxnet pbxftn)
