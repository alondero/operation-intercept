// Complete local 0454 port/copy intent; original JT051 executes unpatched.
static int drive_0454_commands() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks();
    g_display_port_model=g_jt051_model=g_tick_event_model=true;
    g_gameplay_input_traps=&k22a2InputTraps; g_copybits_sink=capture_copy_command;
    int failures=0,trials=0;
    auto trial=[&](uint16_t depth,int16_t horizontal,int16_t vertical,
                   int16_t left,int16_t top,bool checkpoint=false) {
        reset_cpp();
        uint8_t input[A5_SIZE],output[A5_SIZE];
        for(int i=0;i<A5_SIZE;i++) input[i]=g_a5.raw[i]=(uint8_t)(i*41+trials);
        const uint32_t source=SCRATCH_GMEM_BASE+0x6800,destination=SCRATCH_GMEM_BASE+0x6900;
        apply_seed({A5World::kColorDepth,2,depth},input);
        apply_seed({-0x2dfc,2,(uint16_t)horizontal},input);
        apply_seed({-0x2dfe,2,(uint16_t)vertical},input);
        apply_seed({-0x2e08,2,(uint16_t)left},input);
        apply_seed({-0x2e0a,2,(uint16_t)top},input);
        apply_seed({-0x30c6,4,source},input); apply_seed({-0x2c94,4,destination},input);
        wb_table_long_mirror(0x6802,SCRATCH_GMEM_BASE+0x6a00);
        wb_table_long_mirror(0x6a00,SCRATCH_GMEM_BASE+0x6b00);
        for(int i=0;i<SCRATCH_BYTES;i++) wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        g_oracle_tick_events.clear(); g_cpp_tick_events.clear();
        g_oracle_copy_commands.clear(); g_cpp_copy_commands.clear();
        g_oracle_22a2_input_events.clear(); g_cpp_22a2_input_events.clear();
        const bool returned=run_oracle_leaf(CODE_BASE,0x0454,0,0,input,output,nullptr,0,false,0x0454a873u);
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        const bool preserved=m68k_get_reg(nullptr,M68K_REG_D6)==0x0454a873u;
        func_seg8_0x0454();
        bool heap_same=true;
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) { heap_same=false; break; }
        bool same=returned && balanced && preserved && heap_same &&
            memcmp(output,g_a5.raw.data(),A5_SIZE)==0 &&
            g_oracle_copy_commands.size()==1 && g_cpp_copy_commands==g_oracle_copy_commands &&
            g_oracle_tick_events==g_cpp_tick_events && g_oracle_tick_events.size()==3;
        if(checkpoint) {
            const std::vector<TickEvent> expected={
                {'I',{'S',{source}}},
                {'D',{'C',{SCRATCH_GMEM_BASE+0x6b00,destination+2,216,184,263,452,168,136,215,404,0,0}}},
                {'I',{'S',{destination}}}};
            same=same && g_oracle_tick_events==expected && g_seg8_0454_local_x==168;
        }
        if(!same) {
            if(failures<5) printf("DIFF 0454 depth=%u h=%d v=%d left=%d top=%d events=%zu/%zu copy=%zu/%zu stack=%d\n",
                depth,horizontal,vertical,left,top,g_oracle_tick_events.size(),g_cpp_tick_events.size(),
                g_oracle_copy_commands.size(),g_cpp_copy_commands.size(),balanced);
            failures++;
        }
        trials++;
    };
    const int16_t values[]={-32768,-32767,-1,0,1,46,47,267,268,32767};
    for(uint16_t depth:{0u,1u,0xffffu,0x8000u}) for(int16_t horizontal:values)
        for(int16_t vertical:values) trial(depth,horizontal,vertical,(int16_t)(trials*991),(int16_t)(trials*17));
    uint32_t fixture=0x0454a873u;
    auto next=[&]() { fixture=fixture*1664525u+1013904223u; return (uint16_t)(fixture>>16); };
    for(int i=0;i<256;i++) {
        const uint16_t depth=i&1 ? next() : 0;
        const int16_t h=(int16_t)next(),v=(int16_t)next(),left=(int16_t)next(),top=(int16_t)next();
        trial(depth,h,v,left,top);
    }
    trial(0,640,480,0,0,true);
    g_display_port_model=g_jt051_model=g_tick_event_model=false;
    g_gameplay_input_traps=nullptr; g_copybits_sink=nullptr;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("0454 port/copy contract: %d scenarios, %d failures; pixels/host ports unverified\n",trials,failures);
    return failures;
}

