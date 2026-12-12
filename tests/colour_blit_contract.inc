struct ColourBlitWrite {
    uint32_t address,before,value;
    bool operator==(const ColourBlitWrite&) const=default;
};
static bool g_blit_write_tracking=false;
static std::vector<ColourBlitWrite> g_blit_writes[2];
static MacOwnedArena* g_blit_arena=nullptr;
static unsigned g_blit_fault=0;

static void colour_blit_oracle_write(uint32_t address,uint32_t before,uint32_t value) {
    address&=MEM_MASK;
    if(g_blit_write_tracking && address>=STARTUP_BASE && address<STARTUP_BASE+STARTUP_BYTES)
        g_blit_writes[1].push_back({address,before,value});
}
static uint8_t* colour_blit_record(uint32_t address,uint32_t size) {
    return g_blit_arena ? g_blit_arena->map(address,size):startup_native_map(address,size);
}
static void colour_blit_native_write(uint32_t address,uint32_t before,uint32_t value) {
    if(!g_blit_write_tracking) return;
    if(g_blit_fault==5 && g_blit_writes[0].empty()) {g_blit_fault=0;return;}
    g_blit_writes[0].push_back({address,before,value});
    if(g_blit_fault==6 && g_blit_writes[0].size()==8) {
        auto* bytes=colour_blit_record(address,4);bytes[0]^=0x10;
    }
}
static const ColourBlitRuntime kColourBlitRuntime{colour_blit_record,colour_blit_native_write};

