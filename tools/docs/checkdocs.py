#!/usr/bin/env python3
"""Checks the reference pages in docs/ against the source, both ways: what the
source has and the page doesn't, and what the page has and the source doesn't.

    python tools/docs/checkdocs.py        prints what is wrong; exit code 1

Run it after adding a display code, a menu function, a screen or a setting.
"""
import glob
import os
import re
import sys

import promptlist

ROOT = promptlist.ROOT
bad = []


def src(*names):
    return "\n".join(open(p, encoding="latin-1").read()
                     for n in names for p in sorted(glob.glob(os.path.join(ROOT, *n.split("/")))))


def page(name):
    return open(os.path.join(ROOT, "docs", name), encoding="utf-8").read().replace("\\|", "|")


def spans(text):
    """what is between ` signs"""
    return [m[2].strip() for m in re.finditer(r"(`+)(?!`)(.*?)(?<!`)\1(?!`)", text)]


def compare(what, source, doc, ignore=()):
    source, doc = set(source) - set(ignore), set(doc) - set(ignore)
    print("%-34s %4d in the source, %4d in the page" % (what, len(source), len(doc)))
    for x in sorted(source - doc):
        bad.append("%s: %s isn't in the page" % (what, x))
    for x in sorted(doc - source):
        bad.append("%s: %s is in the page, not in the source" % (what, x))


def part(text, start, end=None):
    text = text[text.index(start):]
    return text[:text.index(end, len(start))] if end else text


def pairs(text):
    out = {a + b for a, b in re.findall(r"case '(\\?.)'\s*\*\s*256\s*\+\s*'(\\?.)'", text)}
    out |= {a + b for a, b in re.findall(r"\ba == '(\\?.)' && b == '(\\?.)'", text)}
    for a, bs in re.findall(r"\ba == '(.)' && \(((?:b == '.'(?: \|\| )?)+)\)", text):
        out |= {a + b for b in re.findall(r"'(.)'", bs)}
    return out


def display_codes():
    code = src("src/bbs/pbx_codes.cpp")
    doc = page("DISPLAY-CODES.md")
    pipes = part(doc, "## Pipe codes", "## ProBoard and RemoteAccess")
    ren = part(doc, "## Renegade codes", "## Macros")

    # Renegade: the switch inside the % part
    cut = code.index("case 'A'*256+'B'", code.index("static const byte rg[10]"))
    end = code.index("if(c != '|') return 0;", cut)
    want = pairs(code[cut:end])
    have = set(re.findall(r"%([A-Z][A-Z0-9#])", " ".join(spans(ren))))
    for a, b in re.findall(r"`%([A-Z]\d)`-`%[A-Z](\d)`", ren):
        have |= {a[0] + str(n) for n in range(int(a[1]), int(b) + 1)}
    compare("Renegade %XX", want, have)

    # pipe codes: the values, then the actions (everything after the % part)
    values = pairs(part(code, "mysticValue(int a, int b", "\n}"))
    want = {v for v in values if v[0].isalpha()} | {v for v in pairs(code[end:]) | {"DI"} if re.match(r"[A-Z][A-Z0-9#]$", v)}
    have = set()
    for s in spans(pipes):
        for m in re.finditer(r"\|([A-Z][A-Z0-9#])", s):
            have.add(m[1])
    compare("pipe codes |XX", {w for w in want if not re.match(r"T\d", w)},
            {h for h in have if not re.match(r"T\d|P1", h)})

    # ^F and ^K in sendfile()
    io = src("src/bbs/io.cpp")
    send = part(io, "if(fflag)", "fflag=kflag=fieldwidth=0;")
    for key, a, b in (("F", "if(fflag)", "if(kflag)"), ("K", "if(kflag)", None)):
        t = part(send, a, b)
        want = {c[-1] for c in re.findall(r"case '(\\?.)'", t)}
        have = set(re.findall(r"`\^" + key + r"(.)", part(doc, "### ^%s:" % key, "### ^K:" if key == "F" else "### Single")))
        compare("^" + key, want, have, {"#", "%"})          # ^F# and ^F% are named as missing

    # @<NAME>@
    var = part(src("src/bbs/strvars.cpp"), "varnames[]", "};")
    want = set(re.findall(r'\*/\s*"([^"]+)"', var))
    have = set(re.findall(r"@<([^>:%]+)>@", part(doc, "## Macros", "## Codes in language")))
    have |= {"#%d" % n for n in range(1, 8)} | {"#B%d" % n for n in range(1, 8)}
    compare("macros @<NAME>@", want, have, {"NAME"})

    # Synchronet
    at = src("src/bbs/pbx_js_atcode.cpp")
    want = {w for w in re.findall(r'\bc(?:ode)? == "([^"]+)"', at)}
    want |= {w for w in re.findall(r'\bc\.(?:compare|rfind)\([^"]*"([A-Z_]+):', at)}
    have = {h.split(":")[0] for h in re.findall(r"`@([A-Z][A-Z0-9_#]*(?::[xyn,]+)?)@`", part(doc, "## Synchronet codes", "## Codes that belong"))}
    compare("Synchronet @-codes", want, have)


