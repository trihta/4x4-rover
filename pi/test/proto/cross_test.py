#!/usr/bin/env python3
"""
Cross test: the firmware's protocol.h / pkcheck.cpp and tools/rover_proto.py
must agree byte for byte. Generates a small C++ program from the Python
layouts, builds it with g++ and compares:
  1. the offset and size of every field of every message,
  2. packets built by the firmware code, decoded by Python (every field),
  3. packets built by Python, checked and decoded by the firmware's checkPacket.
Run: python3 test/proto/cross_test.py   (needs g++)
"""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import rover_proto as P  # noqa: E402

STRUCTS = [("ProtoHeader", P.L_HEADER), ("CmdPayload", P.L_CMD), ("PingPayload", P.L_PING),
           ("ActionPayload", P.L_ACTION), ("AckPayload", P.L_ACK), ("NackPayload", P.L_NACK),
           ("EventPayload", P.L_EVENT), ("ConfigPayload", P.L_CONFIG), ("TelemPayload", P.L_TELEM)]
TYPES = {"TelemPayload": P.MSG_TELEM, "ConfigPayload": P.MSG_CONFIG, "EventPayload": P.MSG_EVENT,
         "AckPayload": P.MSG_ACK, "NackPayload": P.MSG_NACK}

CTYPE = {"B": "uint8_t", "H": "uint16_t", "I": "uint32_t", "i": "int32_t", "f": "float", "d": "double", "Q": "uint64_t"}
MASK = {"B": 0xFF, "H": 0xFFFF, "I": 0xFFFFFFFF, "i": 0x7FFFFFFF, "Q": (1 << 63) - 1}


def expected(lay):
    """The value the generated C++ writes into each field, as Python sees it."""
    exp = {}
    for k, (name, piece, kind, count) in enumerate(lay.parts):
        if name.startswith("reserved"):
            continue
        code = piece[-1]
        def val(j):
            if code in "fd":
                return k + 0.25 + j
            return (k * 7919 + j * 31 + 1) & MASK[code]
        if kind == "one":
            exp[name] = val(0)
        elif kind == "list":
            exp[name] = [val(j) for j in range(count)]
        elif kind == "str":
            exp[name] = f"f{k}"
        else:
            exp[name] = [f"s{k}_{j}" for j in range(count)]
    return exp


