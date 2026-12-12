// Execute unchanged original basic blocks, stopping before the next block.
static int drive_startup_tables_contract() {
    install_a5_jumptable_thunks();
    int cases=0, failures=0;
    int row_failures=0,column_failures=0,end_failures=0,offset_failures=0;
    uint32_t seed=0x27942816u;
    auto next=[&]() { seed=seed*1664525u+1013904223u; return seed; };
    auto trial=[&](uint16_t rows,uint16_t columns,uint32_t pitch1,uint32_t pitch2,
                   uint32_t base1,uint32_t base2,bool initial) {
        reset_cpp();
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*13+cases);
        for(int i=0;i<SCRATCH_BYTES;i++) {
            g_scratch[i]=(uint8_t)(i*31+cases);
            wb(SCRATCH_GMEM_BASE+i,g_scratch[i]);
        }
        const uint32_t first=SCRATCH_GMEM_BASE+0x1000;
        const uint32_t second=SCRATCH_GMEM_BASE+0x4000;
        g_a5.write16(-0x2e06,rows);g_a5.write16(-0x2dfe,columns);
        g_a5.write32(-0x13e2,pitch1);g_a5.write32(-0x13de,pitch2);
        g_a5.write32(-0x1380,base1);g_a5.write32(-0x137c,base2);
        g_a5.write32(-0x135e,first);g_a5.write32(-0x1362,second);
        for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,g_a5.raw[i]);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
        m68k_set_reg(M68K_REG_D6,0x27942816u);
        const uint32_t initial_secondary_base=base2^0x35a7f102u;
        const uint32_t a3=SCRATCH_GMEM_BASE+0x9000;
        m68k_write_memory_32(a3,initial_secondary_base);g_a5.write32_abs(a3,initial_secondary_base);
        m68k_set_reg(M68K_REG_A3,a3);
        m68k_set_reg(M68K_REG_PC,CODE_BASE_5+(initial ? 0x26be : 0x2794));
        g_replay_strict_traps=true;g_replay_unmodeled_traps=0;
        bool reached=false;
        for(int step=0;step<500000;step++) {
            if(m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE_5+0x2816) {reached=true;break;}
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP;
        const bool preserved=m68k_get_reg(nullptr,M68K_REG_D6)==(initial ? initial_secondary_base : 0x27942816u);
        func_seg5_startup_address_tables(initial,initial_secondary_base);
        int a5_first=-1,heap_first=-1;
        for(int i=0;i<A5_SIZE;i++) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) {a5_first=i;break;}
        for(int i=0;i<SCRATCH_BYTES;i++) if(rb(SCRATCH_GMEM_BASE+i)!=g_scratch[i]) {heap_first=i;break;}
        bool row_same=true,column_same=true;
        for(uint32_t i=0;i<=rows;i++)
            row_same=row_same && m68k_read_memory_32(first+i*4)==g_a5.read32_abs(first+i*4);
        for(uint32_t i=0;i<=columns;i++)
            column_same=column_same && m68k_read_memory_32(second+i*4)==g_a5.read32_abs(second+i*4);
        row_failures+=!row_same;column_failures+=!column_same;
        end_failures+=m68k_read_memory_32(A5_BASE-0x13d6)!=g_a5.read32(-0x13d6);
        offset_failures+=m68k_read_memory_32(A5_BASE-0x13d2)!=g_a5.read32(-0x13d2);
        // Independent mathematical checkpoints include index zero and the
        // inclusive terminal entry. Rows below 27 exercise negative offsets.
        bool gold=true;
        for(uint32_t index:{0u,(uint32_t)rows})
            gold=gold && g_a5.read32_abs(first+index*4)==base1+index*pitch1;
        for(uint32_t index:{0u,(uint32_t)columns})
            gold=gold && g_a5.read32_abs(second+index*4)==(initial ? initial_secondary_base:base2)+index*pitch2;
        gold=gold && g_a5.read32(-0x13d6)==base1+(uint32_t)rows*pitch1 &&
                    g_a5.read32(-0x13d2)==base1+((uint32_t)rows-27u)*pitch1;
        if(!reached || !balanced || !preserved || g_replay_unmodeled_traps ||
           a5_first>=0 || heap_first>=0 || !gold) {
            if(failures<5) printf("DIFF startup tables case=%d A5=%d heap=%d reached=%d stack=%d D6=%d gold=%d\n",
                cases,a5_first<0 ? 0:a5_first-A5_SIZE,heap_first,reached,balanced,preserved,gold);
            failures++;
        }
        cases++;
    };
    const uint16_t limits[]={0,1,26,27,28,480,640,1999};
    const uint32_t pitches[]={0,1,40,320,0x7fffffffu,0x80000000u,0xffffffffu};
    for(bool initial:{false,true}) for(uint16_t rows:limits) for(uint32_t pitch:pitches)
        trial(rows,limits[(cases/7+3)%8],pitch,pitches[(cases+2)%7],0xfffffff0u,0x80000001u,initial);
    for(bool initial:{false,true}) for(int i=0;i<256;i++) {
        const uint16_t rows=(next()>>16)%641,columns=(next()>>16)%641;
        const uint32_t pitch1=next(),pitch2=next(),base1=next(),base2=next();
        trial(rows,columns,pitch1,pitch2,base1,base2,initial);
    }
    g_replay_strict_traps=false;g_replay_unmodeled_traps=0;
    printf("Startup address tables contract: %d cases, %d failures; natural startup unverified\n",cases,failures);
    printf("Startup output failures: row-table=%d column-table=%d row-end=%d row-minus-27=%d\n",
        row_failures,column_failures,end_failures,offset_failures);
    return failures;
}
