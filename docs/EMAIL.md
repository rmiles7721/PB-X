# PB-X email (pbxmail)

`pbxmail` is PB-X's mail server, working the way Synchronet's mail server does. Every BBS user at level `MinLevel` or above has an address, `<handle>@<Domain>`. In the address, spaces become dots: the handle "Night Owl" is `night.owl@shadowscope.com`.

**Internet mail shows the handle, never the real name:**

- The From name and the address are the handle, on mail written on the BBS, in a mail program (whatever name the program is set up with) and on emailed replies. Forwarded BBS email says "Night Owl via ...", or "A caller via ..." without a handle.
- Mail **to** `real.name@<Domain>` still arrives, as it always did. When two callers would have the same address, it belongs to the one who comes first in the user list.
- A caller without a handle, or whose handle's address belongs to another caller, can't send mail to the Internet: the writer gets a "Not delivered" message that says why, and a mail program is told at once. They do receive mail, and mail between BBS users works.
- A sysop without a handle, and the board itself, send as the BBS's name from `postmaster@<Domain>`. Mail to that address goes to the sysop.
- `pbxmail users` lists every address, and who has none.
- What a caller writes in the text, such as a signature, goes out as it is.

Mail for users goes into the email message area. Users read it on the BBS or in a mail program over POP3 or IMAP. Mail written on the BBS to an Internet address goes out through the relay (your web host).

It also does what the old `emailgw.py` gateway did:
- fetches the catch-all mailbox at the web host (IMAP),
- keeps attachments,
- forwards mail to callers' own email, and sends their replies back to whoever wrote to them.

```
pbxmail [-D<dir>] server     every server below + the send queue + fetching (pbxd [Services] Run)
pbxmail [-D<dir>] send       send the queue once
pbxmail [-D<dir>] fetch      fetch the catch-all mailbox once
pbxmail [-D<dir>] forward    forward new mail once
pbxmail [-D<dir>] notices    email callers about echomail for them, once, without waiting for the time of day
pbxmail [-D<dir>] purge      remove attachments older than AttachKeepDays
pbxmail [-D<dir>] users      list every user's address
pbxmail [-D<dir>] held       list mail kept for users without a verified address
pbxmail [-D<dir>] dkimkey    make the DKIM key, show its DNS record
pbxmail [-D<dir>] dkimcheck  is the record in DNS, and right?
```

Stop the server by creating `DATA\MAIL\PBXMAIL.STOP`, or with Ctrl+C. The log is `DATA\MAIL\PBXMAIL.LOG`.

## Settings: PBX.INI [Email]

pbxcfg: Shift-F5 Internet & FidoNet > Email server (three screens).

**This section holds passwords. Keep PBX.INI private.**

