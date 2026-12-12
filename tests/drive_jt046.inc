// Real JT046 monochrome port allocation with explicit host fixtures.
static int drive_jt046() {
    install_a5_jumptable_thunks();
    g_mono_port_model=g_replay_strict_traps=true;
    g_mono_port_runtime=&kMonoPortRuntime;
    int failures=0,cases=0,returned_cases=0,error_cases=0,a5_rect_cases=0,scratch_rect_cases=0;
    auto trial=[&](uint16_t top,uint16_t left,uint16_t bottom,uint16_t right,bool scratch_rect) {
        reset_cpp();
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*17+cases);
        for(int i=0;i<SCRATCH_BYTES;i++) {
            g_scratch[i]=(uint8_t)(i*31+cases);
            wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        }
        const uint32_t rect=scratch_rect ? SCRATCH_GMEM_BASE+0x100 : A5_BASE-0x2e02;
        const uint16_t words[]={top,left,bottom,right};
        for(int i=0;i<4;i++) {
            if(scratch_rect) {
                g_a5.write16_abs(rect+i*2,words[i]);
                m68k_write_memory_16(rect+i*2,words[i]);
            } else {
                g_a5.write16(-0x2e02+i*2,words[i]);
            }
        }
        g_a5.write32(-0x1374,0xdeadbeefu);
        for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        g_mono_current_port=SCRATCH_GMEM_BASE+0x7800+cases*4;
        g_mono_native_events.clear();g_mono_oracle_events.clear();
        g_replay_unmodeled_traps=0;
        g_jt046_next_alloc=0xc000u;
        mono_native_memerr(0);m68k_write_memory_16(0x220,0);
        m68k_write_memory_32(STACK_TOP,SENTINEL);
        m68k_write_memory_32(STACK_TOP+4,rect);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        const unsigned saved[]={M68K_REG_D7,M68K_REG_A2,M68K_REG_A3,M68K_REG_A4};
        for(unsigned reg:saved) m68k_set_reg((m68k_register_t)reg,0x460000u+reg);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_4+0x22c);
        bool returned=false,error_boundary=false;
        for(int step=0;step<50000;step++) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==SENTINEL) {returned=true;break;}
            if(pc==CODE_BASE_5+0x35e6) {
                const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
                g_mono_oracle_events.push_back({'X',{m68k_read_memory_32(sp+4)}});
                error_boundary=true;break;
            }
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }
        const uint32_t oracle_result=m68k_get_reg(nullptr,M68K_REG_D0);
        g_jt046_next_alloc=0xc000u;
        mono_native_memerr(0);
        uint32_t native_result=0;bool native_error=false;
        try {native_result=func_jt046(rect);} catch(const MonoPortErrorBoundary&) {native_error=true;}
        const uint32_t expected_sp=error_boundary ? STACK_TOP-32:STACK_TOP+4;
        bool same=(returned||error_boundary) && native_error==error_boundary &&
            !g_replay_unmodeled_traps && m68k_get_reg(nullptr,M68K_REG_SP)==expected_sp &&
            g_mono_native_events==g_mono_oracle_events &&
            m68k_read_memory_16(0x220)==g_a5.read16_abs(0x220);
        if(returned) same=same && native_result==oracle_result;
        if(returned) for(unsigned reg:saved) same=same && m68k_get_reg(nullptr,(m68k_register_t)reg)==0x460000u+reg;
        int a5_first=-1,heap_first=-1;
        for(int i=0;i<A5_SIZE;i++) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) {heap_first=i;break;}
        same=same && a5_first<0 && heap_first<0;
        if(!same) {
            if(failures<6) printf("DIFF jt046 case=%d A5=%d heap=%d ret=%d err=%d stack=%08X events=%d memerr=%x/%x\n",
                cases,a5_first,heap_first,returned,error_boundary,
                (uint32_t)m68k_get_reg(nullptr,M68K_REG_SP),
                g_mono_native_events==g_mono_oracle_events,
                m68k_read_memory_16(0x220),g_a5.read16_abs(0x220));
            failures++;
        }
        if(returned) returned_cases++;
        if(error_boundary) error_cases++;
        if(scratch_rect) scratch_rect_cases++; else a5_rect_cases++;
        cases++;
    };

    trial(10,20,110,160,false);       // ordinary successful allocation
    trial(10,20,110,160,true);        // same geometry through scratch memory
    trial(-100,-200,-20,-30,false);   // negative signed coordinates
    trial(32760,32760,32767,32767,false); // zero width/height boundary
    trial(0,0,512,1024,false);        // positive oversized pixel allocation -> MemErr/JT063
    trial(32767,2,80,400,true);       // wrapped horizontal arithmetic
    trial(-32768,32767,-32768,32767,false); // extreme word arithmetic

    uint32_t seed=0x46022c;
    auto next=[&]() {seed=seed*1664525u+1013904223u;return seed;};
    for(int i=0;i<256;i++) {
        const bool small=(i&1)==0;
        const uint16_t left=(uint16_t)(next()>>16);
        const uint16_t top=(uint16_t)(next()>>16);
        uint16_t width,height;
        if(small) {
            width=(uint16_t)((next()>>16)%257);
            height=(uint16_t)((next()>>16)%129);
        } else {
            width=(uint16_t)(next()>>16);
            height=(uint16_t)(next()>>16);
        }
        trial((uint16_t)top,(uint16_t)left,(uint16_t)(top+height),(uint16_t)(left+width),(i&2)!=0);
    }
    g_mono_port_runtime=nullptr;g_mono_port_model=g_replay_strict_traps=false;g_replay_unmodeled_traps=0;
    printf("JT046 monochrome port contract: %d cases, %d returned, %d JT063 boundaries (%d A5/%d scratch rects), %d failures\n",
        cases,returned_cases,error_cases,a5_rect_cases,scratch_rect_cases,failures);
    return failures;
}
