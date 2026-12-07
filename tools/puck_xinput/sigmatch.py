#!/usr/bin/env python3
"""Find functions of a reference Zephyr ELF (symbols) in the Puck payload by masked byte signatures.

Usage: sigmatch.py name [name ...]
Masks 32-bit Thumb branches (BL / B.W / conditional B.W) and literal-pool loads' targets."""
import re, struct, sys

REF_BASE = 0x8000
ref = open('ref_text.bin', 'rb').read()
pl = open('../pl.bin', 'rb').read()
PL_BASE = 0x8000
syms = {}
for line in open('ref.nm'):
    p = line.split()
    if len(p) == 4 and p[2] in 'TtWw':
        syms[p[3]] = (int(p[0], 16) & ~1, int(p[1], 16))


def sig(addr, size):
    code = ref[addr - REF_BASE: addr - REF_BASE + size]
    pat = bytearray()
    mask = bytearray()
    i = 0
    while i < len(code):
        hw = struct.unpack_from('<H', code, i)[0]
        if (hw & 0xF800) in (0xF000, 0xF800, 0xE800) and i + 4 <= len(code):
            hw2 = struct.unpack_from('<H', code, i + 2)[0]
            if (hw & 0xF800) == 0xF000 and (hw2 & 0x8000):  # BL / B.W / Bcc.W
                pat += code[i:i + 4]
                mask += b'\x00\x00\x00\x00'
                i += 4
                continue
            pat += code[i:i + 4]
            mask += b'\xff' * 4
            i += 4
            continue
        # LDR rX,[pc,#imm] : wildcard nothing here, pool words handled below
        pat += code[i:i + 2]
        mask += b'\xff\xff'
        i += 2
    # wildcard 4-byte words that look like addresses (literal pools)
    for j in range(0, len(pat) - 3, 2):
        v = struct.unpack_from('<I', pat, j)[0]
        if (0x8000 <= v < 0x80000 or 0x20000000 <= v < 0x20020000) and (addr + j) % 4 == 0:
            mask[j:j + 4] = b'\x00' * 4
    return bytes(pat), bytes(mask)


def find(pat, mask):
    hits = []
    first = next((k for k in range(len(mask)) if mask[k]), 0)
    # anchor on a run of 4 unmasked bytes
    for k in range(len(mask) - 3):
        if mask[k:k + 4] == b'\xff' * 4:
            first = k
            break
    anchor = pat[first:first + 4]
    s = pl.find(anchor)
    while s >= 0:
        st = s - first
        if st >= 0 and st % 2 == 0 and st + len(pat) <= len(pl):
            ok = all((pl[st + k] == pat[k]) or not mask[k] for k in range(len(pat)))
            if ok:
                hits.append(PL_BASE + st)
        s = pl.find(anchor, s + 1)
    return hits


if __name__ == '__main__':
    for n in sys.argv[1:]:
        if n not in syms:
            print(n, 'no symbol')
            continue
        a, sz = syms[n]
        p, m = sig(a, sz)
        h = find(p, m)
        print(f'{n:32s} size {sz:4d} hits {[hex(x) for x in h][:6]}')
