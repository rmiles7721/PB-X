# pbxdraw - PB-X ANSI editor (sysop), based on New Draw (GPL 2+)
add_executable(pbxdraw pbxdraw.c ansi-esc.c bin-file.c edit-buffer.c error.c term.c tdf.c)
set_target_properties(pbxdraw PROPERTIES C_STANDARD 99)

target_compile_options(pbxdraw PRIVATE -Wno-format-truncation)

# the same editor on pbxcfg's own screen
add_library(pbxdrawlib STATIC pbxdraw.c ansi-esc.c bin-file.c edit-buffer.c error.c tdf.c term_tsw.cpp)
target_compile_definitions(pbxdrawlib PRIVATE PBXDRAW_LIB)
set_target_properties(pbxdrawlib PROPERTIES C_STANDARD 99)
target_compile_options(pbxdrawlib PRIVATE -Wno-format-truncation)
target_link_libraries(pbxdrawlib PUBLIC tswin pb2 tslib)
