#!/usr/bin/env python3
"""
Fills the field tables of docs/PROTOCOL.md from the layouts in rover_proto.py
(which test/proto/cross_test.py checks against the firmware). Each table sits
between <!-- TABLE:NAME --> and <!-- END TABLE --> and is replaced on every run.
Run: python3 tools/gen_protocol_tables.py
"""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rover_proto as P  # noqa: E402

DOC = os.path.join(HERE, "..", "docs", "PROTOCOL.md")
TYPE = {"B": "u8", "H": "u16", "I": "u32", "i": "i32", "f": "f32", "d": "f64", "Q": "u64"}
TABLES = {"HEADER": (P.L_HEADER, 0), "CMD": (P.L_CMD, 24), "PING": (P.L_PING, 24), "ACTION": (P.L_ACTION, 24),
          "TELEM": (P.L_TELEM, 24), "CONFIG": (P.L_CONFIG, 24), "EVENT": (P.L_EVENT, 24), "ACK": (P.L_ACK, 24),
          "NACK": (P.L_NACK, 24)}


def type_name(f):
    if "*" in f:
        n, sub = f.split("*")
        return f"char[{n}][{sub[:-1]}]"
    if f.endswith("s"):
        return f"char[{f[:-1]}]" if not f[:-1] == "3" else "u8[3]"
    if f[:-1].isdigit():
        return f"{TYPE[f[-1]]}[{f[:-1]}]"
    return TYPE[f]


def table(lay, base):
    rows = ["| Offset | Field | Type | Unit | Meaning |", "|---:|---|---|---|---|"]
    for name, f, unit, desc in lay.fields:
        rows.append(f"| {base + lay.offsets[name]} | `{name}` | {type_name(f)} | {unit} | {desc} |")
    total = base + lay.size + (P.TRAILER if base else 0)
    if base:
        rows.append(f"| {base + lay.size} | `tag` | u8[8] | | signature |")
        rows.append(f"| {base + lay.size + 8} | `crc` | u16 | | CRC-16 |")
        rows.append("")
        rows.append(f"Payload {lay.size} bytes, whole packet **{total} bytes**.")
    return "\n".join(rows)


def main():
    with open(DOC, encoding="utf-8") as f:
        doc = f.read()
    for name, (lay, base) in TABLES.items():
        pat = re.compile(r"(<!-- TABLE:%s -->\n).*?(<!-- END TABLE -->)" % name, re.S)
        if not pat.search(doc):
            raise SystemExit(f"marker for {name} missing")
        doc = pat.sub(lambda m: m.group(1) + table(lay, base) + "\n" + m.group(2), doc)
    with open(DOC, "w", encoding="utf-8") as f:
        f.write(doc)
    print("tables written")


if __name__ == "__main__":
    main()
