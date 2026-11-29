/* Wall-clock samples of the game thread. Only the observer touches the file
   and the symbol histogram. No game memory or audio data is recorded. */
extern H CreateEventW(H,int,int,W),CreateThread(H,uintptr_t,unsigned (*)(void*),void*,unsigned,unsigned*);
extern unsigned WaitForSingleObject(H,unsigned);
extern int SetEvent(H);
extern unsigned cart_held_frames(void);
unsigned code_trace_stage;
static H trace_file,trace_thread,trace_quit,trace_window;
static int trace_io_failed;
int trace_game_active;
static int64_t trace_epoch;
static unsigned trace_paints,trace_max_gap,trace_game_swaps,trace_scans,trace_holds;
static unsigned trace_gpu_submits,trace_gpu_deferred,trace_underruns,trace_world_h;
static int trace_queue=-1;
static int64_t trace_last_paint;
#define trace_read(v) __atomic_load_n(&(v),__ATOMIC_RELAXED)
#define trace_store(v,x) __atomic_store_n(&(v),(x),__ATOMIC_RELAXED)
static void trace_publish(int queue){
    trace_store(trace_game_swaps,guest_origin_changes);
    trace_store(trace_scans,cart_scan_id());
    trace_store(trace_holds,cart_held_frames());
    trace_store(trace_gpu_submits,gpu_submissions);
    trace_store(trace_gpu_deferred,gpu_deferred);
    trace_store(trace_underruns,audio_dropouts());
    trace_store(trace_world_h,cart_output_height());
    trace_store(trace_queue,queue);
}
static void trace_paint_event(int64_t now,unsigned gap){
    unsigned prior=trace_read(trace_max_gap);
    while(gap>prior && !__atomic_compare_exchange_n(&trace_max_gap,&prior,gap,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED)){}
    trace_store(trace_last_paint,now);
    __atomic_add_fetch(&trace_paints,1u,__ATOMIC_RELAXED);
}
typedef struct {unsigned begin,end;const char *name;} TraceSymbol;
static const TraceSymbol trace_symbols[]={
#include "trace_symbols.inc"
};
enum { TRACE_UNMAPPED=sizeof(trace_symbols)/sizeof(*trace_symbols) };
static unsigned trace_lookup(unsigned pc_value){
    if((pc_value&0xffe00000u)==0x80000000u)pc_value=(pc_value&0x1fffffu)|0xe0000000u;
    unsigned lo=0,hi=TRACE_UNMAPPED;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        if(pc_value<trace_symbols[mid].begin)hi=mid;
        else if(pc_value>=trace_symbols[mid].end)lo=mid+1;
        else return mid;
    }
    return TRACE_UNMAPPED;
}
static const char *const trace_stages[TRACE_STAGE_COUNT]={
    " ui="," input="," guest="," display_list="," raster_wait="," rsp_audio=",
    " audio_out="," scanout="," video_output="," win_paint="," scheduler_wait="," pak_save="
};
typedef struct {
    unsigned phases[TRACE_STAGE_COUNT],hits[TRACE_UNMAPPED+1],last_pc[TRACE_UNMAPPED+1];
    unsigned samples,foreground,max_sample_gap;
    int min_queue;
} TraceWindow;
static TraceWindow trace_bucket;
typedef struct {unsigned paints,swaps,scans,holds,submits,deferred,underruns;} TraceCounts;
static TraceCounts trace_counts(void){
    return (TraceCounts){trace_read(trace_paints),trace_read(trace_game_swaps),trace_read(trace_scans),
        trace_read(trace_holds),trace_read(trace_gpu_submits),trace_read(trace_gpu_deferred),trace_read(trace_underruns)};
}
static void trace_take_sample(unsigned stage,unsigned guest_pc,int foreground,int queue,unsigned gap){
    trace_bucket.samples++;
    trace_bucket.foreground+=foreground!=0;
    if(gap>trace_bucket.max_sample_gap)trace_bucket.max_sample_gap=gap;
    if(queue>=0 && (trace_bucket.min_queue<0 || queue<trace_bucket.min_queue))trace_bucket.min_queue=queue;
    trace_bucket.phases[stage]++;
    if(stage==TRACE_GUEST){
        unsigned id=trace_lookup(guest_pc);
        trace_bucket.hits[id]++;
        trace_bucket.last_pc[id]=guest_pc;
    }
}
static char *trace_text(char *p,const char *s){while(*s)*p++=*s++;return p;}
static char *trace_signed(char *p,int number){
    unsigned magnitude=(unsigned)number;
    if(number<0){*p++='-';magnitude=0u-magnitude;}
    return metric(p,"",magnitude);
}
static char *trace_xyz(char *p,const char *label,const int xyz[3]){
    p=trace_text(p,label);
    for(unsigned axis=0;axis<3;axis++){
        if(axis)*p++=',';
        p=trace_signed(p,xyz[axis]);
    }
    return p;
}
static char *trace_movement_fields(char *p,const TraceMovement *m){
    p=trace_signed(trace_text(p," stick="),m->stick_x);
    *p++=',';p=trace_signed(p,m->stick_y);
    hex_field(&p," buttons=0x",m->buttons,4);
    if(!m->has_player)return trace_text(p," p1_xyz32=unavailable");
    p=trace_xyz(p," p1_xyz32=",m->player32);
    if(!m->has_switch)return trace_text(p," nearest_switch=none");
    p=metric(p," nearest_switch=",m->slot);
    p=trace_xyz(p," switch_xyz32=",m->switch32);
    p=metric(p," switch_state=",m->state);
    hex_field(&p," switch_player_mask=0x",m->player_mask,2);
    return p;
}
static int trace_write(const char *p,unsigned bytes){
    while(bytes){
        D wrote=0;
        if(!WriteFile(trace_file,p,bytes,&wrote,0) || !wrote){trace_io_failed=1;return 0;}
        p+=wrote;bytes-=wrote;
    }
    return 1;
}
static void trace_literal(const char *s){
    unsigned n=0;while(s[n])n++;trace_write(s,n);
}
/* Single producer on the game thread, single consumer on the sampler thread.
   Headers and file writes stay off the rendering path even when several level
   objects change together. An overflow is explicitly reported. */
