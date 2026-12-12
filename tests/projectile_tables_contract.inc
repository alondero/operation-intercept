// Real JT082 + real allocation callee, then real animation on original tables.
static int drive_projectile_tables_contract() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks();
    g_projectile_init_model=g_replay_strict_traps=true;
    int init_cases=0,animation_cases=0,dispatcher_cases=0,failures=0;
    const uint8_t counts[]={1,4,3,5,5,3,3,1,1,8,2,3,2,2,1,2};
    auto check=[&](const char* stage,const std::vector<uint8_t>& original,bool returned) {
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        const bool preserved=m68k_get_reg(nullptr,M68K_REG_D6)==0x82d36u;
        bool heap_same=true;int heap_first=-1;
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) {
            heap_same=false;heap_first=i;break;
        }
        const bool same=returned && balanced && preserved && !g_replay_unmodeled_traps && heap_same &&
            memcmp(original.data(),g_a5.raw.data(),A5_SIZE)==0;
        if(!same) {
            int first=0;while(first<A5_SIZE && original[first]==g_a5.raw[first]) first++;
            if(failures<5) printf("DIFF projectile tables %s A5=%d heap=%d returned=%d stack=%d D6=%d traps=%u\n",
                stage,first-A5_SIZE,heap_first,returned,balanced,preserved,g_replay_unmodeled_traps);
            failures++;
        }
        return same;
    };
    auto initialize=[&](uint16_t width,uint16_t height,uint16_t left,uint16_t top,unsigned pattern) {
        reset_cpp();
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*17+pattern);
        for(int i=0;i<SCRATCH_BYTES;i++) g_scratch[i]=(uint8_t)(i*31+pattern);
        g_a5.write16(-0x2dfc,width);g_a5.write16(-0x2dfe,height);
        g_a5.write16(-0x2e00,left);g_a5.write16(-0x2e02,top);
        std::vector<uint8_t> input(g_a5.raw.begin(),g_a5.raw.end()),output(A5_SIZE);
        for(int i=0;i<SCRATCH_BYTES;i++) wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        g_projectile_alloc_cursor=0xc000;g_projectile_alloc_calls=0;
        g_jt046_next_alloc=0xc000;g_replay_unmodeled_traps=0;
        const bool returned=run_oracle_leaf(CODE_BASE_7,0x011c,0,0,input.data(),output.data(),nullptr,0,false,0x82d36u);
        func_jt082();
        bool same=check("initializer",output,returned);
        bool gold=g_projectile_alloc_calls==176 && g_projectile_alloc_cursor==g_jt046_next_alloc;
        for(int type=1;type<=16;type++) {
            const int b=-0x22c8+type*0x2e;
            gold=gold && output[a5idx(b)]==counts[type-1] && g_a5.read8(b)==counts[type-1];
        }
        if(!gold) { printf("DIFF projectile initializer allocation/count checkpoint\n");failures++; }
        init_cases++;
        return output;
    };
    const uint16_t dimensions[]={0,1,480,640,32767,32768,65535};
    for(uint16_t width:dimensions) for(uint16_t height:dimensions)
        initialize(width,height,0,0,width+height);
    uint32_t seed=0x82d36u;
    auto next=[&]() { seed=seed*1664525u+1013904223u;return seed; };
    for(int i=0;i<128;i++) {
        const uint16_t width=next()>>16,height=next()>>16,left=next()>>16,top=next()>>16;
        initialize(width,height,left,top,i);
    }
    auto initial=initialize(640,480,0,0,0);
    const std::vector<uint8_t> native_initial(g_a5.raw.begin(),g_a5.raw.end());
    std::vector<uint8_t> oracle_heap(SCRATCH_BYTES),native_heap(g_scratch,g_scratch+SCRATCH_BYTES);
    for(int i=0;i<SCRATCH_BYTES;i++) oracle_heap[i]=rb(SCRATCH_GMEM_BASE+i);
    g_projectile_init_model=false;
    g_random_model=true;g_random_word_source=random_model_word;g_random_model_tape.clear();
    g_random_model_word=65535;
    const uint32_t positions[]={0,100,200,640,0x80000000u,0x7fffffffu};
    for(int type=1;type<=16;type++) for(int state=1;state<=counts[type-1];state++)
      for(uint32_t position:positions) for(uint16_t counter:{0,1,2,32768}) for(bool dispatch:{false,true}) {
        // Independently produced initializer images, never copied from the other side.
        std::vector<uint8_t> input=initial,output(A5_SIZE);
        memcpy(g_a5.raw.data(),native_initial.data(),A5_SIZE);
        memcpy(g_scratch,native_heap.data(),SCRATCH_BYTES);
        for(int i=0;i<SCRATCH_BYTES;i++) wb(SCRATCH_GMEM_BASE+i,oracle_heap[i]);
        const int slot=1+(animation_cases%9),b=-0x2c90+slot*0x54;
        for(auto* image:{input.data(),g_a5.raw.data()}) {
            be_seed16(image,b+0x38,type);be_seed16(image,b+0x3c,state);
            be_seed32(image,b,position);be_seed32(image,b+4,position);
        }
        if(dispatch) {
            // Retain each side's original initialized tables; only projectile
            // activation and exogenous clock/count fixtures are injected.
            for(auto* image:{input.data(),g_a5.raw.data()}) {
                for(int p=1;p<=9;p++) {
                    be_seed8(image,-0x2c90+p*0x54+0x20,0);
                    be_seed8(image,-0x2c90+p*0x54+0x21,0);
                }
                for(int p=0;p<20;p++) be_seed8(image,-0x259c+p*0x24,0);
                be_seed8(image,b+0x20,1);be_seed8(image,b+0x21,1);
                be_seed16(image,b+0x24,1);be_seed16(image,b+0x28,0x59);
                be_seed16(image,b+0x34,20);be_seed16(image,-0x2c98,0);
                be_seed32(image,-0x1558,0);be_seed32(image,-0x136c,31);
            }
        }
        const uint32_t counters=g_a5.read32(-0x229e + type*0x2e);
        m68k_write_memory_16(counters+state*2,counter);
        g_scratch[counters-SCRATCH_GMEM_BASE+state*2]=counter>>8;
        g_scratch[counters-SCRATCH_GMEM_BASE+state*2+1]=(uint8_t)counter;
        g_replay_unmodeled_traps=0;
        g_random_oracle_calls=g_random_native_calls=0;
        const bool returned=run_oracle_leaf(CODE_BASE,dispatch ? 0x2076:0x0d36,slot,0,input.data(),output.data(),nullptr,0,false,0x82d36u);
        if(dispatch) func_seg8_0x2076();else func_seg8_0x0D36(slot);
        check(dispatch ? "dispatcher":"animation",output,returned);
        if(g_random_oracle_calls!=g_random_native_calls) { printf("DIFF initialized-table RNG count\n");failures++; }
        if(dispatch) dispatcher_cases++;else animation_cases++;
      }
    g_random_model=false;g_random_word_source=nullptr;g_random_oracle_calls=g_random_native_calls=0;
    g_projectile_init_model=g_replay_strict_traps=false;g_replay_unmodeled_traps=0;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("Projectile tables contract: %d initializers, %d animation cases, %d dispatcher cases, %d failures; allocation runtime unverified\n",
        init_cases,animation_cases,dispatcher_cases,failures);
    return failures;
}
