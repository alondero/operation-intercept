#pragma once
#include "mac_colour_port.h"
#include <optional>

// PLATFORM-ADAPT: GetNewCWindow PUBLIC resource/record ownership only.
// Apple Inside Macintosh: Toolbox Essentials, Window Manager (4-47,4-58,
// 4-91,4-100,4-160). WDEF/System private effects are NOT implemented here.
// No production provider is installed. All entries reject authentic first.
class MacColourWindowModel {
public:
    struct Resource {
        std::array<uint8_t,8> bounds;
        uint32_t refcon;
        std::vector<uint8_t> title;
    };
    // window record, current device, Pascal title handle, raw WinCTab handle.
    using Ownership=std::array<uint32_t,4>;
    struct SystemInputs {
        uint32_t device;
        std::array<uint8_t,8> screen_bounds;
        std::array<uint16_t,3> highlight;
        uint16_t application_font;
        bool definition_available;
    };
private:
    MacOwnedArena& heap_;
    MacColourPortModel& ports_;
    std::map<uint32_t,Ownership> windows_;
    static uint32_t read(const uint8_t* p,unsigned n) {
        uint32_t v=0;for(unsigned i=0;i<n;++i) v=v<<8|p[i];return v;
    }
    static void write(uint8_t* p,uint32_t v,unsigned n) {
        for(unsigned i=0;i<n;++i) p[i]=(uint8_t)(v>>((n-i-1)*8));
    }
    uint8_t* mapped(uint32_t address,uint32_t size) const {
        auto* p=heap_.map(address,size);
        if((address&1) || !p) throw std::runtime_error("Unowned colour-window record");
        return p;
    }
    static bool overlap(uint32_t a,uint32_t n,uint32_t b,uint32_t m) {
        return a<b+m && b<a+n;
    }
    void reject_storage_alias(uint32_t storage,uint32_t device) const {
        const uint32_t gd=read(mapped(device,4),4),pmh=read(mapped(gd+22,4),4);
        const uint32_t pm=read(mapped(pmh,4),4),cth=read(mapped(pm+42,4),4);
        const uint32_t ct=read(mapped(cth,4),4);
        const auto* pixels=mapped(pm,50);
        const int height=(int16_t)read(pixels+10,2)-(int16_t)read(pixels+6,2);
        if(height<=0) throw std::runtime_error("Colour-window device geometry unresolved");
        const uint32_t size=(read(pixels+4,2)&0x3fff)*(uint32_t)height;
        const uint32_t base=read(pixels,4);mapped(base,size);
        for(const auto& [address,length]:std::array<std::pair<uint32_t,uint32_t>,7>{
            {{device,4},{gd,42},{pmh,4},{pm,50},{cth,4},{ct,136},{base,size}}})
            if(overlap(storage,156,address,length)) throw std::runtime_error("Window storage aliases device ownership");
        for(const auto& owner:ports_.records()) {
            if(overlap(storage,156,owner[0],108)) throw std::runtime_error("Window storage aliases an open port");
            const uint32_t sizes[]={54,30,14,14,32,32,32};
            for(unsigned i=0;i<7;++i) if(overlap(storage,156,owner[2+i],sizes[i]))
                throw std::runtime_error("Window storage aliases port children");
            const uint32_t peer_pm=read(mapped(owner[2],4),4);
            const auto* peer=mapped(peer_pm,50);
            const int peer_height=(int16_t)read(peer+10,2)-(int16_t)read(peer+6,2);
            if(peer_height<=0) throw std::runtime_error("Peer framebuffer geometry unresolved");
            const uint32_t peer_size=(read(peer+4,2)&0x3fff)*(uint32_t)peer_height;
            const uint32_t peer_base=read(peer,4);mapped(peer_base,peer_size);
            if(overlap(storage,156,peer_base,peer_size)) throw std::runtime_error("Window storage aliases a peer framebuffer");
            const uint32_t peer_device_data=read(mapped(owner[1],4),4);
            const uint32_t peer_table_handle=read(mapped(peer_device_data+22,4),4);
            const uint32_t peer_device_pm=read(mapped(peer_table_handle,4),4);
            const uint32_t peer_device_table_handle=read(mapped(peer_device_pm+42,4),4);
            const uint32_t peer_device_table=read(mapped(peer_device_table_handle,4),4);
            for(const auto& [address,length]:std::array<std::pair<uint32_t,uint32_t>,6>{
                {{owner[1],4},{peer_device_data,42},{peer_table_handle,4},
                 {peer_device_pm,50},{peer_device_table_handle,4},{peer_device_table,136}}})
                if(overlap(storage,156,address,length)) throw std::runtime_error("Window storage aliases a peer device record");
        }
        for(const auto& [window,owner]:windows_) {
            if(overlap(storage,156,window,156)) throw std::runtime_error("Window storage aliases another window");
            for(unsigned i:{2u,3u}) {
                const auto* data=mapped(owner[i]+4,i==2 ? 1:8);
                const uint32_t length=i==2 ? data[0]+5:12+8*(read(data+6,2)+1);
                if(overlap(storage,156,owner[i],length)) throw std::runtime_error("Window storage aliases window children");
            }
        }
    }
public:
    MacColourWindowModel(MacOwnedArena& heap,MacColourPortModel& ports):heap_(heap),ports_(ports) {}
    static Resource decode(std::span<const uint8_t> wind) {
        require_diagnostic_path("colour WIND resource (System/WDEF behavior unresolved)");
        if(wind.size()<19) throw std::runtime_error("Truncated WIND resource");
        const size_t end=19u+wind[18],aligned=(end+1u)&~size_t(1);
        if(wind.size()!=aligned || end>wind.size())
            throw std::runtime_error("WIND title/auto-position layout unresolved");
        if(read(wind.data()+8,2)!=4 || wind[10] || wind[11] || wind[12] || wind[13])
            throw std::runtime_error("Only original invisible noGrowDocProc WIND established");
        const int height=(int16_t)read(wind.data()+4,2)-(int16_t)read(wind.data(),2);
        const int width=(int16_t)read(wind.data()+6,2)-(int16_t)read(wind.data()+2,2);
        if(height<=0 || width<=0 || height>32767 || width>32767)
            throw std::runtime_error("WIND rectangle outside supported local coordinates");
        Resource r;std::copy_n(wind.data(),8,r.bounds.begin());r.refcon=read(wind.data()+14,4);
        r.title.assign(wind.begin()+18,wind.begin()+end);return r;
    }
    uint32_t create(std::span<const uint8_t> wind,std::span<const uint8_t> wctb,
                    uint32_t storage,uint32_t behind,const SystemInputs& system) {
        require_diagnostic_path("GetNewCWindow public ownership (System/WDEF/heap effects unresolved)");
        // NIL behavior is established, but exact original failure heap effects
        // are not. This diagnostic host policy returns NIL before allocation.
        if(wind.empty() || !system.definition_available) return 0;
        const auto resource=decode(wind);
        if(wctb.size()<8 || wctb.size()!=8u+8u*(read(wctb.data()+6,2)+1u) ||
           read(wctb.data(),4) || read(wctb.data()+4,2))
            throw std::runtime_error("Missing/default or unsupported window colour table");
        // Snapshot inputs before a supplied storage alias could overwrite them.
        const std::vector<uint8_t> colours(wctb.begin(),wctb.end());
        const auto inputs=system;
        if(behind!=UINT32_MAX || !windows_.empty())
            throw std::runtime_error("Window list/insertion/activation effects unresolved");
        if(storage) {mapped(storage,156);reject_storage_alias(storage,inputs.device);}
        uint32_t end=heap_.cursor();
        std::vector<uint32_t> sizes;
        if(!storage) sizes.push_back(156);
        for(uint32_t n:{54u,30u,14u,14u,32u,32u,32u}) sizes.push_back(n);
        sizes.push_back((uint32_t)resource.title.size()+4);sizes.push_back((uint32_t)colours.size()+4);
        for(uint32_t n:sizes) {
            end=(end+3u)&~3u;
            if(end>heap_.storage().size() || n>heap_.storage().size()-end)
                throw std::runtime_error("GetNewCWindow allocation-failure effects unresolved");
            end+=n;
        }
        // Device validation is delegated to OpenCPort. A device rejection after
        // this nonrelocatable allocation is an explicit partial host boundary;
        // no Macintosh allocation/failure claim is made by this model.
        if(!storage) storage=heap_.allocate(156,false);
        const auto port=ports_.open(storage,inputs.device,inputs.screen_bounds,inputs.highlight);
        const auto copy_handle=[&](std::span<const uint8_t> data) {
            const uint32_t h=heap_.allocate((uint32_t)data.size()+4,false);
            if(!h) throw std::runtime_error("Preflighted window child allocation failed");
            write(mapped(h,4),h+4,4);std::copy(data.begin(),data.end(),mapped(h+4,(uint32_t)data.size()));return h;
        };
        const uint32_t title=copy_handle(resource.title),table=copy_handle(colours);
        auto* record=mapped(storage,156);
        const int top=(int16_t)read(resource.bounds.data(),2),left=(int16_t)read(resource.bounds.data()+2,2);
        write(record+16,0,4);write(record+20,(uint16_t)((int16_t)read(resource.bounds.data()+4,2)-top),2);
        write(record+22,(uint16_t)((int16_t)read(resource.bounds.data()+6,2)-left),2);
        auto* pixmap=mapped(port[2]+4,50);
        for(unsigned i=0;i<4;++i) write(pixmap+6+i*2,
            (uint16_t)((int16_t)read(inputs.screen_bounds.data()+i*2,2)-(i%2 ? left:top)),2);
        write(record+68,inputs.application_font,2);
        write(record+108,8,2);write(record+110,0,4);
        write(record+134,title,4);write(record+140,0,4);write(record+144,0,4);
        write(record+148,0,4);write(record+152,resource.refcon,4);
        // strucRgn/contRgn/updateRgn, WDEF/data handles, titleWidth are opaque
        // poison. The raw table is owned here, NOT installed in System AuxWinRec.
        windows_.emplace(storage,Ownership{storage,inputs.device,title,table});return storage;
    }
    std::vector<Ownership> records() const {
        std::vector<Ownership> r;for(const auto& [window,owner]:windows_) r.push_back(owner);return r;
    }
};
