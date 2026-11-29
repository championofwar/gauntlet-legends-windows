/* Exercise the wall-clock observer, same-scan report and queue without Windows. */
#include "../source/window.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int64_t tick=1000000;
static char text[65536];
static unsigned used;
int QueryPerformanceCounter(int64_t *v){*v=tick;return 1;}
int QueryPerformanceFrequency(int64_t *v){*v=1000000;return 1;}
int WriteFile(H file,const void *buf,D size,D *done,H o){
    assert(used+size<sizeof text);memcpy(text+used,buf,size);used+=size;text[used]=0;*done=size;return 1;
}
D stop_pc;
unsigned trace_presented_scan;
static TracePatch native;
const TracePatch *trace_region_native(unsigned scan){return scan && scan==native.scan?&native:0;}
void trace_region_end(void){}
int SetWindowTextW(H hwnd,W title){return 1;}
static void samples(unsigned n){
    for(unsigned i=0;i<n;i++)trace_take_sample(TRACE_GUEST,0x80003628,1,55,10);
}
int main(void){
    assert(trace_lookup(0xe0000360)==TRACE_UNMAPPED);
    assert(trace_lookup(0xe0003628)==trace_lookup(0x80003628));
    assert(trace_lookup(0xe0003630)==TRACE_UNMAPPED);
    TraceCounts before={.paints=1};trace_paints=31;trace_file=(H)1;trace_game_active=1;
    trace_clear_window();samples(100);trace_report(2000000,1000000,1000000,1000000,&before,0);
    assert(strstr(text,"state=LOW_FPS fps=30") && strstr(text,"guest_hot=gl_idle/100@0x80003628"));
    used=0;trace_paints+=60;samples(99);trace_take_sample(TRACE_PAINT,0,1,10,15);
    trace_max_gap=85;trace_report(3000000,1000000,2000000,1000000,&before,0);
    assert(strstr(text,"state=HITCH fps=60") && strstr(text,"win_paint=1") && strstr(text,"queue_min_ms=10"));
    used=0;trace_paints+=30;trace_take_sample(TRACE_WAIT,0,0,70,10);
    trace_report(4000000,1000000,3000000,1000000,&before,0);
    assert(strstr(text,"state=background"));
    used=0;trace_epoch=tick;for(unsigned i=0;i<TRACE_RING+7;i++)trace_interaction(CONTACT_MASK,0xe0069e24,0x80543210,i,0,1,8);
    trace_drain();assert(strstr(text,"event=player_mask_write") && strstr(text,"trace_events_lost=7"));
    used=0;bitmap.w=416;bitmap.h=-220;native=(TracePatch){.scan=92,.width=416,.x=250,.y=70,.rgb=0xff6600,.lit=9};
    native.movement=(TraceMovement){.has_player=1,.has_switch=1,.slot=4,.state=3,.player_mask=1,
        .buttons=0x8000,.stick_x=-72,.stick_y=24,.player32={-320,63,8},.switch32={-328,32,9}};
    trace_probe_end=tick+12000000;trace_probe_next=0;trace_presented_scan=92;
    trace_probe_tick((H)1);trace_drain();
    assert(strstr(text,"pair=same_scan native_rgb=FF6600 output_rgb=000000") && strstr(text,"native_lit=9 output_lit=0"));
    assert(strstr(text,"stick=-72,24 buttons=0x8000 p1_xyz32=-320,63,8 nearest_switch=4 switch_xyz32=-328,32,9 switch_state=3 switch_player_mask=0x01"));
    used=0;tick+=130000;trace_presented_scan=91;trace_probe_tick((H)1);trace_drain();
    assert(strstr(text,"pair=unavailable") && !strstr(text,"native_rgb=") && !strstr(text,"p1_xyz32="));
    puts("30 FPS, transient hitch, background, symbol bounds, ring overflow, exact-scan effect comparison and missing pairs passed.");
}
