/* Exercise the presentation decision with a different source image every VI. */
#include "../source/runtime.c"
#include <assert.h>
#include <stdio.h>

static unsigned reserve;
int trace_game_active;
void trace_interaction(unsigned kind,unsigned pc_value,unsigned object,unsigned index,
                       unsigned before,unsigned after,unsigned scan){assert(0);}
unsigned audio_video_reserve_ms(void){return reserve;}
static void check_retraces(int queued,unsigned expected){
    unsigned before=scan_id,held=cart_held_frames();
    for(unsigned i=0;i<60;i++){
        vi[1]=0x400000+(i&1)*0x40000;
        ram[vi[1]]=i;
        cart_audio_priority(queued,160);
        unsigned old=scan_id;
        video_retrace();
        if(scan_id!=old)assert(scanout[0]==i);
    }
    assert(scan_id-before==expected);
    assert(cart_held_frames()-held==60-expected);
}
int main(void){
    vi[0]=2;vi[2]=416;
    check_retraces(160,60);
    reserve=0;
    check_retraces(60,30);
    reserve=40;
    check_retraces(60,60);
    check_retraces(26,30);
    check_retraces(48,30);
    check_retraces(56,60);
    reserve=140;
    check_retraces(60,30);
    check_retraces(160,60);
    assert(guest_origin_changes==8*60);
    puts("Verified alternating buffers, half-rate emergency pacing and recovery.");
}
