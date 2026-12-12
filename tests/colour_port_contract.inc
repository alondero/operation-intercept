// Real JT044 with real divide/multiply, explicit Toolbox fixture, no CODE patches.
static int drive_jt044() {
    install_a5_jumptable_thunks();
    g_colour_port_model=g_replay_strict_traps=true;
    g_colour_port_runtime=&kColourPortRuntime;
    int cases=0,returned_cases=0,error_cases=0,chain_cases=0,chain_failures=0,failures=0;
    int pointer_failures=0,rowbyte_failures=0,bounds1_failures=0,bounds2_failures=0,event_failures=0;
    int chain_pitch_failures=0,chain_base_failures=0;
    uint32_t seed=0x440180u;
    auto next=[&]() {seed=seed*1664525u+1013904223u;return seed;};
    auto trial=[&](uint16_t top,uint16_t left,uint16_t width,uint16_t height,bool fail) {
        reset_cpp();
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*17+cases);
        for(int i=0;i<SCRATCH_BYTES;i++) {
            g_scratch[i]=(uint8_t)(i*31+cases);wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        }
        const bool a5_rect=cases%2==0;
        const uint32_t rect=a5_rect ? A5_BASE-0x2e02 : SCRATCH_GMEM_BASE+0x100;
        const uint16_t bounds[]={top,left,(uint16_t)(top+height),(uint16_t)(left+width)};
        for(int i=0;i<4;i++) {
            if(a5_rect) g_a5.write16(-0x2e02+i*2,bounds[i]);
            else g_a5.write16_abs(rect+i*2,bounds[i]);
            m68k_write_memory_16(rect+i*2,bounds[i]);
        }
        g_a5.write32(-0x30e6,SCRATCH_GMEM_BASE+0x80);
        for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        g_colour_port_native_cursor=g_colour_port_oracle_cursor=0x2000;
        g_colour_port_force_failure=fail;
        g_colour_port_native_events.clear();g_colour_port_oracle_events.clear();
        g_replay_unmodeled_traps=0;
        m68k_write_memory_32(STACK_TOP,SENTINEL);
        m68k_write_memory_32(STACK_TOP+4,rect);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        const unsigned saved_regs[]={M68K_REG_D6,M68K_REG_D7,M68K_REG_A2,M68K_REG_A3,M68K_REG_A4};
        for(unsigned reg:saved_regs) m68k_set_reg((m68k_register_t)reg,0x440000u+reg);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_4+0x180);
        bool returned=false,error_boundary=false;
        for(int step=0;step<50000;step++) {
            const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
            if(pc==SENTINEL) {returned=true;break;}
            if(pc==CODE_BASE_5+0x35e6) {
                const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
                g_colour_port_oracle_events.push_back({'E',{m68k_read_memory_32(sp+4)}});
                error_boundary=true;break;
            }
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }
        const uint32_t oracle_result=m68k_get_reg(nullptr,M68K_REG_D0);
        uint32_t native_result=0;bool native_error=false;
        try {native_result=func_jt044(rect);} catch(const ColourPortErrorBoundary&) {native_error=true;}
        bool regs=true;
        if(returned) for(unsigned reg:saved_regs)
            regs=regs && m68k_get_reg(nullptr,(m68k_register_t)reg)==0x440000u+reg;
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==(error_boundary ? STACK_TOP-44:STACK_TOP+4);
        int a5_first=-1,heap_first=-1;
        for(int i=0;i<A5_SIZE;i++) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) {heap_first=i;break;}
        const uint32_t pm=SCRATCH_GMEM_BASE+0x220;
        pointer_failures+=m68k_read_memory_32(pm)!=g_a5.read32_abs(pm);
        rowbyte_failures+=m68k_read_memory_16(pm+4)!=g_a5.read16_abs(pm+4);
        bounds1_failures+=m68k_read_memory_32(pm+6)!=g_a5.read32_abs(pm+6);
        bounds2_failures+=m68k_read_memory_32(pm+10)!=g_a5.read32_abs(pm+10);
        event_failures+=g_colour_port_native_events!=g_colour_port_oracle_events;
        bool same=(returned || error_boundary) && native_error==error_boundary && balanced && regs &&
            !g_replay_unmodeled_traps && a5_first<0 && heap_first<0 &&
            g_colour_port_native_cursor==g_colour_port_oracle_cursor &&
            g_colour_port_native_events==g_colour_port_oracle_events;
        if(returned) {
            const uint16_t row_bytes=(uint16_t)((int16_t)width/2);
            const uint32_t pixmap=SCRATCH_GMEM_BASE+0x220;
            same=same && native_result==oracle_result && native_result==SCRATCH_GMEM_BASE+0x2000 &&
                g_a5.read16_abs(pixmap+4)==(uint16_t)(row_bytes+0x8000u) &&
                g_a5.read32_abs(pixmap+6)==((uint32_t)top<<16|left) &&
                g_a5.read32_abs(pixmap+10)==((uint32_t)bounds[2]<<16|bounds[3]);
            returned_cases++;
        } else if(error_boundary) error_cases++;
        if(!same) {
            if(failures<5) printf("DIFF colour port case=%d A5=%d heap=%d return=%d error=%d stack=%d regs=%d events=%d\n",
                cases,a5_first,heap_first,returned,error_boundary,balanced,regs,
                g_colour_port_native_events==g_colour_port_oracle_events);
            failures++;
        }
        if(returned && same) {
            // Keep each side's independently produced port. GetMainDevice's
            // master pointer/PixMap and table allocations are explicit fixtures.
            auto seed_memory=[&](uint32_t address,uint32_t value) {
                m68k_write_memory_32(address,value);g_a5.write32_abs(address,value);
            };
            seed_memory(SCRATCH_GMEM_BASE+0x80,SCRATCH_GMEM_BASE+0xa0);
            seed_memory(SCRATCH_GMEM_BASE+0xa0+0x16,SCRATCH_GMEM_BASE+0xc0);
            seed_memory(SCRATCH_GMEM_BASE+0xc0,SCRATCH_GMEM_BASE+0xe0);
            seed_memory(SCRATCH_GMEM_BASE+0xe0,SCRATCH_GMEM_BASE+0x700);
            m68k_write_memory_16(SCRATCH_GMEM_BASE+0xe4,0xc140);
            g_a5.write16_abs(SCRATCH_GMEM_BASE+0xe4,0xc140);
            const uint16_t rows=cases%65,columns=(cases*7)%65;
            for(auto field:std::vector<Seed>{{-0x2e06,2,rows},{-0x2dfe,2,columns},
                {-0x30c6,4,native_result},{-0x135e,4,SCRATCH_GMEM_BASE+0xa000},
                {-0x1362,4,SCRATCH_GMEM_BASE+0xb000}}) {
                if(field.width==2) {g_a5.write16(field.off,field.val);m68k_write_memory_16(A5_BASE+field.off,field.val);}
                else {g_a5.write32(field.off,field.val);m68k_write_memory_32(A5_BASE+field.off,field.val);}
            }
            m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);
            m68k_set_reg(M68K_REG_SP,STACK_TOP);m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x267e);
            bool reached=false;
            for(int step=0;step<50000;step++) {
                if(m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE_5+0x2816) {reached=true;break;}
                m68k_execute(1);if(g_replay_unmodeled_traps) break;
            }
            func_seg5_colour_startup_tables();
            bool chain_same=reached && m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP &&
                m68k_get_reg(nullptr,M68K_REG_D6)==g_a5.read32_abs(SCRATCH_GMEM_BASE+0x220) &&
                !g_replay_unmodeled_traps;
            for(int i=0;i<A5_SIZE;i++) chain_same=chain_same && rb(A5_BASE-A5_SIZE+i)==g_a5.raw[i];
            for(int i=0;i<SCRATCH_BYTES;i++) chain_same=chain_same && rb(SCRATCH_GMEM_BASE+i)==g_scratch[i];
            // The first entry must use the pixel allocation, not its handle.
            chain_same=chain_same && g_a5.read32_abs(SCRATCH_GMEM_BASE+0xb000)==
                g_a5.read32_abs(SCRATCH_GMEM_BASE+0x220) &&
                g_a5.read32(-0x137c)==SCRATCH_GMEM_BASE+0x200 && g_a5.read32(-0x13e2)==320;
            chain_pitch_failures+=m68k_read_memory_32(A5_BASE-0x13e2)!=g_a5.read32(-0x13e2);
            chain_base_failures+=m68k_read_memory_32(SCRATCH_GMEM_BASE+0xb000)!=g_a5.read32_abs(SCRATCH_GMEM_BASE+0xb000);
            if(!chain_same) {if(chain_failures<5) printf("DIFF colour startup chain case=%d\n",cases);chain_failures++;}
            chain_cases++;
        }
        cases++;
    };
    const uint16_t origins[]={0,1,32767,32768,65535,100,640};
    const uint16_t widths[]={0,1,2,3,15,64,736,32767,32768,65535};
    const uint16_t heights[]={0,1,2,32,576,32768};
    for(uint16_t origin:origins) for(uint16_t width:widths) for(uint16_t height:heights)
        trial(origin,(uint16_t)(origin+7),width,height,false);
    for(uint16_t origin:origins) for(uint16_t width:{2,3}) trial(origin,origin,width,32,true);
    for(int i=0;i<256;i++) {
        const uint16_t top=next()>>16,left=next()>>16,width=next()>>16,height=next()>>16;
        trial(top,left,width,height,false);
    }
    g_colour_port_runtime=nullptr;g_colour_port_model=g_colour_port_force_failure=false;
    g_replay_strict_traps=false;g_replay_unmodeled_traps=0;
    printf("Colour port contract: %d cases, %d returned, %d JT063 boundaries, %d failures; Toolbox ownership unverified\n",
        cases,returned_cases,error_cases,failures);
    printf("Colour startup chain: %d cases, %d failures; device/port fixtures remain modeled\n",chain_cases,chain_failures);
    printf("Colour output failures: pixels=%d rowBytes=%d bounds-top-left=%d bounds-bottom-right=%d events=%d chain-pitch=%d chain-base=%d\n",
        pointer_failures,rowbyte_failures,bounds1_failures,bounds2_failures,event_failures,chain_pitch_failures,chain_base_failures);
    return failures+chain_failures;
}

