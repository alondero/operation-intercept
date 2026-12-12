// Independent oracle transport produced by the Python original-fork parser.
// The native side uses OIResources::Fork/Store, never this packet reader.
using ResourceKey=std::tuple<int16_t,uint32_t,int16_t>;
struct OracleResource {uint8_t attributes;std::vector<uint8_t> data;};
struct OracleLoadedResource {uint32_t handle;bool locked;};
static std::map<ResourceKey,OracleResource> g_resource_source;
static std::map<ResourceKey,OracleLoadedResource> g_resource_loaded;
static OIResources::Store* g_actual_resources=nullptr;
static const OIResources::Fork* g_sound_resource_fork=nullptr;
static int16_t g_oracle_resource_current=17;
static uint32_t g_oracle_resource_loads=0;
static bool g_oracle_sound_bound=false;
static std::vector<uint8_t> g_resource_a5;
static StartupTrapResult startup_effect(bool oracle,uint16_t opcode,std::vector<uint32_t> args);

static std::vector<uint8_t> resource_read_file(const char* path) {
    std::ifstream stream(path,std::ios::binary|std::ios::ate);
    if(!stream) throw std::runtime_error(std::string("Missing resource oracle input: ")+path);
    std::vector<uint8_t> bytes((size_t)stream.tellg());stream.seekg(0);
    if(!stream.read((char*)bytes.data(),bytes.size())) throw std::runtime_error("Incomplete resource oracle input");
    return bytes;
}
static void resource_oracle_inputs() {
    const auto bytes=resource_read_file("artifacts/startup-resource-oracle.bin");
    size_t cursor=0;
    const auto take=[&](unsigned count) {
        if(count>bytes.size()-cursor) throw std::runtime_error("Truncated resource oracle packet");
        uint32_t result=0;for(unsigned i=0;i<count;++i) result=result<<8|bytes[cursor++];return result;
    };
    if(take(4)!=0x4f495231 || take(4)!=2) throw std::runtime_error("Wrong resource oracle packet header");
    g_resource_source.clear();
    for(int file=0;file<2;++file) {
        const int16_t reference=(int16_t)take(2);const uint32_t count=take(4);
        for(uint32_t i=0;i<count;++i) {
            const uint32_t type=take(4);const int16_t id=(int16_t)take(2);
            const uint8_t attrs=(uint8_t)take(1);const unsigned name=take(1),size=take(4);
            if(name>bytes.size()-cursor) throw std::runtime_error("Truncated resource oracle name");
            cursor+=name;
            if(size>bytes.size()-cursor) throw std::runtime_error("Truncated resource oracle data");
            g_resource_source.emplace(ResourceKey{reference,type,id},OracleResource{attrs,
                std::vector<uint8_t>(bytes.begin()+cursor,bytes.begin()+cursor+size)});cursor+=size;
        }
    }
    if(cursor!=bytes.size()) throw std::runtime_error("Trailing resource oracle packet bytes");
    g_resource_a5=resource_read_file("artifacts/startup-resource-a5.bin");
    if(g_resource_a5.size()!=A5_SIZE) throw std::runtime_error("Wrong canonical resource A5 size");
}

static uint32_t actual_resource_get(bool oracle,uint32_t type,int16_t id) {
    if(!oracle) {
        const uint32_t before=g_actual_resources->loads();
        const uint32_t handle=g_actual_resources->get(type,id);
        g_startup_allocations[0]+=g_actual_resources->loads()-before;
        if(handle && type==0x50494334 && id==128) {
            if(g_startup_fault==10) startup_write(false,handle+4,startup_read(false,handle+4,1)^1,1);
            if(g_startup_fault==12) startup_write(false,handle,handle+8);
            if(g_startup_fault==15) startup_write(false,handle+4+1759,startup_read(false,handle+4+1759,1)^1,1);
        }
        if(handle && type==0x50494354 && id==130 && g_startup_fault==11)
            startup_write(false,handle+4+4,startup_read(false,handle+4+4,2)+2,2);
        return handle;
    }
    for(int16_t reference:{(int16_t)(g_oracle_sound_bound && g_oracle_resource_current==7 ? 7:17),(int16_t)17}) {
        const ResourceKey key{reference,type,id};
        const auto source=g_resource_source.find(key);
        if(source==g_resource_source.end()) continue;
        const auto loaded=g_resource_loaded.find(key);
        if(loaded!=g_resource_loaded.end()) return loaded->second.handle;
        const uint32_t size=(uint32_t)source->second.data.size();
        const uint32_t handle=startup_allocate(true,size+4,false);
        if(!handle) return 0;
        startup_write(true,handle,handle+4);
        for(uint32_t i=0;i<size;++i) startup_write(true,handle+4+i,source->second.data[i],1);
        g_resource_loaded.emplace(key,OracleLoadedResource{handle,(source->second.attributes&0x10)!=0});
        ++g_oracle_resource_loads;return handle;
    }
    return 0;
}
static void actual_resource_lock(bool oracle,uint32_t handle) {
    if(!oracle) {g_actual_resources->lock(handle);return;}
    for(auto& [key,loaded]:g_resource_loaded) if(loaded.handle==handle) {loaded.locked=true;return;}
    throw std::runtime_error("Oracle HLock did not receive a resource handle");
}
static void actual_resource_release(bool oracle,uint32_t handle) {
    if(!oracle) {if(g_startup_fault!=13) g_actual_resources->release(handle);return;}
    for(auto it=g_resource_loaded.begin();it!=g_resource_loaded.end();++it) if(it->second.handle==handle) {
        if(g_resource_source.at(it->first).attributes&2) return;
        startup_write(true,handle,0);g_resource_loaded.erase(it);return;
    }
}
static std::string actual_resource_difference() {
    if(!g_actual_resources) return {};
    if(g_actual_resources->current()!=g_oracle_resource_current) return "resource.current_file";
    if(g_actual_resources->loads()!=g_oracle_resource_loads) return "resource.loads";
    std::vector<std::tuple<int16_t,uint32_t,int16_t,uint32_t,bool>> oracle;
    for(int16_t ref:{17,7}) for(const auto& [key,loaded]:g_resource_loaded) {
        if(std::get<0>(key)==ref) oracle.emplace_back(ref,std::get<1>(key),std::get<2>(key),loaded.handle,loaded.locked);
    }
    if(g_actual_resources->records()!=oracle) return "resource.loaded_owner_lock_records";
    return {};
}

