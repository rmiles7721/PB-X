# PB-X library tests
#   ctest --test-dir build/linux        (Linux)
# Windows test programs are built too; run them on a Windows machine.

# Compile-time check of the Squish on-disk structure sizes
add_library(pbx_squish_layout OBJECT layout_sizes_sq.c)
target_link_libraries(pbx_squish_layout PRIVATE smapi)

add_executable(smoke_libs smoke_libs.cpp)
target_link_libraries(smoke_libs PRIVATE tslib)

add_executable(smoke_squish smoke_squish.c)
target_link_libraries(smoke_squish PRIVATE smapi)

set(PBX_TEST_DIR ${CMAKE_CURRENT_BINARY_DIR}/scratch)
add_test(NAME prepare COMMAND ${CMAKE_COMMAND} -E rm -rf ${PBX_TEST_DIR})
add_test(NAME prepare2 COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/libs ${PBX_TEST_DIR}/squish)
add_test(NAME smoke_libs   COMMAND smoke_libs   ${PBX_TEST_DIR}/libs)
add_test(NAME smoke_squish COMMAND smoke_squish ${PBX_TEST_DIR}/squish)
set_tests_properties(prepare2 PROPERTIES DEPENDS prepare)
set_tests_properties(smoke_libs smoke_squish PROPERTIES DEPENDS prepare2)

add_executable(smoke_pb2 smoke_pb2.cpp)
target_link_libraries(smoke_pb2 PRIVATE pb2)
add_test(NAME smoke_pb2 COMMAND smoke_pb2)

add_executable(smoke_pb_lib smoke_pb_lib.cpp)
target_link_libraries(smoke_pb_lib PRIVATE pb2)
add_test(NAME prepare_pb_lib COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/pb_lib)
add_test(NAME smoke_pb_lib COMMAND smoke_pb_lib ${PBX_TEST_DIR}/pb_lib)
set_tests_properties(prepare_pb_lib PROPERTIES DEPENDS prepare)
set_tests_properties(smoke_pb_lib PROPERTIES DEPENDS prepare_pb_lib)

# the user files: moved to DATA, found under their old names
add_executable(smoke_userfiles platform/smoke_userfiles.c)
target_link_libraries(smoke_userfiles PRIVATE pbx_compat)
add_test(NAME prepare_userfiles0 COMMAND ${CMAKE_COMMAND} -E rm -rf ${PBX_TEST_DIR}/userfiles)
add_test(NAME prepare_userfiles COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/userfiles)
add_test(NAME smoke_userfiles COMMAND smoke_userfiles ${PBX_TEST_DIR}/userfiles)
set_tests_properties(prepare_userfiles PROPERTIES DEPENDS "prepare;prepare_userfiles0")
set_tests_properties(smoke_userfiles PROPERTIES DEPENDS prepare_userfiles)

# 16-bit CPU core: run Watcom-built DOS programs, compare with native output
foreach(n 0 1 2)
   add_test(NAME cpu86_${n}
            COMMAND ${CMAKE_COMMAND} -DRUN86=$<TARGET_FILE:run86>
                    -DPROG=${CMAKE_CURRENT_SOURCE_DIR}/cpu86/CPUTEST${n}.EXE
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/cpu86/expected.txt
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/cpu86/check.cmake)
endforeach()

# Ported 2.22 message bases: post and read back in all four base types
add_executable(smoke_msgbase smoke_msgbase.cpp)
target_link_libraries(smoke_msgbase PRIVATE pbbs)
add_test(NAME prepare_msgbase COMMAND ${CMAKE_COMMAND} -E rm -rf ${PBX_TEST_DIR}/msgbase)
add_test(NAME prepare_msgbase2 COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/msgbase)
add_test(NAME smoke_msgbase COMMAND smoke_msgbase ${PBX_TEST_DIR}/msgbase)
set_tests_properties(prepare_msgbase PROPERTIES DEPENDS prepare)
set_tests_properties(prepare_msgbase2 PROPERTIES DEPENDS prepare_msgbase)
set_tests_properties(smoke_msgbase PROPERTIES DEPENDS prepare_msgbase2)

