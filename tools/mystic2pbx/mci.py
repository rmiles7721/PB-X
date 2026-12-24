"""Mystic pipe/MCI code -> ProBoard 2.30 .A?? control code conversion."""
import re

ESC = '\x1b'
DOS2ANSI = [0, 4, 2, 6, 1, 5, 3, 7]
F = '\x06'   # ^F  user info codes
K = '\x0b'   # ^K  system info codes

# Mystic MCI -> ProBoard ^F/^K code letter (used in display files)
FILE_CODES = {
    'UN': F+'A', 'UC': F+'B', 'UD': F+'D', 'UP': F+'E', 'MP': F+'M',
    'SL': F+'O', 'CS': F+'P', 'FU': F+'Q', 'FK': F+'R', 'DL': F+'S', 'DK': F+'T',
    'US': F+'V', 'UH': F+'1', 'BI': F+'5', 'XD': F+'7', 'FO': F+':',
    'UA': F+'$', 'UG': F+'`', 'FB': K+'Z', 'FG': F+'(', 'MB': K+'Y', 'MG': F+')',
    'TC': K+'A', 'TI': K+'I', 'DA': K+'J', 'TO': K+'K', 'TL': K+'O', 'VR': K+'P',
    'ND': K+'W', 'MT': K+'0', 'LO': F+'G',
}
# Mystic MCI -> ProBoard text macro (used in menu prompts / menu text lines)
MACROS = {
    'UN': 'NAME', 'UH': 'HANDLE', 'UC': 'CITY', 'UP': 'VOICEPHONE', 'UD': 'DATAPHONE',
    'SL': 'LEVEL', 'TL': 'TMLEFT', 'TO': 'TMONLINE', 'DA': 'DATE', 'TI': 'TIME',
    'ND': 'NODE', 'MB': 'CURMSGAREA', 'MG': 'CURMSGGROUP', 'FB': 'CURFILEAREA',
    'FG': 'CURFILEGROUP', 'TC': 'TOTALCALLS', 'VR': 'VERSION', 'LO': 'LASTDATE',
    'MT': 'NUMMSG', 'SN': 'SYSOPNAME',
}
APPROX = {'LO', 'TL'}   # mapped, but meaning differs slightly
# formatting codes
SIMPLE = {'CL': '\x0c', 'CR': '\r\n', 'PA': '\x01', 'PN': '\x01', 'PO': '\x05',
          'AO': '\x02', 'BE': '\x07', 'DE': '\x17', 'XX': '', 'BS': '\x08 \x08'}
DROP_ARG2 = {'RP', 'DI', 'IN', 'IS'}          # codes followed by ## we just drop
TEMPLATE_RE = re.compile(r'\|[!&]\d')           # Mystic template-only codes


class Color:
    def __init__(s): s.fg, s.bg, s.bold, s.blink = 7, 0, False, False

    def sgr(s, params):
        ps = [int(p) if p.isdigit() else 0 for p in (params.split(';') if params else ['0'])]
        for p in ps:
            if p == 0: s.fg, s.bg, s.bold, s.blink = 7, 0, False, False
            elif p == 1: s.bold = True
            elif p == 5: s.blink = True
            elif p == 22: s.bold = False
            elif p == 25: s.blink = False
            elif 30 <= p <= 37: s.fg = p - 30
            elif p == 39: s.fg = 7
            elif 40 <= p <= 47: s.bg = p - 40
            elif p == 49: s.bg = 0

    def set_pipe(s, n):
        """Return ANSI sequence for Mystic |nn and update state."""
        fg, bg, bold, blink = s.fg, s.bg, s.bold, s.blink
        if n < 16:
            fg, bold = DOS2ANSI[n & 7], n >= 8
        elif n < 24:
            bg, blink = DOS2ANSI[n - 16], False
        else:
            bg, blink = DOS2ANSI[(n - 24) & 7], True
        parts = []
        if (s.bold and not bold) or (s.blink and not blink):
            parts.append('0'); s.fg, s.bg, s.bold, s.blink = 7, 0, False, False
        if bold and not s.bold: parts.append('1')
        if blink and not s.blink: parts.append('5')
        if fg != s.fg or (parts and parts[0] == '0'): parts.append(str(30 + fg))
        if bg != s.bg or (parts and parts[0] == '0' and bg): parts.append(str(40 + bg))
        s.fg, s.bg, s.bold, s.blink = fg, bg, bold, blink
        return (ESC + '[' + ';'.join(parts) + 'm') if parts else ''


