/* Use the same 8 ms waveOut buffers with both smooth and delayed deliveries. */
#define main startup_queue_case
#include "audio_queue.c"
#undef main
#include <assert.h>

enum { RATE=24000, FRAMES=192 };
static unsigned char pcm[4*FRAMES];
static void submit_after(unsigned ms){
    audio_clock+=ms;
    consume(4*(RATE/1000)*ms);
    audio_submit(pcm,sizeof pcm,RATE);
}
int main(void){
    assert(audio_video_reserve_ms()==0);
    do{audio_submit(pcm,sizeof pcm,RATE);}while(priming);
    assert(audio_video_reserve_ms()==0);
    for(unsigned i=0;i<100;i++)submit_after(i%2?15:1);
    assert(audio_video_reserve_ms()==40 && audio_dropouts()==0);

    audio_clock+=60;
    consume(4*(RATE/1000)*60);
    unsigned stall=audio_video_reserve_ms();
    assert(stall>=128);
    audio_submit(pcm,sizeof pcm,RATE);
    assert(audio_video_reserve_ms()>=128);
    for(unsigned i=0;i<260;i++)submit_after(8);
    assert(audio_video_reserve_ms()==40 && audio_dropouts()==0);

    submit_after(350);
    assert(priming && audio_video_reserve_ms()==0 && audio_dropouts()==1);
    audio_close();
    assert(audio_video_reserve_ms()==0);
    puts("Startup, regular writes, late write, peak ageing, rebuffer and close passed.");
}
