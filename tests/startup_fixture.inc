// Declared Toolbox fixtures only. Original CODE bytes/callees are never patched
// or replaced here. Native and oracle own separate bytes and allocation cursors.
static bool g_startup_model=false;
static constexpr uint32_t STARTUP_BASE=0x00c00000u,STARTUP_BYTES=0x200000u;
static constexpr uint32_t STARTUP_RESERVED=0x80000u,STARTUP_STACK_BYTES=0x2000u;
static MacOwnedArena* g_startup_arena=nullptr;
static std::array<uint8_t,STARTUP_STACK_BYTES> g_startup_stack;
static std::array<uint8_t,256> g_startup_above_a5;
static std::array<uint8_t,6> g_startup_coefficients;
struct StartupEvent {
    uint16_t trap;
    std::vector<uint32_t> args;
    StartupTrapResult result;
    bool operator==(const StartupEvent& other) const {
        return trap==other.trap && args==other.args && result.value==other.result.value &&
            result.auxiliary==other.result.auxiliary && result.error==other.result.error;
    }
};
static std::vector<StartupEvent> g_startup_events[2];
static uint32_t g_startup_cursor,g_startup_opens[2],g_startup_regions[2],g_startup_ports[2],g_startup_allocations[2];
static uint16_t g_startup_system_version,g_startup_environment_version;
static uint32_t g_startup_keyboard,g_startup_tick,g_startup_free;
static uint32_t g_startup_fail_allocation,g_startup_missing_picture,g_startup_missing_sound;
static int g_startup_missing_persistence,g_startup_picture_bank;
static int16_t g_startup_sound_file,g_startup_channel_error;
static unsigned g_startup_channel_calls[2];
static unsigned g_startup_fault=0;
struct StartupCheckpoint {
    uint32_t pc,cursor,port,allocation_calls;
    std::vector<uint8_t> a5,heap,lowmem,offscreen_rect,main_locals;
    size_t events;
    std::vector<std::tuple<uint32_t,uint32_t,uint16_t,bool>> palette_records;
    std::map<uint32_t,std::pair<uint32_t,bool>> palette_bindings;
    std::vector<std::array<uint32_t,9>> port_owners;
    uint32_t selected_device=0;
    size_t paint_writes=0;
    size_t sane_events=0;
    std::vector<std::array<uint32_t,4>> window_owners;
};
static std::vector<StartupCheckpoint> g_startup_checkpoints;
static size_t g_startup_native_checkpoint;
static std::string g_startup_checkpoint_difference;
static void startup_native_checkpoint(uint32_t pc);
struct StartupErrorBoundary { uint32_t entry,text; };

