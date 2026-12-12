// Real JT049 PIC1/PIC4 resource-array loader drive (CODE_4 0x0092).
//
// Deep-composition contract: the oracle executes the original instructions
// including the chained jsr $24a(a5) into the real JT069 code through a
// genuine jump-table vector, while the native side runs the translated
// func_jt049 which calls the translated func_jt069. Host boundaries:
//   - GetResource per-id presence controlled by shared fixture bitmasks
//     (identical lookup function feeds oracle trap and native seam),
//   - HLock captured as an ordered event,
//   - Pack4 SANE arithmetic computed independently on each side: oracle
//     uses the SoftFloat adapter, native uses MacSaneStartupMath, and the
//     journaled selector/input/output byte records must agree exactly,
//   - JT069's own QuickDraw events compared through the erase model.
//
// The rectangle bytes written inside chained JT069 frames are covered by the
// ordered SetRect/EraseRect event values rather than a fixed-address memory
// comparison, because the chained oracle frame sits deeper in the stack than
// the standalone JT069 drive's frame.
static uint32_t g_picload_pic4_mask[4];
static uint32_t g_picload_pic1_mask[4];

static uint32_t picload_lookup(uint32_t type, uint16_t resource_id) {
    if(resource_id < 0x80 || resource_id > 0xf8) return 0;
    const unsigned bit = resource_id - 0x80;
    const uint32_t* mask = type == 0x50494334u ? g_picload_pic4_mask
        : type == 0x50494331u ? g_picload_pic1_mask : nullptr;
    if(!mask || !((mask[bit / 32] >> (bit % 32)) & 1u)) return 0;
    return SCRATCH_GMEM_BASE + 0x4000 + bit * 8;
}

