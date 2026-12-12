#pragma once
#include "execution_profile.h"
#include "mac_resources.h"

// PLATFORM-ADAPT: diagnostic owned ColourTable / Palette public-field model.
// Apple Inside Macintosh: Imaging With QuickDraw 4-83/4-94; Advanced Color
// Imaging Reference 1-4/1-5/1-9/1-11. This is NOT a live Palette Manager:
// private fields retain heap poison; ctSeed normalization, implicit activation,
// device CLUTs, update events and disposal of bound palettes remain unproved.
class MacPaletteModel {
    struct Record {uint32_t size;uint16_t entries;bool palette;};
    MacOwnedArena& heap_;
    std::map<uint32_t,Record> records_;
    std::map<uint32_t,std::pair<uint32_t,bool>> bindings_;
    static uint32_t read(const uint8_t* p,unsigned width) {
        uint32_t v=0;for(unsigned i=0;i<width;++i) v=v<<8|p[i];return v;
    }
    static void write(uint8_t* p,uint32_t v,unsigned width) {
        for(unsigned i=0;i<width;++i) p[i]=(uint8_t)(v>>((width-1-i)*8));
    }
    const Record& record(uint32_t handle,bool palette) const {
        const auto found=records_.find(handle);
        if(found==records_.end() || found->second.palette!=palette)
            throw std::runtime_error("Unowned colour-table/palette handle");
        const auto* bytes=heap_.map(handle,found->second.size+4);
        if(!bytes || read(bytes,4)!=handle+4)
            throw std::runtime_error("Lost colour-table/palette master pointer ownership");
        return found->second;
    }
public:
    explicit MacPaletteModel(MacOwnedArena& heap):heap_(heap) {}
    MacPaletteModel(const MacPaletteModel&)=delete;
    MacPaletteModel& operator=(const MacPaletteModel&)=delete;
    // Resource lookup/search is the caller's explicit opened-fork contract.
    // Each call owns a fresh copy; it is not a cached Resource Manager handle.
    // Source ctSeed is retained as a DECLARED MODEL policy, not ROM evidence.
    uint32_t copy_table(const OIResources::Entry* source) {
        require_diagnostic_path("owned colour-table model (ctSeed/Memory Manager unresolved)");
        if(!source) return 0;
        if(source->type!=0x636c7574 || (source->attributes&0x41) || source->data.size()<8)
            throw std::runtime_error("Unsupported colour-table resource owner/format");
        const auto& input=source->data;
        const uint32_t entries=read(input.data()+6,2)+1;
        if(entries>256 || read(input.data()+4,2)!=0 || input.size()!=8+entries*8)
            throw std::runtime_error("Unsupported colour-table flags/size");
        const uint32_t size=(uint32_t)input.size(),handle=heap_.allocate(size+4,false);
        if(!handle) return 0;
        auto* bytes=heap_.map(handle,size+4);write(bytes,handle+4,4);
        std::copy(input.begin(),input.end(),bytes+4);
        records_.emplace(handle,Record{size,(uint16_t)entries,false});return handle;
    }
    uint32_t new_palette(int16_t entries,uint32_t table,uint16_t usage,uint16_t tolerance) {
        require_diagnostic_path("owned palette model (private fields/activation unresolved)");
        if(entries<=0 || entries>256) throw std::runtime_error("Unsupported palette entry count");
        const uint8_t* colours=nullptr;
        if(table) {
            const auto& src=record(table,false);
            colours=heap_.map(table+4,src.size);
            const uint32_t live_entries=read(colours+6,2)+1;
            if(read(colours+4,2)!=0 || live_entries>256 || src.size!=8+live_entries*8)
                throw std::runtime_error("Mutated colour-table flags/size unresolved");
            if((uint32_t)entries>live_entries) throw std::runtime_error("Palette remainder initialization unresolved");
        }
        const uint32_t size=16+(uint32_t)entries*16,handle=heap_.allocate(size+4,false);
        if(!handle) return 0;
        auto* bytes=heap_.map(handle,size+4);write(bytes,handle+4,4);write(bytes+4,entries,2);
        for(int i=0;i<entries;++i) {
            auto* info=bytes+4+16+i*16;
            if(colours) std::copy_n(colours+8+i*8+2,6,info);
            else std::fill_n(info,6,0); // documented NewPalette(nil) RGB black
            write(info+6,usage,2);write(info+8,tolerance,2);
            // ciDataFields and pmDataFields remain explicit opaque heap bytes.
        }
        records_.emplace(handle,Record{size,(uint16_t)entries,true});return handle;
    }
    void set_palette(uint32_t window,uint32_t palette,bool updates) {
        require_diagnostic_path("palette-window association model (implicit activation unresolved)");
        record(palette,true);
        if(!heap_.map(window,2)) throw std::runtime_error("Unowned palette window/port token");
        bindings_[window]={palette,updates};
    }
    // Disposal of attached palettes needs original window/port lifecycle proof.
    void dispose(uint32_t handle,bool palette) {
        require_diagnostic_path("colour ownership disposal model (Mac heap lifecycle unresolved)");
        record(handle,palette);
        for(const auto& [window,binding]:bindings_) if(binding.first==handle)
            throw std::runtime_error("Bound palette disposal/activation unresolved");
        write(heap_.map(handle,4),0,4);heap_.retire(handle);records_.erase(handle);
    }
    auto records() const {
        std::vector<std::tuple<uint32_t,uint32_t,uint16_t,bool>> result;
        for(const auto& [handle,rec]:records_) result.emplace_back(handle,rec.size,rec.entries,rec.palette);
        return result;
    }
    const auto& bindings() const {return bindings_;}
};
