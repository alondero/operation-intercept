// func_seg5_0x5820: 'HIGH' resource bank loader. Uses the shared narrow
// resource-manager contract, composes the real oracle NewHandle/BlockMove
// behavior, compares complete memory and ordered host events, and covers both
// resource-present branches.
//
// Domain limit: the 250-byte source range A5-$b2..A5+$47 crosses into the
// positive-A5 jump-table bytes. A5World currently models only the below-A5
// application globals, so this drive explicitly zeroes and later restores
// A5+$00..A5+$47 on the oracle. That makes the positive-A5 bytes a controlled
// zero domain rather than evidence about the original jump-table contents.
static int drive_seg5_0_5820(){
    int create_hits = 0, existing_hits = 0;

    auto trial=[&](uint32_t sequence, uint32_t get_result, uint16_t reference,
                   bool verbose)->int{
        std::vector<uint8_t> scratch_in((size_t)SCRATCH_BYTES);
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            scratch_in[i] = (uint8_t)(0x2du + sequence * 7u + i * 3u);
        }
        uint8_t a5_in[A5_SIZE];
        for(int k = 0; k < A5_SIZE; k++){
            a5_in[k] = (uint8_t)(0x53u + sequence * 11u + k * 5u);
        }
        be_seed32(a5_in, -0x1586, 0xDEADBEEFu);
        be_seed16(a5_in, -0x13bc, reference);

        const ResourceRuntime* prior_runtime = g_resource_runtime;
        const bool prior_model = g_resource57ba_model;
        const uint32_t prior_get = g_resource57ba_get_result;
        g_resource_runtime = &kResourceRuntime;
        g_resource57ba_model = true;
        g_resource57ba_get_result = get_result;
        g_cpp_resource_events.clear();
        g_oracle_resource_events.clear();

        uint8_t positive_saved[0x48];
        for(uint32_t i = 0; i < 0x48u; i++) positive_saved[i] = rb(A5_BASE + i);
        auto restore_positive = [&](){
            for(uint32_t i = 0; i < 0x48u; i++) wb(A5_BASE + i, positive_saved[i]);
        };

        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            wb(SCRATCH_GMEM_BASE + i, scratch_in[i]);
        }
        for(int k = 0; k < A5_SIZE; k++) wb(A5_BASE - A5_SIZE + k, a5_in[k]);
        for(uint32_t i = 0; i < 0x48u; i++) wb(A5_BASE + i, 0);
        g_jt046_next_alloc = 0xC000u;

        m68k_write_memory_32(STACK_TOP, SENTINEL);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5, A5_BASE);
        m68k_set_reg(M68K_REG_SP, STACK_TOP);
        m68k_set_reg(M68K_REG_PC, CODE_BASE_5 + 0x5820);

        bool returned = false;
        for(int i = 0; i < 10000; i++){
            m68k_execute(1);
            if((uint32_t)m68k_get_reg(NULL, M68K_REG_PC) == SENTINEL){
                returned = true;
                break;
            }
        }
        if(!returned){
            fprintf(stderr, "  drive_seg5_0_5820 oracle runaway (sequence=%u) pc=0x%X sp=0x%X\n",
                    sequence,
                    m68k_get_reg(NULL, M68K_REG_PC),
                    m68k_get_reg(NULL, M68K_REG_SP));
            restore_positive();
            g_resource_runtime = prior_runtime;
            g_resource57ba_model = prior_model;
            g_resource57ba_get_result = prior_get;
            return -1;
        }
        if(get_result) existing_hits++; else create_hits++;

        uint8_t a5_out[A5_SIZE];
        std::vector<uint8_t> scratch_out((size_t)SCRATCH_BYTES);
        for(int k = 0; k < A5_SIZE; k++) a5_out[k] = rb(A5_BASE - A5_SIZE + k);
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            scratch_out[i] = rb(SCRATCH_GMEM_BASE + i);
        }
        const uint32_t oracle_sp = (uint32_t)m68k_get_reg(NULL, M68K_REG_SP);
        restore_positive();

        reset_cpp();
        for(int k = 0; k < A5_SIZE; k++) g_a5.write8(-A5_SIZE + k, a5_in[k]);
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++) g_scratch[i] = scratch_in[i];

        bool native_threw = false;
        try {
            func_seg5_0x5820();
        } catch (...) {
            native_threw = true;
        }

        int a5_diffs = 0, first_a5 = -1;
        for(int k = 0; k < A5_SIZE; k++){
            if(a5_out[k] != g_a5.read8(-A5_SIZE + k)){
                if(first_a5 < 0) first_a5 = k;
                a5_diffs++;
            }
        }
        int scratch_diffs = 0, first_scratch = -1;
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            if(scratch_out[i] != g_scratch[i]){
                if(first_scratch < 0) first_scratch = (int)i;
                scratch_diffs++;
            }
        }
        const bool stack_match = oracle_sp == STACK_TOP + 4;
        const bool events_match = g_oracle_resource_events == g_cpp_resource_events;
        const int diffs = (a5_diffs ? 1 : 0) + (scratch_diffs ? 1 : 0) +
                          (stack_match ? 0 : 1) + (events_match ? 0 : 1) +
                          (native_threw ? 1 : 0);
        if(verbose && diffs){
            printf("  DIFF 5820 seq=%u get=%08X ref=%04X a5=%d firstA5=%X scratch=%d firstScratch=%X stack=%d events=%zu/%zu threw=%d\n",
                   sequence, get_result, reference, a5_diffs,
                   first_a5 < 0 ? 0 : first_a5 - A5_SIZE,
                   scratch_diffs, first_scratch < 0 ? 0u : (uint32_t)first_scratch,
                   stack_match, g_oracle_resource_events.size(),
                   g_cpp_resource_events.size(), native_threw);
            if(!events_match && !g_oracle_resource_events.empty() && !g_cpp_resource_events.empty()){
                const size_t n = std::min(g_oracle_resource_events.size(), g_cpp_resource_events.size());
                for(size_t i = 0; i < n; i++){
                    if(g_oracle_resource_events[i] != g_cpp_resource_events[i]){
                        printf("    first event mismatch at %zu: oracle-kind=%c cpp-kind=%c oracle-args=%zu cpp-args=%zu\n",
                               i, g_oracle_resource_events[i].kind, g_cpp_resource_events[i].kind,
                               g_oracle_resource_events[i].values.size(), g_cpp_resource_events[i].values.size());
                        break;
                    }
                }
            }
        }

        g_resource_runtime = prior_runtime;
        g_resource57ba_model = prior_model;
        g_resource57ba_get_result = prior_get;
        return diffs;
    };

    printf("=== Fixed scenarios: func_seg5_0x5820 (CODE_5 0x5820) ===\n");
    int fixed = 0;
    fixed += trial(1, 0x00000000u, 0x0000u, true);
    fixed += trial(2, 0x00000000u, 0x8001u, true);
    fixed += trial(3, 0x00000001u, 0x1234u, true);
    fixed += trial(4, 0x80000000u, 0xFFFFu, true);
    printf("=== %d fixed-scenario divergence unit(s) ===\n\n", fixed);

    uint32_t lrng = 0x58205820u;
    auto R = [&lrng](uint32_t m){
        lrng = lrng * 1664525u + 1013904223u;
        return (lrng >> 16) % m;
    };
    int trials = 2000, fail = 0, runaway = 0;
    for(int t = 0; t < trials; t++){
        const bool existing = R(5) == 0;
        uint32_t get_result = 0;
        if(existing) get_result = ((R(0x10000) << 16) | R(0x10000) | 1u);
        const uint16_t reference = (uint16_t)R(0x10000);
        const int result = trial((uint32_t)t + 7, get_result, reference, fail < 3);
        if(result < 0) runaway++;
        else if(result > 0) fail++;
    }
    printf("=== func_seg5_0x5820 fuzz: %d trials, %d with divergences, %d runaway ===\n",
           trials, fail, runaway);
    printf("=== func_seg5_0x5820 branches: create=%d existing=%d ===\n\n",
           create_hits, existing_hits);
    return (fixed > 0 || fail > 0 || runaway > 0 || create_hits == 0 || existing_hits == 0) ? 1 : 0;
}
