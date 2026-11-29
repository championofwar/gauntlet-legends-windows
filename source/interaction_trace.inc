/* USA level loader E0063510..E0063554 initializes 36-byte records from a
   24-byte descriptor table. E0069C90 reads the descriptor index at +0x10
   and several branches OR a bit derived from the player into byte +2. */
enum { TRACE_MAX_RECORDS=1024 };
static unsigned trace_record_words[TRACE_MAX_RECORDS],trace_record_base,trace_world_root,trace_record_count;
static unsigned trace_record_index(unsigned address){
    unsigned distance=address-trace_record_base;
    return distance/36<trace_record_count && !(distance%36)?distance/36:~0u;
}
static unsigned trace_ram_addr(unsigned guest,unsigned len){
    if(!(guest&0x80000000u))return ~0u;
    unsigned addr=physical(guest);
    return addr<=sizeof(ram)-len?addr:~0u;
}
static void trace_level_table(unsigned scan){
    if(!trace_game_active || !main_entered)return;
    unsigned root_ptr=trace_ram_addr(0xe0064a68u,4);
    unsigned root=root_ptr==~0u?0:be32(ram+root_ptr);
    unsigned count_ptr=trace_ram_addr(root+6,2),table_ptr=trace_ram_addr(root+32,4),count=0,table=0;
    if(!(root&3) && count_ptr!=~0u && table_ptr!=~0u){
        count=halfword(count_ptr);table=be32(ram+table_ptr);
        if(!count || count>TRACE_MAX_RECORDS || (table&3) || trace_ram_addr(table,36)==~0u){count=0;table=0;}
    }
    int changed=root!=trace_world_root || table!=trace_record_base || count!=trace_record_count;
    if(changed && (count || trace_record_count))trace_interaction(LEVEL_TABLE,0,table,~0u,trace_record_count,count,scan);
    trace_world_root=root;trace_record_base=table;trace_record_count=count;
    for(unsigned i=0;i<count;i++){
        unsigned record=table+36*i;
        unsigned a=trace_ram_addr(record,3),b=trace_ram_addr(record+18,1);
        if(a==~0u || b==~0u){trace_record_words[i]=~0u;continue;}
        unsigned fields=(unsigned)ram[a]<<16|(unsigned)ram[a+2]<<8|ram[b];
        unsigned last=trace_record_words[i];trace_record_words[i]=fields;
        if(!changed && last!=~0u && fields!=last)
            trace_interaction(RECORD_CHANGE,0,record,i,last,fields,scan);
    }
}
/* Install a callback only for these exact USA store instructions. Every hook
   calls its original native operation and reports the committed RAM value. */
typedef void (*TraceNative)(U);
typedef struct {U pc_value,word,kind;TraceNative run;} TraceStore;
static TraceStore trace_stores[]={
    {0xe0069280,0xa2220000,OBJECT_STATE,0},
    {0xe00698c8,0xac62003c,GATE_GROUP_LEFT,0},{0xe00698f0,0xac62003c,GATE_GROUP_RIGHT,0},
    {0xe0069d98,0xa2020012,OBJECT_FLAGS,0},{0xe0069e20,0xa2020012,OBJECT_FLAGS,0},
    {0xe0069e24,0xa2030002,CONTACT_MASK,0},{0xe0069e8c,0xa2020012,OBJECT_FLAGS,0},
    {0xe0069e94,0xa2030002,CONTACT_MASK,0},{0xe0069eb0,0xa2020012,OBJECT_FLAGS,0}
};
static void trace_guest_store(U at){
    U canonical=(at&0xffe00000u)==0x80000000u?at|0x60000000u:at;
    for(unsigned i=0;i<sizeof(trace_stores)/sizeof(*trace_stores);i++){
        TraceStore *site=&trace_stores[i];if(site->pc_value!=canonical)continue;
        U object=(U)reg[(site->word>>21)&31],offset=site->word&65535,size=(site->word>>26)==0x2b?4:1;
        U addr=trace_ram_addr(object+offset,size);
        if(!trace_game_active || addr==~0u){site->run(at);return;}
        U old=size==4?be32(ram+addr):ram[addr];site->run(at);
        U value=size==4?be32(ram+addr):ram[addr];
        if(!status && (value!=old || site->kind==GATE_GROUP_LEFT || site->kind==GATE_GROUP_RIGHT))
            trace_interaction(site->kind,at,object,trace_record_index(object),old,value,scan_id);
        return;
    }
}
static TraceNative trace_native_handler(U canonical,U word,TraceNative original){
    if(canonical>=trace_stores[0].pc_value && canonical<=0xe0069eb0u){
        for(unsigned i=0;i<sizeof(trace_stores)/sizeof(*trace_stores);i++)
            if(trace_stores[i].pc_value==canonical && trace_stores[i].word==word){
                trace_stores[i].run=original;return trace_guest_store;
            }
    }
    return original;
}
enum { PROBE_HISTORY=64 };
static TracePatch recent_probe[PROBE_HISTORY];
static unsigned probe_on,probe_x,probe_y;
unsigned trace_presented_scan;
/* The USA player structure references signed world coordinates at +0xe4.
   E0069CC0 resolves each live record's type through a 96-byte descriptor.
   The switch object's position is set by E002FBFC and can change in play. */
