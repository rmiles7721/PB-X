# TSWIN text-window library (PB-X's own; the original is lost - its
# interface was recovered, see src/pb2/tswin.hpp)
#   tswin          screen, windows, forms, lists, menus (in memory)
#   tswin_console  shows that screen on a real console (PROCFG)
add_library(tswin STATIC tswin.cpp widgets.cpp)
target_link_libraries(tswin PUBLIC pb2)

add_library(tswin_console STATIC console.cpp guiwin.cpp)
target_link_libraries(tswin_console PUBLIC tswin)
if(WIN32)
  target_link_libraries(tswin_console PUBLIC gdi32)
endif()
