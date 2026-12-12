namespace {
// PLATFORM-ADAPT: owned big-endian 68000 bus accesses. Even LONG addresses
// are supported; address-error/owner loss paths reject before pixel mutation.
class ColourBlitMemory {
    const ColourBlitRuntime& runtime;
public:
    explicit ColourBlitMemory(const ColourBlitRuntime& rt):runtime(rt) {
        if(!runtime.map_record) throw std::runtime_error("Colour blitter requires an owned Macintosh mapper");
    }
    uint8_t* map(uint32_t address,uint32_t size) {
        address&=0x00ffffffu;
        if((address&1) || size>0x1000000u-address)
            throw std::runtime_error("Colour blitter address-error/wrapped record path is unresolved");
        auto* bytes=runtime.map_record(address,size);
        if(!bytes) throw std::runtime_error("Colour blitter requires an owned Macintosh record");
        return bytes;
    }
    uint32_t read(uint32_t address) {
        const auto* bytes=map(address,4);
        return (uint32_t)bytes[0]<<24|(uint32_t)bytes[1]<<16|(uint32_t)bytes[2]<<8|bytes[3];
    }
    void write(uint32_t address,uint32_t value) {
        auto* bytes=map(address,4);
        const uint32_t before=(uint32_t)bytes[0]<<24|(uint32_t)bytes[1]<<16|(uint32_t)bytes[2]<<8|bytes[3];
        for(unsigned i=0;i<4;++i) bytes[i]=(uint8_t)(value>>((3-i)*8));
        if(runtime.observe_write) runtime.observe_write(address&0x00ffffffu,before,value);
    }
};

// ASM-SRC: CODE_2.asm:0x1DF4-0x1E16
// ASM-SRC: CODE_2.asm:0x20EC-0x210E
// ASL.W wraps before signed indexed addressing; ASR.W preserves the upper
// WORD of the incoming LONG. Address additions wrap as unsigned 32-bit values.
static uint32_t colour_blit_destination(ColourBlitMemory& memory,int32_t index,
                                       int32_t element,uint32_t table) {
    const int16_t displacement=(int16_t)(uint16_t)((uint32_t)index<<2);
    const uint32_t low=(uint16_t)element;
    const uint32_t shifted=((uint32_t)element&0xffff0000u)|(low>>1)|(low&0x8000u);
    return memory.read(table+(uint32_t)(int32_t)displacement)+shifted;
}

// PLATFORM-ADAPT: reject unresolved storage before the first original write.
// Preflight only maps ranges; it does not preload values, so source/destination
// aliasing and self-modifying rows still follow original MOVEM/read/write order.
static void colour_blit_preflight(ColourBlitMemory& memory,uint32_t source,
                                 uint32_t destination,uint32_t stride,unsigned rows,unsigned cells) {
    memory.map(source,rows*cells*8);
    for(unsigned row=0;row<rows;++row) {
        memory.map(destination,cells*4);destination+=stride;
    }
}

// ASM-SRC: CODE_2.asm:0x1DEC-0x20E4 -- all 32 original unrolled blocks.
static void colour_blit_33(const ColourBlitRuntime& rt,int32_t stride,int32_t index,
                           int32_t element,uint32_t table,uint32_t source) {
    ColourBlitMemory memory(rt);
    uint32_t destination=colour_blit_destination(memory,index,element,table);
    colour_blit_preflight(memory,source,destination,(uint32_t)stride,32,4);
    const uint32_t correction=(uint32_t)stride-12;
    for(unsigned row=0;row<32;++row) {
        uint32_t d[8];for(unsigned i=0;i<8;++i) {d[i]=memory.read(source);source+=4;}
        for(unsigned cell=0;cell<4;++cell) {
            memory.write(destination,memory.read(destination)&d[cell]);
            memory.write(destination,memory.read(destination)+d[cell+4]);
            if(cell!=3) destination+=4;
        }
        destination+=correction;
    }
}

// ASM-SRC: CODE_2.asm:0x20E4-0x2644 -- all 44 original unrolled blocks.
static void colour_blit_34(const ColourBlitRuntime& rt,int32_t stride,int32_t index,
                           int32_t element,uint32_t table,uint32_t source) {
    ColourBlitMemory memory(rt);
    uint32_t destination=colour_blit_destination(memory,index,element,table);
    colour_blit_preflight(memory,source,destination,(uint32_t)stride,44,5);
    const uint32_t correction=(uint32_t)stride-16;
    for(unsigned row=0;row<44;++row) {
        uint32_t d[10];for(unsigned i=0;i<10;++i) {d[i]=memory.read(source);source+=4;}
        for(unsigned cell=0;cell<3;++cell) {
            memory.write(destination,memory.read(destination)&d[cell]);
            memory.write(destination,memory.read(destination)+d[cell+5]);destination+=4;
        }
        memory.write(destination,memory.read(destination)&d[3]);
        d[8]+=memory.read(destination);memory.write(destination,d[8]);destination+=4;
        d[4]&=memory.read(destination);d[4]+=d[9];memory.write(destination,d[4]);
        destination+=correction;
    }
}
}
