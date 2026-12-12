// Real JT063 / seg5 0x35E6 fatal-alert + shutdown orchestration drive.
//
// Deep composition: the oracle executes the original jsr $343a(pc) into the
// real repositioning helper (fixed inputs: arg zero, alert id 0x80, thirds
// divisor), chaining the GetResource/Pack4 contract inside the same ordered
// event stream as the outer ShowCursor/ParamText/Alert/ReleaseResource/
// HideCursor sequence. The Alert result word is a host-controlled fixture
// input written into a frame local the original never reads.
static int drive_seg5_0x35e6() {
    g_picload_model = g_alertpos_model = g_alertpres_model = g_resource57ba_model = g_shutdown_model = g_replay_strict_traps = true;
    g_resource_lookup_hook = alertpos_lookup;
    g_resource_runtime = &kResourceRuntime;
    g_shutdown_runtime = &kShutdownHarnessRuntime;
    g_sane_runtime = &kSaneRuntime;
    g_window_runtime = &kWindowRuntime;
    g_alert_runtime = &kAlertRuntime;

    if(!load_code("resources/code/CODE_4.bin",CODE_BASE_4) ||
       !load_code("resources/code/CODE_5.bin",CODE_BASE_5)) return 1;
    install_a5_jumptable_thunks();
    int failures = 0, cases = 0;

    auto trial = [&](uint32_t param0, uint16_t alert_result, uint16_t env_seed,
                     uint32_t geo_seed, uint32_t tmpl_seed, bool verbose) {
        reset_cpp();
        for(int i = 0; i < A5_SIZE; i++) g_a5.raw[i] = (uint8_t)(geo_seed + i * 13 + cases);
        uint32_t x = geo_seed ? geo_seed : 1;
        auto extent = [&]() { x = x * 1664525u + 1013904223u; return (uint16_t)(64 + (x >> 16) % 1984); };
        auto origin = [&]() { x = x * 1664525u + 1013904223u; return (uint16_t)((x >> 16) % 256); };
        g_a5.write16(-0x13c8, extent()); g_a5.write16(-0x13c4, origin());
        g_a5.write16(-0x13ca, extent()); g_a5.write16(-0x13c6, origin());
        for(int i = 0; i < A5_SIZE; i++) wb(A5_BASE - A5_SIZE + i, g_a5.raw[i]);

        for(int i = 0; i < SCRATCH_BYTES; i++) {
            g_scratch[i] = (uint8_t)(tmpl_seed + i * 29 + cases);
            wb(SCRATCH_GMEM_BASE + i, g_scratch[i]);
        }
        for(int i = 0; i < 4; i++) {
            const uint8_t byte = (uint8_t)(ALERT_DATA >> (24 - 8 * i));
            wb(ALERT_HANDLE + i, byte);
            g_scratch[(ALERT_HANDLE - SCRATCH_GMEM_BASE) + i] = byte;
        }
        {
            uint32_t y = tmpl_seed ? tmpl_seed : 1;
            auto dim = [&]() { y = y * 1664525u + 1013904223u; return (uint16_t)(8 + (y >> 16) % 400); };
            auto pos = [&]() { y = y * 1664525u + 1013904223u; return (uint16_t)((y >> 16) % 200); };
            const uint16_t t0 = pos(), l0 = pos(), h = dim(), w = dim();
            const uint16_t words[4] = {t0, l0, (uint16_t)(t0 + h), (uint16_t)(l0 + w)};
            for(int wd = 0; wd < 4; wd++)
                for(int byte = 0; byte < 2; byte++) {
                    const uint8_t v = (uint8_t)(words[wd] >> (8 - 8 * byte));
                    wb(ALERT_DATA + wd * 2 + byte, v);
                    g_scratch[(ALERT_DATA - SCRATCH_GMEM_BASE) + wd * 2 + byte] = v;
                }
        }
        g_picload_cpp_env = g_picload_oracle_env = env_seed & 0x7f00;
        g_alert_result = alert_result;
        g_oracle_resource_events.clear(); g_cpp_resource_events.clear();
        g_oracle_shutdown_events.clear(); g_cpp_shutdown_events.clear();
        g_replay_unmodeled_traps = 0;

        m68k_write_memory_32(STACK_TOP, SENTINEL);
        m68k_write_memory_32(STACK_TOP + 4, param0);
        m68k_pulse_reset();
        m68k_set_reg(M68K_REG_A5, A5_BASE);
        m68k_set_reg(M68K_REG_SP, STACK_TOP);
        m68k_set_reg(M68K_REG_A4, 0x4da40004u);
        m68k_set_reg(M68K_REG_PC, CODE_BASE_5 + 0x35e6);

        bool oracle_terminal = false;
        for(int step = 0; step < 30000; step++) {
            const uint32_t pc=(uint32_t)m68k_get_reg(nullptr, M68K_REG_PC);
            if(pc == CODE_BASE_5 + 0x244a) {oracle_shutdown_event(0xa9f4);oracle_terminal=true;break;}
            if(pc == SENTINEL) break;
            if(!shutdown_skip_oracle_callee(pc)) m68k_execute(1);
            if(g_replay_unmodeled_traps) break;
        }

        bool native_terminal=false;
        try {func_jt063(param0);} catch(const ShutdownExitObserved&) {native_terminal=true;}

        bool same = oracle_terminal && native_terminal && !g_replay_unmodeled_traps &&
            g_oracle_resource_events == g_cpp_resource_events &&
            g_oracle_shutdown_events == g_cpp_shutdown_events;
        for(int i = 0; i < A5_SIZE && same; i++)
            if(rb(A5_BASE - A5_SIZE + i) != g_a5.raw[i]) same = false;
        for(int i = 0; i < SCRATCH_BYTES && same; i++)
            if(rb(SCRATCH_GMEM_BASE + i) != g_scratch[i]) same = false;

        if(!same) {
            if(failures < 5)
                printf("DIFF 35e6 case=%d term=%d/%d sp=%08X events=%d/%d shutdown=%d/%d unmodeled=%u",
                    cases, oracle_terminal, native_terminal, (uint32_t)m68k_get_reg(nullptr, M68K_REG_SP),
                    (int)g_oracle_resource_events.size(), (int)g_cpp_resource_events.size(),
                    (int)g_oracle_shutdown_events.size(), (int)g_cpp_shutdown_events.size(),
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

    trial(SCRATCH_GMEM_BASE + 0x5000, 1, 0x0000, 512 + (342u << 16), 1, true);
    trial(SCRATCH_GMEM_BASE + 0x5100, 3, 0x6000, 640 + (480u << 16), 2, true);
    trial(0, 0xffff, 0x2000, 0x00420042u, 3, true);

    uint32_t seed = 0x5035a201;
    for(int i = 0; i < 97; i++) {
        seed = seed * 1664525u + 1013904223u; const uint32_t p0 = SCRATCH_GMEM_BASE + 0x5000 + (seed & 0xff);
        seed = seed * 1664525u + 1013904223u; const uint16_t result = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u; const uint16_t envv = (uint16_t)((seed >> 16) & 0x7f00);
        seed = seed * 1664525u + 1013904223u; const uint32_t geo = seed;
        seed = seed * 1664525u + 1013904223u; const uint32_t tmpl = seed ^ 0x9e3779b9u;
        trial(p0, result, envv, geo, tmpl, false);
    }

    g_resource_lookup_hook = nullptr;
    g_resource_runtime = nullptr;
    g_shutdown_runtime = nullptr;
    g_sane_runtime = nullptr;
    g_window_runtime = nullptr;
    g_alert_runtime = nullptr;
    g_picload_model = g_alertpos_model = g_alertpres_model = g_resource57ba_model = g_shutdown_model = g_replay_strict_traps = false;
    g_replay_unmodeled_traps = 0;

    printf("seg5 35e6 fatal alert/shutdown: %d cases, %d failures\n", cases, failures);
    return failures;
}
