#pragma once
#include "mac_owned_arena.h"
#include <fstream>
#include <cstdio>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <tuple>
#include <memory>

// PLATFORM-ADAPT: raw resource-fork bytes and stable Macintosh master pointers.
// Format/lifecycle: Inside Macintosh: More Macintosh Toolbox, chapter 1,
// pages 1-72, 1-107 and 1-121..125. No decoded host Picture/Handle is substituted.
// Heap addresses follow explicit noncompacting host ownership policy; this is
// not a full Macintosh Memory Manager or System/ROM resource-map implementation.
namespace OIResources {
struct Entry {
    uint32_t type;
    int16_t id;
    uint8_t attributes;
    std::vector<uint8_t> name,data;
};

class Fork {
    std::map<std::pair<uint32_t,int16_t>,Entry> entries_;
    static std::span<const uint8_t> slice(std::span<const uint8_t> bytes,size_t off,size_t size) {
        if(off>bytes.size() || size>bytes.size()-off)
            throw std::invalid_argument("Truncated resource fork range");
        return bytes.subspan(off,size);
    }
    static uint32_t number(std::span<const uint8_t> bytes,size_t off,unsigned width) {
        uint32_t value=0;
        for(uint8_t byte:slice(bytes,off,width)) value=value<<8|byte;
        return value;
    }
    static std::span<const uint8_t> unwrap(std::span<const uint8_t> bytes) {
        const uint32_t magic=number(bytes,0,4);
        if(magic!=0x00051607 && magic!=0x00051600) return bytes;
        if(number(bytes,4,4)!=0x00020000)
            throw std::invalid_argument("Unsupported AppleDouble/AppleSingle version");
        const unsigned count=number(bytes,24,2);
        slice(bytes,26,count*12u);
        std::span<const uint8_t> fork;
        bool found=false;
        for(unsigned i=0;i<count;++i) {
            const size_t pos=26+i*12u;
            if(number(bytes,pos,4)!=2) continue;
            if(found) throw std::invalid_argument("Duplicate wrapped resource fork");
            fork=slice(bytes,number(bytes,pos+4,4),number(bytes,pos+8,4));found=true;
        }
        if(!found) throw std::invalid_argument("Wrapped file has no resource fork");
        return fork;
    }
public:
    explicit Fork(std::span<const uint8_t> input) {
        if(input.size()>0x1000000u)
            throw std::invalid_argument("Resource image exceeds supported 24-bit size");
        const auto bytes=unwrap(input);
        slice(bytes,0,16);
        const uint32_t data_off=number(bytes,0,4),map_off=number(bytes,4,4);
        const auto data=slice(bytes,data_off,number(bytes,8,4));
        const auto map=slice(bytes,map_off,number(bytes,12,4));
        if(data_off<16 || map_off<16 ||
           (data_off<map_off+map.size() && map_off<data_off+data.size()))
            throw std::invalid_argument("Overlapping resource fork sections");
        slice(map,0,28);
        const uint32_t type_off=number(map,24,2),name_off=number(map,26,2);
        if(type_off<28 || name_off<type_off+2 || name_off>map.size())
            throw std::invalid_argument("Invalid resource map list offsets");
        const unsigned count=(number(map,type_off,2)+1u)&0xffffu;
        slice(map,type_off+2,count*8u);
        const size_t refs_begin=type_off+2+count*8u;
        if(refs_begin>name_off) throw std::invalid_argument("Resource type list overlaps names");
        std::vector<std::pair<size_t,size_t>> reference_ranges;
        std::map<uint32_t,bool> types;
        for(unsigned i=0;i<count;++i) {
            const size_t pos=type_off+2+i*8u;
            const uint32_t type=number(map,pos,4);
            if(!types.emplace(type,true).second) throw std::invalid_argument("Duplicate resource type");
            const unsigned refs=(number(map,pos+4,2)+1u)&0xffffu;
            const size_t ref_off=type_off+number(map,pos+6,2);
            slice(map,ref_off,refs*12u);
            if(ref_off<refs_begin || ref_off+refs*12u>name_off)
                throw std::invalid_argument("Resource references overlap map lists");
            for(const auto& [start,end]:reference_ranges)
                if(ref_off<end && start<ref_off+refs*12u)
                    throw std::invalid_argument("Overlapping resource reference lists");
            reference_ranges.emplace_back(ref_off,ref_off+refs*12u);
            for(unsigned j=0;j<refs;++j) {
                const size_t ref=ref_off+j*12u;
                const int16_t id=(int16_t)number(map,ref,2);
                const uint32_t name_relative=number(map,ref+2,2);
                const uint32_t resource_offset=number(map,ref+5,3);
                Entry entry{type,id,(uint8_t)number(map,ref+4,1),{}, {}};
                const auto payload=slice(data,resource_offset+4,number(data,resource_offset,4));
                entry.data.assign(payload.begin(),payload.end());
                if(name_relative!=0xffff) {
                    const size_t name_pos=name_off+name_relative;
                    const auto name=slice(map,name_pos+1,number(map,name_pos,1));
                    entry.name.assign(name.begin(),name.end());
                }
                if(!entries_.emplace(std::make_pair(type,id),std::move(entry)).second)
                    throw std::invalid_argument("Duplicate resource type/ID");
            }
        }
    }
    static Fork load(const std::string& path) {
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if(!file) throw std::runtime_error("Cannot open resource fork: "+path);
        const auto length=file.tellg();
        if(length<0 || length>0x1000000)
            throw std::invalid_argument("Resource fork exceeds supported 24-bit image size");
        std::vector<uint8_t> bytes((size_t)length);
        file.seekg(0);
        if(!file.read((char*)bytes.data(),length)) throw std::runtime_error("Cannot read complete resource fork: "+path);
        return Fork(bytes);
    }
    const Entry* find(uint32_t type,int16_t id) const {
        const auto found=entries_.find({type,id});
        return found==entries_.end() ? nullptr:&found->second;
    }
    const auto& entries() const {return entries_;}
};

class Store {
    struct Loaded {uint32_t handle;bool locked;};
    struct File {int16_t reference;Fork fork;std::map<std::pair<uint32_t,int16_t>,Loaded> loaded;};
    MacOwnedArena& heap_;
    std::vector<File> files_;
    size_t current_=0;
    int16_t error_=0;
    uint32_t loads_=0;
public:
    explicit Store(MacOwnedArena& heap):heap_(heap) {}
    Store(const Store&)=delete;
    Store& operator=(const Store&)=delete;
    // Bind an already-opened, parsed fork. File refs are explicit caller tokens;
    // this does not simulate OpenResFile's preload/System/ROM/heap side effects.
    void bind(int16_t reference,Fork fork) {
        if(reference<=0 || std::any_of(files_.begin(),files_.end(),
            [&](const File& file) {return file.reference==reference;}))
            throw std::invalid_argument("Invalid or duplicate bound resource file");
        files_.push_back({reference,std::move(fork),{}});current_=files_.size()-1;
        error_=0;
    }
    void use(int16_t reference) {
        error_=-193;
        for(size_t i=0;i<files_.size();++i) if(files_[i].reference==reference) {
            current_=i;error_=0;return;
        }
    }
    int16_t current() const {return files_.empty() ? -1:files_[current_].reference;}
    int16_t error() const {return error_;}
    uint32_t loads() const {return loads_;}
    // Read-only ownership evidence: home file/type/ID/master pointer/HLock.
    std::vector<std::tuple<int16_t,uint32_t,int16_t,uint32_t,bool>> records() const {
        std::vector<std::tuple<int16_t,uint32_t,int16_t,uint32_t,bool>> result;
        for(const auto& file:files_) for(const auto& [key,loaded]:file.loaded)
            result.emplace_back(file.reference,key.first,key.second,loaded.handle,loaded.locked);
        return result;
    }
    bool locked(uint32_t handle) const {
        for(const auto& file:files_) for(const auto& [key,loaded]:file.loaded)
            if(loaded.handle==handle) return loaded.locked;
        throw std::runtime_error("Handle does not own a loaded resource");
    }
    uint32_t get(uint32_t type,int16_t id) {
        error_=-192;
        if(files_.empty()) return 0;
        for(size_t reverse=current_+1;reverse;--reverse) {
            auto& file=files_[reverse-1];
            const auto* entry=file.fork.find(type,id);
            if(!entry) continue;
            const auto key=std::make_pair(type,id);
            const auto existing=file.loaded.find(key);
            if(existing!=file.loaded.end()) {
                if(!heap_.map(existing->second.handle,4))
                    throw std::runtime_error("Cached resource master pointer ownership was lost");
                error_=0;return existing->second.handle;
            }
            if(entry->attributes&1) throw std::runtime_error("Compressed resource loading is unresolved");
            if(entry->attributes&64) throw std::runtime_error("System-heap resource ownership is unresolved");
            if(entry->data.empty()) throw std::runtime_error("Zero-byte resource handle allocation is unresolved");
            if(entry->data.size()>UINT32_MAX-4) throw std::runtime_error("Resource allocation exceeds LONG size");
            const uint32_t handle=heap_.allocate((uint32_t)entry->data.size()+4,false);
            if(!handle) {error_=-108;return 0;}
            auto* bytes=heap_.map(handle,(uint32_t)entry->data.size()+4);
            const uint32_t data=handle+4;
            for(unsigned i=0;i<4;++i) bytes[i]=(uint8_t)(data>>(24-i*8));
            std::copy(entry->data.begin(),entry->data.end(),bytes+4);
            file.loaded.emplace(key,Loaded{handle,(entry->attributes&0x10)!=0});
            ++loads_;error_=0;return handle;
        }
        return 0;
    }
    void lock(uint32_t handle) {
        for(auto& file:files_) for(auto& [key,loaded]:file.loaded) if(loaded.handle==handle) {
            if(!heap_.map(handle,4)) throw std::runtime_error("HLock resource ownership was lost");
            loaded.locked=true;return;
        }
        throw std::runtime_error("HLock requires an owned loaded resource handle");
    }
    void release(uint32_t handle) {
        error_=-192;
        for(auto& file:files_) for(auto it=file.loaded.begin();it!=file.loaded.end();++it) {
            if(it->second.handle!=handle) continue;
            error_=0;
            if(file.fork.find(it->first.first,it->first.second)->attributes&2) return;
            auto* master=heap_.map(handle,4);
            if(!master) throw std::runtime_error("Resource master pointer ownership was lost");
            std::fill_n(master,4,0);
            heap_.retire(handle);file.loaded.erase(it);return;
        }
    }
};

// Native diagnostic export consumed by an independent Python fork parser.
// Contains original type/ID/attributes/MacRoman name/data, never decoded PNGs.
inline int dump_bank(const std::string& output) {
    const Fork forks[]={Fork::load("assets/mac/Operation Intercept.rsrc"),Fork::load("assets/mac/Sounds.rsrc")};
    std::ofstream file(output,std::ios::binary|std::ios::trunc);
    if(!file) throw std::runtime_error("Cannot open resource evidence output");
    const auto emit=[&](uint32_t value,unsigned width) {
        for(unsigned i=0;i<width;++i) file.put((char)(value>>((width-1-i)*8)));
    };
    file.write("OIR1",4);emit(2,4);
    for(unsigned index=0;index<2;++index) {
        emit(index ? 7:17,2);emit((uint32_t)forks[index].entries().size(),4);
        for(const auto& [key,entry]:forks[index].entries()) {
            emit(entry.type,4);emit((uint16_t)entry.id,2);emit(entry.attributes,1);
            emit((uint32_t)entry.name.size(),1);emit((uint32_t)entry.data.size(),4);
            file.write((const char*)entry.name.data(),entry.name.size());
            file.write((const char*)entry.data.data(),entry.data.size());
        }
    }
    file.close();
    if(!file) throw std::runtime_error("Cannot write complete resource evidence bank");
    std::printf("Native resource forks: %u application and %u sound records; byte-exact export\n",
        (unsigned)forks[0].entries().size(),(unsigned)forks[1].entries().size());
    std::printf("RESULT: INCOMPLETE (device/QuickDraw/SANE/sound/timing/persistence/navigation unverified)\n");
    return 2;
}
}
