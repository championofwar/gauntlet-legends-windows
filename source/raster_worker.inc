/* Global draw state is immutable until both threads finish this batch. */
extern void *CreateEventW(void*,int,int,const uint16_t*);
extern void *CreateThread(void*,uintptr_t,unsigned (*)(void*),void*,unsigned,unsigned*);
extern int SetEvent(void*),CloseHandle(void*);
extern unsigned WaitForSingleObject(void*,unsigned);
enum { BATCH_LIMIT=32, MAX_WORKERS=3 };
typedef struct {
    void *ready,*finished,*thread;
    unsigned state,done,lane,lanes;
} __attribute__((aligned(64))) RasterWorker;
static RasterWorker workers[MAX_WORKERS];
static unsigned worker_count;
static RasterRows row_batch[BATCH_LIMIT];
static U batch_count,batch_pixels;
U split_batches,wide_batches,split_triangles;

static void run_batch(unsigned lane,unsigned lanes){
    for(U i=0;i<batch_count;i++){
        const RasterRows *job=&row_batch[i];
        /* All workers use absolute screen rows, even when triangles overlap. */
        int first=job->y0+((lane-(unsigned)job->y0)&(lanes-1));
        raster_rows(job,first,job->y1,(int)lanes);
    }
}
enum { PARKED, POLLING, DRAW, DRAWING, EXIT };