static int trace_switch_position(unsigned object,int xyz[3]){
    unsigned base=trace_ram_addr(object,40);
    if(base==~0u)return 0;
    for(unsigned axis=0;axis<3;axis++){
        Single coordinate={.bits=be32(ram+base+28+4*axis)};
        if(!(coordinate.v>=-32768.0f && coordinate.v<=32767.0f))return 0;
        float scaled=coordinate.v*32.0f;
        xyz[axis]=(int)(scaled+(scaled<0.0f?-0.5f:0.5f));
    }
    return 1;
}
static void trace_player_movement(TraceMovement *m){
    m->stick_x=pad_x;
    m->stick_y=pad_y;
    m->buttons=pad_buttons;
    if(!main_entered || !trace_record_count)return;
    unsigned player_link=trace_ram_addr(0xe00fd190u+0xe4u,4);
    if(player_link==~0u)return;
    unsigned position=trace_ram_addr(be32(ram+player_link),6);
    if(position==~0u)return;
    for(unsigned axis=0;axis<3;axis++)m->player32[axis]=(int16_t)halfword(position+2*axis);
    m->has_player=1;

    unsigned types_link=trace_ram_addr(0xe0064a60u,4);
    if(types_link==~0u)return;
    unsigned types_root=trace_ram_addr(be32(ram+types_link),56);
    if(types_root==~0u)return;
    unsigned type_count=halfword(types_root+18),types=be32(ram+types_root+52);
    if(!types || !type_count)return;
    uint64_t best=UINT64_MAX;
    for(unsigned slot=0;slot<trace_record_count;slot++){
        unsigned record=trace_ram_addr(trace_record_base+36*slot,20);
        if(record==~0u || !ram[record])continue;
        unsigned type_index=halfword(record+16);
        if(type_index>=type_count)continue;
        unsigned type=trace_ram_addr(types+96*type_index,4);
        if(type==~0u || ram[type]!=0x12)continue;
        int xyz[3];
        if(!trace_switch_position(be32(ram+record+8),xyz))continue;
        uint64_t distance=0;
        for(unsigned axis=0;axis<3;axis++){
            int64_t delta=(int64_t)xyz[axis]-m->player32[axis];
            distance+=(uint64_t)(delta*delta);
        }
        if(distance>=best)continue;
        best=distance;
        m->has_switch=1;
        m->slot=slot;
        m->state=ram[record];
        m->player_mask=ram[record+2];
        for(unsigned axis=0;axis<3;axis++)m->switch32[axis]=xyz[axis];
    }
}
static void trace_native_region(void){
    if(!probe_on || !scan_id)return;
    TracePatch p={0};p.scan=scan_id;p.width=capture_width;p.x=probe_x*p.width>>16;p.y=probe_y*220>>16;
    p.hash=2166136261u;
    for(int dy=-2;dy<=2;dy+=2)for(int dx=-2;dx<=2;dx+=2){
        int x=(int)p.x+dx,y=(int)p.y+dy;
        if(x<0 || x>=capture_width || y<0 || y>=220)continue;
        int core=x-(capture_width-416)/2;
        unsigned c=core>=0 && core<416?scan_rgb[(scanout[2*(y*416+core)]<<8)|scanout[2*(y*416+core)+1]]:
                                       enhanced[y*capture_width+x];
        c&=0xffffff;p.hash=(p.hash^c)*16777619u;p.lit+=!!(c&0xf8f8f8u);
        if(!dx && !dy)p.rgb=c;
    }
    if(track_geometry()){
        p.owner=screen_owner[p.y*p.width+p.x];
        if(hd_height && p.owner && hd_triangles[p.owner].tag==p.owner){
            HdTriangle *t=&hd_triangles[p.owner];p.material=1;p.texture=t->source;
            p.format=t->format;p.cycle=t->cycle;
        }
    }
    trace_player_movement(&p.movement);
    recent_probe[p.scan%PROBE_HISTORY]=p;
}
void trace_region_arm(unsigned x,unsigned y){
    probe_x=x;probe_y=y;probe_on=1;
    for(unsigned i=0;i<PROBE_HISTORY;i++)recent_probe[i].scan=0;
    trace_native_region();
}
void trace_region_end(void){probe_on=0;}
const TracePatch *trace_region_native(unsigned scan){
    const TracePatch *p=&recent_probe[scan%PROBE_HISTORY];
    return scan && p->scan==scan?p:0;
}
