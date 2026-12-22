# Mbed TLS 3.6.2 (vendored, see README.PBX) - TLS for pbxnews
file(GLOB MBEDTLS_SRC ${CMAKE_CURRENT_SOURCE_DIR}/library/*.c)
add_library(mbedtls_pbx STATIC ${MBEDTLS_SRC})
target_include_directories(mbedtls_pbx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
                                       PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/library)
if(WIN32)
  target_link_libraries(mbedtls_pbx PUBLIC ws2_32 bcrypt)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mbedtls_pbx PRIVATE -w)
endif()
