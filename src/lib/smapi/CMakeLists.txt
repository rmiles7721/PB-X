# SMAPI (Husky project, LGPL-2.1; Scott Dudley's Squish MSGAPI under the LGPL
# since 2003) - vendored from github.com/huskyproject/smapi commit 596636b.
# Only the build script is PB-X's; sources are unchanged.
add_library(smapi STATIC
  src/api_jam.c src/api_sdm.c src/msgapi.c src/sq_area.c src/sq_hash.c
  src/sq_help.c src/sq_idx.c src/sq_kill.c src/sq_lock.c src/sq_misc.c
  src/sq_msg.c src/sq_read.c src/sq_uid.c src/sq_write.c src/structrw.c)
target_include_directories(smapi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/smapi)
target_link_libraries(smapi PUBLIC husky)
target_compile_options(smapi PRIVATE -w)
# PB-X's compat library has its own sopen(); keep huskylib's under another name
if(NOT WIN32)
  target_compile_definitions(smapi PRIVATE sopen=husky_sopen)
endif()
