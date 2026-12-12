// Independent trap model: reads the Python-exported original resource packet,
// writes Musashi memory byte by byte, and never calls MacPaletteModel.
static MacPaletteModel* g_startup_palettes=nullptr;
static const OIResources::Fork* g_palette_resource_fork=nullptr;
using PaletteRecord=std::tuple<uint32_t,uint32_t,uint16_t,bool>;
static std::vector<PaletteRecord> g_oracle_palette_records;
static std::map<uint32_t,std::pair<uint32_t,bool>> g_oracle_palette_bindings;

static uint32_t startup_colour_table(bool oracle,int16_t id) {
    if(!oracle) {
        const auto* source=g_palette_resource_fork->find(0x636c7574,id);
        const auto cursor=g_startup_arena->cursor();
        const uint32_t handle=g_startup_palettes->copy_table(source);
        g_startup_allocations[0]+=g_startup_arena->cursor()!=cursor;
        if(handle && g_startup_fault==16)
            startup_write(false,handle+4+135,startup_read(false,handle+4+135,1)^1,1);
        if(handle && g_startup_fault==19) startup_write(false,handle+4,129);
        return handle;
    }
    const auto source=g_resource_source.find(ResourceKey{17,0x636c7574,id});
    if(source==g_resource_source.end()) return 0;
    const auto& data=source->second.data;
    if(data.size()<8 || (source->second.attributes&0x41) || data[4] || data[5])
        throw std::runtime_error("Unsupported oracle colour table");
    const unsigned entries=((unsigned)data[6]<<8|data[7])+1;
    if(entries>256 || data.size()!=8+entries*8) throw std::runtime_error("Invalid oracle colour table size");
    const uint32_t handle=startup_allocate(true,(uint32_t)data.size()+4,false);
    if(!handle) return 0;
    startup_write(true,handle,handle+4);
    for(unsigned i=0;i<data.size();++i) startup_write(true,handle+4+i,data[i],1);
    g_oracle_palette_records.emplace_back(handle,(uint32_t)data.size(),(uint16_t)entries,false);
    return handle;
}
static uint32_t startup_new_palette(bool oracle,const std::vector<uint32_t>& args) {
    if(args.size()!=4) throw std::runtime_error("NewPalette requires four logical arguments");
    if(!oracle) {
        const auto cursor=g_startup_arena->cursor();
        const uint32_t handle=g_startup_palettes->new_palette((int16_t)args[0],args[1],(uint16_t)args[2],(uint16_t)args[3]);
        g_startup_allocations[0]+=g_startup_arena->cursor()!=cursor;
        if(handle && (g_startup_fault==17 || g_startup_fault==18)) {
            const uint32_t field=handle+4+16+(g_startup_fault==17 ? 6:8);
            startup_write(false,field,startup_read(false,field,2)+1,2);
        }
        return handle;
    }
    const int16_t entries=(int16_t)args[0];
    if(entries<=0 || entries>256) throw std::runtime_error("Unsupported oracle palette count");
    uint32_t colours=0;
    if(args[1]) {
        const auto found=std::find_if(g_oracle_palette_records.begin(),g_oracle_palette_records.end(),
            [&](const auto& record) {return std::get<0>(record)==args[1] && !std::get<3>(record);});
        if(found==g_oracle_palette_records.end()) throw std::runtime_error("Oracle palette source ownership unresolved");
        colours=startup_read(true,args[1]);
        if(colours!=args[1]+4) throw std::runtime_error("Oracle colour-table master pointer was lost");
        const unsigned count=startup_read(true,colours+6,2)+1;
        if(startup_read(true,colours+4,2) || count>256 || std::get<1>(*found)!=8+count*8)
            throw std::runtime_error("Oracle mutated colour-table header unresolved");
        if((unsigned)entries>count) throw std::runtime_error("Oracle palette remainder unresolved");
    }
    const uint32_t size=16+(uint32_t)entries*16,handle=startup_allocate(true,size+4,false);
    if(!handle) return 0;
    startup_write(true,handle,handle+4);startup_write(true,handle+4,entries,2);
    for(unsigned entry=0;entry<(unsigned)entries;++entry) {
        const uint32_t info=handle+20+entry*16;
        for(unsigned component=0;component<6;++component)
            startup_write(true,info+component,colours ? startup_read(true,colours+10+entry*8+component,1):0,1);
        startup_write(true,info+6,args[2],2);startup_write(true,info+8,args[3],2);
    }
    g_oracle_palette_records.emplace_back(handle,size,(uint16_t)entries,true);return handle;
}
static void startup_palette_binding(bool oracle,const std::vector<uint32_t>& args) {
    if(oracle) {g_oracle_palette_bindings[args[0]]={args[1],args[2]!=0};return;}
    if(g_startup_fault==21 && args[0]==STARTUP_BASE+0x1000) return;
    g_startup_palettes->set_palette(args[0],args[1],(args[2]!=0)^(g_startup_fault==20));
}
static std::string palette_binding_difference(const std::map<uint32_t,std::pair<uint32_t,bool>>& original) {
    if(!g_startup_palettes) return {};
    const auto& native=g_startup_palettes->bindings();
    for(const auto& [window,binding]:original) {
        const auto found=native.find(window);
        const char* field=found==native.end() ? "missing":found->second.first!=binding.first ? "handle":
            found->second.second!=binding.second ? "cUpdates":nullptr;
        if(field) {char text[100];snprintf(text,sizeof(text),"palette.window[0x%08X].%s",window,field);return text;}
    }
    for(const auto& [window,binding]:native) if(!original.count(window)) {
        char text[100];snprintf(text,sizeof(text),"palette.window[0x%08X].unexpected",window);return text;
    }
    return {};
}
static std::string palette_heap_field(uint32_t address) {
    for(const auto& [handle,size,entries,palette]:g_oracle_palette_records) {
        if(address<handle || address-handle>=size+4) continue;
        const unsigned offset=address-handle;
        if(offset<4) return ".master_pointer";
        if(!palette) return offset<8 ? ".colour_table.ctSeed":offset<10 ? ".colour_table.ctFlags":
            offset<12 ? ".colour_table.ctSize":".colour_table.ColorSpec";
        if(offset<6) return ".palette.pmEntries";
        if(offset<20) return ".palette.private_header";
        const unsigned entry=(offset-20)/16,field=(offset-20)%16;
        char name[90];snprintf(name,sizeof(name),".palette.pmInfo[%u].%s",entry,
            field<6 ? "ciRGB":field<8 ? "ciUsage":field<10 ? "ciTolerance":"private");return name;
    }
    return {};
}
static std::string actual_palette_difference() {
    if(!g_startup_palettes) return {};
    if(g_startup_palettes->records()!=g_oracle_palette_records) return "palette.owned_records";
    if(const auto field=palette_binding_difference(g_oracle_palette_bindings);!field.empty()) return field;
    return {};
}