static bool colour_blit_original(uint32_t offset,const uint32_t arguments[5]) {
    // Unchanged original 5-LONG Pascal entry; arbitrary incoming register image.
    g_blit_write_tracking=false;
    m68k_write_memory_32(STACK_TOP,SENTINEL);
    for(unsigned i=0;i<5;++i) m68k_write_memory_32(STACK_TOP+4+i*4,arguments[i]);
    m68k_write_memory_32(STACK_TOP+24,0xfeedface);
    m68k_pulse_reset();m68k_set_reg(M68K_REG_SR,0x201f);
    for(int i=0;i<8;++i) m68k_set_reg((m68k_register_t)(M68K_REG_D0+i),0x12345678u+i*0x11111111u);
    for(int i=0;i<5;++i) m68k_set_reg((m68k_register_t)(M68K_REG_A0+i),0xabcdef00u+i*0x1111u);
    m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_A6,0x66774422);
    m68k_set_reg(M68K_REG_SP,STACK_TOP);m68k_set_reg(M68K_REG_PC,CODE_BASE_2+offset);
    g_blit_write_tracking=true;
    for(int step=0;step<2000;++step) {
        if(m68k_get_reg(nullptr,M68K_REG_PC)==SENTINEL) return true;
        m68k_execute(1);
    }
    return false;
}
static std::string colour_blit_abi(const uint32_t arguments[5]) {
    for(int i=0;i<8;++i) if(m68k_get_reg(nullptr,(m68k_register_t)(M68K_REG_D0+i))!=0x12345678u+i*0x11111111u)
        return "original.register.D"+std::to_string(i);
    for(int i=1;i<5;++i) if(m68k_get_reg(nullptr,(m68k_register_t)(M68K_REG_A0+i))!=0xabcdef00u+i*0x1111u)
        return "original.register.A"+std::to_string(i);
    if(m68k_get_reg(nullptr,M68K_REG_A0)!=SENTINEL) return "original.register.A0_return_pc";
    if(m68k_get_reg(nullptr,M68K_REG_A5)!=A5_BASE || m68k_get_reg(nullptr,M68K_REG_A6)!=0x66774422)
        return "original.register.A5_A6";
    if(m68k_get_reg(nullptr,M68K_REG_SP)!=STACK_TOP+24) return "original.stack.Pascal_cleanup";
    if(m68k_read_memory_32(STACK_TOP)!=SENTINEL || m68k_read_memory_32(STACK_TOP+24)!=0xfeedface)
        return "original.stack.caller_record";
    for(unsigned i=0;i<5;++i) if(m68k_read_memory_32(STACK_TOP+4+i*4)!=arguments[i]) return "original.stack.arguments";
    return {};
}
static std::string colour_blit_difference(const MacOwnedArena& arena,uint32_t base,const uint32_t args[5],bool returned) {
    char field[180];
    if(!returned) return "original.return.timeout";
    for(int i=0;i<A5_SIZE;++i) if(m68k_read_memory_8(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {
        snprintf(field,sizeof(field),"A5[-0x%04X]",A5_SIZE-i);return field;
    }
    for(uint32_t i=0;i<arena.storage().size();++i) if(m68k_read_memory_8(base+i)!=arena.storage()[i]) {
        snprintf(field,sizeof(field),"heap[0x%06X] original=%02X native=%02X",i,
            m68k_read_memory_8(base+i),arena.storage()[i]);return field;
    }
    for(size_t i=0;i<std::min(g_blit_writes[0].size(),g_blit_writes[1].size());++i) {
        const auto& o=g_blit_writes[1][i];const auto& n=g_blit_writes[0][i];
        if(o==n) continue;
        snprintf(field,sizeof(field),"writes[%u].%s",(unsigned)i,
            o.address!=n.address ? "address":o.before!=n.before ? "before":"value");return field;
    }
    if(g_blit_writes[0].size()!=g_blit_writes[1].size()) return "writes.count";
    return colour_blit_abi(args);
}

static int drive_owned_colour_blits() {
    if(!load_code("resources/code/CODE_2.bin",CODE_BASE_2)) return 1;
    resource_oracle_inputs();
    const auto fork=OIResources::Fork::load("assets/mac/Operation Intercept.rsrc");
    int failures=0,cases=0,raw=0,faults=0,detected=0;
    uint32_t random=0x18b17a95;
    const auto next=[&]() {random=random*1664525u+1013904223u;return random;};
    std::vector<ResourceKey> resources;
    for(const auto& [key,entry]:g_resource_source) if(std::get<0>(key)==17 && std::get<1>(key)==0x50494334 &&
        (entry.data.size()==1024 || entry.data.size()==1760)) resources.push_back(key);
    // 256 WORD/LONG/alias cases, all original full-size PIC4 records, 12 faults.
    for(unsigned trial=0;trial<256+resources.size()+12;++trial) {
        g_blit_write_tracking=false;g_blit_fault=0;g_blit_writes[0].clear();g_blit_writes[1].clear();
        const bool original_resource=trial>=256 && trial<256+resources.size();
        const uint32_t reserved=original_resource ? 0x56000:0x60000;
        MacOwnedArena arena(STARTUP_BASE,0x60000,0xa5);arena.allocate(reserved,false);g_blit_arena=&arena;
        // Nonuniform, independent bytes expose endian/arithmetic errors.
        auto* bytes=arena.map(STARTUP_BASE,reserved);
        for(unsigned i=0;i<0x60000;++i) {
            const uint8_t value=i<reserved ? (uint8_t)(next()>>24):0xa5;
            if(i<reserved) bytes[i]=value;m68k_write_memory_8(STARTUP_BASE+i,value);
        }
        for(int i=0;i<A5_SIZE;++i) {g_a5.raw[i]=(uint8_t)(next()>>24);m68k_write_memory_8(A5_BASE-A5_SIZE+i,g_a5.raw[i]);}
        const unsigned fault=trial>=256+resources.size() ? (trial-256-resources.size())%6+1:0;
        const unsigned wide=original_resource ? g_resource_source.at(resources[trial-256]).data.size()==1760:trial%2;
        uint32_t source=STARTUP_BASE+0x8000,table=STARTUP_BASE+0x18000;
        uint32_t destination=STARTUP_BASE+0x30000+(trial%4==2 ? 2:0);
        const uint32_t elements[]={0,4,0xfffc,0x00010000,0xffff8000,0x7fff0000,0x8000fffc,0xffff0004};
        const uint32_t indices[]={0,1,0x1fff,0x2000,0x3fff,0x4000,0xffff,0x12344001};
        const int32_t strides[]={320,368,16,20,8,0,-4,-320};
        int32_t stride=strides[(trial/8)%8];uint32_t element=elements[trial%8],index=indices[(trial/8)%8];
        if(original_resource) {stride=320;index=3;element=28;}
        if(fault) {stride=320;index=0x4001;element=0x00010000;}
        if(!original_resource && !fault && trial%16==0) destination=source; // exact source/destination alias
        if(!original_resource && !fault && trial%16==1) destination=source+4; // forward source overlap
        const uint32_t low=(uint16_t)element;
        const uint32_t shifted=(element&0xffff0000u)|(low>>1)|(low&0x8000u);
        const int32_t disp=(int16_t)(uint16_t)(index<<2);
        const uint32_t row=destination-shifted;
        const auto put=[&](uint32_t address,uint32_t value) {
            auto* target=arena.map(address,4);for(int i=0;i<4;++i) target[i]=(uint8_t)(value>>((3-i)*8));
            m68k_write_memory_32(address,value);
        };
        put(table+(uint32_t)disp,row);
        // Decoy next entry remains mapped for resource-ID/table faults.
        put(table+(uint32_t)(int32_t)(int16_t)(uint16_t)((index+1)<<2),row+0x1000);
        std::unique_ptr<OIResources::Store> resource_store;
        uint32_t expected_cursor=reserved;
        if(original_resource) {
            const auto& key=resources[trial-256];const auto& gold=g_resource_source.at(key).data;
            resource_store=std::make_unique<OIResources::Store>(arena);resource_store->bind(17,fork);
            const uint32_t handle=resource_store->get(0x50494334,std::get<2>(key));
            const auto* master=arena.map(handle,4);
            source=(uint32_t)master[0]<<24|(uint32_t)master[1]<<16|(uint32_t)master[2]<<8|master[3];
            m68k_write_memory_32(STARTUP_BASE+reserved,STARTUP_BASE+reserved+4);
            for(unsigned i=0;i<gold.size();++i) m68k_write_memory_8(STARTUP_BASE+reserved+4+i,gold[i]);
            expected_cursor=reserved+4+(uint32_t)gold.size();
            ++raw;
        }
        const uint32_t args[]={(uint32_t)stride,index,element,table,source};
        const bool returned=colour_blit_original(wide ? 0x20e4:0x1dec,args);
        g_colour_blit_runtime=&kColourBlitRuntime;g_blit_fault=fault;
        std::string exception;
        try {
            (wide ? func_jt034:func_jt033)(stride+(fault==2 ? 4:0),(int32_t)(index+(fault==3 ? 1:0)),
                (int32_t)(fault==4 ? (uint16_t)element:element),table,source+(fault==1 ? 4:0));
        } catch(const std::exception&) {exception="native.record_boundary";}
        g_blit_write_tracking=false;
        std::string difference=colour_blit_difference(arena,STARTUP_BASE,args,returned);
        if(difference.empty()) difference=exception;
        if(difference.empty() && arena.cursor()!=expected_cursor) difference="allocation.cursor";
        if(difference.empty() && resource_store && (resource_store->loads()!=1 || resource_store->records().size()!=1))
            difference="resource.loaded_owner";
        if(g_blit_writes[1].size()!=(wide ? 396u:256u) && difference.empty()) difference="original.writes.count";
        if(fault) {
            ++faults;detected+=!difference.empty();
            printf("COLOUR_BLIT_FAULT %u first=%s\n",fault,difference.empty() ? "UNDETECTED":difference.c_str());
            if(difference.empty()) ++failures;
        } else {
            ++cases;if(!difference.empty()) {++failures;if(failures<8) printf("DIFF colour blit case=%u first=%s\n",trial,difference.c_str());}
        }
        g_blit_arena=nullptr;g_colour_blit_runtime=nullptr;g_blit_fault=0;
    }
    printf("Owned colour blitters: %d cases, %d original PIC4 records, %d failures\n",cases,raw,failures);
    printf("Colour blitter fault sensitivity: %d/%d meaningful divergences detected\n",detected,faults);
    printf("RESULT: INCOMPLETE (live QuickDraw, natural dispatch/navigation, native CPU/SR/stack unverified)\n");
    return failures;
}

static int drive_colour_blit_boundaries() {
    int failures=0,rejected=0;
    for(unsigned wide=0;wide<2;++wide) for(unsigned fault=0;fault<6;++fault) {
        MacOwnedArena arena(STARTUP_BASE,0x10000,0x55);arena.allocate(0x10000,false);
        g_blit_arena=&arena;g_blit_fault=0;
        auto* table=arena.map(STARTUP_BASE+0x2000,4);
        const uint32_t destination=fault==3 ? STARTUP_BASE+0xfff0:STARTUP_BASE+0x3000;
        for(unsigned i=0;i<4;++i) table[i]=(uint8_t)(destination>>((3-i)*8));
        const auto before=arena.storage();const auto a5_before=g_a5.raw;
        g_blit_writes[0].clear();g_blit_write_tracking=true;
        const ColourBlitRuntime missing_mapper{nullptr,colour_blit_native_write};
        g_colour_blit_runtime=fault==0 ? &missing_mapper:&kColourBlitRuntime;
        const uintptr_t source=fault==1 ? STARTUP_BASE+0x10000:fault==2 ? STARTUP_BASE+0x1001:
                               fault==4 ? 0xfffffe:STARTUP_BASE+0x1000;
        const uintptr_t pointer=fault==5 ? (uintptr_t)UINT32_MAX+1:STARTUP_BASE+0x2000;
        bool caught=false;
        try {(wide ? func_jt034:func_jt033)(320,0,0,pointer,source);}
        catch(const std::exception&) {caught=true;}
        g_blit_write_tracking=false;
        if(caught && before==arena.storage() && a5_before==g_a5.raw && g_blit_writes[0].empty()) ++rejected;
        else {++failures;printf("DIFF colour blit storage case=%u first=boundary.before_mutation\n",wide*6+fault);}
        g_colour_blit_runtime=nullptr;g_blit_arena=nullptr;
    }
    printf("Colour blitter storage boundaries: %d rejected before mutation, %d failures\n",rejected,failures);
    return failures;
}

// Explicit post-return probes, without fabricating a title/gameplay state or
// asserting that original natural dispatch called these movers at this point.
static std::pair<int,std::string> startup_colour_pixels(unsigned trial) {
    std::vector<ResourceKey> selected;
    for(unsigned size:{1024u,1760u}) {
        std::vector<ResourceKey> matches;
        for(const auto& [key,loaded]:g_resource_loaded) if(std::get<0>(key)==17 &&
            std::get<1>(key)==0x50494334 && g_resource_source.at(key).data.size()==size) matches.push_back(key);
        if(matches.size()<2) return {0,"resource.loaded_PIC4_sizes"};
        selected.push_back(matches.front());selected.push_back(matches.back());
    }
    int draws=0;
    for(const auto& key:selected) for(unsigned target=0;target<2;++target) {
        const bool wide=g_resource_source.at(key).data.size()==1760;
        const int32_t resource_slot=-0x305e + (std::get<2>(key)-128)*4;
        const int32_t table_slot=target ? -0x1362:-0x135e,pitch_slot=target ? -0x13de:-0x13e2;
        const uint32_t original_handle=startup_read(true,A5_BASE+resource_slot);
        const uint32_t native_handle=g_a5.read32(resource_slot);
        if(original_handle!=g_resource_loaded.at(key).handle || native_handle!=original_handle)
            return {draws,"resource.A5_master_pointer"};
        const uint32_t row=3+trial%5+draws*7,element=8+draws*4;
        const uint32_t args[]={startup_read(true,A5_BASE+pitch_slot),row,element,
                              startup_read(true,A5_BASE+table_slot),startup_read(true,original_handle)};
        const uint32_t cursor=g_startup_arena->cursor();
        const size_t events=g_startup_events[0].size();
        g_blit_writes[0].clear();g_blit_writes[1].clear();g_blit_fault=0;
        const bool returned=colour_blit_original(wide ? 0x20e4:0x1dec,args);
        g_colour_blit_runtime=&kColourBlitRuntime;
        std::string difference;
        try {(wide ? func_jt034:func_jt033)((int32_t)g_a5.read32(pitch_slot),row,element,
                                         g_a5.read32(table_slot),startup_read(false,native_handle));}
        catch(const std::exception& error) {difference=std::string("native.framebuffer_ownership:")+error.what();}
        g_blit_write_tracking=false;g_colour_blit_runtime=nullptr;
        if(difference.empty()) difference=colour_blit_difference(*g_startup_arena,STARTUP_BASE,args,returned);
        if(difference.empty()) difference=actual_resource_difference();
        if(difference.empty() && (cursor!=g_startup_arena->cursor() || cursor!=g_startup_cursor)) difference="allocation.cursor";
        if(difference.empty() && (events!=g_startup_events[0].size() || events!=g_startup_events[1].size())) difference="toolbox.count";
        if(difference.empty() && g_blit_writes[1].size()!=(wide ? 396u:256u)) difference="original.writes.count";
        for(unsigned i=0;difference.empty() && i<0x1000;++i) if(startup_read(true,i,1)!=g_lowmem[i])
            difference="lowmem["+std::to_string(i)+"]";
        ++draws;
        if(!difference.empty()) return {draws,"pixel_draw["+std::to_string(draws-1)+"]."+difference};
    }
    return {draws,{}};
}
