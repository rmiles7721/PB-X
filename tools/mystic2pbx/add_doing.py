#!/usr/bin/env python3
"""Add "what the user is doing" (DOES.PEX) and NODES.PEX to ProBoard menus.

  - every menu (except GLOBAL) gets an auto-exec  DOES <activity>  item first;
    the activity is the menu's Mystic "node activity" text
  - items that run NEWS / ONELINER / RUMORS ADD / last callers / doors get a
    DOES item with the same hotkey just before them
  - function 50 (who's online) becomes  NODES  (function 60)

Safe to run more than once: menus that already have DOES items are skipped.

    add_doing.py MENUS-dir [MENUS-dir ...]
"""
import os, struct, sys, glob

ITEM = 514

ACTIVITY = {   # from the Mystic menus' "node activity" field; blanks filled in
    'ACCOUNT': 'Account Settings', 'ADULT': 'Playing with themselves', 'ART': 'Checking out the Art menu',
    'AUTOSIG': 'Editing auto-signature', 'BBSLIST': 'Browsing BBS List', 'BOARD': 'Board Games Menu',
    'CARDS': 'Card Games Menu', 'CASINO': 'Casino Games Menu', 'CHAT': 'Chat Menu', 'DICE': 'Playing Dice...',
    'DOORS': 'Door Games Menu', 'EMAIL': 'Email Menu', 'FANTASY': 'Fantasy Games Menu', 'FILE': 'File Menu',
    'FILES': 'File Menu', 'FLIST': 'Listing files', 'FNEWSCAN': 'Scanning for new files',
    'FQUEUE': 'Download queue', 'GOODBYE': 'Logging Off', 'LOGOFF': 'Logging Off', 'IBBS': 'Door Games Menu',
    'LITPACKS': 'Reading the News', 'MAIN': 'Main Menu', 'MATRIX': 'Logging In', 'MESSAGE': 'Message Menu',
    'MISCGAME': 'Misc Games Menu', 'MNEWSCAN': 'Scanning new messages', 'MSEARCH': 'Searching messages',
    'MSGSET': 'Message settings', 'NEWINFO': 'New user setup', 'NEWS': 'Reading the News',
    'NOGAME': 'Non-Game Doors Menu', 'ODOORS': 'Door Games Menus', 'OTHER': 'Testing New Stuff',
    'PCDOS': 'PC DOS Games Menu', 'PERSONAL': 'Reading personal mail', 'PORTS': 'Ported Door Games Menu',
    'PUZZLES': 'Puzzles Menu', 'QWK': 'QWK mail', 'QWKNETWO': 'QWK networking',
    'RPG': 'RPG/Adventure Games Menu', 'SCIFI': 'Scifi Games Menu', 'SCORES': 'Viewing Game Scores',
    'SETTINGS': 'Changing Settings', 'SETUP': 'Changing Settings', 'SPACE': 'Space Games Menu',
    'SPORTS': 'Sport Games Menu', 'STRATEGY': 'Strategy Games Menu', 'SYSOP': 'Changing System Settings',
    'TELNET': 'Visiting Other Places', 'TESTDOOR': 'Testing doors', 'THEME': 'Choosing a theme',
    'TIMEBANK': 'Visiting the Time Bank', 'TOP': 'Logging In', 'TOPS': 'Viewing top lists',
    'TRIVIA': 'Trivia Games Menu', 'UTIL': 'Using utilities', 'VOTE': 'Voting on important stuff',
    'WAR': 'War Games Menu', 'WORDS': 'Word Games Menu',
}

PEX_ACTIVITY = [            # (data prefix of a function 60 item, activity)
    ('NEWS EDIT', 'Editing the news'), ('NEWS', 'Reading the news'), ('ONELINER', 'Reading the oneliners'),
    ('RUMORS ADD', 'Adding a rumor'), ('QOTD', 'Quote of the day'),
]


def items_of(path):
    d = open(path, 'rb').read()
    return d[:315], [bytearray(d[i:i + ITEM]) for i in range(315, len(d), ITEM)]


def func(it): return struct.unpack('<H', it[326:328])[0]
def data(it): return it[164:324].split(b'\0')[0].decode('cp437', 'replace')


def make(like, hotkey, fn, dat):
    it = bytearray(like)
    it[4:164] = b';'.ljust(160, b'\0')
    it[164:324] = dat.encode('cp437')[:159].ljust(160, b'\0')
    it[325] = hotkey
    it[326:328] = struct.pack('<H', fn)
    return it


def patch(path):
    stem = os.path.splitext(os.path.basename(path))[0].upper()
    if stem == 'GLOBAL': return 'skipped (GLOBAL)'
    hdr, items = items_of(path)
    if not items: return 'no items'
    if any(func(i) == 60 and data(i).upper().startswith('DOES ') for i in items): return 'already done'
    act = ACTIVITY.get(stem, stem.title() + ' menu')
    doorish = any(w in act for w in ('Game', 'Door', 'Dice', 'themselves', 'Other Places'))
    out = []
    # access: like an existing auto-exec item, else the first item anyone can use
    src = (next((i for i in items if i[325] == 1), None) or
           next((i for i in items if struct.unpack('<H', i[344:346])[0] == 0), items[0]))
    auto = make(src, 1, 60, 'DOES ' + act)
    auto[348:356] = b'\0' * 8      # no flag conditions (flags / not flags) copied from that item
    auto[464] = 0                  # nor PB-X's ok=yes/no (extra[0])
    out.append(auto)
    n_item = n_who = 0
    for it in items:
        f, d, key = func(it), data(it), it[325]
        if key != 1:
            a = None
            if f == 60:
                a = next((t for p, t in PEX_ACTIVITY if d.upper().startswith(p)), None)
            elif f == 51:
                a = 'Viewing last callers'
            elif f == 7 and doorish:
                a = 'Playing a door game'
            if a:
                out.append(make(it, key, 60, 'DOES ' + a)); n_item += 1
        if f == 50:
            it = bytearray(it); it[326:328] = struct.pack('<H', 60)
            it[164:324] = b'NODES'.ljust(160, b'\0'); n_who += 1
        out.append(it)
    open(path, 'wb').write(hdr + b''.join(bytes(i) for i in out))
    return f'"{act}", {n_item} item activities, {n_who} who\'s-online -> NODES'


if __name__ == '__main__':
    for d in sys.argv[1:]:
        for p in sorted(glob.glob(os.path.join(d, '*.PBM'))):
            print(f'{p}: {patch(p)}')
