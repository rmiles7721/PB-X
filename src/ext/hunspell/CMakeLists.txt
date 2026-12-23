# Hunspell 1.7.2 (static) - the message editor's spell check
add_library(hunspell_pbx STATIC
  affentry.cxx affixmgr.cxx csutil.cxx filemgr.cxx hashmgr.cxx hunspell.cxx
  hunzip.cxx phonet.cxx replist.cxx suggestmgr.cxx)
target_include_directories(hunspell_pbx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(hunspell_pbx PUBLIC HUNSPELL_STATIC)
set_target_properties(hunspell_pbx PROPERTIES CXX_STANDARD 11)
if(NOT MSVC)
  target_compile_options(hunspell_pbx PRIVATE -w)
endif()