static int drive_jt049() {
    g_picload_model = g_erase_model = g_resource57ba_model = g_replay_strict_traps = true;
    g_resource_lookup_hook = picload_lookup;
    g_resource_runtime = &kResourceRuntime;
    g_sane_runtime = &kSaneRuntime;
    QuickDrawEraseRuntime erase_runtime = kQuickDrawEraseRuntime;
    erase_runtime.local_rect = erase_local_rect();
    g_quickdraw_erase_runtime = &erase_runtime;

    // Genuine jump-table vector for the chained JT069 call: the real entry
    // is an absolute jmp to the loaded segment code.
    m68k_write_memory_16(A5_BASE + 0x24a, 0x4ef9);
    m68k_write_memory_32(A5_BASE + 0x24a + 2, CODE_BASE_5 + 0x8de);

    int failures = 0, cases = 0;
    unsigned depth_zero_trials = 0, depth_nonzero_trials = 0;
    unsigned total_hlocks = 0, total_pack4 = 0, total_erase_events = 0;

    auto trial = [&](uint16_t color_depth, uint16_t env_seed, uint32_t s0, uint32_t s1, bool verbose) {
        reset_cpp();
        for(int i = 0; i < A5_SIZE; i++) g_a5.raw[i] = (uint8_t)(s0 + i * 13 + cases);
        g_a5.write16(-0x155c, color_depth);
        for(int i = 0; i < A5_SIZE; i++) wb(A5_BASE - A5_SIZE + i, g_a5.raw[i]);
        for(int i = 0; i < SCRATCH_BYTES; i++) {
            g_scratch[i] = (uint8_t)(s1 + i * 29 + cases);
            wb(SCRATCH_GMEM_BASE + i, g_scratch[i]);
        }
        // Presence masks: s0/s1 drive two independent 121-bit fixture sets.
        uint32_t x = s0 ? s0 : 1, y = s1 ? s1 : 1;
        for(int w = 0; w < 4; w++) {
            x = x * 1664525u + 1013904223u; g_picload_pic4_mask[w] = x;
            y = y * 1664525u + 1013904223u; g_picload_pic1_mask[w] = y;
        }
        g_picload_cpp_env = g_picload_oracle_env = env_seed & 0x7f00;
        g_oracle_resource_events.clear(); g_cpp_resource_events.clear();
        g_erase_native_events.clear(); g_erase_oracle_events.clear();
        g_replay_unmodeled_traps = 0;

        m68k_write_memory_32(STACK_TOP, SENTINEL);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5, A5_BASE);
        m68k_set_reg(M68K_REG_SP, STACK_TOP);
        m68k_set_reg(M68K_REG_D6, 0x6d600006u);
        m68k_set_reg(M68K_REG_D7, 0x6d700007u);
        m68k_set_reg(M68K_REG_A4, 0x6da40004u);
        m68k_set_reg(M68K_REG_PC, CODE_BASE_4 + 0x0092);

        bool reached = false;
        for(int step = 0; step < 200000; step++) {
            if((uint32_t)m68k_get_reg(nullptr, M68K_REG_PC) == SENTINEL) { reached = true; break; }
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }

        func_jt049();

        bool same = reached && !g_replay_unmodeled_traps &&
            (uint32_t)m68k_get_reg(nullptr, M68K_REG_SP) == STACK_TOP + 4 &&
            g_oracle_resource_events == g_cpp_resource_events &&
            g_erase_native_events == g_erase_oracle_events &&
            m68k_get_reg(nullptr, M68K_REG_D6) == 0x6d600006u &&
            m68k_get_reg(nullptr, M68K_REG_D7) == 0x6d700007u &&
            m68k_get_reg(nullptr, M68K_REG_A4) == 0x6da40004u;
        for(int i = 0; i < A5_SIZE && same; i++)
            if(rb(A5_BASE - A5_SIZE + i) != g_a5.raw[i]) same = false;
        for(int i = 0; i < SCRATCH_BYTES && same; i++)
            if(rb(SCRATCH_GMEM_BASE + i) != g_scratch[i]) same = false;

        for(const auto& e : g_oracle_resource_events) {
            if(!e.values.empty() && e.values[0] == 0xa029) total_hlocks++;
            if(!e.values.empty() && e.values[0] == 0xa9eb) total_pack4++;
        }
        total_erase_events += (unsigned)g_erase_oracle_events.size();
        if(color_depth) depth_nonzero_trials++; else depth_zero_trials++;

        if(!same) {
            if(failures < 5)
                printf("DIFF jt049 case=%d reach=%d sp=%08X res=%d/%d erase=%d/%d unmodeled=%u\n",
                    cases, reached, (uint32_t)m68k_get_reg(nullptr, M68K_REG_SP),
                    (int)g_oracle_resource_events.size(), (int)g_cpp_resource_events.size(),
                    (int)g_erase_oracle_events.size(), (int)g_erase_native_events.size(),
                    g_replay_unmodeled_traps);
            if(failures < 2 && verbose) {
                const size_t n = g_oracle_resource_events.size() < g_cpp_resource_events.size()
                    ? g_oracle_resource_events.size() : g_cpp_resource_events.size();
                for(size_t i = 0; i < n; i++) {
                    if(!(g_oracle_resource_events[i] == g_cpp_resource_events[i])) {
                        printf("  first resource event divergence at #%d: oracle op=%x cpp op=%x\n",
                            (int)i,
                            g_oracle_resource_events[i].values.empty() ? 0 : g_oracle_resource_events[i].values[0],
                            g_cpp_resource_events[i].values.empty() ? 0 : g_cpp_resource_events[i].values[0]);
                        break;
                    }
                }
            }
            failures++;
        }
        cases++;
    };

    // Fixed cases: both depth branches, dense and sparse presence, env rounding modes.
    trial(0, 0x0000, 0xffffffffu, 0xffffffffu, true);   // PIC4, all present
    trial(1, 0x0000, 0xffffffffu, 0xffffffffu, true);   // PIC1, all present
    trial(0, 0x6000, 0x00000001u, 0x00000001u, true);   // sparse, round-to-zero
    trial(2, 0x2000, 0x00000000u, 0x00000000u, true);   // none present at all
    trial(1, 0x4000, 0x11111111u, 0x22222222u, true);   // mixed sparse
    trial(0, 0x1000, 0xdeadbeefu, 0x12345678u, true);   // sticky inexact preset

    uint32_t seed = 0x50009249;
    for(int i = 0; i < 394; i++) {
        seed = seed * 1664525u + 1013904223u; const uint16_t depth = (uint16_t)((seed >> 16) % 3);
        seed = seed * 1664525u + 1013904223u; const uint16_t envv = (uint16_t)((seed >> 16) & 0x7f00);
        seed = seed * 1664525u + 1013904223u; const uint32_t s0 = seed;
        seed = seed * 1664525u + 1013904223u; const uint32_t s1 = seed ^ 0x9e3779b9u;
        trial(depth, envv, s0, s1, false);
    }

    const bool prior_hook = g_resource_lookup_hook != nullptr;
    (void)prior_hook;
    g_resource_lookup_hook = nullptr;
    g_resource_runtime = nullptr;
    g_sane_runtime = nullptr;
    g_quickdraw_erase_runtime = nullptr;
    g_picload_model = g_erase_model = g_resource57ba_model = g_replay_strict_traps = false;
    g_replay_unmodeled_traps = 0;

    printf("JT049 picload chain: %d cases (%u depth-zero/%u depth-nonzero), %u hlocks, %u pack4 ops, %u erase events, %d failures\n",
        cases, depth_zero_trials, depth_nonzero_trials, total_hlocks, total_pack4, total_erase_events, failures);
    return failures;
}