static uint8_t* startup_native_map(uint32_t address,uint32_t size) {
    if(!size) return nullptr;
    if(address>=A5_BASE-A5_SIZE && address<A5_BASE && size<=A5_BASE-address)
        return g_a5.raw.data()+address-(A5_BASE-A5_SIZE);
    if(address<0x1000 && size<=0x1000-address) return g_lowmem+address;
    if(address>=A5_BASE && address<A5_BASE+g_startup_above_a5.size() &&
       size<=A5_BASE+g_startup_above_a5.size()-address) return g_startup_above_a5.data()+address-A5_BASE;
    if(address>=CODE_BASE_4+0x152 && address<CODE_BASE_4+0x158 && size<=CODE_BASE_4+0x158-address)
        return g_startup_coefficients.data()+address-CODE_BASE_4-0x152;
    const uint32_t start=STACK_TOP-STARTUP_STACK_BYTES;
    if(address>=start && address<STACK_TOP && size<=STACK_TOP-address)
        return g_startup_stack.data()+address-start;
    return g_startup_arena ? g_startup_arena->map(address,size):nullptr;
}
static uint32_t startup_read(bool oracle,uint32_t address,unsigned size=4) {
    if(oracle) {
        uint32_t value=0;for(unsigned i=0;i<size;++i) value=value<<8|m68k_read_memory_8(address+i);return value;
    }
    const auto* bytes=startup_native_map(address,size);
    if(!bytes) throw std::runtime_error("Unowned native startup fixture read");
    uint32_t value=0;for(unsigned i=0;i<size;++i) value=value<<8|bytes[i];return value;
}
static void startup_write(bool oracle,uint32_t address,uint32_t value,unsigned size=4) {
    if(oracle) {for(unsigned i=0;i<size;++i) m68k_write_memory_8(address+i,(uint8_t)(value>>((size-1-i)*8)));return;}
    auto* bytes=startup_native_map(address,size);
    if(!bytes) throw std::runtime_error("Unowned native startup fixture write");
    for(unsigned i=0;i<size;++i) bytes[i]=(uint8_t)(value>>((size-1-i)*8));
}
static uint32_t startup_allocate(bool oracle,uint32_t size,bool clear) {
    const unsigned index=oracle ? 1:0;
    if(++g_startup_allocations[index]==g_startup_fail_allocation) return 0;
    if(!oracle) return g_startup_arena->allocate(size,clear && g_startup_fault!=2);
    const uint32_t start=(g_startup_cursor+3u)&~3u;
    if(!size || start>STARTUP_BYTES || size>STARTUP_BYTES-start) return 0;
    g_startup_cursor=start+size;
    if(clear) for(uint32_t i=0;i<size;++i) m68k_write_memory_8(STARTUP_BASE+start+i,0);
    return STARTUP_BASE+start;
}
static uint32_t startup_resource(uint32_t type,uint32_t id) {
    if(type==0x50494334u) {
        if(!g_startup_picture_bank || (g_startup_picture_bank==1 && id%3==1)) return 0;
        return STARTUP_BASE+0x2000+(id-128)*0x10;
    }
    if(type==0x736e6420u) return id==g_startup_missing_sound ? 0:STARTUP_BASE+0x3000+(id-4096)*0x10;
    if(type==0x48494748u) return g_startup_missing_persistence&1 ? 0:STARTUP_BASE+0x4000;
    if(type==0x53546154u) return g_startup_missing_persistence&2 ? 0:STARTUP_BASE+0x4010;
    if(type==0x50524546u) return g_startup_missing_persistence&4 ? 0:STARTUP_BASE+0x4020;
    throw std::runtime_error("Undeclared startup resource type");
}
static void startup_rect_values(bool oracle,std::vector<uint32_t>& values,uint32_t address) {
    for(int i=0;i<8;i+=2) values.push_back(startup_read(oracle,address+i,2));
}
#include "startup_resources.inc"
#include "startup_palettes.inc"
#include "startup_ports.inc"
#include "startup_sane.inc"
#include "startup_windows.inc"
static StartupTrapResult startup_effect(bool oracle,uint16_t opcode,std::vector<uint32_t> args) {
    const unsigned side=oracle ? 1:0;
    StartupTrapResult result;
    if(!oracle && g_startup_fault==3 && opcode==0xa9bc) ++args[0];
    if(!oracle && g_startup_fault==6 && opcode==0xaa95) args[0]+=4;
    if(!oracle && g_startup_fault==14 && opcode==0xa9a0 && args[0]==0x50494334 && args[1]==128) ++args[1];
    const auto rd=[&](uint32_t address,unsigned size=4) {return startup_read(oracle,address,size);};
    const auto wr=[&](uint32_t address,uint32_t value,unsigned size=4) {startup_write(oracle,address,value,size);};
    switch(opcode) {
    case 0xa86e:
        // InitGraf screenBits bounds; other defaults are deliberately unproved.
        for(int i=0;i<4;++i) wr(A5_BASE-0x31b2+i*2,rd(STARTUP_BASE+0x100+0x22+i*2,2),2);
        break;
    case 0xa8fe:case 0xa912:case 0xa930:case 0xa9cc:case 0xa97b:case 0xa850:case 0xa063: break;
    case 0xa346:case 0xa746:
        result.value=0x00e00000u+(opcode==0xa746 ? 0x1000:0)+(args[0]&0x1ff)*4;break;
    case 0xa090:
        // SysEnvRec is an input fixture, not an EventRecord. Independent copies.
        for(int i=0;i<16;++i) wr(args[1]+i,0,1);
        wr(args[1],1,2);wr(args[1]+2,g_startup_environment_version,2);
        wr(args[1]+4,!oracle && g_startup_fault==1 ? 0x0606:g_startup_system_version,2);wr(args[1]+9,1,1);break;
    case 0xa994: result.value=17;break;
    case 0xa162: result.value=g_startup_free;result.auxiliary=0x12345678;break;
    case 0xaa2a: result.value=STARTUP_BASE+0x80;break;
    case 0xa8d8: result.value=STARTUP_BASE+0x600+g_startup_regions[side]++*0x40;break;
    case 0xa8a7:
        wr(args[0],args[2],2);wr(args[0]+2,args[1],2);wr(args[0]+4,args[4],2);wr(args[0]+6,args[3],2);break;
    case 0xa8df:
        if(g_startup_colour_ports) {
            const auto rows=oracle ? g_oracle_open_ports:g_startup_colour_ports->records();
            for(const auto& row:rows) if(row[4]==args[0] || row[5]==args[0]) {
                startup_rectangular_region(oracle,args[0],args[1]);break;
            }
        }
        startup_rect_values(oracle,args,args[1]);break;
    case 0xa8dc:case 0xa8e5:case 0xa90c:case 0xa90d:case 0xa909:case 0xa90a:case 0xa8d9:case 0xa937:case 0xa938: break;
    case 0xa924: result.value=STARTUP_BASE+0x900;break;
    case 0xaa46: result.value=g_startup_windows ? startup_new_colour_window(oracle,args):STARTUP_BASE+0x1000;break;
    case 0xa873: g_startup_ports[side]=args[0];break;
    case 0xa874: result.value=g_startup_ports[side];break;
    // Supplied Window Manager selection/resize/move/show effects remain open.
    case 0xa91f:case 0xa91d:case 0xa91b:case 0xa915: break;
    case 0xaa18: result.value=g_startup_palettes ? startup_colour_table(oracle,(int16_t)args[0]):STARTUP_BASE+0x700;break;
    case 0xaa91: result.value=g_startup_palettes ? startup_new_palette(oracle,args):STARTUP_BASE+0x740;break;
    case 0xaa95: if(g_startup_palettes) startup_palette_binding(oracle,args);break;
    // Activation/device CLUT/update effects remain explicitly supplied fixtures.
    case 0xaa94:case 0xaa98:case 0xa87c:case 0xa863: break;
    case 0xaa31: if(g_startup_colour_ports) g_startup_devices[side]=args[0];break;
    case 0xa862:
        if(g_startup_colour_ports && !(g_startup_windows && startup_window_owner(oracle,g_startup_ports[side])) && startup_port_owner(oracle,g_startup_ports[side]))
            startup_port_foreground(oracle,g_startup_ports[side],args[0]);
        break;
    case 0xa8a9:
        wr(args[0],(uint16_t)(rd(args[0],2)+args[2]),2);
        wr(args[0]+2,(uint16_t)(rd(args[0]+2,2)+args[1]),2);
        wr(args[0]+4,(uint16_t)(rd(args[0]+4,2)-args[2]),2);
        wr(args[0]+6,(uint16_t)(rd(args[0]+6,2)-args[1]),2);break;
    case 0xa8a1:case 0xa8a2:case 0xa8a3:case 0xa87b:
        // Window WDEF visibility/colour/drawing is deliberately outside this drive.
        if(g_startup_colour_ports && !(g_startup_windows && startup_window_owner(oracle,g_startup_ports[side]))) if(const auto* owner=startup_port_owner(oracle,g_startup_ports[side])) {
            if(opcode==0xa87b) {
                if(oracle) startup_rectangular_region(true,rd(g_startup_ports[side]+28),args[0]);
                else {
                    std::array<uint8_t,8> rect;
                    for(unsigned i=0;i<8;++i) rect[i]=(uint8_t)rd(args[0]+i,1);
                    g_startup_colour_ports->clip_rect(g_startup_ports[side],rect);
                }
            }
            if(opcode==0xa8a2) startup_port_paint(oracle,g_startup_ports[side],args[0]);
        }
        startup_rect_values(oracle,args,args[0]);args.push_back(g_startup_ports[side]);
        // Observe ordering of the copied GrafPort rectangle at paint time.
        if(opcode==0xa8a2 && args[0]==A5_BASE-0x2e02) startup_rect_values(oracle,args,g_startup_ports[side]+0x10);
        break;
    case 0xa9bc:
        result.value=args[0]==g_startup_missing_picture ? 0:g_actual_resources ?
            actual_resource_get(oracle,0x50494354,(int16_t)args[0]):STARTUP_BASE+0x5000+args[0]*0x10;break;
    case 0xa8f6:
        // Normalize destination by its contents; the compiler's dead stack
        // layout is not evidence. Selected port and handle are significant.
        startup_rect_values(oracle,args,args[1]);args[1]=0;args.push_back(g_startup_ports[side]);break;
    case 0xa9a3: if(g_actual_resources) actual_resource_release(oracle,args[0]);break;
    case 0xa029: if(g_actual_resources) actual_resource_lock(oracle,args[0]);break;
    case 0xa11e:case 0xa31e:
        result.value=startup_allocate(oracle,args[0],opcode==0xa31e);
        if(!oracle && g_startup_fault==7 && g_startup_allocations[0]==1) result.value+=4;
        break;
    case 0xaa00: {
        if(g_startup_colour_ports) {startup_open_owned_port(oracle,args[0]);++g_startup_opens[side];break;}
        const uint32_t handle=STARTUP_BASE+0x400+g_startup_opens[side]++*0x80+(!oracle && g_startup_fault==4 ? 4:0),pixmap=handle+0x20;
        wr(args[0]+2,handle);wr(handle,pixmap);wr(args[0]+0x18,STARTUP_BASE+0x680);
        result.value=handle;result.auxiliary=pixmap;break;
    }
    case 0xa9a0:
        result.value=g_actual_resources ? (args[0]==0x736e6420 && args[1]==g_startup_missing_sound ? 0:
            actual_resource_get(oracle,args[0],(int16_t)args[1])):startup_resource(args[0],args[1]);break;
    case 0xa9eb:
        if(g_startup_sane) {startup_sane_effect(oracle,args);break;}
        // Observe input bytes as well as addresses, even though the numeric
        // results remain supplied fixtures rather than SANE parity evidence.
        if(args[0]==0x200e) {
            if(!oracle && g_startup_fault==9) wr(args[1],rd(args[1],2)+1,2);
            args.push_back(rd(args[1],2));
            for(int i=0;i<8;++i) wr(args[2]+i,0x41+i,1);
        } else {
            if(args[0]==0x1004 || args[0]==0x2006) args.push_back(rd(args[1],args[0]==0x1004 ? 4:2));
            const uint32_t source=args[0]==0x1004 || args[0]==0x2006 ? args[2]:args[1];
            for(int i=0;i<8;++i) args.push_back(rd(source+i,1));
        }
        if(args[0]==0x2010) wr(args[2],42,2);
        break;
    case 0xa997:
        result.value=(uint16_t)g_startup_sound_file;
        if(g_actual_resources && g_startup_sound_file>=0) {
            if(oracle) {g_oracle_sound_bound=true;g_oracle_resource_current=7;}
            else g_actual_resources->bind(7,*g_sound_resource_fork);
            // The real canonical input string is observed; file-open and
            // preload/OS side effects remain explicitly outside this provider.
            const unsigned length=rd(args[0],1);
            for(unsigned i=0;i<=length;++i) args.push_back(rd(args[0]+i,1));
        }
        break;
    case 0xa807:
        result.value=STARTUP_BASE+0x9000+(g_startup_channel_calls[side]++)*0x40;
        wr(args[0],result.value);
        result.error=g_startup_channel_calls[side]==2 ? g_startup_channel_error:0;break;
    case 0xa804:
        args.push_back(rd(args[1],2));args.push_back(rd(args[1]+2,2));args.push_back(rd(args[1]+4));break;
    case 0xa122: {
        result.value=startup_allocate(oracle,4,false);
        if(result.value) {
            result.auxiliary=startup_allocate(oracle,args[0],false);
            wr(result.value,result.auxiliary);
        }
        break;
    }
    case 0xa02e:
        for(uint32_t i=0;i<args[2];++i) wr(args[1]+i,rd(args[0]+i,1),1);break;
    case 0xa998:
        if(g_actual_resources) {if(oracle) g_oracle_resource_current=(int16_t)args[0];else g_actual_resources->use((int16_t)args[0]);}
        break;
    case 0xa9ab:
        if(g_actual_resources) throw std::runtime_error("Original-resource AddResource map/ownership effects are unresolved");
        break;
    case 0xa975: result.value=g_startup_tick;break;
    case 0xa1ad: result.value=args[0]==0x6b626420u ? (!oracle && g_startup_fault==5 ? 0xabcdef:g_startup_keyboard):0x1234;break;
    case 0xa06f:case 0xa033: result.error=0;break;
    default: throw std::runtime_error("Undeclared startup Toolbox effect");
    }
    g_startup_events[side].push_back({opcode,args,result});return result;
}
static StartupTrapResult startup_native_toolbox(uint16_t opcode,std::span<const uint32_t> args) {
    const auto result=startup_effect(false,opcode,{args.begin(),args.end()});
    if(g_startup_windows && opcode==0xaa46) startup_native_checkpoint(0x24fc);
    if(g_startup_sane && opcode==0xa9eb) startup_native_checkpoint(sane_checkpoint_pc((uint16_t)args[0]));
    return result;
}
static void startup_error(uint32_t entry,uint32_t text) {throw StartupErrorBoundary{entry,text+(g_startup_fault==8 ? 2:0)};}
static const StartupRuntime kStartupRuntime{STACK_TOP,CODE_BASE_4,startup_native_map,startup_native_toolbox,startup_error,startup_native_checkpoint};
static StartupTrapResult startup_call(uint16_t opcode,std::initializer_list<uint32_t> args={}) {
    return startup_native_toolbox(opcode,{args.begin(),args.size()});
}
static void startup_set_device(uint32_t handle) {startup_call(0xaa31,{handle});}
static uint32_t startup_new_pointer(uint32_t size,bool clear) {return startup_call(clear ? 0xa31e:0xa11e,{size}).value;}
static void startup_open_port(uint32_t port) {
    startup_call(0xaa00,{port});
    if(g_startup_colour_ports) startup_native_checkpoint(0x4019c);
}
static void startup_allocation_error(uint32_t text) {startup_error(0x35e6,text);}
static const ColourPortRuntime kStartupPorts{startup_set_device,startup_new_pointer,startup_open_port,startup_allocation_error,startup_native_map};
static void startup_set_port(uint32_t port) {startup_call(0xa873,{port});}
static uint32_t startup_get_port() {return startup_call(0xa874).value;}
static void startup_fore_color(uint32_t colour) {startup_call(0xa862,{colour});}
static void startup_clip(uint32_t rect) {startup_call(0xa87b,{rect});}
static void startup_region(uint32_t rect,uint32_t region) {startup_call(0xa8df,{region,rect});}
static void startup_paint(uint32_t rect) {startup_call(0xa8a2,{rect});}
static void startup_picture_call(uint16_t id,uint32_t port,uint16_t h,uint16_t v) {func_jt048(id,port,(int16_t)h,(int16_t)v);}
static void startup_set_rect(uint32_t rect,uint16_t left,uint16_t top,uint16_t right,uint16_t bottom) {startup_call(0xa8a7,{rect,left,top,right,bottom});}
static const OffscreenRuntime kStartupOffscreen{STACK_TOP-0x256-16,startup_set_port,startup_fore_color,startup_clip,startup_region,startup_paint,startup_picture_call,startup_set_rect};
static uint32_t startup_get_picture(uint16_t id) {return startup_call(0xa9bc,{id}).value;}
static void startup_draw_picture(uint32_t handle,const Rect& rect) {
    // Supply separately owned temporary bytes for the native Rect. Normalize
    // only this argument address; picture destination contents remain exact.
    constexpr uint32_t scratch=STACK_TOP-STARTUP_STACK_BYTES;
    startup_write(false,scratch,(uint16_t)rect.top,2);startup_write(false,scratch+2,(uint16_t)rect.left,2);
    startup_write(false,scratch+4,(uint16_t)rect.bottom,2);startup_write(false,scratch+6,(uint16_t)rect.right,2);
    startup_call(0xa8f6,{handle,scratch});
}
static void startup_release_picture(uint32_t handle) {startup_call(0xa9a3,{handle});}
static const PictureRuntime kStartupPictures{startup_get_port,startup_set_port,startup_get_picture,startup_native_map,startup_allocation_error,startup_draw_picture,startup_release_picture};

