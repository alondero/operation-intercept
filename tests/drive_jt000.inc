#include "boot_resources.inc"

// func_jt000 / CODE_1 0x0008: the startup bootstrap. The oracle executes the
// complete original routine: lowmem clear, ZERO/DATA expansion copy loop,
// DREL relocation, the conditional vector subroutine (its PC-relative
// literal at CODE_1+0x04 is zero, so it never transfers), the entry-76
// application transfer (literal at CODE_1+0x00 = 0x282), the $6c(a5) final
// vector, and ExitToShell. Any execution inside the positive-A5 jump-table
// region is recorded as a 'J' event carrying its offset, so a transfer the
// native side does not make (or makes to a different entry) is a divergence;
// every byte of the expansion, relocation arithmetic, resource event
// ordering, and lowmem state is compared exactly.
//
// Domain limits, recorded in the classification:
//  - Relocation entries are fuzzed only into the below-A5 comparable region
//    (sign-extended word offsets in [0xCDF8, 0xFFFC]). Production DREL is
//    empty; positive-A5 relocation targets are outside the A5World model.
//  - The residual entry-transfer argument frame on the memory stack is not
//    byte-compared: the native side has no memory stack. The transition
//    ordering and offsets are the verified contract.
//  - GetHandleSize sizes with bit 15 set in the low word (asr.w yields a
//    negative count, so dbra runs ~0xC000+ times) would read relocation
//    entries far beyond the modelled scratch region; they are untested.
//  - GetHandleSize inputs stay small and even, matching production resource
//    sizes; the asr.w low-word arithmetic is exact there.
static const uint32_t JT000_ZERO_H  = SCRATCH_GMEM_BASE + 0x7000;
static const uint32_t JT000_ZERO_D  = SCRATCH_GMEM_BASE + 0x7010;
static const uint32_t JT000_DATA_H  = SCRATCH_GMEM_BASE + 0x7040;
static const uint32_t JT000_DATA_D  = SCRATCH_GMEM_BASE + 0x7050;
static const uint32_t JT000_DREL_H  = SCRATCH_GMEM_BASE + 0x7F00;
static const uint32_t JT000_DREL_D  = SCRATCH_GMEM_BASE + 0x7F10;
static const uint32_t JT000_STUB76  = SCRATCH_GMEM_BASE + 0x7F80;
static const uint32_t JT000_STUB6C  = SCRATCH_GMEM_BASE + 0x7F84;

static uint32_t jt000_drel_size_hook_value = 0;
static uint32_t jt000_lookup(uint32_t type, uint16_t resource_id) {
    if(resource_id != 0) return 0;
    if(type == 0x5A45524Fu) return JT000_ZERO_H;
    if(type == 0x44415441u) return JT000_DATA_H;
    if(type == 0x4452454Cu) return JT000_DREL_H;
    return 0;
}
static uint32_t jt000_handle_size(uint32_t handle) {
    if(handle == JT000_ZERO_H) return kBootZeroStreamSize;
    if(handle == JT000_DATA_H) return kBootDataStreamSize;
    if(handle == JT000_DREL_H) return jt000_drel_size_hook_value;
    return 0;
}

