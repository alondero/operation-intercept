// JT075 / CODE 5 0x23C8 shutdown orchestration boundary drive.
// The oracle follows the real caller and stops at independently inventoried
// callee entries. Ordered synthetic boundary events and modeled Toolbox events
// are the comparison surface; the callee interiors are verified separately.
static void shutdown_native_quiet(uint32_t x){cpp_shutdown_event(0xc001,{x});}
static void shutdown_native_close_window(uint32_t x){cpp_shutdown_event(0xa92d,{x});}
static void shutdown_native_close_colour(uint32_t x){cpp_shutdown_event(0xc002,{x});}
static void shutdown_native_close_mono(uint32_t x){cpp_shutdown_event(0xc003,{x});}
static void shutdown_native_release_pictures(){cpp_shutdown_event(0xc004);}
static void shutdown_native_preferences(){cpp_shutdown_event(0xc005);}
static void shutdown_native_scores(){cpp_shutdown_event(0xc006);}
static void shutdown_native_regions(){cpp_shutdown_event(0xc007);}
static void shutdown_native_display(){cpp_shutdown_event(0xc008);}
static void shutdown_native_cursor(uint32_t x){cpp_shutdown_event(0xa851,{x});}
static void shutdown_native_show(){cpp_shutdown_event(0xa853);}
static void shutdown_native_cleanup(){cpp_shutdown_event(0xc009);}
static void shutdown_native_flush(uint32_t x){cpp_shutdown_event(0xa032,{x});}
static void shutdown_native_vbl(){cpp_shutdown_event(0xc00a);}
static void shutdown_native_exit(){cpp_shutdown_event(0xa9f4);throw ShutdownExitObserved{};}
static const ShutdownRuntime kShutdownHarnessRuntime{
    shutdown_native_quiet,shutdown_native_close_window,shutdown_native_close_colour,
    shutdown_native_close_mono,shutdown_native_release_pictures,shutdown_native_preferences,
    shutdown_native_scores,shutdown_native_regions,shutdown_native_display,shutdown_native_cursor,
    shutdown_native_show,shutdown_native_cleanup,shutdown_native_flush,shutdown_native_vbl,
    shutdown_native_exit};

static bool shutdown_skip_oracle_callee(uint32_t pc) {
    struct Boundary {uint32_t pc;uint16_t id;bool has_long;};
    static const Boundary boundaries[]={
        {CODE_BASE_5+0x0088,0xc001,true},{CODE_BASE_4+0x0210,0xc002,true},
        {CODE_BASE_4+0x02c2,0xc003,true},{CODE_BASE_4+0x0158,0xc004,false},
        {CODE_BASE_5+0x579e,0xc005,false},{CODE_BASE_5+0x57ac,0xc006,false},
        {CODE_BASE_5+0x2014,0xc007,false},{CODE_BASE_5+0x55fe,0xc008,false},
        {CODE_BASE_5+0x027a,0xc009,false},{CODE_BASE_5+0x2946,0xc00a,false}};
    for(const auto& b:boundaries) if(pc==b.pc) {
        std::vector<uint32_t> args;
        const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
        if(b.has_long) args.push_back(m68k_read_memory_32(sp+4));
        oracle_shutdown_event(b.id,args);
        m68k_set_reg(M68K_REG_PC,m68k_read_memory_32(sp));
        m68k_set_reg(M68K_REG_SP,sp+4);
        return true;
    }
    return false;
}