# Doors: shell() runs a door with drop files (POSIX: the door is a script)
if(NOT WIN32)
  add_executable(smoke_door smoke_door.cpp)
  target_link_libraries(smoke_door PRIVATE pbbs)
  add_test(NAME prepare_door COMMAND ${CMAKE_COMMAND} -E rm -rf ${PBX_TEST_DIR}/door)
  add_test(NAME prepare_door2 COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/door)
  add_test(NAME smoke_door COMMAND smoke_door ${PBX_TEST_DIR}/door)
  set_tests_properties(prepare_door PROPERTIES DEPENDS prepare)
  set_tests_properties(prepare_door2 PROPERTIES DEPENDS prepare_door)
  set_tests_properties(smoke_door PROPERTIES DEPENDS prepare_door2 TIMEOUT 30)

  # file transfers: bundled sexyz against lrzsz (when it is installed)
  find_program(PBX_RZ rz)
  add_executable(smoke_xfer smoke_xfer.cpp)
  target_link_libraries(smoke_xfer PRIVATE pbbs)
  if(PBX_RZ)
    add_test(NAME prepare_xfer COMMAND ${CMAKE_COMMAND} -E rm -rf ${PBX_TEST_DIR}/xfer)
    add_test(NAME prepare_xfer2 COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/xfer)
    add_test(NAME smoke_xfer COMMAND smoke_xfer ${PBX_TEST_DIR}/xfer $<TARGET_FILE:sexyz>)
    set_tests_properties(prepare_xfer PROPERTIES DEPENDS prepare)
    set_tests_properties(prepare_xfer2 PROPERTIES DEPENDS prepare_xfer)
    set_tests_properties(smoke_xfer PROPERTIES DEPENDS prepare_xfer2 TIMEOUT 60)
  endif()
endif()

# Add-ons: the loader (pbx_addon.h) and TGRELAY against a mock Telegram
add_executable(smoke_addon smoke_addon.cpp)
target_link_libraries(smoke_addon PRIVATE pbxaddon)
if(NOT WIN32)
  add_test(NAME smoke_tgrelay
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_tgrelay_test.sh
                   $<TARGET_FILE:smoke_addon> $<TARGET_FILE:tgrelay> ${PBX_TEST_DIR}/tgrelay)
endif()

# pbxnews (Usenet gateway) against a mock NNTP server
add_executable(smoke_news smoke_news.cpp)
target_link_libraries(smoke_news PRIVATE pbbs)
if(NOT WIN32)
  add_test(NAME smoke_pbxnews
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/news/run_news_test.sh
                   $<TARGET_FILE:pbxnews> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/news)
endif()

# FTN library: addresses, FTN.INI / AREAS.BBS / AKA.PRO
add_executable(smoke_ftn smoke_ftn.cpp)
target_link_libraries(smoke_ftn PRIVATE pbxftn)
if(NOT WIN32)
  add_test(NAME smoke_ftn
           COMMAND sh -c "rm -rf ${PBX_TEST_DIR}/ftn && mkdir -p ${PBX_TEST_DIR} && cp -r ${CMAKE_CURRENT_SOURCE_DIR}/ftn/sys ${PBX_TEST_DIR}/ftn && $<TARGET_FILE:smoke_ftn> ${PBX_TEST_DIR}/ftn")
endif()
if(NOT WIN32)
  add_test(NAME smoke_autoarea
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/ftn/run_autoarea_test.sh
                   $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/autoarea)
  add_test(NAME smoke_pbxtoss
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/ftn/run_toss_test.sh
                   $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/toss)
endif()
if(NOT WIN32)
  add_test(NAME ftn_hub COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/ftn/run_hub_test.py $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/hub)
  add_test(NAME ftn_dupes COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/ftn/run_dupe_test.py $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/dupes)
endif()
if(NOT WIN32)
  add_test(NAME smoke_pbxbink
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/ftn/run_bink_test.sh
                   $<TARGET_FILE:pbxtoss> $<TARGET_FILE:pbxbink> $<TARGET_FILE:pbxbinkd> $<TARGET_FILE:smoke_news> $<TARGET_FILE:pbxfreq> ${PBX_TEST_DIR}/bink)
endif()
# Interoperability with Husky hpt (the reference tosser): only when its programs
# are given, e.g.  cmake -DPBX_HUSKY_BIN=/opt/husky/bin  (see tests/ftn/README.md)
if(NOT WIN32 AND PBX_HUSKY_BIN)
  add_test(NAME interop_hpt
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/ftn/run_hpt_test.sh
                   $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_HUSKY_BIN} ${PBX_TEST_DIR}/hpt)
endif()

# pbxmail (SMTP, POP3, relay) against a mock relay
if(NOT WIN32)
  add_test(NAME smoke_pbxmail
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/mail/run_mail_test.sh
                   $<TARGET_FILE:pbxmail> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/mail)
  add_test(NAME netgate COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/mail/run_netgate_test.py $<TARGET_FILE:pbxmail> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/netgate)
