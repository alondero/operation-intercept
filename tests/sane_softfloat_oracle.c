/* Independent numeric oracle for the declared startup SANE trap effects.
 * Uses Musashi's vendored SoftFloat, not Macintosh ROM/SANE code. Native
 * arithmetic uses integer operations and never calls this test-only adapter. */
#include "vendor/musashi/m68kcpu.h"

static unsigned long long sane_read(const unsigned char* p,unsigned n) {
    unsigned long long x=0;while(n--) x=x<<8|*p++;return x;
}
static void sane_write(unsigned char* p,unsigned long long x,unsigned n) {
    unsigned i;for(i=0;i<n;++i) p[i]=(unsigned char)(x>>((n-i-1)*8));
}
static int sane_normal_or_zero(const floatx80* x) {
    return !(((x->high&0x7fff)==0 && x->low) || (x->high&0x7fff)==0x7fff ||
             ((x->high&0x7fff)!=0 && !(x->low>>63)));
}
static int sane_extended(const unsigned char* p,floatx80* x) {
    x->high=(bits16)sane_read(p,2);x->low=sane_read(p+2,8);
    return sane_normal_or_zero(x);
}
int startup_sane_ieee(unsigned short selector,const unsigned char* src,unsigned src_size,
                      unsigned char* dst,unsigned dst_size,unsigned short* env) {
    floatx80 x={0,0};int32 integer=0;int valid=1;unsigned short updated;
    const unsigned expected_src=selector==0x200e || selector==0x2006 || selector==0x2000 ? 2:
        selector==0x1004 || selector==0x1006 ? 4:selector==0x0016 ? 0:selector==0x2010 ? 10:99;
    const int8 saved_round=float_rounding_mode,saved_flags=float_exception_flags;
    const int8 saved_precision=floatx80_rounding_precision;
    if((*env&~0x7f00) || src_size!=expected_src || dst_size!=(selector==0x2010 ? 2:10)) return 0;
    if(selector==0x2010) {if(!sane_extended(src,&x)) return 0;}
    else if(selector!=0x200e) {if(!sane_extended(dst,&x)) return 0;}
    if(selector==0x1004) {
        const bits32 single=(bits32)sane_read(src,4);
        if(!(single&0x7f800000) || (single&0x7f800000)==0x7f800000 || (single&0x7fffff)) return 0;
    }
    if(selector==0x2006 && !sane_read(src,2)) return 0;
    if(selector==0x1006) {
        const bits32 single=(bits32)sane_read(src,4);
        if(!(single&0x7f800000) || (single&0x7f800000)==0x7f800000) return 0;
    }
    float_rounding_mode=(*env&0x6000)==0 ? float_round_nearest_even:
        (*env&0x6000)==0x2000 ? float_round_up:(*env&0x6000)==0x4000 ? float_round_down:float_round_to_zero;
    floatx80_rounding_precision=80;float_exception_flags=0;
    switch(selector) {
    case 0x200e:x=int32_to_floatx80((short)sane_read(src,2));break;
    case 0x1004:x=floatx80_mul(x,float32_to_floatx80((bits32)sane_read(src,4)));break;
    case 0x2006:x=floatx80_div(x,int32_to_floatx80((short)sane_read(src,2)));break;
    case 0x1006:x=floatx80_div(x,float32_to_floatx80((bits32)sane_read(src,4)));break;
    case 0x2000:x=floatx80_add(x,int32_to_floatx80((short)sane_read(src,2)));break;
    case 0x0016:float_rounding_mode=float_round_to_zero;x=floatx80_round_to_int(x);break;
    case 0x2010:integer=floatx80_to_int32(x);valid=integer>=-32768 && integer<=32767;break;
    default:valid=0;break;
    }
    if(float_exception_flags&~float_flag_inexact) valid=0;
    /* Exact subnormal results need not raise an underflow exception. The
     * declared normal-only boundary must still reject them before commit. */
    if(selector!=0x2010 && !sane_normal_or_zero(&x)) valid=0;
    updated=*env|((float_exception_flags&float_flag_inexact) ? 0x1000:0);
    float_rounding_mode=saved_round;float_exception_flags=saved_flags;
    floatx80_rounding_precision=saved_precision;
    if(!valid) return 0;
    if(selector==0x2010) sane_write(dst,(unsigned short)integer,2);
    else {sane_write(dst,x.high,2);sane_write(dst+2,x.low,8);}
    *env=updated;return 1;
}
