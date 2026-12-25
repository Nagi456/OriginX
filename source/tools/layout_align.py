"""Match a new game build's vtable slots and class field offsets against an older build's code, when the new one has no
LeviLamina headers (docs/version-update.md "ヘッダーがない版のレイアウト"). Written for 26.70.3 (2026-12-09).

Every subcommand takes --old EXE --new EXE (Minecraft.Windows.exe of the two builds; laid out at their RVAs once,
cached like findsig.py does). RVAs are hex.

  dis      WHICH RVA [N]            disassemble N instructions (WHICH = old | new)
  find     WHICH "48 8B ?? ..." [MAX] every RVA where the pattern is
  ptrs     WHICH RVA                vtables holding a pointer to RVA, with the slot (walks back to the vtable's start)
  strfunc  WHICH TEXT               functions that load the string (lea rip-relative) and the vtable slots holding them
  slots    OLDVT NEWVT COUNT S,S,.. old vtable slot -> new slot, aligned by the shape of each slot's first instructions
                                    (numbers masked, as field offsets move): the asked slots with the local shifts near them
  fields   OLDVT NEWVT COUNT [...]  `this` field offsets read by paired functions of the vtable pair(s): old -> new
  args     OLDRVA NEWRVA REG [N]    offsets read through REG (rcx, rdx, r8, r9) in two versions of one function, in order

A shift seen on both sides of a field with the same value carries over to it; a field between two different shifts
needs a function that reads it. Old vtables come from a hooked function (ptrs), a function-name string (strfunc), or
the "Layout probe:" lines a run of the old build writes (client/game/VtableProbe.h).
"""
import argparse
import collections
import mmap
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import findsig  # noqa: E402

try:
    import capstone
except ImportError:  # pragma: no cover
    capstone = None

R64 = "rax rbx rcx rdx rsi rdi rbp rsp r8 r9 r10 r11 r12 r13 r14 r15".split()
_images = {}


def image(path):
    if path not in _images:
        p, base = findsig.memory_image(path)
        handle = open(p, "rb")
        _images[path] = (mmap.mmap(handle.fileno(), 0, access=mmap.ACCESS_READ), base, handle)
    return _images[path][:2]


def disasm():
    if capstone is None:
        sys.exit("layout_align: pip install capstone")
    return capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)


def vtable_start(m, base, at):
    start = at
    while base + 0x1000 <= struct.unpack_from("<Q", m, start - 8)[0] < base + len(m) and at - start < 8 * 4000:
        start -= 8
    return start


def entries(m, base, vt, count):
    out = []
    for k in range(count):
        q = struct.unpack_from("<Q", m, vt + 8 * k)[0]
        if not (base + 0x1000 <= q < base + len(m)):
            break
        out.append(q - base)
    return out


def instructions(md, m, at, limit, stop=("ret", "jmp", "int3")):
    out = []
    for i, ins in enumerate(md.disasm(bytes(m[at:at + limit * 15]), at)):
        if i >= limit:
            break
        out.append(ins)
        if ins.mnemonic in stop:
            break
    return out


def shape(ins, n=10):
    return tuple(i.mnemonic + " " + re.sub(r"0x[0-9a-f]+", "N", i.op_str) for i in ins[:n])


def tracked_offsets(ins, reg):
    tracked, mnemonics, offsets = {reg}, [], []
    for i in ins:
        mnemonics.append(i.mnemonic)
        for mt in re.finditer(r"\[(\w+) \+ (0x[0-9a-f]+)\]", i.op_str):
            if mt.group(1) in tracked:
                offsets.append(int(mt.group(2), 16))
        mo = re.match(r"(\w+), (\w+)$", i.op_str)
        if i.mnemonic == "mov" and mo and mo.group(2) in tracked and mo.group(1) in R64:
            tracked.add(mo.group(1))
            continue
        dest = i.op_str.split(",")[0].strip()
        if dest in tracked and i.mnemonic not in ("cmp", "test", "push"):
            tracked.discard(dest)
        if i.mnemonic == "call":
            tracked -= {"rax", "rcx", "rdx", "r8", "r9", "r10", "r11"}
        if not tracked:
            break
    return tuple(mnemonics), offsets


