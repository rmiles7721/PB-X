# PBLIB - ProBoard data structures (users, config, areas, languages)
add_library(pblib STATIC pblib.cpp user.cpp language.cpp)
target_include_directories(pblib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pblib PUBLIC tslib)

# Old code that relies on type punning between structures
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(pblib PRIVATE -fno-strict-aliasing)
endif()
