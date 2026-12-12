// Oracle-side trap model and native fixture for func_jt000 (CODE_1 0x0008),
// the startup bootstrap. Included inside asm_diff.cpp before the trap
// dispatch. GetHandleSize/ExitToShell are exact host-boundary contracts;
// the dynamic jump-table transitions are captured by the drive through
// planted return stubs and positive-A5 PC detection.
static bool g_boot_model = false;
// Boot events: ('J' << 16) | a5 word offset for jsr (a5,d1.w), 'F' for the
// $6c(a5) vector, 'X' for _ExitToShell.
static std::vector<uint32_t> g_oracle_startup_events, g_cpp_startup_events;

static int boot_oracle_trap(int opcode){
    if(opcode == 0xa025){ // GetHandleSize: handle in a0, size in d0 — register trap
        const uint32_t handle = (uint32_t)m68k_get_reg(NULL, M68K_REG_A0);
        const uint32_t result = g_handle_size_hook ? g_handle_size_hook(handle) : 0;
        m68k_set_reg(M68K_REG_D0, result);
        std::vector<uint32_t> args = {0xa025, handle, result};
        g_oracle_resource_events.push_back({'R', args});
        capture_tick_event(true, 'R', {'R', args});
        return 1;
    }
    if(opcode == 0xa9a3){ // ReleaseResource — Pascal, pops the 4-byte handle
        const uint32_t sp = (uint32_t)m68k_get_reg(NULL, M68K_REG_A7);
        const uint32_t handle = m68k_read_memory_32(sp);
        m68k_set_reg(M68K_REG_A7, sp + 4);
        std::vector<uint32_t> args = {0xa9a3, handle};
        g_oracle_resource_events.push_back({'R', args});
        capture_tick_event(true, 'R', {'R', args});
        return 1;
    }
    if(opcode == 0xa9f4){ // ExitToShell — terminal host boundary
        g_oracle_startup_events.push_back('X');
        m68k_set_reg(M68K_REG_PC, SENTINEL);
        return 1;
    }
    return 0;
}

// Native startup transition fixture: records the exact ordered boundary
// transitions the translation performs.
static void startup_native_jump_table_call(int16_t a5_offset){
    g_cpp_startup_events.push_back(((uint32_t)'J' << 16) | (uint16_t)a5_offset);
}
static void startup_native_final_vector(){ g_cpp_startup_events.push_back('F'); }
static void startup_native_exit_to_shell(){ g_cpp_startup_events.push_back('X'); }
static const BootRuntime kBootRuntime{
    startup_native_jump_table_call, startup_native_final_vector,
    startup_native_exit_to_shell};
