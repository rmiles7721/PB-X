"""Mystic BBS 1.12 A4x .mnu (text) reader."""
CRLF = '\r\n'
def read_mnu(p):
    L = open(p, 'rb').read().decode('cp437').split(CRLF)
    if L and L[-1] == '': L = L[:-1]
    H = L[:14]
    h = dict(title=H[0], access=H[1], password=H[2], flags=H[3].ljust(20, '0'), f4=H[4],
             header=H[5], f7=H[6], prompt=H[7], dispfile=H[8], raw=H)
    items = []; i = 14
    while i < len(L):
        n = int(L[i + 22] or 0); ln = 23 + 6 * n; it = L[i:i + ln]; i += ln
        cmds = [dict(code=it[23 + 6 * j], access=it[24 + 6 * j], data=it[25 + 6 * j], raw=it[23+6*j:29+6*j]) for j in range(n)]
        items.append(dict(text=it[0], hotkey=it[3], access=it[4], flags=it[5].ljust(20, '0'), cmds=cmds, raw=it))
    return h, items