endif()

# pbxqwk (QWK networking): hub and two nodes, by directory and by FTP
if(UNIX)
  add_test(NAME smoke_pbxqwk
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/qwk/run_qwk_test.sh
                   $<TARGET_FILE:pbxqwk> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/qwk)
endif()

if(UNIX)
  add_executable(smoke_upload smoke_upload.cpp)
  target_link_libraries(smoke_upload PRIVATE pbbs miniz_pbx)
  add_test(NAME prepare_upload COMMAND ${CMAKE_COMMAND} -E make_directory ${PBX_TEST_DIR}/upload)
  set_tests_properties(prepare_upload PROPERTIES DEPENDS prepare)
  add_test(NAME smoke_upload COMMAND smoke_upload ${PBX_TEST_DIR}/upload $<TARGET_FILE:pbxdiz>)
  set_tests_properties(smoke_upload PROPERTIES DEPENDS prepare_upload TIMEOUT 60)
endif()

if(UNIX)
  add_executable(dkim_sign dkim_sign.cpp ${CMAKE_SOURCE_DIR}/src/mail/dkim.cpp)
  target_include_directories(dkim_sign PRIVATE ${CMAKE_SOURCE_DIR}/src/mail)
  target_link_libraries(dkim_sign PRIVATE pbbs pbxnet)
  add_test(NAME mystic2pbx_codes COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_mci.py)
