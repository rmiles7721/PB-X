# Who may connect: IP and country allow/deny lists

pbxd checks every caller before it hands them a node.  It uses the same
files as Mystic, so the copies in a Mystic `DATA` folder work unchanged.
Put them in PB-X's `DATA` folder (or the system folder when there is no
`DATA` folder).  The lists are read again for each call, so edits take
effect without restarting pbxd.

| File | What it holds |
|------|---------------|
| `ALLOWLIST.TXT` | addresses that are never blocked |
| `DENYLIST.TXT`  | addresses that are always blocked |
| `IPLOCATION.BIN` | IP2Location LITE DB1 country database, "IPV6 BIN" format (free from lite.ip2location.com; Mystic uses the same file) |
| `IPLOCATION.TXT` | one line per country, `A  US  United States`; change `A` to `B` to block that country |

List lines: one address per line, `;` starts a comment.  An address can be
exact (`192.0.2.27`, `2001:db8::5`), a CIDR range (`10.0.0.0/8`,
`2001:db8::/32`) or a wildcard (`192.168.1.*`, `014f:*`).

PBX.INI `[Access]` (pbxcfg Shift-F4):

| Key | |
|-----|-|
| `CountryBlock`   | `Yes` (default when IPLOCATION.BIN is there) or `No` |
| `AllowCountries` | e.g. `US CA GB`: only callers from these countries get in.  Empty = all countries not marked `B` |
| `FloodCalls`, `FloodSeconds` | ban an address that calls more than FloodCalls times in FloodSeconds seconds: it is added to DENYLIST.TXT with a dated comment.  FloodCalls = 0 (the default) turns this off; the allow list is never banned.  An IPv6 caller counts and is banned by the first half of the address, `2001:db8:1:2::/64` ([NETWORK.md](NETWORK.md)) |
| `BlockedMessage` | a line sent to a blocked caller before hanging up (empty = hang up silently) |

The order is: allow list (let in), deny list (block), then countries.  An
address the database doesn't place (a LAN address, say) is let in.
Blocked calls go in PBXD.LOG with the reason; let-in calls show the
country next to the address in the log and the node monitor.

`pbxipcheck <folder> <address> ...` shows what pbxd would do with an
address, using the files in that folder.
