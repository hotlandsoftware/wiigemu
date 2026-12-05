#!/usr/bin/env python3
"""Generate romdb.inc (the table hardware/romdb.c includes) from the <rom>
elements in data/machine/*/*.xml, as upstream's configure does.

    gen_romdb.py OUT.inc XML...

Only the attributes romdb.c reads: sha256, addr, region, the machine (the
<machine name=...>), the file name, crc32 and size.  The file is rewritten
only when its contents change, so make doesn't rebuild romdb.o every time.
"""
import os
import sys
import xml.etree.ElementTree as ET


def c_str(s):
    return "NULL" if s is None else '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    out, xmls = sys.argv[1], sys.argv[2:]
    lines = ["// Auto-generated from data/machine/*.xml by tools/gen_romdb.py - do not edit\n"]
    for path in sorted(xmls):
        root = ET.parse(path).getroot()
        machines = [root] if root.tag == "machine" else root.iter("machine")
        for m in machines:
            name = m.get("name")
            for r in m.iter("rom"):
                sha = (r.get("sha256") or "").lower()
                addr = int(r.get("addr") or "0", 0)
                crc = int(r.get("crc32"), 16) if r.get("crc32") else 0
                size = int(r.get("size"), 0) if r.get("size") else 0
                lines.append(f"    {{ {c_str(sha)}, 0x{addr:04X}u, {c_str(r.get('region'))}, "
                             f"{c_str(name)}, {c_str(r.get('name'))}, 0x{crc:08X}u, {size}u }},\n")
    text = "".join(lines)
    if os.path.exists(out) and open(out, encoding="utf-8").read() == text:
        return
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


if __name__ == "__main__":
    main()
