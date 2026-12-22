# PB-X add-on interface (pbx_addon.h) and the loader pbx and pbxd use
add_library(pbxaddon STATIC pbx_addons.cpp)
target_include_directories(pbxaddon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pbxaddon PUBLIC pb2 ${CMAKE_DL_LIBS})
