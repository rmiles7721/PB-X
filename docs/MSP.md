# Messages between boards (MSP)

Someone on one board writes to someone who is on another board right now, as
Synchronet's instant messages do: Message Send Protocol 2 (RFC 1312, port 18)
and Active Users (RFC 866, port 11), both TCP and UDP, over IPv4 and IPv6.

pbxcfg, PB-X Settings, Networks, Instant messages (PBX.INI):

    [MSP]
    Enabled = Yes
    AnyHost = No                         Yes = callers may type user@host
    Port = 18
    ActiveUsersPort = 11
    BBS = Vertrauen;vert.synchro.net     one line a board: name;host[:port]

Callers use menu function 93 (data = a host, or empty for the list).  A message
that comes in is shown at the caller's next menu, like a node message (prompt
MSP_RECEIVED).  The active users list has handles, and a
message goes to a handle or a node number. A caller without a handle is "A caller"
there and can only be written to by node. Invisible callers aren't listed and can't be written to.  One
address can send 6 messages a minute.  The board name a message gives can be
made up; the address behind it can't.
