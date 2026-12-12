static std::string startup_first_difference(bool original_returned,bool native_returned,
        uint32_t original_error,uint32_t original_text,uint32_t native_error,uint32_t native_text) {
    char field[200];
    if(g_startup_sane) if(const auto sane=startup_sane_difference(g_startup_sane_events[1].size());!sane.empty()) return sane;
    for(int i=0;i<A5_SIZE;++i) if(startup_read(true,A5_BASE-A5_SIZE+i,1)!=g_a5.raw[i]) {
        const int off=i-A5_SIZE;
        const char* name=off==-0x30e6 ? "main_device":off==-0x30c6 ? "screen_port":
            off==-0x134e ? "keyboard_mode":off==-0x134c ? "keyboard_picture_width":
            off==-0x135e ? "row_table":off==-0x137c ? "offscreen_pixmap_handle":"byte";
        snprintf(field,sizeof(field),"A5[-0x%04X].%s original=%02X native=%02X",-off,name,
            startup_read(true,A5_BASE+off,1),g_a5.raw[i]);return field;
    }
    for(uint32_t i=0;i<STARTUP_BYTES;++i) if(startup_read(true,STARTUP_BASE+i,1)!=g_startup_arena->storage()[i]) {
        snprintf(field,sizeof(field),"heap[0x%06X] original=%02X native=%02X",i,
            startup_read(true,STARTUP_BASE+i,1),g_startup_arena->storage()[i]);return field;
    }
    for(int i=0;i<0x1000;++i) if(startup_read(true,i,1)!=g_lowmem[i]) {
        snprintf(field,sizeof(field),"lowmem[0x%03X] original=%02X native=%02X",i,startup_read(true,i,1),g_lowmem[i]);return field;
    }
    if(g_startup_windows && g_startup_windows->records()!=g_oracle_windows) return "window.owned_records";
    if(g_startup_cursor!=g_startup_arena->cursor()) return "allocation.cursor";
    if(g_startup_allocations[0]!=g_startup_allocations[1]) return "allocation.calls";
    for(size_t i=0;i<std::min(g_startup_events[0].size(),g_startup_events[1].size());++i) {
        if(g_startup_events[0][i]==g_startup_events[1][i]) continue;
        const auto& o=g_startup_events[1][i];const auto& n=g_startup_events[0][i];
        snprintf(field,sizeof(field),"toolbox[%u].%s original=%04X native=%04X",(unsigned)i,
            o.trap!=n.trap ? "trap":o.args!=n.args ? "arguments":"result",o.trap,n.trap);return field;
    }
    if(g_startup_events[0].size()!=g_startup_events[1].size()) return "toolbox.count";
    if(g_startup_ports[0]!=g_startup_ports[1]) return "quickdraw.selected_port";
    if(g_startup_colour_ports) {
        if(g_startup_devices[0]!=g_startup_devices[1]) return "quickdraw.selected_device";
        if(g_startup_colour_ports->records()!=g_oracle_open_ports) return "colour_port.owned_records";
        if(const auto paint=port_paint_difference(g_startup_paint_writes[1].size());!paint.empty()) return paint;
    }
    if(original_returned!=native_returned) return "return.reached";
    if(original_error!=native_error) return "return.error_entry";
    if(original_text!=native_text) return "return.error_string";
    if(g_replay_unmodeled_traps) return "oracle.undeclared_trap";
    if(const auto resource=actual_resource_difference();!resource.empty()) return resource;
    if(const auto palette=actual_palette_difference();!palette.empty()) return palette;
    if(original_returned) {
        const m68k_register_t regs[]={M68K_REG_D5,M68K_REG_D6,M68K_REG_D7,M68K_REG_A3,M68K_REG_A4,M68K_REG_A5,M68K_REG_A6,M68K_REG_SP};
        const char* names[]={"D5","D6","D7","A3","A4","A5","A6","SP"};
        const uint32_t gold[]={0x55667788,0x66778899,0x778899aa,0x33445566,0x44556677,A5_BASE,0x66774422,STACK_TOP+4};
        for(unsigned i=0;i<8;++i) if(m68k_get_reg(nullptr,regs[i])!=gold[i]) {
            snprintf(field,sizeof(field),"register.%s original=%08X expected=%08X",names[i],m68k_get_reg(nullptr,regs[i]),gold[i]);return field;
        }
        // Live outer stack and caller-owned sentinel; dead frames are excluded.
        if(startup_read(true,STACK_TOP)!=SENTINEL || startup_read(true,STACK_TOP+4)!=0xfeedface) return "stack.caller_record";
    }
    return {};
}

