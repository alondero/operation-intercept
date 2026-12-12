// Real JT069 QuickDraw erase/progress sequence.
static int drive_jt069() {
    g_erase_model=g_replay_strict_traps=true;
    QuickDrawEraseRuntime runtime=kQuickDrawEraseRuntime;
    runtime.local_rect=erase_local_rect();
    g_quickdraw_erase_runtime=&runtime;
    int failures=0,cases=0,small_height=0,large_height=0,mono=0,colour=0;
    auto trial=[&](uint16_t left,uint16_t right,uint16_t top,uint16_t bottom,
                   uint16_t depth,int16_t scale) {
        reset_cpp();
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*13+cases);
        for(int i=0;i<SCRATCH_BYTES;i++) {g_scratch[i]=(uint8_t)(i*29+cases);wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);}
        g_a5.write16(-0x2e08,left);g_a5.write16(-0x2e04,right);
        g_a5.write16(-0x2e0a,top);g_a5.write16(-0x2e06,bottom);
        g_a5.write16(-0x155c,depth);g_a5.write32(-0x2c94,SCRATCH_GMEM_BASE+0x7000+cases*4);
        for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        memset(g_erase_native_rect,0xa5+cases,8);
        for(int i=0;i<8;i++) wb(erase_local_rect()+i,g_erase_native_rect[i]);
        g_erase_native_events.clear();g_erase_oracle_events.clear();g_replay_unmodeled_traps=0;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_16(STACK_TOP+4,(uint16_t)scale);
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        const unsigned saved[]={M68K_REG_D5,M68K_REG_D6,M68K_REG_D7};
        for(unsigned reg:saved) m68k_set_reg((m68k_register_t)reg,0x690000u+reg);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x8de);
        bool reached=false;
        for(int step=0;step<10000;++step) {
            if(m68k_get_reg(nullptr,M68K_REG_PC)==SENTINEL) {reached=true;break;}
            m68k_execute(1);if(g_replay_unmodeled_traps) break;
        }
        func_jt069(scale);
        bool same=reached && !g_replay_unmodeled_traps &&
            m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4 &&
            g_erase_native_events==g_erase_oracle_events;
        for(unsigned reg:saved) same=same && m68k_get_reg(nullptr,(m68k_register_t)reg)==0x690000u+reg;
        for(int i=0;i<A5_SIZE;i++) same=same && rb(A5_BASE-A5_SIZE+i)==g_a5.raw[i];
        for(int i=0;i<SCRATCH_BYTES;i++) same=same && rb(SCRATCH_GMEM_BASE+i)==g_scratch[i];
        for(int i=0;i<8;i++) same=same && rb(erase_local_rect()+i)==g_erase_native_rect[i];
        if(!same) {if(failures<5) printf("DIFF jt069 case=%d reach=%d stack=%08X events=%d unmodeled=%u\n",
            cases,reached,(uint32_t)m68k_get_reg(nullptr,M68K_REG_SP),
            g_erase_native_events==g_erase_oracle_events,g_replay_unmodeled_traps);failures++;}
        const int16_t h=(int16_t)(bottom-top);
        if(h>0x180) large_height++; else small_height++;
        if(depth) colour++; else mono++;
        cases++;
    };
    trial(100,612,40,382,0,3);
    trial(100,612,40,425,1,5);
    trial(-300,200,-100,283,0,-100);
    trial(32767,2,32760,80,1,100);
    trial(-32768,32767,-32768,32767,0,21845);
    trial(123,456,200,584,1,-21845);
    uint32_t seed=0x5008de;
    for(int i=0;i<256;i++) {
        seed=seed*1664525u+1013904223u;const uint16_t left=seed>>16;
        seed=seed*1664525u+1013904223u;const uint16_t right=seed>>16;
        seed=seed*1664525u+1013904223u;const uint16_t top=seed>>16;
        seed=seed*1664525u+1013904223u;const uint16_t bottom=seed>>16;
        seed=seed*1664525u+1013904223u;const uint16_t depth=(seed>>16)&1;
        seed=seed*1664525u+1013904223u;const int16_t scale=(int16_t)(seed%43691u-21845u);
        trial(left,right,top,bottom,depth,scale);
    }
    g_quickdraw_erase_runtime=nullptr;g_erase_model=g_replay_strict_traps=false;g_replay_unmodeled_traps=0;
    printf("JT069 erase contract: %d cases (%d small/%d large height, %d mono/%d colour), %d failures\n",
        cases,small_height,large_height,mono,colour,failures);
    return failures;
}