def gen_cpp():
    out = ['#include <cstdio>', '#include <cstring>', '#include <cstdint>', '#include <cmath>', '#include "protocol.h"',
           '#include "pkcheck.h"', '', 'static void hexout(const char *name, const uint8_t *b, size_t n) {',
           '  printf("\\"%s\\":\\"", name); for (size_t i = 0; i < n; i++) printf("%02x", b[i]); printf("\\",");', '}',
           'int main(int argc, char **argv) {', '  printf("{\\"offsets\\":{");']
    for sname, lay in STRUCTS:
        out.append(f'  printf("\\"{sname}\\":{{\\"size\\":%zu", sizeof({sname}));')
        for name, _p, _k, _c in lay.parts:
            out.append(f'  printf(",\\"{name}\\":%zu", offsetof({sname}, {name}));')
        out.append('  printf("},");')
    out.append('  printf("\\"_\\":0},\\"packets\\":{");')
    for sname, lay in STRUCTS:
        if sname not in TYPES:
            continue
        v = sname.lower()
        out.append(f'  {{ {sname} {v}; memset(&{v}, 0, sizeof({v}));')
        for k, (name, piece, kind, count) in enumerate(lay.parts):
            if name.startswith("reserved"):
                continue
            code = piece[-1]
            def cval(j):
                if code in "fd":
                    return f"({CTYPE[code]})({k + 0.25 + j!r})"
                return f"({CTYPE[code]}){(k * 7919 + j * 31 + 1) & MASK[code]}ULL"
            if kind == "one":
                out.append(f"    {v}.{name} = {cval(0)};")
            elif kind == "list":
                for j in range(count):
                    out.append(f"    {v}.{name}[{j}] = {cval(j)};")
            elif kind == "str":
                out.append(f'    strcpy({v}.{name}, "f{k}");')
            else:
                for j in range(count):
                    out.append(f'    strcpy({v}.{name}[{j}], "s{k}_{j}");')
        out.append(f"    uint8_t b[600]; memcpy(b + sizeof(ProtoHeader), &{v}, sizeof({v}));")
        out.append(f"    size_t n = sealPacket(b, {TYPES[sname]}, sizeof({v}), 4242, 0xB0071D01u, 0x5E550001u,"
                   f" 123456789012ULL, nullptr, nullptr);")
        out.append(f'    hexout("{sname}", b, n); }}')
    out.append('  printf("\\"_\\":0},\\"checked\\":[");')
    # packets from Python, given as hex arguments
    out += ['  for (int a = 1; a < argc; a++) {',
            '    uint8_t b[300]; size_t n = strlen(argv[a]) / 2;',
            '    for (size_t i = 0; i < n; i++) { unsigned x; sscanf(argv[a] + 2 * i, "%2x", &x); b[i] = (uint8_t)x; }',
            '    ReplayGuard rg;',
            '    PacketResult r = checkPacket(b, (int)n, false, 0xB0071D01u, 1000, rg, nullptr, nullptr);',
            '    printf("%s{\\"reject\\":%u,\\"type\\":%u,\\"seq\\":%u,\\"session\\":%u,\\"peer\\":%u,\\"time\\":%llu,"'
            '"\\"cflags\\":%u,\\"mode\\":%u,\\"aux_mask\\":%u,\\"aux_value\\":%u,\\"exp_mask\\":%u,\\"exp_value\\":%u,"'
            '"\\"left\\":%.9g,\\"right\\":%.9g,\\"pflags\\":%u,\\"unix\\":%u,\\"action\\":%u,\\"action_id\\":%u,\\"arg\\":%.9g}",'
            ' a > 1 ? "," : "", r.reject, r.type, r.seq, r.session, r.peer, (unsigned long long)r.timeUs, r.cmd.flags,'
            ' r.cmd.drive_mode, r.cmd.aux_mask, r.cmd.aux_value, r.cmd.exp_mask, r.cmd.exp_value, r.cmd.left, r.cmd.right,'
            ' r.ping.flags, r.ping.unix_s, r.act.action, r.act.action_id, r.act.arg);',
            '  }', '  printf("]}\\n");', '  return 0;', '}']
    return "\n".join(out)


def close(a, b):
    if isinstance(a, float) or isinstance(b, float):
        return abs(a - b) <= 1e-5 * max(1.0, abs(b))
    return a == b