// Rectangle paint intent from original 04C4; unknown Toolbox calls reject.
static int drive_04c4_commands() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks();
    g_display_port_model=g_rect_draw_model=g_tick_event_model=g_replay_strict_traps=true;
    g_rect_draw_runtime=&kRectDrawRuntime; g_gameplay_input_traps=&k22a2InputTraps;
    int failures=0,trials=0;
    auto trial=[&](int16_t horizontal,int16_t vertical,bool checkpoint=false) {
        reset_cpp();
        uint8_t input[A5_SIZE],output[A5_SIZE];
        for(int i=0;i<A5_SIZE;i++) input[i]=g_a5.raw[i]=(uint8_t)(i*31+trials);
        const uint32_t source=SCRATCH_GMEM_BASE+0x6800,destination=SCRATCH_GMEM_BASE+0x6900;
        apply_seed({A5World::kColorDepth,2,0},input);
        apply_seed({-0x2dfc,2,(uint16_t)horizontal},input);
        apply_seed({-0x2dfe,2,(uint16_t)vertical},input);
        apply_seed({-0x30c6,4,source},input); apply_seed({-0x2c94,4,destination},input);
        for(int i=0;i<SCRATCH_BYTES;i++) wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        g_oracle_tick_events.clear(); g_cpp_tick_events.clear();
        g_oracle_22a2_input_events.clear(); g_cpp_22a2_input_events.clear();
        g_replay_unmodeled_traps=0;
        const bool returned=run_oracle_leaf(CODE_BASE,0x04c4,0,0,input,output,nullptr,0,false,0x04c4a862u);
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        const bool preserved=m68k_get_reg(nullptr,M68K_REG_D6)==0x04c4a862u;
        func_seg8_0x04C4();
        bool heap_same=true;
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) { heap_same=false; break; }
        bool same=returned && balanced && preserved && heap_same && !g_replay_unmodeled_traps &&
            memcmp(output,g_a5.raw.data(),A5_SIZE)==0 &&
            g_oracle_tick_events==g_cpp_tick_events && g_oracle_tick_events.size()==4;
        if(checkpoint) {
            const std::vector<TickEvent> expected={
                {'I',{'S',{source}}},{'D',{'F',{0x21}}},
                {'D',{'R',{216,184,265,452}}},{'I',{'S',{destination}}}};
            same=same && g_oracle_tick_events==expected;
        }
        if(!same) {
            if(failures<5) printf("DIFF 04C4 h=%d v=%d events=%zu/%zu stack=%d unknown=%u\n",
                horizontal,vertical,g_oracle_tick_events.size(),g_cpp_tick_events.size(),balanced,g_replay_unmodeled_traps);
            failures++;
        }
        trials++;
    };
    const int16_t values[]={-32768,-32767,-1,0,1,46,47,267,268,32767};
    for(int16_t horizontal:values) for(int16_t vertical:values) trial(horizontal,vertical);
    uint32_t fixture=0x04c4a862u;
    auto next=[&]() { fixture=fixture*1664525u+1013904223u; return (uint16_t)(fixture>>16); };
    for(int i=0;i<2000;i++) {
        const int16_t h=(int16_t)next(),v=(int16_t)next(); trial(h,v);
    }
    trial(640,480,true);
    g_display_port_model=g_rect_draw_model=g_tick_event_model=g_replay_strict_traps=false;
    g_replay_unmodeled_traps=0;
    g_rect_draw_runtime=nullptr; g_gameplay_input_traps=nullptr;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("04C4 rectangle contract: %d scenarios, %d failures; pixels/host ports unverified\n",trials,failures);
    return failures;
}
