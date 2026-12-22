#!/usr/bin/env python3
"""pbxusage - report from PB-X's usage log (DATA\\USAGE.LOG)

  pbxusage.py <USAGE.LOG> [--days N] [--top N]

Shows the most used doors and programs (menu functions 7 and 60), the
most visited menus, the busiest users and calls by hour.  Each line of
the log: date, time, node, user, menu, function, data (tab separated).
"""
import sys, collections, datetime, argparse

NAMES = {1: 'goto menu', 2: 'gosub menu', 4: 'goto menu (clear)', 5: 'show file',
         7: 'run program', 23: 'read messages', 27: 'write message', 31: 'list files',
         32: 'download', 33: 'upload', 60: 'run PEX', 77: 'telnet out', 78: 'rlogin out'}

def door_name(func, data):
    words = data.split()
    if not words:
        return '?'
    w = words[0]
    if func == 7 and w.startswith('*') and len(words) > 1:     # *Q, *J ... options before the program
        w = words[1]
    w = w.replace('\\', '/').rstrip('/').split('/')[-1]
    return w.upper()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('log')
    ap.add_argument('--days', type=int, default=0, help='only the last N days')
    ap.add_argument('--top', type=int, default=15)
    a = ap.parse_args()

    since = None
    if a.days:
        since = (datetime.date.today() - datetime.timedelta(days=a.days)).isoformat()

    doors, menus, funcs, users, hours = (collections.Counter() for _ in range(5))
    n = 0
    with open(a.log, encoding='cp437', errors='replace') as f:
        for line in f:
            p = line.rstrip('\n').split('\t')
            if len(p) < 7:
                continue
            date, time, node, user, menu, func, data = p[:7]
            if since and date < since:
                continue
            try:
                func = int(func)
            except ValueError:
                continue
            n += 1
            funcs[func] += 1
            users[user] += 1
            hours[time[:2]] += 1
            if func in (7, 60, 77, 78):
                doors[(NAMES.get(func, func), door_name(func, data) if func in (7, 60) else data.split()[0] if data.split() else '?')] += 1
            if func in (1, 2, 4):
                menus[data.split()[0].upper() if data.split() else '?'] += 1

    print(f'{n} menu choices' + (f' in the last {a.days} days' if a.days else ''))
    def table(title, counter, fmt):
        print(f'\n{title}')
        for k, v in counter.most_common(a.top):
            print(f'  {v:7}  {fmt(k)}')
    table('Doors and programs', doors, lambda k: f'{k[1]}  ({k[0]})')
    table('Menus opened', menus, str)
    table('Menu functions', funcs, lambda k: f'{k:3} {NAMES.get(k, "")}')
    table('Users', users, str)
    print('\nBy hour')
    top = max(hours.values()) if hours else 1
    for h in range(24):
        c = hours.get(f'{h:02d}', 0)
        print(f'  {h:02d}  {c:6}  ' + '#' * (c * 50 // top))

if __name__ == '__main__':
    main()
