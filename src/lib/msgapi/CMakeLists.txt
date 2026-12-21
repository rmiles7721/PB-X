# Squish MSGAPI 2.00 (Scott J. Dudley) - Squish and *.MSG message bases
add_library(msgapi STATIC
  1stchar.c msgapi.c api_sdm.c api_sq.c cvtdate.c date2bin.c dosdate.c
  fexist.c ffind.c flush.c months.c parsenn.c qksort.c strftim.c
  stristr.c strocpy.c trail.c weekday.c sqcompat.c)
target_include_directories(msgapi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(msgapi PUBLIC pbx_compat)

# Old code that relies on type punning between structures
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(msgapi PRIVATE -fno-strict-aliasing)
endif()