static int drive_shutdown_orchestration() {
    if(!load_code("resources/code/CODE_4.bin",CODE_BASE_4) ||
       !load_code("resources/code/CODE_5.bin",CODE_BASE_5)) return 1;
    install_a5_jumptable_thunks();
    g_shutdown_model=true;g_shutdown_runtime=&kShutdownHarnessRuntime;
    int failures=0,terminal=0,cases=0;
    auto trial=[&](uint32_t channel,uint32_t window,uint16_t mode,uint32_t colour,uint32_t mono,
                   uint8_t pref,uint8_t score,bool verbose){
        cases++;reset_cpp();
        uint8_t input[A5_SIZE]={},output[A5_SIZE]={};
        auto seed=[&](int32_t off,int width,uint32_t v){apply_seed({off,width,v},input);};
        seed(-0x30b6,4,channel);seed(-0x2c94,4,window);seed(-0x155c,2,mode);
        seed(-0x30c6,4,colour);seed(-0x30c2,4,mono);seed(-0x139c,1,pref);seed(-0x139b,1,score);
        for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,input[i]);
        g_oracle_shutdown_events.clear();g_cpp_shutdown_events.clear();g_replay_unmodeled_traps=0;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_32(STACK_TOP+4,0x11223344);
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_D5,0x11111111);m68k_set_reg(M68K_REG_D6,0x22222222);m68k_set_reg(M68K_REG_D7,0x33333333);
        m68k_set_reg(M68K_REG_A3,0x44444444);m68k_set_reg(M68K_REG_A4,0x55555555);m68k_set_reg(M68K_REG_A6,0x66666666);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x23c8);
        bool oracle_terminal=false;
        for(int step=0;step<3000;step++) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==CODE_BASE_5+0x244a) {oracle_shutdown_event(0xa9f4);oracle_terminal=true;break;}
            if(pc==SENTINEL) break;
            if(!shutdown_skip_oracle_callee(pc)) m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=input[i];
        bool native_terminal=false;
        try {func_jt075();} catch(const ShutdownExitObserved&) {native_terminal=true;}
        bool same=oracle_terminal&&native_terminal&&!g_replay_unmodeled_traps&&
            g_oracle_shutdown_events==g_cpp_shutdown_events;
        for(int i=0;i<A5_SIZE&&same;i++) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) same=false;
        if(!same) {
            if(failures<6) printf("DIFF shutdown case=%d ot=%d nt=%d events=%d/%d unmodeled=%u\n",
                cases,oracle_terminal,native_terminal,(int)g_oracle_shutdown_events.size(),
                (int)g_cpp_shutdown_events.size(),g_replay_unmodeled_traps);
            if(g_oracle_shutdown_events==g_cpp_shutdown_events) {
                for(int z=0;z<A5_SIZE;z++) if(rb(A5_BASE-A5_SIZE+z)!=g_a5.raw[z]) {printf("  first A5 byte %x original=%02x native=%02x\n",z,rb(A5_BASE-A5_SIZE+z),g_a5.raw[z]);break;}
            } else {
                const size_t n=std::min(g_oracle_shutdown_events.size(),g_cpp_shutdown_events.size());
                for(size_t e=0;e<n;e++) if(!(g_oracle_shutdown_events[e]==g_cpp_shutdown_events[e])) {
                    printf("  event %d oracle:",(int)e);for(uint32_t v:g_oracle_shutdown_events[e].values)printf(" %x",v);
                    printf(" cpp:");for(uint32_t v:g_cpp_shutdown_events[e].values)printf(" %x",v);printf("\n");break;
                }
            }
            failures++;
        }
        terminal+=native_terminal;
        (void)verbose;
    };
    trial(0x12345678,0x23456789,0,0x3456789a,0x456789ab,1,1,true);
    trial(0,0,1,0x11112222,0x33334444,0,0,true);
    trial(0x1111,0x2222,0xffff,0xaaaa0001,0xbbbb0002,1,0,true);
    trial(0x3333,0,0,0xcccc0003,0xdddd0004,0,1,true);
    uint32_t x=0x23c801;
    for(int i=0;i<60;i++) {
        x=x*1664525u+1013904223u;
        trial((x>>8)&0xfffffff,x&0xfffffff,(uint16_t)(x>>20),x^0x550000,x^0x660000,
              (uint8_t)(x&1),(uint8_t)((x>>1)&1),false);
    }
    printf("JT075 shutdown orchestration: %d cases, %d terminal, %d failures\n",cases,terminal,failures);
    printf("JT075 comparison: branch gates, exact port argument order, ordered callee/Toolbox boundaries, terminal ExitToShell, complete A5\n");
    g_shutdown_model=false;g_shutdown_runtime=nullptr;g_replay_unmodeled_traps=0;
    return failures;
}
