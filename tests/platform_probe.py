"""Check F6 player and nearest-switch data in the packaged PE, including stacked floors."""
from pe_host import *
import struct


class Movement(C.Structure):
    _fields_ = [
        (name, C.c_uint32) for name in ("has_player", "has_switch", "buttons", "slot", "state", "player_mask")
    ] + [
        ("player32", C.c_int32 * 3), ("stick_x", C.c_int32), ("stick_y", C.c_int32),
        ("switch32", C.c_int32 * 3)
    ]


class Patch(C.Structure):
    _fields_ = [("pixels", C.c_uint32 * 12), ("movement", Movement)]


def set_scalar(name, number):
    C.c_uint32.from_address(symbols[name]).value = number


def write(offset, data):
    C.memmove(symbols["ram"] + offset, data, len(data))


def word(offset, number):
    write(offset, struct.pack(">I", number))


def movement(scan):
    pointer = call("trace_region_native", scan)
    assert pointer
    return Patch.from_address(pointer).movement


# Make the resident USA addresses refer to the appropriate test RAM pages.
tlb = (C.c_uint32 * 128).from_address(symbols["tlb"])
tlb[:4] = [0xe0000000, 2, ((4 << 20) >> 12 << 6) | 2, 0x7fe000]
set_scalar("scan_id", 10)
set_scalar("main_entered", 1)
call("cart_aspect", 4, 3)
call("cart_pad", 0x8000, -45, 60)
call("trace_region_arm", 32000, 32000)
assert not movement(10).has_player

# Place two switches above one another, another farther away, and an unrelated object.
player_pos, types_head, types, records, objects = 0x300100, 0x300200, 0x300300, 0x300500, 0x301000
word(0xfd190 + 0xe4, 0x80000000 | player_pos)
word(0x64a60, 0x80000000 | types_head)
write(types_head + 18, struct.pack(">H", 2))
word(types_head + 52, 0x80000000 | types)
write(types, b"\x12")
write(types + 96, b"\x10")
set_scalar("trace_record_count", 4)
set_scalar("trace_record_base", 0x80000000 | records)
for i, xyz in enumerate([(-10, 2, 0.25), (-10, 15, 0.25), (-20, 12, 0), (-10, 0, 0)]):
    record = records + 36 * i
    obj = objects + 64 * i
    write(record, bytes((3, 1, 1)))
    word(record + 8, 0x80000000 | obj)
    write(record + 16, struct.pack(">H", int(i == 3)))
    write(obj + 28, struct.pack(">fff", *xyz))

write(player_pos, struct.pack(">hhh", -320, 64, 8))
set_scalar("scan_id", 11)
call("trace_native_region")
m = movement(11)
assert (m.has_player, m.has_switch, m.slot, m.state, m.player_mask) == (1, 1, 0, 3, 1)
assert tuple(m.player32) == tuple(m.switch32) == (-320, 64, 8)
assert (m.buttons, m.stick_x, m.stick_y) == (0x8000, -45, 60)

write(player_pos, struct.pack(">hhh", -320, 479, 8))
call("cart_pad", 0, 1, -2)
set_scalar("scan_id", 12)
call("trace_native_region")
m = movement(12)
assert (m.slot, tuple(m.switch32), m.stick_x, m.stick_y) == (1, (-320, 480, 8), 1, -2)
assert (movement(11).slot, movement(11).stick_x) == (0, -45)

# Reject non-finite object coordinates and unmapped pointers.
write(objects + 64 + 28, struct.pack(">fff", float("nan"), 15, 0))
set_scalar("scan_id", 13)
call("trace_native_region")
assert movement(13).slot == 2
word(0xfd190 + 0xe4, 0x9fffffff)
set_scalar("scan_id", 14)
call("trace_native_region")
assert not movement(14).has_player and not movement(14).has_switch
call("trace_region_end")
set_scalar("scan_id", 15)
call("trace_native_region")
assert not call("trace_region_native", 15)
print("Signed position, mapped stick, stacked switches, delayed frames, invalid pointers and disarm passed.")