def lcs_pairs(a, b, key):
    n, k = len(a), len(b)
    dp = [[0] * (k + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(k - 1, -1, -1):
            dp[i][j] = dp[i + 1][j + 1] + 1 if key(a[i]) == key(b[j]) else max(dp[i + 1][j], dp[i][j + 1])
    i = j = 0
    while i < n and j < k:
        if key(a[i]) == key(b[j]) and dp[i][j] == dp[i + 1][j + 1] + 1:
            yield i, j
            i += 1
            j += 1
        elif dp[i + 1][j] >= dp[i][j + 1]:
            i += 1
        else:
            j += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--old", required=True)
    parser.add_argument("--new", required=True)
    parser.add_argument("command")
    parser.add_argument("rest", nargs="*")
    args = parser.parse_args()
    exe = {"old": args.old, "new": args.new}
    r = args.rest

    if args.command == "dis":
        m, _ = image(exe[r[0]])
        for ins in instructions(disasm(), m, int(r[1], 16), int(r[2]) if len(r) > 2 else 40, stop=()):
            print(f"{ins.address:#x}: {ins.bytes.hex():<24} {ins.mnemonic} {ins.op_str}")
    elif args.command == "find":
        m, _ = image(exe[r[0]])
        rx = re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in r[1].split()), re.S)
        for n, mt in enumerate(rx.finditer(m)):
            if n >= (int(r[2]) if len(r) > 2 else 30):
                print("...")
                break
            print(hex(mt.start()))
    elif args.command == "ptrs":
        m, base = image(exe[r[0]])
        needle = struct.pack("<Q", base + int(r[1], 16))
        at = m.find(needle)
        while at != -1:
            start = vtable_start(m, base, at)
            print(f"pointer at {at:#x}  vtable {start:#x}  slot {(at - start) // 8}")
            at = m.find(needle, at + 1)
    elif args.command == "strfunc":
        m, base = image(exe[r[0]])
        s = m.find(r[1].encode())
        if s < 0:
            sys.exit("string not found")
        while m[s - 1] != 0:
            s -= 1
        for mt in re.finditer(rb"[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]", m):
            i = mt.start()
            if i + 7 + struct.unpack_from("<i", m, i + 3)[0] != s:
                continue
            f = i
            while not (m[f - 1] == 0xCC and f % 16 == 0):
                f -= 1
            q, holders = struct.pack("<Q", base + f), []
            j = m.find(q)
            while j != -1:
                start = vtable_start(m, base, j)
                holders.append((hex(start), (j - start) // 8))
                j = m.find(q, j + 1)
            print(f"lea at {i:#x} in function {f:#x}  vtables {holders}")
    elif args.command == "slots":
        md = disasm()
        (om, ob), (nm, nb) = image(args.old), image(args.new)
        count = int(r[2])
        a = [(f, shape(instructions(md, om, f, 10))) for f in entries(om, ob, int(r[0], 16), count)]
        b = [(f, shape(instructions(md, nm, f, 10))) for f in entries(nm, nb, int(r[1], 16), count)]
        mapping = dict(lcs_pairs(a, b, key=lambda e: e[1]))
        print(f"old {len(a)} slots, new {len(b)}, paired {len(mapping)}")
        for s in (int(x) for x in r[3].split(",")):
            near = [(x - s, mapping[x] - x) for x in range(s - 3, s + 4) if x in mapping]
            print(f"slot {s:4} -> {mapping.get(s)}   shifts near {near}")
    elif args.command == "fields":
        md = disasm()
        (om, ob), (nm, nb) = image(args.old), image(args.new)
        got = collections.defaultdict(collections.Counter)
        for g in range(0, len(r), 3):
            count = int(r[g + 2])
            a = [(shape(instructions(md, om, f, 80)),) + tracked_offsets(instructions(md, om, f, 80), "rcx")
                 for f in entries(om, ob, int(r[g], 16), count)]
            b = [(shape(instructions(md, nm, f, 80)),) + tracked_offsets(instructions(md, nm, f, 80), "rcx")
                 for f in entries(nm, nb, int(r[g + 1], 16), count)]
            for i, j in lcs_pairs(a, b, key=lambda e: e[0]):
                if a[i][1] == b[j][1] and len(a[i][2]) == len(b[j][2]):
                    for x, y in zip(a[i][2], b[j][2]):
                        got[x][y] += 1
        for x in sorted(got):
            seen = got[x].most_common()
            print(f"{x:#7x} -> " + ", ".join(f"{y:#x}(+{y - x:#x})x{n}" for y, n in seen) + ("   SEVERAL" if len(seen) > 1 else ""))
    elif args.command == "args":
        md = disasm()
        n = int(r[3]) if len(r) > 3 else 300
        a = tracked_offsets(instructions(md, image(args.old)[0], int(r[0], 16), n, stop=("int3",)), r[2])
        b = tracked_offsets(instructions(md, image(args.new)[0], int(r[1], 16), n, stop=("int3",)), r[2])
        same = a[0][:len(b[0])] == b[0][:len(a[0])]
        print(f"{len(a[1])} / {len(b[1])} reads; mnemonics {'agree' if same else 'DIFFER: pair with care'}")
        for x, y in zip(a[1], b[1]):
            print(f"{x:#7x} -> {y:#7x}  {'same' if x == y else f'+{y - x:#x}'}")
    else:
        parser.error("unknown command " + args.command)


if __name__ == "__main__":
    main()