static int drive_jt000() {
    int cases_run = 0, divergences = 0;

    auto trial=[&](const std::vector<uint16_t>& reloc_entries, uint32_t dest_start,
                   uint32_t sequence, bool verbose)->int{
        const uint32_t drel_size = (uint32_t)reloc_entries.size() * 2u;
        jt000_drel_size_hook_value = drel_size;

        std::vector<uint8_t> scratch_in((size_t)SCRATCH_BYTES);
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            scratch_in[i] = (uint8_t)(0x2du + sequence * 7u + i * 3u);
        }
        uint8_t a5_in[A5_SIZE];
        for(int k = 0; k < A5_SIZE; k++){
            a5_in[k] = (uint8_t)(0x53u + sequence * 11u + k * 5u);
        }
        std::vector<uint8_t> lowmem_in((size_t)LOWMEM_BYTES);
        for(uint32_t i = 0; i < (uint32_t)LOWMEM_BYTES; i++){
            lowmem_in[i] = (uint8_t)(0x91u + sequence * 13u + i * 7u);
        }
        // The expansion destination long at lowmem $908. Production is the
        // exact start of the below-A5 world.
        lowmem_in[0x908] = (uint8_t)(dest_start >> 24);
        lowmem_in[0x909] = (uint8_t)(dest_start >> 16);
        lowmem_in[0x90a] = (uint8_t)(dest_start >>  8);
        lowmem_in[0x90b] = (uint8_t)(dest_start      );

        // Fixture overlay: handle/master-pointer/backing layout.
        auto overlay32 = [&](uint32_t addr, uint32_t value){
            const uint32_t off = addr - SCRATCH_GMEM_BASE;
            scratch_in[off + 0] = (uint8_t)(value >> 24);
            scratch_in[off + 1] = (uint8_t)(value >> 16);
            scratch_in[off + 2] = (uint8_t)(value >>  8);
            scratch_in[off + 3] = (uint8_t)(value      );
        };
        overlay32(JT000_ZERO_H, JT000_ZERO_D);
        overlay32(JT000_DATA_H, JT000_DATA_D);
        overlay32(JT000_DREL_H, JT000_DREL_D);
        for(uint32_t i = 0; i < kBootZeroStreamSize; i++)
            scratch_in[(JT000_ZERO_D - SCRATCH_GMEM_BASE) + i] = kBootZeroStream[i];
        for(uint32_t i = 0; i < kBootDataStreamSize; i++)
            scratch_in[(JT000_DATA_D - SCRATCH_GMEM_BASE) + i] = kBootDataStream[i];
        for(uint32_t i = 0; i < (uint32_t)reloc_entries.size(); i++){
            const uint32_t off = (JT000_DREL_D - SCRATCH_GMEM_BASE) + i * 2u;
            scratch_in[off + 0] = (uint8_t)(reloc_entries[i] >> 8);
            scratch_in[off + 1] = (uint8_t)(reloc_entries[i]     );
        }
        // Return stubs: a single rts each.
        scratch_in[(JT000_STUB76 - SCRATCH_GMEM_BASE) + 0] = 0x4e;
        scratch_in[(JT000_STUB76 - SCRATCH_GMEM_BASE) + 1] = 0x75;
        scratch_in[(JT000_STUB6C - SCRATCH_GMEM_BASE) + 0] = 0x4e;
        scratch_in[(JT000_STUB6C - SCRATCH_GMEM_BASE) + 1] = 0x75;

        const ResourceRuntime* prior_resource = g_resource_runtime;
        const BootRuntime* prior_boot = g_boot_runtime;
        const bool prior_model = g_resource57ba_model;
        const bool prior_startup = g_boot_model;
        uint32_t (*prior_lookup)(uint32_t, uint16_t) = g_resource_lookup_hook;
        uint32_t (*prior_size)(uint32_t) = g_handle_size_hook;
        g_resource_runtime = &kResourceRuntime;
        g_boot_runtime = &kBootRuntime;
        g_resource57ba_model = true;
        g_boot_model = true;
        g_resource_lookup_hook = jt000_lookup;
        g_handle_size_hook = jt000_handle_size;
        g_cpp_resource_events.clear();
        g_oracle_resource_events.clear();
        g_cpp_startup_events.clear();
        g_oracle_startup_events.clear();

        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            wb(SCRATCH_GMEM_BASE + i, scratch_in[i]);
        }
        for(int k = 0; k < A5_SIZE; k++) wb(A5_BASE - A5_SIZE + k, a5_in[k]);
        for(uint32_t i = 0; i < (uint32_t)LOWMEM_BYTES; i++) wb((uint32_t)i, lowmem_in[i]);
        // Boundary capture planting in the positive-A5 region: rts at the
        // entry-76 instruction slot a5+0x282; the long at a5+0x6c points at
        // the final-vector stub.
        wb(A5_BASE + 0x282, 0x4e); wb(A5_BASE + 0x283, 0x75);
        m68k_write_memory_32(A5_BASE + 0x6c, JT000_STUB6C);

        m68k_write_memory_32(STACK_TOP, SENTINEL);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5, A5_BASE);
        m68k_set_reg(M68K_REG_SP, STACK_TOP);
        m68k_set_reg(M68K_REG_PC, CODE_BASE_1 + 0x0008);

        bool terminated = false;
        for(int i = 0; i < 200000; i++){
            m68k_execute(1);
            const uint32_t pc = (uint32_t)m68k_get_reg(NULL, M68K_REG_PC);
            if(pc >= A5_BASE && pc < A5_BASE + 0x8000)
                g_oracle_startup_events.push_back(((uint32_t)'J' << 16) | (pc - A5_BASE));
            if(pc == JT000_STUB6C) g_oracle_startup_events.push_back('F');
            if(pc == SENTINEL){
                terminated = true;
                break;
            }
        }
        if(!terminated){
            fprintf(stderr, "  drive_jt000 oracle runaway (sequence=%u) pc=0x%X sp=0x%X\n",
                    sequence,
                    m68k_get_reg(NULL, M68K_REG_PC),
                    m68k_get_reg(NULL, M68K_REG_SP));
            g_resource_runtime = prior_resource;
            g_boot_runtime = prior_boot;
            g_resource57ba_model = prior_model;
            g_boot_model = prior_startup;
            g_resource_lookup_hook = prior_lookup;
            g_handle_size_hook = prior_size;
            return -1;
        }

        uint8_t a5_out[A5_SIZE];
        std::vector<uint8_t> scratch_out((size_t)SCRATCH_BYTES);
        std::vector<uint8_t> lowmem_out((size_t)LOWMEM_BYTES);
        for(int k = 0; k < A5_SIZE; k++) a5_out[k] = rb(A5_BASE - A5_SIZE + k);
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++){
            scratch_out[i] = rb(SCRATCH_GMEM_BASE + i);
        }
        for(uint32_t i = 0; i < (uint32_t)LOWMEM_BYTES; i++) lowmem_out[i] = rb((uint32_t)i);

        reset_cpp();
        for(int k = 0; k < A5_SIZE; k++) g_a5.write8(-A5_SIZE + k, a5_in[k]);
        for(uint32_t i = 0; i < (uint32_t)SCRATCH_BYTES; i++) g_scratch[i] = scratch_in[i];
        for(uint32_t i = 0; i < (uint32_t)LOWMEM_BYTES; i++) g_lowmem[i] = lowmem_in[i];
        jt000_drel_size_hook_value = drel_size;

        bool native_threw = false;
        try {
            func_jt000();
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
        int lowmem_diffs = 0, first_lowmem = -1;
        for(uint32_t i = 0; i < (uint32_t)LOWMEM_BYTES; i++){
            if(lowmem_out[i] != g_lowmem[i]){
                if(first_lowmem < 0) first_lowmem = (int)i;
                lowmem_diffs++;
            }
        }
        const bool resource_events_match = g_oracle_resource_events == g_cpp_resource_events;
        const bool startup_events_match = g_oracle_startup_events == g_cpp_startup_events;
        // Production contract, independent of the native side: exactly one
        // jump-table transfer (entry 76 at a5+0x282), the final vector, exit.
        const std::vector<uint32_t> kProductionBootEvents = {
            ((uint32_t)'J' << 16) | 0x282u, 'F', 'X'};
        const bool oracle_contract = g_oracle_startup_events == kProductionBootEvents;
        const int diffs = (oracle_contract ? 0 : 1) + (a5_diffs ? 1 : 0) + (scratch_diffs ? 1 : 0) +
                          (lowmem_diffs ? 1 : 0) +
                          (resource_events_match ? 0 : 1) + (startup_events_match ? 0 : 1) +
                          (native_threw ? 1 : 0);
        if(verbose){
            printf("  jt000 seq=%u drel=%u a5diff=%d firstA5=%X scratchdiff=%d firstScratch=%X lowdiff=%d firstLow=%X res=%zu/%zu boot=%u/%u threw=%d %s\n",
                   sequence, drel_size, a5_diffs,
                   first_a5 < 0 ? 0 : first_a5 - A5_SIZE,
                   scratch_diffs, first_scratch < 0 ? 0u : (uint32_t)first_scratch,
                   lowmem_diffs, first_lowmem < 0 ? 0u : (uint32_t)first_lowmem,
                   g_oracle_resource_events.size(), g_cpp_resource_events.size(),
                   (unsigned)g_oracle_startup_events.size(), (unsigned)g_cpp_startup_events.size(),
                   native_threw, diffs ? "DIFF" : "ok");
            if(!startup_events_match || !oracle_contract){
                auto show = [](const std::vector<uint32_t>& events){
                    for(uint32_t e : events){
                        if((e >> 16) == 'J') printf(" J%+d", (int)(int16_t)(e & 0xFFFF));
                        else printf(" %c", (char)e);
                    }
                };
                printf("    oracle boot events:");
                show(g_oracle_startup_events);
                printf("  native boot events:");
                show(g_cpp_startup_events);
                printf("\n");
            }
        }
        g_resource_runtime = prior_resource;
        g_boot_runtime = prior_boot;
        g_resource57ba_model = prior_model;
        g_boot_model = prior_startup;
        g_resource_lookup_hook = prior_lookup;
        g_handle_size_hook = prior_size;
        return diffs;
    };

    const uint32_t kWorldStart = A5_BASE - A5_SIZE;
    struct Case { std::vector<uint16_t> entries; uint32_t dest; const char* name; };
    const Case fixed_cases[] = {
        {{}, kWorldStart, "production-empty-drel"},
        {{0xFFFC}, kWorldStart, "single-entry"},
        {{0xCDF8, 0xF000, 0xFFFC}, kWorldStart, "three-entries"},
        // bra.b $78 enters the copy loop at its cmpa.l a1, a5 test: a
        // destination already equal to a5 copies nothing.
        {{}, A5_BASE, "empty-destination"},
    };
    for(const Case& c : fixed_cases){
        printf("  jt000 case %s\n", c.name);
        fflush(stdout);
        const int r = trial(c.entries, c.dest, 1, true);
        if(r < 0) return 1;
        divergences += r;
        cases_run++;
    }
    // Fuzzed relocation entries inside the below-A5 comparable region.
    for(uint32_t t = 0; t < 20; t++){
        std::vector<uint16_t> entries;
        const uint32_t count = (uint32_t)(rnd() % 4);
        for(uint32_t i = 0; i < count; i++){
            entries.push_back((uint16_t)(0xCDF8u + (uint32_t)(rnd() % (0xFFFC - 0xCDF8 + 1))));
        }
        const int r = trial(entries, kWorldStart, 100 + t, t == 0);
        if(r < 0) return 1;
        divergences += r;
        cases_run++;
    }
    printf("=== drive_jt000: %d cases, %d with divergences ===\n\n", cases_run, divergences);
    return divergences;
}
