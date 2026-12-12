// ASM-SRC: CODE_5.asm:0x244E-0x28D8 -- supported colour controller under the
// declared trap-present, four-bit contracts. This is included in
// seg5.cpp, so the native application and oracle harness link identical code.
// Authentic remains blocked: fixture trap parity is not Macintosh Toolbox parity.
namespace {
class ColourStartup {
    const StartupRuntime& rt;
    static constexpr uint32_t a5=0x00800000u;
    uint32_t main_sp;
    // PLATFORM-ADAPT: ownership -- strict mapped Macintosh byte records.
    uint8_t* map(uint32_t address,uint32_t size) {
        if(size && address>=a5-g_a5.raw.size() && address<a5 && size<=a5-address)
            return g_a5.raw.data()+address-(a5-g_a5.raw.size());
        uint8_t* bytes=size && address<=UINT32_MAX-size ? rt.map_record(address,size):nullptr;
        if(!bytes) {
            std::fprintf(stderr,"Colour startup requires owned Macintosh record %08X + %u\n",address,size);
            std::exit(2);
        }
        return bytes;
    }
    // PLATFORM-ADAPT: owned big-endian record access.
    uint32_t read(uint32_t address,unsigned size=4) {
        const uint8_t* bytes=map(address,size);uint32_t value=0;
        for(unsigned i=0;i<size;++i) value=value<<8|bytes[i];
        return value;
    }
    // PLATFORM-ADAPT: owned big-endian record access.
    void write(uint32_t address,uint32_t value,unsigned size=4) {
        uint8_t* bytes=map(address,size);
        for(unsigned i=0;i<size;++i) bytes[i]=(uint8_t)(value>>((size-1-i)*8));
    }
    // PLATFORM-ADAPT: ownership -- unchecked original nil dereferences are
    // unresolved boundaries, never aliases into the low-memory fixture.
    uint32_t master_data(uint32_t handle) {
        if(!handle) {std::fprintf(stderr,"Colour startup nil handle behavior is unresolved\n");std::exit(kAuthenticityBlocked);}
        const uint32_t data=read(handle);
        if(!data) {std::fprintf(stderr,"Colour startup nil master-pointer behavior is unresolved\n");std::exit(kAuthenticityBlocked);}
        return data;
    }
    // PLATFORM-ADAPT: declared Toolbox calls, with no silent default.
    StartupTrapResult trap(uint16_t opcode,std::initializer_list<uint32_t> args={}) {
        return rt.toolbox(opcode,std::span<const uint32_t>(args.begin(),args.size()));
    }
    // PLATFORM-ADAPT: evidence -- state observer, no original operation added.
    void checkpoint(uint32_t pc) {if(rt.checkpoint) rt.checkpoint(pc);}
    // PLATFORM-ADAPT: original error-callee entry, subsequent behavior unproved.
    void error(uint32_t text,uint32_t entry=0x35e6) {
        rt.error_boundary(entry,text);
        std::fprintf(stderr,"Colour startup error boundary returned without an established callee contract\n");
        std::exit(kAuthenticityBlocked);
    }
    // ASM-SRC: CODE_2.asm:0x124A-0x1272 -- trap-present SysEnvirons wrapper.
    void sys_environs(uint32_t record) {
        if((int16_t)read(0x28e,2)<0) {
            std::fprintf(stderr,"Colour startup SysEnvirons fallback is unresolved\n");std::exit(3);
        }
        const auto available=trap(0xa346,{0x90}).value;
        const auto unimplemented=trap(0xa746,{0x9f}).value;
        if(available==unimplemented) {
            std::fprintf(stderr,"Colour startup SysEnvirons fallback is unresolved\n");std::exit(3);
        }
        trap(0xa090,{1,record});
    }
    // ASM-SRC: CODE_2.asm:0x13B4-0x13DA -- trap-present Gestalt wrapper.
    void gestalt(uint32_t selector,uint32_t record) {
        const auto unimplemented=trap(0xa746,{0xa89f}).value;
        const auto available=trap(0xa346,{0xa0ad}).value;
        if(available==unimplemented) {
            std::fprintf(stderr,"Colour startup Gestalt fallback is unresolved\n");std::exit(3);
        }
        write(record,trap(0xa1ad,{selector}).value);
    }
    // ASM-SRC: CODE_5.asm:0x572E-0x578E -- original System version checks.
    void system_version() {
        const uint32_t record=main_sp-8-16;
        sys_environs(record);
        const int16_t version=(int16_t)read(record+4,2);
        const int16_t major=(int16_t)(version/256),minor=(int16_t)(version%256);
        g_a5.write16(-0x1560,major);
        if(major>=7) g_a5.write16(-0x155e,3);
        else if(major==6 && minor>=7) g_a5.write16(-0x155e,1);
        else error(a5-0xf2);
    }
    // ASM-SRC: CODE_5.asm:0x562E-0x569C -- native four-bit device selection.
    void display_profile() {
        g_a5.write16(-0x13a2,0);
        const uint32_t record=main_sp-8-20;
        sys_environs(record);
        if(!read(record+9,1)) {
            std::fprintf(stderr,"Colour startup requires Color QuickDraw; B&W is outside v1\n");std::exit(3);
        }
        const uint32_t device=master_data(trap(0xaa2a).value);
        const uint32_t pixmap=master_data(read(device+0x16));
        g_a5.write32(-0x13c6,read(device+0x22));
        g_a5.write32(-0x13c2,read(device+0x26));
        if(read(pixmap+0x20,2)!=4) {
            std::fprintf(stderr,"Colour startup depth-selection dialog is unresolved (requires four bits)\n");std::exit(3);
        }
        g_a5.write16(-0x155c,0);
    }
    // ASM-SRC: CODE_5.asm:0x1F88-0x2012 -- region and menu-bar setup.
    void regions() {
        const uint16_t menu_height=(uint16_t)read(0xbaa,2);
        g_a5.write16(-0x30dc,menu_height);
        g_a5.write32(-0x30d2,trap(0xa8d8).value);
        g_a5.write32(-0x30ce,trap(0xa8d8).value);
        trap(0xa8a7,{a5-0x30da,g_a5.read16(-0x31b0),g_a5.read16(-0x31b2),
            g_a5.read16(-0x31ac),(uint16_t)(g_a5.read16(-0x31b2)+menu_height)});
        write(0xbaa,0,2);
        const uint32_t saved=g_a5.read32(-0x30d2),bar=g_a5.read32(-0x30ce),gray=read(0x9ee);
        trap(0xa8dc,{gray,saved});trap(0xa8df,{bar,a5-0x30da});
        trap(0xa8e5,{gray,bar,gray});
        const uint32_t front=trap(0xa924).value;g_a5.write32(-0x30ca,front);
        trap(0xa90c,{front,bar});trap(0xa90d,{front,bar});trap(0xa909,{front});
        trap(0xa90a,{front,bar});trap(0xa8d9,{bar});
    }
    // ASM-SRC: CODE_5.asm:0x0834-0x08DE -- startup picture and frame intent.
    void progress_frame() {
        trap(0xa862,{33});trap(0xa863,{30});trap(0xa8a2,{a5-0x31b2});
        const int16_t adjustment=(int16_t)(g_a5.read16(-0x2e06)-g_a5.read16(-0x2e0a))<=384 ? 60:0;
        func_jt048(130,g_a5.read32(-0x2c94),-1,(int16_t)(100+g_a5.read16(-0x2e0a)-adjustment));
        const uint16_t x=(uint16_t)((int16_t)(g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08)-154)/2+g_a5.read16(-0x2e08));
        const uint16_t y=(uint16_t)(g_a5.read16(-0x2e0a)+170-adjustment);
        const uint32_t rect=main_sp-8-264;
        trap(0xa8a7,{rect,x,y,(uint16_t)(x+154),(uint16_t)(y+14)});
        trap(0xa862,{30});trap(0xa8a9,{rect,1,1});trap(0xa8a1,{rect});
    }
    // ASM-SRC: CODE_5.asm:0x08DE-0x0972 -- progress percentage, not a delay.
    void progress(uint16_t percent,uint32_t parent_sp) {
        const int16_t adjustment=(int16_t)(g_a5.read16(-0x2e06)-g_a5.read16(-0x2e0a))<=384 ? 60:0;
        trap(0xa873,{g_a5.read32(-0x2c94)});
        const uint16_t x=(uint16_t)((int16_t)(g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08)-150)/2+g_a5.read16(-0x2e08));
        const uint16_t y=(uint16_t)(g_a5.read16(-0x2e0a)+172-adjustment);
        // 0x0932 EXT.L deliberately retains only the product's low WORD.
        const int16_t extent=(int16_t)((int32_t)(int16_t)percent*150);
        const uint32_t rect=parent_sp-8-264;
        trap(0xa8a7,{rect,x,y,(uint16_t)(x+extent/100),(uint16_t)(y+10)});
        trap(0xa862,{33});trap(0xaa98,{4});trap(0xa8a3,{rect});trap(0xa87c,{a5-0x3146});
    }
    // ASM-SRC: CODE_4.asm:0x0092-0x0152 -- real PIC4 handles and HLock.
    void pictures() {
        const uint32_t frame=main_sp-2-8;
        for(uint16_t index=1;index<=121;++index) {
            const int32_t slot=-0x305e + (index-1)*4;
            g_a5.write32(slot,0);
            const uint32_t handle=trap(0xa9a0,{0x50494334u,(uint16_t)(127+index)}).value;
            g_a5.write32(slot,handle);
            if(!handle) continue;
            trap(0xa029,{handle});
            if(index%3) continue;
            write(frame-12,(uint16_t)(index*100),2);
            trap(0xa9eb,{0x200e,frame-12,frame-10});
            trap(0xa9eb,{0x1004,rt.code4_base+0x154,frame-10});
            trap(0xa9eb,{0x2006,rt.code4_base+0x152,frame-10});
            trap(0xa9eb,{0x16,frame-10});
            trap(0xa9eb,{0x2010,frame-10,frame-14});
            progress((uint16_t)read(frame-14,2),frame-14-12-2);
        }
    }
    // ASM-SRC: CODE_5.asm:0x0088-0x00B4 -- original sound command.
    void sound_immediate(uint32_t channel,uint32_t parent_sp) {
        const uint32_t command=parent_sp-8-8;
        write(command,3,2);write(command+2,0,2);write(command+4,0);
        if(g_a5.read8(-0x1561)) trap(0xa804,{channel,command});
    }
    // ASM-SRC: CODE_5.asm:0x02D4-0x03E0 -- sound resource/channel startup.
    void sounds() {
        const uint32_t parent=main_sp-2,frame=parent-8,sp=frame-14;
        g_a5.write8(-0x1561,1);
        const int16_t file=(int16_t)trap(0xa997,{a5-0xbac}).value;
        if(file<0) error(a5-0xba4,0x35a2);
        g_a5.write32(-0x30b6,0);
        for(int i=0;i<9;++i) g_a5.write32(-0x30ae + i*4,0);
        for(int i=1;i<=10;++i) {
            const uint32_t handle=trap(0xa9a0,{0x736e6420u,(uint16_t)(4095+i)}).value;
            g_a5.write32(-0x30ae + (i-1)*4,handle);
            if(!handle) error(a5-0xb58);
            progress((uint16_t)(70+i),sp-2);
        }
        trap(0xa807,{a5-0x30b6,0,128,a5+0x2a2});
        sound_immediate(g_a5.read32(-0x30b6),sp-4);
        for(int i=1;i<=(int16_t)g_a5.read16(-0x155e);++i) {
            const uint32_t slot=a5-0x1572+(i-1)*4;
            if(trap(0xa807,{slot,0,128,a5+0x2a2}).error) {
                g_a5.write8(-0x1561,0);error(a5-0xb48,0x35a2);
            }
            sound_immediate(read(slot),sp-4);
        }
        for(int i=1;i<=4;++i) g_a5.write8(-0x1566+i,1);
        // CODE 5 0x0000 bootstrap is reached here; A5 replacement is checked
        // before initialization. No hardcoded replacement A5 is fabricated.
        g_a5.write16(-0x30be,13);g_a5.write16(-0x30bc,123);g_a5.write32(-0x30ba,a5);
    }
    // ASM-SRC: CODE_5.asm:0x57BA-0x5956 and CODE_4.asm:0x1E2E-0x1E84.
    void persistent_resource(uint32_t type,int32_t slot,uint32_t size,uint32_t name) {
        g_a5.write32(slot,0);
        uint32_t handle=trap(0xa9a0,{type,128}).value;g_a5.write32(slot,handle);
        if(handle) return;
        handle=trap(0xa122,{size}).value;g_a5.write32(slot,handle);
        // The original has no nil check. Reject unowned/null master pointers
        // instead of quietly inventing a record or error-dialog return.
        const uint32_t data=master_data(handle);
        if(type==0x48494748u) {
            for(int i=1;i<=20;++i) {
                write(data+0x1500+i*4,0);
                trap(0xa02e,{a5-0xb2,data+i*0x100,250});
            }
        } else if(type==0x53546154u) {
            for(int i=0;i<30;++i) {
                write(data+i*4,UINT32_MAX);
                for(uint32_t bank:{0x78u,0xf0u,0x168u,0x1e0u,0x258u}) write(data+bank+i*4,0);
            }
        } else {
            write(data+4,0,2);write(data+2,1,2);write(data,1,2);
            const uint16_t offsets[]={10,12,6,8,14,18,16},values[]={123,124,126,125,55,12,53};
            for(int i=0;i<7;++i) write(data+offsets[i],values[i],2);
        }
        trap(0xa998,{g_a5.read16(-0x13bc)});trap(0xa9ab,{handle,type,128,name});
    }
    // ASM-SRC: CODE_5.asm:0x28D8-0x2946 and CODE_2.asm:0x15C2-0x15DC.
    void vbl() {
        g_a5.write32(-0x13ba,0);g_a5.write32(-0x13a8,a5);
        g_a5.write32(-0x13b0,a5+0x1c2);g_a5.write16(-0x13ac,1);
        g_a5.write16(-0x13b2,1);g_a5.write16(-0x13aa,0);
        if(g_a5.read8(-0x30f5)) {
            const uint16_t key=(uint16_t)~read(master_data(g_a5.read32(-0x30e6)),2);
            uint32_t handle=0;
            if(key<read(0x1d2,2)) handle=read(read(0x11c)+(uint32_t)(int16_t)(uint16_t)(key<<2));
            g_a5.write16(-0x13a4,(int16_t)(int8_t)read(master_data(handle)+0x28,1));
            trap(0xa06f,{a5-0x13b6,g_a5.read16(-0x13a4)});
        } else trap(0xa033,{a5-0x13b6});
    }
    // ASM-SRC: CODE_7.asm:0x001C-0x011C -- owned movement record arrays.
    void motion_allocate(uint16_t index) {
        const int32_t record=-0x22c8+index*46;
        const int16_t count=(int8_t)g_a5.read8(record);
        const uint32_t wide=(uint32_t)(count*2+2),narrow=(uint32_t)(count+1);
        const uint16_t slots[]={0x12,0x1e,0xa,2,0x16,0x1a,0xe,6,0x22,0x26,0x2a};
        for(uint16_t slot:slots) {
            const uint32_t allocation=trap(0xa11e,{slot==0x12 || slot==0x16 || slot==0x26 || slot==0x2a ? wide:narrow}).value;
            g_a5.write32(record+slot,allocation);
            if(!allocation) {std::fprintf(stderr,"Colour startup movement allocation failure is unresolved\n");std::exit(kAuthenticityBlocked);}
        }
        for(int i=1;i<=count;++i) {
            for(uint16_t slot:{0x22,0xa,0xe}) write(g_a5.read32(record+slot)+i,0,1);
            for(uint16_t slot:{0x26,0x2a}) write(g_a5.read32(record+slot)+i*2,0,2);
        }
    }
    // ASM-SRC: CODE_7.asm:0x011C-0x0B3E -- generated checked original writes.
    void motion_tables() {
#include "startup_motion_tables.inc"
    }
    // ASM-SRC: CODE_4.asm:0x41C6-0x4216 -- keyboard picture extent, no draw.
    void keyboard_picture() {
        const uint8_t mode=g_a5.read8(-0x134e);
        const uint16_t id=(uint16_t)(mode==2 ? 144:141+(int8_t)mode);
        const uint32_t handle=trap(0xa9bc,{id}).value,frame=master_data(handle)+2;
        g_a5.write16(-0x134c,(uint16_t)(read(frame+6,2)-read(frame+2,2)));
        g_a5.write16(-0x134a,(uint16_t)(read(frame+4,2)-read(frame,2)));
        trap(0xa9a3,{handle});
    }
