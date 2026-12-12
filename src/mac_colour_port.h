#pragma once
#include "execution_profile.h"
#include "mac_owned_arena.h"
#include <array>
#include <map>
#include <span>

// PLATFORM-ADAPT: owned colour-port PUBLIC initialization model.
// Apple Inside Macintosh: Imaging With QuickDraw 4-37/4-39/4-49/4-53/4-55.
// PixPat cache fields and CGrafPort's Style padding remain opaque heap bytes.
// The allocation order/placement is host policy, not a Macintosh heap claim.
// No live OpenCPort provider is installed. Authentic rejects before all effects.
class MacColourPortModel {
public:
    // port, device, PixMap, GrafVars, visible, clip, background, pen, fill.
    using Ownership=std::array<uint32_t,9>;
private:
    MacOwnedArena& heap_;
    std::map<uint32_t,Ownership> ports_;
    void (*observe_pixel_)(uint32_t,uint8_t,uint8_t);
    static uint32_t read(const uint8_t* bytes,unsigned size) {
        uint32_t value=0;for(unsigned i=0;i<size;++i) value=value<<8|bytes[i];return value;
    }
    static void write(uint8_t* bytes,uint32_t value,unsigned size) {
        for(unsigned i=0;i<size;++i) bytes[i]=(uint8_t)(value>>((size-1-i)*8));
    }
    uint8_t* mapped(uint32_t address,uint32_t size) const {
        if(address&1) throw std::runtime_error("Odd colour-port object address");
        auto* bytes=heap_.map(address,size);
        if(!bytes) throw std::runtime_error("Unowned colour-port object");
        return bytes;
    }
    uint32_t master(uint32_t handle,uint32_t size) const {
        const uint32_t pointer=read(mapped(handle,4),4);mapped(pointer,size);return pointer;
    }
    uint32_t handle(uint32_t size) {
        const uint32_t result=heap_.allocate(size+4,false);
        if(!result) throw std::runtime_error("Preflighted colour-port allocation failed");
        write(mapped(result,4),result+4,4);return result;
    }
    const Ownership& owned_port(uint32_t port) const {
        const auto found=ports_.find(port);
        if(found==ports_.end()) throw std::runtime_error("Unowned colour graphics port");
        const auto* bytes=mapped(port,108);
        if(read(bytes+6,2)!=0xc000 || read(bytes+2,4)!=found->second[2])
            throw std::runtime_error("Mutated colour-port version/PixMap ownership unresolved");
        return found->second;
    }
    uint8_t* owned_data(uint32_t handle,uint32_t size) const {
        if(read(mapped(handle,4),4)!=handle+4)
            throw std::runtime_error("Lost colour-port child master pointer");
        return mapped(handle+4,size);
    }
    static bool overlap(uint32_t first,uint32_t size,uint32_t other,uint32_t other_size) {
        return first<other+other_size && other<first+size;
    }
    void reject_metadata_alias(uint32_t address,uint32_t size,bool include_framebuffers) const {
        for(const auto& [port,owner]:ports_) {
            if(overlap(address,size,port,108)) throw std::runtime_error("Colour-port storage aliases an existing port");
            const unsigned sizes[]={54,30,14,14,32,32,32};
            for(unsigned i=0;i<7;++i) if(overlap(address,size,owner[2+i],sizes[i]))
                throw std::runtime_error("Colour-port storage aliases an owned child record");
            const uint32_t device=master(owner[1],42),pm_handle=read(mapped(device+22,4),4),pm=master(pm_handle,50);
            const uint32_t table_handle=read(mapped(pm+42,4),4),table=master(table_handle,136);
            for(const auto& [start,length]:std::array<std::pair<uint32_t,uint32_t>,6>{
                {{owner[1],4},{device,42},{pm_handle,4},{pm,50},{table_handle,4},{table,136}}})
                if(overlap(address,size,start,length)) throw std::runtime_error("Colour-port storage aliases device metadata");
            if(include_framebuffers) {
                const auto* pixels=owned_data(owner[2],50);
                const int height=(int16_t)read(pixels+10,2)-(int16_t)read(pixels+6,2);
                if(height<=0) throw std::runtime_error("Existing colour-port framebuffer geometry unresolved");
                const uint32_t length=(read(pixels+4,2)&0x3fff)*height,base=read(pixels,4);
                mapped(base,length);
                if(overlap(address,size,base,length)) throw std::runtime_error("Colour port aliases an existing framebuffer");
            }
        }
    }
public:
    explicit MacColourPortModel(MacOwnedArena& heap,void (*observe_pixel)(uint32_t,uint8_t,uint8_t)=nullptr)
        :heap_(heap),observe_pixel_(observe_pixel) {}
    MacColourPortModel(const MacColourPortModel&)=delete;
    MacColourPortModel& operator=(const MacColourPortModel&)=delete;
    Ownership open(uint32_t port,uint32_t device,std::span<const uint8_t,8> screen_bounds,
                   const std::array<uint16_t,3>& highlight) {
        require_diagnostic_path("colour-port public defaults (PixPat caches/Toolbox heap unresolved)");
        auto* destination=mapped(port,108);
        std::array<uint8_t,8> bounds_copy;std::copy(screen_bounds.begin(),screen_bounds.end(),bounds_copy.begin());
        const auto highlight_copy=highlight;
        if(ports_.count(port)) throw std::runtime_error("Already open colour-port owner");
        reject_metadata_alias(port,108,true);
        const uint32_t device_data=master(device,42);
        const uint32_t source_handle=read(mapped(device_data+22,4),4);
        const uint32_t source_address=master(source_handle,50);
        const auto* source=mapped(source_address,50);
        // Snapshot before any allocation/write. Bounds/depth/table describe the
        // current device; framebuffer bytes remain shared until JT044 replaces
        // baseAddr/rowBytes/bounds with its separately allocated offscreen image.
        std::array<uint8_t,50> pixmap;std::copy_n(source,50,pixmap.begin());
        const uint16_t pitch=(uint16_t)(read(source+4,2)&0x3fff);
        const int width=(int16_t)read(source+12,2)-(int16_t)read(source+8,2);
        const int height=(int16_t)read(source+10,2)-(int16_t)read(source+6,2);
        if(!(read(source+4,2)&0x8000) || !pitch || (pitch&1) || width<=0 || height<=0 ||
           pitch<(unsigned)(width+1)/2 || read(source+16,2)!=0 || read(source+18,4)!=0 || read(source+30,2)!=0 || read(source+32,2)!=4 ||
           read(source+34,2)!=1 || read(source+36,2)!=4 || read(source+38,4)!=0 || read(source+46,4)!=0)
            throw std::runtime_error("Unsupported current-device four-bit PixMap");
        const uint32_t pixels=read(source,4);
        mapped(pixels,(uint32_t)pitch*height);
        const uint32_t table=read(source+42,4),table_data=master(table,136);
        const auto* colours=mapped(table_data,136);
        if(read(colours+6,2)!=15 || (read(colours+4,2)!=0 && read(colours+4,2)!=0x8000))
            throw std::runtime_error("Unsupported current-device colour-table owner");
        for(const auto& [address,size]:std::array<std::pair<uint32_t,uint32_t>,6>{
            {{device,4},{device_data,42},{source_handle,4},{source_address,50},{table,4},{table_data,136}}})
            if(overlap(pixels,(uint32_t)pitch*height,address,size))
                throw std::runtime_error("Current-device framebuffer aliases metadata");
        reject_metadata_alias(pixels,(uint32_t)pitch*height,false);
        const auto overlap=[&](uint32_t address,uint32_t size) {return port<address+size && address<port+108;};
        for(const auto& [address,size]:std::array<std::pair<uint32_t,uint32_t>,7>{
            {{device,4},{device_data,42},{source_handle,4},{source_address,50},
             {table,4},{table_data,136},{pixels,(uint32_t)pitch*height}}})
            if(overlap(address,size)) throw std::runtime_error("Colour port aliases device ownership");
        // Atomic host-policy rejection. Original partial allocation/failure
        // effects need Macintosh Memory Manager evidence and remain guarded.
        uint32_t end=heap_.cursor();
        for(uint32_t size:{54u,30u,14u,14u,32u,32u,32u}) {
            end=(end+3u)&~3u;
            if(end>heap_.storage().size() || size>heap_.storage().size()-end)
                throw std::runtime_error("OpenCPort allocation failure effects unresolved");
            end+=size;
        }
        Ownership owned{port,device,handle(50),handle(26),handle(10),handle(10),handle(28),handle(28),handle(28)};
        std::copy(pixmap.begin(),pixmap.end(),mapped(owned[2]+4,50));
        auto* variables=mapped(owned[3]+4,26);std::fill_n(variables,26,0);
        for(unsigned i=0;i<3;++i) write(variables+6+i*2,highlight_copy[i],2);
        auto* visible=mapped(owned[4]+4,10);write(visible,10,2);
        std::copy(bounds_copy.begin(),bounds_copy.end(),visible+2);
        auto* clip=mapped(owned[5]+4,10);write(clip,10,2);
        write(clip+2,0x80008000,4);write(clip+6,0x7fff7fff,4);
        for(unsigned i=6;i<9;++i) {
            auto* pattern=mapped(owned[i]+4,28);write(pattern,0,2);
            std::fill_n(pattern+20,8,i==6 ? 0:0xff);
            // patMap/patData/patXData/patXValid/patXMap are opaque. A caller
            // needing their cache/allocator behavior requires another provider.
        }
        write(destination,0,2);write(destination+2,owned[2],4);write(destination+6,0xc000,2);
        write(destination+8,owned[3],4);write(destination+12,0,2);write(destination+14,0x8000,2);
        std::copy(bounds_copy.begin(),bounds_copy.end(),destination+16);
        write(destination+24,owned[4],4);write(destination+28,owned[5],4);write(destination+32,owned[6],4);
        std::fill_n(destination+36,6,0);std::fill_n(destination+42,6,0xff);
        write(destination+48,0,4);write(destination+52,0x00010001,4);write(destination+56,8,2);
        write(destination+58,owned[7],4);write(destination+62,owned[8],4);
        write(destination+66,0,2);write(destination+68,0,2);write(destination+70,0,1);
        write(destination+72,1,2);write(destination+74,0,2);write(destination+76,0,4);
        write(destination+80,33,4);write(destination+84,30,4);
        write(destination+88,0,2);write(destination+90,0,2);
        for(unsigned off:{92u,96u,100u,104u}) write(destination+off,0,4);
        ports_.emplace(port,owned);return owned;
    }
    void rect_region(uint32_t region,std::span<const uint8_t,8> rect) {
        require_diagnostic_path("owned rectangular region (general regions/Toolbox lifecycle unresolved)");
        bool found=false;
        for(const auto& [port,record]:ports_) found=found || record[4]==region || record[5]==region;
        if(!found) throw std::runtime_error("Region is not owned by a colour port");
        std::array<uint8_t,8> input;std::copy(rect.begin(),rect.end(),input.begin());
        auto* bytes=owned_data(region,10);write(bytes,10,2);
        // QuickDraw's canonical empty region has an all-zero bounding box.
        if((int16_t)read(input.data()+4,2)<=(int16_t)read(input.data(),2) ||
           (int16_t)read(input.data()+6,2)<=(int16_t)read(input.data()+2,2)) std::fill_n(bytes+2,8,0);
        else std::copy(input.begin(),input.end(),bytes+2);
    }
    void clip_rect(uint32_t port,std::span<const uint8_t,8> rect) {
        require_diagnostic_path("colour-port ClipRect (general clipping/provider unresolved)");
        const auto& owner=owned_port(port);
        if(read(mapped(port+28,4),4)!=owner[5]) throw std::runtime_error("Lost colour-port clipping owner");
        rect_region(owner[5],rect);
    }
    void fore_colour(uint32_t port,uint32_t selector) {
        require_diagnostic_path("colour-port ForeColor (general Color Manager/provider unresolved)");
        const auto& owner=owned_port(port);
        if(selector!=30 && selector!=33) throw std::runtime_error("Unestablished standard foreground colour");
        const uint32_t device=master(owner[1],42),pm=master(read(mapped(device+22,4),4),50);
        const uint32_t table=master(read(mapped(pm+42,4),4),136);
        const auto* colours=mapped(table,136);
        if(read(colours+6,2)!=15 || (read(colours+4,2)!=0 && read(colours+4,2)!=0x8000))
            throw std::runtime_error("Mutated current-device colour table unsupported");
        const uint16_t component=selector==30 ? 0xffff:0;
        uint32_t index=UINT32_MAX;
        for(unsigned i=0;i<16;++i) {
            const auto* spec=colours+8+i*8;
            if(read(spec+2,2)==component && read(spec+4,2)==component && read(spec+6,2)==component) {
                index=read(colours+4,2)==0x8000 ? i:read(spec,2);break;
            }
        }
        if(index>15) throw std::runtime_error("Approximate colour matching unresolved");
        auto* bytes=mapped(port,108);
        for(unsigned i=0;i<3;++i) write(bytes+36+i*2,component,2);
        write(bytes+80,index,4);
    }
    void paint_rect(uint32_t port,std::span<const uint8_t,8> rect) {
        require_diagnostic_path("four-bit PaintRect (general QuickDraw/private patterns unresolved)");
        const auto& owner=owned_port(port);const auto* bytes=mapped(port,108);
        if(read(bytes+24,4)!=owner[4] || read(bytes+28,4)!=owner[5] || read(bytes+58,4)!=owner[7])
            throw std::runtime_error("Mutated colour-port draw owners unsupported");
        const auto* visible=owned_data(owner[4],10);const auto* clip=owned_data(owner[5],10);
        const auto* pattern=owned_data(owner[7],28);const auto* pm=owned_data(owner[2],50);
        if(read(visible,2)!=10 || read(clip,2)!=10 || read(pattern,2)!=0 || read(bytes+56,2)!=8 || read(bytes+66,2)!=0 ||
           read(bytes+92,4)!=0 || read(bytes+96,4)!=0 || read(bytes+100,4)!=0 || read(bytes+104,4)!=0 ||
           read(pm+16,2)!=0 || read(pm+18,4)!=0 || read(pm+30,2)!=0 || read(pm+32,2)!=4 || read(pm+34,2)!=1 || read(pm+36,2)!=4 ||
           read(pm+38,4)!=0 || read(pm+46,4)!=0 || read(bytes+80,4)>15)
            throw std::runtime_error("Unestablished region/pattern/depth/transfer-mode drawing");
        for(unsigned i=20;i<28;++i) if(pattern[i]!=0xff)
            throw std::runtime_error("General pattern phase/rasterization unresolved");
        std::array<int,4> intersection;
        for(unsigned i=0;i<4;++i) intersection[i]=(int16_t)read(rect.data()+i*2,2);
        for(const auto* bounds:{bytes+16,pm+6,visible+2,clip+2}) for(unsigned i=0;i<4;++i) {
            const int edge=(int16_t)read(bounds+i*2,2);
            intersection[i]=i<2 ? std::max(intersection[i],edge):std::min(intersection[i],edge);
        }
        if(intersection[0]>=intersection[2] || intersection[1]>=intersection[3]) return;
        const int top=(int16_t)read(pm+6,2),left=(int16_t)read(pm+8,2);
        const int width=(int16_t)read(pm+12,2)-left,height=(int16_t)read(pm+10,2)-top;
        const uint32_t pitch=read(pm+4,2)&0x3fff,base=read(pm,4);
        if(!(read(pm+4,2)&0x8000) || (pitch&1) || width<=0 || height<=0 || pitch<(unsigned)(width+1)/2)
            throw std::runtime_error("Unsupported four-bit PaintRect framebuffer geometry");
        auto* pixels=mapped(base,pitch*height);
        reject_metadata_alias(base,pitch*height,false);
        const uint8_t colour=(uint8_t)read(bytes+80,4);
        for(int y=intersection[0];y<intersection[2];++y) {
            const int first=intersection[1]-left,last=intersection[3]-left;
            for(int cell=first/2;cell<=(last-1)/2;++cell) {
                const uint32_t offset=(uint32_t)(y-top)*pitch+cell;const uint8_t before=pixels[offset];
                uint8_t value=before;
                if(cell*2>=first && cell*2<last) value=(uint8_t)((value&0x0f)|(colour<<4));
                if(cell*2+1>=first && cell*2+1<last) value=(uint8_t)((value&0xf0)|colour);
                pixels[offset]=value;
                if(observe_pixel_) observe_pixel_(base+offset,before,value);
            }
        }
    }
    std::vector<Ownership> records() const {
        std::vector<Ownership> result;for(const auto& [port,record]:ports_) result.push_back(record);return result;
    }
};
