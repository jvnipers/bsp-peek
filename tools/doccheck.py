"""Broken relative links, anchors and § reference definitions in Markdown docs.

python -I tools/doccheck.py <repo root> <file.md> ...   (paths relative to the root; make docs runs it)
Anchors follow GitHub's slugs: lower case, letters/digits/space/-/_ kept, spaces to -, repeats get -1, -2.
"""

import os
import re
import sys
import unicodedata


def slug(heading):
    h = heading.replace("`", "").strip().lower()
    return "".join(
        c for c in h if c in " -_" or unicodedata.category(c)[0] in "LN"
    ).replace(" ", "-")


def anchors(text):
    seen, out, fence = {}, set(), False
    for line in text.splitlines():
        if line.startswith("```"):
            fence = not fence
        m = None if fence else re.match(r"^#{1,6}\s+(.*)$", line)
        if m:
            s = slug(m.group(1))
            n = seen.get(s, 0)
            out.add(s if n == 0 else f"{s}-{n}")
            seen[s] = n + 1
    return out


def main():
    root, files = sys.argv[1], sys.argv[2:]
    texts = {f: open(os.path.join(root, f), encoding="utf-8").read() for f in files}
    cache = {}
    bad = 0
    for f, t in texts.items():
        body = re.sub(r"```.*?```", "", t, flags=re.S)
        defs = dict(re.findall(r"^\[([^\]]+)\]:\s*(\S+)", body, flags=re.M))
        for used in set(re.findall(r"\[([^\]]+)\](?![\(:\[])", body)):
            if used.startswith(("§", "Appendix")) and used not in defs:
                print(f"{f}: undefined reference [{used}]")
                bad += 1
        for link in re.findall(r"\]\(([^)\s]+)\)", body) + list(defs.values()):
            if re.match(r"^[a-z]+:", link):
                continue
            path, _, frag = link.partition("#")
            if not path:
                target = f
            elif path.startswith("/"):
                target = path[1:]
            else:
                target = os.path.normpath(
                    os.path.join(os.path.dirname(f), path)
                ).replace("\\", "/")
            full = os.path.join(root, target)
            if not os.path.exists(full):
                print(f"{f}: missing file {link}")
                bad += 1
                continue
            if frag and target.endswith(".md"):
                if target not in cache:
                    cache[target] = anchors(open(full, encoding="utf-8").read())
                if frag not in cache[target]:
                    print(f"{f}: bad anchor {link}")
                    bad += 1
    print("problems:", bad)
    sys.exit(1 if bad else 0)


main()