def menu():
    doc = page("MENU-COMMANDS.md")
    names = part(src("src/procfg/editmenu.cpp"), "menufunctions[]", "};")
    want = set(re.findall(r'"\s*(\d+) - ', names))
    have = set(re.findall(r"(?m)^\| (\d+) \|", part(doc, "## By number", "## By what")))
    compare("menu functions", want, have)
    used = set(re.findall(r"\d+", " ".join(re.findall(r"(?m)^\| [^|]+ \| ([\d ]+) \|$", part(doc, "## By what", "## Going")))))
    compare("menu functions by purpose", want - {"0", "55"}, used - {"0"})

    # a function that reads its data has something in the Data column
    bbs = src("src/bbs/*.cpp")
    table = part(src("src/bbs/menu.cpp"), "(*menufunctions[])", "};")
    for f, n in re.findall(r"(\w+)\s*,?\s*// function (\d+)", table):
        reads = re.search(r"(?m)^(?:void\s+)?%s\(\s*(?:const )?char\s*\*\s*data\s*\)\s*\{" % f, bbs)
        row = re.search(r"(?m)^\| %s \|.*\|(.*)\|$" % n, doc)
        if reads and row and not row[1].strip() and n not in ("8", "10", "26", "29", "64", "70"):   # these don't use it
            bad.append("menu function %s (%s) takes data; the page says nothing" % (n, f))

    shell = part(src("src/bbs/shell.cpp"), "switch(toupper(*data))", "if(log) LOG")
    want = {c[-1] for c in re.findall(r"case '(\\?.)'", shell)}
    have = {s[1] for s in spans(part(doc, "## Codes in a door", "**Drop files.**")) if re.match(r"\*.$", s)}
    compare("door codes *X", want, have)

    mc = part(src("src/bbs/pbx_msgc.cpp"), "void pbx_msgcenter(", "\n}")
    want = set(re.findall(r'mode == "(\w+)"', mc))
    have = {s.split()[0] for l in part(doc, "## Message centre: 82", "## A caller").splitlines() if l.startswith("|")
            for s in spans(l.split("|")[1])}
    compare("message centre words", want, have)

    keys = src("src/pb2/pbx_textfiles.cpp")
    want = set(re.findall(r'ieq\(k, "(\w+)"\)', part(keys, "static bool set_access", "\n}")))
    have = {s.split("=")[0] for s in spans(part(doc, "### Who sees")) if "=" in s and re.match(r"[a-z]+=", s)}
    compare("menu item settings", want | {"attr", "password", "extra", "ok", "timer", "timertype", "cols"}, have)


def questionnaire():
    want = set(re.findall(r'"([A-Z]+)"', part(src("src/bbs/question.cpp"), "commands[]", "};")))
    have = {s.split()[0] for l in page("QUESTIONNAIRES.md").splitlines() if l.startswith("| `") for s in spans(l.split(" | ")[0])}
    compare("questionnaire commands", want, have - {"OFF"})


