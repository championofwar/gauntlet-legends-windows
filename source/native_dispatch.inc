U native_steps, copied_steps, tower_steps, missing_steps;
typedef struct {
    uint64_t key;
    void (*run)(U);
} DispatchEntry;
static DispatchEntry dispatch_cache[8192];

static __attribute__((noinline)) int resolve_native_op(U at,U word,uint64_t key,DispatchEntry *entry){
    U addr=at;
    if((at&0xffe00000u)==0x80000000u)addr=0xe0000000u|(at&0x1fffffu);
    const uint16_t *page=native_page(addr);
    unsigned id=page?page[(addr>>2)&1023]:0;
    U signature=(word^0xa7c59463u)*0x9e3779b1u;
    const NativeOp *op=&groups[id/512][id%512];
    unsigned copied=0;
    if(!id || op->signature!=signature){
        const U mask=sizeof(copied_ops)/sizeof(*copied_ops)-1;
        U slot=(signature^(signature>>16))&mask;
        for(;;){
            id=copied_ops[slot];
            if(!id)return 0;
            op=&groups[id/512][id%512];
            if(op->signature==signature)break;
            slot=(slot+1)&mask;
        }
        copied=1;
    }
    entry->key=key|copied;
    entry->run=trace_native_handler(addr,word,op->run);
    return 1;
}

static __attribute__((always_inline)) inline int static_execute(U at,U word){
    /* Instruction addresses are aligned. Bit 1 marks a populated entry, and
       bit 0 records a copied instruction for the existing diagnostic counters. */
    uint64_t key=((uint64_t)word<<32)|at|2u;
    DispatchEntry *entry=&dispatch_cache[(at>>2)&8191];
    if((entry->key&~(uint64_t)1)!=key && !resolve_native_op(at,word,key,entry))return 0;
    copied_steps+=entry->key&1;
    entry->run(at);
    native_steps++;
    if(at>=0xe0860000u && at<0xe0870000u)tower_steps++;
    return 1;
}
