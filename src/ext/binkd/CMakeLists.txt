# binkd 1.1a (github.com/pgul/binkd, 2024-08-26 5a84e85) - the binkp mailer,
# built as PB-X's separate program pbxbinkd (GPL, see COPYING / README.PBX)
set(BINKD_SRCS binkd.c readcfg.c tools.c ftnaddr.c ftnq.c client.c server.c protocol.c
    bsy.c inbound.c branch.c ftndom.c ftnnode.c srif.c pmatch.c readflo.c prothlp.c
    iptools.c rfc2553.c run.c binlog.c exitproc.c getw.c xalloc.c md5b.c crypt.c)
if(WIN32)
  list(APPEND BINKD_SRCS https.c setpttl.c getopt.c snprintf.c nt/breaksig.c nt/getfree.c nt/sem.c
       nt/TCPErr.c nt/WSock.c nt/w32tools.c nt/tray.c nt/service.c
       ntlm/ecb_enc.c ntlm/md4_dgst.c ntlm/set_key.c ntlm/des_enc.c ntlm/helpers.c)
else()
  list(APPEND BINKD_SRCS breaksig.c unix/rename.c unix/getfree.c unix/setpttl.c unix/daemonize.c)
endif()
add_executable(pbxbinkd ${BINKD_SRCS})
target_include_directories(pbxbinkd PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# per-node bandwidth limits (node -bw, limit-rate): Mystic's upload / download limits
target_compile_definitions(pbxbinkd PRIVATE BW_LIM)
if(WIN32)
  target_compile_definitions(pbxbinkd PRIVATE HAVE_THREADS HAVE_UNISTD HAVE_INTTYPES_H HAVE_INTMAX_T
     WIN32 HAVE_IO_H HAVE_DOS_H HAVE_STDARG_H HTTPS NTLM HAVE_SNPRINTF HAVE_VSNPRINTF
     AMIGADOS_4D_OUTBOUND HASATTRIBUTE NONAMELESSUNION IPV6 "OS=\"Win32\"")
  target_link_libraries(pbxbinkd PRIVATE ws2_32 advapi32 user32)
else()
  target_compile_definitions(pbxbinkd PRIVATE _GNU_SOURCE HAVE_FORK UNIX "OS=\"UNIX\"" HAVE_UNISTD_H HAVE_STDARG_H
     HAVE_SNPRINTF HAVE_VSNPRINTF HAVE_GETADDRINFO HAVE_GETNAMEINFO HAVE_SYS_TIME_H HAVE_WAITPID
     HAVE_LOCALTIME_R HAVE_INTTYPES_H HAVE_STDINT_H HAVE_INTMAX_T HAVE_STRTOUMAX HAVE_SOCKLEN_T
     HAVE_SYS_PARAM_H HAVE_SYS_IOCTL_H HAVE_NETINET_IN_H HAVE_NETDB_H HAVE_ARPA_INET_H HAVE_SYS_SELECT_H HAVE_SYS_WAIT_H HAVE_FCNTL_H HAVE_SETSID
     HAVE_SIGPROCMASK HAVE_STATVFS HAVE_SYS_STATVFS_H HAVE_GETOPT HAVE_FSEEKO HAVE_UNAME HAVE_VSYSLOG HAVE_MSG_NOSIGNAL IPV6)
endif()
if(NOT MSVC)
  target_compile_options(pbxbinkd PRIVATE -w -funsigned-char -fcommon)
endif()