public:
    // PLATFORM-ADAPT: startup ABI -- caller-owned stable local records.
    explicit ColourStartup(const StartupRuntime& runtime):rt(runtime),main_sp(rt.stack_top-0x256) {}
    // ASM-SRC: CODE_5.asm:0x244E-0x28D8 -- original colour startup controller.
    void run() {
        // Require all local-frame storage and the single supported A5 owner
        // before any native or Toolbox mutation. Other A5 owners stay explicit.
        map(rt.stack_top-0x1000,0x1000);
        map(rt.code4_base+0x152,6);
        if(read(0x904)!=a5) {std::fprintf(stderr,"Colour startup A5 replacement is unresolved\n");std::exit(3);}
        trap(0xa86e,{a5-0x313e});trap(0xa8fe);trap(0xa912);trap(0xa930);trap(0xa9cc);
        trap(0xa97b,{0});trap(0xa850);g_a5.write16(-0x13a2,0);
        system_version();display_profile();g_a5.write16(-0x13bc,trap(0xa994).value);
        sys_environs(a5-0x30fe);
        if((int16_t)g_a5.read16(-0x30fc)!=0 && (int16_t)g_a5.read16(-0x30fc)<2) error(a5-0x85a);
        // CMP.L #0 clears SUB.L's overflow flag before BGE: compare the
        // wrapped difference with zero, including LONG overflow inputs.
        if((int32_t)(read(0x130)-read(0x2aa))<0) error(a5-0x820);
        const auto free=trap(0xa162);
        write(rt.stack_top-4-12,free.value);write(rt.stack_top-4-16,free.auxiliary);
        if((int32_t)free.value<8192) error(a5-0x7e8);
        regions();const uint32_t window=trap(0xaa46,{128,0,UINT32_MAX}).value;
        g_a5.write32(-0x2c94,window);trap(0xa873,{window});trap(0xa91f,{window});
        g_a5.write32(-0x30e6,trap(0xaa2a).value);g_a5.write32(-0x30ea,trap(0xaa18,{129}).value);
        const uint32_t palette=trap(0xaa91,{16,g_a5.read32(-0x30ea),2,0}).value;
        g_a5.write32(-0x30e2,palette);trap(0xaa95,{window,palette,1});trap(0xaa94,{window});
        trap(0xa91d,{window,(uint16_t)(g_a5.read16(-0x13c0)-g_a5.read16(-0x13c4)),
            (uint16_t)(g_a5.read16(-0x13c2)-g_a5.read16(-0x13c6)),1});
        trap(0xa91b,{window,g_a5.read16(-0x13c4),g_a5.read16(-0x13c6),1});trap(0xa915,{window});
        trap(0xa8a7,{a5-0x13ce,0,0,
            (uint16_t)(g_a5.read16(-0x13c0)-g_a5.read16(-0x13c4)),
            (uint16_t)(g_a5.read16(-0x13c2)-g_a5.read16(-0x13c6))});
        func_seg5_0_1DD0();progress_frame();
        g_a5.write32(-0x135e,0);g_a5.write32(-0x1362,0);
        const uint32_t table1=trap(0xa11e,{8000}).value;g_a5.write32(-0x135e,table1);
        if(!table1) error(a5-0x7b0);
        progress(3,main_sp-2);
        const uint32_t table2=trap(0xa11e,{8000}).value;g_a5.write32(-0x1362,table2);
        if(!table2) error(a5-0x79c);
        checkpoint(0x25e6);func_seg5_0x1EAA();checkpoint(0x25ea);
        for(int32_t slot:{-0x30c6,-0x30c2}) {const uint32_t port=g_a5.read32(slot);trap(0xaa95,{port,palette,1});trap(0xaa94,{port});}
        progress(5,main_sp-2);pictures();progress(50,main_sp-2);sounds();progress(80,main_sp-2);
        persistent_resource(0x48494748,-0x1586,0x1554,a5-0xa8);
        persistent_resource(0x53546154,-0x1352,0x2ee,a5-0x9c);
        persistent_resource(0x50524546,-0x13a0,20,a5-0xbe);
        progress(90,main_sp-2);
        g_a5.write8(-0x2c96,1);g_a5.write8(-0x2c95,0);g_a5.write16(-0x2c98,1);
        g_a5.write32(-0x1454,trap(0xa975).value);
        const uint32_t frame=rt.stack_top-4;
        gestalt(0x61646472,a5-0x1378);
        func_seg5_colour_startup_tables();checkpoint(0x2816);
        g_a5.write16(-0x2d28,0);g_a5.write16(-0x2cb2,1);g_a5.write16(-0x2d10,1);g_a5.write16(-0x2c9a,1);
        const int16_t width=(int16_t)(g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08));
        g_a5.write16(-0x13d8,width>450 ? 49:24);g_a5.write16(-0x13be,0);
        vbl();motion_tables(); // JT081 is the original bare RTS.
        gestalt(0x6b626420,frame-20);
        const uint32_t keyboard=read(frame-20);
        g_a5.write8(-0x134e,keyboard==4 || keyboard==9 ? 1:keyboard==6 || keyboard==7 || keyboard==12 ? 2:0);
        keyboard_picture();progress(100,main_sp-2);
        g_a5.write8(-0x139c,0);g_a5.write8(-0x139b,0);g_a5.write16(-0x1364,1);
        g_a5.write8(-0x2c95,255);g_a5.write16(-0x1348,7);g_a5.write16(-0x1346,65535);
        checkpoint(0x28d6);
    }
};
}