static int startup_oracle_trap(int opcode) {
    const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
    const auto rd=[&](uint32_t address,unsigned size=4) {return startup_read(true,address,size);};
    std::vector<uint32_t> args;uint32_t consumed=0,result_width=0;
    bool register_result=false;
    switch(opcode) {
    case 0xa86e:case 0xa97b:case 0xa873:case 0xa91f:case 0xa915:case 0xaa94:
    case 0xa909:case 0xa8d9:case 0xa862:case 0xa863:case 0xa87c:case 0xa9a3:case 0xa997:
    case 0xa8a1:case 0xa8a2:case 0xa8a3:case 0xa87b:case 0xaa31:case 0xaa00:
        args={rd(sp)};consumed=4;if(opcode==0xa997) result_width=2;break;
    case 0xa8fe:case 0xa912:case 0xa930:case 0xa9cc:case 0xa850:case 0xa937:case 0xa063: break;
    case 0xa938: args={rd(sp,2)};consumed=2;break;
    case 0xa346:case 0xa746: args={m68k_get_reg(nullptr,M68K_REG_D0)&0xffffu};register_result=true;break;
    case 0xa090: args={m68k_get_reg(nullptr,M68K_REG_D0)&0xffffu,m68k_get_reg(nullptr,M68K_REG_A0)};register_result=true;break;
    case 0xa162:case 0xa1ad:case 0xa033:case 0xa06f:
        register_result=true;
        if(opcode==0xa1ad) args={m68k_get_reg(nullptr,M68K_REG_D0)};
        if(opcode==0xa033) args={m68k_get_reg(nullptr,M68K_REG_A0)};
        if(opcode==0xa06f) args={m68k_get_reg(nullptr,M68K_REG_A0),m68k_get_reg(nullptr,M68K_REG_D0)&0xffffu};
        break;
    case 0xa994: result_width=2;break;
    case 0xaa2a:case 0xa8d8:case 0xa924:case 0xa975: result_width=4;break;
    case 0xaa46: args={rd(sp+8,2),rd(sp+4),rd(sp)};consumed=10;result_width=4;break;
    case 0xaa18:case 0xa9bc: args={rd(sp,2)};consumed=2;result_width=4;break;
    case 0xaa91: args={rd(sp+8,2),rd(sp+4),rd(sp+2,2),rd(sp,2)};consumed=10;result_width=4;break;
    case 0xaa95: args={rd(sp+6),rd(sp+2),rd(sp,1)};consumed=10;break;
    case 0xa91d:case 0xa91b: args={rd(sp+6),rd(sp+4,2),rd(sp+2,2),rd(sp,1)};consumed=10;break;
    case 0xa8a7: args={rd(sp+8),rd(sp+6,2),rd(sp+4,2),rd(sp+2,2),rd(sp,2)};consumed=12;break;
    case 0xa8a9: args={rd(sp+4),rd(sp+2,2),rd(sp,2)};consumed=8;break;
    case 0xa8df:case 0xa8dc:case 0xa90c:case 0xa90d:case 0xa90a:case 0xa8f6:
        args={rd(sp+4),rd(sp)};consumed=8;break;
    case 0xa8e5: args={rd(sp+8),rd(sp+4),rd(sp)};consumed=12;break;
    case 0xa874: args={};consumed=4;break;
    case 0xa9a0: args={rd(sp+2),rd(sp,2)};consumed=6;result_width=4;break;
    case 0xa029: args={m68k_get_reg(nullptr,M68K_REG_A0)};break;
    case 0xa11e:case 0xa31e:case 0xa122: args={m68k_get_reg(nullptr,M68K_REG_D0)};register_result=true;break;
    case 0xaa98:case 0xa998: args={rd(sp,2)};consumed=2;break;
    case 0xa9eb: {
        const uint16_t selector=(uint16_t)rd(sp,2);
        args={selector};
        if(selector==0x16) {args.push_back(rd(sp+2));consumed=6;}
        else {args.push_back(rd(sp+6));args.push_back(rd(sp+2));consumed=10;}
        break;
    }
    case 0xa807: args={rd(sp+10),rd(sp+8,2),rd(sp+4),rd(sp)};consumed=14;result_width=2;break;
    case 0xa804: args={rd(sp+4),rd(sp)};consumed=8;result_width=2;break;
    case 0xa02e: args={m68k_get_reg(nullptr,M68K_REG_A0),m68k_get_reg(nullptr,M68K_REG_A1),m68k_get_reg(nullptr,M68K_REG_D0)};break;
    case 0xa9ab: args={rd(sp+10),rd(sp+6),rd(sp+4,2),rd(sp)};consumed=14;break;
    default:
        ++g_replay_unmodeled_traps;fprintf(stderr,"Startup rejected undeclared trap %04X\n",opcode);return 0;
    }
    const auto result=startup_effect(true,(uint16_t)opcode,args);
    if(opcode==0xa874) startup_write(true,rd(sp),result.value);
    if(register_result) {
        if(opcode==0xa346 || opcode==0xa746 || opcode==0xa11e || opcode==0xa31e || opcode==0xa122)
            m68k_set_reg(M68K_REG_A0,result.value);
        else if(opcode==0xa162) {m68k_set_reg(M68K_REG_D0,result.value);m68k_set_reg(M68K_REG_A0,result.auxiliary);}
        else if(opcode==0xa1ad) {m68k_set_reg(M68K_REG_A0,result.value);m68k_set_reg(M68K_REG_D0,(uint16_t)result.error);}
        else m68k_set_reg(M68K_REG_D0,(uint16_t)result.error);
    }
    if(result_width) startup_write(true,sp+consumed,result_width==2 && (opcode==0xa804 || opcode==0xa807) ? (uint16_t)result.error:result.value,result_width);
    m68k_set_reg(M68K_REG_SP,sp+consumed);return 1;
}