def screens():
    code = src("src/bbs/*.cpp")
    want = set(re.findall(r'(?:showansasc(?:rip)?|pbx_mc_screen|show_rip)\(\s*"([\w]+)"', code))
    want |= {n + "1" if n != "SEC" else "SEC10" for n in re.findall(r'(?:showansasc(?:rip)?|show_rip)\(\s*form\(\s*"([A-Z]+)%[du]"', code)}
    want |= {w for w in re.findall(r'"display_file", "(\w+)"', code)}
    want |= {w for w in re.findall(r'"help_file", "(\w+)"', code)}
    want |= set(re.findall(r'"(GF[A-Z]+\d*|TEXTVIEW\d*|RSS(?:FEEDS|ITEMS|READ)|MAILBOXH?|A?MSGHLP\d|THEMEHDR|THEMEPRV|MSG_EDITOR_HELP)"', code))
    want |= {"MSG_EDITOR_HELP"}
    doc = page("DISPLAY-FILES.md")
    have = set(spans(part(doc, "## From connecting", "## Other files")))
    have = {h.upper() for h in have if re.match(r"[A-Z_0-9]+$", h)}
    want = {w.upper() for w in want}
    for w in sorted(want - have):
        bad.append("screens: %s isn't in the page" % w)
    known = src("src/bbs/*.cpp").upper()
    for h in sorted(have):
        base = re.sub(r"\d+$", "", h)
        if not re.search(r'["F](%s|%s)\b' % (h, base), known) and '"' + base not in known:
            bad.append("screens: %s is in the page, not in the source" % h)
    print("%-34s %4d in the source, %4d in the page" % ("screens", len(want), len(have)))

    pex = {re.sub(r"%[du]", "", p) for p in re.findall(r'run_sdkfile\(\s*(?:form\(\s*|\(char \*\)\s*|String\()*"(?:/I )?(\w+)', code)}
    doc_pex = set()
    for s in spans(part(doc, "## Programs instead")):
        if re.match(r"_?[A-Z]+[A-Z0-9_]*(<level>)?$", s):
            doc_pex.add(re.sub(r"<level>", "", s))
    doc_pex |= {"INIT_%d" % n for n in range(1, 10)}
    pex = {("WELCOME1" if p == "WELCOME" else p) for p in pex}
    compare("PEX hooks", pex, doc_pex, {"WELCOME9", "_FSED"})      # _FSED is started as an editor command


def templates():
    doc = page("TEMPLATES.md")
    got = set(spans(doc))
    low = {g.lower() for g in got}
    words = set(re.findall(r"[a-z_0-9]+", " ".join(low)))
    code = {n: src("src/bbs/" + n) for n in ("pbx_msgc_areas.cpp", "pbx_msged2.cpp", "pbx_browse.cpp", "pbx_taglines.cpp")}
    want = set()
    for t in code.values():
        want |= {k.lower() for k in re.findall(r'ini\.(?:get|num|flag)\((?:"\w*"|sec), "(\w+)"', t)}
        want |= {k.lower() for k in re.findall(r'coord\("(\w+)"', t)}
    n = len(want)
    for w in sorted(want):
        if w not in words:
            bad.append("templates: setting %s isn't in the page" % w)
    # the numbered texts, for each file
    for f, a, b in (("pbx_msgc_areas.cpp", "## Message areas", "## Message editor"), ("pbx_msged2.cpp", "## Message editor", "## Taglines"),
                    ("pbx_taglines.cpp", "## Taglines", "## Mailbox")):
        t = part(doc, a, b)
        have = {int(x) for x in re.findall(r"`str(\d+)`", t)}
        for x, y in re.findall(r"`str(\d+)`-`str(\d+)`", t):
            have |= set(range(int(x), int(y) + 1))
        w = {int(x) for x in re.findall(r"\bstr\((\d+),", code[f])} | {int(x) for x in re.findall(r'"str(\d+)"', code[f])}
        w |= {int(x) for m in re.findall(r"sure\(([^\"]*?),", code[f]) for x in re.findall(r"\b\d\d\b", m)}
        # texts that are picked by a sum (rows of the lists)
        extra = have - w
        for x in sorted(w - have):
            bad.append("templates: str%d of %s isn't in the page" % (x, f))
        if extra and not re.search(r"str\((?!\d+,)", code[f]):
            bad.append("templates: %s of %s only in the page" % (sorted(extra), f))
        n += len(w)
    print("%-34s %4d in the source" % ("template settings", n))

    # web pages: every value a stock page uses, and every value the server sets
    web = part(doc, "## Web pages", "## Pictures for the web")
    names = set(re.findall(r"[a-z_0-9]+", " ".join(spans(web))))
    used = set()
    for f in glob.glob(os.path.join(ROOT, "web", "pages", "*.html")):
        t = open(f, encoding="utf-8").read()
        used |= set(re.findall(r"\{\{\{?[#^/]?\s*([a-z_0-9]+)\s*\}", t))
        if "`%s`" % os.path.basename(f) not in web:
            bad.append("web: %s isn't in the page" % os.path.basename(f))
    used |= set(re.findall(r'\b[a-z]{1,2}\["([a-z_0-9]+)"\]\s*=[^=]', src("src/web/pbxweb.cpp")))
    for u in sorted(used - names):
        bad.append("web: value %s isn't in the page" % u)
    known = src("src/web/*.cpp", "src/web/*.hpp") + src("web/pages/*.html")
    for l in part(web, "**Values in each page**", "What the pages say").splitlines():
        if l.startswith("| `"):
            for v in spans(l.split(" | ", 2)[2]):
                v = v.strip("{}")
                if not re.search(r"\b%s\b" % re.escape(v), known):
                    bad.append("web: %s is in the page, not in the source" % v)
    print("%-34s %4d in the source" % ("web values", len(used)))

    wea = src("src/addons/weather/*.cpp", "src/addons/weather/WEATHER/*")
    for v in re.findall(r"`((?:[hd]\.)?[a-z]+)`", part(doc, "**Values now:**", "Any other name")):
        if not re.search(r"\b%s\b" % re.escape(v.split(".")[-1]), wea):
            bad.append("weather: %s isn't in the source" % v)
    for v in set(re.findall(r"\{((?:[hd]\.)?[a-z]+)(?::\d+)?\}", re.sub(r"(?m)^;.*$", "", src("src/addons/weather/WEATHER/*.TPL")))):
        lng = src("src/addons/weather/WEATHER/EN.LNG")
        if v not in got and "{" + v not in doc and not re.search(r"(?m)^%s\s*=" % re.escape(v), lng):
            bad.append("weather: {%s} isn't in the page" % v)
    dl = set(re.findall(r'"([A-Z0-9]{4,})"', src("tools/pexsdk/shadowscope/DOORLIST.C")))
    sect = set(re.findall(r"`([A-Z0-9]{4,})`", part(doc, "## Door list", "## Other add-ons")))
    compare("DOORLIST.INI keys", dl - {"CATS", "DLCATS", "DLGAMES", "DOORS", "FUNC"}, sect)
    ul = set(re.findall(r'\{ ?"(\w+)"', part(src("src/bbs/pbx_userlist.cpp"), "#include")))
    for v in ul:
        if "{%s}" % v not in doc:
            bad.append("user list: {%s} isn't in the page" % v)


