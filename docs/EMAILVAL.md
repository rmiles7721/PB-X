# E-mail validation (Mystic -V) - menu function 84

`84 [level]`, e.g. `84 25` in the login sequence for callers below level 25:

1. Asks for the caller's e-mail address (prompt 480; their saved address is the default) and checks it looks like one.
   An address at this BBS's own mail domain is refused (832): its code would only come back here.
   Before the question callers read which domain to whitelist, so that the code and later mail don't go to spam (979): it is
   `[Email] Domain`, which all mail of the board comes from. The sign-up and the web site's forms say it too.
2. Mails them a 6-digit code: a private message in the email area (`PBX.INI [Email] MailArea`) from the sysop, with the address in a `TO-ADDR` kludge, which pbxmail sends (the BBS drops `DATA\MAIL\SENDNOW.SEM` so pbxmail sends it straight away). Prompts 474 (sending, `|&1` = address), 475 (sent), 476 (no email system / can't send).
3. Asks for the code (477), three tries. Right: 478, the address is marked validated, and a caller below `[level]` is raised to it. Wrong: 479.
4. A caller whose saved address is already validated gets 481 (and the level, if they're still below it).

Without a `[level]`, `PBX.INI [Email] VerifiedLevel` counts (pbxcfg: Email > Servers and security, "Level after verifying"; 0 = the level stays).

What the caller gets is set in pbxcfg, Validate Template Editor: the template with **Email confirmed: Yes** gives its level, flags (on and off), expiration, time bank and log level. Without such a template only the `[level]` of the menu function counts. A caller who already has that level or a higher one keeps what they have.

The address and its validated state are in the user's record (pbxcfg, user editor: "Verified"; the flag `[Login] VerifiedFlag`, V, is set with it for menus), written at once so pbxmail knows. Until 24 December 2026 they were in `DATA\USERX\<user record + 1>.INI`; a caller's old ones are taken over at the next login.

## Two flags: verified, and social media

| Flag | PBX.INI `[Login]` | Who has it |
|---|---|---|
| V | `VerifiedFlag` | callers whose email address is verified. It comes and goes with "Verified" |
| S | `SocialFlag` | verified callers who said they want access to social media |

Both are access flags, so menu items and message areas can ask for them: a menu item with the flag S is only there for who
has it, and an area with V as its read and write flag is open to everybody with a verified address. The letters can be others
(pbxcfg: PB-X Settings > Login > Verified and social media flags), but they must differ. With two equal letters nobody gets social media.

`AskSocial = Yes` (No at first) asks each caller once, after an explanation (864, 865; Enter is No):

* right after the address is verified;
* callers who were verified before: at their next login, before the first menu. Guests and rlogin callers who go straight to a door aren't asked.

A hang-up at the question is no answer; it comes again. Callers change their mind with menu function 94 `social`
([CALLERSET.md](CALLERSET.md)) or on the web site's account page. For the sysop it is the flag S in pbxcfg's user editor.
Another email address takes both flags away until it is verified too, and then the question comes again.

With `AskSocial = Yes` a caller without the flag can't write for Bluesky (menu function 103, whatever the menu says), and the
board names them in no logon, logoff or badge post there ([BLUESKY.md](BLUESKY.md)). With `No`, nobody needs the flag.

New callers are told at the email question of the sign-up what verifying is good for (863), when `[Email]` has a domain and an
area. The code itself is asked for after the sign-up, with menu function 84.

Internet email needs a verified address: see EMAIL.md, "Who may use Internet email". Prompts 474-479 are Mystic's 547-552.
