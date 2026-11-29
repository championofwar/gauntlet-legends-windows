"""Check that a displayed image is compared to its own VI, also after the next VI arrives."""
from pe_host import *
import struct
def u(k,v):C.c_uint32.from_address(symbols[k]).value=v
def scan(k,col):
    vi=(C.c_uint32*14).from_address(symbols['vi']);vi[0]=2;vi[1]=0x500000;vi[2]=416;vi[3]=0;vi[6]=2
    C.memmove(symbols['ram']+0x500000,struct.pack('>H',col)*(416*220),416*220*2)
    u('pc',0x80200000);u('next',0x80200004);u('instructions',k*2048);u('line',0);u('delay_slot',0)
    C.memmove(symbols['ram']+0x200000,bytes(4),4)
    assert not call('cart_slice',1)
    return value('scan_id')
class Patch(C.Structure):
    _fields_=[(k,C.c_uint32) for k in ['scan','width','x','y','rgb','hash','lit','owner','texture','format','cycle','material']]
u('extra_cpu',0)
call('trace_region_arm',32768,32768)
a=scan(1,0xf801);call('cart_picture',symbols['picture']);assert value('trace_presented_scan')==a
b=scan(2,0x0001)
p1=Patch.from_address(call('trace_region_native',a));p2=Patch.from_address(call('trace_region_native',b))
assert p1.rgb==0xff0000 and p1.lit==9 and p2.rgb==0 and p2.lit==0 and p1.hash!=p2.hash
assert value('trace_presented_scan')==a  # no output for b has been presented yet
call('cart_picture',symbols['picture']);assert value('trace_presented_scan')==b
call('trace_region_arm',8192,10000);assert not call('trace_region_native',a)
p=Patch.from_address(call('trace_region_native',b));assert (p.x,p.y)==(52,33)
call('trace_region_end');c=scan(3,0xffff);assert not call('trace_region_native',c)
print('Native/output identity, delayed presentation, red versus black, retargeting, and disarm verified.')