static void startup_oracle_checkpoint(uint32_t pc) {
    StartupCheckpoint row{pc,g_startup_cursor,g_startup_ports[1],g_startup_allocations[1],{},{},{},{},{},g_startup_events[1].size()};
    row.sane_events=g_startup_sane_events[1].size();
    if(g_startup_sane && pc>=0x40000 && pc<0x40140) {
        g_startup_checkpoints.push_back(std::move(row));return;
    }
    row.a5.resize(A5_SIZE);row.heap.resize(STARTUP_BYTES);row.lowmem.resize(0x1000);
    for(int i=0;i<A5_SIZE;++i) row.a5[i]=(uint8_t)startup_read(true,A5_BASE-A5_SIZE+i,1);
    for(uint32_t i=0;i<STARTUP_BYTES;++i) row.heap[i]=(uint8_t)startup_read(true,STARTUP_BASE+i,1);
    for(int i=0;i<0x1000;++i) row.lowmem[i]=(uint8_t)startup_read(true,i,1);
    // Capture the offscreen local while it still belongs to that completed
    // call. Later original callees reuse the same dead stack bytes.
    if(pc==0x25ea) for(int i=0;i<8;++i) row.offscreen_rect.push_back((uint8_t)startup_read(true,kStartupOffscreen.local_rect+i,1));
    for(int i=0;i<8;++i) row.main_locals.push_back((uint8_t)startup_read(true,STACK_TOP-4-16+i,1));
    if(pc==0x28d6) for(int i=0;i<4;++i) row.main_locals.push_back((uint8_t)startup_read(true,STACK_TOP-4-20+i,1));
    if(g_startup_windows) row.window_owners=g_oracle_windows;
    if(pc==0x24fc) row.main_locals.clear(); // Not yet live controller locals.
    if(g_startup_palettes) {row.palette_records=g_oracle_palette_records;row.palette_bindings=g_oracle_palette_bindings;}
    if(g_startup_colour_ports) {
        row.port_owners=g_oracle_open_ports;row.selected_device=g_startup_devices[1];
        row.paint_writes=g_startup_paint_writes[1].size();
    }
    g_startup_checkpoints.push_back(std::move(row));
}
static void startup_native_checkpoint(uint32_t pc) {
    std::string first;char field[120];
    if(g_startup_native_checkpoint>=g_startup_checkpoints.size()) first="checkpoint.unexpected";
    else {
        const auto& row=g_startup_checkpoints[g_startup_native_checkpoint];
        if(row.pc!=pc) first="checkpoint.order";
        if(first.empty() && g_startup_sane) first=startup_sane_difference(row.sane_events);
        for(int i=0;first.empty() && i<(int)row.a5.size();++i) if(row.a5[i]!=g_a5.raw[i]) {
            snprintf(field,sizeof(field),"A5[-0x%04X]",A5_SIZE-i);first=field;
        }
        for(uint32_t i=0;first.empty() && i<row.heap.size();++i) if(row.heap[i]!=g_startup_arena->storage()[i]) {
            snprintf(field,sizeof(field),"heap[0x%06X]",i);first=field+palette_heap_field(STARTUP_BASE+i)+port_default_heap_field(STARTUP_BASE+i)+window_heap_field(STARTUP_BASE+i);
        }
        for(int i=0;first.empty() && i<(int)row.lowmem.size();++i) if(row.lowmem[i]!=g_lowmem[i]) {
            snprintf(field,sizeof(field),"lowmem[0x%03X]",i);first=field;
        }
        if(first.empty() && row.cursor!=g_startup_arena->cursor()) first="allocation.cursor";
        if(first.empty() && row.allocation_calls!=g_startup_allocations[0]) first="allocation.calls";
        if(first.empty() && row.port!=g_startup_ports[0]) first="quickdraw.selected_port";
        if(first.empty() && !row.heap.empty() && g_startup_windows && row.window_owners!=g_startup_windows->records()) first="window.owned_records";
        if(first.empty() && !row.heap.empty() && g_startup_colour_ports && row.selected_device!=g_startup_devices[0]) first="quickdraw.selected_device";
        if(first.empty() && !row.heap.empty() && g_startup_colour_ports && row.port_owners!=g_startup_colour_ports->records()) first="colour_port.owned_records";
        if(first.empty() && !row.heap.empty() && g_startup_colour_ports) first=port_paint_difference(row.paint_writes);
        if(first.empty() && !row.heap.empty() && g_startup_palettes && row.palette_records!=g_startup_palettes->records()) first="palette.owned_records";
        if(first.empty() && !row.heap.empty() && g_startup_palettes) first=palette_binding_difference(row.palette_bindings);
        if(first.empty() && row.events!=g_startup_events[0].size()) first="toolbox.count";
        for(size_t i=0;first.empty() && i<row.events;++i) if(!(g_startup_events[1][i]==g_startup_events[0][i])) {
            const auto& original=g_startup_events[1][i];const auto& native=g_startup_events[0][i];
            snprintf(field,sizeof(field),"toolbox[%u].%s(trap=0x%04X)",(unsigned)i,
                original.trap!=native.trap ? "trap":original.args!=native.args ? "arguments":"result",original.trap);
            first=field;
        }
        for(size_t i=0;first.empty() && i<row.offscreen_rect.size();++i)
            if(row.offscreen_rect[i]!=startup_read(false,kStartupOffscreen.local_rect+(uint32_t)i,1)) first="stack.offscreen_rect";
        for(size_t i=0;first.empty() && i<row.main_locals.size();++i) {
            const uint32_t address=i<8 ? STACK_TOP-4-16+(uint32_t)i:STACK_TOP-4-20+(uint32_t)i-8;
            if(row.main_locals[i]!=startup_read(false,address,1)) first="stack.main_locals";
        }
    }
    if(g_startup_checkpoint_difference.empty() && !first.empty()) {
        snprintf(field,sizeof(field),"checkpoint[0x%04X].",pc);g_startup_checkpoint_difference=field+first;
    }
    ++g_startup_native_checkpoint;
}

