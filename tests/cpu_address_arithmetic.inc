// Primary ISA conformance, separate from all unchanged game CODE resources.
// Motorola M68000PRM, ADDA section 4-7: only WORD source is sign-extended.
// A former local patch narrowed LONG register operands and invalidated high-bit
// differential evidence. This drive must precede comparisons using that core.
static int drive_cpu_address_arithmetic() {
    const uint32_t code=0xe40000;
    const uint16_t opcodes[]={0xd0c1,0xd0c9,0xd1c1,0xd1c9}; // ADDA.W/L D1/A1,A0
    const uint32_t sources[]={0,0x00018000,0xffff0004,0x80000001,0x7ffffffc,0xfffffff0,0x12348001,0xff008000};
    const uint32_t destinations[]={0,0x00c30000,0x7fffffff,0xffffffff};
    int failures=0,cases=0;
    for(unsigned mode=0;mode<4;++mode) for(uint32_t source:sources) for(uint32_t destination:destinations)
        for(uint16_t sr:{(uint16_t)0x201f,(uint16_t)0x2700}) {
            m68k_write_memory_16(code,opcodes[mode]);m68k_write_memory_16(code+2,0x4e71);
            m68k_pulse_reset();m68k_set_reg(M68K_REG_SR,sr);m68k_set_reg(M68K_REG_PC,code);
            m68k_set_reg(M68K_REG_SP,STACK_TOP);m68k_set_reg(M68K_REG_A0,destination);
            m68k_set_reg(M68K_REG_D1,source);m68k_set_reg(M68K_REG_A1,source);
            // Reset consumes an execution call before the first instruction.
            for(int step=0;step<4 && m68k_get_reg(nullptr,M68K_REG_PC)==code;++step) m68k_execute(1);
            const uint32_t operand=mode<2 ? (uint32_t)(int32_t)(int16_t)source:source;
            const bool passed=m68k_get_reg(nullptr,M68K_REG_A0)==destination+operand &&
                m68k_get_reg(nullptr,M68K_REG_PC)==code+2 && m68k_get_reg(nullptr,M68K_REG_SR)==sr &&
                m68k_get_reg(nullptr,M68K_REG_D1)==source && m68k_get_reg(nullptr,M68K_REG_A1)==source &&
                m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP;
            ++cases;if(!passed) {++failures;if(failures<5) {
                const m68k_register_t regs[]={M68K_REG_A0,M68K_REG_PC,M68K_REG_SR,M68K_REG_D1,M68K_REG_A1,M68K_REG_SP};
                const uint32_t expected[]={destination+operand,code+2,sr,source,source,STACK_TOP};
                const char* names[]={"A0","PC","SR","D1","A1","SP"};
                for(unsigned i=0;i<6;++i) if(m68k_get_reg(nullptr,regs[i])!=expected[i]) {
                    printf("DIFF CPU ADDA case=%d first=register.%s actual=%08X expected=%08X\n",cases,names[i],m68k_get_reg(nullptr,regs[i]),expected[i]);break;
                }
            }}
        }
    printf("68000 ADDA conformance: %d cases, %d failures\n",cases,failures);
    return failures;
}
