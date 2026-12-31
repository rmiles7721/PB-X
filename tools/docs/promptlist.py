#!/usr/bin/env python3
"""Writes docs/PROMPTS-0-494.md from the stock language file and PB-X's own
prompts, so the list never differs from the source.  Run it after a change:

    python tools/docs/promptlist.py
"""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LONGEST = 160

HEAD = """# Language prompts 0 to 494

What each prompt number is, with its standard text.  Prompts 495 and up are in
[PROMPTS.md](PROMPTS.md).  [All pages](README.md)

Change a prompt for one theme in the theme's language file (`NAME.TXT`) or in
pbxcfg's language editor.  The codes you can use are in
[DISPLAY-CODES.md](DISPLAY-CODES.md#codes-in-language-prompts).

* `%a`, `%b` and `|&1`, `|&2` are values PB-X fills in: keep them.
* **Keys** are the keys the caller can press, in the order PB-X expects them.
  Change a letter there and in the text together.
* A text that ends with `...` here is longer; the whole text is in
  `themes/ENGLISH/ENGLISH.TXT`.
* A text that ends in the middle of a line goes on with what the caller types.

This page is made by `tools/docs/promptlist.py`.
"""


def read(name, enc):
    with open(os.path.join(ROOT, *name.split("/")), encoding=enc, newline="") as f:
        return f.read()


def code(text):
    if not text:
        return ""
    if len(text) > LONGEST:
        text = text[:LONGEST].rstrip("\\|") + " ..."
    text = text.replace("|", "\\|")
    return "`` " + text + " ``" if "`" in text else "`" + text + "`"


def prompts():
    names = {}
    for m in re.finditer(r"#define\s+(S_\w+)(?:\([^)]*\))?\s.*?pb_lang\[\s*(\d+)\s*\]", read("src/bbs/include/prompts.hpp", "latin-1")):
        names.setdefault(int(m[2]), m[1][2:])
    out = {}
    for line in read("themes/ENGLISH/ENGLISH.TXT", "cp437").splitlines():
        m = re.match(r'(\d{3}) (\S+)\s+\d+\s+\d+\s+\d+\s+\d+ "([^"]*)" "(.*)"\s*$', line)
        if m and int(m[1]) < 399:
            n = int(m[1])
            out[n] = (names.get(n, "") if m[2] == "-" else m[2].lstrip("_"), m[3], m[4])
    src = read("src/pb2/pbx_newprompts.hpp", "cp437")
    text = r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
    for m in re.finditer(r'\{ (\d+), "([^"]*)",(?:\s*-?\d+,){4}\s*"([^"]*)",\s*' + text + r"\}", src):
        out[int(m[1])] = (m[2], m[3], "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', m[4])).replace('\\"', '"').replace("\\\\", "\\"))
    return out


GROUPS = [
    (0, "Prompts 0 to 398: ProBoard's own"),
    (400, "Prompts 400 to 442: message centre"),
    (443, "Prompts 443 to 462: mailbox"),
    (463, "Prompts 463 to 467: message centre, more"),
    (468, "Prompts 468 to 473: node messages"),
    (474, "Prompts 474 to 481: checking an email address"),
    (482, "Prompts 482 to 491: two-factor login"),
    (492, "Prompts 492 to 494: viewing a file from a list"),
]


def main():
    all_ = prompts()
    o = [HEAD]
    heads = dict(GROUPS)
    for n in sorted(k for k in all_ if k < 495):
        if n in heads:
            o.append("\n## %s\n\n| No. | Name | Keys | Standard text |\n|---|---|---|---|" % heads[n])
        name, keys, text = all_[n]
        o.append("| %03d | %s | %s | %s |" % (n, name, code(keys), code(text)))
    with open(os.path.join(ROOT, "docs", "PROMPTS-0-494.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(o) + "\n")


if __name__ == "__main__":
    main()