static void startup_boundary_event(bool oracle,uint16_t id,std::vector<uint32_t> args={}) {
    g_startup_events[oracle ? 1:0].push_back({id,args,{}});
}
static void startup_boundary_startup_controller() {startup_boundary_event(false,0xc001);}
static void startup_boundary_game_loop() {startup_boundary_event(false,0xc002);}

static int drive_startup_jt076_contract() {
    if(!load_code("resources/code/CODE_5.bin",CODE_BASE_5) ||
       !load_code("resources/code/CODE_8.bin",CODE_BASE)) return 1;
    install_a5_jumptable_thunks();
    int failures=0,returned=0;
    for(int trial=0;trial<16;++trial) {
        reset_cpp();
        const uint8_t poison=(uint8_t)(trial+0x59);
        MacOwnedArena arena(STARTUP_BASE,STARTUP_BYTES,poison);arena.allocate(STARTUP_RESERVED,false);
        g_startup_arena=&arena;g_startup_stack.fill(poison);
        for(uint32_t i=0;i<STARTUP_BYTES;++i) m68k_write_memory_8(STARTUP_BASE+i,poison);
        for(int i=0;i<A5_SIZE;++i) g_a5.raw[i]=(uint8_t)(i*13+trial*11+0x35);
        for(int i=0;i<A5_SIZE;++i) m68k_write_memory_8(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        for(int i=0;i<0x1000;++i) m68k_write_memory_8(i,0);
        for(uint32_t i=0;i<STARTUP_STACK_BYTES;++i) m68k_write_memory_8(STACK_TOP-STARTUP_STACK_BYTES+i,poison);
        g_startup_cursor=STARTUP_RESERVED;
        for(int side=0;side<2;++side) {
            g_startup_opens[side]=g_startup_regions[side]=g_startup_ports[side]=g_startup_allocations[side]=g_startup_channel_calls[side]=0;
            g_startup_events[side].clear();
        }
        g_startup_model=true;g_replay_unmodeled_traps=0;
        StartupRuntime runtime=kStartupRuntime;
        runtime.startup_controller=startup_boundary_startup_controller;
        runtime.game_loop=startup_boundary_game_loop;
        g_startup_runtime=&runtime;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_32(STACK_TOP+4,0xfeedface);
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_D5,0x55667788);m68k_set_reg(M68K_REG_D6,0x66778899);m68k_set_reg(M68K_REG_D7,0x778899aa);
        m68k_set_reg(M68K_REG_A3,0x33445566);m68k_set_reg(M68K_REG_A4,0x44556677);m68k_set_reg(M68K_REG_A6,0x66774422);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x1f7c);
        bool original_returned=false,native_returned=false;
        for(int step=0;step<10000;++step) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==SENTINEL) {original_returned=true;break;}
            if(pc==CODE_BASE_5+0x244e || pc==CODE_BASE+0x3694) {
                startup_boundary_event(true,pc==CODE_BASE_5+0x244e ? 0xc001:0xc002);
                const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
                m68k_set_reg(M68K_REG_PC,startup_read(true,sp));
                m68k_set_reg(M68K_REG_SP,sp+4);
                continue;
            }
            m68k_execute(1);if(g_replay_unmodeled_traps) break;
        }
        try {func_jt076();native_returned=true;} catch(const std::exception&) {}
        const std::string difference=startup_first_difference(original_returned,native_returned,0,0,0,0);
        if(!difference.empty() || !original_returned) {
            if(failures<8) printf("DIFF jt076 case=%d first=%s original_PC=%08X\n",
                trial,difference.empty() ? "return.timeout":difference.c_str(),m68k_get_reg(nullptr,M68K_REG_PC));
            ++failures;
        }
        returned+=original_returned;
        g_startup_model=false;g_startup_arena=nullptr;
    }
    g_startup_runtime=nullptr;g_replay_unmodeled_traps=0;
    printf("JT076 startup orchestration: 16 cases, %d returned, %d failures\n",returned,failures);
    printf("JT076 comparison: MaxApplZone event, ordered startup-controller/game-loop entries, complete memory, original ABI preservation\n");
    return failures;
}