def prompts():
    name = os.path.join(ROOT, "docs", "PROMPTS-0-494.md")
    before = open(name, encoding="utf-8").read()
    promptlist.main()
    if open(name, encoding="utf-8").read() != before:
        bad.append("prompts: PROMPTS-0-494.md was out of date; it is made again")
    all_ = set(promptlist.prompts())
    listed = {int(n) for f in ("PROMPTS-0-494.md", "PROMPTS.md") for n in re.findall(r"(?m)^\| (\d+) \|", page(f))}
    compare("prompts", all_, listed)


def anchor(h):
    h = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", h).lower().replace("`", "")
    return re.sub(r"[^\w\- ]", "", h).strip().replace(" ", "-")


def links():
    docs = os.path.join(ROOT, "docs")
    n = 0
    for f in glob.glob(os.path.join(docs, "*.md")):
        t = open(f, encoding="latin-1").read()
        for m in re.finditer(r"\]\(([^)\s:]*?)(?:#([^)\s]+))?\)", re.sub(r"`[^`\n]*`", "", re.sub(r"(?s)```.*?```", "", t))):
            n += 1
            to = os.path.normpath(os.path.join(docs, m[1])) if m[1] else f
            if not os.path.exists(to):
                bad.append("links: %s: %s isn't there" % (os.path.basename(f), m[1]))
            elif m[2] and m[2] not in {anchor(h) for h in re.findall(r"(?m)^#+ (.*)$", open(to, encoding="latin-1").read())}:
                bad.append("links: %s: no heading %s#%s" % (os.path.basename(f), m[1], m[2]))
    index = open(os.path.join(docs, "README.md"), encoding="utf-8").read()
    for f in glob.glob(os.path.join(docs, "*.md")):
        b = os.path.basename(f)
        if b != "README.md" and "(" + b + ")" not in index:
            bad.append("index: %s isn't in docs/README.md" % b)
    print("%-34s %4d" % ("links", n))


for check in (display_codes, menu, questionnaire, screens, templates, prompts, links):
    check()
for b in bad:
    print("  " + b)
print("%d to look at" % len(bad))
sys.exit(1 if bad else 0)