// Two full-size ports retain independent owned native and original heaps.
static int drive_owned_colour_ports() {
    install_a5_jumptable_thunks();
    int failures=0,cases=0,chain_failures=0;
    for(int trial=0;trial<32;++trial) {
        const uint8_t poison=(uint8_t)(0x69+trial);
        MacOwnedArena arena(COLOUR_OWNED_BASE,COLOUR_OWNED_BYTES,poison);
        const uint32_t fixtures=arena.allocate(0x2000,false);
        bool same=fixtures==COLOUR_OWNED_BASE && !arena.map(fixtures+0x2000,1) &&
            !arena.map(fixtures+0x1fff,2) && !arena.map(0xfffffffcu,8);
        for(uint32_t i=0;i<COLOUR_OWNED_BYTES;++i) wb(COLOUR_OWNED_BASE+i,poison);
        reset_cpp();
        for(int i=0;i<A5_SIZE;++i) g_a5.raw[i]=(uint8_t)(i*17+trial);
        g_a5.write32(A5World::kMainDevice,COLOUR_OWNED_BASE+0x80);
        for(int i=0;i<A5_SIZE;++i) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        g_colour_owned_arena=&arena;
        g_colour_owned_native_opens=g_colour_owned_oracle_opens=0;
        g_colour_port_oracle_cursor=0x2000;
        g_colour_port_force_failure=false;
        g_colour_port_model=g_replay_strict_traps=true;
        g_colour_port_runtime=&kOwnedColourPortRuntime;
        g_colour_port_native_events.clear();g_colour_port_oracle_events.clear();
        const uint16_t widths[]={736,640,737,1024},heights[]={576,480,577,768};
        uint32_t native_ports[2]={};
        for(int port_index=0;port_index<2;++port_index) {
            const uint16_t width=widths[trial%4],height=heights[trial%4];
            const uint16_t top=(uint16_t)(trial*2000),left=(uint16_t)(trial*1700);
            const uint16_t bounds[]={top,left,(uint16_t)(top+height),(uint16_t)(left+width)};
            const uint32_t rect=port_index ? COLOUR_OWNED_BASE+0x100:A5_BASE-0x2e02;
            for(int i=0;i<4;++i) {
                if(port_index) {
                    uint8_t* bytes=arena.map(rect+i*2,2);
                    bytes[0]=(uint8_t)(bounds[i]>>8);bytes[1]=(uint8_t)bounds[i];
                } else g_a5.write16(-0x2e02+i*2,bounds[i]);
                m68k_write_memory_16(rect+i*2,bounds[i]);
            }
            m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_32(STACK_TOP+4,rect);
            m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
            m68k_set_reg(M68K_REG_PC,CODE_BASE_4+0x180);
            g_replay_unmodeled_traps=0;
            bool returned=false;
            for(int step=0;step<50000;++step) {
                if(m68k_get_reg(nullptr,M68K_REG_PC)==SENTINEL) {returned=true;break;}
                if(m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE_5+0x35e6) break;
                m68k_execute(1);
            }
            const uint32_t original_port=m68k_get_reg(nullptr,M68K_REG_D0);
            const uint32_t native_port=func_jt044(rect);
            native_ports[port_index]=native_port;
            same=same && returned && !g_replay_unmodeled_traps && native_port==original_port &&
                m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4 &&
                arena.cursor()==g_colour_port_oracle_cursor &&
                g_colour_port_native_events==g_colour_port_oracle_events;
            int heap_first=-1,a5_first=-1;
            for(uint32_t i=0;i<COLOUR_OWNED_BYTES;++i)
                if(rb(COLOUR_OWNED_BASE+i)!=arena.storage()[i]) {heap_first=(int)i;break;}
            for(int i=0;i<A5_SIZE;++i)
                if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
            same=same && heap_first<0 && a5_first<0;
            // Verify original-size allocations, exact clear extent, and stable
            // earlier ports after the second creation. No 64-KiB truncation.
            const uint32_t handle=COLOUR_OWNED_BASE+0x200+port_index*0x80;
            const uint32_t pixel=m68k_read_memory_32(handle+0x20);
            const uint32_t byte_count=(width/2)*height;
            uint8_t* buffer=arena.map(pixel,byte_count);
            same=same && buffer && !arena.map(pixel,byte_count+1);
            if(buffer) for(uint32_t i=0;i<byte_count;++i) same=same && buffer[i]==0;
            if(!same) {
                if(failures<5) printf("DIFF owned colour port trial=%d port=%d A5=%d heap=%d\n",trial,port_index,a5_first,heap_first);
                failures++;
            }
            cases++;
        }
        // Compose the independently produced second port with real startup
        // table blocks. Device links and table allocations are supplied inputs.
        const uint32_t table1=arena.allocate(0x1f40,false),table2=arena.allocate(0x1f40,false);
        const auto native_long=[&](uint32_t address) {
            const auto* bytes=arena.map(address,4);
            return (uint32_t)bytes[0]<<24|(uint32_t)bytes[1]<<16|(uint32_t)bytes[2]<<8|bytes[3];
        };
        const uint32_t second_port=native_ports[1];
        const uint32_t first_pixels=native_long(COLOUR_OWNED_BASE+0x220);
        const uint32_t second_pixels=native_long(COLOUR_OWNED_BASE+0x2a0);
        const auto seed_record=[&](uint32_t address,uint32_t value) {
            colour_owned_write32(address,value);m68k_write_memory_32(address,value);
        };
        seed_record(COLOUR_OWNED_BASE+0x80,COLOUR_OWNED_BASE+0xa0);
        seed_record(COLOUR_OWNED_BASE+0xa0+0x16,COLOUR_OWNED_BASE+0xc0);
        seed_record(COLOUR_OWNED_BASE+0xc0,COLOUR_OWNED_BASE+0xe0);
        seed_record(COLOUR_OWNED_BASE+0xe0,first_pixels);
        const uint16_t pitch=(uint16_t)(0xc000u|widths[trial%4]/2);
        auto* pitch_bytes=arena.map(COLOUR_OWNED_BASE+0xe4,2);
        pitch_bytes[0]=(uint8_t)(pitch>>8);pitch_bytes[1]=(uint8_t)pitch;
        m68k_write_memory_16(COLOUR_OWNED_BASE+0xe4,pitch);
        for(auto field:std::vector<Seed>{{-0x2e06,2,(uint32_t)heights[trial%4]-1},
            {-0x2dfe,2,(uint32_t)heights[trial%4]-1},{-0x30c6,4,second_port},
            {-0x135e,4,table1},{-0x1362,4,table2}}) {
            if(field.width==2) {g_a5.write16(field.off,field.val);m68k_write_memory_16(A5_BASE+field.off,field.val);}
            else {g_a5.write32(field.off,field.val);m68k_write_memory_32(A5_BASE+field.off,field.val);}
        }
        m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x267e);
        bool reached=false;
        for(int step=0;step<100000;++step) {
            if(m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE_5+0x2816) {reached=true;break;}
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }
        func_seg5_colour_startup_tables();
        bool chain_same=reached && !g_replay_unmodeled_traps && m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP &&
            m68k_get_reg(nullptr,M68K_REG_D6)==second_pixels &&
            native_long(table1)==first_pixels && native_long(table2)==second_pixels &&
            g_a5.read32(-0x137c)==COLOUR_OWNED_BASE+0x280;
        for(int i=0;i<A5_SIZE;++i) chain_same=chain_same && rb(A5_BASE-A5_SIZE+i)==g_a5.raw[i];
        for(uint32_t i=0;i<COLOUR_OWNED_BYTES;++i) chain_same=chain_same && rb(COLOUR_OWNED_BASE+i)==arena.storage()[i];
        if(!chain_same) {printf("DIFF owned colour startup trial=%d\n",trial);chain_failures++;}
        g_colour_owned_arena=nullptr;
    }
    g_colour_port_runtime=nullptr;g_colour_port_model=g_replay_strict_traps=false;
    g_replay_unmodeled_traps=0;
    printf("Owned colour ports: %d creations, 32 consecutive pairs, 1-MiB independent heaps, %d failures; OpenCPort fixture unverified\n",cases,failures);
    printf("Owned colour startup: 32 full-dimension table chains, %d failures\n",chain_failures);
    return failures+chain_failures;
}

