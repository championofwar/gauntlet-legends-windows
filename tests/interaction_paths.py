"""Exercise verified USA interaction writes in the packaged Windows executable."""
from pe_host import *
import importlib.util,struct

# The harness starts cold; place the user's verified resident code, then enter
# just the actual store sequences with a controlled RAM-resident object.
mk=Path(__file__).resolve().parent.parent/'source'/'recomp'/'make_code_bin.py'
spec=importlib.util.spec_from_file_location('code_image',mk);image=importlib.util.module_from_spec(spec);spec.loader.exec_module(image)
code=image.segments(raw)['game'];ram=symbols['ram'];C.memmove(ram+0x400,code,len(code))
def setu(name,n):C.c_uint32.from_address(symbols[name]).value=n
def mem(off,data):C.memmove(ram+off,data,len(data))
def word(off,value):mem(off,value.to_bytes(4,'big'))
reg=(C.c_uint64*32).from_address(symbols['reg'])
setu('extra_cpu',0);setu('trace_game_active',1)
# Large direct test mapping of the resident E0 range for the level pointer.
tlb=(C.c_uint32*128).from_address(symbols['tlb']);tlb[0:4]=[0xe0000000,2,((4<<20)>>12<<6)|2,0x7fe000]
root,record,actor=0x80300000,0x80401000,0x80402000
word(0x64a68,root);mem((root&0x7fffff)+6,b'\x00\x01');word((root&0x7fffff)+32,record)
setu('main_entered',1)
def seq(pc,how):
    setu('pc',pc);setu('next',pc+4);setu('instructions',1);setu('delay_slot',0)
    assert not call('cart_slice',how),(hex(pc),value('stop_pc'))
def vi():
    regs=(C.c_uint32*14).from_address(symbols['vi']);regs[0]=2;regs[1]=0x500000;regs[2]=416;regs[3]=0;regs[6]=2
    setu('pc',0x80200000);setu('next',0x80200004);setu('instructions',0);setu('line',0);setu('delay_slot',0);word(0x200000,0)
    assert not call('cart_slice',1)
r=record&0x7fffff;mem(r,b'\x01\x00\x00')
vi()
for who in (1,2):
    reg[16]=record;reg[17]=actor;reg[6]=who
    seq(0x80069e0c,7);vi()
assert C.c_ubyte.from_address(ram+r+2).value==3
# A release through another writer is observed by the VI-level table comparison.
mem(r+2,b'\x00');vi()
for pc,ptr in ((0x800698c0,0x80403000),(0x800698e8,0x80404000)):
    reg[3]=ptr;word((ptr&0x7fffff)+60,0x400)
    seq(pc,3)
    assert C.string_at(ram+(ptr&0x7fffff)+60,4)==bytes.fromhex('00000402')
class Entry(C.Structure):
    _fields_=[('size',C.c_uint),('data',C.c_char*480)]
ring=(Entry*256).from_address(symbols['trace_lines'])
rows=[bytes(ring[i].data).decode().strip() for i in range(value('trace_head'))]
assert any('event=player_mask_write' in s and 'slot=0' in s and 'new=0x00000001' in s for s in rows),rows
assert any('event=player_mask_write' in s and 'new=0x00000003' in s for s in rows),rows
assert any('event=level_record' in s and 'old=0x00010304 new=0x00010004' in s for s in rows),rows
for side in ('left','right'):
    assert any('event=named_gate_'+side+'_flag' in s and 'old=0x00000400 new=0x00000402' in s for s in rows),rows
print('USA player-contact store detected players 1 and 2, sampled release, and both named gate-group writes.',len(rows),'rows.')
