add_library(md4c_pbx STATIC md4c.c)
target_include_directories(md4c_pbx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(md4c_pbx PRIVATE MD4C_USE_UTF8)
