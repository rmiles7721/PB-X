# PB-X portability layer
add_library(pbx_compat STATIC pbx_platform.c dirport.c pbx_inifile.cpp)
target_include_directories(pbx_compat PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(WIN32)
  target_link_libraries(pbx_compat PUBLIC kernel32)
else()
  # Stand-in io.h, dos.h, share.h ... for code written for DOS/Windows
  target_include_directories(pbx_compat PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/posix)
endif()
