/* The USA message routine draws the parchment in three strips, followed by
   individual letters from an intensity atlas. Transform their rectangles in
   one coordinate system so the native transparency and layer order survive. */
typedef struct {int x0,y0,x1,y1;} MessageBox;
typedef struct {MessageBox src;int x,y,percent;U frame,target,end_pc;} MessageLayout;
static MessageLayout scroll_layout,text_layout;
static U rect_pc;
static int ui_text_percent=100;

void cart_message_size(U percent){
    ui_text_percent=(percent==125 || percent==150)?(int)percent:100;
}

static U message_asset_hash(U start){
    if(start>sizeof(ram)-48)return 0;
    U hash=2166136261u;
    for(U i=0;i<48;i++)hash=(hash^ram[start+i])*16777619u;
    return hash;
}

static MessageBox command_box(U a,U b){
    return (MessageBox){(b>>14)&1023,(b>>2)&1023,(a>>14)&1023,(a>>2)&1023};
}

static int contains_message(MessageBox outer,MessageBox inner){
    return inner.x0>=outer.x0 && inner.y0>=outer.y0 && inner.x1<=outer.x1 && inner.y1<=outer.y1;
}

static MessageLayout fit_message(MessageBox src,U end_pc){
    int w=src.x1-src.x0,h=src.y1-src.y0,view_w=clip_right-clip_left,view_h=clip_bottom-clip_top;
    MessageLayout fit={0};
    if(w<=0 || h<=0 || src.x0<clip_left || src.y0<clip_top || src.x1>clip_right || src.y1>clip_bottom)return fit;
    int percent=ui_text_percent;
    if(w*percent>view_w*100)percent=view_w*100/w;
    if(h*percent>view_h*100)percent=view_h*100/h;
    if(percent<=100)return fit;
    int dw=(w*percent+50)/100,dh=(h*percent+50)/100;
    /* Keep edge-aligned messages at that edge and centred messages centred. */
    fit.x=clip_left+(src.x0-clip_left)*(view_w-dw)/(view_w-w);
    fit.y=clip_top+(src.y0-clip_top)*(view_h-dh)/(view_h-h);
    fit.src=src;fit.percent=percent;fit.frame=frames;fit.target=buffer;fit.end_pc=end_pc;
    return fit;
}

static MessageLayout parchment_box(MessageBox top){
    MessageBox all=top;
    int strips=1;
    /* Sibling rectangle commands are in the caller's list. Each intervening
       sublist only loads render state for the next strip. */
    for(U p=rect_pc+24;p<=sizeof(ram)-24 && p-rect_pc<=512;p+=8){
        U a=wordat(p);
        if(a>>24==0xdf)break;
        if(a>>24!=0xe4)continue;
        MessageBox next=command_box(a,wordat(p+4));
        if(next.x0!=all.x0 || next.x1!=all.x1 || next.y0!=all.y1 || next.y1<=next.y0 ||
           wordat(p+8)>>24!=0xe1 || wordat(p+16)>>24!=0xf1)break;
        all.y1=next.y1;
        if(++strips==3)return fit_message(all,0);
    }
    return (MessageLayout){0};
}

static MessageLayout font_run(MessageBox first){
    MessageBox all=first;
    U p=rect_pc+24;
    for(;p<=sizeof(ram)-24 && p-rect_pc<24*256;p+=24){
        U a=wordat(p);
        if(a>>24!=0xe4 || wordat(p+8)>>24!=0xe1 || wordat(p+16)>>24!=0xf1)break;
        MessageBox next=command_box(a,wordat(p+4));
        if(next.x0<clip_left || next.x1>clip_right || next.y0<clip_top || next.y1>clip_bottom ||
           next.y1<=next.y0 || next.x1<=next.x0)break;
        if(next.x0<all.x0)all.x0=next.x0;
        if(next.x1>all.x1)all.x1=next.x1;
        if(next.y0<all.y0)all.y0=next.y0;
        if(next.y1>all.y1)all.y1=next.y1;
    }
    return fit_message(all,p);
}

static const MessageLayout *message_layout(MessageBox box){
    if(ui_text_percent==100 || width!=416 || clip_bottom>170 || box.y1>clip_bottom)return 0;
    Tile *tile=&tiles[rect_tile];
    U start=tex_base[tile->bank];
    int paper=tile->fmt==2 && tile->size==0 && message_asset_hash(start)==0xad4eb25eu;
    if(paper && !rs && !rt)scroll_layout=parchment_box(box);
    int font=tile->fmt==4 && tile->size==0 && start<sizeof(ram)-112 &&
             message_asset_hash(start+64)==0x05abda40u;
    if((paper || font) && scroll_layout.percent && scroll_layout.frame==frames &&
       scroll_layout.target==buffer && contains_message(scroll_layout.src,box))return &scroll_layout;
    if(font && hd_screen_hud){
        if(!text_layout.percent || text_layout.frame!=frames || text_layout.target!=buffer ||
           rect_pc>=text_layout.end_pc || !contains_message(text_layout.src,box))text_layout=font_run(box);
        if(text_layout.percent)return &text_layout;
    }
    return 0;
}

static int message_offset(int span,int percent){return (span*percent+50)/100;}

static float glyph_coordinate(float position,int span){
    return position<0?0:position>span-1?(float)(span-1):position;
}
static U glyph_weight(float fraction){
    float w=(fraction-.125f)/.75f;
    return w<=0?0:w>=1?256:(U)(w*256+.5f);
}
static U enlarged_glyph(float u,float v,int last_u,int last_v){
    int x=(int)u,y=(int)v,x1=x<last_u?x+1:x,y1=y<last_v?y+1:y;
    U wx=glyph_weight(u-x),wy=glyph_weight(v-y);
    U a=texel(rect_tile,x,y)&255,b=texel(rect_tile,x1,y)&255;
    U c=texel(rect_tile,x,y1)&255,d=texel(rect_tile,x1,y1)&255;
    U top=a*(256-wx)+b*wx,bottom=c*(256-wx)+d*wx;
    return (((top*(256-wy)+bottom*wy+32768)>>16)*0x01010101u);
}
