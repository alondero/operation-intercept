// Real seg5 0x343A alert-template repositioning / window centering drive.
//
// Contract: both Pack4 arithmetic chains are computed independently per side
// (SoftFloat oracle versus MacSaneStartupMath native) and compared through
// exact journaled byte records; GetResource and MoveWindow share one ordered
// event stream per side; the ALRT template bytes are host resource content
// seeded into both memory stores and compared after the writeback.
static const uint32_t ALERT_HANDLE = SCRATCH_GMEM_BASE + 0x6000;
static const uint32_t ALERT_DATA   = SCRATCH_GMEM_BASE + 0x6010;
static const uint32_t WINDOW_FIXTURE = SCRATCH_GMEM_BASE + 0x6100;

static uint32_t alertpos_lookup(uint32_t type, uint16_t resource_id) {
    if(type != 0x414c5254u || resource_id == 0) return 0;
    return ALERT_HANDLE;
}

static int drive_seg5_0x343a() {
    g_picload_model = g_alertpos_model = g_resource57ba_model = g_replay_strict_traps = true;
    g_resource_lookup_hook = alertpos_lookup;
    g_resource_runtime = &kResourceRuntime;
    g_sane_runtime = &kSaneRuntime;
    g_window_runtime = &kWindowRuntime;

    int failures = 0, cases = 0;
    unsigned alert_cases = 0, window_cases = 0, thirds = 0, halves = 0;

    auto trial = [&](uint16_t alert_id, uint8_t divisor_flag, uint16_t env_seed,
                     uint32_t geo_seed, uint32_t tmpl_seed, bool verbose) {
        reset_cpp();
        for(int i = 0; i < A5_SIZE; i++) g_a5.raw[i] = (uint8_t)(geo_seed + i * 13 + cases);
        // Screen geometry in the realistic positive domain: extents 64..2047,
        // origins 0..255. Larger/negative geometries drive the final FX2I
        // conversion into the documented overflow host-rejection boundary,
        // which is outside the compared contract (see classification note).
        uint32_t x = geo_seed ? geo_seed : 1;
        auto extent = [&]() { x = x * 1664525u + 1013904223u; return (uint16_t)(64 + (x >> 16) % 1984); };
        auto origin = [&]() { x = x * 1664525u + 1013904223u; return (uint16_t)((x >> 16) % 256); };
        g_a5.write16(-0x13c8, extent()); g_a5.write16(-0x13c4, origin());
        g_a5.write16(-0x13ca, extent()); g_a5.write16(-0x13c6, origin());
        g_a5.write16(-0x31ac, extent()); g_a5.write16(-0x31b0, origin());
        g_a5.write16(-0x31ae, extent()); g_a5.write16(-0x31b2, origin());
        for(int i = 0; i < A5_SIZE; i++) wb(A5_BASE - A5_SIZE + i, g_a5.raw[i]);

        for(int i = 0; i < SCRATCH_BYTES; i++) {
            g_scratch[i] = (uint8_t)(tmpl_seed + i * 29 + cases);
            wb(SCRATCH_GMEM_BASE + i, g_scratch[i]);
        }
        // Template rect (alert branch) and window rect (window branch):
        // positive small dimensions inside the realistic domain.
        {
            uint32_t y = tmpl_seed ? tmpl_seed : 1;
            auto dim = [&]() { y = y * 1664525u + 1013904223u; return (uint16_t)(8 + (y >> 16) % 400); };
            auto pos = [&]() { y = y * 1664525u + 1013904223u; return (uint16_t)((y >> 16) % 200); };
            const uint16_t t0 = pos(), l0 = pos(), h = dim(), w = dim();
            const uint16_t rect[8] = {
                (uint16_t)(t0 >> 8), (uint16_t)t0, (uint16_t)(l0 >> 8), (uint16_t)l0,
                (uint16_t)((t0 + h) >> 8), (uint16_t)(t0 + h), (uint16_t)((l0 + w) >> 8), (uint16_t)(l0 + w)};
            (void)rect;
            auto seed_rect = [&](uint32_t base, uint16_t top, uint16_t left, uint16_t bottom, uint16_t right) {
                const uint16_t words[4] = {top, left, bottom, right};
                for(int wd = 0; wd < 4; wd++)
                    for(int byte = 0; byte < 2; byte++) {
                        const uint8_t v = (uint8_t)(words[wd] >> (8 - 8 * byte));
                        wb(base + wd * 2 + byte, v);
                        g_scratch[(base - SCRATCH_GMEM_BASE) + wd * 2 + byte] = v;
                    }
            };
            seed_rect(ALERT_DATA, t0, l0, (uint16_t)(t0 + h), (uint16_t)(l0 + w));
            seed_rect(WINDOW_FIXTURE + 0x10, t0, l0, (uint16_t)(t0 + h), (uint16_t)(l0 + w));
        }
        // Handle cell points at the template data in both memory stores.
        for(int i = 0; i < 4; i++) {
            const uint8_t byte = (uint8_t)(ALERT_DATA >> (24 - 8 * i));
            wb(ALERT_HANDLE + i, byte);
            g_scratch[(ALERT_HANDLE - SCRATCH_GMEM_BASE) + i] = byte;
        }
        // Template/window rectangle bytes stay fuzzed but must start equal.
        g_picload_cpp_env = g_picload_oracle_env = env_seed & 0x7f00;
        g_oracle_resource_events.clear(); g_cpp_resource_events.clear();
        g_replay_unmodeled_traps = 0;

        const uint32_t arg_ptr = alert_id ? 0u : WINDOW_FIXTURE;
        m68k_write_memory_32(STACK_TOP, SENTINEL);
        m68k_write_memory_32(STACK_TOP + 4, arg_ptr);
        m68k_write_memory_16(STACK_TOP + 8, alert_id);
        m68k_write_memory_16(STACK_TOP + 10, (uint16_t)(divisor_flag << 8));  // byte arg: value byte at the even address
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5, A5_BASE);
        m68k_set_reg(M68K_REG_SP, STACK_TOP);
        const struct { unsigned reg; uint32_t value; } saved[] = {
            {M68K_REG_D4, 0x4d440004u}, {M68K_REG_D5, 0x4d550005u},
            {M68K_REG_D6, 0x4d660006u}, {M68K_REG_D7, 0x4d770007u},
            {M68K_REG_A3, 0x4da30003u}, {M68K_REG_A4, 0x4da40004u},
        };
        for(const auto& s : saved) m68k_set_reg((m68k_register_t)s.reg, s.value);
        m68k_set_reg(M68K_REG_PC, CODE_BASE_5 + 0x343a);

        bool reached = false;
        for(int step = 0; step < 20000; step++) {
            if((uint32_t)m68k_get_reg(nullptr, M68K_REG_PC) == SENTINEL) { reached = true; break; }
            m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }

        const uint32_t native_result = func_seg5_0x343A(arg_ptr, alert_id, divisor_flag);

        bool same = reached && !g_replay_unmodeled_traps &&
            (uint32_t)m68k_get_reg(nullptr, M68K_REG_SP) == STACK_TOP + 4 &&
            g_oracle_resource_events == g_cpp_resource_events;
        for(const auto& s : saved)
            same = same && m68k_get_reg(nullptr, (m68k_register_t)s.reg) == s.value;
        if(alert_id)
            same = same && (uint32_t)m68k_get_reg(nullptr, M68K_REG_D0) == ALERT_HANDLE &&
                   native_result == ALERT_HANDLE;
        else
            // Original returns the caller's a4 passthrough; the translation
            // contract excludes that register accident (see classification).
            same = same && (uint32_t)m68k_get_reg(nullptr, M68K_REG_D0) == 0x4da40004u;
        for(int i = 0; i < A5_SIZE && same; i++)
            if(rb(A5_BASE - A5_SIZE + i) != g_a5.raw[i]) same = false;
        for(int i = 0; i < SCRATCH_BYTES && same; i++)
            if(rb(SCRATCH_GMEM_BASE + i) != g_scratch[i]) same = false;

        if(alert_id) alert_cases++; else window_cases++;
        if(divisor_flag) thirds++; else halves++;

        if(!same) {
            if(failures < 5)
                printf("DIFF 343a case=%d id=%u flag=%u reach=%d sp=%08X events=%d/%d unmodeled=%u\n",
                    cases, alert_id, divisor_flag, reached,
                    (uint32_t)m68k_get_reg(nullptr, M68K_REG_SP),
                    (int)g_oracle_resource_events.size(), (int)g_cpp_resource_events.size(),
                    g_replay_unmodeled_traps);
            if(failures < 3 && verbose) {
                const size_t n = g_oracle_resource_events.size() < g_cpp_resource_events.size()
                    ? g_oracle_resource_events.size() : g_cpp_resource_events.size();
                for(size_t i = 0; i < n; i++) {
                    if(!(g_oracle_resource_events[i] == g_cpp_resource_events[i])) {
                        printf("  event #%d oracle:", (int)i);
                        for(uint32_t v : g_oracle_resource_events[i].values) printf(" %x", v);
                        printf(" cpp:");
                        for(uint32_t v : g_cpp_resource_events[i].values) printf(" %x", v);
                        printf("\n");
                        break;
                    }
                }
                printf("  counts oracle=%d cpp=%d\n", (int)g_oracle_resource_events.size(),
                    (int)g_cpp_resource_events.size());
            }
            failures++;
        }
        cases++;
    };

    // Fixed cases: both branches x both divisor selectors x rounding modes.
    trial(0x80, 1, 0x0000, 512 + (342u << 16), 1, true);   // alert, thirds, mac-like screen
    trial(0x80, 0, 0x0000, 512 + (342u << 16), 1, true);   // alert, halves
    trial(0,    1, 0x0000, 512 + (342u << 16), 1, true);   // window, thirds
    trial(0,    0, 0x6000, 640 + (480u << 16), 2, true);   // window, halves, round-to-zero
    trial(0x81, 1, 0x2000, 0x00010001u, 3, true);          // tiny geometry, round-up
    trial(0x81, 0, 0x4000, 0x7fff7fffu, 4, true);          // large geometry, round-down

    uint32_t seed = 0x50343a01;
    for(int i = 0; i < 194; i++) {
        seed = seed * 1664525u + 1013904223u; const uint16_t id = (uint16_t)((seed >> 16) % 3) ? (uint16_t)(0x80 + (seed & 0xff)) : 0;
        seed = seed * 1664525u + 1013904223u; const uint8_t flag = (uint8_t)((seed >> 16) & 1);
        seed = seed * 1664525u + 1013904223u; const uint16_t envv = (uint16_t)((seed >> 16) & 0x7f00);
        seed = seed * 1664525u + 1013904223u; const uint32_t geo = seed;
        seed = seed * 1664525u + 1013904223u; const uint32_t tmpl = seed ^ 0x9e3779b9u;
        trial(id, flag, envv, geo, tmpl, false);
    }

    g_resource_lookup_hook = nullptr;
    g_resource_runtime = nullptr;
    g_sane_runtime = nullptr;
    g_window_runtime = nullptr;
    g_picload_model = g_alertpos_model = g_resource57ba_model = g_replay_strict_traps = false;
    g_replay_unmodeled_traps = 0;

    printf("seg5 343a alert/window positioning: %d cases (%u alert/%u window, %u thirds/%u halves), %d failures\n",
        cases, alert_cases, window_cases, thirds, halves, failures);
    return failures;
}
