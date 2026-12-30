# E-mail validation (Mystic -V) - menu function 84

`84 [level]`, e.g. `84 25` in the login sequence for callers below level 25:

1. Asks for the caller's e-mail address (prompt 480; their saved address is the default) and checks it looks like one.
   An address at this BBS's own mail domain is refused (832): its code would only come back here.
2. Mails them a 6-digit code: a private message in the email area (`PBX.INI [Email] MailArea`) from the sysop, with the address in a `TO-ADDR` kludge, which pbxmail sends (the BBS drops `DATA\MAIL\SENDNOW.SEM` so pbxmail sends it straight away). Prompts 474 (sending, `|&1` = address), 475 (sent), 476 (no email system / can't send).
3. Asks for the code (477), three tries. Right: 478, the address is marked validated, and a caller below `[level]` is raised to it. Wrong: 479.
4. A caller whose saved address is already validated gets 481 (and the level, if they're still below it).

Without a `[level]`, `PBX.INI [Email] VerifiedLevel` counts (pbxcfg: Email > Servers and security, "Level after verifying"; 0 = the level stays).

What the caller gets is set in pbxcfg, Validate Template Editor: the template with **Email confirmed: Yes** gives its level, flags (on and off), expiration, time bank and log level. Without such a template only the `[level]` of the menu function counts. A caller who already has that level or a higher one keeps what they have.

The address and its validated state are in the user's record (pbxcfg, user editor: "Verified"; the flag `[Login] VerifiedFlag`, V, is set with it for menus), written at once so pbxmail knows. Until 24 December 2026 they were in `DATA\USERX\<user record + 1>.INI`; a caller's old ones are taken over at the next login.

Internet email needs a verified address: see EMAIL.md, "Who may use Internet email". Prompts 474-479 are Mystic's 547-552.
