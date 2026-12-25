"""The natives and constants of the includes against the extension's.

python -I tools/inccheck.py <repo root>   (make plugin runs it)
"""

import glob
import os
import re
import sys

# include prefix: C++ file, enumerator prefix
CONSTANTS = {
    "BSPP_SELFTEST_": ("selftest.h", ""),
    "BSPP_CATCH_": ("bsp_seam.h", "CATCH_"),
    "BSPP_EDGE_": ("bsp_seam_edges.h", "EDGE_"),
    "BSPP_OVERLAY_": ("bsp_overlay.h", "KIND_"),
    "BSPP_HIT_": ("bsp_trace.h", "HIT_"),
}


def read(*path):
    with open(os.path.join(*path), encoding="utf-8") as f:
        return re.sub(r"//.*", "", f.read())


def enumerators(text, prefix):
    out = {}
    for body in re.findall(r"\benum\b[^{;]*\{([^}]*)\}", text):
        value, found = -1, {}
        for entry in filter(None, (e.strip() for e in body.split(","))):
            name, _, given = (p.strip() for p in entry.partition("="))
            value = int(given, 0) if given else value + 1
            found[name] = value
        if found and all(n.startswith(prefix) for n in found):
            out.update({n[len(prefix) :]: v for n, v in found.items()})
    return out


def main():
    root = sys.argv[1]
    problems = []
    inc = "".join(
        read(p)
        for p in glob.glob(os.path.join(root, "include", "**", "*.inc"), recursive=True)
    )
    ext = os.path.join(root, "extension")
    declared = set(re.findall(r"^native\s+\w+\s+(\w+)\s*\(", inc, flags=re.M))
    sides = {
        "marked optional": set(re.findall(r'MarkNativeAsOptional\("(\w+)"\)', inc)),
        "registered": set(
            re.findall(
                r'\{"(BSP_\w+)",',
                "".join(
                    read(p) for p in glob.glob(os.path.join(ext, "natives", "*.cpp"))
                ),
            )
        ),
    }
    for what, names in sides.items():
        problems += [f"{n}: declared, not {what}" for n in sorted(declared - names)]
        problems += [f"{n}: {what}, not declared" for n in sorted(names - declared)]

    defines = {
        n: int(v, 0)
        for n, v in re.findall(
            r"^#define\s+(BSPP_\w+)[ \t]+(0x[0-9A-Fa-f]+|\d+)[ \t]*$", inc, flags=re.M
        )
    }
    floats = re.search(r"EDGE_POINT_FLOATS\s*=\s*(\d+)", read(ext, "bsp_seam_edges.h"))
    if defines.pop("BSPP_EDGE_FLOATS", None) != int(floats[1]):
        problems.append("BSPP_EDGE_FLOATS isn't EDGE_POINT_FLOATS")
    order = re.search(r"enum class SeamOrder[^{]*\{([^}]*)\}", read(ext, "collide.h"))[
        1
    ]
    order = {
        re.sub(r"(?<=[a-z])(?=[A-Z])", "_", n).upper(): 1 << i
        for i, n in enumerate(re.findall(r"\w+", order))
    }
    pairs = [("BSPP_SEAM_", order)] + [
        (p, enumerators(read(ext, file), prefix))
        for p, (file, prefix) in CONSTANTS.items()
    ]
    for p, theirs in pairs:
        ours = {n[len(p) :]: v for n, v in defines.items() if n.startswith(p)}
        if not theirs:
            problems.append(f"{p}*: no enum found")
        problems += [
            f"{p}{n}: {ours.get(n)} in the include, {theirs.get(n)} in the extension"
            for n in sorted(set(ours) | set(theirs))
            if ours.get(n) != theirs.get(n)
        ]

    for p in problems:
        print(p)
    print(
        f"{len(declared)} natives, {len(defines)} constants, problems: {len(problems)}"
    )
    sys.exit(1 if problems else 0)


main()
