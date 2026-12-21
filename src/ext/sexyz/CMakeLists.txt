# SEXYZ - Synchronet External X/Y/ZMODEM, vendored for PB-X as its
# bundled file transfer protocol (GPLv2 or later / LGPL; see the headers).
# Source: Synchronet git 2ea858d5 (21 Dec 2026), the stand-alone set that
# src/sbbs3/sexyz_release/mksexyzsrc.sh cuts.  Unchanged.
set(SEXYZ_SRCS sexyz.c xmodem.c zmodem.c ringbuf.c nopen.c date_str.c telnet.c
    crc16.c crc32.c datewrap.c dirwrap.c filewrap.c genwrap.c ini_file.c
    netwrap.c os_info.c sockwrap.c str_list.c threadwrap.c xpdatetime.c
    xpevent.c xpprintf.c)
add_executable(sexyz ${SEXYZ_SRCS})
target_include_directories(sexyz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(sexyz PRIVATE SBBS_EXPORTS RINGBUF_EVENT RINGBUF_MUTEX)
if(WIN32)
  target_compile_definitions(sexyz PRIVATE WIN32 _CONSOLE HAS_INTTYPES_H HAS_STDINT_H
      WINVER=0x600 _WIN32_WINNT=0x600 _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE)
  target_link_libraries(sexyz PRIVATE ws2_32 iphlpapi)
else()
  target_compile_definitions(sexyz PRIVATE XPDEV_THREAD_SAFE _THREAD_SAFE _REENTRANT
      _FILE_OFFSET_BITS=64 PREFER_POLL _GNU_SOURCE _DEFAULT_SOURCE)
  find_package(Threads REQUIRED)
  target_link_libraries(sexyz PRIVATE Threads::Threads m ${CMAKE_DL_LIBS})
endif()
# not our code: don't hold it to PB-X's warning flags
target_compile_options(sexyz PRIVATE -w)
