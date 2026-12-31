# Language prompts 0 to 494

What each prompt number is, with its standard text.  Prompts 495 and up are in
[PROMPTS.md](PROMPTS.md).  [All pages](README.md)

Change a prompt for one theme in the theme's language file (`NAME.TXT`) or in
pbxcfg's language editor.  The codes you can use are in
[DISPLAY-CODES.md](DISPLAY-CODES.md#codes-in-language-prompts).

* `%a`, `%b` and `|&1`, `|&2` are values PB-X fills in: keep them.
* **Keys** are the keys the caller can press, in the order PB-X expects them.
  Change a letter there and in the text together.
* A text that ends with `...` here is longer; the whole text is in
  `themes/ENGLISH/ENGLISH.TXT`.
* A text that ends in the middle of a line goes on with what the caller types.

This page is made by `tools/docs/promptlist.py`.


## Prompts 0 to 398: ProBoard's own

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 000 | ENTER_YOUR_NAME |  | `\|DFINTRO\|\0FPlease enter your first and last name:` |
| 001 | SCANNING_USER_FILE |  | `Scanning user database...` |
| 002 | ENTER_PASSWORD |  | `Enter your password:` |
| 003 | MORE | `YNC` | `More [^Y^,n,c]` |
| 004 | YES |  | `Yes` |
| 005 | NO |  | `No` |
| 006 | S_PRESS_ENTER_TO_CONTINUE |  | `Press [^Enter^] to continue.` |
| 007 | EVENT_HAS_TO_RUN |  | `Sorry, event has to run.  Please call back later.` |
| 008 | UPCOMING_EVENT |  | `Due to an upcoming event, your time limit has been adjusted.` |
| 009 | CHECK_MAIL_PROMPT |  | `Check for waiting mail?` |
| 010 | ASK_YES_NO | `YN` | `[^Y^,n]` |
| 011 | ASK_NO_YES | `YN` | `[y,^N^]` |
| 012 | ENTER_SYSTEM_PASSWORD |  | `Enter system password:` |
| 013 | WRONG_PASSWORD |  | `Wrong password!` |
| 014 | ILLEGAL_NAME |  | `This is an illegal name!` |
| 015 | WRONG_NAME_FORMAT |  | `You must enter your first AND last name.\x0A\x0A\|PA` |
| 016 | ARE_YOU_A_NEW_USER |  | `Name not found : '^%a^'\x0A\x0A\0FAre you a new user?` |
| 017 | NO_ACCESS_ON_THIS_NODE |  | `You are not allowed to access this node.` |
| 018 | LEAVE_MESSAGE_TO_SYSOP |  | `Would you like to leave a message for the sysop?` |
| 019 | HANGING_UP |  | `Hanging up...` |
| 020 | LEVEL_EXPIRED |  | `Your current access-level has expired!` |
| 021 | LEVEL_WILL_EXPIRE |  | `Your current access-level will expire in ^%a^ days!` |
| 022 | LOCKED_OUT |  | `You are locked out of the system!` |
| 023 | PRIVATE_SYSTEM |  | `This is a private system.` |
| 024 | NOT_FOR_NEW_USERS |  | `This node is not available to new users.` |
| 025 | ASK_ANSI |  | `Do you want ANSI terminal emulation?` |
| 026 | ASK_AVATAR |  | `Do you want AVATAR terminal emulation?` |
| 027 | ASK_AVATAR_PLUS |  | `Does your terminal support AVATAR/0+?` |
| 028 | ASK_FSED |  | `Do you want to use the fullscreen editor?` |
| 029 | ASK_CLS |  | `Do you want clear screen codes to be sent?` |
| 030 | ASK_PAUSE |  | `Wait at end of screen?` |
| 031 | ASK_SCREENLENGTH |  | `Number of lines per screen [^%a^]:` |
| 032 | ASK_CITY |  | `What city are you calling from?` |
| 033 | ASK_STATE |  | `What state are you calling from?` |
| 034 | ASK_VOICE_PHONE |  | `What is your voice phone number?` |
| 035 | ASK_DATA_PHONE |  | `What is your data phone number?` |
| 036 | ASK_BIRTHDATE |  | `What is your date of birth [^%a^]?` |
| 037 | ASK_ALIAS |  | `Enter an alias you want to use [^Enter^]=\0BNone\0F:` |
| 038 | ALIAS_BEING_USED |  | `This alias is already being used by someone else!` |
| 039 | ASK_PASSWORD |  | `Enter the password you want to use [^%a^-^15^] \HCcharacters\HW:` |
| 040 | ILLEGAL_PASSWORD |  | `Illegal password!` |
| 041 | ASK_PASSWORD_AGAIN |  | `Please enter your password again for verification:` |
| 042 | ASK_EVERYTHING_CORRECT |  | `Did you answer all questions correctly?` |
| 043 | WRITE_MESSAGE_TITLE |  | ` \HYWrite a message\HW  [^%a^]\x0A─────────────────` |
| 044 | NOT_ALLOWED_TO_WRITE_IN_AREA |  | `You are not allowed to write in this area!` |
| 045 | ASK_WRITE_MSG_USING_YOUR_ALIAS |  | `Write message using your alias?` |
| 046 | ASK_WRITE_MSG_USING_AN_ALIAS |  | `Write message using an alias?` |
| 047 | ENTER_ALIAS_TO_USE |  | `Enter alias you want to use :` |
| 048 | ENTER_ALL_IF_TO_EVERYONE |  | `Enter \x22^All^\x22 if this message is to everyone.` |
| 049 | WRITE_MSG_TO |  | `Write to :` |
| 050 | CONFIRM_WRITE_MESSAGE_TO |  | `Write message to ^%a^?` |
| 051 | FUZZY_SEARCH_LIST_HEADER |  | `  Name                             Location               Country/State^\x0A ──────────────────────────────── ────────────────────── ──────────────────────` |
| 052 | FUZZY_SEARCH_LIST_FOOTER |  | ` ──────────────────────────────────────────────────────────────────────────────` |
| 053 | USER_NOT_LOCATED |  | `User not located on this system.` |
| 054 | ENTER_NETMAIL_ADDRESS_HEADER |  | `Network destination address :` |
| 055 | ENTER_NETMAIL_ADDRESS |  | `\HB┌ ^Network Addresses^ \HB──────────────┬─────────────────────────────────┐\x0A\HB│ ^?^.......... List zones          \HB│ ^1:282/?^.... Nodes in net 1:282   ...` |
| 056 | CONFIRM_NETMAIL_ADDRESS |  | `\HCNode    : ^%a^\x0A\HCTo      : ^%b^\x0A\HCCredits : ^%c^\x0A\x0AIs this information correct?` |
| 057 | NOT_ENOUGH_NETMAIL_CREDIT |  | `You do not have enough netmail credit [^%a^ left].` |
| 058 | ASK_SEND_CRASH |  | `Send message with crash priority?` |
| 059 | ASK_ATTACH_FILE |  | `Attach a file to this message?` |
| 060 | FILE_TO_ATTACH |  | `File to attach to this message:` |
| 061 | SHOW_MESSAGE_SUBJECT |  | `Subject  : ^%a^` |
| 062 | ENTER_MESSAGE_SUBJECT |  | `Subject:` |
| 063 | ASK_PRIVATE_MESSAGE |  | `Private message?` |
| 064 | SAVING_MESSAGE |  | `Saving message...` |
| 065 | SAVING_MESSAGE_ERROR |  | `^Error!^  Please inform the sysop!` |
| 066 | MESSAGE_ABORTED |  | `Message aborted.` |
| 067 | USER_REQUESTS_CHAT |  | `User ^%a^ on node ^%b^ requests chat.  \HWChat with them?` |
| 068 | MULTILINE_CHAT_STARTED |  | `\HCMulti-line chat started.  \HW[^Esc^]=\HCStop` |
| 069 | MULTILINE_CHAT_ENDED |  | `Chat ended.` |
| 070 | FATAL_ERROR |  | `^Fatal error!^  Please inform the sysop!` |
| 071 | ACCESS_DENIED |  | `Access denied!` |
| 072 | THIS_MESSAGE_AREA_IS_LOCKED |  | `This area is currently locked by another node.` |
| 073 | THERE_ARE_X_MESSAGES_IN_THIS_AREA |  | `There are ^%a^ messages in this area.` |
| 074 | THERE_ARE_NO_MESSAGES_IN_THIS_AREA |  | `There are no message in this area.` |
| 075 | READ_MESSAGES_ORDER_SELECTION | `AFRNSIM` | `\HB┌ ^Read^ \HB───────┬───────┬────────────┬──────────────┬──────────┐\x0A│ \HC[^A^]ll [^F^/^R^] \HB│ \HC[^N^]ew \HB│ \HC[^S^]elected \HB│ \HC[^I^]ndividual \HB ...` |
| 076 | READMSG_FORWARD |  | `Forward` |
| 077 | READMSG_REVERSE |  | `Reverse` |
| 078 | READMSG_ALL |  | `All` |
| 079 | READMSG_NEW |  | `New` |
| 080 | READMSG_SELECTED | `FTSE` | `[^F^]rom  [^T^]o  [^S^]ubject  [^E^]ither From/To : ` |
| 081 | READMSG_SELECTED_SEARCH_FOR |  | `Search for:` |
| 082 | READMSG_INDIVIDUAL |  | `Individual` |
| 083 | READMSG_MARKED |  | `Marked` |
| 084 | READMSG_ALL_FORWARD_OR_REVERSE | `FR` | `[^F^]orward or [^R^]everse?` |
| 085 | READMSG_START_AT_MESSAGE |  | `Start at message # [^Enter^]=\HCfirst\HW to \HClast\HW:` |
| 086 | READMSG_SEARCHING_NEW_MESSAGES |  | `Searching for new messages... ^` |
| 087 | READMSG_NO_NEW_MESSAGES_FOUND |  | `No new messages found.` |
| 088 | READMSG_X_NEW_MESSAGES_FOUND |  | `^%a^ new message(s) found.` |
| 089 | READMSG_NO_MESSAGES_FOUND |  | `No messages found.` |
| 090 | READMSG_WAIT_AFTER_EACH_MSG |  | `Wait after each message?` |
| 091 | PRESS_S_TO_STOP_OR_P_TO_PAUSE |  | `[^S^] - Stop   [^P^] - Pause.` |
| 092 | READMSG_INDIV_ASK_MSGNUM |  | `Read message number: ^` |
| 093 | READMSG_INDIV_MSG_NOT_FOUND |  | `Message not found!` |
| 094 | ASK_DELETE_MSG |  | `Delete message?` |
| 095 | MESSAGE_MARKED |  | `Message marked.` |
| 096 | EXPORT_MESSAGE_TO_FILE |  | `Export message to file:` |
| 097 | THERE_IS_NO_PREVIOUS_MSG |  | `There is no previous message.` |
| 098 | NO_ACCESS_TO_REPLIES |  | `You have no access to this reply.` |
| 099 | END_OF_MESSAGES |  | `End of messages.` |
| 100 | QSCAN_MESSAGES_ORDER_SELECTION | `AFRNSM` | `\HB┌ ^QuickScan^ \HB──┬───────┬────────────┬──────────┐\x0A\HB│ \HC[^A^]ll [^F^/^R^] \HB│ \HC[^N^]ew \HB│ \HC[^S^]elected \HB│ \HC[^M^]arked \HB│\x0A└────────── ...` |
| 101 | QSCAN_MSG_HEADER |  | `Area  Msg #   From                 To                   Subject\x0A\0F────  ─────  ──────────────────── ──────────────────── ────────────────────────` |
| 102 | QSCAN_MSG_DATALINE |  | `\0A%4a  \0D%5b  \0B%-20.20c \0E%-20.20d \0A%-24.24e` |
| 103 | SCAN_MESSAGES_ORDER_SELECTION | `AFRNSM` | `\HB┌ ^Scan^ \HB───────┬───────┬────────────┬──────────┐\x0A│ \HC[^A^]ll [^F^/^R^] \HB│ \HC[^N^]ew \HB│ \HC[^S^]elected \HB│ \HC[^M^]arked \HB│\x0A└───────────── ...` |
| 104 | SCAN_MESSAGES_SHOWMSG |  | `\0FMessage #\0D%a \HG[%b]\0B\x0AFrom: ^%c^\x0ATo  : ^%d^\x0ASubj: ^%e^` |
| 105 | SCAN_MESSAGES_PROMPT | `MNS` | `[^M^]ark  [^N^]ext  [^S^]top  \HW[^Enter^\HW]=\HCNext\HW:` |
| 106 | ENTER_MENU_PASSWORD |  | `Enter menu password:` |
| 107 | DOWNLOAD_TITLE |  | ` ^Download Files^\x0A────────────────` |
| 108 | DOWNLOAD_DELAY |  | `There is a ^%a^ minute delay before you can download files.\x0A\x0APlease try again after you have been online for ^%a^ minutes.` |
| 109 | DOWNLOAD_NOT_NOW |  | `Downloading is not permitted at this time.` |
| 110 | ENTER_FILES_TO_DOWNLOAD |  | `Enter file(s) to download.  Press [^Enter^] when done.` |
| 111 | ENTER_DOWNLOAD_FILENAME |  | `File #^%-2a^:` |
| 112 | SEARCHING_FILE_DATABASE |  | `Searching database... ` |
| 113 | NO_PERSONAL_FILES_FOUND |  | `No personal files found.` |
| 114 | DOWNLOAD_FILES_FOUND_HEADER |  | `  ^File name    Size   File area                      Action^\x0A ──────────── ────── ────────────────────────────── ─────────────────────────` |
| 115 | DOWNLOAD_FILE_FOUND_ENTRY |  | ` \0B%-12a\0E%5bk   \0A%-30.30c ` |
| 116 | FILE_EXCEEDS_LIMIT |  | `Exceeds limit (^%ak^)` |
| 117 | UPLOAD_REQUIRED |  | `^%ak^ upload required` |
| 118 | FILE_FOUND_ACTION_PROMPT | `DSQ` | `[^D^]ownload/[^S^]kip/[^Q^]uit` |
| 119 | ACTION_DOWNLOAD |  | `Download file` |
| 120 | FREE_FILE |  | `(^Free^)` |
| 121 | ACTION_FILE_SKIPPED |  | `Skip file` |
| 122 | ACTION_FILE_QUIT |  | `Quit` |
| 123 | NO_FILES_FOUND |  | `No files found.` |
| 124 | X_FILES_SELECTED |  | ` ^%a^ file(s) selected ^(%b Kb)^ - Estimated time: ^%c^` |
| 125 | NOT_ENOUGH_TIME_LEFT_FOR_DOWNLOAD |  | `You do not have enough time left to complete this download!` |
| 126 | START_DOWNLOAD_PROMPT | `DLA` | `[^Enter^] - Start   [^L^] - Logoff after transfer   [^A^] - Abort` |
| 127 | DOWNLOAD_ACTION_GOODBYE |  | `Logoff` |
| 128 | ACTIVATING_PROTOCOL |  | `Activating protocol...` |
| 129 | COPYING_FROM_CDROM |  | `Copying file '^%-13a^' to local drive...` |
| 130 | ERROR_COPYING_FROM_CDROM |  | `Error!` |
| 131 | X_FILES_DOWNLOADED_SUCCESSFULLY |  | `^%a^ file(s) (^%bk^) transferred successfully.` |
| 132 | X_FILES_NOT_DOWNLOADED |  | `^%a^ file(s) not transferred.` |
| 133 | HANGUP_AFTER_DOWNLOAD_PROMPT | `CL` | `[^C^] - Continue   [^L^] - Logoff` |
| 134 | MORE_TAG | `YNCTE` | `\0BContinue\0F [^Y^es,^N^o,^C^ontinue,^T^ag,^E^dit]` |
| 135 | ENTER_FILE_TAGS |  | `Enter tag characters:` |
| 136 | X_FILES_TAGGED |  | `^%a^ \0Bfiles tagged.   \0FPress [^Enter^] to continue.` |
| 137 | FILELIST_PRESS_S_TO_STOP |  | `[^S^] - Stop listing   [^P^] - Pause listing` |
| 138 | END_OF_FILE_LISTING |  | `End of listing.` |
| 139 | KEYWORD_SEARCH_TITLE_AND_PROMPT |  | ` ^Keyword search^\x0A────────────────\x0A\x0AEnter keyword to search for:` |
| 140 | SEARCHING_FOR_KEYWORD |  | `Searching for keyword \x22^%a^\x22...` |
| 141 | END_OF_FILE_SEARCH |  | `End of search.` |
| 142 | NEW_FILES_SEARCH_TITLE_AND_PROMPT |  | ` ^List New Files^\x0A────────────────\x0A\x0ASearch since (^%a^) [^Enter^]=\HCLast Call\HW:` |
| 143 | SEARCHING_FOR_NEW_FILES |  | `Searching new files since ^%a^...` |
| 144 | FILENAME_SEARCH_TITLE_AND_PROMPT |  | ` ^Filename Search^\x0A─────────────────\x0A\x0AEnter search filename (^wildcards allowed^):` |
| 145 | SEARCHING_FOR_FILENAME |  | `Searching for file(s) \x22^%a^\x22...` |
| 146 | CHANGE_CITY_TITLE_AND_PROMPT |  | ` ^Change City^\x0A─────────────\x0A\x0ACurrent city is: ^%a^\x0AEnter new city :` |
| 147 | CHANGE_VOICE_PHONE_TITLE_AND_PROMPT |  | ` ^Change Voice Phone Number^\x0A───────────────────────────\x0A\x0ACurrent phone number is: ^%a^\x0AEnter new phone number :` |
| 148 | CHANGE_DATA_PHONE_TITLE_AND_PROMPT |  | ` ^Change Data Phone Number^\x0A──────────────────────────\x0A\x0ACurrent phone number is: ^%a^\x0AEnter new phone number :` |
| 149 | CHANGE_STATE_TITLE_AND_PROMPT |  | ` ^Change State^\x0A──────────────\x0A\x0ACurrent state  : ^%a^\x0AEnter new state:` |
| 150 | CHANGE_ALIAS_TITLE_AND_PROMPT |  | ` ^Change Alias^\x0A──────────────\x0A\x0ACurrent alias  : ^%a^\x0AEnter new alias:` |
| 151 | CHANGE_SCREENLENGTH_TITLE_AND_PROMPT |  | ` ^Change Screen Length^\x0A──────────────────────\x0A\x0ACurrent number of lines per screen   : ^%a^\x0AEnter new number of lines per screen :` |
| 152 | ANSI_ENABLED |  | `ANSI codes are now enabled` |
| 153 | ANSI_DISABLED |  | `ANSI codes are now disabled` |
| 154 | AVATAR_ENABLED |  | `AVATAR codes are now enabled` |
| 155 | AVATAR_DISABLED |  | `AVATAR codes are now disabled` |
| 156 | AVTPLUS_ENABLED |  | `AVATAR/0+ codes are now enabled` |
| 157 | AVTPLUS_DISABLED |  | `AVATAR/0+ codes are now disabled` |
| 158 | FSED_ENABLED |  | `The fullscreen editor is now enabled` |
| 159 | FSED_DISABLED |  | `The internal line editor is now enabled` |
| 160 | CLS_ENABLED |  | `Clearscreen codes are now enabled` |
| 161 | CLS_DISABLED |  | `Clearscreen codes are now disabled` |
| 162 | PAUSE_ENABLED |  | `More prompt is now enabled` |
| 163 | PAUSE_DISABLED |  | `More prompt is now disabled` |
| 164 | IBMCHARS_ENABLED |  | `IBM character set is now enabled` |
| 165 | IBMCHARS_DISABLED |  | `IBM character set is now disabled` |
| 166 | HOTKEYS_ENABLED |  | `Hotkeys are now enabled` |
| 167 | HOTKEYS_DISABLED |  | `Hotkeys are now disabled` |
| 168 | RIP_ENABLED |  | `RIPscrip graphics are now enabled ^(when detected)^` |
| 169 | RIP_DISABLED |  | `RIPscrip graphics are now disabled` |
| 170 | ASK_HOTKEYS |  | `Do you want to use hotkeys?` |
| 171 | ASK_IBMCHARS |  | `Does your terminal support the IBM character set?` |
| 172 | ASK_RIP |  | `Do you want RIPscrip graphics when detected?` |
| 173 | ASK_RIP_FONT |  | `Do you want a large (80x24) RIP font?` |
| 174 | LARGE_RIP_FONT_SELECTED |  | `Large RIP font selected (80x24)` |
| 175 | SMALL_RIP_FONT_SELECTED |  | `Small RIP font selected (80x43)` |
| 176 | CHANGE_PASSWORD_TITLE |  | ` ^Change Password^\x0A─────────────────` |
| 177 | ENTER_NEW_PASSWORD |  | `Enter new password to use [^%a^-^15^] \HCcharacters\HW:` |
| 178 | PASSWORD_CHANGED_SUCCESSFULLY |  | `Password changed successfully` |
| 179 | LIST_USERS_TITLE_AND_PROMPT |  | ` ^List Users^\x0A──────────────\x0A\x0AEnter name to search for in user list:` |
| 180 | END_OF_USER_LIST |  | `End of list` |
| 181 | UPLOAD_TITLE |  | ` ^Upload Files^\x0A──────────────` |
| 182 | NOT_ENOUGH_FREE_DISK_SPACE |  | `There is not enough free space left on upload drive!` |
| 183 | NO_UPLOAD_DUE_TO_EVENT |  | `Due to an upcoming event, you may not upload at this time.` |
| 184 | FILE_TO_UPLOAD |  | `File to upload:` |
| 185 | UPLOAD_START_PROMPT | `UA` | `[^Enter^] - Start upload   [^A^] - Abort ` |
| 186 | READY_TO_UPLOAD_FILES |  | `Ready to receive file(s)...` |
| 187 | NO_FILES_RECEIVED |  | `No files received.` |
| 188 | CHECKING_UPLOADS |  | `Checking uploads...` |
| 189 | FILE_RECEIVED |  | `File received: ^%-13a^` |
| 190 | DUPLICATE_UPLOAD_REMOVED |  | `(DUPLICATE - \8CDELETED\0B)` |
| 191 | DUPLICATE_UPLOAD |  | `(DUPLICATE)` |
| 192 | X_FILES_UPLOADED |  | `^%a^ file(s) received ^(%bk)^` |
| 193 | NO_FILES_UPLOADED |  | `No files received.` |
| 194 | PLEASE_ENTER_UPLOAD_DESCRIPTIONS |  | `Please enter a description for your uploads. Prefix the description with\x0Aa ^'/'^ (slash) to make it a private upload.\x0AYou can enter more than one line of  ...` |
| 195 | ENTER_USERNAME_FOR_PERSONAL_FILE |  | `Enter user name for file ^%-12a^:` |
| 196 | ENTER_DESCRIPTION_LINE_1 |  | `Enter description for ^%-12a^:` |
| 197 | ENTER_DESCRIPTION_LINE_X |  | `                                  :` |
| 198 | USER_LIST_HEADER |  | `^User Name                      Location           Calls  ID^\x0A────────────────────────────── ────────────────── ───── ─────` |
| 199 | UNMARKED_ALL_MESSAGES |  | `Unmarked all messages.` |
| 200 | PAGED_TOO_MANY_TIMES |  | `You have paged the sysop too many times.` |
| 201 | PAGING_NOT_ALLOWED_RIGHT_NOW |  | `The sysop is not available right now.` |
| 202 | ASK_CHAT_REASON |  | `Reason for chat:` |
| 203 | CHAT_REASON_TOO_SHORT |  | `You must enter at least ^%a^ characters!` |
| 204 | SYSOP_NOT_RESPONDING |  | `Sysop is not responding.` |
| 205 | MSGED_HEADER |  | `\HCWelcome to the PB-X Internal Line Editor!\x0A\x0A\HWTo generate an empty line press a single space and [^Enter^].` |
| 206 | MSGED_COMMAND_LIST | `SCRDILAE` | `\HB┌ ^Editor Commands^ \HB───────────────────────────────────────────────┐\x0A│ \HC[^S^]ave Message  [^C^]ontinue     [^R^]eplace Text   [^D^]elete Lines \HB│\x ...` |
| 207 | MSGED_LIST |  | `List` |
| 208 | MSGED_SAVE |  | `Save` |
| 209 | MSGED_ASK_ABORT |  | `Abort Message?` |
| 210 | MSGED_CONTINUE |  | `Continue` |
| 211 | MSGED_EDIT_LINE |  | `Edit line # (^1^-^%a^):` |
| 212 | MSGED_DELETE_LINE |  | `Delete lines` |
| 213 | MSGED_DELETE_FROM_LINE |  | `Delete from line # ( ^1^-^%a^) :` |
| 214 | MSGED_DELETE_TO_LINE |  | `Delete to line # (^%-2a^-^%b^) :` |
| 215 | MSGED_X_LINES_DELETED |  | `^%a^ lines deleted.` |
| 216 | MSGED_INSERT_LINE |  | `Insert lines before line # (^1^-^%a^):` |
| 217 | MSGED_REPLACE_TEXT |  | `Replace text in line # (^1^-^%a^):` |
| 218 | MSGED_ENTER_TEXT_TO_REPLACE |  | `Enter text to replace:` |
| 219 | MSGED_TEXT_NOT_FOUND |  | `Text not found!` |
| 220 | MSGED_REPLACE_BY |  | `Replace by           :` |
| 221 | MSGED_LINE_NOW_READS |  | `Line now reads:` |
| 222 | VIEW_ARCHIVE_TITLE_AND_PROMPT |  | ` ^View Archive^\x0A──────────────\x0A\x0AEnter name of file to view (^with extension^):` |
| 223 | ARCHIVE_FILE_NOT_FOUND |  | `This file could not be found.` |
| 224 | ARCHIVE_HEADER_FILENAME |  | `File Name` |
| 225 | ARCHIVE_HEADER_DATE |  | `File Date` |
| 226 | ARCHIVE_HEADER_TIME |  | `Time` |
| 227 | ARCHIVE_HEADER_ORIGSIZE |  | `OrigSize` |
| 228 | ARCHIVE_HEADER_COMPSIZE |  | `CompSize` |
| 229 | TIME_LIMIT_EXCEEDED |  | `Time limit exceeded. Call back tomorrow!` |
| 230 | TIME_LIMIT_WARNING |  | `Only ^%a^ minutes remaining this call!` |
| 231 | INACTIVITY_TIMEOUT |  | `Inactive for ^%a^ seconds.  Logging off!` |
| 232 | INACTIVITY_WARNING |  | `Inactivity Warning!  You will be logged off in \8E20\0C seconds!` |
| 233 | MCHAT_TITLE |  | ` ****  ^MULTILINE CHAT^  ****` |
| 234 | MCHAT_ENTER_NODE_NUMBER |  | `Enter node number for chat request:` |
| 235 | MCHAT_CALLING_OTHER_NODE |  | `Calling other node...` |
| 236 | MCHAT_NODE_IS_NOT_AVAILABLE |  | `Requested node is unavailable.` |
| 237 | MCHAT_STARTED |  | `^Chat started!^  [^Esc^]=\HCStop` |
| 238 | MCHAT_OTHER_NODE_HUNG_UP |  | `The person on the other node has left.` |
| 239 | SELECT_AREAS_TO_SCAN_TITLE |  | ` ^Personal Mail Scan^\x0A────────────────────\x0ASelect message areas to be included in your personal mail scan.` |
| 240 | SELECT_COMBINED_AREAS_TITLE |  | ` ^Select combined/QWK areas^\x0A───────────────────────────` |
| 241 | SELECT_AREAS_TO_TOGGLE |  | `Select area number(s) to toggle:` |
| 242 | ENABLE_OR_DISABLE_ALL_AREAS | `ED` | `[^E^] - Enable all areas   [^D^] - Disable all areas   [^Enter^]=Abort` |
| 243 | ALL_AREAS_ENABLED |  | `All areas ^enabled^.` |
| 244 | ALL_AREAS_DISABLED |  | `All areas ^disabled^.` |
| 245 | EDIT_TAGGED_TITLE |  | ` ^Files Tagged^\x0A──────────────` |
| 246 | EDIT_TAGGED_PROMPT | `CUQ` | `[^C^]lear All - [^U^]ntag single file - [^Q^]uit :` |
| 247 | ALL_FILE_TAGS_CLEARED |  | `All file tags cleared.` |
| 248 | ENTER_FILE_TO_UNTAG |  | `Enter file number to untag:` |
| 249 | MAIL_FOUND_TITLE |  | ` ^The following mail is waiting for you^\x0A───────────────────────────────────────` |
| 250 | MAIL_FOUND_ACTION_PROMPT | `RLC` | `[^R^/^Enter^] Read ─ [^L^] List ─ [^C^] Continue` |
| 251 | CHECKING_MAILBOX |  | `Checking your mail box for new mail...` |
| 252 | MAILBOX_EMPTY |  | `Your mail box is empty.` |
| 253 | MESSAGES_HAVE_BEEN_MARKED |  | `Message(s) have been marked.` |
| 254 | CHECKING_FOR_PERSONAL_FILES |  | `Checking for personal files...` |
| 255 | PERSONAL_FILES_FOUND |  | `There are personal files for you:` |
| 256 | PERSONAL_FILE_FROM |  | `From ^%a^` |
| 257 | PROTOCOL_MENU_TITLE |  | `Available protocols:` |
| 258 | PROTOCOL_MENU_GOBACK |  | ` Previous Menu` |
| 259 | PROTOCOL_MENU_PROMPT |  | `Select protocol: ^` |
| 260 | ENTER_MESSAGE_AREA_NUMBER |  | `Select Message Area` |
| 261 | PRESS_ENTER_TO_LIST |  | `[^Enter^]=\HCList` |
| 262 | SELECT_MESSAGE_AREA_TITLE |  | ` ^Select Message Area^\x0A─────────────────────` |
| 263 | UNKNOWN_MESSAGE_AREA |  | `Unknown message area.` |
| 264 | ENTER_FILE_AREA_NUMBER |  | `Select File Area` |
| 265 | SELECT_FILE_AREA_TITLE |  | ` ^Select File Area^\x0A──────────────────` |
| 266 | UNKNOWN_FILE_AREA |  | `Unknown file area.` |
| 267 | ZONELIST_HEADER |  | `  ^Zone #       Zone Name                    Location                    Cost^\x0A ──────────── ──────────────────────────── ─────────────────────────── ──────` |
| 268 | NETLIST_HEADER |  | ` ^%4a:Net#      Net Name                     Location                   Cost^\x0A ──────────── ──────────────────────────── ─────────────────────────── ──────` |
| 269 | NODELIST_HEADER |  | ` ^%6a/Node#   Node Name                    Location                   Cost^\x0A ──────────── ──────────────────────────── ─────────────────────────── ──────` |
| 270 | NODE_NUMBER_NOT_FOUND |  | `Node number not found.` |
| 271 | ENTER_FILENAME_TO_DISPLAY |  | `Enter filename to display:` |
| 272 | REPLY_TO_MSG_USING_YOUR_ALIAS |  | `Reply to message using your alias?` |
| 273 | REPLY_TO_MSG_USING_AN_ALIAS |  | `Reply to message using an alias?` |
| 274 | DO_YOU_WANT_TO_CHANGE_THE_SUBJECT |  | `Do you want to change the subject?` |
| 275 | QUOTING_MESSAGE |  | `Quoting message...` |
| 276 | SHOW_GIF_INFO_TITLE_AND_PROMPT |  | ` ^Show GIF info^\x0A───────────────\x0A\x0AEnter name of GIF file(s) to examine (^wildcards allowed^) :` |
| 277 | SHOW_GIF_FILENAME |  | `File Name` |
| 278 | SHOW_GIF_RESOLUTION |  | `Resolution` |
| 279 | SHOW_GIF_COLORS |  | `Colors` |
| 280 | ENTER_BULLETIN |  | `Enter bulletin number:` |
| 281 | FILE_NOT_FOUND |  | `File not found.` |
| 282 | SELECT_MSG_AREA_TO_MOVE_MESSAGE_TO |  | `Select message area to move the message to:` |
| 283 | MOVING_MESSAGE |  | `Moving message...` |
| 284 | FORWARD_IN_SAME_AREA |  | `Forward in same area?` |
| 285 | SELECT_MSG_AREA_TO_FORWARD_MESSAGE_IN |  | `Select message area to forward message in:` |
| 286 | FORWARD_MESSAGE_TO |  | `Forward message to:` |
| 287 | FORWARDING_MESSAGE |  | `Forwarding message...` |
| 288 | TIME_STATS_TITLE |  | ` ^User Statistics^\x0A─────────────────` |
| 289 | STATS_TIME_ONLINE |  | `  \HWTime online.................... ^%5a^ \0Fminutes` |
| 290 | STATS_TIME_LEFT |  | `  Time left...................... ^%5a^ \0Fminutes` |
| 291 | STATS_FREE_TIME |  | `  Free time received this call... ^%5a^ \0Fminutes` |
| 292 | STATS_TIME_TODAY |  | `  Time used today................ ^%5a^ \0Fminutes` |
| 293 | STATS_DAILY_TIME_LIMIT |  | `  Daily time limit............... ^%5a^ \0Fminutes` |
| 294 | STATS_DAILY_DL_LIMIT |  | `  Daily download limit........... ^%5a^ \0FKb` |
| 295 | STATS_DOWNLOAD_LEFT |  | `  Download left today............ ^%5a^ \0FKb` |
| 296 | STATS_KB_DOWNLOAD |  | `  Kbytes downloaded to date...... ^%5a^ \0FKb` |
| 297 | STATS_KB_UPLOADED |  | `  Kbytes uploaded to date........ ^%5a^ \0FKb` |
| 298 | STATS_KB_UPLOAD_NEEDED |  | `  Kbytes upload needed........... ^%5a^ \0FKb` |
| 299 | STATS_FREE_DOWNLOAD |  | `  Free download without upload... ^%5a^ \0FKb` |
| 300 | STATS_LAST_CALLED |  | `  Last time called...............^ %a^ \0Fat ^%b^` |
| 301 | STATS_TOTAL_CALLS |  | `  Total calls.................... ^%5a^ \0Fcalls` |
| 302 | TOPS_TOP_CALLERS |  | `Top Callers` |
| 303 | TOPS_TOP_CALLERS_UNIT |  | `# calls` |
| 304 | TOPS_TOP_DOWNLOADERS_KB |  | `Best Downloaders (Kb)` |
| 305 | TOPS_TOP_DOWNLOADERS_KB_UNIT |  | `Kb DL` |
| 306 | TOPS_TOP_DOWNLOADERS_TIMES |  | `Best Downloaders (Times)` |
| 307 | TOPS_TOP_DOWNLOADERS_TIMES_UNIT |  | `# DL` |
| 308 | TOPS_TOP_UPLOADERS_KB |  | `Best Uploaders (Kb)` |
| 309 | TOPS_TOP_UPLOADERS_KB_UNIT |  | `Kb UL` |
| 310 | TOPS_TOP_UPLOADERS_TIMES |  | `Best Uploaders (Times)` |
| 311 | TOPS_TOP_UPLOADERS_TIMES_UNIT |  | `# UL` |
| 312 | TOPS_TOP_MSGWRITERS |  | `Best Message Writers` |
| 313 | TOPS_TOP_MSGWRITERS_UNIT |  | `# Msgs` |
| 314 | TOPS_TOP_ONLINE |  | `Total Time Online Tops` |
| 315 | TOPS_TOP_ONLINE_UNIT |  | `Time` |
| 316 | SHOW_USERS_ONLINE_HEADER |  | ` ^Node    User Name                             Location          Status^\x0A──────  ────────────────────────────────────  ────────────────  ─────────────` |
| 317 | USER_ONLINE_STATUS_BROWSING |  | `Browsing` |
| 318 | USER_ONLINE_STATUS_CHATTING |  | `Chatting` |
| 319 | USER_ONLINE_STATUS_ONLINE |  | `Offline` |
| 320 | USER_ONLINE_STATUS_INSHELL |  | `In Shell` |
| 321 | USER_ONLINE_STATUS_BUSY |  | `Busy` |
| 322 | USER_ONLINE_NO_USER_ONLINE |  | `    ***** ^No User Online^ *****` |
| 323 | DIRECTORY_TO_SHOW |  | `Directory to show:` |
| 324 | ONE_MOMENT_PLEASE |  | `One moment please...` |
| 325 | LOADING |  | `Please wait... Loading...` |
| 326 | SYSOP_SHELLING |  | `The sysop is shelling to DOS.  Please wait...` |
| 327 | SYSOP_RETURNED_FROM_DOS |  | `The sysop has returned from the DOS shell.` |
| 328 | SYSOP_CHAT_START |  | `Hello ^@<FIRSTNAME>@^, this is ^@<SYSOPNAME>@^` |
| 329 | SYSOP_CHAT_ENDED |  | `End of chat mode.` |
| 330 | SELECT_LANGUAGE_TITLE |  | `Available languages:` |
| 331 | SELECT_LANGUAGE |  | `Select a language:` |
| 332 | READING_LANGUAGE_FILE |  | `Reading language file...` |
| 333 | INVALID_ENTRY |  | `Invalid input!` |
| 334 | ASK_FAX_PHONE |  | `What is your fax phone number?` |
| 335 | ASK_MAILING_ADDRESS |  | `What is your mailing address? (\HC3 lines\HW)` |
| 336 | ASK_SEX | `MF` | `What is your sex? [^M^]ale or [^F^]emale?` |
| 337 | SELECT_DATE_FORMAT_TITLE |  | `Available date formats:` |
| 338 | SELECT_DATE_FORMAT_PROMPT |  | `Select a date format you would like to use:` |
| 339 | CHANGE_FAX_PHONE_TITLE_AND_PROMPT |  | ` ^Change fax phone number^\x0A─────────────────────────\x0A\x0ACurrent phone number is: ^%a^\x0AEnter new phone number :` |
| 340 | CHANGE_MAILING_ADDRESS_TITLE_AND_PROMPT |  | ` ^Change mailing address^\x0A────────────────────────\x0A\x0ACurrent mailing address is:\0B\x0A\x0A%a\x0A\x0A\0FEnter new mailing address (\HC3 lines\HW):` |
| 341 | CHANGE_DATE_FORMAT_TITLE |  | ` ^Change date format^\x0A─────────────────────\x0A\x0ACurrent date format is: ^%a^` |
| 342 | MALE |  | `Male` |
| 343 | FEMALE |  | `Female` |
| 344 | UNKNOWN |  | `Unknown` |
| 345 | ASK_COUNTRY |  | `What country are you calling from?` |
| 346 | CHANGE_COUNTRY_TITLE_AND_PROMPT |  | ` ^Change Country^\x0A────────────────\x0A\x0ACurrent country  : ^%a^\x0AEnter new country:` |
| 347 | END_OF_LIST_TAG | `CTE` | `\0BEnd of list\0F [^C^ontinue,^T^ag,^E^dit]` |
| 348 | SELECT_FILE_AREA_GROUP_TITLE |  | ` ^Select File Group^\x0A───────────────────` |
| 349 | SELECT_MSG_AREA_GROUP_TITLE |  | ` ^Select Message Group^\x0A──────────────────────` |
| 350 | ENTER_GROUP_NUMBER |  | `Select Message Group:` |
| 351 | UNKNOWN_GROUP |  | `Unknown group.` |
| 352 | DOWNLOAD_NOW |  | `Download now? ` |
| 353 | SCANNING_UPLOADS |  | `Scanning uploads...` |
| 354 | FOLLOWING_FILES_REJECTED |  | `The following files were rejected by the upload scanner:` |
| 355 | MSGHEADER_MESSAGENUM |  | `Message #\0B%-5a \0A[%b]` |
| 356 | MSGHEADER_PRIVATE |  | `[PRIVATE]` |
| 357 | MSGHEADER_CRASH |  | `[CRASH]` |
| 358 | MSGHEADER_KILL |  | `[KILL]` |
| 359 | MSGHEADER_FILE |  | `[FILE]` |
| 360 | MSGHEADER_SENT |  | `[SENT]` |
| 361 | MSGHEADER_FROM |  | `\x0AFrom: ^%-43.43a^    Posted: ^%b^, \0D%c` |
| 362 | MSGHEADER_TO |  | `To  : ^%-43.43a ^` |
| 363 | MSGHEADER_RECEIVED |  | `Received` |
| 364 | MSGHEADER_RECEIVED_ON |  | `Received: ^%a^, \0D%b` |
| 365 | MSGHEADER_SUBJECT |  | `Subj: ^%a^` |
| 366 | MSGHEADER_FILEATTACHED |  | `File: ^%a^` |
| 367 | MSGPROMPT_NEXT | `N` | `[^N^]ext` |
| 368 | MSGPROMPT_PREV | `P` | `[^P^]rev` |
| 369 | MSGPROMPT_AGAIN | `A` | `[^A^]gain` |
| 370 | MSGPROMPT_STOP | `S` | `[^S^]top` |
| 371 | MSGPROMPT_MARK | `M` | `[^M^]ark` |
| 372 | MSGPROMPT_REPLY | `R` | `[^R^]eply` |
| 373 | MSGPROMPT_UNREAD | `U` | `[^U^]nread` |
| 374 | MSGPROMPT_DEL | `D` | `[^D^]el` |
| 375 | MSGPROMPT_ORIG | `O` | `[^O^]rg` |
| 376 | MSGPROMPT_SYSOPFUNC | `FVTX` | `[^FVTX^]` |
| 377 | MSGHELP_TITLE |  | `^Message Read Help^\x0A─────────────────` |
| 378 | MSGHELP_NEXT |  | `  [^N^]ext          \0AGo to next message.` |
| 379 | MSGHELP_PREV |  | `  [^P^]revious      \0AGo to previous message.` |
| 380 | MSGHELP_AGAIN |  | `  [^A^]gain         \0AShow message again.` |
| 381 | MSGHELP_STOP |  | `  [^S^]top          \0AStop reading messages.` |
| 382 | MSGHELP_MARK |  | `  [^M^]ark          \0AMark this message for later retrieval.` |
| 383 | MSGHELP_REPLY |  | `^*^ [^R^]eply         \0AReply to this message.` |
| 384 | MSGHELP_DEL |  | `^*^ [^D^]elete        \0ADelete this message.` |
| 385 | MSGHELP_UNREAD |  | `^*^ [^U^]nread        \0AMark this message as unread (unreceived).` |
| 386 | MSGHELP_PLUS |  | `^*^ [^+^]             \0AMove to next message in reply-chain (if any).` |
| 387 | MSGHELP_MINUS |  | `^*^ [^-^]             \0AMove to previous message in reply-chain (if any).` |
| 388 | MSGHELP_ORIG |  | `^*^ [^O^]riginal      \0AMove to your original message when reading replies.` |
| 389 | MSGHELP_FORWARD |  | `^*^ [^F^]orward       \0AForward this message to another user.` |
| 390 | MSGHELP_PRIVATE |  | `^*^ Priva[^T^]e       \0AToggle the \x22private\x22 status of this message.` |
| 391 | MSGHELP_MOVE |  | `^*^ Mo[^V^]e          \0AMove this message to another area.` |
| 392 | MSGHELP_EXPORT |  | `^*^ E[^X^]port        \0AExport this message to any file.` |
| 393 | MSGHELP_NOTE |  | `(^*^) Not available with all messages.` |
| 394 | CHANGE_PROTOCOL_TITLE |  | `Change Default Protocol   (current = ^%a^)\x0A───────────────────────` |
| 395 | NO_DEFAULT_PROTOCOL |  | `No default protocol` |
| 396 | PROTOCOL_SELECTED |  | `Selected protocol: ^%a^` |
| 397 | ENTER_SELECTION_PASSWORD |  | `Enter password for this selection:` |
| 398 | SYSTEM_GOING_DOWN |  | `System going down for urgent maintenance` |

## Prompts 400 to 442: message centre

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 400 | MC_READ_QUESTION | `FNBYSQ` | `\|CR\|09Read messages: \|15F\|07orward, \|15N\|07ew, \|15B\|07y you, \|15Y\|07ours, \|15S\|07earch, \|15Q\|07uit? ` |
| 401 | MC_BEGIN_READING |  | `\|CR\|09Begin reading at \|07(\|151\|07-\|15\|&1\|07): ` |
| 402 | MC_NOTHING_FOUND |  | `\|CR\|12No messages found.\|CR` |
| 403 | MC_EMPTY_AREA |  | `\|CR\|12There are no messages in this area.\|CR` |
| 404 | MC_READER_PROMPT |  | `\|09[\|15\|&1 \|07of \|15\|&2\|09] \|07Reading Messages \|08(\|15?\|08/\|07Help\|08)\|07: ` |
| 405 | MC_END_OF_AREA |  | `\|CR\|14End of messages in this area.\|CR\|PA` |
| 406 | MC_ASK_TO |  | `\|CR\|09To \|08(\|07Enter\|08=\|07All\|08)\|07: \|15` |
| 407 | MC_ASK_SUBJECT |  | `\|09Subject: \|15` |
| 408 | MC_POST_ABORTED |  | `\|CR\|12Message aborted.\|CR` |
| 409 | MC_NO_POST_ACCESS |  | `\|CR\|12You can't post in this area.\|CR` |
| 410 | MC_INDEX_LINE |  | `\|10\|&5\|07\|$L05\|&1  \|03\|$R30\|&2 \|11\|$R18\|&3 \|09\|$R17\|&4` |
| 411 | MC_INDEX_LINE_BAR |  | `\|16\|10\|&5\|15\|17\|$L05\|&1  \|$R30\|&2 \|$R18\|&3 \|$R17\|&4\|16` |
| 412 | MC_NEW_MARK |  | `*` |
| 413 | MC_JUMP_TO |  | `\|CR\|09Jump to message \|07(\|151\|07-\|15\|&1\|07): ` |
| 414 | MC_DELETE_ASK | `YN` | `\|CR\|09Delete this message? ` |
| 415 | MC_NEWSCAN_ON |  | `\|CR\|15\|&1 \|07is now in your new message scan.\|CR` |
| 416 | MC_NEWSCAN_OFF |  | `\|CR\|15\|&1 \|07is no longer in your new message scan.\|CR` |
| 417 | MC_IGNORE_NEWSCAN | `YN` | `\|CR\|09Remove \|15\|&1 \|09from your new message scan? ` |
| 418 | MC_FORWARD_AREA |  | `\|CR\|09Forward to which area \|08(\|15?\|08=\|07list\|08)\|07: ` |
| 419 | MC_MOVE_AREA |  | `\|CR\|09Move to which area \|08(\|15?\|08=\|07list\|08)\|07: ` |
| 420 | MC_EXPORT_FILE |  | `\|CR\|09Export to file: ` |
| 421 | MC_EXPORTED |  | `\|CR\|07Message exported to \|15\|&1\|07.\|CR` |
| 422 | MC_NO_THREAD_BACK |  | `\|CR\|12No earlier message in this thread.\|CR` |
| 423 | MC_NO_THREAD_FWD |  | `\|CR\|12No more replies.\|CR` |
| 424 | MC_SEARCH_FOR |  | `\|CR\|09Search for: \|15` |
| 425 | MC_SCANNING_AREA |  | `\|CR\|07Scanning \|15\|&1\|07...\|CR` |
| 426 | MC_MANDATORY |  | `\|CR\|14You must read the new messages in \|15\|&1\|14.\|CR\|PA` |
| 427 | MC_QUOTE_HEADER |  | `On \|&1, \|&2 said the following...` |
| 428 | MC_STATUS_WORDS |  | `Local,Echo,Priv,Sent,Del,Read` |
| 429 | MC_READER_KEYS |  | `NPAJGITHL[]+RDEFMXKQ?` |
| 430 | MC_INDEX_KEYS |  | `EJAGQ?` |
| 431 | MC_COMMANDS_TITLE |  | ` Commands ` |
| 432 | MC_COMMANDS_LIST |  | `N-Next,P-Previous,A-Again,J-Jump,G-Next area,I-Ignore rest,T-Newscan,H-Set last read,L-List,[-Thread back,]-Thread forward,+-Next reply,R-Reply,D-Delete,E-Edit, ...` |
| 433 | MC_NO_NEW |  | `\|CR\|07No new messages.\|CR` |
| 434 | MC_GROUP_LINE |  | `\|15\|$L03\|&1\|08) \|07\|&2` |
| 435 | MC_GROUP_ASK |  | `\|CR\|09Group number \|08(\|07Enter\|08=\|07quit\|08)\|07: ` |
| 436 | MC_AREA_NO_ACCESS |  | `\|CR\|12You don't have access to that area.\|CR` |
| 437 | MC_SAVED |  | `\|CR\|07Message saved.\|CR` |
| 438 | MC_DELETED |  | `\|CR\|07Message deleted.\|CR` |
| 439 | MC_FORWARDED_NOTE |  | `* Forwarded from \|&1 by \|&2` |
| 440 | MC_SET_LASTREAD |  | `\|CR\|07Last read set to message \|15\|&1\|07.\|CR` |
| 441 | MC_TAGLINE_ASK |  | `\|CR\|09Tagline \|08(\|15Enter\|08=\|07use, \|15R\|08=\|07random, \|15S\|08=\|07search, \|15N\|08=\|07none\|08)\|07: ` |
| 442 | MC_PERSONAL_ASK | `YN` | `\|CR\|15You have \|14\|&1 \|15new personal message(s).  \|07Read them now? ` |

## Prompts 443 to 462: mailbox

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 443 | MB_LINE |  | `\|11 \|&1 \|10\|&5 \|07\|$R22\|&2 \|15\|$R32\|&3 \|03\|&4` |
| 444 | MB_LINE_BAR |  | `\|17\|11 \|&1 \|10\|&5 \|15\|$R22\|&2 \|$R32\|&3 \|&4\|16` |
| 445 | MB_TYPE_MARKS |  | `E,I,N,P` |
| 446 | MB_FOLDER_INBOX |  | `Inbox` |
| 447 | MB_FOLDER_SENT |  | `Sent` |
| 448 | MB_KEYS |  | `WDFQ?A` |
| 449 | MB_EMPTY |  | `\|CR\|07No mail in \|15\|&1\|07.\|CR\|PA` |
| 450 | MB_SEND_TITLE |  | ` Send ` |
| 451 | MB_SEND_LIST |  | `L-Local email,N-Netmail,I-Internet email` |
| 452 | MB_ASK_USER |  | `\|CR\|09Send to which user: \|15` |
| 453 | MB_ASK_ADDRESS |  | `\|CR\|09Internet address: \|15` |
| 454 | MB_NO_USER |  | `\|CR\|12There is no user \|15\|&1\|12 here.\|CR\|PA` |
| 455 | MB_BAD_ADDRESS |  | `\|CR\|12That is not an e-mail address.\|CR\|PA` |
| 456 | MB_FWD_IS_ON | `YN` | `\|CR\|07Your mail is forwarded to \|15\|&1\|07.  Turn forwarding off? ` |
| 457 | MB_FWD_ASK |  | `\|CR\|09Forward your mail to (e-mail address, Enter = no): \|15` |
| 458 | MB_FWD_ON |  | `\|CR\|07New mail will be forwarded to \|15\|&1\|07.\|CR\|PA` |
| 459 | MB_FWD_OFF |  | `\|CR\|07Forwarding is off.\|CR\|PA` |
| 460 | MB_NO_EMAIL |  | `\|CR\|12You don't have an e-mail address on this BBS.\|CR\|PA` |
| 461 | MB_ATTACH_ASK | `YN` | `\|CR\|09Attach a file to this mail? ` |
| 462 | MB_YOU_GOT_MAIL |  | `\|CR\|14You've got mail from \|15\|&1\|14!  \|07(\|&2 new)\|CR\|PA` |

## Prompts 463 to 467: message centre, more

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 463 | MC_NO_PERSONAL |  | `\|CR\|13There are no new messages.\|CR\|CR\|PA` |
| 464 | MC_DRAFTS_ASK | `YN` | `\|CR\|14You have \|15\|&1\|14 saved draft message(s).  \|07Review them now? ` |
| 465 | MC_NO_DRAFTS |  | `\|CR\|07You have no saved draft messages.\|CR\|PA` |
| 466 | MC_DRAFT_SAVED |  | `\|CR\|07Your message was saved as a draft.\|CR\|PA` |
| 467 | MC_UPLOAD_NONE |  | `\|CR\|12No file was received.\|CR\|PA` |

## Prompts 468 to 473: node messages

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 468 | NS_ASK_NODE |  | `\|09Send a message to which node \|08(\|150\|08=\|07everybody\|08)\|07: ` |
| 469 | NS_ASK_TEXT |  | `\|CR\|09Message\|08: \|07` |
| 470 | NS_SENT |  | `\|CR\|CR\|07Message sent.\|CR\|PA` |
| 471 | NS_NO_NODE |  | `\|CR\|CR\|12Nobody is on node \|15\|&1\|12.\|CR\|PA` |
| 472 | NS_RECEIVED |  | `\|CR\|CR\|14Message from \|15\|&1\|14 (node \|15\|&2\|14):\|CR\|07\|&3\|CR\|PA` |
| 473 | NS_SYSTEM |  | `\|CR\|CR\|14System message:\|CR\|07\|&3\|CR\|PA` |

## Prompts 474 to 481: checking an email address

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 474 | EV_SENDING |  | `\|CR\|14Sending validation code to \|15\|&1 \|14... \|XX` |
| 475 | EV_SENT |  | `Sent\|CR` |
| 476 | EV_SEND_FAILED |  | `\|12Unable to send\|CR\|CR\|PA` |
| 477 | EV_ASK_CODE |  | `\|CR\|09Enter e-mail validation code: \|11` |
| 478 | EV_OK |  | `\|CR\|14Your e-mail address has been verified!\|CR\|CR\|PA` |
| 479 | EV_FAILED |  | `\|CR\|12E-mail validation failed.\|CR\|CR\|PA` |
| 480 | EV_ASK_EMAIL |  | `\|CR\|09Your e-mail address: \|11` |
| 481 | EV_ALREADY |  | `\|CR\|07Your e-mail address \|15\|&1\|07 is already verified.\|CR\|CR\|PA` |

## Prompts 482 to 491: two-factor login

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 482 | TFA_ASK_CODE |  | `\|CR\|09Authenticator code: \|11` |
| 483 | TFA_WRONG |  | `\|CR\|12That code isn't right.\|CR` |
| 484 | TFA_SETUP |  | `\|15Two-factor login\|07: add this account to your authenticator app (Google Authenticator, Authy, ...):\|CR\|07scan the code below, or type the key \|15\|&1\|07 (acco ...` |
| 485 | TFA_NOT_ON |  | `\|CR\|12Two-factor login was not turned on.\|CR\|CR\|PA` |
| 486 | TFA_ON |  | `\|CR\|14Two-factor login is on.  You'll be asked for a code each time you log in.\|CR\|CR\|PA` |
| 487 | TFA_DISABLED |  | `\|CR\|07Two-factor login isn't used on this BBS.\|CR\|CR\|PA` |
| 488 | TFA_IS_REQUIRED |  | `\|CR\|07Two-factor login is required for your account; it can't be turned off.\|CR\|CR\|PA` |
| 489 | TFA_ASK_OFF | `YN` | `\|CR\|09Turn two-factor login off? ` |
| 490 | TFA_OFF |  | `\|CR\|07Two-factor login is off.\|CR\|CR\|PA` |
| 491 | TFA_MUST_SETUP |  | `\|CR\|14Your account needs two-factor login.  Set it up now.\|CR` |

## Prompts 492 to 494: viewing a file from a list

| No. | Name | Keys | Standard text |
|---|---|---|---|
| 492 | FV_WHICH |  | `\|09View which file \|08(\|07its letter, \|15Enter\|08=\|07none\|08)\|07: \|15` |
| 493 | FV_CANT_VIEW |  | `\|CR\|12\|&1 can't be viewed.\|CR\|PA` |
| 494 | FV_VIEW_KEY |  | ` \|08[\|15V\|08]\|07iew ` |
