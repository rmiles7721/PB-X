# TSLIB - general purpose library (strings, dates, files, directory scans)
add_library(tslib STATIC
  bitarray.cpp copyfile.cpp crc32.cpp date.cpp dirfunc.cpp
  dirscan.cpp dstring.cpp file.cpp fname.cpp form.cpp fuzzy.cpp
  inivar.cpp misc.cpp mod97.cpp)
target_include_directories(tslib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tslib PUBLIC pbx_compat)

# Old code that relies on type punning between structures
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(tslib PRIVATE -fno-strict-aliasing)
endif()