// Real 0x1EAA and its two real JT044 calls, stopping at the real JT048 entry.
static int drive_offscreen_colour_contract(bool complete_picture=false) {
    install_a5_jumptable_thunks();
    int failures=0,cases=0;
    for(int trial=0;trial<64;++trial) {
        const uint8_t poison=(uint8_t)(trial+0x31);
        MacOwnedArena arena(COLOUR_OWNED_BASE,COLOUR_OWNED_BYTES,poison);
        arena.allocate(0x2000,false);
        for(uint32_t i=0;i<COLOUR_OWNED_BYTES;++i) wb(COLOUR_OWNED_BASE+i,poison);
        reset_cpp();
        for(int i=0;i<A5_SIZE;++i) g_a5.raw[i]=(uint8_t)(trial+i*19);
        const uint16_t widths[]={640,512,496,737},heights[]={480,342,384,577};
        const uint16_t top=(uint16_t)(trial*997),left=(uint16_t)(trial*1301);
        g_a5.write16(-0x2e0a,top);g_a5.write16(-0x2e08,left);
        g_a5.write16(-0x2e06,(uint16_t)(top+heights[trial%4]));
        g_a5.write16(-0x2e04,(uint16_t)(left+widths[trial%4]));
        g_a5.write16(-0x155c,0);g_a5.write32(-0x30e6,COLOUR_OWNED_BASE+0x80);
        const uint32_t preserved_monochrome_base=g_a5.read32(-0x1370);
        for(int i=0;i<A5_SIZE;++i) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        memset(g_offscreen_local_rect,poison,8);
        for(int i=0;i<8;++i) wb(STACK_TOP-12+i,poison);
        g_colour_owned_arena=&arena;g_offscreen_model=true;
        g_colour_owned_native_opens=g_colour_owned_oracle_opens=0;
        g_colour_port_oracle_cursor=0x2000;g_colour_port_force_failure=false;
        g_colour_port_native_events.clear();g_colour_port_oracle_events.clear();
        g_colour_port_runtime=&kOwnedColourPortRuntime;g_offscreen_runtime=complete_picture ? &kOffscreenCompletedRuntime:&kOffscreenRuntime;
        g_picture_model=complete_picture;g_picture_missing=false;
        g_picture_runtime=complete_picture ? &kPictureRuntime:nullptr;
        if(complete_picture) {
            g_picture_handle=COLOUR_OWNED_BASE+0x800;
            const uint32_t picture=COLOUR_OWNED_BASE+0x820;
            colour_owned_write32(g_picture_handle,picture);m68k_write_memory_32(g_picture_handle,picture);
            const uint16_t frame[]={0,0,342,512};
            for(int i=0;i<4;++i) {
                auto* bytes=arena.map(picture+2+i*2,2);
                bytes[0]=(uint8_t)(frame[i]>>8);bytes[1]=(uint8_t)frame[i];
                m68k_write_memory_16(picture+2+i*2,frame[i]);
            }
        }
        g_colour_port_model=g_replay_strict_traps=g_model_setrect_traps=true;
        g_replay_unmodeled_traps=0;
        m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x1eaa);
        bool reached=false,picture_entered=false;
        for(int step=0;step<50000;++step) {
            if(complete_picture && m68k_get_reg(nullptr,M68K_REG_PC)==SENTINEL) {reached=true;break;}
            if(!picture_entered && m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE_4+0x2e0) {
                const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
                g_colour_port_oracle_events.push_back({'C',{m68k_read_memory_16(sp+4),
                    m68k_read_memory_32(sp+6),m68k_read_memory_16(sp+10),m68k_read_memory_16(sp+12)}});
                picture_entered=true;
                if(!complete_picture) {reached=true;break;}
            }
            m68k_execute(1);if(g_replay_unmodeled_traps) break;
        }
        bool native_boundary=false;
        try {func_seg5_0x1EAA();native_boundary=complete_picture;} catch(const OffscreenPictureBoundary&) {native_boundary=true;}
        bool same=reached && native_boundary && !g_replay_unmodeled_traps &&
            m68k_get_reg(nullptr,M68K_REG_SP)==(complete_picture ? STACK_TOP+4:STACK_TOP-28) &&
            arena.cursor()==g_colour_port_oracle_cursor &&
            g_colour_port_native_events==g_colour_port_oracle_events;
        int a5_first=-1,heap_first=-1;
        for(int i=0;i<A5_SIZE;++i) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
        for(uint32_t i=0;i<COLOUR_OWNED_BYTES;++i)
            if(rb(COLOUR_OWNED_BASE+i)!=arena.storage()[i]) {heap_first=(int)i;break;}
        same=same && a5_first<0 && heap_first<0;
        for(int i=0;i<8;++i) same=same && rb(STACK_TOP-12+i)==g_offscreen_local_rect[i];
        same=same && g_a5.read32(-0x1370)==preserved_monochrome_base;
        if(complete_picture) same=same && picture_entered &&
            g_offscreen_native_port==g_offscreen_oracle_port && g_offscreen_native_port==g_a5.read32(-0x30c6);
        if(!same) {if(failures<5) printf("DIFF offscreen colour trial=%d A5=%d heap=%d boundary=%d events=%d SP=%08X\n",
            trial,a5_first,heap_first,reached,g_colour_port_native_events==g_colour_port_oracle_events,
            (uint32_t)m68k_get_reg(nullptr,M68K_REG_SP));failures++;}
        cases++;
        g_colour_owned_arena=nullptr;g_offscreen_model=false;
    }
    g_offscreen_runtime=nullptr;g_colour_port_runtime=nullptr;g_picture_runtime=nullptr;g_picture_model=false;
    g_colour_port_model=g_replay_strict_traps=g_model_setrect_traps=false;g_replay_unmodeled_traps=0;
    if(complete_picture) printf("Offscreen picture composition: %d completed callers, %d failures; QuickDraw/resource/pixel effects unverified\n",cases,failures);
    else printf("Offscreen colour caller: %d cases, %d failures; original JT048 entry only, QuickDraw/picture effects unverified\n",cases,failures);
    return failures;
}

