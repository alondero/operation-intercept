// Original trap side writes Musashi memory independently of the native model.
// Only public defaults are established. PixPat caches remain explicit poison.
static MacColourPortModel* g_startup_colour_ports=nullptr;
using OpenPortOwnership=std::array<uint32_t,9>;
static std::vector<OpenPortOwnership> g_oracle_open_ports;
static uint32_t g_startup_devices[2];
static std::array<uint8_t,8> g_startup_screen_bounds;
static std::array<uint16_t,3> g_startup_highlight;
using PortPixelWrite=std::tuple<uint32_t,uint8_t,uint8_t>;
static std::vector<PortPixelWrite> g_startup_paint_writes[2];
static bool g_startup_paint_fault_injected=false;
static unsigned g_startup_paint_calls[2];
static void startup_observe_paint(uint32_t address,uint8_t before,uint8_t after) {
    if(!g_startup_paint_fault_injected && (g_startup_fault==28 || g_startup_fault==29)) {
        g_startup_paint_fault_injected=true;
        if(g_startup_fault==28) startup_write(false,address,after^1,1);
        else return; // Equal final pixels still need the ordered write evidence.
    }
    g_startup_paint_writes[0].emplace_back(address,before,after);
}
static const OpenPortOwnership* startup_port_owner(bool oracle,uint32_t port) {
    // Do not route unowned Window Manager ports into this bounded model.
    static std::vector<OpenPortOwnership> native;
    if(!oracle) native=g_startup_colour_ports->records();
    const auto& rows=oracle ? g_oracle_open_ports:native;
    for(const auto& row:rows) if(row[0]==port) return &row;
    return nullptr;
}
static void startup_rectangular_region(bool oracle,uint32_t handle,uint32_t rect) {
    std::array<uint8_t,8> input;
    for(unsigned i=0;i<8;++i) input[i]=(uint8_t)startup_read(oracle,rect+i,1);
    if(!oracle) {g_startup_colour_ports->rect_region(handle,input);return;}
    const uint32_t data=startup_read(true,handle);
    const bool empty=(int16_t)startup_read(true,rect+4,2)<=(int16_t)startup_read(true,rect,2) ||
        (int16_t)startup_read(true,rect+6,2)<=(int16_t)startup_read(true,rect+2,2);
    startup_write(true,data,10,2);
    for(unsigned i=0;i<8;++i) startup_write(true,data+2+i,empty ? 0:input[i],1);
}
static void startup_port_foreground(bool oracle,uint32_t port,uint32_t selector) {
    if(!oracle) {g_startup_colour_ports->fore_colour(port,selector);return;}
    if(selector!=30 && selector!=33) throw std::runtime_error("Unestablished oracle ForeColor");
    const auto* owner=startup_port_owner(true,port);
    const uint32_t device=startup_read(true,owner->at(1)),pm=startup_read(true,startup_read(true,device+22));
    const uint32_t colours=startup_read(true,startup_read(true,pm+42));
    const uint16_t component=selector==30 ? 0xffff:0;
    uint32_t index=UINT32_MAX;
    for(unsigned i=0;i<16;++i) {
        const uint32_t spec=colours+8+i*8;
        if(startup_read(true,spec+2,2)==component && startup_read(true,spec+4,2)==component &&
           startup_read(true,spec+6,2)==component) {
            index=startup_read(true,colours+4,2)==0x8000 ? i:startup_read(true,spec,2);break;
        }
    }
    if(index>15) throw std::runtime_error("Oracle approximate colour matching unresolved");
    for(unsigned i=0;i<3;++i) startup_write(true,port+36+i*2,component,2);
    startup_write(true,port+80,index);
}
static void startup_port_paint(bool oracle,uint32_t port,uint32_t rect) {
    ++g_startup_paint_calls[oracle ? 1:0];
    if(!oracle) {
        std::array<uint8_t,8> input;for(unsigned i=0;i<8;++i) input[i]=(uint8_t)startup_read(false,rect+i,1);
        g_startup_colour_ports->paint_rect(port,input);return;
    }
    const auto* owner=startup_port_owner(true,port);
    const uint32_t pm=startup_read(true,owner->at(2)),vis=startup_read(true,owner->at(4)),clip=startup_read(true,owner->at(5));
    const uint32_t base=startup_read(true,pm),pitch=startup_read(true,pm+4,2)&0x3fff;
    const int origin_y=(int16_t)startup_read(true,pm+6,2),origin_x=(int16_t)startup_read(true,pm+8,2);
    std::array<int,4> box;
    for(unsigned i=0;i<4;++i) box[i]=(int16_t)startup_read(true,rect+i*2,2);
    for(uint32_t address:{port+16,pm+6,vis+2,clip+2}) for(unsigned i=0;i<4;++i) {
        const int edge=(int16_t)startup_read(true,address+i*2,2);
        box[i]=i<2 ? std::max(box[i],edge):std::min(box[i],edge);
    }
    const uint32_t colour=startup_read(true,port+80);
    if(colour>15) throw std::runtime_error("Unestablished oracle four-bit paint colour");
    if(box[0]>=box[2] || box[1]>=box[3]) return;
    for(int y=box[0];y<box[2];++y) for(int cell=(box[1]-origin_x)/2;cell<=(box[3]-origin_x-1)/2;++cell) {
        const uint32_t address=base+(y-origin_y)*pitch+cell;
        const uint8_t before=(uint8_t)startup_read(true,address,1);
        unsigned value=before;
        for(unsigned half=0;half<2;++half) {
            const int x=origin_x+cell*2+half;
            if(x>=box[1] && x<box[3]) value=half ? (value&0xf0)|colour:(value&0x0f)|(colour<<4);
        }
        startup_write(true,address,value,1);
        g_startup_paint_writes[1].emplace_back(address,before,(uint8_t)value);
    }
}
static std::string port_paint_difference(size_t count) {
    if(g_startup_paint_writes[0].size()!=count) return "paint.byte_write_count";
    for(size_t i=0;i<count;++i) if(g_startup_paint_writes[0][i]!=g_startup_paint_writes[1][i])
        return "paint.byte_write["+std::to_string(i)+"].address_before_after";
    return {};
}

