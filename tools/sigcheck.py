"""The gamedata's signatures and addresses against the engine's binaries.

python -I tools/sigcheck.py <gamedata file> <engine.so> <engine.dll>   (tools/sigcheck.sh runs it)
Each signature must match once in the code, and each address's operand must point into writable data.
"""

import re
import struct
import sys


def keyvalues(text):
    tokens = re.findall(r'"([^"]*)"|([{}])', re.sub(r"//.*", "", text))
    root = {}
    stack, key = [root], None
    for string, brace in tokens:
        if brace == "{":
            stack.append(stack[-1].setdefault(key, {}))
            key = None
        elif brace == "}":
            stack.pop()
        elif key is None:
            key = string
        else:
            stack[-1][key] = string
            key = None
    return root


# (address, size in memory, bytes in the file, executable, writable) of each part mapped.
def elf_parts(b):
    at, size, count = struct.unpack_from("<28xI10xHH", b)
    for i in range(count):
        kind, ofs, addr, _, filesz, memsz, flags = struct.unpack_from(
            "<7I", b, at + i * size
        )
        if kind == 1:
            yield addr, memsz, b[ofs : ofs + filesz], flags & 1, flags & 2


def pe_parts(b):
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    count, optional = struct.unpack_from("<H12xH", b, pe + 6)
    base = struct.unpack_from("<I", b, pe + 24 + 28)[0]
    for i in range(count):
        memsz, addr, filesz, ofs, flags = struct.unpack_from(
            "<4I12xI", b, pe + 24 + optional + i * 40 + 8
        )
        data = b[ofs : ofs + min(filesz, memsz)]
        yield base + addr, memsz, data, flags & 0x20000000, flags & 0x80000000


def main():
    gamedata, linux, windows = sys.argv[1:]
    with open(gamedata, encoding="utf-8") as f:
        game = keyvalues(f.read())["Games"]["csgo"]
    problems = checks = 0
    for platform, path, parts in (
        ("linux", linux, elf_parts),
        ("windows", windows, pe_parts),
    ):
        with open(path, "rb") as f:
            mapped = list(parts(f.read()))
        found = {}
        for name, sig in game["Signatures"].items():
            pattern = b"".join(
                b"." if x == "2A" else re.escape(bytes([int(x, 16)]))
                for x in re.findall(r"\\x(..)", sig[platform])
            )
            # A lookahead: matches can overlap.
            hits = [
                data[m.start() :]
                for _, _, data, code, _ in mapped
                if code
                for m in re.finditer(b"(?=" + pattern + b")", data, re.S)
            ]
            checks += 1
            if len(hits) == 1:
                found[name] = hits[0]
            else:
                problems += 1
                print(f"{platform} {name}: {len(hits)} matches")
        for name, address in game["Addresses"].items():
            code = found.get(address["signature"])
            if code is None:
                continue
            checks += 1
            to = struct.unpack_from("<I", code, int(address[platform]["read"]))[0]
            if not any(w and a <= to < a + size for a, size, _, _, w in mapped):
                problems += 1
                print(f"{platform} {name}: 0x{to:X} isn't writable data")
    print(f"{checks} signatures and addresses, problems: {problems}")
    sys.exit(1 if problems else 0)


main()
