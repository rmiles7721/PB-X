# MQTT and Home Assistant (pbxd)

pbxd can send the BBS's state to an MQTT broker (for example the Mosquitto
add-on in Home Assistant) and do things when a topic changes. Home Assistant
finds everything by itself (MQTT discovery). It shows up as one device with the
same entities the Mystic bridge (bbsmqtt.py) made.

Settings: pbxcfg, Shift-F5 (Internet & FidoNet), M (MQTT). They are kept in
PBX.INI under `[MQTT]` and `[MQTT Sub 1]` .. `[MQTT Sub 8]`. After a
change pbxd connects to the broker again by itself.

## [MQTT]

| Key | Default | What it does |
|---|---|---|
| Enabled | No | MQTT on or off |
| Broker | 127.0.0.1 | broker address (name or IP) |
| Port | 1883 | 8883 is the usual port for TLS |
| TLS | No | encrypted connection (the broker's certificate isn't checked, so self-signed works) |
| KeepAlive | 60 | seconds |
| Username / Password | | the broker's login (pbxcfg shows the password as ***) |
| ClientId | pbx-bbs | must be different from every other client on the broker |
| Verbosity | High | Low leaves out a node's location, service and start time |
| PublishQoS | 0 | 0, 1 or 2 |
| SubscribeQoS | 1 | 0, 1 or 2 |
| BaseTopic | pbx/bbs | every topic starts with this. To keep the Mystic entities, use `shadowscope/bbs` |
| Discovery | homeassistant | Home Assistant's discovery prefix. Blank turns discovery off |
| DeviceId | pbx-bbs | the Mystic bridge used `shadowscope-bbs` |
| DeviceName | PB-X BBS | the device's name in Home Assistant |
| StatsSeconds | 60 | how often the statistics are counted (10 at least) |

The protocol is MQTT 3.1.1.

## What is published (all retained except the sysop page)

| Topic (after BaseTopic) | Entity | Where it comes from |
|---|---|---|
| server | Server: Online / Offline | Offline is the "last will": the broker sends it if pbxd stops |
| node/N | Node N | pbxd's nodes and ONLINE.PRO: `{"node","user","active","action","location","service","since"}`; user is "Waiting for caller", "Logging in", the caller's handle ("A caller" without one, never the real name) or "Logging off" |
| online | Callers Online | `{"count","callers":[handles]}` |
| last_caller | Last Caller | `{"user","time","node"}` when a caller logs on |
| last_logoff | Last Logoff | the same, when a caller leaves |
| stats/total_calls | Total Calls | TIMELOG.PRO |
| stats/calls_today | Today's Calls | BINLOG.PB |
| stats/downloaded_mb | Total Downloaded | BINLOG.PB (KB downloaded per call) |
| stats/downloads_today, stats/total_downloads | Downloads Today, Total Downloads | "Download-" lines in PROBOARD.LOG |
| stats/uploads_today | Uploads Today | "Upload-" lines (not dupes) |
| stats/messages_today | Messages Written Today | "Msg #.. entered" lines |
| stats/file_areas, stats/total_files | File Areas, Total Files | FILECFG.PRO and each area's FILES.BBS |
| stats/message_bases, stats/total_messages | Message Bases, Total Messages | MESSAGES.PB and each base (Squish .SQI, JAM .JDX, *.MSG, Hudson MSGINFO.BBS) |
| stats/banned_ips | Banned IP Addresses | lines in DENYLIST.TXT |
| stats/emails_today | Emails Today | "queued mail from" lines in MAIL\PBXMAIL.LOG (email callers sent) |
| stats/updated | Stats Updated | when the statistics were last counted |
| sysop_page | Sysop Page | "Sysop paged:" in PROBOARD.LOG: `{"state":"ON","reason","time"}`. Home Assistant sets it back to off after 5 minutes |
| web/status | Web Terminal | online while the WebSocket server is listening |
| web/callers | Web Callers | callers on the WebSocket ports now |
| web/cert_days | Web Certificate Days Left | the TLS certificate pbxd uses |

The PROBOARD.LOG counts only see what ProBoard writes there. A caller's log
level (the user editor) and "Log local calls" decide which lines are written.

pbxd sends discovery and all values again when it connects or reconnects, and
when Home Assistant restarts (`homeassistant/status` = online), once a minute at
most. An "online" that the broker kept from before (retained) is not a restart.

## Subscriptions ([MQTT Sub 1] .. [MQTT Sub 8])

These work like the Mystic bridge's bbsmqttd.py.

| Key | What it does |
|---|---|
| Name | for the log |
| Topic | the topic to watch (`+` and `#` allowed) |
| Action | `flag`, `file` or `run` |
| Json | take this field out of a JSON message (dots for a field inside a field, e.g. `attributes.state`). Blank = the whole message |
| Default | the value when the message is empty |
| File | flag: the file to make or delete. file: the file to write; `{topic}` in it = the last part of the topic, so that one subscription with `+` keeps a file for each. A topic whose last part has anything but letters, digits, `-` and `_` is passed over |
| On | flag: values that make the file (comma list, any case). Default `on,yes,true,1,away,not_home`; any other value deletes it |
| Template | file: the text to write, `{value}` = the value |
| Command | run: the command to run in the system folder, `{value}` = the value. Only letters, digits, spaces and `. _ - @ : /` of the value are used |

Example: Home Assistant turns a sysop-away flag file on and off

    [MQTT Sub 1]
    Name   = Sysop away
    Topic  = shadowscope/bbs/in/sysop_away
    Action = flag
    File   = C:\PB\SEMAPHORE\SYSOP.AWY

Example: everything Home Assistant sends to `mybbs/ha/<name>` in a file of its own, for
the add-on HAVIEW ([ADDONS.md](ADDONS.md#haview---home-assistant-for-callers))

    [MQTT Sub 2]
    Name   = Home Assistant screens
    Topic  = mybbs/ha/+
    Action = file
    File   = C:\PB\DATA\HA\{topic}.JSN

A message can be 64 KB long. A file is written beside the old one and then takes its
place, so nobody reads half a file.

Each action is written to PBXD.LOG; with `{topic}` only the file's name, not what is in it.
