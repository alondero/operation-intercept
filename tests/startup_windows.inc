// Original AA46 effects are written independently into Musashi memory.
// The supplied WDEF-presence flag is not execution of System/ROM code.
static MacColourWindowModel* g_startup_windows=nullptr;
static const OIResources::Fork* g_window_resource_fork=nullptr;
static std::vector<MacColourWindowModel::Ownership> g_oracle_windows;
static uint16_t g_startup_application_font;
static bool startup_window_owner(bool oracle,uint32_t window) {
    const auto records=oracle ? g_oracle_windows:g_startup_windows->records();
    for(const auto& r:records) if(r[0]==window) return true;
    return false;
}
static uint32_t startup_new_colour_window(bool oracle,const std::vector<uint32_t>& args) {
    if(args.size()!=3 || args[0]!=128 || args[1] || args[2]!=UINT32_MAX)
        throw std::runtime_error("Unestablished startup GetNewCWindow arguments");
    uint32_t window;
    if(!oracle) {
        const auto* wind=g_window_resource_fork->find(0x57494e44,128);
        const auto* wctb=g_window_resource_fork->find(0x77637462,128);
        if(!wind || !wctb) throw std::runtime_error("Startup window resource boundary");
        window=g_startup_windows->create(wind->data,wctb->data,0,UINT32_MAX,
            {g_startup_devices[0],g_startup_screen_bounds,g_startup_highlight,g_startup_application_font,true});
        g_startup_allocations[0]+=10;
        const auto owner=g_startup_windows->records().at(0);
        if(g_startup_fault==36) startup_write(false,owner[2]+11,startup_read(false,owner[2]+11,1)^1,1);
        if(g_startup_fault==37) startup_write(false,window+2,STARTUP_BASE+0x180);
        if(g_startup_fault==38) startup_write(false,owner[3]+51,startup_read(false,owner[3]+51,1)^1,1);
        if(g_startup_fault==39) startup_write(false,window+155,startup_read(false,window+155,1)^1,1);
        if(g_startup_fault==40) return window+4;
        if(g_startup_fault==41) {g_startup_arena->allocate(4,false);++g_startup_allocations[0];}
        return window;
    }
    const auto& wind=g_resource_source.at(ResourceKey{17,0x57494e44,128}).data;
    const auto& colours=g_resource_source.at(ResourceKey{17,0x77637462,128}).data;
    if(wind.size()!=26 || wind[18]!=7 || wind[8] || wind[9]!=4 || wind[10] || wind[12] || colours.size()!=48)
        throw std::runtime_error("Unexpected original startup window resources");
    window=startup_allocate(true,156,false);
    startup_open_owned_port(true,window);
    const auto copy_handle=[&](const std::vector<uint8_t>& bytes,unsigned off,unsigned count) {
        const uint32_t h=startup_allocate(true,count+4,false);startup_write(true,h,h+4);
        for(unsigned i=0;i<count;++i) startup_write(true,h+4+i,bytes.at(off+i),1);return h;
    };
    const uint32_t title=copy_handle(wind,18,8),table=copy_handle(colours,0,48);
    const auto number=[&](unsigned off) {return (int16_t)(wind.at(off)*256+wind.at(off+1));};
    startup_write(true,window+16,0);startup_write(true,window+20,(uint16_t)(number(4)-number(0)),2);
    startup_write(true,window+22,(uint16_t)(number(6)-number(2)),2);
    const uint32_t pm=startup_read(true,startup_read(true,window+2));
    for(unsigned i=0;i<4;++i) {
        const int edge=(int16_t)(g_startup_screen_bounds[i*2]*256+g_startup_screen_bounds[i*2+1]);
        startup_write(true,pm+6+i*2,(uint16_t)(edge-number(i%2 ? 2:0)),2);
    }
    startup_write(true,window+68,g_startup_application_font,2);
    startup_write(true,window+108,8,2);
    for(unsigned i=110;i<114;++i) startup_write(true,window+i,0,1);
    startup_write(true,window+134,title);startup_write(true,window+140,0);
    startup_write(true,window+144,0);startup_write(true,window+148,0);
    for(unsigned i=0;i<4;++i) startup_write(true,window+152+i,wind.at(14+i),1);
    g_oracle_windows.push_back({window,g_startup_devices[1],title,table});return window;
}
static std::string window_heap_field(uint32_t address) {
    for(const auto& r:g_oracle_windows) {
        if(address>=r[0]+108 && address<r[0]+156) return ".CWindowRecord.public_field";
        if(address>=r[2] && address<r[2]+12) return ".PascalTitle.byte";
        if(address>=r[3] && address<r[3]+52) return ".WinCTab.raw_byte";
    }
    return {};
}

