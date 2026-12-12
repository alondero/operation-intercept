#pragma once
#include "execution_profile.h"
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>

// PLATFORM-ADAPT: bounded MC68000 SANE startup arithmetic. Apple Numerics
// Manual (1988), chapters 19-22. Numeric operations only: no ROM trap, physical
// environment storage, halt handler, nonextended precision or special values.
// Authentic callers remain guarded until those runtime contracts are proved.
class MacSaneStartupMath {
    struct Extended {bool negative; int exponent; uint64_t significand;};
    static uint64_t read(std::span<const uint8_t> bytes) {
        uint64_t value=0;for(auto byte:bytes) value=value<<8|byte;return value;
    }
    static void write(uint8_t* bytes,uint64_t value,unsigned width) {
        for(unsigned i=0;i<width;++i) bytes[i]=(uint8_t)(value>>((width-i-1)*8));
    }
    static Extended decode(std::span<const uint8_t> bytes) {
        const uint16_t high=(uint16_t)read(bytes.first(2));
        Extended x{bool(high&0x8000),high&0x7fff,read(bytes.subspan(2,8))};
        if((x.exponent==0 && x.significand!=0) || x.exponent==0x7fff ||
           (x.exponent!=0 && !(x.significand>>63)))
            throw std::runtime_error("SANE special/unnormal extended operand unresolved");
        return x;
    }
    static void normal_range(const Extended& x) {
        if(x.exponent<=0 || x.exponent>=0x7fff)
            throw std::runtime_error("SANE underflow/overflow effects unresolved");
    }
    static bool increment(bool negative,uint64_t integer,unsigned __int128 remainder,
                          unsigned __int128 denominator,uint16_t environment) {
        if(!remainder) return false;
        switch(environment&0x6000) {
        case 0:return remainder*2>denominator || (remainder*2==denominator && (integer&1));
        case 0x2000:return !negative;
        case 0x4000:return negative;
        default:return false;
        }
    }
public:
    struct Result {std::array<uint8_t,10> bytes{};unsigned width;uint16_t environment;};
    // Pure numeric kernel for the proved normal/finite subset. Keeping this
    // separate from the diagnostic wrapper lets the lifted host bind the same
    // arithmetic to its own persistent arithmetic-package environment without
    // claiming the unproved physical Macintosh low-memory/ROM environment.
    static Result calculate_numeric(uint16_t selector,std::span<const uint8_t> source,
                                    std::span<const uint8_t> destination,uint16_t environment) {
        if(environment&~0x7f00)
            throw std::runtime_error("SANE precision/halt/reserved environment unresolved");
        const unsigned source_width=selector==0x200e || selector==0x2006 || selector==0x2000 ? 2:
            selector==0x1004 || selector==0x1006 ? 4:selector==0x0016 ? 0:selector==0x2010 ? 10:99;
        const unsigned output_width=selector==0x2010 ? 2:10;
        if(source_width==99 || source.size()!=source_width || destination.size()!=output_width)
            throw std::runtime_error("Unsupported SANE startup selector/operand width");
        Result result{{},output_width,environment};
        Extended x{};
        if(selector==0x200e) {
            const int value=(int16_t)read(source);
            const uint32_t magnitude=value<0 ? (uint32_t)-value:(uint32_t)value;
            x.negative=value<0;
            if(magnitude) {const int bit=31-std::countl_zero(magnitude);
                x.exponent=16383+bit;x.significand=(uint64_t)magnitude<<(63-bit);}
        } else if(selector==0x2010) {
            x=decode(source);uint64_t integer=0;bool fractional=false;
            if(x.significand) {
                const int exponent=x.exponent-16383;
                if(exponent>=16) throw std::runtime_error("SANE WORD conversion overflow unresolved");
                if(exponent>=0) {
                    const unsigned shift=63-exponent;
                    integer=x.significand>>shift;
                    const uint64_t remainder=x.significand&((uint64_t{1}<<shift)-1);
                    fractional=remainder!=0;
                    integer+=increment(x.negative,integer,remainder,(uint64_t{1}<<shift),environment);
                } else {
                    fractional=true;
                    // Values below 1/2 cannot tie; retain directed rounding.
                    const uint64_t remainder=exponent==-1 ? x.significand:1;
                    const unsigned __int128 denominator=exponent==-1 ?
                        (static_cast<unsigned __int128>(1)<<64):4;
                    integer=increment(x.negative,0,remainder,denominator,environment);
                }
            }
            if(integer>(x.negative ? 32768u:32767u))
                throw std::runtime_error("SANE WORD conversion overflow unresolved");
            if(fractional) result.environment|=0x1000;
            write(result.bytes.data(),(uint16_t)(x.negative ? -(int)integer:(int)integer),2);
            return result;
        } else {
            x=decode(destination);
            if(selector==0x1004) {
                const uint32_t single=(uint32_t)read(source);
                const int exponent=(single>>23)&255;
                if(!exponent || exponent==255 || (single&0x7fffff))
                    throw std::runtime_error("SANE startup multiply supports normal powers of two only");
                x.negative^=bool(single>>31);
                if(x.significand) {x.exponent+=exponent-127;normal_range(x);}
            } else if(selector==0x2006 || selector==0x1006) {
                // FDIVI divides by the signed word operand. FDIVS divides by a
                // single operand inside the declared domain of exactly
                // integer-valued nonzero singles (covers the resource-fork
                // constants 2.0 and 3.0); other singles are outside the
                // proved contract.
                int32_t divisor=0;
                if(selector==0x2006) {
                    divisor=(int16_t)read(source);
                } else {
                    const uint32_t single=(uint32_t)read(source);
                    const int se=(single>>23)&255;
                    const uint32_t sm=single&0x7fffff;
                    if(!se || se==255)
                        throw std::runtime_error("SANE single divisor special operand unresolved");
                    const uint32_t sig24=0x800000u|sm;
                    const int binshift=se-150;  // value = sig24 x 2^binshift
                    uint32_t magnitude=0;
                    if(binshift>=0) {
                        if(binshift>7) throw std::runtime_error("SANE single divisor magnitude unresolved");
                        magnitude=sig24<<binshift;
                    } else {
                        const int drop=-binshift;
                        if(drop>=24 || (sig24&((1u<<drop)-1)))
                            throw std::runtime_error("SANE noninteger single divisor outside declared domain");
                        magnitude=sig24>>drop;
                    }
                    if(!magnitude) throw std::runtime_error("SANE divide-by-zero/halt behavior unresolved");
                    divisor=(single&0x80000000u)?-(int32_t)magnitude:(int32_t)magnitude;
                }
                if(!divisor) throw std::runtime_error("SANE divide-by-zero/halt behavior unresolved");
                x.negative^=divisor<0;
                if(x.significand) {
                    const uint32_t magnitude=divisor<0 ? -divisor:divisor;
                    const int bit=31-std::countl_zero(magnitude);
                    unsigned __int128 numerator=static_cast<unsigned __int128>(x.significand)<<bit;
                    unsigned __int128 quotient=numerator/magnitude;
                    x.exponent-=bit;
                    if(quotient<(static_cast<unsigned __int128>(1)<<63)) {
                        numerator<<=1;--x.exponent;quotient=numerator/magnitude;
                    }
                    const uint32_t remainder=(uint32_t)(numerator%magnitude);
                    quotient+=increment(x.negative,(uint64_t)quotient,remainder,magnitude,environment);
                    if(quotient==(static_cast<unsigned __int128>(1)<<64)) {quotient>>=1;++x.exponent;}
                    normal_range(x);x.significand=(uint64_t)quotient;
                    if(remainder) result.environment|=0x1000;
                }
            } else if(selector==0x2000) {
                // FADDI: exact signed-word addition into the extended accumulator,
                // correctly rounded per the environment. Alignment uses 128-bit
                // significands with a sticky bit for fully shifted-out operand bits.
                const int n=(int16_t)read(source);
                if(n) {
                    const bool nneg=n<0;
                    const uint32_t nmag=nneg?(uint32_t)-n:(uint32_t)n;
                    const int nbit=31-std::countl_zero(nmag);
                    if(!x.significand) {
                        x.negative=nneg;x.exponent=16383+nbit;
                        x.significand=(uint64_t)nmag<<(63-nbit);
                    } else {
                        const bool xneg=x.negative;
                        const int e_x=x.exponent,e_n=16383+nbit;
                        const uint64_t s_x=x.significand,s_n=(uint64_t)nmag<<(63-nbit);
                        const bool x_larger=(e_x>e_n)||(e_x==e_n&&s_x>=s_n);
                        const int eh=x_larger?e_x:e_n, el=x_larger?e_n:e_x;
                        const uint64_t sh=x_larger?s_x:s_n, sl=x_larger?s_n:s_x;
                        const bool nh=x_larger?xneg:nneg, nl=x_larger?nneg:xneg;
                        const int shift=eh-el;
                        unsigned __int128 hi=(unsigned __int128)sh<<64;
                        unsigned __int128 lo=0;bool sticky=false;
                        if(shift==0) lo=(unsigned __int128)sl<<64;
                        else if(shift<128) {
                            const unsigned __int128 wide=(unsigned __int128)sl<<64;
                            lo=wide>>shift;
                            const unsigned __int128 mask=((unsigned __int128)1<<shift)-1;
                            sticky=(wide&mask)!=0;
                        } else sticky=true;
                        unsigned __int128 acc;bool rneg=nh;int rexp=eh;
                        bool exact_zero=false;
                        if(nh==nl) {
                            acc=hi+lo;
                            if(acc<hi) {
                                if(acc&1) sticky=true;
                                acc=(acc>>1)|((unsigned __int128)1<<127);
                                ++rexp;
                            }
                        } else {
                            if(sticky) lo|=1;  // sticky borrow representation
                            if(hi==lo&&!sticky) exact_zero=true;
                            else acc=hi-lo;
                        }
                        if(exact_zero) {
                            // Exact cancellation: sign is negative only when rounding downward.
                            x.negative=(environment&0x6000)==0x4000;
                            x.exponent=0;x.significand=0;
                        } else {
                            if(acc==0) throw std::runtime_error("SANE add cancellation sticky unresolved");
                            // Normalize: top bit to position 127.
                            int lz=0;
                            if((uint64_t)(acc>>64)) lz=std::countl_zero((uint64_t)(acc>>64));
                            else lz=64+std::countl_zero((uint64_t)acc);
                            const int drop=lz;  // bits of leading zero above bit 127
                            if(drop) {acc<<=drop;rexp-=drop;}
                            if(rexp<=0||rexp>=0x7fff)
                                throw std::runtime_error("SANE add exponent range unresolved");
                            const uint64_t sig64=(uint64_t)(acc>>64);
                            unsigned __int128 remainder=(unsigned __int128)(uint64_t)acc;
                            if(sticky && !remainder) remainder=1;
                            uint64_t out=sig64+increment(rneg,sig64,remainder,(unsigned __int128)1<<64,environment);
                            if(remainder) result.environment|=0x1000;
                            if(out<sig64) {out=(out>>1)|(1ull<<63);++rexp;
                                if(rexp>=0x7fff) throw std::runtime_error("SANE add rounding overflow unresolved");}
                            x.negative=rneg;x.exponent=rexp;x.significand=out;
                        }
                    }
                }
            } else if(x.significand) { // FTRUNC: toward zero, regardless of direction.
                const int exponent=x.exponent-16383;
                if(exponent<0) {x.exponent=0;x.significand=0;result.environment|=0x1000;}
                else if(exponent<63) {
                    const uint64_t mask=(uint64_t{1}<<(63-exponent))-1;
                    if(x.significand&mask) result.environment|=0x1000;
                    x.significand&=~mask;
                }
            }
        }
        write(result.bytes.data(),(x.negative ? 0x8000:0)|x.exponent,2);
        write(result.bytes.data()+2,x.significand,8);return result;
    }
    static Result calculate(uint16_t selector,std::span<const uint8_t> source,
                            std::span<const uint8_t> destination,uint16_t environment) {
        require_diagnostic_path("bounded SANE startup arithmetic (live trap environment unresolved)");
        return calculate_numeric(selector,source,destination,environment);
    }
};