```
[Email]
Domain          = shadowscope.com
MailArea        = 1            ; the message area that holds email
MinLevel        = 25           ; users below this level have no address
VerifiedOnly    = Yes          ; Internet mail only for users with a verified email address
HeldDays        = 90           ; mail from the Internet for the others is kept this long (0 = until they verify)
VerifiedLevel   = 0            ; the level a user is raised to when the address is verified (0 = as menu function 84 says)

; servers (0 or missing = off)
SmtpPort        = 25           ; mail from other servers (STARTTLS)
SubmissionPort  = 587          ; mail programs send here: STARTTLS, log in first (RFC 6409)
SmtpsPort       = 465          ; the same with TLS from the start (RFC 8314)
Pop3Port        = 110          ; STLS
Pop3sPort       = 995          ; TLS from the start
ImapServerPort  = 143          ; STARTTLS
ImapsPort       = 993          ; TLS from the start
JmapsPort       = 443          ; JMAP over HTTPS
JmapPort        = 0            ; JMAP over plain HTTP, only behind a TLS proxy or tunnel
JmapUrl         =              ; the address mail programs use, e.g. https://mail.shadowscope.com (empty: from the request)
Listen          =              ; one address to listen on (empty = all, IPv4 and IPv6)
CertFile        = C:\PB\MAIL\cert.pem   ; PEM certificate (with its chain) for TLS
KeyFile         = C:\PB\MAIL\key.pem    ; its private key
LoginNeedsTLS   = Yes          ; logins only on encrypted connections
MaxSizeKB       = 10240
Pop3Delete      = Yes          ; POP3 DELE deletes (No: only marks it received)

; the relay (smart host) for mail to the Internet
Relay           = mail.example.com:587
RelayTLS        = StartTLS     ; StartTLS / TLS (port 465) / No
RelayUser       = bbs@shadowscope.com
RelayPassword   = ...
RetryMinutes    = 15
GiveUpHours     = 72           ; then the writer gets a "Not delivered" message

; the catch-all mailbox at the web host
Imap            = mail.example.com:993
ImapTLS         = Yes
ImapUser        = catchall@shadowscope.com
ImapPassword    = ...
ImapFolder      = INBOX
ImapDeliveredFolder = BBS-Delivered
ImapRejectedFolder  = BBS-Rejected
ImapPollSeconds = 120

; attachments and forwarding
AttachDir       = C:\PB\MAILATT\   ; default <system>\MAILATT\
AttachKeepDays  = 30
ForwardNetmailArea = 0         ; also forward new netmail from this area

; email to callers about echomail for them
EchoNotices     = No           ; Yes: callers with a verified address can switch it on
EchoNoticeTime  = 08:00        ; "once a day" goes out then
EchoNoticeMax   = 10           ; most of these emails to one caller in 24 hours (0 = any number)

; spam and virus filtering (programs you install; mail goes through if they're down)
SpamFilter      = SpamAssassin ; None / SpamAssassin (spamd) / Rspamd
SpamHost        = 127.0.0.1:783   ; rspamd: 127.0.0.1:11333
SpamRejectScore = 0            ; >0: refuse mail scoring this much or more
SpamSubjectTag  = [SPAM]
VirusFilter     = ClamAV       ; None / ClamAV (clamd)
VirusHost       = 127.0.0.1:3310
```

## Who may use Internet email

With `VerifiedOnly = Yes` (the default) only a user whose own email address is **verified** (menu function 84, EMAILVAL.md) can send mail to the Internet or receive it. The security level doesn't count. The sysop, and the board itself, always can: the verification codes go out as the sysop's mail.

Mail between users of the BBS never needs it, also when it is written in a mail program or to `handle@<Domain>`. So the email area can be open to every level that may write personal mail, for example 20, and `MinLevel` can be the same.

**Sending**, for a user without a verified address:

- In the mailbox, a reply, a draft or a new message to an Internet address: the BBS says why (prompt 830) and offers to verify the address right there (831). The same goes for turning forwarding on. The web site says so on the form.
- A mail program gets the reason at once (SMTP 550, JMAP `forbiddenToSend`).
- However else such a message got into the email area (QWK, a door, a script): pbxmail doesn't send it, and the writer gets it back in a "Not delivered" message with the reason. It isn't sent later either, when the address is verified.
- Nothing is forwarded to their own address, and an emailed reply comes back to them on the BBS as "Not delivered".

**Receiving**: mail from the Internet for such a user isn't refused or lost. It is kept in `DATA\MAIL\HELD\`, after the spam and virus checks, and the user gets one message on the BBS that says email is waiting and how to get it. Within ten seconds after the address is verified pbxmail delivers all of it. What nobody claims within `HeldDays` is removed, with a line in the log. `pbxmail held` lists what is kept, and for whom.

`pbxmail users` shows who isn't verified. Users brought over by pbximport whose address was verified in Mystic are verified here too.

## Mail coming in

- **SMTP (port 25).** Mail for a user is delivered to the email area. Unknown users get `550`. Mail for other domains is refused (`554`) unless the sender has logged in.
- **The catch-all mailbox.**
  - Each message goes to the users it was really sent to. The envelope headers decide: `Envelope-To`, `X-Original-To`, `Delivered-To` and the like. Only when there are none are `To`/`Cc` used. This is `emailgw.py`'s rule.
  - Delivered mail is moved to `BBS-Delivered`, and mail for nobody here to `BBS-Rejected`. Nothing is deleted.
- **How a message is stored.**
  - From/To/Subject are cut to ProBoard's sizes (35/35/65), and the text is converted to CP437.
  - Mail with only an HTML part is turned into plain text.
  - The original sender's address is kept in a `REPLYADDR` kludge and the Message-ID in `RFCID`.