static int dispatch_rows(RasterWorker *worker,unsigned lanes){
    worker->lanes=lanes;
    __atomic_store_n(&worker->done,0,__ATOMIC_RELAXED);
    if(__atomic_exchange_n(&worker->state,DRAW,__ATOMIC_ACQ_REL)!=PARKED)return 1;
    if(SetEvent(worker->ready))return 1;
    unsigned expected=DRAW;
    return !__atomic_compare_exchange_n(&worker->state,&expected,PARKED,0,
                                        __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
static void wait_for_rows(RasterWorker *worker){
    for(int i=0;i<256;i++){
        if(__atomic_load_n(&worker->done,__ATOMIC_ACQUIRE))return;
        __builtin_ia32_pause();
    }
    while(!__atomic_load_n(&worker->done,__ATOMIC_ACQUIRE))
        WaitForSingleObject(worker->finished,0xffffffffu);
}
static unsigned raster_worker(void *arg){
    RasterWorker *worker=arg;
    for(;;){
        unsigned state=__atomic_load_n(&worker->state,__ATOMIC_ACQUIRE);
        if(state==EXIT)break;
        if(state==DRAW && __atomic_compare_exchange_n(&worker->state,&state,DRAWING,0,
                                                      __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
            run_batch(worker->lane,worker->lanes);
            __atomic_store_n(&worker->state,POLLING,__ATOMIC_RELEASE);
            __atomic_store_n(&worker->done,1,__ATOMIC_RELEASE);
            SetEvent(worker->finished);
        }
        for(int i=0;i<512 && __atomic_load_n(&worker->state,__ATOMIC_ACQUIRE)==POLLING;i++)
            __builtin_ia32_pause();
        unsigned expected=POLLING;
        __atomic_compare_exchange_n(&worker->state,&expected,PARKED,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
        if(__atomic_load_n(&worker->state,__ATOMIC_ACQUIRE)==PARKED)
            WaitForSingleObject(worker->ready,0xffffffffu);
    }
    return 0;
}
static void stop_worker(RasterWorker *worker){
    if(worker->thread){
        if(__atomic_exchange_n(&worker->state,EXIT,__ATOMIC_ACQ_REL)==PARKED)
            SetEvent(worker->ready);
        WaitForSingleObject(worker->thread,0xffffffffu);
        CloseHandle(worker->thread);
    }
    if(worker->ready)CloseHandle(worker->ready);
    if(worker->finished)CloseHandle(worker->finished);
    *worker=(RasterWorker){0};
}
void raster_worker_stop(void){
    while(worker_count)stop_worker(&workers[--worker_count]);
}
unsigned raster_start_lanes(unsigned limit){
    if(worker_count)return worker_count+1;
    unsigned target=limit>=4?4:limit>=2?2:1;
    while(worker_count+1<target){
        RasterWorker *worker=&workers[worker_count];
        worker->lane=worker_count+1;
        worker->ready=CreateEventW(0,0,0,0);
        worker->finished=CreateEventW(0,0,0,0);
        if(worker->ready && worker->finished)
            worker->thread=CreateThread(0,0,raster_worker,worker,0,0);
        if(!worker->thread){
            stop_worker(worker);
            /* Two lanes are still useful if the four-lane pool is incomplete. */
            if(worker_count==2)stop_worker(&workers[--worker_count]);
            break;
        }
        worker_count++;
    }
    return worker_count+1;
}
int raster_worker_start(void){return raster_start_lanes(2)>1;}
static int intersects(uint64_t a,uint64_t end_a,uint64_t b,uint64_t end_b){
    return a<end_b && b<end_a;
}
static int independent_rows(void){
    /* Keep feedback textures and overlapping colour/depth images in draw order. */
    uint64_t span=2ull*width*220,ce=buffer+span,ze=zbuffer+span;
    if(width!=416 || ce>sizeof(ram) || ze>sizeof(ram) || (buffer&1) || (zbuffer&1))return 0;
    if(intersects(buffer,ce,zbuffer,ze))return 0;
    if(!texture_on)return 1;
    if(uses_tile_pair(triangle_tile))return 0; /* Second tile may read the active target. */
    const Tile *t=&tiles[triangle_tile];
    U xmax=t->ms?(1u<<t->ms)-1:t->w>0?(U)t->w-1:0;
    U ymax=t->mt?(1u<<t->mt)-1:t->h>0?(U)t->h-1:0;
    U stride=load_stride[t->bank]?load_stride[t->bank]:t->line*(t->size==3?2:1);
    uint64_t begin=tex_base[t->bank];
    uint64_t end=begin+(uint64_t)ymax*stride+(((uint64_t)xmax<<t->size)>>1)+4;
    return end<=sizeof(ram) && !intersects(begin,end,buffer,ce) && !intersects(begin,end,zbuffer,ze);
}

enum { MIN_BATCH_PIXELS=8192, WIDE_BATCH_PIXELS=65536 };
static void flush_rows(void){
    if(!batch_count)return;
    unsigned lanes=1;
    if(worker_count && batch_pixels>=MIN_BATCH_PIXELS)lanes=2;
    if(worker_count==MAX_WORKERS && batch_pixels>=WIDE_BATCH_PIXELS)lanes=4;
    unsigned active=0;
    for(unsigned i=1;i<lanes;i++){
        if(dispatch_rows(&workers[i-1],lanes))active|=1u<<i;
    }
    for(unsigned i=0;i<lanes;i++){
        if(!(active&(1u<<i)))run_batch(i,lanes);
    }
    int64_t begin=0;
    for(unsigned i=1;i<lanes;i++){
        RasterWorker *worker=&workers[i-1];
        if((active&(1u<<i)) && !__atomic_load_n(&worker->done,__ATOMIC_ACQUIRE)){
            if(!begin)begin=profile_clock();
            unsigned previous=trace_stage_enter(TRACE_RASTER_WAIT);
            wait_for_rows(worker);
            trace_stage_set(previous);
        }
    }
    if(begin)worker_wait_ticks+=profile_clock()-begin;
    if(active){
        split_triangles+=batch_count;
        split_batches++;
        if(active==14)wide_batches++;
    }
    batch_count=batch_pixels=0;
}
static int draw_target_overlap(U addr,U bytes){
    uint64_t end=(uint64_t)addr+bytes,span=2ull*width*220;
    return intersects(addr,end,buffer,buffer+span) || intersects(addr,end,zbuffer,zbuffer+span);
}
