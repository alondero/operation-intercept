// Original enemy update, quiet real collision callees and real replication.
static int drive_enemy_update_contract() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks(); g_replay_strict_traps=true;
    int cases=0,failures=0;
    auto trial=[&](int slot,uint32_t x,uint32_t y,uint32_t vx,uint32_t vy,
                   uint16_t horizontal=640,uint16_t vertical=480,bool spawn=false,int gold=-1) {
        reset_cpp(); uint8_t input[A5_SIZE],output[A5_SIZE];
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*13+cases);
        // Real collision children run, with no live projectiles or ships.
        for(int i=0;i<20*0x24;i++) g_a5.write8(A5World::kEnemyArray+i,0);
        for(int i=0;i<9;i++) g_a5.write8(A5World::kProjectileArray+(i+1)*0x54+0x20,0);
        g_a5.write16(A5World::kGameState1,0);
        g_a5.write16(-0x2dfc,horizontal); g_a5.write16(-0x2dfe,vertical);
        const int b=A5World::kEnemyArray+slot*0x24;
        g_a5.write8(b,1); g_a5.write32(b+2,x); g_a5.write32(b+6,y);
        g_a5.write32(b+0x12,vx); g_a5.write32(b+0x16,vy);
        g_a5.write16(b+0x1a,cases%2 ? 99 : 100);
        g_a5.write16(b+0x1c,spawn ? 4 : 0);
        g_a5.write16(b+0x22,spawn ? 11 : 0);
        memcpy(input,g_a5.raw.data(),A5_SIZE);
        for(int i=0;i<SCRATCH_BYTES;i++) { g_scratch[i]=(uint8_t)(i*7+cases); wb(SCRATCH_GMEM_BASE+i,g_scratch[i]); }
        g_replay_unmodeled_traps=0;
        const bool returned=run_oracle_leaf(CODE_BASE,0x1ef4,0,0,input,output,nullptr,0,false,0x1ef4u);
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        const bool preserved=m68k_get_reg(nullptr,M68K_REG_D6)==0x1ef4u;
        func_seg8_0x1EF4();
        bool heap_same=true;
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) { heap_same=false; break; }
        bool same=returned && balanced && preserved && heap_same && !g_replay_unmodeled_traps &&
                  memcmp(output,g_a5.raw.data(),A5_SIZE)==0;
        if(gold>=0) same=same && output[a5idx(b)]==gold && g_a5.read8(b)==gold;
        if(spawn && (slot==0 || slot==19) && x==100 && vx==4) {
            const int child=A5World::kEnemyArray+(slot==0 ? 19 : 18)*0x24;
            const uint32_t child_x=slot==0 ? 100 : 104,child_y=slot==0 ? 92 : 100;
            same=same && output[a5idx(child)]==1 && g_a5.read8(child)==1 &&
                be_peek32(output,child+2)==child_x && g_a5.read32(child+2)==child_x &&
                be_peek32(output,child+6)==child_y && g_a5.read32(child+6)==child_y &&
                be_peek16(output,child+0x22)==(slot==0 ? 1 : 0);
        }
        if(!same) {
            if(failures<5) {
                int first=0; while(first<A5_SIZE && output[first]==g_a5.raw[first]) first++;
                printf("DIFF enemy slot=%d x=%08X y=%08X firstA5=%d traps=%u\n",slot+1,x,y,first-A5_SIZE,g_replay_unmodeled_traps);
            }
            failures++;
        }
        cases++;
    };
    const uint32_t xs[]={19,20,619,620,875,876},ys[]={19,20,451,452,707,708};
    for(int slot=0;slot<20;slot++) for(uint32_t x:xs) for(uint32_t y:ys) trial(slot,x,y,0,0);
    const uint16_t dimensions[]={0x8000,0x8001,0xffff,0,1,19,20,27,28,0x7fff};
    for(uint16_t dimension:dimensions) {
        const int16_t x_edge=(int16_t)(dimension-20),y_edge=(int16_t)(dimension-28);
        trial(cases%20,(uint32_t)(int32_t)x_edge,100,0,0,dimension,480);
        trial(cases%20,(uint32_t)(int32_t)x_edge-1,100,0,0,dimension,480);
        trial(cases%20,100,(uint32_t)(int32_t)y_edge,0,0,640,dimension);
        trial(cases%20,100,(uint32_t)(int32_t)y_edge-1,0,0,640,dimension);
    }
    uint32_t fixture=0x1ef470e4;
    auto next=[&]() { fixture=fixture*1664525u+1013904223u; return fixture; };
    for(int i=0;i<1024;i++) {
        const uint32_t x=next(),y=next(),vx=next(),vy=next();
        const uint16_t h=next()>>16,v=next()>>16;
        trial(i%20,x,y,vx,vy,h,v);
    }
    const uint32_t limits[]={0,1,19,20,0x7fffffff,0x80000000,0xfffffffe,0xffffffff};
    for(uint32_t value:limits) for(uint32_t velocity:limits) {
        trial(cases%20,value,100,velocity,0); trial(cases%20,100,value,0,velocity);
    }
    for(int slot=0;slot<20;slot++) trial(slot,100,100,4,0,640,480,true);
    for(int slot=0;slot<20;slot++) trial(slot,0x80000064,100,0x80000000,0,640,480,true);
    trial(0,619,451,0,0,640,480,false,1);
    trial(0,620,100,0,0,640,480,false,0);
    trial(0,100,452,0,0,640,480,false,0);
    trial(0,100,100,0,0,640,480,false,1);
    g_replay_strict_traps=false; g_replay_unmodeled_traps=0;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("Enemy update contract: %d scenarios, %d failures; active collision/drawing unverified\n",cases,failures);
    return failures;
}
