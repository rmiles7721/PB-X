add_library(qrcodegen_pbx STATIC qrcodegen.c)
target_include_directories(qrcodegen_pbx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
