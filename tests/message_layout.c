/* Geometry tests for messages and the four HUD slots. Uses synthetic pixels. */
#include "../source/runtime.c"
#include <assert.h>
#include <stdio.h>

static void put_word(U address,U value){
    ram[address]=(B)(value>>24);ram[address+1]=(B)(value>>16);
    ram[address+2]=(B)(value>>8);ram[address+3]=(B)value;
}

static void rectangle(U pc,int x0,int y0,int x1,int y1){
    put_word(pc,0xe4000000u|((U)x1<<14)|((U)y1<<2));
    put_word(pc+4,((U)x0<<14)|((U)y0<<2));
    put_word(pc+8,0xe1000000u);put_word(pc+16,0xf1000000u);
}

int main(void){
    clip_left=clip_top=0;clip_right=416;clip_bottom=170;
    cart_message_size(150);
    rect_pc=256;
    rectangle(256,20,20,195,28);
    rectangle(360,20,28,195,61);
    rectangle(464,20,61,195,69);
    MessageLayout paper=parchment_box((MessageBox){20,20,195,28});
    assert(paper.percent==150 && paper.x==12 && paper.y==15);
    assert(message_offset(paper.src.x1-paper.src.x0,150)==263);
    assert(message_offset(paper.src.y1-paper.src.y0,150)==74);
    rectangle(464,21,61,195,69);
    assert(parchment_box((MessageBox){20,20,195,28}).percent==0);
    assert(fit_message((MessageBox){0,0,416,170},0).percent==0);
    MessageLayout far=fit_message((MessageBox){314,140,414,166},0);
    assert(far.x>=0 && far.x+150<=416 && far.y>=0 && far.y+39<=170);
    rect_pc=600;
    rectangle(600,125,20,132,30);rectangle(624,135,20,142,30);
    MessageLayout text=font_run((MessageBox){125,20,132,30});
    assert(text.src.x1==142 && text.end_pc==648);
    cart_message_size(100);
    assert(!fit_message((MessageBox){10,10,120,50},0).percent);

    U colours[]={0xea284c,0x2593ce,0xdfa354,0x35be62};
    for(int y=170;y<220;y++)for(int x=0;x<416;x++){
        int index=2*(416*y+x),panel=x/104;
        scanout[index]=0;scanout[index+1]=(B)(panel+1);
        scan_rgb[panel+1]=colours[panel];
    }
    int widths[]={416,556,624};
    for(int i=0;i<3;i++){
        int width=widths[i],first=156;
        assert(enlarged_hud_pixel(.5f,.5f,width,first,75)==colours[0]);
        assert(enlarged_hud_pixel(first-.5f,74.5f,width,first,75)==colours[0]);
        for(int panel=1;panel<4;panel++){
            float middle=first+(panel-.5f)*(width-first)/3.f;
            assert(enlarged_hud_pixel(middle,36,width,first,75)==colours[panel]);
        }
        assert(enlarged_hud_pixel(width-.5f,74.5f,width,first,75)==colours[3]);
    }
    puts("Message bounds, long messages, glyph runs and all four HUD slots passed.");
    return 0;
}