static int drive_palette_ownership() {
    resource_oracle_inputs();
    const auto fork=OIResources::Fork::load("assets/mac/Operation Intercept.rsrc");
    const auto& original=g_resource_source.at(ResourceKey{17,0x636c7574,129}).data;
    const auto* source=fork.find(0x636c7574,129);
    int cases=0,failures=0;
    const auto check=[&](bool pass,const char* field) {
        ++cases;if(!pass) {++failures;printf("DIFF palette ownership first=%s\n",field);}
    };
    const auto read=[](const uint8_t* p,unsigned width) {
        uint32_t value=0;for(unsigned i=0;i<width;++i) value=value<<8|p[i];return value;
    };
    for(uint8_t poison:{(uint8_t)0x31,(uint8_t)0xa7}) {
        MacOwnedArena heap(0x300000,0x10000,poison);MacPaletteModel model(heap);
        const uint32_t first=model.copy_table(source),second=model.copy_table(source);
        auto* bytes=heap.map(first+4,136);
        check(first!=second && bytes && std::equal(original.begin(),original.end(),bytes) &&
            std::equal(original.begin(),original.end(),heap.map(second+4,136)),"fresh_original_clut_copies");
        bytes[135]^=1;
        check(heap.map(second+4,136)[135]==original[135] && source->data==original,"copy_mutation_isolation");
        for(int entries:{1,2,8,16}) for(uint16_t usage:{0u,2u,4u,8u})
            for(uint16_t tolerance:{0u,2u,0x8000u,0xffffu}) for(bool nil:{false,true}) {
                const uint32_t palette=model.new_palette(entries,nil ? 0:second,usage,tolerance);
                const auto* record=heap.map(palette+4,16+entries*16);
                bool pass=record && read(record,2)==(unsigned)entries;
                for(int i=2;pass && i<16;++i) pass=record[i]==poison;
                for(int i=0;pass && i<entries;++i) {
                    const auto* info=record+16+i*16;
                    for(int c=0;c<6;++c) pass=pass && info[c]==(nil ? 0:original[10+i*8+c]);
                    pass=pass && read(info+6,2)==usage && read(info+8,2)==tolerance;
                    for(int c=10;c<16;++c) pass=pass && info[c]==poison;
                }
                check(pass,"palette_RGB_usage_tolerance_and_opaque_fields");
                model.dispose(palette,true);
                check(!heap.map(palette,4),"disposed_palette_owner_revoked");
            }
        const uint32_t palette=model.new_palette(16,second,0,2),window=heap.allocate(128,false);
        model.set_palette(window,palette,true);
        const auto before=heap.storage();const auto cursor=heap.cursor();
        bool rejected=false;try {model.dispose(palette,true);} catch(const std::runtime_error&) {rejected=true;}
        check(rejected && before==heap.storage() && cursor==heap.cursor(),"bound_disposal_guard_before_mutation");
        for(int kind=0;kind<4;++kind) {
            auto* master=heap.map(second,4);const std::array<uint8_t,4> saved{master[0],master[1],master[2],master[3]};
            if(kind==1) master[3]^=4;
            const auto state=heap.storage();const auto mark=heap.cursor();const auto bindings=model.bindings();
            rejected=false;
            try {
                if(kind==0) model.new_palette(16,second+4,2,0);
                if(kind==1) model.new_palette(16,second,2,0);
                if(kind==2) model.set_palette(0,palette,true);
                if(kind==3) model.set_palette(window,second,true);
            } catch(const std::runtime_error&) {rejected=true;}
            check(rejected && state==heap.storage() && mark==heap.cursor() && bindings==model.bindings(),
                "forged_lost_or_wrong_owner_rejected_before_mutation");
            std::copy(saved.begin(),saved.end(),master);
        }
        for(int kind=0;kind<2;++kind) {
            auto* header=heap.map(second+4,136);const uint8_t flags=header[4],count=header[7];
            if(kind==0) header[4]=0x80;else header[7]=0;
            const auto state=heap.storage();const auto mark=heap.cursor();const auto records=model.records();
            rejected=false;try {model.new_palette(16,second,2,0);} catch(const std::runtime_error&) {rejected=true;}
            check(rejected && state==heap.storage() && mark==heap.cursor() && records==model.records(),
                "mutated_owned_table_header_rejected_before_allocation");
            header[4]=flags;header[7]=count;
        }
        model.dispose(first,false);
        rejected=false;try {model.new_palette(16,first,0,2);} catch(const std::runtime_error&) {rejected=true;}
        check(rejected,"retired_source_rejected");
        for(int invalid:{-1,0,17,257}) {
            const auto state=heap.storage();const auto mark=heap.cursor();
            rejected=false;try {model.new_palette((int16_t)invalid,second,0,2);} catch(const std::runtime_error&) {rejected=true;}
            check(rejected && state==heap.storage() && mark==heap.cursor(),"unsupported_count_rejected_before_mutation");
        }
        auto bad=*source;
        for(int kind=0;kind<4;++kind) {
            bad=*source;
            if(kind==0) bad.data.pop_back();
            if(kind==1) bad.data[4]=0x80;
            if(kind==2) bad.attributes|=0x40;
            if(kind==3) bad.data[6]=0xff;
            const auto state=heap.storage();const auto mark=heap.cursor();
            rejected=false;try {model.copy_table(&bad);} catch(const std::runtime_error&) {rejected=true;}
            check(rejected && state==heap.storage() && mark==heap.cursor(),"unsupported_clut_rejected_before_mutation");
        }
        check(model.copy_table(nullptr)==0,"missing_clut_nil");
    }
    for(unsigned capacity:{139u,275u}) {
        MacOwnedArena heap(0x300000,capacity,0x63);MacPaletteModel model(heap);
        const auto before=heap.storage();
        const uint32_t result=capacity==139 ? model.copy_table(source):model.new_palette(16,0,0,2);
        check(!result && heap.cursor()==0 && before==heap.storage() && model.records().empty(),"allocation_failure_atomic");
    }
    printf("Palette ownership: %d cases, %d failures; public fields plus explicit opaque/host policies\n",cases,failures);
    return failures;
}