// Tiny independent fork fixture for Resource Manager lifecycle/error policies.
// Actual startup payload comparisons above come from the untouched original.
static OIResources::Fork resource_policy_fork(uint8_t attributes,std::vector<uint8_t> data={1,2,3},uint32_t type=0x54455354) {
    const uint32_t map=256+4+(uint32_t)data.size();
    std::vector<uint8_t> bytes(map+50,0);
    const auto put=[&](size_t offset,uint32_t value,unsigned width) {
        for(unsigned i=0;i<width;++i) bytes[offset+i]=(uint8_t)(value>>((width-1-i)*8));
    };
    put(0,256,4);put(4,map,4);put(8,4+(uint32_t)data.size(),4);put(12,50,4);
    std::copy_n(bytes.begin(),16,bytes.begin()+map);
    put(256,(uint32_t)data.size(),4);std::copy(data.begin(),data.end(),bytes.begin()+260);
    put(map+24,28,2);put(map+26,50,2); // type list and empty name list
    put(map+30,type,4);put(map+36,10,2); // one reference
    put(map+38,0xfffd,2);put(map+40,0xffff,2);put(map+42,attributes,1);
    return OIResources::Fork(bytes);
}

static int drive_resource_ownership() {
    resource_oracle_inputs();
    const auto app=OIResources::Fork::load("assets/mac/Operation Intercept.rsrc");
    const auto sound=OIResources::Fork::load("assets/mac/Sounds.rsrc");
    int cases=0,failures=0;
    const auto check=[&](bool passed,const char* field) {
        ++cases;if(!passed) {++failures;printf("DIFF resource ownership first=%s\n",field);}
    };
    for(const auto& [key,source]:g_resource_source) {
        const auto [reference,type,id]=key;
        if(type!=0x50494334 && type!=0x50494354 && type!=0x736e6420 &&
           type!=0x48494748 && type!=0x53546154 && type!=0x50524546) continue;
        MacOwnedArena arena(0x300000,(uint32_t)source.data.size()*2+24,0xa5);
        OIResources::Store store(arena);store.bind(reference,reference==17 ? app:sound);
        const uint32_t handle=store.get(type,id),size=(uint32_t)source.data.size();
        auto* bytes=arena.map(handle,size+4);
        bool passed=handle==0x300000 && bytes && store.error()==0 && store.loads()==1;
        passed=passed && bytes[0]==0 && bytes[1]==0x30 && bytes[2]==0 && bytes[3]==4 &&
            std::equal(source.data.begin(),source.data.end(),bytes+4) &&
            store.locked(handle)==((source.attributes&0x10)!=0);
        if(!passed) {check(false,"original_payload_or_master");continue;}
        bytes[size+3]^=1; // a cached load must preserve owned mutations
        const uint32_t cursor=arena.cursor();
        passed=store.get(type,id)==handle && store.loads()==1 && arena.cursor()==cursor &&
            bytes[size+3]==(uint8_t)(source.data.back()^1);
        store.lock(handle);passed=passed && store.locked(handle);
        store.release(handle);
        if(source.attributes&2) passed=passed && store.get(type,id)==handle;
        else {
            passed=passed && !arena.map(handle,4) && !arena.map(handle+4,size) &&
                arena.cursor()==cursor && arena.storage()[0]==0 && arena.storage()[1]==0 &&
                arena.storage()[2]==0 && arena.storage()[3]==0;
            const uint32_t reloaded=store.get(type,id);
            const auto* payload=arena.map(reloaded+4,size);
            passed=passed && reloaded!=handle && store.loads()==2 && payload &&
                std::equal(source.data.begin(),source.data.end(),payload);
        }
        check(passed,"cached_mutation_lock_release_reload");
    }
    {
        MacOwnedArena arena(0x300000,64,0xa5);OIResources::Store store(arena);
        check(store.current()==-1 && !store.get(0x54455354,-3) && store.error()==-192,
            "missing_resource");
        store.bind(17,resource_policy_fork(0));const uint32_t app_handle=store.get(0x54455354,-3);
        store.bind(7,resource_policy_fork(0,{9,8,7}));const uint32_t sound_handle=store.get(0x54455354,-3);
        check(app_handle!=sound_handle && arena.map(sound_handle+4,3)[0]==9,"current_file_priority");
        store.use(17);check(store.get(0x54455354,-3)==app_handle,"exclude_later_opened_file");
        store.use(99);check(store.current()==17 && store.error()==-193,"invalid_file_keeps_current");
        bool rejected=false;try {store.bind(17,resource_policy_fork(0));} catch(const std::invalid_argument&) {rejected=true;}
        check(rejected && store.current()==17,"duplicate_bound_file");
        store.release(0x123456);check(store.error()==-192 && store.records().size()==2,"unowned_release");
        rejected=false;try {store.lock(0x123456);} catch(const std::runtime_error&) {rejected=true;}
        check(rejected && store.records().size()==2,"unowned_lock");
    }
    {
        MacOwnedArena arena(0x300000,6,0xa5);OIResources::Store store(arena);store.bind(17,resource_policy_fork(0));
        const auto before=arena.storage();
        check(!store.get(0x54455354,-3) && store.error()==-108 && arena.cursor()==0 &&
            store.records().empty() && store.loads()==0 && before==arena.storage(),"allocation_failure_atomic");
    }
    {
        MacOwnedArena arena(0x300000,64);OIResources::Store store(arena);
        store.bind(17,resource_policy_fork(0));store.bind(7,resource_policy_fork(0,{7},0x42414e4b));
        const uint32_t handle=store.get(0x54455354,-3);
        check(handle && store.current()==7 && std::get<0>(store.records().at(0))==17 &&
            arena.map(handle+4,3)[0]==1,"fallback_to_earlier_open_file");
    }
    {
        MacOwnedArena arena(0x300000,64);OIResources::Store store(arena);store.bind(17,resource_policy_fork(2|16));
        const uint32_t handle=store.get(0x54455354,-3);arena.map(handle+4,3)[0]=91;store.release(handle);
        check(store.locked(handle) && store.get(0x54455354,-3)==handle &&
            arena.map(handle+4,3)[0]==91 && store.loads()==1,"changed_resource_retains_mutations");
    }
    for(uint8_t attributes:{(uint8_t)1,(uint8_t)64,(uint8_t)0}) {
        MacOwnedArena arena(0x300000,64,0xa5);OIResources::Store store(arena);
        store.bind(17,resource_policy_fork(attributes,attributes ? std::vector<uint8_t>{1}:std::vector<uint8_t>{}));
        bool rejected=false;try {store.get(0x54455354,-3);} catch(const std::runtime_error&) {rejected=true;}
        check(rejected && arena.cursor()==0 && store.loads()==0 && store.records().empty(),"unresolved_resource_guard");
    }
    {
        MacOwnedArena arena(0x300000,64);const uint32_t address=arena.allocate(8,false);
        check(!arena.retire(address+1) && arena.map(address,8) && arena.retire(address) &&
            !arena.retire(address) && !arena.map(address,1) && arena.cursor()==8,"retire_exact_owner");
    }
    {
        MacOwnedArena arena(0x300000,64,0xa5);OIResources::Store store(arena);
        auto* saved=g_actual_resources;g_actual_resources=&store;
        const auto before=arena.storage();const auto events=g_startup_events[0].size();
        bool rejected=false;
        try {startup_effect(false,0xa9ab,{0x300000,0x50524546,128,0x300008});}
        catch(const std::runtime_error& error) {rejected=std::string(error.what()).find("AddResource")!=std::string::npos;}
        g_actual_resources=saved;
        check(rejected && before==arena.storage() && arena.cursor()==0 && store.records().empty() &&
            g_startup_events[0].size()==events,"unresolved_add_resource_guard");
    }
    printf("Resource ownership: %d cases, %d failures; original payloads plus explicit noncompacting policy\n",cases,failures);
    return failures;
}