add_test(NAME newfiles_script COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_newfiles.py)
add_test(NAME massupld COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_massupld.py $<TARGET_FILE:pbxdiz>)
add_test(NAME diz COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/diz/run_diz_test.py $<TARGET_FILE:pbxdiz> ${PBX_TEST_DIR}/diz)
set_tests_properties(diz PROPERTIES DEPENDS prepare TIMEOUT 120)
add_test(NAME rss COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/rss/run_rss_test.py $<TARGET_FILE:pbxrss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/rss)
add_test(NAME fedi COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/fedi/run_fedi_test.py $<TARGET_FILE:pbxfedi> $<TARGET_FILE:pbxweb> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/web ${PBX_TEST_DIR}/fedi)
set_tests_properties(fedi PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
add_test(NAME fedi_bridge COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/fedi/run_bridge_test.py $<TARGET_FILE:pbxfedi> $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/fedi_bridge)
set_tests_properties(fedi_bridge PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
add_test(NAME ai COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/ai/run_ai_test.py ${CMAKE_SOURCE_DIR}/tools/claudebridge ${PBX_TEST_DIR}/ai)
add_test(NAME aichat COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/ai/run_aichat_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/aichat)
add_test(NAME web COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/web/run_web_test.py $<TARGET_FILE:pbxweb> $<TARGET_FILE:pbxpng> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/web ${PBX_TEST_DIR}/web $<TARGET_FILE:pbxdiz>)
add_executable(smoke_wiki web/smoke_wiki.cpp ${CMAKE_SOURCE_DIR}/src/web/wiki.cpp ${CMAKE_SOURCE_DIR}/src/web/webos.cpp)
target_link_libraries(smoke_wiki PRIVATE pbxwebdata md4c_pbx)
add_test(NAME wiki COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/web/run_wiki_test.py $<TARGET_FILE:pbxweb> $<TARGET_FILE:smoke_wiki> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/web ${PBX_TEST_DIR}/wiki)
add_test(NAME ftp COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/web/run_ftp_test.py $<TARGET_FILE:pbxftp> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/ftp $<TARGET_FILE:pbxdiz>)
add_test(NAME dkim COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/run_dkim_test.py $<TARGET_FILE:dkim_sign> ${PBX_TEST_DIR}/dkim)
  set_tests_properties(dkim PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()

if(UNIX)
  add_test(NAME weather COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_weather_test.py $<TARGET_FILE:weather> ${CMAKE_SOURCE_DIR}/src/addons/weather ${PBX_TEST_DIR}/weather)
  set_tests_properties(weather PROPERTIES TIMEOUT 60)
  add_test(NAME dialup COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_dialup_test.py $<TARGET_FILE:dialup> ${CMAKE_SOURCE_DIR}/src/addons/dialup ${PBX_TEST_DIR}/dialup)
  set_tests_properties(dialup PROPERTIES TIMEOUT 120)
  add_test(NAME booth COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_booth_test.py $<TARGET_FILE:vote> $<TARGET_FILE:timebank> ${CMAKE_SOURCE_DIR}/src/addons ${PBX_TEST_DIR}/booth)
  set_tests_properties(booth PROPERTIES TIMEOUT 60)
  add_test(NAME websites COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_websites_test.py $<TARGET_FILE:websites> ${CMAKE_SOURCE_DIR}/src/addons ${PBX_TEST_DIR}/websites)
  set_tests_properties(websites PROPERTIES TIMEOUT 120)
  add_test(NAME haview COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_haview_test.py $<TARGET_FILE:haview> ${CMAKE_SOURCE_DIR}/src/addons ${PBX_TEST_DIR}/haview)
  set_tests_properties(haview PROPERTIES TIMEOUT 120)
endif()

add_executable(smoke_scr smoke_scr.cpp)
target_link_libraries(smoke_scr PRIVATE pbbs)
add_test(NAME smoke_scr COMMAND smoke_scr)

if(UNIX)
  add_executable(addonget_cli addonget_cli.cpp)
  target_link_libraries(addonget_cli PRIVATE addonget)
  add_test(NAME addonget COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/addon/run_addonget_test.py $<TARGET_FILE:addonget_cli> $<TARGET_FILE:weather> ${PBX_TEST_DIR}/addonget)
  set_tests_properties(addonget PROPERTIES TIMEOUT 60)
endif()

if(UNIX)
  add_test(NAME pbxz COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/run_pbxz_test.py $<TARGET_FILE:pbxz> ${CMAKE_CURRENT_SOURCE_DIR}/data-gntests.z5 ${PBX_TEST_DIR}/pbxz)
  set_tests_properties(pbxz PROPERTIES TIMEOUT 60)
endif()

# pbxpost (ads) and the new files announcer
add_test(NAME maint COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/post/run_maint_test.py $<TARGET_FILE:pbxmaint> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/maint)
add_executable(smoke_import smoke_import.cpp)
target_link_libraries(smoke_import PRIVATE pb2)
add_test(NAME import COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/post/run_import_test.py $<TARGET_FILE:pbximport> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/import)
add_test(NAME import_msgs COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/post/run_import_msgs_test.py $<TARGET_FILE:pbximport> $<TARGET_FILE:pbxtoss> $<TARGET_FILE:pbxmaint> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/import_msgs)
add_test(NAME import_login COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/post/run_import_login_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:pbximport> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/import_login)
if(NOT WIN32)
  add_test(NAME public_names COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_public_names_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/public_names)
  set_tests_properties(public_names PROPERTIES TIMEOUT 120)
  add_test(NAME mqtt_retained COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_mqtt_retained_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/mqtt_retained)
  set_tests_properties(mqtt_retained PROPERTIES TIMEOUT 120)
  add_test(NAME mqtt_files COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_mqtt_files_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/mqtt_files)
  set_tests_properties(mqtt_files PROPERTIES TIMEOUT 120)
  if(NOT WIN32)
    add_test(NAME settings_reload COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_reload_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:pbx> $<TARGET_FILE:pbxweb> $<TARGET_FILE:pbxftp> $<TARGET_FILE:pbxmail> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${CMAKE_SOURCE_DIR}/web $<TARGET_FILE:dialup> ${PBX_TEST_DIR}/settings_reload)
    add_library(two_stacks MODULE node/two_stacks.c)
    target_link_libraries(two_stacks PRIVATE ${CMAKE_DL_LIBS})
    add_test(NAME settings_safe COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_reload_safe_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:pbxftp> $<TARGET_FILE:pbxmail> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:two_stacks> ${PBX_TEST_DIR}/settings_safe)
    set_tests_properties(settings_reload settings_safe PROPERTIES TIMEOUT 400)
    add_executable(ssh_caller node/ssh_caller.cpp)
    target_include_directories(ssh_caller PRIVATE ${CMAKE_SOURCE_DIR}/src/ext/libssh/include ${CMAKE_BINARY_DIR}/src/ext/libssh/include)
    target_link_libraries(ssh_caller PRIVATE ssh mbedtls_pbx)
    add_test(NAME window_size COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_window_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:ssh_caller> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/window_size)
    set_tests_properties(window_size PROPERTIES TIMEOUT 240)
  endif()
  add_test(NAME web_frame COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_frame_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/web ${PBX_TEST_DIR}/web_frame)
  set_tests_properties(web_frame PROPERTIES TIMEOUT 120)
  add_test(NAME mrc COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_mrc_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/mrc chat)
  add_test(NAME mrc_refused COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/node/run_mrc_test.py $<TARGET_FILE:pbxd> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/mrc_refused refused)
  set_tests_properties(mrc mrc_refused PROPERTIES TIMEOUT 150)
endif()
if(NOT WIN32)
  add_test(NAME missing COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/run_missing_test.py $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/missing $<TARGET_FILE:pbxtoss> $<TARGET_FILE:pbxfreq> $<TARGET_FILE:pbxqwk> $<TARGET_FILE:pbxrss> $<TARGET_FILE:pbxnews> $<TARGET_FILE:pbxmail> $<TARGET_FILE:pbxpost> $<TARGET_FILE:pbxmaint> $<TARGET_FILE:pbx>)
  add_test(NAME akas COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/procfg/run_akas_test.py $<TARGET_FILE:procfg> $<TARGET_FILE:pbxtoss> $<TARGET_FILE:smoke_news> ${PBX_TEST_DIR}/akas)
  add_test(NAME editors COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/procfg/run_editors_test.py $<TARGET_FILE:procfg> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/editors)
  set_tests_properties(editors PROPERTIES TIMEOUT 400)
endif()
add_test(NAME userlist COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_userlist_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:pbximport> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:tgrelay> ${CMAKE_CURRENT_SOURCE_DIR}/addon/mock_telegram.py ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/userlist)
set_tests_properties(userlist PROPERTIES TIMEOUT 180)
add_test(NAME mailreply COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_mailreply_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxweb> $<TARGET_FILE:pbxmail> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${CMAKE_SOURCE_DIR}/web ${PBX_TEST_DIR}/mailreply)
set_tests_properties(mailreply PROPERTIES TIMEOUT 120)
add_test(NAME welcome COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_welcome_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/welcome)
set_tests_properties(welcome PROPERTIES TIMEOUT 120)
add_test(NAME bluesky COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_bluesky_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxsky> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:pbxweb> ${CMAKE_SOURCE_DIR} ${PBX_TEST_DIR}/bluesky)
set_tests_properties(bluesky PROPERTIES TIMEOUT 300)
add_test(NAME facebook COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_facebook_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxface> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR} ${PBX_TEST_DIR}/facebook)
set_tests_properties(facebook PROPERTIES TIMEOUT 300)
# who is asked about social media, and what the flags open
add_test(NAME socialflag COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_socialflag_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxsky> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:pbxweb> ${CMAKE_SOURCE_DIR} ${PBX_TEST_DIR}/socialflag)
set_tests_properties(socialflag PROPERTIES TIMEOUT 300)
# an outside program must not take the address, its mark or the password from the caller's record
add_test(NAME dooruser COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_dooruser_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/dooruser)
set_tests_properties(dooruser PROPERTIES TIMEOUT 300)
add_test(NAME badges COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_badges_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxd> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/badges)
set_tests_properties(badges PROPERTIES TIMEOUT 180)
add_test(NAME arealist COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_arealist_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/arealist)
add_test(NAME fileage COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_fileage_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/fileage)
set_tests_properties(fileage PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)   # six calls at once
add_test(NAME themelist COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_themelist_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/themelist)
add_test(NAME loginrecord COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_loginrecord_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/loginrecord)
add_test(NAME lists COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_lists_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/lists)
add_test(NAME tags COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_tags_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/tags)
add_test(NAME morekeys COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_morekeys_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/morekeys)
add_test(NAME narrow COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_narrow_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/narrow)
set_tests_properties(narrow PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)   # six calls at once
add_test(NAME inputbox COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_inputbox_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/inputbox)
add_test(NAME jsprint COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_jsprint_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/jsprint)
add_test(NAME questmenu COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_questmenu_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/questmenu)
add_test(NAME jssave COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_jssave_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/jssave)
add_test(NAME jsterm COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_jsterm_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/jsterm)
set_tests_properties(jsterm PROPERTIES TIMEOUT 120)
add_test(NAME feedback COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_feedback_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/feedback)
set_tests_properties(feedback PROPERTIES TIMEOUT 120)
add_test(NAME tagline COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_tagline_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/tagline)
set_tests_properties(tagline PROPERTIES TIMEOUT 180)
add_test(NAME lightbar COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_lightbar_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/lightbar)
set_tests_properties(lightbar PROPERTIES TIMEOUT 120)
add_test(NAME hdmenu COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_hdmenu_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/hdmenu)
set_tests_properties(hdmenu PROPERTIES TIMEOUT 120)
# the new file scan, and areas with "New files" = No
add_test(NAME newfiles COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_newfiles_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/newfiles $<TARGET_FILE:pbxpost>)
set_tests_properties(newfiles PROPERTIES TIMEOUT 180)
# the list of protocols: Q, Esc and - go back
add_test(NAME protocol COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_protocol_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:sexyz> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/protocol)
set_tests_properties(protocol PROPERTIES TIMEOUT 120)
# setting up two-factor login, menu function 85
add_test(NAME twofactor COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_twofactor_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:sexyz> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/twofactor)
set_tests_properties(twofactor PROPERTIES TIMEOUT 120)
# the library of sounds, menu function 104
add_test(NAME sounds COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_sounds_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> $<TARGET_FILE:sexyz> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/sounds)
set_tests_properties(sounds PROPERTIES TIMEOUT 180)
add_test(NAME fullwidth COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_fullwidth_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/fullwidth)
set_tests_properties(fullwidth PROPERTIES TIMEOUT 120)
add_test(NAME msgart COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_msgart_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/msgart)
add_test(NAME personal COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_personal_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/personal)
set_tests_properties(userlist PROPERTIES TIMEOUT 90)
add_test(NAME post COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/post/run_post_test.py $<TARGET_FILE:pbxpost> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/tools/scripts/newfann.py ${PBX_TEST_DIR}/post)

# pclink: Claude's desktop app works on another computer
add_test(NAME pclink COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/pclink/run_pclink_test.py $<TARGET_FILE:pclink> ${PBX_TEST_DIR}/pclink)

# PETSCII translation against models of an ANSI and a Commodore screen
add_executable(smoke_petscii smoke_petscii.cpp ${CMAKE_SOURCE_DIR}/src/node/petscii.cpp)
target_include_directories(smoke_petscii PRIVATE ${CMAKE_SOURCE_DIR}/src/node)
add_test(NAME smoke_petscii COMMAND smoke_petscii)

add_executable(smoke_netaddr smoke_netaddr.cpp)
target_link_libraries(smoke_netaddr PRIVATE pb2)
add_test(NAME smoke_netaddr COMMAND smoke_netaddr)
add_executable(smoke_order smoke_order.cpp)          # the areas' own order
target_include_directories(smoke_order PRIVATE ${CMAKE_SOURCE_DIR}/src/bbs/include)
target_link_libraries(smoke_order PRIVATE pb2)
add_test(NAME smoke_order COMMAND smoke_order ${CMAKE_CURRENT_BINARY_DIR})
add_executable(smoke_b64 smoke_b64.cpp ${CMAKE_SOURCE_DIR}/src/mail/mailb64.cpp)      # base64 of outgoing email
add_test(NAME smoke_b64 COMMAND smoke_b64)
# Internet email only with a verified address
add_test(NAME verified COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_verified_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxweb> $<TARGET_FILE:pbxmail> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${CMAKE_SOURCE_DIR}/web ${PBX_TEST_DIR}/verified)
set_tests_properties(verified PROPERTIES TIMEOUT 120)
# email to callers about echomail for them, and which domain to whitelist
foreach(part rules server callers)
add_test(NAME echonotice_${part} COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_echonotice_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxmail> $<TARGET_FILE:pbxweb> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR} ${PBX_TEST_DIR}/echonotice_${part} ${part})
set_tests_properties(echonotice_${part} PROPERTIES DEPENDS prepare TIMEOUT 400)
endforeach()
# "You've got mail" at a menu, and the mail list after reading
add_test(NAME gotmail COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/bbs/run_gotmail_test.py $<TARGET_FILE:pbx> $<TARGET_FILE:pbxmail> $<TARGET_FILE:pbxtext> $<TARGET_FILE:smoke_import> $<TARGET_FILE:smoke_news> ${CMAKE_SOURCE_DIR}/themes/ENGLISH ${PBX_TEST_DIR}/gotmail)
set_tests_properties(gotmail PROPERTIES DEPENDS prepare TIMEOUT 150)
# the add-on packages' numbers, and what a release would say (docs/RELEASES.md)
add_test(NAME addoncheck COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/addoncheck.py)
add_test(NAME release_state COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/mkrelease.py state)

# "prepare" empties the work folder of all tests: with ctest -j nothing may run beside it
get_property(all DIRECTORY PROPERTY TESTS)
list(REMOVE_ITEM all prepare)
set_property(TEST ${all} APPEND PROPERTY DEPENDS prepare)
