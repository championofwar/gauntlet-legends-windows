"""Replay the two-lift contact in the second Castle portal using the player's USA ROM."""
import math
import os
import struct
from pe_host import *

PLAYER = 0xe00fd190
AREA = 0xe006ca58
ram = symbols["ram"]


def address(guest):
    offset = call("physical", guest) & 0xffffffff
    assert offset < 0x800000
    return ram + offset


def read(guest, fmt):
    size = struct.calcsize(">" + fmt)
    return struct.unpack(">" + fmt, C.string_at(address(guest), size))


def write(guest, fmt, *values):
    data = struct.pack(">" + fmt, *values)
    C.memmove(address(guest), data, len(data))


def word(guest):
    return read(guest, "I")[0]


def send(scans, x=0, y=0):
    end = value("scan_id") + scans
    call("cart_pad", 0, x, y)
    while value("scan_id") < end:
        assert call("cart_slice", 16000) == 0


def set_player(x, y, z):
    write(word(PLAYER + 0xc4) + 0x24, "fff", x, y, z)
    write(word(PLAYER + 0xe4), "hhh", *(round(v * 32) for v in (x, y, z)))


def player_position():
    return read(word(PLAYER + 0xc4) + 0x24, "fff")


def record(slot):
    return table + 36 * slot


def switch_position(slot):
    return read(word(record(slot) + 8) + 28, "fff")


def press_prior(slot):
    x, y, z = switch_position(slot)
    set_player(x, y - .13, z)
    send(40)
    assert read(record(slot), "B")[0] == 4
    send(325)


def approach(verbose=False):
    for scan in range(155):
        x, _, z = player_position()
        tx, _, tz = switch_position(0)
        dx, dz = tx - x, tz - z
        m = read(0xe0128cc0 + 0x64, "12f")
        length = max(.001, math.hypot(dx, dz))
        sx = round(36 * (m[0] * dx + m[2] * dz) / (length * math.hypot(m[0], m[2])))
        sy = round(36 * (m[6] * dx + m[8] * dz) / (length * math.hypot(m[6], m[8])))
        send(1, sx, sy)
        if read(record(0), "B")[0] == 4:
            if verbose:
                print("Switch activated after", scan + 1, "scans", flush=True)
            return True
    return False


def start_on_lift():
    send(1010)
    set_player(-47, 51 / 32, 408 / 32)
    send(125)
    assert read(record(0), "B")[0] == 1


def isolated(test):
    child = os.fork()
    if child == 0:
        try:
            test()
        except BaseException:
            import traceback
            traceback.print_exc()
            os._exit(1)
        os._exit(0)
    assert os.waitpid(child, 0)[1] == 0


call("cart_aspect", 1920, 1080)
C.c_uint32.from_address(symbols["hd_height"]).value = 1440
redirected = False
while (scan := value("scan_id")) < 4150:
    x = y = buttons = 0
    if 240 <= scan < 1580 and scan % 60 < 5:
        buttons = 0x1000 if scan // 60 % 3 == 0 else 0x8000
    if 2110 <= scan < 2540 and scan % 45 < 5:
        buttons = 0x8000
    if 2560 <= scan < 3160:
        x = y = 55
    elif 3160 <= scan < 3335:
        y = 80
    elif 3335 <= scan < 3455:
        x = y = -55
    elif 3455 <= scan < 3506:
        x = -80
    elif 3506 <= scan < 3512:
        buttons = 0x8000
    if scan > 2700 and not redirected and read(AREA, "II") == (3, 0):
        write(AREA, "II", 0, 1)
        redirected = True
    call("cart_pad", buttons, x, y)
    assert call("cart_slice", 120000) == 0

root = word(0xe0064a68)
table = word(root + 32)
assert redirected and read(root + 6, "H")[0] == 46
stock = "--stock" in sys.argv
vertices = word(0xe012a664)
expected_x = -1399 if stock else -1421
assert all(read(vertices + 6 * i, "h")[0] == expected_x for i in range(905, 909))


def raised():
    press_prior(9)
    start_on_lift()
    assert switch_position(0)[1] > 7
    assert not approach()
    print("Raised pedestal stayed inaccessible from the lowered lift", flush=True)


isolated(raised)
press_prior(1)
press_prior(9)
start_on_lift()
assert 1 < switch_position(0)[1] < 1.2


def check_aspect(w, h, resolution):
    call("cart_aspect", w, h)
    C.c_uint32.from_address(symbols["hd_height"]).value = resolution
    assert approach(verbose=True) != stock
    print("Verified", (w, h), "world height", resolution, "stock", stock, flush=True)


isolated(lambda: check_aspect(1920, 1080, 1440))
isolated(lambda: check_aspect(640, 480, 0))