static int drive_startup_region_helpers() {
    if(!load_code("resources/code/CODE_5.bin",CODE_BASE_5)) return 1;
    int failures=0,returned=0,cases=0;
    for(int trial=0;trial<64;++trial) {
        reset_cpp();
        const bool restore=(trial&1)!=0;
        const uint8_t poison=(uint8_t)(trial+0x47);
        MacOwnedArena arena(STARTUP_BASE,STARTUP_BYTES,poison);arena.allocate(STARTUP_RESERVED,false);
        g_startup_arena=&arena;g_startup_stack.fill(poison);
        for(uint32_t i=0;i<STARTUP_BYTES;++i) m68k_write_memory_8(STARTUP_BASE+i,poison);
        for(int i=0;i<A5_SIZE;++i) g_a5.raw[i]=(uint8_t)(i*19+trial*7+0x21);
        for(int i=0;i<A5_SIZE;++i) m68k_write_memory_8(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        for(int i=0;i<0x1000;++i) m68k_write_memory_8(i,0);
        for(uint32_t i=0;i<STARTUP_STACK_BYTES;++i) m68k_write_memory_8(STACK_TOP-STARTUP_STACK_BYTES+i,poison);
        const auto seed=[&](uint32_t address,uint32_t value,unsigned size=4) {
            startup_write(false,address,value,size);startup_write(true,address,value,size);
        };
        const uint16_t menu_height=(uint16_t)(0x20+(trial%5)*0x111+(trial%11==0 ? 0x8000:0));
        const uint16_t left=(uint16_t)(trial*29+3),top=(uint16_t)(trial*31+5),right=(uint16_t)(left+300+(trial%7));
        seed(0xbaa,menu_height,2);seed(0x9ee,STARTUP_BASE+0x600);
        seed(A5_BASE-0x31b0,left,2);seed(A5_BASE-0x31b2,top,2);seed(A5_BASE-0x31ac,right,2);
        seed(A5_BASE-0x30dc,(uint16_t)(menu_height+9),2);
        seed(A5_BASE-0x30d2,STARTUP_BASE+0x640);
        seed(A5_BASE-0x30ce,STARTUP_BASE+0x680);
        g_startup_cursor=STARTUP_RESERVED;
        g_startup_checkpoints.clear();g_startup_native_checkpoint=0;g_startup_checkpoint_difference.clear();
        for(int side=0;side<2;++side) {
            g_startup_opens[side]=g_startup_regions[side]=g_startup_ports[side]=g_startup_allocations[side]=g_startup_channel_calls[side]=0;
            g_startup_events[side].clear();
        }
        g_startup_model=true;g_replay_unmodeled_traps=0;g_startup_runtime=&kStartupRuntime;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_32(STACK_TOP+4,0xfeedface);
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_D5,0x55667788);m68k_set_reg(M68K_REG_D6,0x66778899);m68k_set_reg(M68K_REG_D7,0x778899aa);
        m68k_set_reg(M68K_REG_A3,0x33445566);m68k_set_reg(M68K_REG_A4,0x44556677);m68k_set_reg(M68K_REG_A6,0x66774422);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+(restore ? 0x2014:0x1f88));
        bool original_returned=false,native_returned=false;
        for(int step=0;step<10000;++step) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==SENTINEL) {original_returned=true;break;}
            m68k_execute(1);if(g_replay_unmodeled_traps) break;
        }
        try {
            if(restore) func_seg5_0x2014();else func_seg5_0x1F88();
            native_returned=true;
        } catch(const std::exception&) {
        }
        const std::string difference=startup_first_difference(original_returned,native_returned,0,0,0,0);
        if(!difference.empty() || !original_returned) {
            if(failures<8) printf("DIFF region-helper case=%d entry=%s first=%s original_PC=%08X\n",
                trial,restore ? "0x2014":"0x1f88",difference.empty() ? "return.timeout":difference.c_str(),m68k_get_reg(nullptr,M68K_REG_PC));
            ++failures;
        }
        returned+=original_returned;++cases;
        g_startup_model=false;g_startup_arena=nullptr;
    }
    g_startup_runtime=nullptr;g_replay_unmodeled_traps=0;
    printf("Startup region helpers: %d cases, %d returned, %d failures\n",cases,returned,failures);
    printf("Startup region comparison: complete A5, heap, lowmem, allocation state, ordered Toolbox events, original ABI preservation\n");
    return failures;
}

