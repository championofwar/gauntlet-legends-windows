"""Run framebuffer fades through the packaged PE's real display-list parser."""
from pe_host import *
from struct import pack, unpack

ram = symbols['ram']
target, depth, dl, image, palette_addr = 0x200000, 0x240000, 0x280000, 0x281000, 0x282000
original_owner = 3999
background = 0x003f
width = 416
fade_mode = 0x01504a70
opaque_mode = 0xc8112230

def write(offset, data):
    C.memmove(ram + offset, data, len(data))

def word16(buffer, pixel):
    return unpack('>H', C.string_at(ram + buffer + pixel*2, 2))[0]

def draw(primitive, mode, fog, alpha, hd):
    x, y = 4, 1
    offset = y * width + x
    C.c_uint32.from_address(symbols['hd_height']).value = hd
    write(target + offset*2, pack('>H', background))
    write(depth + offset*2, b'\xff\xff')
    owner = C.c_uint16.from_address(symbols['owners'] + (target//2 + offset)*2)
    owner.value = original_owner
    cmds = [(0xff10019f, target), (0xfe000000, depth), (0xe3000a01, 1 << 20),
            (0xe200001c, mode), (0xf8000000, 0x12345600 | fog), (0xd9ffffff, 1)]
    if primitive == 'ci4':
        write(image, b'\x00'*64)
        write(palette_addr, pack('>H', 0xf801 if alpha else 0xf800))
        cmds += [(0xfd100000, palette_addr), (0xf5000100, 7<<24), (0xf0000000, 7<<24),
                 (0xfd500000, image), (0xf5500000, 7<<24), (0xf3000000, 7<<24),
                 (0xf5400200, 0x00008020), (0xf2000000, 0x0000c00c)]
    else:
        write(image, bytes((255, 0, 0, alpha)))
        cmds += [(0xfd180000, image), (0xf5180200, 0), (0xf4000000, 0), (0xf2000000, 0)]
    cmds += [(0xfcffffff, 0xfffcf238), (0xd7000002, 0xffffffff)]
    if primitive == 'rect':
        cmds += [(0xe4014008, 0x00010004), (0xe1000000, 0), (0xf1000000, 0)]
    else:
        verts = b''.join(pack('<10fI', px, py, 0, 1, 0, 0, 0, 0, 0, 2, 0xffffffff)
                         for px, py in ((0, 0), (20, 0), (0, 16)))
        C.memmove(symbols['vertices'], verts, len(verts))
        cmds += [(0x05000204, 0)]
    cmds.append((0xdf000000, 0))
    write(dl, b''.join(pack('>II', *op) for op in cmds))
    assert call('timed_draw_list', dl) == 1
    actual = word16(target, offset)
    opacity = (alpha*fog + 127)//255 if mode==fade_mode else alpha
    expected = ((opacity>>3)<<11) | (((255-opacity)>>3)<<1) | 1
    assert actual==expected, (primitive, mode, fog, alpha, hd, hex(actual), hex(expected))
    if primitive!='rect':
        assert word16(depth, offset)==(32760 if alpha else 65535)
    if hd:
        tag = value('triangle_id') if primitive!='rect' else 0
        expected_owner = original_owner if not opacity else (tag if opacity==255 else 0)
        assert owner.value==expected_owner, (primitive, fog, alpha, owner.value, expected_owner)
        if primitive!='rect':
            recorded = C.c_uint32.from_address(symbols['hd_triangles'] + 192*tag + 96).value
            assert recorded==(0 if mode==fade_mode and fog<255 else tag)

cases=0
for hd in (0,1440):
    for mode in (fade_mode,opaque_mode):
        for fog in (0,64,128,192,255):
            for primitive in ('rect','rgba','ci4'):
                for alpha in ((0,255) if primitive=='ci4' else (0,96,255)):
                    draw(primitive,mode,fog,alpha,hd)
                    cases+=1
print(cases, 'fog-blend, ordinary material, depth and HD ownership checks passed.')
