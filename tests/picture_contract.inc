// Unchanged JT048, absolute PICT master pointer, declared lifecycle/draw traps.
static int drive_picture_contract() {
    install_a5_jumptable_thunks();
    g_picture_model=g_replay_strict_traps=true;g_picture_runtime=&kPictureRuntime;
    int cases=0,failures=0,error_cases=0,branches[4]={};
    uint32_t seed=0x4802e0u;
    const auto next=[&]() {seed=seed*1664525u+1013904223u;return (uint16_t)(seed>>16);};
    for(int t=0;t<2020;++t) {
        reset_cpp();
        for(int i=0;i<A5_SIZE;++i) g_a5.raw[i]=(uint8_t)(t+i*23);
        for(int i=0;i<SCRATCH_BYTES;++i) {g_scratch[i]=(uint8_t)(t+i*31);wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);}
        const bool fixed=t<4,missing=t>=2004;
        uint16_t screen[]={next(),next(),next(),next()};
        uint16_t frame[]={next(),next(),next(),next()};
        if(fixed) {screen[0]=0;screen[1]=0;screen[2]=480;screen[3]=640;
                   frame[0]=0;frame[1]=0;frame[2]=342;frame[3]=512;}
        for(int i=0;i<4;++i) g_a5.write16(-0x2e0a+i*2,screen[i]);
        for(int i=0;i<A5_SIZE;++i) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        const uint32_t handle=SCRATCH_GMEM_BASE+0x200,picture=SCRATCH_GMEM_BASE+0x500;
        g_a5.write32_abs(handle,picture);m68k_write_memory_32(handle,picture);
        for(int i=0;i<4;++i) {g_a5.write16_abs(picture+2+i*2,frame[i]);m68k_write_memory_16(picture+2+i*2,frame[i]);}
        uint16_t raw_h=fixed ? 7:next(),raw_v=fixed ? 11:next();
        if(raw_h==0xffff) raw_h=0;if(raw_v==0xffff) raw_v=0;
        const int branch=t%4;
        const int16_t h=branch&1 ? -1:(int16_t)raw_h,v=branch&2 ? -1:(int16_t)raw_v;
        const uint16_t id=fixed ? 128:next();
        const uint32_t selected_port=0x440000u+t*0x20,old_port=0x550000u+t*0x20;
        g_picture_handle=handle;g_picture_missing=missing;
        g_picture_native_port=g_picture_oracle_port=old_port;
        g_picture_native_events.clear();g_picture_oracle_events.clear();g_replay_unmodeled_traps=0;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_16(STACK_TOP+4,id);
        m68k_write_memory_32(STACK_TOP+6,selected_port);
        m68k_write_memory_16(STACK_TOP+10,(uint16_t)h);m68k_write_memory_16(STACK_TOP+12,(uint16_t)v);
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        const unsigned saved[]={M68K_REG_D4,M68K_REG_D5,M68K_REG_D6,M68K_REG_D7,M68K_REG_A3,M68K_REG_A4};
        for(unsigned reg:saved) m68k_set_reg((m68k_register_t)reg,0x480000u+reg);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_4+0x2e0);
        bool returned=false,error=false;
        for(int step=0;step<50000;++step) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==SENTINEL) {returned=true;break;}
            if(pc==CODE_BASE_5+0x35e6) {
                const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
                picture_event(true,{'E',{m68k_read_memory_32(sp+4)}});error=true;break;
            }
            m68k_execute(1);if(g_replay_unmodeled_traps) break;
        }
        bool native_error=false;
        try {func_jt048(id,selected_port,h,v);} catch(const PictureErrorBoundary&) {native_error=true;}
        bool same=(returned || error) && error==missing && native_error==error && !g_replay_unmodeled_traps &&
            m68k_get_reg(nullptr,M68K_REG_SP)==(error ? STACK_TOP-48:STACK_TOP+4) &&
            g_picture_native_events==g_picture_oracle_events &&
            g_picture_native_port==g_picture_oracle_port && g_picture_native_port==(error ? selected_port:old_port);
        if(returned) for(unsigned reg:saved) same=same && m68k_get_reg(nullptr,(m68k_register_t)reg)==0x480000u+reg;
        int a5_first=-1,heap_first=-1;
        for(int i=0;i<A5_SIZE;++i) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
        for(int i=0;i<SCRATCH_BYTES;++i) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) {heap_first=i;break;}
        same=same && a5_first<0 && heap_first<0;
        if(fixed) {
            const uint16_t gold_h=branch&1 ? 64:7,gold_v=branch&2 ? 56:11;
            same=same && g_picture_native_events.size()==6 &&
                g_picture_native_events[3]==PauseEvent{'D',{handle,selected_port,gold_v,gold_h,(uint16_t)(gold_v+342),(uint16_t)(gold_h+512)}};
        }
        if(!same) {if(failures<5) printf("DIFF JT048 case=%d branch=%d A5=%d heap=%d return=%d error=%d SP=%08X events=%d\n",
            t,branch,a5_first,heap_first,returned,error,(uint32_t)m68k_get_reg(nullptr,M68K_REG_SP),g_picture_native_events==g_picture_oracle_events);failures++;}
        if(error) error_cases++;else branches[branch]++;
        cases++;
    }
    g_picture_runtime=nullptr;g_picture_model=g_picture_missing=g_replay_strict_traps=false;g_replay_unmodeled_traps=0;
    printf("JT048 picture contract: %d cases, %d JT063 boundaries, %d failures; branches=%d/%d/%d/%d; resource and pixel effects unverified\n",
        cases,error_cases,failures,branches[0],branches[1],branches[2],branches[3]);
    return failures;
}
