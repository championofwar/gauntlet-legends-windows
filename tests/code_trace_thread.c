/* Native host adapter. Run in a fresh temporary directory. */
#define _POSIX_C_SOURCE 200809L
#include "../source/window.c"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
typedef struct {
    int type, fd, signalled;
    pthread_mutex_t lock;pthread_cond_t cond;pthread_t thread;
    unsigned (*entry)(void*);void *arg;
} TestHandle;
D stop_pc;
int QueryPerformanceCounter(int64_t *v){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);*v=(int64_t)t.tv_sec*1000000000+t.tv_nsec;return 1;}
int QueryPerformanceFrequency(int64_t *v){*v=1000000000;return 1;}
H GetForegroundWindow(void){return (H)1;}
D GetModuleFileNameW(H a,uint16_t *p,D n){p[0]='.';p[1]='/';p[2]='G';p[3]=0;return 3;}
void GetLocalTime(uint16_t *p){uint16_t t[]={2026,11,0,29,10,30,5,0};memcpy(p,t,sizeof t);}
int MessageBoxW(H h,W t,W title,D f){return 1;}
H CreateFileW(W wide,D a,D share,H sa,D disposition,D attrs,H temp){
    assert(a==4 && (share&1) && disposition==4);
    char name[100];unsigned i=0;while(wide[i]){name[i]=(char)wide[i];i++;}name[i]=0;
    TestHandle *h=calloc(1,sizeof(*h));h->fd=open(name,O_CREAT|O_APPEND|O_WRONLY,0600);assert(h->fd>=0);return h;
}
int WriteFile(H f,const void *p,D n,D *done,H o){ssize_t w=write(((TestHandle*)f)->fd,p,n);*done=w>0?w:0;return w>=0;}
H CreateEventW(H sa,int manual,int initial,W name){
    TestHandle *h=calloc(1,sizeof(*h));h->type=1;pthread_mutex_init(&h->lock,0);pthread_cond_init(&h->cond,0);return h;
}
int SetEvent(H handle){TestHandle *h=handle;pthread_mutex_lock(&h->lock);h->signalled=1;pthread_cond_signal(&h->cond);pthread_mutex_unlock(&h->lock);return 1;}
static void *run(void *handle){TestHandle *h=handle;h->entry(h->arg);return 0;}
H CreateThread(H sa,uintptr_t stack,unsigned (*entry)(void*),void *arg,unsigned flags,unsigned *id){
    TestHandle *h=calloc(1,sizeof(*h));h->type=2;h->entry=entry;h->arg=arg;assert(!pthread_create(&h->thread,0,run,h));return h;
}
unsigned WaitForSingleObject(H handle,unsigned ms){
    TestHandle *h=handle;if(h->type==2){assert(ms==~0u);pthread_join(h->thread,0);return 0;}
    struct timespec end;clock_gettime(CLOCK_REALTIME,&end);end.tv_nsec+=(long)ms*1000000;
    end.tv_sec+=end.tv_nsec/1000000000;end.tv_nsec%=1000000000;
    pthread_mutex_lock(&h->lock);int error=0;
    while(!h->signalled && !error)error=pthread_cond_timedwait(&h->cond,&h->lock,&end);
    h->signalled=0;pthread_mutex_unlock(&h->lock);return error==ETIMEDOUT?258:0;
}
int CloseHandle(H handle){TestHandle *h=handle;if(!h->type)close(h->fd);
    if(h->type==1){pthread_mutex_destroy(&h->lock);pthread_cond_destroy(&h->cond);}free(h);return 1;}
static void read_live(char *out,size_t capacity){FILE *f=fopen("Towerbound-code-trace.txt","rb");assert(f);size_t n=fread(out,1,capacity-1,f);out[n]=0;fclose(f);}
int main(void){
    char live[16384];assert(trace_start((H)1));trace_store(stop_pc,0xe0003628);trace_stage_set(TRACE_GUEST);
    trace_paint_event(stage_clock(),0);
    trace_interaction(CONTACT_MASK,0xe0069e24,0x80404000,3,0,1,5);
    for(int i=0;i<68;i++){
        struct timespec delay={.tv_nsec=33000000};nanosleep(&delay,0);trace_paint_event(stage_clock(),33);
        if(i==37){read_live(live,sizeof live);assert(strstr(live,"guest_hot=gl_idle") && strstr(live,"event=player_mask_write") && !strstr(live,"End of code trace"));}
    }
    trace_stop();read_live(live,sizeof live);assert(strstr(live,"state=LOW_FPS") && strstr(live,"--- End of code trace ---"));
    puts("Threaded trace was readable before game exit and recorded the low-FPS interval, real-time event and final boundary.");
}
