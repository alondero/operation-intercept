#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

// Owned bytes addressed by Macintosh tokens. No host pointer enters A5.
// Allocation policy is explicit host policy, not an emulated Memory Manager.
class MacOwnedArena {
    struct Block { uint32_t offset, size; };
    uint32_t base_, cursor_=0;
    std::vector<uint8_t> bytes_;
    std::vector<Block> blocks_;
public:
    MacOwnedArena(const MacOwnedArena&)=delete;
    MacOwnedArena& operator=(const MacOwnedArena&)=delete;
    MacOwnedArena(uint32_t base, uint32_t capacity, uint8_t initial_fill=0)
        : base_(base) {
        // This port targets the original 24-bit Macintosh address space.
        if(!base || base>=0x1000000u || capacity>0x1000000u-base)
            throw std::invalid_argument("Invalid Macintosh arena range");
        bytes_.assign(capacity,initial_fill);
    }
    uint32_t allocate(uint32_t size, bool clear) {
        // Zero-byte allocations are unsupported by this ownership policy.
        // Callers must not infer original NewPtr(0) semantics from it.
        if(!size) return 0;
        const uint32_t aligned=(cursor_+3u)&~3u;
        if(aligned>bytes_.size() || size>bytes_.size()-aligned) return 0;
        blocks_.push_back({aligned,size});
        if(clear) std::fill_n(bytes_.data()+aligned,size,0);
        cursor_=aligned+size;
        return base_+aligned;
    }
    uint8_t* map(uint32_t address, uint32_t size) {
        if(address<base_ || !size) return nullptr;
        const uint32_t offset=address-base_;
        for(const auto& block:blocks_)
            if(offset>=block.offset && offset-block.offset<block.size &&
               size<=block.size-(offset-block.offset)) return bytes_.data()+offset;
        return nullptr;
    }
    // Revoke an exact allocation without reusing/compacting its address. The
    // bytes and cursor remain available for full heap evidence comparisons.
    bool retire(uint32_t address) {
        if(address<base_) return false;
        const auto found=std::find_if(blocks_.begin(),blocks_.end(),
            [&](const Block& block) {return block.offset==address-base_;});
        if(found==blocks_.end()) return false;
        blocks_.erase(found);
        return true;
    }
    uint32_t cursor() const { return cursor_; }
    const std::vector<uint8_t>& storage() const { return bytes_; }
};
