# PB-X compatibility layer for ProBoard 2.x code and PEX files:
#   pb2_sdk.h   - ProBoard 2.x records exactly as PEX files see them
#   tslib.hpp   - 2.x TSLIB names (String, Date, Time, File ...) with
#                 3-byte dates and times, on top of the 3.0 TSLIB
add_library(pb2 STATIC date2.cpp tslib2.cpp pb_lib.cpp pbx_settings.cpp pbx_dbglog.cpp pbx_newscfg.cpp pbx_access.cpp pbx_textfiles.cpp pbx_themes.cpp pbx_python.cpp pbx_watch.cpp)
target_include_directories(pb2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pb2 PUBLIC tslib mbedtls_pbx pbx_compat)
