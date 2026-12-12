// Native SDL-state -> GetKeys -> A5 serialization, and original JT085.
#include <SDL_scancode.h>
extern "C" void GetKeys(uint32_t km[4]);
static unsigned g_keyboard_native_polls=0;
static uint8_t g_keyboard_scancodes[512] = {};
static constexpr std::pair<int,int> kKeyboardFixtureKeys[]={
        {0x00,SDL_SCANCODE_A},{0x01,SDL_SCANCODE_S},{0x04,SDL_SCANCODE_H},
        {0x09,SDL_SCANCODE_V},{0x0e,SDL_SCANCODE_E},{0x0f,SDL_SCANCODE_R},
        {0x24,SDL_SCANCODE_RETURN},{0x2d,SDL_SCANCODE_N},{0x31,SDL_SCANCODE_SPACE},
        {0x35,SDL_SCANCODE_ESCAPE},{0x7b,SDL_SCANCODE_LEFT},{0x7c,SDL_SCANCODE_RIGHT},
        {0x7d,SDL_SCANCODE_DOWN},{0x7e,SDL_SCANCODE_UP}};
static const uint8_t* keyboard_fixture(int* count) {
    if(!g_keyboard_tape.empty()) {
        const auto& entry = g_keyboard_tape[
            std::min(g_keyboard_tape_pos, g_keyboard_tape.size() - 1)];
        memset(g_keyboard_scancodes,0,sizeof(g_keyboard_scancodes));
        for(int key=0;key<128;key++) if((entry[key/8]>>(key&7))&1) {
            for(const auto& binding:kKeyboardFixtureKeys) if(binding.first==key) {
                g_keyboard_scancodes[binding.second]=1; break;
            }
        }
        g_keyboard_tape_pos++;
    }
    g_keyboard_native_polls++; *count=512; return g_keyboard_scancodes;
}
static bool prepare_keyboard_fixture(const uint8_t keymap[16]) {
    memset(g_keyboard_scancodes,0,sizeof(g_keyboard_scancodes));
    memcpy(g_keyboard_expected,keymap,16);
    for(int key=0;key<128;key++) if((keymap[key/8]>>(key&7))&1) {
        bool mapped=false;
        for(const auto& binding:kKeyboardFixtureKeys) if(binding.first==key) {
            g_keyboard_scancodes[binding.second]=1; mapped=true; break;
        }
        if(!mapped) return false;
    }
    return true;
}
static bool oracle_keyboard_capture(const uint8_t* input,uint8_t* output) {
    for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,input[i]);
    g_keyboard_traps=0;
    m68k_pulse_reset(); m68k_set_reg(M68K_REG_A5,A5_BASE);
    m68k_set_reg(M68K_REG_SP,STACK_TOP); m68k_set_reg(M68K_REG_PC,CODE_BASE+0x36b8);
    bool reached=false;
    for(int n=0;n<100;n++) { m68k_execute(1);
        if(m68k_get_reg(nullptr,M68K_REG_PC)==CODE_BASE+0x36be) { reached=true; break; }
        if(g_replay_unmodeled_traps) break;
    }
    for(int i=0;i<A5_SIZE;i++) output[i]=rb(A5_BASE-A5_SIZE+i);
    return reached && g_keyboard_traps==1 && !g_replay_unmodeled_traps &&
        m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP;
}
static int drive_keyboard_contract() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    const auto previous_source=g_keyboard_state_source;
    g_keyboard_state_source=keyboard_fixture;
    g_keyboard_model=g_replay_strict_traps=true;
    // Explicit fixture mapping: this proves serialization, not keyboard layout.
    int failures=0,cases=0,store_failures=0;
    for(int fixture=0;fixture<18;fixture++) {
        memset(g_keyboard_scancodes,0,sizeof(g_keyboard_scancodes));
        memset(g_keyboard_expected,0,16);
        for(int i=0;i<14;i++) {
            const bool pressed=fixture==i || fixture==15 || (fixture==16 && i%2==0) || (fixture==17 && i%2==1);
            if(pressed) { g_keyboard_scancodes[kKeyboardFixtureKeys[i].second]=1;
                g_keyboard_expected[kKeyboardFixtureKeys[i].first/8] |= uint8_t(1u<<(kKeyboardFixtureKeys[i].first&7)); }
        }
        reset_cpp(); g_keyboard_native_polls=0;
        for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=(uint8_t)(i*19+fixture);
        uint8_t input[A5_SIZE],output[A5_SIZE]; memcpy(input,g_a5.raw.data(),A5_SIZE);
        g_replay_unmodeled_traps=0;
        const bool reached=oracle_keyboard_capture(input,output);
        uint32_t captured[4]; GetKeys(captured); Mac_CaptureGameplayKeyMap();
        const bool stored=reached && g_keyboard_traps==1 && !g_replay_unmodeled_traps &&
            m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP &&
            memcmp(captured,g_keyboard_expected,16)==0 &&
            memcmp(output,g_a5.raw.data(),A5_SIZE)==0;
        if(!stored) { store_failures++; if(store_failures<4) printf("DIFF keyboard fixture=%d native/A5 byte serialization\n",fixture); }
        uint8_t captured_a5[A5_SIZE]; memcpy(captured_a5,g_a5.raw.data(),A5_SIZE);
        for(uint16_t key=0;key<128;key++) {
            int16_t oracle=0; g_keyboard_traps=g_replay_unmodeled_traps=0;
            const bool returned=run_oracle_leaf(CODE_BASE,0x2050,key,0,input,output,&oracle,0,false,0x085a976u);
            const bool expected=(g_keyboard_expected[key/8]>>(key&7))&1;
            const bool native=func_jt085(key);
            const bool from_a5=(g_a5.read8(A5World::kKeyboardState+key/8)>>(key&7))&1;
            const bool same=returned && g_keyboard_traps==1 && !g_replay_unmodeled_traps &&
                m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4 &&
                memcmp(input,output,A5_SIZE)==0 &&
                memcmp(captured_a5,g_a5.raw.data(),A5_SIZE)==0 &&
                m68k_get_reg(nullptr,M68K_REG_D6)==0x085a976u && ((oracle&1)!=0)==expected && native==expected && from_a5==expected;
            if(!same) { failures++; if(failures<4) printf("DIFF keyboard fixture=%d key=%u\n",fixture,key); }
            cases++;
        }
        if(g_keyboard_native_polls!=130) failures++;
    }
    g_keyboard_state_source=previous_source; g_keyboard_model=g_replay_strict_traps=false;
    g_keyboard_traps=g_replay_unmodeled_traps=0; m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("Keyboard byte contract: %d polls, %d capture fixtures, %d failures; host event delivery unverified\n",cases,18,failures+store_failures);
    return failures+store_failures;
}
