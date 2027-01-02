cmake_minimum_required(VERSION 3.16)
project(PBX LANGUAGES C CXX)
include(cmake/version.cmake)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Windows: link the GCC runtime statically so the .exe files run on any PC
# without extra DLLs (libgcc_s, libstdc++, libwinpthread)
if(MINGW)
  add_link_options(-static -static-libgcc -static-libstdc++)
endif()

add_subdirectory(src/compat)
add_subdirectory(src/lib/tslib)
add_subdirectory(src/lib/huskylib)
add_subdirectory(src/lib/smapi)
add_subdirectory(src/pb2)
add_subdirectory(src/lib/tswin)
add_subdirectory(src/addon)
add_subdirectory(src/addons)
add_subdirectory(src/ext/mbedtls)
add_subdirectory(src/ext/miniz)
add_subdirectory(src/ext/audio)
add_subdirectory(src/ext/bzip2)
add_subdirectory(src/ext/liblzma)
add_subdirectory(src/ext/libarchive)
add_subdirectory(src/ext/lhasa)
add_subdirectory(src/ext/hunspell)
add_subdirectory(src/ext/qrcodegen)
add_subdirectory(src/ext/md4c)
add_subdirectory(src/ext/quickjs)
add_subdirectory(src/ext/mqttc)
include(src/ext/libssh-pbx.cmake)
add_subdirectory(src/ext/binkd)
add_subdirectory(src/news)
add_subdirectory(src/diz)
add_subdirectory(src/ftn)
add_subdirectory(src/qwk)
add_subdirectory(src/mail)
add_subdirectory(src/web)
add_subdirectory(src/post)
add_subdirectory(src/pclink)
add_subdirectory(src/rss)
add_subdirectory(src/fedi)
add_subdirectory(src/social)
add_subdirectory(src/bbs)
add_subdirectory(src/ext/libx86emu)
add_subdirectory(src/pex)
add_subdirectory(src/node)
add_subdirectory(src/addonget)
add_subdirectory(src/pbxdraw)
add_subdirectory(src/procfg)
add_subdirectory(src/pbxz)
add_subdirectory(src/ext/sexyz)

# the number and the commit in the file properties of the Windows programs
foreach(p "pbx=PB-X node" "pbxd=PB-X server and node monitor" "procfg=PB-X settings (pbxcfg)" "pbxmail=PB-X mail server"
          "pbxweb=PB-X web server" "pbxftp=PB-X FTP server" "pbxpng=PB-X pictures of screens" "pbxnews=PB-X newsgroups"
          "pbxtoss=PB-X FidoNet tosser" "pbxbink=PB-X FidoNet mailer" "pbxbinkd=binkd, FidoNet mailer, for PB-X"
          "pbxfreq=PB-X FidoNet file requests" "pbxqwk=PB-X QWK networking" "pbxrss=PB-X news feeds"
          "pbxfedi=PB-X on the fediverse" "pbxsky=PB-X on Bluesky" "pbxface=PB-X on Facebook"
          "pbxpost=PB-X automatic posts" "pbxmaint=PB-X message base maintenance" "pbximport=PB-X import from Mystic"
          "pbxtext=PB-X menus and prompts as text" "pbxjs=PB-X JavaScript in the background" "pbxipcheck=PB-X address check"
          "pbxadduser=PB-X new user" "pbxdraw=PB-X ANSI editor" "pbxz=PB-X Z-machine games" "pbxdos=PB-X DOS programs"
          "pbxdiz=PB-X file descriptions"
          "pclink=PCLINK for PB-X" "sexyz=SEXYZ X/Y/ZModem for PB-X")
  string(REGEX MATCH "^[^=]+" target "${p}")
  string(REGEX REPLACE "^[^=]+=" "" words "${p}")
  pbx_file_version(${target} ${PBX_VERSION} "${words}" "PB-X")
endforeach()
foreach(a tgrelay weather dialup qwkmenu bbslink doorparty vote timebank websites haview)
  pbx_addon_version(${a})
endforeach()

option(PBX_BUILD_TESTS "Build the PB-X test programs" ON)
if(PBX_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
