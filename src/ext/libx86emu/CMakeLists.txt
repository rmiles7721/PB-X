add_library(x86emu STATIC api.c decode.c mem.c ops.c ops2.c prim_ops.c)
target_include_directories(x86emu PUBLIC include)
target_compile_options(x86emu PRIVATE -w)