- **Attachments.**
  - Files become ProBoard **personal files** (PVTFILES.PB) for the user, so they can download them with ProBoard's "download personal files" function.
  - The message text gives each file's name and size.
  - Files are kept `AttachKeepDays`, then removed.
  - POP3 and IMAP clients get them back as normal attachments.
- **Spam and viruses.**
  - **ClamAV:** a message with a virus is refused (`554`), or moved to `BBS-Rejected` when it comes from the catch-all mailbox.
  - **SpamAssassin / Rspamd:** a message above `SpamRejectScore` is refused (Rspamd's own "reject" counts too). Other spam is delivered with `X-Spam-Flag: YES`, `X-Spam-Status` and `[SPAM]` added to the subject. Rspamd's "soft reject" or "greylist" answer gets a `451` (try again later).
  - Mail sent by your own logged-in users is checked for viruses but not for spam.

## Mail going out

- **From the BBS.** A message in the email area that was written on the BBS and not yet sent goes out through the relay. It is addressed by one of these, in this order:
  - an address typed as the To name (`joe@example.com`),
  - a `TO-ADDR` kludge,
  - a reply to an Internet message: it goes to that message's `REPLYADDR`, with `In-Reply-To`.

  A reply written on the BBS or the web site carries the address and the Message-ID itself (`TO-ADDR`, `IN-REPLY-TO`), so it goes out even when the original is deleted first, and so does every further reply. For one without them (a door's), pbxmail goes back up the reply chain; not for mail older than `GiveUpHours`.

  Mail between BBS users stays local.
- **From mail programs.** Users log in on port 587 or 465 and send. Mail for BBS users is delivered here. Other mail is queued and sent as the program wrote it, attachments included; only the From line, and callers' addresses in To, Cc and Reply-To, become handles. A copy also shows in the email area as sent mail.
- **Failures.** A permanent refusal, or `GiveUpHours` of failures, sends the writer a "Not delivered" message on the BBS. So does a new message to a name that no user has and that has no Internet address.

### Direct delivery (no relay)

`Delivery = Direct` (pbxcfg: Email > Sending) sends mail straight to the other system's mail server on port 25 instead of through the relay. The relay stays the default: many home connections block port 25, and mail from a home address is often treated as spam unless it has proper reverse DNS, SPF and DKIM.

| Setting | Default | |
|-|-|-|
| `Delivery` | `Relay` | `Relay` or `Direct` |
| `DnsServers` | the system's | DNS servers to ask, e.g. `1.1.1.1, 9.9.9.9` (`ip:port` works) |
| `HeloName` | `Domain` | the name pbxmail gives in EHLO; should match your IP's reverse DNS |
| `DANE` | `Yes` | check TLSA records (RFC 7672) |
| `MTASTS` | `Yes` | follow MTA-STS policies (RFC 8461) |
| `CaFile` | `DATA\CACERT.PEM` | trusted CAs (PEM) for MTA-STS certificate checks |
| `CaWarnDays` | `45` | email the sysop when the CA list is older than this |

For each message:

1. The mail servers come from the domain's MX records, or the domain itself when it has none. A "null MX" (RFC 7505) means the domain takes no mail: the message is returned at once.
2. **DANE:** when the DNS server says the MX answer *and* the server's `_25._tcp` TLSA records passed DNSSEC (the AD flag), TLS is required and the certificate must match a TLSA record (DANE-EE usage 3, or DANE-TA usage 2). PB-X doesn't check DNSSEC signatures itself, so DANE only works with a DNS server that does (1.1.1.1, 9.9.9.9, 8.8.8.8, or your own unbound). With one that doesn't, mail still goes out, without DANE.
3. **MTA-STS:** when the domain publishes a policy in `enforce` mode, only the servers it lists are used, with TLS and a certificate signed by a CA in `CaFile` for that server's name. Policies are kept in `DATA\MAIL\MTASTS\` until their `max_age`. DANE wins when both apply.
4. Otherwise STARTTLS is used when offered (without checks) and plain SMTP when it isn't.

A server that refuses (5xx) returns the message; anything else tries the next server, then waits for the next retry.

**The CA list:** `tools\pbxcaupd.py` (standard Python 3) downloads curl's copy of Mozilla's trusted CAs, checks its SHA-256 and replaces `CaFile`; it writes `CACERT.PEM.STATUS` (`OK ...` / `FAIL ... why`). Run it from an event every week or so. pbxmail checks every hour and emails the sysop (once a day) when the list is missing, older than `CaWarnDays`, or the last update failed.

**DKIM:** pbxmail signs mail with your domain's own key, so other systems can see it really comes from you.

1. `pbxmail dkimkey` makes the key (`DATA\DKIM.KEY`, 2048-bit RSA) and shows the TXT record, also kept in `DATA\MAIL\DKIM.TXT`.
2. Add that record at your DNS provider.
3. `pbxmail dkimcheck` tells you when the record is there and matches.

Nothing is signed until the key exists. `DKIM` = `Direct` (default: only mail delivered directly), `Always` (mail through the relay too; for a relay that doesn't sign), or `No`. `DkimSelector` (`pbx`) and `DkimKeyFile` are for a key you already have. The signature is rsa-sha256, relaxed/relaxed. To change keys, use a new selector and leave the old record in DNS for a week. Add an SPF record for your address too.

**Checking a domain:** `pbxmail checkmx example.com` prints the mail servers, whether DANE applies, and the MTA-STS policy.

## Reading mail in a mail program

- **POP3:** `USER`/`PASS` or `AUTH PLAIN`/`LOGIN`, with `UIDL`, `TOP` and `DELE`. A deleted message is removed from the email area.
- **IMAP:**
  - The folders are `INBOX`, `Sent` (what the user wrote, read only) and `Trash`. Moving a message to Trash deletes it.
  - `\Seen` is ProBoard's "received" flag, so reading in a mail program also marks it read on the BBS. `\Answered` and `\Flagged` are kept in `DATA\MAIL\IMAP\<user>.FLG`.
  - IMAP IDLE tells the program about new mail right away.
  - Folders can't be created. A copy saved to Sent is accepted and dropped, because the BBS already has it.
- **Logging in.** The user name can be the BBS name, the handle, either address (handle or real name), or the part before the @. The password is the BBS password. With `LoginNeedsTLS = Yes`, logins only work on encrypted connections (STARTTLS/STLS, or ports 465, 993 and 995).

## JMAP (RFC 8620 / RFC 8621)

JMAP is the newer JSON-over-HTTPS way to read and send mail.

- **Addresses.** Clients find it at `https://<host>/.well-known/jmap`. The API is `/jmap/api/`, plus `/jmap/upload/`, `/jmap/download/` and push (`/jmap/eventsource/`).
- **Logging in.** HTTP Basic with the BBS name, alias or address and the BBS password. `LoginNeedsTLS` applies, so on `JmapPort` (plain HTTP) logins are refused unless it's `No`.
- **Mailboxes.**
  - Inbox, Sent and Trash work as they do in IMAP.
  - **Drafts** are kept in `DATA\MAIL\JMAP\<user>\`.
  - Keywords `$seen`, `$answered` and `$flagged` are shared with IMAP and the BBS.
- **Sending** (EmailSubmission).
  - Mail to BBS users is delivered here; other mail is queued for the relay.
  - The Bcc line is taken out.
  - You can only send as your own address (`forbiddenFrom`), and to the Internet only with a handle (`forbiddenToSend`).
- **Methods.**
  - Supported: Core/echo; Mailbox/get, /query, /changes; Email/get, /query, /set, /import, /changes; Thread/get, /changes; SearchSnippet/get; Identity/get, /changes; EmailSubmission/get, /query, /set, /changes. Result references (`#ids`) work.
  - A `/changes` call from an older state answers `cannotCalculateChanges`, and the client fetches again.

## Forwarding to callers' own email

`DATA\MAIL\FORWARD.TXT`, one line per user:

```
Captain Obvious = captain@gmail.com
```

- **What's forwarded.** New mail for that user is sent to their own address, attachments included, from `reply-<token>@<Domain>`. This covers BBS email, Internet email, and netmail when `ForwardNetmailArea` is set. The BBS keeps its copy.
- **Replies.** A reply to that address is only accepted from the user's own address, and the quoted original is cut off. It goes back the way the message came:
  - Internet email: from the user's BBS address (the handle) to the writer.
  - BBS email: to the writer on the BBS.
  - Netmail: a netmail that pbxtoss sends.
- **Tokens.** They're kept 120 days in `DATA\MAIL\TOKENS.TXT`.

## Email to callers about echomail

With `EchoNotices = Yes` (pbxcfg: Email > Email to callers about echomail) a caller can get an email at their own address when somebody
writes to them, or answers them, in an echomail area. Each caller picks **Off**, **Immediately** or **Once a day** with menu function 94
`echomail` ([CALLERSET.md](CALLERSET.md)) or on the web site's account page. It starts as Off.

- **Who:** callers with a verified address (flag V), at that address only. When the address changes, it stops until the new one is verified.
- **Which messages:** the ones to their name or handle, as in the scan for personal messages at the login, in echomail and QWK network areas they
  may read. Not their own, not those they have read before the email goes out, and none from before they switched it on.
- **What it says:** who wrote, the area, the subject and the date, as the area shows them; not the text. It comes from `postmaster@<Domain>`
  and says how to switch it off. An answer to it reaches the sysop, not the writer.
- **Immediately** means within two or three minutes: messages that come together are in one email. After `EchoNoticeMax` emails in
  24 hours the rest waits, and comes in one.
- **Once a day** is one email after `EchoNoticeTime` with everything since the last one, and none when there is nothing.
- **Each message once.** pbxmail remembers for 60 days whom it told about which message (by MSGID). It writes that
  down before the email goes out, so a crash or a lost answer from the mail server can cost a caller one notice, but never sends it twice.
  Messages written more than 7 days ago
  are left out, so an import or a rescan sends nothing. When you switch it on, it begins with what comes in after that.

pbxmail's server does it, once a minute, and only reads the message areas: nothing is posted, and nothing goes to a network.
It looks only into areas that changed.

## Netmail from outside: an email becomes a netmail

    john.doe.1-229-426@mail.example.com       netmail to John Doe at 1:229/426
    john.doe.1-229-426-5@mail.example.com     ... at the point 1:229/426.5

Off until `[Email] NetmailFrom` names who may do it, one line for each address (pbxcfg:
Email server, "Who may send netmail by email"):

    NetmailFrom = me@gmail.com; Joe Sysop       address; the name on the netmail

- The mail must carry a DKIM signature of the sender's own domain that is right (Gmail,
  Outlook and Yahoo sign everything), because anybody can write any From: line. It must
  cover From, To, Date, Subject and Message-ID, the netmail address must be in To or Cc,
  the mail may be a week old, and each one counts once. Anything else is refused and
  goes in the log. What enters FidoNet through your system is your responsibility.
- Dots and `_` in the name become spaces; a name in small letters gets its capitals.
- The netmail goes in the netmail area of FTN.INI and out by the links and routes there.
  When there is no way to that zone, the sender gets an email that says so.
- Text only: attached files are left out, with a line that says so.
- Works for mail from the catch-all mailbox and for mail on the SMTP port.

## Files (DATA\MAIL\)

| File | Holds |
|---|---|
| `PBXMAIL.LOG` | the log |
| `QUEUE.TXT` | when each unsent message was first tried |
| `OUT_<n>.EML` | messages from mail programs, waiting to go out |
| `HELD\*.EML` | mail from the Internet for users without a verified address |
| `FORWARD.TXT` | who gets forwarding, and where |
| `FORWARD.PTR` | how far forwarding has got in each area |
| `TOKENS.TXT` | reply tokens |
| `NOTICES.TXT` | email about echomail: how far each area was looked through, what waits, who was told what |
| `NETGATE.TXT` | emails that became netmail, for 30 days |
| `IMAP\*.FLG` | IMAP flags |

## Not yet


## Standards

RFC 8620 and 8621 (JMAP), RFC 5321 (SMTP), 7505 (null MX), 7672 (DANE for SMTP), 6698 (TLSA), 8461 (MTA-STS), 7435 (opportunistic security), 5322 (message format), 2045-2047 (MIME), 3207 (STARTTLS), 4954 (SMTP AUTH), 6409 (submission), 8314 (implicit TLS), 1939 (POP3), 2595 (STLS), 9051/3501 (IMAP4rev1), 2177 (IDLE), 7888 (LITERAL+), 2971 (ID), 2342 (NAMESPACE), 3691 (UNSELECT), 6851 (MOVE).

Tests: ctest `smoke_pbxmail` (tests/mail: mock relay, IMAP mailbox and filters).