static void startup_open_owned_port(bool oracle,uint32_t port) {
    OpenPortOwnership owned;
    if(!oracle) {
        const auto cursor=g_startup_arena->cursor();
        owned=g_startup_colour_ports->open(port,g_startup_devices[0],g_startup_screen_bounds,g_startup_highlight);
        g_startup_allocations[0]+=g_startup_arena->cursor()!=cursor ? 7:0;
        if(g_startup_fault==22) startup_write(false,owned[2]+4+22,0x00490000);
        if(g_startup_fault==23) startup_write(false,owned[2]+4+42,g_a5.read32(-0x30ea));
        if(g_startup_fault==24) startup_write(false,owned[4]+6,startup_read(false,owned[4]+6,2)+1,2);
        if(g_startup_fault==25) startup_write(false,owned[3]+10,startup_read(false,owned[3]+10,2)^1,2);
        if(g_startup_fault==26) startup_write(false,port+14,0x8001,2);
        if(g_startup_fault==27) startup_write(false,owned[8]+24,0xfe,1);
        return;
    }
    const uint32_t device=g_startup_devices[1],device_data=startup_read(true,device);
    const uint32_t source_handle=startup_read(true,device_data+22),source=startup_read(true,source_handle);
    std::array<uint8_t,50> pixmap;
    for(unsigned i=0;i<50;++i) pixmap[i]=(uint8_t)startup_read(true,source+i,1);
    const auto number=[&](unsigned offset,unsigned width) {
        uint32_t value=0;for(unsigned i=0;i<width;++i) value=value<<8|pixmap[offset+i];return value;
    };
    const uint32_t table=number(42,4),data=startup_read(true,table);
    if(number(30,2)!=0 || number(32,2)!=4 || number(34,2)!=1 || number(36,2)!=4 ||
       number(46,4) || startup_read(true,data+6,2)!=15)
        throw std::runtime_error("Unsupported oracle device for colour-port defaults");
    owned={port,device,0,0,0,0,0,0,0};
    const uint32_t sizes[]={50,26,10,10,28,28,28};
    for(unsigned i=0;i<7;++i) {
        const uint32_t handle=startup_allocate(true,sizes[i]+4,false);
        if(!handle) throw std::runtime_error("Oracle OpenCPort allocation failure unresolved");
        startup_write(true,handle,handle+4);owned[2+i]=handle;
    }
    for(unsigned i=0;i<50;++i) startup_write(true,owned[2]+4+i,pixmap[i],1);
    for(unsigned i=0;i<26;++i) startup_write(true,owned[3]+4+i,0,1);
    for(unsigned i=0;i<3;++i) startup_write(true,owned[3]+10+i*2,g_startup_highlight[i],2);
    startup_write(true,owned[4]+4,10,2);
    for(unsigned i=0;i<8;++i) startup_write(true,owned[4]+6+i,g_startup_screen_bounds[i],1);
    startup_write(true,owned[5]+4,10,2);
    for(unsigned i=0;i<4;++i) startup_write(true,owned[5]+6+i*2,i<2 ? 0x8000:0x7fff,2);
    for(unsigned i=6;i<9;++i) {
        startup_write(true,owned[i]+4,0,2);
        for(unsigned j=0;j<8;++j) startup_write(true,owned[i]+24+j,i==6 ? 0:0xff,1);
    }
    // Independent field-oriented writes, not the native implementation's table.
    for(unsigned offset:{0u,12u,66u,68u,74u,88u,90u}) startup_write(true,port+offset,0,2);
    startup_write(true,port+2,owned[2]);startup_write(true,port+6,0xc000,2);
    startup_write(true,port+8,owned[3]);startup_write(true,port+14,0x8000,2);
    for(unsigned i=0;i<8;++i) startup_write(true,port+16+i,g_startup_screen_bounds[i],1);
    for(unsigned i=0;i<3;++i) startup_write(true,port+24+i*4,owned[4+i]);
    for(unsigned i=0;i<6;++i) {startup_write(true,port+36+i,0,1);startup_write(true,port+42+i,0xff,1);}
    startup_write(true,port+48,0);startup_write(true,port+52,0x00010001);
    startup_write(true,port+56,8,2);startup_write(true,port+58,owned[7]);startup_write(true,port+62,owned[8]);
    startup_write(true,port+70,0,1);startup_write(true,port+72,1,2);
    startup_write(true,port+76,0);startup_write(true,port+80,33);startup_write(true,port+84,30);
    for(unsigned offset:{92u,96u,100u,104u}) startup_write(true,port+offset,0);
    g_oracle_open_ports.push_back(owned);
}
static std::string port_default_heap_field(uint32_t address) {
    for(const auto& owner:g_oracle_open_ports) {
        if(address>=owner[0] && address-owner[0]<108) {
            const unsigned offset=address-owner[0];
            return offset<6 ? ".CGrafPort.portPixMap":offset<8 ? ".CGrafPort.portVersion":
                offset<12 ? ".CGrafPort.grafVars":offset<16 ? ".CGrafPort.pnLocHFrac":
                offset<24 ? ".CGrafPort.portRect":offset<36 ? ".CGrafPort.region_pattern_owner":".CGrafPort.defaults";
        }
        if(address>=owner[2]+4 && address-owner[2]<54) {
            const unsigned offset=address-owner[2]-4;
            return offset>=42 && offset<46 ? ".PixMap.pmTable":offset>=22 && offset<26 ? ".PixMap.hRes":".PixMap.defaults";
        }
        if(address>=owner[3]+4 && address-owner[3]<30) return ".GrafVars.rgbHiliteColor";
        if(address>=owner[4]+4 && address-owner[4]<14) return ".visRgn.bounds";
        for(unsigned i=6;i<9;++i) if(address>=owner[i]+4 && address-owner[i]<32) return ".PixPat.pat1Data";
        const uint32_t pm=startup_read(true,owner[2]),base=startup_read(true,pm);
        const unsigned height=(uint16_t)(startup_read(true,pm+10,2)-startup_read(true,pm+6,2));
        const unsigned size=(startup_read(true,pm+4,2)&0x3fff)*height;
        if(address>=base && address-base<size) return ".framebuffer.pixelByte";
    }
    return {};
}