static int drive_colour_window_ownership() {
    resource_oracle_inputs();
    const auto app=OIResources::Fork::load("assets/mac/Operation Intercept.rsrc");
    const auto wind=app.find(0x57494e44,128)->data,table=app.find(0x77637462,128)->data;
    const auto clut=app.find(0x636c7574,129)->data;
    int checks=0,failures=0,guarded=0,created=0;
    const auto check=[&](bool yes,const char* field) {++checks;if(!yes) {++failures;printf("DIFF colour-window ownership first=%s\n",field);}};
    for(unsigned trial=0;trial<32;++trial) for(unsigned variant=0;variant<25;++variant) {
        const uint8_t poison=(uint8_t)(trial+0x51);
        MacOwnedArena heap(0x300000,variant==19 ? 0x4100:0x8000,poison);heap.allocate(0x4000,false);
        const auto put=[&](uint32_t address,uint32_t value,unsigned width=4) {
            auto* p=heap.map(address,width);for(unsigned i=0;i<width;++i) p[i]=(uint8_t)(value>>((width-i-1)*8));
        };
        put(0x300080,0x300100);put(0x300116,0x300180);put(0x300180,0x300200);
        std::fill_n(heap.map(0x300200,50),50,0);
        put(0x300200,0x301000);put(0x300204,0x8020,2);put(0x300206,0);put(0x30020a,0x00200040);
        put(0x300216,0x00480000);put(0x30021a,0x00480000);put(0x300220,4,2);
        put(0x300222,1,2);put(0x300224,4,2);put(0x30022a,0x300300);put(0x300300,0x300320);
        std::copy(clut.begin(),clut.end(),heap.map(0x300320,136));
        put(0x300400,0x300480);put(0x300496,0x300500);put(0x300500,0x302000);
        std::fill_n(heap.map(0x302000,50),50,0);
        put(0x302000,0x303800);put(0x302004,0x8020,2);put(0x302006,0,2);
        put(0x302008,0,2);put(0x30200a,32,2);put(0x30200c,64,2);
        put(0x302010,0,2);put(0x302012,0,4);put(0x30201e,0,2);put(0x302020,4,2);
        put(0x302022,1,2);put(0x302024,4,2);put(0x302026,0,4);put(0x30202a,0x302900);
        put(0x302900,0x302920);std::copy(clut.begin(),clut.end(),heap.map(0x302920,136));
        MacColourPortModel ports(heap);MacColourWindowModel model(heap,ports);
        auto resource=wind,colours=table;
        // Deterministic supported WIND values: signed origins and refCon/title
        // bytes vary independently of the original fixed 128 fixture.
        const int16_t top=(int16_t)(trial*11-176),left=(int16_t)(trial*13-208);
        for(unsigned i=0;i<4;++i) {
            const uint16_t n=(uint16_t)(i==0 ? top:i==1 ? left:i==2 ? top+480:left+640);
            resource[i*2]=(uint8_t)(n>>8);resource[i*2+1]=(uint8_t)n;
        }
        resource[17]=(uint8_t)trial;resource[25]=(uint8_t)('A'+trial%26);
        MacColourWindowModel::SystemInputs system{0x300080,{0,0,0,0,0,32,0,64},{0,0,0},(uint16_t)(trial+1),true};
        uint32_t storage=variant==1 ? heap.allocate(156,false):0,behind=UINT32_MAX;
        switch(variant) {
        case 2:resource.clear();break;case 3:system.definition_available=false;break;
        case 4:resource.resize(18);break;case 5:resource[18]=250;break;
        case 6:resource[9]=0;break;case 7:resource[10]=1;break;case 8:resource[12]=1;break;
        case 9:resource.resize(28);break;case 10:resource[6]=resource[2];resource[7]=resource[3];break;
        case 11:colours.clear();break;case 12:colours.pop_back();break;case 13:colours[3]=1;break;
        case 14:colours[6]=0xff;break;case 15:behind=0;break;case 16:storage=0x310000;break;
        case 17:storage=0x300801;break;case 18:storage=0x300200-108;break;
        case 20:model.create(resource,colours,0,behind,system);break;
        case 21:storage=0x301000-108;break;case 22:storage=heap.allocate(108,false);break;
        case 23: {
            const uint32_t port=heap.allocate(108,false);
            const auto peer=ports.open(port,system.device,system.screen_bounds,system.highlight);
            put(peer[2]+4,0x301800);storage=0x301800-108;break;
        }
        case 24: {
            const std::array<uint8_t,8> peer_bounds{0,0,0,32,0,0,0,64};
            const uint32_t port=heap.allocate(108,false);
            (void)ports.open(port,0x300400,peer_bounds,system.highlight);
            system.device=0x300080;storage=0x302920-108;break;
        }
        }
        const auto before=heap.storage();const auto cursor=heap.cursor();const auto owners=model.records();
        uint32_t window=0;bool rejected=false;
        try {window=model.create(resource,colours,storage,behind,system);}
        catch(const std::runtime_error&) {rejected=true;}
        if(variant>=2) {
            ++guarded;check(variant<4 ? !rejected && !window:rejected,"guard.result");
            check(heap.storage()==before && heap.cursor()==cursor && model.records()==owners,"guard.heap_cursor_owners");
            continue;
        }
        ++created;check(!rejected && window && (!storage || window==storage),"window.storage_result");
        const auto records=model.records();check(records.size()==1 && records[0][0]==window,"window.owner");
        const auto* record=heap.map(window,156);const auto r=[&](const uint8_t* p,unsigned n) {
            uint32_t value=0;for(unsigned i=0;i<n;++i) value=value<<8|p[i];return value;
        };
        check(record && r(record+108,2)==8 && !r(record+110,4) && r(record+152,4)==trial,"window.public_flags_refcon");
        check(r(record+16,4)==0 && r(record+20,2)==480 && r(record+22,2)==640 && r(record+68,2)==trial+1,"window.local_rect_font");
        const auto owner=records.at(0);const auto* title=heap.map(owner[2]+4,8);const auto* colours_out=heap.map(owner[3]+4,48);
        check(r(record+134,4)==owner[2] && r(heap.map(owner[2],4),4)==owner[2]+4 &&
              title && std::equal(title,title+8,resource.begin()+18),"window.pascal_title");
        check(r(heap.map(owner[3],4),4)==owner[3]+4 && colours_out && std::equal(colours_out,colours_out+48,table.begin()),"window.raw_colour_owner");
        check(!r(record+140,4) && !r(record+144,4) && !r(record+148,4),"window.initial_public_links");
        bool opaque=true;for(unsigned i=114;i<134;++i) opaque &= record[i]==poison;
        opaque &= record[138]==poison && record[139]==poison;check(opaque,"window.unresolved_private_bytes");
        const uint32_t pm=r(heap.map(r(record+2,4),4),4);const auto* pixels=heap.map(pm,50);
        check(r(pixels,4)==0x301000 && r(pixels+42,4)==0x300300 &&
              (int16_t)r(pixels+6,2)==-top && (int16_t)r(pixels+8,2)==-left,"window.device_shared_image_local_origin");
        check(std::equal(before.begin()+0x1000,before.begin()+0x1400,heap.storage().begin()+0x1000),"window.no_frame_pixels");
    }
    printf("Colour window public ownership: %d creations, %d guarded inputs, %d checks, %d failures\n",created,guarded,checks,failures);
    return failures;
}
