"""Exercise the renderer's creation, fallback and shutdown paths under the PE host."""
from pe_host import *

assert '--two-threads' in sys.argv
call('raster_worker_stop')
imports={imp.name:imp.address for dll in pe.DIRECTORY_ENTRY_IMPORT for imp in dll.imports}
slot=C.c_void_p.from_address(imports[b'CreateThread'])
real=slot.value
slot.value=C.cast(lib.zero,C.c_void_p).value
assert not call('raster_worker_start')
call('raster_worker_stop')
slot.value=real
for i in range(24):
    assert call('raster_worker_start')==1
    assert call('raster_worker_start')==1
    call('raster_worker_stop')
print('Worker creation failure, restart and repeated shutdown passed')

if 'raster_start_lanes' in symbols:
    allowed=C.c_uint.in_dll(lib,'thread_creations_left')
    for available,expected in ((0,1),(1,2),(2,2),(3,4)):
        allowed.value=available
        assert call('raster_start_lanes',4)==expected
        call('raster_worker_stop')
    allowed.value=0xffffffff
    for limit,expected in ((1,1),(2,2),(3,2),(4,4)):
        assert call('raster_start_lanes',limit)==expected
        call('raster_worker_stop')
    print('Four-lane pool, partial creation failures and thread limits passed')
