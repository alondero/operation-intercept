// Oracle-side resource trap model for CODE_5 0x57BA. Included inside
// asm_diff.cpp after the shared resource event capture helpers.
static int resource57ba_oracle_trap(int opcode){
    if(opcode == 0xa9a0){ // GetResource(type,id): Handle
        const uint32_t sp = (uint32_t)m68k_get_reg(NULL, M68K_REG_A7);
        const uint16_t resource_id = m68k_read_memory_16(sp + 0);
        const uint32_t type = m68k_read_memory_32(sp + 2);
        const uint32_t result = g_resource_lookup_hook ? g_resource_lookup_hook(type, resource_id)
                                                       : g_resource57ba_get_result;
        m68k_write_memory_32(sp + 6, result);
        m68k_set_reg(M68K_REG_A7, sp + 6);
        std::vector<uint32_t> args = {0xa9a0, type, resource_id, result};
        g_oracle_resource_events.push_back({'R', args});
        capture_tick_event(true, 'R', {'R', args});
        return 1;
    }
    if(opcode == 0xa122){ // NewHandle(size): A0
        const uint32_t size = (uint32_t)m68k_get_reg(NULL, M68K_REG_D0);
        // Oracle allocation uses the shared address formula but writes only
        // the 68k memory image; native allocation writes g_scratch.
        const uint32_t handle = mac_setptrsize_alloc(4);
        const uint32_t data = mac_setptrsize_alloc((int32_t)size);
        const uint32_t result = (handle && data) ? handle : 0;
        if(result) m68k_write_memory_32(handle, data);
        m68k_set_reg(M68K_REG_A0, result);
        std::vector<uint32_t> args = {0xa122, size, result};
        g_oracle_resource_events.push_back({'R', args});
        capture_tick_event(true, 'R', {'R', args});
        return 1;
    }
    if(opcode == 0xa998){ // UseResFile(ref)
        const uint32_t sp = (uint32_t)m68k_get_reg(NULL, M68K_REG_A7);
        const uint16_t reference = m68k_read_memory_16(sp);
        m68k_set_reg(M68K_REG_A7, sp + 2);
        std::vector<uint32_t> args = {0xa998, reference};
        g_oracle_resource_events.push_back({'R', args});
        capture_tick_event(true, 'R', {'R', args});
        return 1;
    }
    if(opcode == 0xa9ab){ // AddResource(handle,type,id,name)
        const uint32_t sp = (uint32_t)m68k_get_reg(NULL, M68K_REG_A7);
        const uint32_t name_address = m68k_read_memory_32(sp + 0);
        const uint16_t resource_id = m68k_read_memory_16(sp + 4);
        const uint32_t type = m68k_read_memory_32(sp + 6);
        const uint32_t handle = m68k_read_memory_32(sp + 10);
        m68k_set_reg(M68K_REG_A7, sp + 14);
        uint32_t logical_name = name_address;
        if(name_address >= A5_BASE - A5_SIZE && name_address < A5_BASE){
            logical_name = (uint32_t)(int32_t)(name_address - A5_BASE);
        }
        std::vector<uint32_t> args = {0xa9ab, handle, type, resource_id, logical_name};
        g_oracle_resource_events.push_back({'R', args});
        capture_tick_event(true, 'R', {'R', args});
        return 1;
    }
    return 0;
}
