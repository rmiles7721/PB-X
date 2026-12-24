"""Adds BBS-PC (pclink) to the Claude desktop app's list of local servers.
Run it with Claude closed. The old file is kept beside it as .bak-pclink."""
import glob, json, os, shutil, subprocess, sys

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    exe = os.path.join(here, 'pclink.exe')
    files = [sys.argv[1]] if len(sys.argv) > 1 else (
        glob.glob(os.path.join(os.environ.get('LOCALAPPDATA', ''), 'Claude-Data', '*', 'claude_desktop_config.json'))
        or glob.glob(os.path.join(os.environ.get('APPDATA', ''), 'Claude', 'claude_desktop_config.json')))
    if not files: return print("claude_desktop_config.json was not found. Nothing was changed.")
    if not os.path.exists(exe): return print("pclink.exe is not in", here, "- nothing was changed.")
    if os.name == 'nt' and len(sys.argv) < 2:
        t = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq claude.exe'], capture_output=True, text=True).stdout
        if 'claude.exe' in t.lower():
            return print("Claude is still running. Quit it from the tray icon first, then run this again.\nNothing was changed.")
    f = max(files, key=os.path.getmtime)
    raw = open(f, 'rb').read()
    try: cfg = json.loads(raw.decode('utf-8-sig'))
    except ValueError as e: return print(f, "can't be read:", e, "\nNothing was changed.")
    servers = cfg.setdefault('mcpServers', {})
    new = {'command': exe, 'args': ['mcp']}
    if servers.get('bbs-pc') == new: return print("BBS-PC is already in", f)
    servers['bbs-pc'] = new
    bak = f + '.bak-pclink'
    if not os.path.exists(bak): shutil.copy2(f, bak)
    with open(f + '.new', 'w', encoding='utf-8', newline='\n') as o: json.dump(cfg, o, indent=2, ensure_ascii=False)
    os.replace(f + '.new', f)
    print("Added BBS-PC to", f, "\nServers now:", ", ".join(servers), "\nStart Claude again.")
main()