def main():
    fails = 0
    def check(cond, what):
        nonlocal fails
        if not cond:
            fails += 1
            print("  FAIL", what)
    tmp = tempfile.mkdtemp()
    src = os.path.join(tmp, "dump.cpp")
    exe = os.path.join(tmp, "dump")
    with open(src, "w") as f:
        f.write(gen_cpp())
    subprocess.run(["g++", "-std=c++17", "-Wall", "-I", os.path.join(ROOT, "src"), src,
                    os.path.join(ROOT, "src", "pkcheck.cpp"), "-o", exe], check=True)

    # packets made by Python
    sess, boot = 0x12345678, 0xB0071D01
    py_pk = [
        P.seal(P.MSG_CMD, P.L_CMD.encode(flags=P.CMD_ENABLE | P.CMD_BRAKE, drive_mode=P.DRIVE_VELOCITY, aux_mask=0x3C,
                                          aux_value=0x14, exp_mask=0xF00F, exp_value=0x0005, left=0.75, right=-1.5),
               101, sess, boot, 987654321098),
        P.seal(P.MSG_PING, P.L_PING.encode(flags=P.PING_SHUTDOWN_ACK | P.PING_WANT_CONFIG, unix_s=1790000123),
               102, sess, boot, 5),
        P.seal(P.MSG_ACTION, P.L_ACTION.encode(action=P.ACT_RESET_ODOM, action_id=0xCAFE, arg=2.5), 103, sess, boot, 6),
        P.seal(P.MSG_CMD, P.L_CMD.encode(drive_mode=7), 104, sess, boot, 7),   # bad mode: REJ_VALUE
    ]
    res = subprocess.run([exe] + [p.hex() for p in py_pk], check=True, capture_output=True, text=True).stdout
    data = json.loads(res)

    # 1. offsets
    for sname, lay in STRUCTS:
        c = data["offsets"][sname]
        check(c["size"] == lay.size, f"{sname} size C {c['size']} Python {lay.size}")
        for name, off in lay.offsets.items():
            check(c[name] == off, f"{sname}.{name} offset C {c[name]} Python {off}")

    # 2. firmware -> Python
    for sname, lay in STRUCTS:
        if sname not in TYPES:
            continue
        raw = bytes.fromhex(data["packets"][sname])
        h, pl = P.unseal(raw)
        check(h.type == TYPES[sname] and h.seq == 4242 and h.session == 0xB0071D01 and h.peer == 0x5E550001
              and h.time_us == 123456789012 and h.length == len(raw), f"{sname} header {h}")
        for name, want in expected(lay).items():
            got = getattr(pl, name)
            if isinstance(want, list):
                ok = len(got) == len(want) and all(close(a, b) for a, b in zip(got, want))
            else:
                ok = close(got, want)
            check(ok, f"{sname}.{name}: got {got!r}, expected {want!r}")
        # one flipped bit is always caught
        bad = bytearray(raw); bad[30] ^= 4
        try:
            P.unseal(bytes(bad)); check(False, f"{sname}: flipped bit not caught")
        except P.BadPacket:
            pass

    # 3. Python -> firmware
    c = data["checked"]
    check(c[0]["reject"] == 0 and c[0]["type"] == P.MSG_CMD and c[0]["seq"] == 101 and c[0]["session"] == sess
          and c[0]["peer"] == boot and c[0]["time"] == 987654321098, f"cmd header {c[0]}")
    check(c[0]["cflags"] == 3 and c[0]["mode"] == 1 and c[0]["aux_mask"] == 0x3C and c[0]["aux_value"] == 0x14
          and c[0]["exp_mask"] == 0xF00F and c[0]["exp_value"] == 5, f"cmd fields {c[0]}")
    check(close(c[0]["left"], 0.75) and close(c[0]["right"], -1.5), f"cmd speeds {c[0]}")
    check(c[1]["reject"] == 0 and c[1]["type"] == P.MSG_PING and c[1]["pflags"] == 12 and c[1]["unix"] == 1790000123,
          f"ping {c[1]}")
    check(c[2]["reject"] == 0 and c[2]["action"] == P.ACT_RESET_ODOM and c[2]["action_id"] == 0xCAFE
          and close(c[2]["arg"], 2.5), f"action {c[2]}")
    check(c[3]["reject"] == 9, f"bad drive mode should be REJ_VALUE: {c[3]}")

    # 4. signature: Python's tag is HMAC-SHA256 truncated to 8 bytes (RFC 4231 test case 2 key/data)
    import hmac as _h, hashlib as _hl
    key, msg = b"Jefe", b"what do ya want for nothing?"
    check(P.make_tag(key, msg).hex() == "5bdcc146bf60754e", "HMAC-SHA256 known answer")
    check(_h.new(key, msg, _hl.sha256).hexdigest()[:16] == "5bdcc146bf60754e", "hmac module")
    signed = P.seal(P.MSG_PING, P.L_PING.encode(), 1, sess, boot, 0, secret=key)
    P.unseal(signed, secret=key, verify_tag=True)
    try:
        P.unseal(signed, secret=b"other", verify_tag=True); check(False, "wrong secret accepted")
    except P.BadPacket:
        pass

    print(f"protocol cross test: {fails} failed checks")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
