// Stateful original/native secondary-tick replay; deliberately diagnostic-only.
// Included after the shared oracle and typed event models in asm_diff.cpp.
static void replay_hex(FILE* out, const uint8_t* bytes, size_t size) {
    fputc('"', out);
    for(size_t i = 0; i < size; i++) fprintf(out, "%02x", bytes[i]);
    fputc('"', out);
}
static void replay_events(FILE* out, const std::vector<TickEvent>& events) {
    fputc('[', out);
    for(size_t i = 0; i < events.size(); i++) {
        if(i) fputc(',', out);
        const auto& event = events[i];
        fprintf(out, "{\"domain\":\"%c\",\"kind\":\"%c\",\"args\":[", event.domain, event.event.kind);
        for(size_t j = 0; j < event.event.values.size(); j++) {
            if(j) fputc(',', out);
            fprintf(out, "%u", event.event.values[j]);
        }
        fputs("]}", out);
    }
    fputc(']', out);
}
static int replay_secondary_scenario(const char* packet_path, const char* trace_path) {
    FILE* input = fopen(packet_path, "rb");
    if(!input) { fprintf(stderr,"Cannot open replay packet\n"); return 1; }
    std::vector<uint8_t> packet;
    uint8_t chunk[4096]; size_t count;
    while((count = fread(chunk,1,sizeof chunk,input)) != 0) {
        packet.insert(packet.end(),chunk,chunk+count);
        if(packet.size() > 500000) { fclose(input); fprintf(stderr,"Replay packet too large\n"); return 1; }
    }
    const bool read_ok = !ferror(input); fclose(input);
    auto word = [&](size_t pos) { return uint16_t(packet[pos]<<8 | packet[pos+1]); };
    auto longword = [&](size_t pos) { return uint32_t(word(pos))<<16 | word(pos+2); };
    const bool tape_transport=packet.size()>=28 && packet[4]==2;
    const uint8_t magic[8] = {'O','I','S','C',(uint8_t)(tape_transport ? 2:1),0,0,0};
    if(!read_ok || packet.size()<24 || memcmp(packet.data(),magic,8)!=0 ||
       longword(8)!=A5_SIZE || longword(12)!=(uint32_t)SCRATCH_BYTES || word(22)>(tape_transport ? 7:3) || ((word(22)&4) && !(word(22)&2))) {
        fprintf(stderr,"Invalid replay packet header\n"); return 1;
    }
    const bool capture_keyboard=(word(22)&1)!=0;
    const bool advance_spawn_pool=(word(22)&2)!=0;
    const bool advance_projectiles=(word(22)&4)!=0;
    const size_t header_size=tape_transport ? 28:24;
    const uint32_t tape_size=tape_transport ? longword(24):0;
    if(tape_size>10000) { fprintf(stderr,"Replay tape too large\n"); return 1; }
    const uint32_t frames = longword(16);
    constexpr size_t frame_size = 25;
    const size_t tape_start=header_size+A5_SIZE+SCRATCH_BYTES;
    const size_t frame_start = tape_start+tape_size*2;
    if(frames==0 || frames>10000 || packet.size()!=frame_start+frames*frame_size) {
        fprintf(stderr,"Invalid replay frame count/length\n"); return 1;
    }
    for(uint32_t i=0;i<frames;i++) if(packet[frame_start+i*frame_size+24]>1) {
        fprintf(stderr,"Invalid replay button value\n"); return 1;
    }
    if(capture_keyboard) for(uint32_t i=0;i<frames;i++) {
        if(!prepare_keyboard_fixture(packet.data()+frame_start+i*frame_size+4)) {
            fprintf(stderr,"Replay scancode fixture rejects unmapped Mac key\n"); return 1;
        }
    }
    FILE* trace = fopen(trace_path,"wb");
    if(!trace) { fprintf(stderr,"Cannot open replay trace\n"); return 1; }
    reset_cpp(); install_a5_jumptable_thunks();
    // This is a fresh standalone process: no other drive may patch original CODE.
    memcpy(g_a5.raw.data(),packet.data()+header_size,A5_SIZE);
    std::vector<uint8_t> oracle_a5(g_a5.raw.begin(),g_a5.raw.end());
    std::vector<uint8_t> oracle_heap(packet.begin()+header_size+A5_SIZE,packet.begin()+tape_start);
    memcpy(g_scratch,oracle_heap.data(),SCRATCH_BYTES);
    g_hud_width = (int16_t)word(20);
    g_hud_model = g_jt051_model = g_sound_model = g_tick_event_model = true;
    g_diagnose_22a2_traps = g_replay_strict_traps = true;
    g_replay_unmodeled_traps = 0;
    g_hud_runtime = &kHudRuntime; g_copybits_sink = capture_copy_command;
    g_sound_runtime = &kSoundRuntime; g_gameplay_input_traps = &k22a2InputTraps;
    const auto previous_keyboard_source=g_keyboard_state_source;
    if(capture_keyboard) {
        g_keyboard_model=true; g_keyboard_state_source=keyboard_fixture;
    }
    const auto previous_random_source=g_random_word_source;
    g_random_model_tape.clear(); g_random_oracle_calls=g_random_native_calls=0;
    g_random_model_exhausted=false;
    if(tape_transport) {
        for(uint32_t i=0;i<tape_size;i++) g_random_model_tape.push_back(word(tape_start+i*2));
        g_random_model=g_random_tape_required=true; g_random_word_source=random_model_word;
    }
    int result = 2; // local matching replay is still incomplete runtime evidence
    for(uint32_t frame=0;frame<frames;frame++) {
        const size_t pos = frame_start+frame*frame_size;
        const uint32_t tick = longword(pos);
        g_diagnose_22a2_mouse_v = word(pos+20); g_diagnose_22a2_mouse_h = word(pos+22);
        g_diagnose_22a2_button_down = packet[pos+24]!=0;
        // Only exogenous clock/input enter each independently carried state.
        be_seed32(oracle_a5.data(),A5World::kTickCount,tick);
        g_a5.write32(A5World::kTickCount,tick);
        if(!capture_keyboard) for(int i=0;i<16;i++) {
            be_seed8(oracle_a5.data(),-0x1344+i,packet[pos+4+i]);
            g_a5.write8(-0x1344+i,packet[pos+4+i]);
        }
        for(int i=0;i<SCRATCH_BYTES;i++) wb(SCRATCH_GMEM_BASE+i,oracle_heap[i]);
        const std::vector<uint8_t> native_heap(g_scratch,g_scratch+SCRATCH_BYTES);
        memcpy(g_scratch,oracle_heap.data(),SCRATCH_BYTES);
        g_oracle_tick_events.clear(); g_cpp_tick_events.clear();
        g_oracle_hud_events.clear(); g_cpp_hud_events.clear();
        g_oracle_sound_events.clear(); g_cpp_sound_events.clear();
        g_oracle_copy_commands.clear(); g_cpp_copy_commands.clear();
        g_oracle_22a2_input_events.clear(); g_cpp_22a2_input_events.clear();
        bool input_capture_ok=true;
        if(capture_keyboard) {
            prepare_keyboard_fixture(packet.data()+pos+4); g_keyboard_native_polls=0;
            std::vector<uint8_t> captured(A5_SIZE);
            input_capture_ok=oracle_keyboard_capture(oracle_a5.data(),captured.data());
            oracle_a5=std::move(captured);
            Mac_CaptureGameplayKeyMap();
            input_capture_ok=input_capture_ok && g_keyboard_native_polls==1;
            std::vector<uint32_t> original_keys,native_keys;
            for(int i=0;i<16;i++) {
                original_keys.push_back(oracle_a5[a5idx(-0x1344+i)]);
                native_keys.push_back(g_a5.read8(-0x1344+i));
            }
            capture_tick_event(true,'I',{'K',original_keys});
            capture_tick_event(false,'I',{'K',native_keys});
        }
        std::vector<uint8_t> output(A5_SIZE);
        bool returned=input_capture_ok,balanced=true;
        if(advance_spawn_pool) {
            capture_tick_event(true,'E',{'F',{0x1ef4}});
            std::vector<uint8_t> advanced(A5_SIZE);
            returned=returned && run_oracle_leaf(CODE_BASE,0x1ef4,0,0,oracle_a5.data(),advanced.data(),nullptr);
            balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
            oracle_a5=std::move(advanced);
            capture_tick_event(true,'E',{'F',{0x22a2}});
        }
        returned=returned && balanced && run_oracle_leaf(CODE_BASE,0x22a2,0,0,oracle_a5.data(),output.data(),nullptr);
        balanced=balanced && m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        if(advance_projectiles && returned && balanced) {
            capture_tick_event(true,'E',{'F',{0x2076}});
            std::vector<uint8_t> advanced(A5_SIZE);
            returned=run_oracle_leaf(CODE_BASE,0x2076,0,0,output.data(),advanced.data(),nullptr);
            balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
            output=std::move(advanced);
        }
        for(int i=0;i<SCRATCH_BYTES;i++) oracle_heap[i]=rb(SCRATCH_GMEM_BASE+i);
        // Oracle trap models can touch the host proxy. Restore native heap before its turn.
        memcpy(g_scratch,native_heap.data(),SCRATCH_BYTES);
        if(returned && balanced && !g_replay_unmodeled_traps) {
            try {
                if(advance_spawn_pool) {
                    capture_tick_event(false,'E',{'F',{0x1ef4}}); func_seg8_0x1EF4();
                    capture_tick_event(false,'E',{'F',{0x22a2}});
                }
                func_seg8_0x22A2();
                if(advance_projectiles) {
                    capture_tick_event(false,'E',{'F',{0x2076}}); func_seg8_0x2076();
                }
            } catch(const std::out_of_range&) { g_random_model_exhausted=true; }
        }
        fprintf(trace,"{\"step\":%u,\"tick\":%u,\"oracle_returned\":%s,\"stack_balanced\":%s,\"unmodeled_traps\":%u,",
            frame,tick,returned?"true":"false",balanced?"true":"false",g_replay_unmodeled_traps);
        fprintf(trace,"\"input_capture_ok\":%s,",input_capture_ok?"true":"false");
        fprintf(trace,"\"rng_exhausted\":%s,\"rng_calls\":[%u,%u],",g_random_model_exhausted?"true":"false",g_random_oracle_calls,g_random_native_calls);
        fputs("\"original\":{\"a5\":",trace); replay_hex(trace,output.data(),output.size());
        fputs(",\"heap\":",trace); replay_hex(trace,oracle_heap.data(),oracle_heap.size());
        fputs(",\"events\":",trace); replay_events(trace,g_oracle_tick_events);
        fputs("},\"native\":{\"a5\":",trace); replay_hex(trace,g_a5.raw.data(),A5_SIZE);
        fputs(",\"heap\":",trace); replay_hex(trace,g_scratch,SCRATCH_BYTES);
        fputs(",\"events\":",trace); replay_events(trace,g_cpp_tick_events); fputs("}}\n",trace);
        if(!returned || !balanced || g_replay_unmodeled_traps || g_random_model_exhausted ||
           g_random_oracle_calls!=g_random_native_calls ||
           memcmp(output.data(),g_a5.raw.data(),A5_SIZE)!=0 ||
           memcmp(oracle_heap.data(),g_scratch,SCRATCH_BYTES)!=0 ||
           g_oracle_tick_events!=g_cpp_tick_events) { result=1; break; }
        // Never reset either side to the other's output between ticks.
        oracle_a5=std::move(output);
    }
    if(tape_transport && (g_random_oracle_calls!=tape_size || g_random_native_calls!=tape_size)) result=1;
    if(fclose(trace)!=0) result=1;
    g_random_word_source=previous_random_source; g_random_model=g_random_tape_required=false;
    g_random_model_tape.clear(); g_random_model_exhausted=false;
    g_random_oracle_calls=g_random_native_calls=0;
    g_keyboard_state_source=previous_keyboard_source; g_keyboard_model=false;
    g_keyboard_traps=g_keyboard_native_polls=0;
    g_replay_strict_traps = g_diagnose_22a2_traps = g_tick_event_model = false;
    g_hud_model = g_jt051_model = g_sound_model = false;
    g_hud_runtime=nullptr; g_copybits_sink=nullptr; g_sound_runtime=nullptr; g_gameplay_input_traps=nullptr;
    printf("RESULT: %s -- secondary-tick replay; synthetic start, host/pixels/audio/persistence unverified\n",
           result==1 ? "DIFFERENT OR UNSUPPORTED" : "INCOMPLETE");
    return result;
}
