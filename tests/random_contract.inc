// Original JT084 and original CODE 1 arithmetic helpers execute unpatched.
static int drive_jt084_random() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks();
    g_random_model = true; g_random_word_source = random_model_word;
    int failures = 0, trials = 0;
    auto trial = [&](int16_t low, int16_t high, uint16_t raw) {
        uint8_t input[A5_SIZE], output[A5_SIZE];
        for(int i=0;i<A5_SIZE;i++) input[i]=(uint8_t)(i*17+raw);
        memcpy(g_a5.raw.data(),input,A5_SIZE);
        g_random_model_word = raw;
        g_random_oracle_calls = g_random_native_calls = 0;
        int16_t original = 0;
        const bool returned = run_oracle_leaf(CODE_BASE,0x1fde,low,high,input,output,
            &original,0,true,0x89abcdefu);
        const bool balanced = m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        const bool preserved = m68k_get_reg(nullptr,M68K_REG_D6)==0x89abcdefu;
        const int16_t native = func_jt084(low,high);
        if(!returned || !balanced || !preserved || original!=native ||
           memcmp(input,output,A5_SIZE)!=0 || memcmp(input,g_a5.raw.data(),A5_SIZE)!=0 ||
           g_random_oracle_calls!=1 || g_random_native_calls!=1) {
            if(failures<10) printf("DIFF JT084 low=%d high=%d raw=%u original=%d native=%d returned=%d stack=%d D6=%d calls=%u/%u\n",
                low,high,raw,original,native,returned,balanced,preserved,
                g_random_oracle_calls,g_random_native_calls);
            failures++;
        }
        trials++;
    };
    const int16_t bounds[] = {-32768,-32767,-100,-1,0,1,2,100,32766,32767};
    const uint16_t samples[] = {0,1,2,255,256,16383,16384,32767,32768,32769,65534,65535};
    for(int16_t low:bounds) for(int16_t high:bounds) for(uint16_t raw:samples) trial(low,high,raw);
    uint32_t sample_state=0x84a861u;
    auto next = [&]() { sample_state=sample_state*1664525u+1013904223u; return (uint16_t)(sample_state>>16); };
    for(int i=0;i<2000;i++) {
        const int16_t low=(int16_t)next(), high=(int16_t)next();
        trial(low,high,next());
    }
    // Independent checkpoints prevent two identically wrong range adapters.
    g_random_model_word=65535;
    if(func_jt084(0,100)!=99 || func_jt084(0,-1)!=-1) failures++;
    g_random_word_source=nullptr; g_random_model=false;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("JT084 raw-WORD contract: %d scenarios, %d failures; seed/stream unverified\n",trials,failures);
    return failures;
}

// Exercise an actual gameplay caller with independent raw-WORD tape cursors.
static int drive_099e_random() {
    const uint32_t incoming_d6=m68k_get_reg(nullptr,M68K_REG_D6);
    install_a5_jumptable_thunks();
    g_random_model=true; g_random_word_source=random_model_word;
    int failures=0,trials=0;
    auto trial=[&](int16_t width,int16_t height,unsigned occupied,int16_t param,
                   const std::vector<uint16_t>& values,int checkpoint=0) {
        uint8_t input[A5_SIZE],output[A5_SIZE];
        for(int i=0;i<A5_SIZE;i++) input[i]=(uint8_t)(i*19+trials);
        be_seed16(input,-0x2e08,0); be_seed16(input,-0x2e0a,0);
        be_seed16(input,-0x2e04,width); be_seed16(input,-0x2e06,height);
        be_seed8(input,-0x15dc+0x18,occupied&1 ? 1 : 0);
        be_seed8(input,-0x15dc+0x2a+0x18,occupied&2 ? 1 : 0);
        memcpy(g_a5.raw.data(),input,A5_SIZE);
        g_random_model_tape=values; g_random_model_exhausted=false;
        g_random_oracle_calls=g_random_native_calls=0;
        const bool returned=run_oracle_leaf(CODE_BASE,0x099e,param,0,input,output,nullptr,
            0,false,0x84a861u);
        const bool balanced=m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4;
        bool native_returned=true;
        try { func_seg8_0x099E(param); }
        catch(const std::out_of_range&) { native_returned=false; }
        const unsigned expected_calls=occupied==3 ? 0 : param==0 ? 3 : 2;
        bool same=returned && native_returned && balanced && !g_random_model_exhausted &&
            m68k_get_reg(nullptr,M68K_REG_D6)==0x84a861u &&
            g_random_oracle_calls==expected_calls && g_random_native_calls==expected_calls &&
            memcmp(output,g_a5.raw.data(),A5_SIZE)==0;
        if(checkpoint) {
            const int32_t base=-0x15dc+0x2a;
            const uint32_t expected_x=checkpoint==3 ? 65516 : 340;
            const uint32_t expected_y=checkpoint==1 ? 164 : checkpoint==2 ? 32780 : 48;
            same=same && g_a5.read32(base)==expected_x && g_a5.read32(base+4)==expected_y &&
                g_a5.read8(base+0x18)==1 && g_a5.read8(-0x15dc+0x18)==0;
        }
        if(!same) {
            if(failures<8) {
                printf("DIFF 099E width=%d height=%d occupied=%u param=%d calls=%u/%u expected=%u\n",
                    width,height,occupied,param,g_random_oracle_calls,g_random_native_calls,expected_calls);
                for(int i=0;i<A5_SIZE;i++) if(output[i]!=g_a5.raw[i]) {
                    printf(" first A5 difference @%+d original=%02x native=%02x\n",i-A5_SIZE,output[i],g_a5.raw[i]); break;
                }
            }
            failures++;
        }
        trials++;
    };
    const int16_t dimensions[]={-32768,-1,0,1,63,64,65,360,32767};
    const std::vector<uint16_t> tapes[]={{0,0,0},{65535,32768,1},{1,65535,32768},{32768,1,65535}};
    for(int16_t width:dimensions) for(int16_t height:dimensions)
        for(unsigned occupied=0;occupied<4;occupied++) for(int16_t param:{0,1,-1})
            for(const auto& tape:tapes) trial(width,height,occupied,param,tape);
    uint32_t fixture_state=0x099ea861u;
    auto next=[&]() { fixture_state=fixture_state*1664525u+1013904223u; return (uint16_t)(fixture_state>>16); };
    for(int i=0;i<512;i++) {
        const int16_t width=(int16_t)next(),height=(int16_t)next();
        const unsigned occupied=next()&3;
        const int16_t param=(next()&1) ? 0 : 1;
        const std::vector<uint16_t> tape={next(),next(),next()};
        trial(width,height,occupied,param,tape);
    }
    trial(360,296,0,0,{1,65535,32768},1);
    trial(360,-1,0,0,{1,65535,32768},2);
    trial(-1,360,0,0,{1,65535,1},3);
    g_random_model_tape.clear(); g_random_model_exhausted=false;
    g_random_word_source=nullptr; g_random_model=false;
    m68k_set_reg(M68K_REG_D6,incoming_d6);
    printf("099E Random caller: %d scenarios, %d failures; seed/stream unverified\n",trials,failures);
    return failures;
}
