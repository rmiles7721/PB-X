# Ported ProBoard 2.22 BBS sources (originals at the repository root).
# So far: the message bases (Hudson, JAM, Squish, *.MSG) and messages.
add_library(pbbs STATIC
  hudson.cpp jam.cpp squish.cpp msgbase.cpp msg.cpp msgarea.cpp mark.cpp postmsg.cpp
  aka.cpp msgexprt.cpp msgfind.cpp wordwrap.cpp msgdel.cpp
  io.cpp language.cpp misc.cpp showmsg.cpp readmsg.cpp qscanmsg.cpp msged.cpp
  replymsg.cpp writemsg.cpp forward.cpp msgmove.cpp showans.cpp stacking.cpp
  timer.cpp rip.cpp event.cpp online.cpp filearea.cpp
  terminal.cpp binlog.cpp strvars.cpp setarea.cpp nodelist.cpp
  session.cpp fossil.cpp tswin.cpp pbx_glue.cpp)
target_include_directories(pbbs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(pbbs PUBLIC pb2 msgapi)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(pbbs PRIVATE -fno-strict-aliasing -Wno-write-strings)
endif()
