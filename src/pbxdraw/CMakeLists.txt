# pbxdraw - PB-X ANSI editor (sysop), based on New Draw (GPL 2+)
add_executable(pbxdraw pbxdraw.c ansi-esc.c bin-file.c edit-buffer.c error.c term.c tdf.c)
set_target_properties(pbxdraw PROPERTIES C_STANDARD 99)