TOKEN = re.compile(
    r'(\x1b\[[0-9;?]*[ ]?[@-~])'                    # existing ANSI sequence
    r'|\|(\d\d)'                                    # pipe colour
    r'|\|\[([XYABCD])(\d\d)'                         # cursor
    r'|\|\$([LRC])(\d\d)'                            # pad next code
    r'|\|\$([lrcXD])(\d\d)(.)'                       # pad w/ char / dup char
    r'|\|DF([^|\r\n]*)(?:\||$)'                                # inline display file
    r'|\|([&!#]\d)'                                  # prompt/template info codes
    r'|\|([A-Z0-9][A-Z0-9])', re.S)                  # MCI


def convert(text, mode, cfg, warn, include=None):
    """mode: 'ans' (display file), 'asc' (ascii display file), 'prompt' (menu prompt/text)."""
    out = []; col = Color(); pad = None; i = 0
    plain = mode == 'asc'
    pending_x = None
    while True:
        m = TOKEN.search(text, i)
        if not m:
            out.append(text[i:]); break
        out.append(text[i:m.start()]); i = m.end()
        g = m.groups()
        if g[0]:                                   # raw ANSI
            seq = g[0]
            if seq.endswith('m'): col.sgr(seq[2:-1])
            if not plain: out.append(seq)
            continue
        if g[1]:                                   # |nn
            n = int(g[1])
            if n > 31: out.append(m.group(0)); continue
            if not plain: out.append(col.set_pipe(n))
            continue
        if g[2]:                                   # |[X## etc
            d, n = g[2], int(g[3])
            if plain:
                if d == 'X': out.append(' ')
                warn('cursor positioning dropped in ASCII file'); continue
            if d == 'X': out.append(f'{ESC}[{n}G')
            elif d == 'Y':
                # combine "|[Y##|[X##" or "|[X##|[Y##" into one CUP
                nxt = re.match(r'\|\[X(\d\d)', text[i:])
                while out and out[-1] == '': out.pop()
                prev = out[-1] if out else ''
                pm = re.fullmatch(r'\x1b\[(\d+)G', prev)
                if nxt:
                    out.append(f'{ESC}[{n};{int(nxt.group(1))}H'); i += nxt.end()
                elif pm:
                    out[-1] = f'{ESC}[{n};{pm.group(1)}H'
                else:
                    out.append(f'{ESC}[{n}d')
            else: out.append(f'{ESC}[{n}{d}')
            continue
        if g[4]:                                   # $L$R$C ##
            pad = (g[4], int(g[5])); continue
        if g[6]:                                   # $D##C etc
            c, n, ch = g[6], int(g[7]), g[8]
            if c == 'D': out.append(ch * n)
            else:
                warn(f'|${c} padding with character not supported; dropped');
            continue
        if g[9] is not None:                       # |DFfile|
            if include:
                out.append(include(g[9], mode, warn))
            else:
                warn(f'|DF{g[9]}| (inline display file) dropped');
            continue
        if g[10]:
            warn(f'|{g[10]} (Mystic prompt/template info code) has no ProBoard equivalent; removed'); continue
        code = g[11]
        if code in SIMPLE:
            v = SIMPLE[code]
            if mode == 'prompt' and code in ('CL',): v = ESC + '[2J' + ESC + '[H'
            if mode == 'prompt' and code in ('PA', 'PN', 'PO', 'AO', 'DE'):
                warn(f'|{code} not available in menu prompts; dropped'); v = ''
            elif code == 'PA' and cfg.get('pause_pex'):
                v = '\x00PZ\x00'                       # marker: converter turns it into the PAUSE.PEX menu item
            elif code == 'PA':                     # visible pause prompt (theme's), then ^A = wait for Enter
                v = cfg.get('pause_asc' if mode == 'asc' else 'pause', '') + '\x01'
            out.append(v); pad = None; continue
        if code == 'DI' and cfg.get('pbx') and mode != 'prompt' and re.match(r'\d\d', text[i:i+2]):
            out.append('|DI' + text[i:i+2]); i += 2; pad = None; continue   # PB-X shows files at that speed
        if cfg.get('pbx') and mode != 'asc':       # PB-X knows the font and iCE colour codes itself
            if code == 'SF' and re.match(r'\d\d', text[i:i+2]):
                out.append('|SF' + text[i:i+2]); i += 2; pad = None; continue
            if code in ('TF', 'LF', 'CD', 'LC', 'CY', 'CN'): out.append('|' + code); pad = None; continue
        if code in DROP_ARG2:
            i += 2 if re.match(r'\d\d', text[i:i+2]) else 0; continue
        if code == 'BN': out.append(_pad(cfg['bbs_name'], pad)); pad = None; continue
        if code == 'SN' and mode != 'prompt': out.append(_pad(cfg['sysop_name'], pad)); pad = None; continue
        if code == 'OS': out.append(_pad('Windows', pad)); pad = None; continue
        if mode == 'prompt':
            if code in MACROS:
                w = ''
                if pad: w = ':' + str(pad[1] if pad[0] == 'R' else -pad[1])
                out.append(f'@<{MACROS[code]}{w}>@'); pad = None
                if code in APPROX: warn(f'|{code} mapped to closest ProBoard value @<{MACROS[code]}>@')
                continue
        else:
            if code in FILE_CODES:
                pc = FILE_CODES[code]
                if pad and pad[1] >= 2:
                    fill = {'R': '@', 'L': '#', 'C': '%'}[pad[0]]
                    out.append(pc[0] + fill * (pad[1] - 2) + pc[1])
                else:
                    out.append(pc)
                pad = None
                if code in APPROX: warn(f'|{code} mapped to closest ProBoard code')
                continue
        if re.fullmatch(r'[A-Z]{2}', code) or code[0] in '!&' or re.fullmatch(r'[A-Z]\d', code):
            warn(f'|{code} has no ProBoard equivalent; removed'); pad = None
            continue
        out.append(m.group(0))
    r = ''.join(out)
    # drop codes DOS ANSI / ProBoard can't show (SyncTERM font select, 24-bit colour, private modes); CHA -> column move
    # (PB-X passes font selection, ESC [ slot ; font SP D, on to the caller: kept)
    if cfg.get('pbx') and mode != 'asc':
        r = re.sub(r'\x1b\[(?![0-9;]* D)[0-9;]*[\x20-\x2f]+[\x40-\x7e]|\x1b\[[0-9;]*t|\x1b\[\?(?!33[hl])[0-9;]*[hl]', '', r)
    else: r = re.sub(r'\x1b\[[0-9;]*[\x20-\x2f]+[\x40-\x7e]|\x1b\[[0-9;]*t|\x1b\[\?[0-9;]*[hl]', '', r)
    r = re.sub(r'\x1b\[([0-9]*)G', lambda m: '\x1b[255D' + ('\x1b[%dC' % (int(m.group(1) or 1) - 1) if int(m.group(1) or 1) > 1 else ''), r)
    return r


def _pad(v, pad):
    if not pad: return v
    k, n = pad
    return v.ljust(n) if k == 'R' else v.rjust(n) if k == 'L' else v.center(n)


def visible_len(s):
    s = re.sub(r'\x1b\[[0-9;?]*[ ]?[@-~]', '', s)
    s = re.sub(r'\|\d\d|\|\[[XYABCD]\d\d|\|\$[LRC]\d\d|\|[A-Z]{2}', '', s)
    return len(s)