// Real 0x1EAA in monochrome mode with two real JT046 callees, stopping at
// the real JT048 picture callee. This is the v0 branch the colour-only caller
// used to reject before translation.
static int drive_offscreen_mono_contract() {
    install_a5_jumptable_thunks();
    int failures=0,cases=0;
    auto trial=[&](uint16_t top,uint16_t left,uint16_t bottom,uint16_t right,uint16_t mode) {
        const uint8_t poison=(uint8_t)(cases+0x57);
        reset_cpp();
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*19+cases);
        for(int i=0;i<SCRATCH_BYTES;i++) {
            g_scratch[i]=(uint8_t)(i*31+cases);
            wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        }
        g_a5.write16(-0x2e0a,top);g_a5.write16(-0x2e08,left);
        g_a5.write16(-0x2e06,bottom);g_a5.write16(-0x2e04,right);
        g_a5.write16(-0x155c,mode);
        for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        memset(g_offscreen_local_rect,poison,8);
        for(int i=0;i<8;i++) wb(STACK_TOP-12+i,poison);
        const uint32_t initial_port=SCRATCH_GMEM_BASE+0x700+cases*4;
        g_mono_current_port=initial_port;
        g_mono_port_model=g_offscreen_model=true;
        g_colour_port_native_events.clear();g_colour_port_oracle_events.clear();
        g_mono_port_runtime=&kMonoOffscreenPortRuntime;
        g_colour_port_runtime=&kMonoOffscreenColourRuntime;
        g_offscreen_runtime=&kOffscreenRuntime;
        g_replay_strict_traps=g_model_setrect_traps=true;
        g_replay_unmodeled_traps=0;
        g_jt046_next_alloc=0x1000u;
        mono_native_memerr(0);m68k_write_memory_16(0x220,0);
        m68k_write_memory_32(STACK_TOP,SENTINEL);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x1eaa);
        bool reached=false;
        for(int step=0;step<100000;step++) {
            if(m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE_4+0x2e0) {
                const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
                g_colour_port_oracle_events.push_back({'C',{m68k_read_memory_16(sp+4),
                    m68k_read_memory_32(sp+6),m68k_read_memory_16(sp+10),m68k_read_memory_16(sp+12)}});
                reached=true;break;
            }
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }
        const uint32_t oracle_alloc=g_jt046_next_alloc;
        const uint32_t oracle_sp=m68k_get_reg(nullptr,M68K_REG_SP);
        g_jt046_next_alloc=0x1000u;
        g_mono_current_port=initial_port;
        mono_native_memerr(0);
        bool native_boundary=false;
        try {func_seg5_0x1EAA();} catch(const OffscreenPictureBoundary&) {native_boundary=true;}
        bool same=reached && native_boundary && !g_replay_unmodeled_traps &&
            oracle_sp==STACK_TOP-28 && g_jt046_next_alloc==oracle_alloc &&
            g_colour_port_native_events==g_colour_port_oracle_events &&
            m68k_read_memory_16(0x220)==g_a5.read16_abs(0x220);
        int a5_first=-1,heap_first=-1;
        for(int i=0;i<A5_SIZE;i++) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) {heap_first=i;break;}
        same=same && a5_first<0 && heap_first<0;
        for(int i=0;i<8;i++) same=same && rb(STACK_TOP-12+i)==g_offscreen_local_rect[i];
        uint32_t first_pixels=0;int allocation_count=0;
        for(const auto& event:g_colour_port_oracle_events) {
            if(event.kind!='N') continue;
            allocation_count++;
            if(allocation_count==2) {first_pixels=event.values[1];break;}
        }
        same=same && first_pixels && g_a5.read32(-0x1370)==first_pixels;
        if(!same) {
            if(failures<6) {
                printf("DIFF offscreen mono case=%d A5=%d heap=%d reached=%d native=%d events=%d alloc=%x/%x memerr=%x/%x\n",
                    cases,a5_first,heap_first,reached,native_boundary,
                    g_colour_port_native_events==g_colour_port_oracle_events,
                    oracle_alloc,g_jt046_next_alloc,
                    m68k_read_memory_16(0x220),g_a5.read16_abs(0x220),(unsigned)oracle_sp,
                    [&]{for(int i=0;i<8;i++) if(rb(STACK_TOP-12+i)!=g_offscreen_local_rect[i]) return 0;return 1;}(),
                    g_a5.read32(-0x1370),g_a5.read32(-0x1374));
                const size_t count=std::min(g_colour_port_native_events.size(),g_colour_port_oracle_events.size());
                size_t at=0;while(at<count && g_colour_port_native_events[at]==g_colour_port_oracle_events[at]) at++;
                printf("  event detail at=%u native=%u oracle=%u\n",(unsigned)at,
                    (unsigned)g_colour_port_native_events.size(),(unsigned)g_colour_port_oracle_events.size());
                for(int side=0;side<2;side++) {
                    const auto& events=side ? g_colour_port_oracle_events:g_colour_port_native_events;
                    printf("  %s:",side?"oracle":"native");
                    for(size_t i=at;i<std::min(events.size(),at+8);i++) {
                        printf(" %c",events[i].kind);
                        for(uint32_t v:events[i].values) printf("(%x)",v);
                    }
                    printf("\n");
                }
            }
            failures++;
        }
        cases++;
        g_mono_port_model=g_offscreen_model=false;
    };

    trial(0,0,64,64,1);
    trial(10,20,80,96,0x0800);
    trial(300,400,390,520,0xffff);
    trial(-100,-200,-20,-30,2);
    uint32_t seed=0x51eaa;
    auto next=[&]() {seed=seed*1664525u+1013904223u;return seed;};
    for(int i=0;i<128;i++) {
        const uint16_t left=(uint16_t)(next()%180);
        const uint16_t top=(uint16_t)(next()%180);
        const uint16_t width=(uint16_t)(1+(next()%180));
        const uint16_t height=(uint16_t)(1+(next()%160));
        trial(top,left,(uint16_t)(top+height),(uint16_t)(left+width),(uint16_t)(1+(next()%0x8000)));
    }
    g_mono_port_runtime=nullptr;g_colour_port_runtime=nullptr;g_offscreen_runtime=nullptr;
    g_mono_port_model=g_offscreen_model=g_replay_strict_traps=g_model_setrect_traps=false;
    g_replay_unmodeled_traps=0;
    printf("Offscreen monochrome caller: %d cases, %d failures; original JT048 entry only, QuickDraw/picture effects unverified\n",cases,failures);
    return failures;
}
