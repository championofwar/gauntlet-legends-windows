/* Join the walking surfaces of the two adjacent lifts in the USA Castle
   Dungeon. The original lift transforms and pressure-plate contact still
   determine when the player can reach the switch. */
static void join_dungeon_lifts(void){
    if(!main_entered)return;
    U info=physical(0xe012a658u);
    if(info>sizeof(ram)-16 || be32(ram+info)!=1144 || be32(ram+info+8)!=1126)return;
    U triangles=physical(be32(ram+info+4)),vertices=physical(be32(ram+info+12));
    if(triangles>sizeof(ram)-1144*8 || vertices!=triangles+1144*8 ||
       vertices>sizeof(ram)-1126*6)return;
    U edge=vertices+905*6;
    if((int16_t)halfword(edge)!=-1399)return;
    U top=triangles+893*8;
    if(be32(ram+top)!=(901u<<16|908u) || be32(ram+top+4)!=(905u<<16|0x4010u))return;
    static const int16_t yz[4][2]={{24,532},{-851,534},{-851,322},{24,322}};
    for(U i=0;i<4;i++){
        U v=edge+6*i;
        if((int16_t)halfword(v)!=-1399 || (int16_t)halfword(v+2)!=yz[i][0] ||
           (int16_t)halfword(v+4)!=yz[i][1])return;
    }
    uint16_t x=halfword(vertices+710*6);
    if((int16_t)x!=-1421)return;
    for(U i=0;i<4;i++){ram[edge+6*i]=x>>8;ram[edge+6*i+1]=(B)x;}
}
