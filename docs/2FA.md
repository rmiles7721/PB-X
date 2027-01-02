# Two-factor login (built in)

Authenticator-app codes (TOTP, RFC 6238: 6 digits, 30 seconds), as Google Authenticator, Authy, Microsoft Authenticator and the like make them.

| PBX.INI [Login] | |
|-|-|
| `TwoFactor = Off` | (default) nobody is asked |
| `TwoFactor = Optional` | callers turn it on themselves with menu function 85 |
| `TwoFactor = Required` | callers at `TwoFactorLevel` and up must set it up at their next login (hung up if they don't) |

pbxcfg: PB-X Settings > Two-factor login.

- **Menu function 85**: set up (prompt 484 with the key, then a QR code, then a code to confirm, 486; prompt 988 without a QR code for callers without ANSI and on screens it doesn't fit on, such as 40 columns) or turn off (489, needs a current code; not when it's required, 488). With `Off`: 487.
- **At login**, after the password: prompt 482, three tries (483 each wrong one), then the caller is hung up and it's logged. Not asked for rlogin (BBS links, door servers) or at the local console.
- The key is in `DATA\USERX\<user record + 1>.INI` (`TwoFactorKey`); a sysop can remove that line to reset a caller who lost their phone.
- QR codes: Nayuki's QR Code generator (src/ext/qrcodegen, MIT).
- Keys of a Mystic board's callers come over with `pbximport` ([IMPORT.md](IMPORT.md)).