static int drive_colour_port_defaults() {
    resource_oracle_inputs();
    const auto& colours=g_resource_source.at(ResourceKey{17,0x636c7574,129}).data;
    int cases=0,failures=0;
    const auto check=[&](bool pass,const char* field) {++cases;if(!pass) {++failures;printf("DIFF colour-port defaults first=%s\n",field);}};
    for(int trial=0;trial<32;++trial) {
        const uint8_t poison=(uint8_t)(trial+0x41);
        MacOwnedArena heap(0x300000,0x10000,poison);heap.allocate(0x3000,false);
        MacColourPortModel model(heap);
        const auto put=[&](uint32_t offset,uint32_t value,unsigned size=4) {
            auto* data=heap.map(0x300000+offset,size);
            for(unsigned i=0;i<size;++i) data[i]=(uint8_t)(value>>((size-i-1)*8));
        };
        put(0x80,0x300100);put(0x100+22,0x300180);put(0x180,0x300200);
        auto* source=heap.map(0x300200,50);std::fill_n(source,50,0);
        put(0x200,0x301000);put(0x204,0x8020,2);put(0x206,0x00000000);put(0x20a,0x00200040);
        put(0x216,0x00480000);put(0x21a,0x00480000);put(0x220,4,2);put(0x222,1,2);put(0x224,4,2);
        put(0x22a,0x300300);put(0x300,0x300320);std::copy(colours.begin(),colours.end(),heap.map(0x300320,136));
        put(0x324,trial%2 ? 0x8000:0,2);
        for(unsigned i=0;i<16;++i) put(0x328+i*8,(i+trial)%16,2);
        const std::array<uint8_t,8> bounds{0,0,0,0,0,32,0,64};
        const std::array<uint16_t,3> highlight{(uint16_t)(trial*2001),(uint16_t)(trial*3011),(uint16_t)(0xffff-trial)};
        const std::array<uint8_t,50> expected=[&] {std::array<uint8_t,50> value;std::copy_n(source,50,value.begin());return value;}();
        for(int i=0;i<2;++i) {
            const uint32_t port=heap.allocate(108,false);const auto record=model.open(port,0x300080,bounds,highlight);
            const auto* pixels=heap.map(record[2]+4,50);const auto* bytes=heap.map(port,108);
            check(pixels && std::equal(expected.begin(),expected.end(),pixels),"whole_current_PixMap_copy_and_shared_table");
            check(bytes[6]==0xc0 && bytes[7]==0 && bytes[14]==0x80 && bytes[15]==0 && bytes[71]==poison &&
                std::equal(bounds.begin(),bounds.end(),bytes+16) && bytes[55]==1 && bytes[57]==8 && bytes[73]==1 &&
                bytes[83]==33 && bytes[87]==30,"public_port_defaults_and_opaque_Style_padding");
            bool patterns=true;
            for(unsigned j=6;j<9;++j) {
                const auto* pattern=heap.map(record[j]+4,28);
                for(unsigned k=2;k<20;++k) patterns=patterns && pattern[k]==poison;
                for(unsigned k=20;k<28;++k) patterns=patterns && pattern[k]==(j==6 ? 0:0xff);
            }
            check(patterns && model.records().size()==(unsigned)i+1,"independent_pattern_owners_and_opaque_caches");
            const std::array<uint8_t,8> clip{0,2,0,3,0,6,0,14};
            const std::array<uint8_t,8> paint{0,0,0,1,0,9,0,17};
            model.clip_rect(port,clip);
            check(std::equal(clip.begin(),clip.end(),heap.map(record[5]+6,8)),"ClipRect_copies_into_existing_region");
            for(uint32_t selector:{30u,33u}) {
                model.fore_colour(port,selector);
                const auto* table=heap.map(0x300320,136);
                unsigned index=16;
                for(unsigned entry=0;entry<16;++entry) {
                    bool match=true;
                    for(unsigned byte=2;byte<8;++byte) match=match && table[8+entry*8+byte]==(selector==30 ? 255:0);
                    if(match) {index=trial%2 ? entry:(entry+trial)%16;break;}
                }
                check(index<16 && bytes[83]==index && bytes[36]==(selector==30 ? 255:0),"exact_CLUT_index_and_requested_RGB");
                auto expected_pixels=std::vector<uint8_t>(heap.map(0x301000,1024),heap.map(0x301000,1024)+1024);
                for(unsigned y=2;y<6;++y) for(unsigned x=3;x<14;++x) {
                    auto& cell=expected_pixels[y*32+x/2];
                    cell=x%2 ? (uint8_t)((cell&0xf0)|index):(uint8_t)((cell&15)|(index<<4));
                }
                model.paint_rect(port,paint);
                check(std::equal(expected_pixels.begin(),expected_pixels.end(),heap.map(0x301000,1024)),"paint_clipping_nibble_edges_and_untouched_bytes");
            }
            const std::array<uint8_t,8> empty{0,8,0,9,0,8,0,9};
            model.clip_rect(port,empty);const auto pixels_before=heap.storage();model.paint_rect(port,paint);
            check(pixels_before==heap.storage() && std::all_of(heap.map(record[5]+6,8),heap.map(record[5]+6,8)+8,
                [](uint8_t value){return value==0;}),"canonical_empty_region_no_paint_effects");
            for(unsigned bad=0;bad<19;++bad) {
                model.clip_rect(port,bounds);
                uint32_t address=0;unsigned size=2;uint32_t value=0;
                if(bad==0) {address=port+6;value=0;}
                if(bad==1) {address=record[2]+4+32;value=8;}
                if(bad==2) {address=port+56;value=9;}
                if(bad==3) {address=record[7]+4+20;size=1;value=0xfe;}
                if(bad==4) {address=record[4]+4;value=12;}
                if(bad==5) {address=record[5];size=4;value=record[4]+4;}
                if(bad==6) {address=port+104;size=4;value=0x300080;}
                if(bad==7) {address=port+66;value=0xffff;}
                if(bad==8) {address=record[2]+4+34;value=3;}
                if(bad==9) {address=record[2]+4+36;value=8;}
                if(bad==10) {address=record[2]+4+38;size=4;value=1;}
                if(bad==11) {address=record[2]+4+46;size=4;value=1;}
                if(bad==17) {address=record[2]+4+16;value=1;}
                if(bad==18) {address=record[2]+4+18;size=4;value=1;}
                std::array<uint8_t,14> saved_geometry;
                if(bad>=12 && bad<=16) {
                    auto* pm=heap.map(record[2]+4,50);std::copy_n(pm,14,saved_geometry.begin());
                    address=record[2]+4;size=4;
                    value=bad==12 ? port:bad==13 ? 0x300200:bad==14 ? model.records().front()[0]:
                        bad==15 ? record[7]:0x300320;
                    const uint8_t geometry[]={0x80,2,0,0,0,0,0,1,0,2};std::copy_n(geometry,10,pm+4);
                }
                auto* changed=heap.map(address,size);uint32_t saved=0;
                for(unsigned j=0;j<size;++j) saved=saved<<8|changed[j];
                for(unsigned j=0;j<size;++j) changed[j]=(uint8_t)(value>>((size-j-1)*8));
                const auto state=heap.storage();const auto mark=heap.cursor();const auto owners=model.records();bool rejected=false;
                try {model.paint_rect(port,paint);} catch(const std::runtime_error&) {rejected=true;}
                check(rejected && state==heap.storage() && mark==heap.cursor() && owners==model.records(),"unestablished_draw_rejected_before_effects");
                for(unsigned j=0;j<size;++j) changed[j]=(uint8_t)(saved>>((size-j-1)*8));
                if(bad>=12 && bad<=16) std::copy(saved_geometry.begin(),saved_geometry.end(),heap.map(record[2]+4,14));
            }
        }
        // A larger owned allocation permits mapping interior pointers: the
        // port registry must independently reject overlapping port ownership.
        model.open(0x300500,0x300080,bounds,highlight);
        for(uint32_t port:{0x300502u,0x300540u}) {
            const auto state=heap.storage();const auto mark=heap.cursor();const auto records=model.records();bool rejected=false;
            try {model.open(port,0x300080,bounds,highlight);} catch(const std::runtime_error&) {rejected=true;}
            check(rejected && state==heap.storage() && mark==heap.cursor() && records==model.records(),"interior_port_alias_rejected_before_effects");
        }
        for(int bad=0;bad<19;++bad) {
            const uint32_t port=heap.allocate(108,false);const auto state=heap.storage();const auto mark=heap.cursor();
            const auto records=model.records();bool rejected=false;
            try {
                if(bad==0) model.open(0,0x300080,bounds,highlight);
                if(bad==1) model.open(port,0,bounds,highlight);
                if(bad==2) model.open(port+1,0x300080,bounds,highlight);
                if(bad==3) model.open(0x300200,0x300080,bounds,highlight);
                if(bad==4) model.open(records.front()[0],0x300080,bounds,highlight);
                if(bad==5) {put(0x220,8,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==6) {put(0x326,14,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==7) {put(0x324,1,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==8) {put(0x300,0);model.open(port,0x300080,bounds,highlight);}
                if(bad==9) {put(0x200,0);model.open(port,0x300080,bounds,highlight);}
                if(bad==10) {put(0x204,0x8021,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==11) {put(0x200,port);model.open(port,0x300080,bounds,highlight);}
                if(bad==12) {put(0x226,1);model.open(port,0x300080,bounds,highlight);}
                if(bad==13) {put(0x222,3,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==14) {put(0x224,8,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==15) {put(0x22e,1);model.open(port,0x300080,bounds,highlight);}
                if(bad==16) {put(0x200,0x300320);model.open(port,0x300080,bounds,highlight);}
                if(bad==17) {put(0x210,1,2);model.open(port,0x300080,bounds,highlight);}
                if(bad==18) {put(0x212,1);model.open(port,0x300080,bounds,highlight);}
            } catch(const std::runtime_error&) {rejected=true;}
            if(bad==5) put(0x220,4,2);
            if(bad==6) put(0x326,15,2);
            if(bad==7) put(0x324,trial%2 ? 0x8000:0,2);
            if(bad==8) put(0x300,0x300320);
            if(bad==9 || bad==11) put(0x200,0x301000);
            if(bad==10) put(0x204,0x8020,2);
            if(bad==12) put(0x226,0);
            if(bad==13) put(0x222,1,2);
            if(bad==14) put(0x224,4,2);
            if(bad==15) put(0x22e,0);
            if(bad==16) put(0x200,0x301000);
            if(bad==17) put(0x210,0,2);
            if(bad==18) put(0x212,0);
            check(rejected && state==heap.storage() && mark==heap.cursor() && records==model.records(),"unsupported_owner_rejected_before_effects");
        }
        const uint32_t port=heap.allocate(108,false);
        heap.allocate((uint32_t)heap.storage().size()-heap.cursor(),false);
        const auto state=heap.storage();const auto mark=heap.cursor();const auto records=model.records();bool rejected=false;
        try {model.open(port,0x300080,bounds,highlight);} catch(const std::runtime_error&) {rejected=true;}
        check(rejected && state==heap.storage() && mark==heap.cursor() && records==model.records(),"atomic_host_exhaustion_guard");
    }
    printf("Colour-port public ownership: %d cases, %d failures; private patterns and heap policy explicit\n",cases,failures);
    return failures;
}
