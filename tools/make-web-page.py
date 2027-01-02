#!/usr/bin/env python3
"""The pages PC5 serves to a browser as C for pc5_web.c: title/pc5_web_page.h, from
title/pc5_web_page.html (its own page), title/pc5_web_library.html (Library appearance) and
title/pc5_web_send.html (Send from phone). Usage: make-web-page.py [out.h].

{{FILE}} in a page, or in a file put into one, is that file's contents: a .css or .js as it is, a
picture or font (art/web/) as a data: URL, so each page is one answer and needs no other address.
The fonts are fonts/Inter-Regular.ttf and Inter-SemiBold.ttf cut to Latin by fontTools:
    pyftsubset fonts/Inter-Regular.ttf --flavor=woff2 --layout-features=kern,tnum,calt
        --unicodes=U+20-7E,U+A0-FF,U+2013,U+2014,U+2018,U+2019,U+201C,U+201D,U+2026,U+203A
        --output-file=art/web/Inter-Regular.woff2
Each page is an array of strings, a line each; a long line is cut (no string is longer than ISO C
asks compilers to take), and a long string in more than one page is kept once."""
import base64
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PAGES = (("pc5_web_page", "title/pc5_web_page.html"), ("pc5_web_library_page", "title/pc5_web_library.html"),
         ("pc5_web_send_page", "title/pc5_web_send.html"))
TYPES = {".jpg": "image/jpeg", ".png": "image/png", ".woff2": "font/woff2"}
LONGEST = 4000   # of 4095 characters
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "title", "pc5_web_page.h")


def pieces(name):
    """A file's text in the order it is sent, a data: URL a piece of its own."""
    with open(os.path.join(ROOT, name), encoding="utf-8") as f:
        text = f.read()
    for i, part in enumerate(re.split(r"\{\{([\w./-]+)\}\}", text)):
        kind = os.path.splitext(part)[1]
        if not i % 2:
            yield from part.splitlines(keepends=True)
        elif kind in TYPES:
            with open(os.path.join(ROOT, part), "rb") as f:
                yield f"data:{TYPES[kind]};base64," + base64.b64encode(f.read()).decode("ascii")
        else:
            yield from pieces(part)


def c_strings(text):
    """text as C literals, none longer than LONGEST between its quotes."""
    parts = [""]
    for byte in text.encode("utf-8"):
        c = chr(byte)
        if c in '\\"':
            c = "\\" + c
        elif c == "\n":
            c = "\\n"
        elif not 0x20 <= byte < 0x7f:
            c = "\\%03o" % byte
        if len(parts[-1]) + len(c) > LONGEST:
            parts.append("")
        parts[-1] += c
    return ['"' + part + '"' for part in parts]


pages = [(array, [s for piece in pieces(name) for s in c_strings(piece)]) for array, name in PAGES]
shared = {}
for s in dict.fromkeys(s for _, strings in pages for s in strings):
    if len(s) > 80 and sum(s in strings for _, strings in pages) > 1:
        shared[s] = f"pc5_web_shared_{len(shared)}"
with open(out, "w", encoding="utf-8") as f:
    f.write("/* SPDX-License-Identifier: GPL-3.0-or-later */\n")
    f.write("/* The pages PC5 serves to a browser (pc5_web.h), made from pc5_web_*.html by\n")
    f.write(" * tools/make-web-page.py: change those, then run it. */\n")
    for s, name in shared.items():
        f.write(f"static const char {name}[] = {s};\n")
    for array, strings in pages:
        f.write(f"static const char *const {array}[] = {{\n")
        for s in strings:
            f.write("    " + shared.get(s, s) + ",\n")
        f.write("    0\n};\n")
