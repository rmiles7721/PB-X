# pbxmaint - removing users

`pbxmaint users` removes the users marked deleted (Alt-D in pbxcfg's user
editor). `pbxmaint users -n` only says who would go.

pbxd runs it every night when it is on: pbxcfg, Events, **Nightly: remove
deleted users** (PBX.INI `[Maintenance]`; restart pbxd after a change).

| Key | Meaning | Default |
|---|---|---|
| `Nightly` | pbxd runs it once a day | No |
| `Time` | when | 02:05 |
| `RemoveDeleted` | users marked deleted go | Yes |
| `UnusedDays` | users who didn't call for so many days go too; 0 = off | 0 |
| `UnusedLevel` | ... but only up to this level | 25 |

Always stay: users with **NoKill**, the sysop, guest accounts (for
`UnusedDays`) and who is online at that moment.

The user files are copied to `DATA\USERBAK` first. A removed user's name,
password, settings, signature, drafts and last-read marks are wiped. The record
is free: the next new user gets it, and free records at the end of the files
are cut off, so the files don't grow. The other users **keep their record
number**. Moving them up would mix up the players of every door that knows them
by number.
