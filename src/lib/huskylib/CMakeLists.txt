# huskylib (Husky project, LGPL-2.1) - vendored from github.com/huskyproject/huskylib
# commit d3c0c1c.  Only the build script is PB-X's; sources are unchanged.
add_library(husky STATIC
  src/adcase.c src/calendar.c src/cmpfname.c src/crc.c src/cvtdate.c
  src/dirlayer.c src/fexist.c src/ffind.c src/ftnaddr.c src/genmsgid.c
  src/genverst.c src/getfree.c src/ioutil.c src/locking.c src/log.c
  src/mapfile.c src/memory.c src/patmat.c src/qksort.c src/recode.c
  src/setfsize.c src/strext.c src/strftime.c src/tdelay.c src/temp.c
  src/tree.c src/version.c src/xstr.c)
target_include_directories(husky PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/huskylib)
if(WIN32)
  target_compile_definitions(husky PUBLIC __NT__ WINNT)
else()
  target_compile_definitions(husky PUBLIC UNIX HAS_SIGNAL_H)
endif()
target_compile_options(husky PRIVATE -w)
# PB-X's compat library has its own sopen(); keep huskylib's under another name
if(NOT WIN32)
  target_compile_definitions(husky PRIVATE sopen=husky_sopen)
endif()
