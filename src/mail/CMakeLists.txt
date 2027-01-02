# pbxmail - PB-X mail server (SMTP, POP3, relay, IMAP fetch)
add_executable(pbxmail pbxmail.cpp mailcore.cpp mailb64.cpp servers.cpp imap.cpp forward.cpp imapd.cpp filter.cpp jmap.cpp direct.cpp dkim.cpp netmailgate.cpp echonotice.cpp)
target_link_libraries(pbxmail PRIVATE pbbs pbxnet pbxftn)