enum { TRACE_RING=256, TRACE_LINE=480 };
static struct {unsigned bytes;char data[TRACE_LINE];} trace_lines[TRACE_RING];
static unsigned trace_head,trace_tail,trace_lost;
static void trace_enqueue(char *line,char *end){
    unsigned head=trace_read(trace_head),tail=__atomic_load_n(&trace_tail,__ATOMIC_ACQUIRE);
    unsigned n=(unsigned)(end-line);
    if(head-tail>=TRACE_RING || n+2>TRACE_LINE){__atomic_add_fetch(&trace_lost,1u,__ATOMIC_RELAXED);return;}
    unsigned slot=head%TRACE_RING;
    for(unsigned i=0;i<n;i++)trace_lines[slot].data[i]=line[i];
    trace_lines[slot].data[n++]='\r';trace_lines[slot].data[n++]='\n';trace_lines[slot].bytes=n;
    __atomic_store_n(&trace_head,head+1,__ATOMIC_RELEASE);
}
static void trace_drain(void){
    unsigned tail=trace_read(trace_tail),head=__atomic_load_n(&trace_head,__ATOMIC_ACQUIRE);
    while(tail!=head){
        unsigned slot=tail%TRACE_RING;trace_write(trace_lines[slot].data,trace_lines[slot].bytes);tail++;
    }
    __atomic_store_n(&trace_tail,tail,__ATOMIC_RELEASE);
    unsigned lost=__atomic_exchange_n(&trace_lost,0u,__ATOMIC_RELAXED);
    if(lost){char buf[64],*p=metric(buf,"trace_events_lost=",lost);*p++='\r';*p++='\n';trace_write(buf,(unsigned)(p-buf));}
}
static char *trace_time(char *p){
    return metric(p,"t_ms=",(unsigned)((stage_clock()-trace_epoch)*1000/stage_frequency()));
}
void trace_interaction(unsigned kind,unsigned pc_value,unsigned object,unsigned index,
                       unsigned before,unsigned after,unsigned scan){
    static const char *const names[]={"level_table","level_record","player_mask_write","object_flags_write",
                                     "object_state_write","named_gate_left_flag","named_gate_right_flag"};
    char line[TRACE_LINE],*p=trace_time(line);
    p=trace_text(trace_text(p," event="),names[kind]);
    p=metric(p," scan=",scan);hex_field(&p," object=0x",object,8);
    if(index!=~0u)p=metric(p," slot=",index);
    if(pc_value)hex_field(&p," write_pc=0x",pc_value,8);
    hex_field(&p," old=0x",before,8);hex_field(&p," new=0x",after,8);
    if(kind==RECORD_CHANGE){
        p=metric(p," state=",after>>16);hex_field(&p," player_mask=0x",(after>>8)&255,2);
        hex_field(&p," flags=0x",after&255,2);
    }
    trace_enqueue(line,p);
}
static int64_t trace_probe_end,trace_probe_next;
static Rect trace_view;
static unsigned trace_probe_number;
typedef struct {int x,y;} TracePoint;
extern int GetCursorPos(TracePoint*),ScreenToClient(H,TracePoint*);
static void trace_start_probe(H hwnd){
    if(!trace_game_active)return;
    TracePoint point;
    if(!GetCursorPos(&point) || !ScreenToClient(hwnd,&point) ||
       point.x<trace_view.l || point.x>=trace_view.r || point.y<trace_view.t || point.y>=trace_view.b){
        SetWindowTextW(hwnd,TXT("Towerbound | Move the mouse over the game image and tap F6"));return;
    }
    unsigned x=(unsigned)((int64_t)(point.x-trace_view.l)*65536/(trace_view.r-trace_view.l));
    unsigned y=(unsigned)((int64_t)(point.y-trace_view.t)*65536/(trace_view.b-trace_view.t));
    trace_region_arm(x,y);trace_probe_end=stage_clock()+12*stage_frequency();trace_probe_next=0;
    char buf[160],*p=trace_time(buf);p=metric(p," probe_start=",++trace_probe_number);
    p=metric(p," x_65536=",x);p=metric(p," y_65536=",y);trace_enqueue(buf,p);
    SetWindowTextW(hwnd,TXT("Towerbound | Sampling marked spot for 12 seconds"));
}
static void trace_probe_tick(H hwnd){
    if(!trace_probe_end)return;
    int64_t now=stage_clock();
    if(now>=trace_probe_end){
        trace_probe_end=0;trace_region_end();
        SetWindowTextW(hwnd,TXT("Towerbound | Playtest 19"));return;
    }
    if(now<trace_probe_next)return;
    trace_probe_next=now+stage_frequency()/8;
    char line[TRACE_LINE],*p=trace_time(line);p=metric(p," probe=",trace_probe_number);
    unsigned scan=trace_presented_scan;p=metric(p," output_scan=",scan);
    const TracePatch *n=trace_region_native(scan);
    if(!n){p=trace_text(p," pair=unavailable");trace_enqueue(line,p);return;}
    unsigned w=(unsigned)bitmap.w,h=(unsigned)(-bitmap.h),hash=2166136261u,lit=0,center=0;
    if(!w || !h || (uint64_t)w*h>sizeof(picture)/sizeof(*picture))return;
    for(int dy=-2;dy<=2;dy+=2)for(int dx=-2;dx<=2;dx+=2){
        int x=(int)n->x+dx,y=(int)n->y+dy;
        if(x<0 || y<0 || (unsigned)x>=n->width || y>=220)continue;
        unsigned px=((unsigned)(2*x+1)*w)/(2*n->width),py=((unsigned)(2*y+1)*h)/440;
        unsigned c=picture[py*w+px]&0xffffff;hash=(hash^c)*16777619u;lit+=!!(c&0xf8f8f8u);
        if(!dx && !dy)center=c;
    }
    p=trace_text(p," pair=same_scan");hex_field(&p," native_rgb=",n->rgb,6);hex_field(&p," output_rgb=",center,6);
    p=metric(p," native_lit=",n->lit);p=metric(p," output_lit=",lit);
    hex_field(&p," native_patch=",n->hash,8);hex_field(&p," output_patch=",hash,8);
    p=metric(p," native_owner=",n->owner);
    if(n->material){hex_field(&p," texture=0x",n->texture,8);hex_field(&p," format=0x",n->format,4);p=metric(p," cycle=",n->cycle);}
    p=trace_movement_fields(p,&n->movement);
    trace_enqueue(line,p);
}
static char *trace_hotspots(char *p){
    for(unsigned rank=0;rank<3;rank++){
        unsigned max=0,best=0;
        for(unsigned i=0;i<=TRACE_UNMAPPED;i++)if(trace_bucket.hits[i]>max){best=i;max=trace_bucket.hits[i];}
        if(!max)break;
        p=trace_text(p,rank?",":" guest_hot=");
        p=trace_text(p,best==TRACE_UNMAPPED?"unmapped":trace_symbols[best].name);
        p=metric(p,"/",max);
        hex_field(&p,"@0x",trace_bucket.last_pc[best],8);
        trace_bucket.hits[best]=0;
    }
    return p;
}
static void trace_clear_window(void){
    for(unsigned i=0;i<TRACE_STAGE_COUNT;i++)trace_bucket.phases[i]=0;
    for(unsigned i=0;i<=TRACE_UNMAPPED;i++)trace_bucket.hits[i]=0;
    trace_bucket.samples=trace_bucket.foreground=trace_bucket.max_sample_gap=0;trace_bucket.min_queue=-1;
}
static void trace_report(int64_t now,int64_t start,int64_t previous,int64_t hz,TraceCounts *before,int final){
    int64_t dt=now-previous;
    if(dt<=0 || !trace_bucket.samples)return;
    TraceCounts end=trace_counts();
    unsigned gap=__atomic_exchange_n(&trace_max_gap,0u,__ATOMIC_RELAXED);
    int64_t last=trace_read(trace_last_paint);
    unsigned age=last && now>last?(unsigned)((now-last)*1000/hz):0;
    unsigned fps=(unsigned)(((int64_t)(end.paints-before->paints)*hz+dt/2)/dt);
    const char *state="ok";
    if(final && dt<hz)state="partial";
    else if(trace_bucket.foreground!=trace_bucket.samples)state="background";
    else if(!before->paints)state="startup";
    else if(fps<=40)state="LOW_FPS";
    else if(gap>=75 || age>=75)state="HITCH";
    char line[1024],*p=line;
    p=metric(p,"t_ms=",(unsigned)((now-start)*1000/hz));
    p=metric(p," window_ms=",(unsigned)(dt*1000/hz));
    p=trace_text(trace_text(p," state="),state);
    p=metric(p," fps=",fps);
    p=metric(p," paint_gap_max_ms=",gap);p=metric(p," since_paint_ms=",age);
    p=metric(p," guest_swaps=",end.swaps-before->swaps);p=metric(p," scans=",end.scans-before->scans);
    p=metric(p," held=",end.holds-before->holds);p=metric(p," gpu_submits=",end.submits-before->submits);
    p=metric(p," deferred_polls=",end.deferred-before->deferred);
    p=metric(p," underruns=",end.underruns-before->underruns);
    if(trace_bucket.min_queue>=0)p=metric(p," queue_min_ms=",(unsigned)trace_bucket.min_queue);
    p=metric(p," render_h=",trace_read(trace_world_h));p=metric(p," samples=",trace_bucket.samples);
    p=metric(p," sample_gap_max_ms=",trace_bucket.max_sample_gap);
    for(unsigned i=0;i<TRACE_STAGE_COUNT;i++)if(trace_bucket.phases[i])p=metric(p,trace_stages[i],trace_bucket.phases[i]);
    p=trace_hotspots(p);*p++='\r';*p++='\n';
    trace_write(line,(unsigned)(p-line));
    *before=end;trace_clear_window();
}
static unsigned trace_observer(void *unused){
    (void)unused;
    int64_t hz=stage_frequency(),start=trace_epoch,boundary=start,last=start;
    unsigned jitter=0x46df13u;
    TraceCounts before=trace_counts();trace_clear_window();
    for(;;){
        jitter=jitter*1664525u+1013904223u;
        unsigned wait=WaitForSingleObject(trace_quit,7+((jitter>>24)%7));
        int64_t now=stage_clock();
        trace_drain();
        if(wait!=258){trace_report(now,start,boundary,hz,&before,1);break;}
        unsigned stage=trace_read(code_trace_stage),guest_pc=trace_read(stop_pc);
        trace_take_sample(stage,guest_pc,GetForegroundWindow()==trace_window,trace_read(trace_queue),
                          (unsigned)((now-last)*1000/hz));
        last=now;
        if(now-boundary>=hz){
            trace_report(now,start,boundary,hz,&before,0);
            boundary=now;
            if(trace_io_failed)break;
        }
    }
    return 0;
}
static int trace_start(H hwnd){
    static uint16_t file_path[32768];
    if(stage_frequency()<=0 || !sibling_path(file_path,TXT("Towerbound-code-trace.txt")))return 0;
    trace_file=CreateFileW(file_path,4,3,0,4,0x80,0);
    if(trace_file==(H)(intptr_t)-1){trace_file=0;return 0;}
    trace_window=hwnd;
    uint16_t date[8];GetLocalTime(date);
    char header[150],*p=trace_text(header,"\r\n--- Towerbound Playtest 19 code trace ");
    const unsigned idx[]={0,1,3,4,5,6};
    for(unsigned i=0;i<6;i++){
        unsigned width=i?2:4,n=date[idx[i]];
        for(unsigned j=width;j;j--){p[j-1]='0'+n%10;n/=10;}
        p+=width;*p++="-- :: "[i];
    }
    p=trace_text(p,"---\r\n");trace_write(header,(unsigned)(p-header));
    trace_literal("fps counts distinct window paints; output and GPU submission counts are host observations.\r\n");
    trace_literal("Stage counts are wall-clock samples of the main thread. guest_hot is function/sample count@last guest PC.\r\n");
    trace_literal("LOW_FPS = at most 40 FPS in a full foreground window. HITCH = 75 ms between paints. Time starts at gameplay startup.\r\n");
    trace_literal("Level record words pack state, player mask and flags. The named left/right gate sites may belong to other gates. F6 samples the spot under the mouse for 12s.\r\n");
    trace_literal("F6 movement is sampled on output_scan. XYZ is in units of 1/32, Y is height. nearest_switch is the closest live switch placement to player 1 in 3D.\r\n");
    trace_epoch=stage_clock();
    trace_quit=CreateEventW(0,0,0,0);
    if(trace_quit && !trace_io_failed)trace_thread=CreateThread(0,0,trace_observer,0,0,0);
    if(trace_thread){trace_game_active=1;return 1;}
    if(trace_quit)CloseHandle(trace_quit);
    CloseHandle(trace_file);trace_file=0;return 0;
}
static void trace_stop(void){
    if(!trace_thread)return;
    trace_game_active=0;
    SetEvent(trace_quit);WaitForSingleObject(trace_thread,0xffffffffu);
    CloseHandle(trace_thread);CloseHandle(trace_quit);
    trace_literal("--- End of code trace ---\r\n");CloseHandle(trace_file);
    if(trace_io_failed)MessageBoxW(0,TXT("The code trace could not be fully written. Check free space in the playtest folder."),
                                    TXT("Towerbound code trace"),48);
    trace_thread=0;trace_file=0;
}
