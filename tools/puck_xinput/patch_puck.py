#!/usr/bin/env python3
"""Add sc26re XInput (1 Xbox 360 pad in place of the CDC debug console) to Valve's Puck
firmware PROTEUS_FW_6AC6869B, stock or already patched by the sc26re patcher (poll rate,
keyboard, mouse buttons: those bytes are not touched here).

usage: patch_puck.py in.fw out.fw [blob.bin]"""
import struct
import sys
import zlib

BASE = 0x8000
PROTEUS_MAGIC = 0x2E795631
PAYLOAD_LEN = 0x2A37C          # 6AC6869B
BLOB_AT = 0x32380
RAM_TOP_OLD, RAM_TOP_NEW = 0x2001FF00, 0x2001FC00

# code and data of Valve's image this patch relies on: (address, expected bytes)
CHECKS = [
    (0x1FC1A, '2de9f041'),            # usbd_add_descriptor (push)
    (0x1FAE8, '70b50446'),            # usbd_device_set_bcd_device
    (0x2011A, 'f8b50546'),              # usbd_msg_register_cb
    (0x200C6, '43689869f2f745ba'),              # usbd_ep_buf_alloc
    (0x200CE, '70b591f9'),              # usbd_ep_enqueue
    (0x0FFBC, '70b50d4c'),              # net_buf_unref
    (0x1F9CC, '30b48488'),              # net_buf_simple_add_mem
    (0x235D0, '38b53022'),              # k_work_init_delayable
    (0x1ABB8, '01460148'),        # k_work_schedule: mov r1,r0; ldr r0,=k_sys_work_q
    (0x0C650, '08b50446'),        # sys_reboot
    (0x0E1B4, '07b50948'),        # shell on CDC SYS_INIT (enable_shell_uart)
    (0x0FAA0, '0148006870470000'),  # __aeabi_read_tp
    (0x0FE2C, '00ff0120'),        # libc heap end literal 0x2001ff00
    (0x18E5C, '06f0ddfe'),              # bl usbd_add_descriptor (USB 2.0 extension)
    (0x2419C, 'b5e10000'),        # init table entry: enable_shell_uart
    (0xA472, '412815f80820'),     # radio report filter: cmp r0,#0x41 ; ldrb.w r2,[r5,r8]
    (0xA44E, 'b078a0f16003'),     # ... ldrb r0,[r6,#2] (report ID) ; sub.w r3,r0,#0x60
    (0xA366, '15f80830'),         # ... next TLV: ldrb.w r3,[r5,r8]
    (0xB3A0, 'f0b500f5'),         # host output report -> controller (haptics app data)
    (0x31698, '447c0200'),        # .data image: usbd_class_data "cdc_acm_0" -> name
    (0x316A0, 'c0930020'),        # ... -> api (RAM 0x200093c0)
    (0x316A4, '00000000'),        # ... -> v_reqs
]


def bw(src, dst):
    b = bytearray(bl(src, dst))
    hw2 = struct.unpack_from('<H', b, 2)[0] & ~0x4000  # BL (11x1) -> B.W T4 (10x1)
    struct.pack_into('<H', b, 2, hw2)
    return bytes(b)


def bl(src, dst):
    off = dst - (src + 4)
    assert -(1 << 24) <= off < (1 << 24) and off % 2 == 0
    s = 1 if off < 0 else 0
    off &= (1 << 25) - 1
    i1 = (off >> 23) & 1
    i2 = (off >> 22) & 1
    imm10 = (off >> 12) & 0x3FF
    imm11 = (off >> 1) & 0x7FF
    j1 = (~i1 ^ s) & 1
    j2 = (~i2 ^ s) & 1
    hw1 = 0xF000 | (s << 10) | imm10
    hw2 = 0xD000 | (j1 << 13) | (j2 << 11) | imm11
    return struct.pack('<HH', hw1, hw2)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    blob = open(sys.argv[3] if len(sys.argv) > 3 else 'blob.bin', 'rb').read()
    f = bytearray(open(src, 'rb').read())
    hdr, pl = f[:32], bytearray(f[32:])
    magic, ln, crc = struct.unpack_from('<III', hdr)
    assert magic == PROTEUS_MAGIC, 'not a Puck firmware'
    assert ln == len(pl) and zlib.crc32(pl) & 0xFFFFFFFF == crc, 'bad length / CRC'
    if ln != PAYLOAD_LEN:
        sys.exit(f'payload length {ln:#x}: only PROTEUS_FW_6AC6869B ({PAYLOAD_LEN:#x}) is supported'
                 + (' (already has XInput?)' if ln > PAYLOAD_LEN else ''))

    def at(a, n):
        return bytes(pl[a - BASE:a - BASE + n])

    for a, exp in CHECKS:
        if exp is not None:
            got = at(a, len(exp) // 2).hex()
            assert got == exp, f'{a:#x}: {got} != {exp} (different Puck firmware?)'
    assert at(0x18E5C, 4) == bl(0x18E5C, 0x1FC1A), 'usbd_add_descriptor call site moved'
    # blob entry table: boot_init, add_desc_hook, state, "XIN1"/"XIN2", tlv_tramp (XIN2)
    e_boot, e_hook, e_state, tag = struct.unpack_from('<IIII', blob, 0)
    assert tag in (0x58494E31, 0x58494E32) and all(BLOB_AT < x < BLOB_AT + len(blob) for x in (e_boot, e_hook, e_state))
    assert e_boot & 1 and e_hook & 1
    e_tlv = struct.unpack_from('<I', blob, 16)[0] if tag == 0x58494E32 else 0
    if tag == 0x58494E32:
        assert e_tlv & 1 and BLOB_AT < e_tlv < BLOB_AT + len(blob)

    # 1. SYS_INIT: shell on the CDC console -> xi_boot_init (starts the shell itself in fallback)
    struct.pack_into('<I', pl, 0x2419C - BASE, e_boot)
    # 2. after Valve's USB 2.0 extension descriptor: the MS OS 2.0 one, bcdDevice, guard
    pl[0x18E5C - BASE:0x18E5C - BASE + 4] = bl(0x18E5C, e_hook & ~1)
    # 3. libc heap 768 bytes shorter: RAM for the blob
    struct.pack_into('<I', pl, 0xFE2C - BASE, RAM_TOP_NEW)
    # 4. radio report 0x70 -> the XInput pad
    if e_tlv:
        pl[0xA472 - BASE:0xA472 - BASE + 6] = bw(0xA472, e_tlv & ~1) + b'\x00\xbf'
    # 5. the blob after the image
    pl += b'\xff' * (BLOB_AT - BASE - len(pl))
    pl += blob
    struct.pack_into('<II', hdr, 4, len(pl), zlib.crc32(pl) & 0xFFFFFFFF)
    open(dst, 'wb').write(hdr + pl)
    print(f'{dst}: payload {len(pl)} bytes, blob {len(blob)} bytes at {BLOB_AT:#x}, crc {zlib.crc32(pl) & 0xFFFFFFFF:#010x}')


if __name__ == '__main__':
    main()