static int drive_startup_contract(bool actual_resources=false,bool pixels=false,bool palettes=false,bool ports=false,bool sane=false,bool windows=false) {
    // Earlier legacy drives may temporarily patch callees. This drive always
    // reloads the authentic bytes; it never patches a body or skips a callee.
    for(auto source:std::vector<std::pair<const char*,uint32_t>>{
        {"resources/code/CODE_1.bin",CODE_BASE_1},{"resources/code/CODE_2.bin",CODE_BASE_2},
        {"resources/code/CODE_4.bin",CODE_BASE_4},{"resources/code/CODE_5.bin",CODE_BASE_5},
        {"resources/code/CODE_7.bin",CODE_BASE_7}}) if(!load_code(source.first,source.second)) return 1;
    install_a5_jumptable_thunks();
    std::unique_ptr<OIResources::Fork> app_fork,sound_fork;
    if(actual_resources) {
        resource_oracle_inputs();
        app_fork=std::make_unique<OIResources::Fork>(OIResources::Fork::load("assets/mac/Operation Intercept.rsrc"));
        sound_fork=std::make_unique<OIResources::Fork>(OIResources::Fork::load("assets/mac/Sounds.rsrc"));
        g_sound_resource_fork=sound_fork.get();g_palette_resource_fork=app_fork.get();
    }
    for(unsigned i=0;i<g_startup_above_a5.size();++i) g_startup_above_a5[i]=(uint8_t)m68k_read_memory_8(A5_BASE+i);
    for(unsigned i=0;i<g_startup_coefficients.size();++i) g_startup_coefficients[i]=(uint8_t)m68k_read_memory_8(CODE_BASE_4+0x152+i);
    int failures=0,returned=0,boundaries=0,cases=0,fault_rejections=0,fault_cases=0;
    const uint16_t widths[]={640,512,450,451,1024,736},heights[]={480,342,384,385,768,576};
    const uint16_t pixel_widths[]={640,512,448,452,1024,736};
    const uint32_t keyboards[]={0,4,6,7,9,12,15,0xffffffffu};
    int pixel_draws=0,paint_calls=0;size_t paint_bytes=0,sane_calls=0;
    if(windows && (!actual_resources || !ports || !sane)) throw std::runtime_error("Incomplete startup window dependencies");
    g_window_resource_fork=app_fork.get();
    g_startup_sane=sane;
    for(int trial=0;trial<(windows ? 44:sane ? 44:ports ? 48:palettes ? 44:pixels ? 32:actual_resources ? 60:194);++trial) {
        reset_cpp();
        const uint8_t poison=(uint8_t)(trial+0x31);
        MacOwnedArena arena(STARTUP_BASE,STARTUP_BYTES,poison);arena.allocate(STARTUP_RESERVED,false);
        g_startup_arena=&arena;g_startup_stack.fill(poison);
        std::unique_ptr<OIResources::Store> resource_store;
        std::unique_ptr<MacPaletteModel> palette_model;
        std::unique_ptr<MacColourPortModel> port_model;
        std::unique_ptr<MacColourWindowModel> window_model;
        g_startup_windows=nullptr;g_oracle_windows.clear();
        g_startup_colour_ports=nullptr;g_oracle_open_ports.clear();
        if(ports) {port_model=std::make_unique<MacColourPortModel>(arena,startup_observe_paint);g_startup_colour_ports=port_model.get();}
        if(windows) {window_model=std::make_unique<MacColourWindowModel>(arena,*port_model);g_startup_windows=window_model.get();}
        if(actual_resources) {
            resource_store=std::make_unique<OIResources::Store>(arena);resource_store->bind(17,*app_fork);
            g_actual_resources=resource_store.get();g_resource_loaded.clear();
            palette_model=std::make_unique<MacPaletteModel>(arena);g_startup_palettes=palette_model.get();
            g_oracle_palette_records.clear();g_oracle_palette_bindings.clear();
            g_oracle_resource_current=17;g_oracle_resource_loads=0;g_oracle_sound_bound=false;
        }
        for(uint32_t i=0;i<STARTUP_BYTES;++i) m68k_write_memory_8(STARTUP_BASE+i,poison);
        for(int i=0;i<A5_SIZE;++i) g_a5.raw[i]=actual_resources ? g_resource_a5[i]:(uint8_t)(i*17+trial);
        for(int i=0;i<0x1000;++i) m68k_write_memory_8(i,0);
        for(uint32_t i=0;i<STARTUP_STACK_BYTES;++i) m68k_write_memory_8(STACK_TOP-STARTUP_STACK_BYTES+i,poison);
        const auto seed=[&](uint32_t address,uint32_t value,unsigned size=4) {
            startup_write(false,address,value,size);startup_write(true,address,value,size);
        };
        const uint16_t width=(pixels || ports ? pixel_widths:widths)[trial%6],height=heights[trial%6];
        const uint16_t top=(uint16_t)((trial%4)*31),left=(uint16_t)((trial%4)*29);
        seed(STARTUP_BASE+0x80,STARTUP_BASE+0x100);seed(STARTUP_BASE+0x100,0xffff,2);
        seed(STARTUP_BASE+0x100+0x16,STARTUP_BASE+0x180);seed(STARTUP_BASE+0x180,STARTUP_BASE+0x200);
        seed(STARTUP_BASE+0x200,STARTUP_BASE+0x10000);seed(STARTUP_BASE+0x204,0xc000|(pixels || ports ? ((width+7u)/8u)*4u:width/2),2);
        seed(STARTUP_BASE+0x200+0x20,4,2);
        const uint16_t bounds[]={top,left,(uint16_t)(top+height),(uint16_t)(left+width)};
        for(int i=0;i<4;++i) seed(STARTUP_BASE+0x100+0x22+i*2,bounds[i],2);
        if(ports) {
            // Supplied four-bit device, screen and highlight inputs. This is
            // not evidence for live GDevice/InitGraf/System colour selection.
            for(unsigned i=14;i<50;++i) seed(STARTUP_BASE+0x200+i,0,1);
            for(unsigned i=0;i<4;++i) {
                seed(STARTUP_BASE+0x206+i*2,bounds[i],2);
                g_startup_screen_bounds[i*2]=(uint8_t)(bounds[i]>>8);
                g_startup_screen_bounds[i*2+1]=(uint8_t)bounds[i];
            }
            seed(STARTUP_BASE+0x216,0x00480000);seed(STARTUP_BASE+0x21a,0x00480000);
            seed(STARTUP_BASE+0x220,4,2);seed(STARTUP_BASE+0x222,1,2);seed(STARTUP_BASE+0x224,4,2);
            seed(STARTUP_BASE+0x22a,STARTUP_BASE+0x300);seed(STARTUP_BASE+0x300,STARTUP_BASE+0x320);
            const auto& clut=g_resource_source.at(ResourceKey{17,0x636c7574,129}).data;
            for(unsigned i=0;i<clut.size();++i) seed(STARTUP_BASE+0x320+i,clut[i],1);
            seed(STARTUP_BASE+0x324,trial%2 ? 0x8000:0,2);
            g_startup_highlight={(uint16_t)(trial*2011),(uint16_t)(trial*3071),(uint16_t)(0xffff-trial)};
        }
        seed(0x904,A5_BASE);seed(0x28e,0x100,2);seed(0xbaa,20,2);seed(0x9ee,STARTUP_BASE+0x600);
        seed(0x130,0x100000);seed(0x2aa,0x1000);seed(0x1d2,1,2);seed(0x11c,STARTUP_BASE+0x780);
        if(trial%4==1) {seed(0x130,0);seed(0x2aa,UINT32_MAX);}
        if(trial%4==2) {seed(0x130,0x80000000u);seed(0x2aa,0x7fffffffu);}
        if(trial%4==3) {seed(0x130,0x80000000u);seed(0x2aa,0x80000000u);}
        seed(STARTUP_BASE+0x780,STARTUP_BASE+0x7a0);seed(STARTUP_BASE+0x7a0,STARTUP_BASE+0x7c0);
        seed(STARTUP_BASE+0x7c0+0x28,(uint8_t)(trial+128),1);
        if(!actual_resources) {
            // PICT master pointers and frames have distinct owned records.
            for(uint32_t id=128;id<=248;++id) {
                const uint32_t handle=STARTUP_BASE+0x5000+id*0x10,data=STARTUP_BASE+0xa000+(id-128)*0x20;
                seed(handle,data);seed(data,10,2);
                const uint16_t frame[]={1,3,(uint16_t)(343+trial%7),(uint16_t)(515+id%5)};
                for(int i=0;i<4;++i) seed(data+2+i*2,frame[i],2);
                seed(STARTUP_BASE+0x2000+(id-128)*0x10,data);
            }
            seed(STARTUP_BASE+0x4000,STARTUP_BASE+0x20000);
            seed(STARTUP_BASE+0x4010,STARTUP_BASE+0x28000);
            seed(STARTUP_BASE+0x4020,STARTUP_BASE+0x29000);
        }
        // HIGH's original 250-byte copy crosses A5; these resource-proven
        // jump-table bytes are owned separately from the 12,808-byte globals.
        g_startup_system_version=trial%2 ? 0x0700:0x0607;
        g_startup_environment_version=2;g_startup_keyboard=keyboards[trial%8];
        g_startup_tick=0xfffffff0u+trial;g_startup_free=8192+trial;
        g_startup_fail_allocation=0;g_startup_missing_picture=0;g_startup_missing_sound=0;
        g_startup_missing_persistence=trial%8;g_startup_picture_bank=trial%3;
        g_startup_sound_file=7;g_startup_channel_error=0;
        g_startup_fault=trial>=176 ? (trial-176)%9+1:0;
        if(g_startup_fault==8) g_startup_fail_allocation=2;
        if(g_startup_fault==9) g_startup_picture_bank=2;
        if(actual_resources) {
            g_startup_missing_persistence=0;g_startup_picture_bank=2;
            g_startup_fault=trial>=48 ? 10+(trial-48)%6:0;
            if(!palettes && !ports && trial>=32 && trial<40) g_startup_missing_picture=128;
            if(!palettes && !ports && trial>=40 && trial<48) g_startup_missing_sound=4096;
            if(palettes) g_startup_fault=trial>=32 ? 16+(trial-32)%6:0;
            if(ports) g_startup_fault=trial>=32 ? 22+(trial-32)%8:0;
            if(sane) g_startup_fault=trial>=32 ? 30+(trial-32)%6:0;
            if(windows) g_startup_fault=trial>=32 ? 36+(trial-32)%6:0;
        }
        // Forty-eight original error-callee boundaries, never patched dialogs.
        if(trial>=128 && trial<176) {
            switch((trial-128)%12) {
            case 0:g_startup_system_version=0x0606;break;
            case 1:g_startup_environment_version=1;break;
            case 2:seed(0x130,0);break;
            case 3:g_startup_free=8191;break;
            case 4:g_startup_fail_allocation=1;break;
            case 5:g_startup_fail_allocation=2;break;
            case 6:g_startup_missing_picture=128;break;
            case 7:g_startup_missing_sound=4096;break;
            case 8:g_startup_fail_allocation=4;break;
            case 9:g_startup_fail_allocation=6;break;
            case 10:g_startup_sound_file=-1;break;
            case 11:g_startup_channel_error=-201;break;
            }
        }
        for(int i=0;i<A5_SIZE;++i) m68k_write_memory_8(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        g_startup_cursor=STARTUP_RESERVED;
        g_startup_checkpoints.clear();g_startup_native_checkpoint=0;g_startup_checkpoint_difference.clear();
        for(int side=0;side<2;++side) {
            g_startup_opens[side]=g_startup_regions[side]=g_startup_ports[side]=g_startup_allocations[side]=g_startup_channel_calls[side]=0;
            g_startup_sane_events[side].clear();
            g_startup_sane_environment[side]=(uint16_t)((trial%4)*0x2000|(trial&4 ? 0x0800:0));
            g_startup_events[side].clear();g_startup_devices[side]=0;g_startup_paint_writes[side].clear();g_startup_paint_calls[side]=0;
        }
        if(windows) g_startup_devices[0]=g_startup_devices[1]=STARTUP_BASE+0x80;
        g_startup_application_font=(uint16_t)(trial+1);
        g_startup_paint_fault_injected=false;
        g_startup_model=true;g_replay_unmodeled_traps=0;
        g_startup_runtime=&kStartupRuntime;g_colour_port_runtime=&kStartupPorts;
        g_offscreen_runtime=&kStartupOffscreen;g_picture_runtime=&kStartupPictures;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_32(STACK_TOP+4,0xfeedface);
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_D5,0x55667788);m68k_set_reg(M68K_REG_D6,0x66778899);m68k_set_reg(M68K_REG_D7,0x778899aa);
        m68k_set_reg(M68K_REG_A3,0x33445566);m68k_set_reg(M68K_REG_A4,0x44556677);m68k_set_reg(M68K_REG_A6,0x66774422);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x244e);
        bool original_returned=false,native_returned=false;
        uint32_t original_error=0,original_text=0,native_error=0,native_text=0;
        for(int step=0;step<500000;++step) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==CODE_BASE_5+0x25e6 || pc==CODE_BASE_5+0x25ea || pc==CODE_BASE_5+0x2816 || pc==CODE_BASE_5+0x28d6)
                startup_oracle_checkpoint(pc-CODE_BASE_5);
            if(windows && pc==CODE_BASE_5+0x24fc) startup_oracle_checkpoint(0x24fc);
            if(ports && pc==CODE_BASE_4+0x019c) startup_oracle_checkpoint(0x4019c);
            if(sane && (pc==CODE_BASE_4+0x00fc || pc==CODE_BASE_4+0x010a || pc==CODE_BASE_4+0x0118 || pc==CODE_BASE_4+0x0122 || pc==CODE_BASE_4+0x0130))
                startup_oracle_checkpoint(0x40000+pc-CODE_BASE_4);
            if(pc==SENTINEL) {original_returned=true;break;}
            if(pc==CODE_BASE_5+0x35e6 || pc==CODE_BASE_5+0x35a2) {
                original_error=pc-CODE_BASE_5;original_text=startup_read(true,m68k_get_reg(nullptr,M68K_REG_SP)+4);break;
            }
            m68k_execute(1);if(g_replay_unmodeled_traps) break;
        }
        try {func_seg5_0x244E();native_returned=true;}
        catch(const StartupErrorBoundary& error) {native_error=error.entry;native_text=error.text;}
        std::string difference=startup_first_difference(original_returned,native_returned,original_error,original_text,native_error,native_text);
        if(!g_startup_checkpoint_difference.empty()) difference=g_startup_checkpoint_difference;
        if(difference.empty() && g_startup_native_checkpoint!=g_startup_checkpoints.size()) difference="checkpoint.count";
        if((pixels || ports) && difference.empty() && original_returned) {
            const auto result=startup_colour_pixels(trial);
            pixel_draws+=result.first;difference=result.second;
        }
        if(g_startup_fault) {
            ++fault_cases;fault_rejections+=!difference.empty();
            printf("STARTUP_FAULT %u first=%s\n",g_startup_fault,difference.empty() ? "UNDETECTED":difference.c_str());
            if(difference.empty()) ++failures;
            g_startup_model=false;g_startup_arena=nullptr;g_actual_resources=nullptr;g_startup_palettes=nullptr;g_startup_colour_ports=nullptr;continue;
        }
        if(!difference.empty() || (!original_returned && !original_error)) {
            if(failures<8) {
                printf("DIFF startup case=%d first=%s original_PC=%08X original_SP=%08X\n",trial,
                    difference.empty() ? "return.timeout":difference.c_str(),m68k_get_reg(nullptr,M68K_REG_PC),m68k_get_reg(nullptr,M68K_REG_SP));
                const size_t count=std::min(g_startup_events[0].size(),g_startup_events[1].size());
                for(size_t i=0;i<count;++i) if(!(g_startup_events[0][i]==g_startup_events[1][i])) {
                    printf("event %u original %04X args",(unsigned)i,g_startup_events[1][i].trap);
                    for(auto arg:g_startup_events[1][i].args) printf(" %08X",arg);
                    printf(" native %04X args",g_startup_events[0][i].trap);
                    for(auto arg:g_startup_events[0][i].args) printf(" %08X",arg);
                    printf("\n");break;
                }
            }
            ++failures;
        }
        if(ports && original_returned) {paint_calls+=g_startup_paint_calls[1];paint_bytes+=g_startup_paint_writes[1].size();}
        if(sane && original_returned) sane_calls+=g_startup_sane_events[1].size();
        returned+=original_returned;boundaries+=original_error!=0;++cases;
        g_startup_model=false;g_startup_arena=nullptr;g_actual_resources=nullptr;g_startup_colour_ports=nullptr;
    }
    g_startup_runtime=nullptr;g_colour_port_runtime=nullptr;g_offscreen_runtime=nullptr;g_picture_runtime=nullptr;
    g_actual_resources=nullptr;g_sound_resource_fork=nullptr;g_palette_resource_fork=nullptr;g_startup_palettes=nullptr;
    g_replay_unmodeled_traps=0;
    g_startup_fault=0;g_startup_sane=false;g_startup_windows=nullptr;g_window_resource_fork=nullptr;
    printf("%s: %d cases, %d returned, %d original error boundaries, %d failures\n",
        windows ? "Owned-window colour startup":sane ? "Numeric colour startup":ports ? "Owned-port colour startup":palettes ? "Owned-palette colour startup":actual_resources ? "Raw-resource colour startup":"Colour startup contract",cases,returned,boundaries,failures);
    printf("Startup comparison: complete A5, 2-MiB heap, lowmem, cursors, original ABI preservation, live stack records, ordered Toolbox/draw intent; modeled Toolbox only\n");
    printf("%s: %d/%d meaningful divergences detected\n",windows ? "Window fault sensitivity":sane ? "SANE fault sensitivity":ports ? "Port fault sensitivity":palettes ? "Palette fault sensitivity":actual_resources ? "Resource fault sensitivity":"Startup fault sensitivity",fault_rejections,fault_cases);
    if(sane) printf("Startup SANE intermediates: %u ordered calls with complete ten-byte values and environments\n",(unsigned)sane_calls);
    if(pixels || ports) {
        if(pixel_draws!=256 || returned!=32) ++failures;
        printf("Startup colour pixels: %d draws after %d original startup returns, %d failures\n",pixel_draws,returned,failures);
    }
    if(ports) {if(paint_calls!=32 || !paint_bytes) ++failures;printf("Startup owned PaintRect: %d calls, %u ordered byte writes, %d failures\n",paint_calls,(unsigned)paint_bytes,failures);}
    printf("RESULT: INCOMPLETE (live Macintosh Toolbox, volatile registers, dead stack, pixels and natural navigation unverified)\n");
    return failures;
}
