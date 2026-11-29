#ifndef TOWERBOUND_CODE_TRACE_H
#define TOWERBOUND_CODE_TRACE_H
/* Only the game thread changes the stage. The observer never pauses it. */
enum TraceStage {
    TRACE_UI, TRACE_INPUT, TRACE_GUEST, TRACE_DISPLAY_LIST, TRACE_RASTER_WAIT,
    TRACE_RSP_AUDIO, TRACE_AUDIO_OUT, TRACE_SCANOUT, TRACE_VIDEO, TRACE_PAINT,
    TRACE_WAIT, TRACE_PAK, TRACE_STAGE_COUNT
};
extern unsigned code_trace_stage;
extern int trace_game_active;
enum InteractionEvent { LEVEL_TABLE, RECORD_CHANGE, CONTACT_MASK, OBJECT_FLAGS, OBJECT_STATE,
                        GATE_GROUP_LEFT, GATE_GROUP_RIGHT };
void trace_interaction(unsigned kind,unsigned pc_value,unsigned object,unsigned index,
                       unsigned before,unsigned after,unsigned scan);
typedef struct {
    unsigned has_player,has_switch,buttons,slot,state,player_mask;
    int player32[3],stick_x,stick_y,switch32[3];
} TraceMovement;
typedef struct {
    unsigned scan,width,x,y,rgb,hash,lit,owner,texture,format,cycle,material;
    TraceMovement movement;
} TracePatch;
void trace_region_arm(unsigned x,unsigned y);
void trace_region_end(void);
const TracePatch *trace_region_native(unsigned scan);
extern unsigned trace_presented_scan;
static inline void trace_stage_set(unsigned stage){
    __atomic_store_n(&code_trace_stage,stage,__ATOMIC_RELAXED);
}
static inline unsigned trace_stage_enter(unsigned stage){
    unsigned previous=__atomic_load_n(&code_trace_stage,__ATOMIC_RELAXED);
    trace_stage_set(stage);
    return previous;
}
#endif
