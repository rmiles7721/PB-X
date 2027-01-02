# PROCFG - ProBoard's configuration program (2.22 source, ported).
# The objects of the original MAKEFILE (EDITFILE and EDITSTAT were not
# part of it).
add_executable(procfg
  procfg.cpp editaka.cpp editlim.cpp editmac.cpp editmenu.cpp editarea.cpp
  listedit.cpp editprot.cpp editsys.cpp edituser.cpp events.cpp editpvt.cpp
  language.cpp sel_lang.cpp extsel.cpp flags.cpp promisc.cpp editvtpl.cpp
  template.cpp editgrp.cpp editlcol.cpp editnode.cpp area.cpp misc.cpp editpbx.cpp editftn.cpp
  filebrowse.cpp netmail.cpp areanet.cpp editecho.cpp search.cpp
  langview.cpp ../web/ansiscreen.cpp)
target_include_directories(procfg PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(procfg PRIVATE pbxftn pbxdrawlib tswin_console tswin pb2 tslib addonget)
target_compile_options(procfg PRIVATE -w)
# pbxcfg.exe, so it never replaces a DOS PROCFG.EXE in the same folder
set_target_properties(procfg PROPERTIES OUTPUT_NAME pbxcfg)
if(WIN32)
  # PB-X: its own window (guiwin.cpp), no console window behind it
  target_link_options(procfg PRIVATE -mwindows)
  target_link_libraries(procfg PRIVATE gdi32)
endif()
