// Original main-projectile dispatcher with real quiet animation/RNG/spawn.
static int drive_projectile_update_contract() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks();
    g_replay_strict_traps=g_random_model=true; g_random_word_source=random_model_word;
    g_random_model_tape.clear();
    int cases=0,failures=0;
    auto trial=[&](int slot,uint32_t x,uint32_t y,uint16_t dispatch,int16_t ships,
                   uint16_t random,uint8_t vx=0,uint8_t vy=0,int gold=-1) {
        reset_cpp(); memset(g_a5.raw.data(),0,A5_SIZE); memset(g_scratch,0,SCRATCH_BYTES);
        g_a5.write16(-0x2dfc,640); g_a5.write16(-0x2dfe,480);
        g_a5.write16(A5World::kGameState1,(uint16_t)ships);
        // Deliberately inactive ship records: original collision reads geometry.
        for(int i=0;i<2;i++) {
            const int ship=A5World::kSecondaryArray+i*0x76;
            g_a5.write32(ship+0x1e,100); g_a5.write32(ship+0x22,150);
        }
        const int b=A5World::kProjectileArray+(slot+1)*0x54;
        g_a5.write8(b+0x20,1);g_a5.write8(b+0x21,1);
        g_a5.write32(b,x);g_a5.write32(b+4,y);g_a5.write16(b+0x24,dispatch);
        g_a5.write16(b+0x34,20); // original spawn threshold passes after increment
        g_a5.write16(b+0x28,0x59);g_a5.write32(A5World::kTickCount,31);
        g_a5.write32(-0x229e,SCRATCH_GMEM_BASE+0x6200);
        g_scratch[0x6200]=0x7f;g_scratch[0x6201]=0xff; // quiet 0D36 counter >0
        g_a5.write32(-0x22c6,SCRATCH_GMEM_BASE+0x6300);
        g_a5.write32(-0x22c2,SCRATCH_GMEM_BASE+0x6400);
        g_scratch[0x6300]=vx;g_scratch[0x6400]=vy;
        uint8_t input[A5_SIZE],output[A5_SIZE];memcpy(input,g_a5.raw.data(),A5_SIZE);
        for(int i=0;i<SCRATCH_BYTES;i++) wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        g_random_model_word=random;g_random_oracle_calls=g_random_native_calls=0;
        g_replay_unmodeled_traps=0;
        const bool returned=run_oracle_leaf(CODE_BASE,0x2076,0,0,input,output,nullptr,0,false,0x2076u);
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        const bool preserved=m68k_get_reg(nullptr,M68K_REG_D6)==0x2076u;
        func_seg8_0x2076();
        bool heap_same=true;
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) { heap_same=false;break; }
        bool same=returned && balanced && preserved && heap_same && !g_replay_unmodeled_traps &&
            memcmp(output,g_a5.raw.data(),A5_SIZE)==0 && g_random_oracle_calls==g_random_native_calls;
        if(gold>=0) {
            const int last=A5World::kEnemyArray+19*0x24;
            same=same && output[a5idx(last)]==gold && g_a5.read8(last)==gold &&
                g_random_oracle_calls==((dispatch && x<=600) ? 1u:0u);
        }
        if(!same) {
            if(failures<5) {
                int first=0;while(first<A5_SIZE && output[first]==g_a5.raw[first]) first++;
                printf("DIFF projectile slot=%d gate=%u ships=%d x=%08X y=%08X RNG=%u/%u traps=%u firstA5=%d bytes=%u/%u returned=%d stack=%d D6=%d heap=%d\n",
                    slot+1,dispatch,ships,x,y,g_random_oracle_calls,g_random_native_calls,g_replay_unmodeled_traps,
                    first-A5_SIZE,first<A5_SIZE ? output[first]:0,first<A5_SIZE ? g_a5.raw[first]:0,returned,balanced,preserved,heap_same);
            }
            failures++;
        }
        cases++;
    };
    const uint32_t xs[]={100,599,601,740},ys[]={100,440,441,479};
    for(int slot=0;slot<9;slot++) for(uint32_t x:xs) for(uint32_t y:ys)
      for(uint16_t gate:{0,1}) for(int16_t ships:{0,1,2}) for(uint16_t raw:{0,8192,16384,24576,65535})
        trial(slot,x,y,gate,ships,raw);
    uint32_t fixture=0x2076a861;
    auto next=[&]() { fixture=fixture*1664525u+1013904223u;return fixture; };
    for(int i=0;i<512;i++) {
        const uint32_t x=next(),y=next();const uint8_t vx=next()>>24,vy=next()>>24;
        const uint16_t raw=next()>>16;trial(i%9,x,y,i%2,(int16_t)(i%3),raw,vx,vy);
    }
    trial(0,100,100,1,1,65535,0,0,1); // original first ship, no active guard
    trial(0,100,100,1,0,65535,0,0,0); // zero count excludes that geometry
    trial(0,100,100,0,1,0,0,0,0); // dispatch guard prevents RNG/spawn
    trial(0,601,100,1,1,0,0,0,0); // visibility guard prevents dispatch
    trial(0,100,100,1,0,0,0,0,1);     // result 1: carry permits bounds spawn
    trial(0,100,100,1,0,8192,0,0,1);  // result 2: zero permits bounds spawn
    trial(0,100,100,1,0,16384,0,0,0); // result 3: BHI skips bounds spawn
    trial(0,100,100,1,0,24576,0,0,0); // result 4: BHI skips bounds spawn
    g_random_word_source=nullptr;g_random_model=g_replay_strict_traps=false;
    g_replay_unmodeled_traps=0;g_random_oracle_calls=g_random_native_calls=0;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("Projectile update contract: %d scenarios, %d failures; full animation/resources/runtime unverified\n",cases,failures);
    return failures;
}
