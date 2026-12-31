file(GLOB src *.c)
list(FILTER src EXCLUDE REGEX "/(bit_stream_reader|lh_new_decoder|pma_common|tree_decode)\\.c$")   # included by others
add_library(lhasa_pbx STATIC ${src})
target_include_directories(lhasa_pbx PUBLIC public PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT MSVC)
  target_compile_options(lhasa_pbx PRIVATE -w)
endif()
