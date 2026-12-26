# IPv4 and IPv6, and the monitor's Network page

Every server of PB-X answers on IPv4 and IPv6 at the same time, on the same port:
telnet, telnet over TLS, rlogin, SSH, PETSCII, the web server and its terminal, FTP,
mail (SMTP, POP3, IMAP), BinkP and messages between boards.  There is nothing to switch
on.  Calls out (mail, news, RSS, BinkP, QWK, MRC, telnet and rlogin to other boards)
use whichever of the two the other side has.  When a name has both and one doesn't
answer, the next is tried after 4 seconds.

Where a host and port are typed together, an IPv6 address goes in brackets:
`[2001:db8::5]:2323`.  Without a port the brackets may be left out.

DOS doors and older DOOR32 doors that only know IPv4 work for IPv6 callers too: they
get a connection inside this computer.

## What an IPv6 caller counts as

A home with IPv6 has 2^64 addresses and its computers change theirs.  So limits and
bans (flood ban, web limits and bans, FTP connections, messages between boards) count
the first half of the address, and a ban in DENYLIST.TXT looks like
`2001:db8:1:2::/64`.  Addresses of the network at home (fe80::, fc00::/7) count one by
one.  Put your own /64 in ALLOWLIST.TXT, so a mistake at home can't ban the house.

`[RLogin] TrustedHosts` takes the same forms: `192.168.1.*`, `192.168.1.0/24`,
`2001:db8:1:2::/64`.

## Before callers can come in over IPv6

1. The internet provider and the router give the computer an IPv6 address (the Network
   page shows it).
2. The router's IPv6 firewall lets the ports in to that computer.  IPv6 has no port
   forwarding: the computer's own address is what the world calls.
3. The Windows firewall lets the PB-X programs in.
4. An AAAA record with that address, next to the A record.  Use the address that isn't
   marked "temporary".

## The Network page

In pbxd's monitor: N, or Tab (nodes, log, network).  It shows

- the WAN addresses: what the internet sees, IPv4 and IPv6.  A computer behind a router
  doesn't know its WAN address, so pbxd asks a web page that answers with the address
  that called it.  U asks again now.  A new address also goes in the log.
- the internal addresses of each network adapter that is connected.

pbxcfg, PB-X Settings, Networks, WAN addresses (PBX.INI):

    [Network]
    WanMinutes = 30                          how often; 0 = never
    WanIPv4 = https://api.ipify.org          a page reached over IPv4 only
    WanIPv6 = https://api6.ipify.org         a page reached over IPv6 only

A change works without a restart.  PCLINK, the file and command link between two
computers at home, is IPv4 only.
