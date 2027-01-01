# dr_wav 0.14.7, dr_mp3 0.7.5 (github.com/mackron/dr_libs) and stb_vorbis 1.25
# (github.com/nothings/stb): public domain.  Unchanged; audio.c compiles them.
add_library(audio_pbx STATIC audio.c)
target_include_directories(audio_pbx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT MSVC)
  target_compile_options(audio_pbx PRIVATE -w)
endif()
