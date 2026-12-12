// Original CODE executes in Musashi; its declared SANE trap uses SoftFloat.
// Native trap effects use MacSaneStartupMath. Neither executes SANE ROM code.
extern "C" int startup_sane_ieee(unsigned short,const unsigned char*,unsigned,
                                  unsigned char*,unsigned,unsigned short*);
static bool g_startup_sane=false;
static uint16_t g_startup_sane_environment[2];
struct StartupSaneEvent {
    uint16_t selector,before,after;
    std::vector<uint8_t> source,destination,output;
};
static std::vector<StartupSaneEvent> g_startup_sane_events[2];
static uint32_t sane_checkpoint_pc(uint16_t selector) {
    switch(selector) {
    case 0x200e:return 0x400fc;case 0x1004:return 0x4010a;case 0x2006:return 0x40118;
    case 0x0016:return 0x40122;case 0x2010:return 0x40130;
    default:throw std::runtime_error("Unexpected startup SANE checkpoint selector");
    }
}
static std::string startup_sane_difference(size_t count) {
    if(g_startup_sane_events[0].size()!=count) return "sane.calls";
    for(size_t i=0;i<count;++i) {
        const auto& o=g_startup_sane_events[1][i];const auto& n=g_startup_sane_events[0][i];
        const std::string prefix="sane["+std::to_string(i)+"].";
        if(o.selector!=n.selector) return prefix+"selector";
        if(o.before!=n.before) return prefix+"environment.before";
        if(o.source!=n.source) return prefix+"source";
        // Conversion destinations are fully overwritten, not input operands.
        // Their prior dead-frame bytes differ between compiler stack layouts.
        if(o.selector!=0x200e && o.selector!=0x2010 && o.destination!=n.destination)
            return prefix+"destination.before";
        for(size_t j=0;j<o.output.size();++j) if(o.output[j]!=n.output[j])
            return prefix+"output.byte["+std::to_string(j)+"]";
        if(o.after!=n.after) return prefix+"environment.after";
    }
    return {};
}
static void startup_sane_effect(bool oracle,const std::vector<uint32_t>& args) {
    const unsigned side=oracle ? 1:0;const uint16_t selector=(uint16_t)args[0];
    const unsigned input_width=selector==0x200e || selector==0x2006 ? 2:
        selector==0x1004 ? 4:selector==0x0016 ? 0:10;
    const unsigned output_width=selector==0x2010 ? 2:10;
    const uint32_t destination=selector==0x0016 ? args[1]:args[2];
    StartupSaneEvent event{selector,g_startup_sane_environment[side],0,{},{},{}};
    for(unsigned i=0;i<input_width;++i) event.source.push_back((uint8_t)startup_read(oracle,args[1]+i,1));
    for(unsigned i=0;i<output_width;++i) event.destination.push_back((uint8_t)startup_read(oracle,destination+i,1));
    auto output=event.destination;auto environment=event.before;
    if(oracle) {
        if(!startup_sane_ieee(selector,event.source.data(),input_width,output.data(),output_width,&environment))
            throw std::runtime_error("Unsupported declared SANE numeric oracle input");
    } else {
        auto source=event.source;
        if(g_startup_fault==31 && selector==0x1004) source={0x3f,0x80,0,0};
        if(g_startup_fault==32 && selector==0x2006) ++source[1];
        const auto result=MacSaneStartupMath::calculate(selector,source,output,environment);
        std::copy_n(result.bytes.begin(),output_width,output.begin());environment=result.environment;
        if(g_startup_fault==33 && selector==0x0016) output=event.destination;
        if(g_startup_fault==34 && selector==0x2010) ++output[1];
        if(g_startup_fault==35 && selector==0x2006) environment&=~0x1000;
    }
    for(unsigned i=0;i<output_width;++i) {
        const uint8_t stored=!oracle && g_startup_fault==30 && selector==0x200e && i==9 ? output[i]^1:output[i];
        startup_write(oracle,destination+i,stored,1);
    }
    g_startup_sane_environment[side]=environment;
    // Observe committed live storage, so a lost/misdirected store cannot be
    // hidden by an otherwise correct calculated result in the event journal.
    for(unsigned i=0;i<output_width;++i) event.output.push_back((uint8_t)startup_read(oracle,destination+i,1));
    event.after=g_startup_sane_environment[side];g_startup_sane_events[side].push_back(std::move(event));
}

static int drive_startup_sane_numeric() {
    int failures=0,operations=0,guards=0;
    const auto operation=[&](uint16_t selector,std::span<const uint8_t> source,
                             std::array<uint8_t,10>& bytes,uint16_t& env) {
        auto gold=bytes;auto gold_env=env;const unsigned width=selector==0x2010 ? 2:10;
        const bool accepted=startup_sane_ieee(selector,source.data(),(unsigned)source.size(),gold.data(),width,&gold_env);
        bool native_accepted=true;MacSaneStartupMath::Result result{};
        try {result=MacSaneStartupMath::calculate(selector,source,{bytes.data(),width},env);}
        catch(const std::runtime_error&) {native_accepted=false;}
        bool mismatch=accepted!=native_accepted ||
            !std::equal(gold.begin()+width,gold.end(),bytes.begin()+width);
        if(!accepted) mismatch|=gold!=bytes || gold_env!=env;
        if(accepted && native_accepted) {
            mismatch|=gold_env!=result.environment || !std::equal(gold.begin(),gold.begin()+width,result.bytes.begin());
            std::copy_n(result.bytes.begin(),width,bytes.begin());env=result.environment;
        } else if(!accepted && !native_accepted) ++guards;
        if(mismatch && failures++<8) printf("DIFF SANE selector=%04X env=%04X oracle=%d native=%d\n",selector,env,accepted,native_accepted);
        ++operations;return accepted && native_accepted;
    };
    const auto pipeline=[&](int16_t value,uint32_t multiplier,int16_t divisor,uint16_t initial,bool identity) {
        std::array<uint8_t,10> bytes;bytes.fill(0xa7);uint16_t env=initial;
        const std::array<uint8_t,2> word{(uint8_t)((uint16_t)value>>8),(uint8_t)value};
        const std::array<uint8_t,4> single{(uint8_t)(multiplier>>24),(uint8_t)(multiplier>>16),(uint8_t)(multiplier>>8),(uint8_t)multiplier};
        const std::array<uint8_t,2> denominator{(uint8_t)((uint16_t)divisor>>8),(uint8_t)divisor};
        if(!operation(0x200e,word,bytes,env) || !operation(0x1004,single,bytes,env) ||
           !operation(0x2006,denominator,bytes,env) || !operation(0x0016,{},bytes,env) ||
           !operation(0x2010,bytes,bytes,env)) return;
        if(identity) {
            const int16_t actual=(int16_t)((bytes[0]<<8)|bytes[1]);
            const uint16_t expected_env=initial|(value%242 ? 0x1000:0);
            if((actual!=value/242 || env!=expected_env) && failures++<8)
                printf("DIFF SANE integer identity value=%d result=%d env=%04X\n",value,actual,env);
        }
    };
    for(unsigned word=0;word<65536;++word)
        pipeline((int16_t)word,0x3f000000,121,(uint16_t)((word%4)*0x2000|(word&16 ? 0x0800:0)),true);
    const int16_t numerators[]={-16384,-16383,-243,-242,-241,-1,0,1,241,242,243,16383};
    const int16_t divisors[]={1,2,3,7,121,32767,-32768,-121,-1};
    const uint32_t factors[]={0xc0000000,0xbf000000,0x3f000000,0x3f800000,0x40000000};
    for(auto n:numerators) for(auto d:divisors) for(auto f:factors) for(unsigned mode=0;mode<4;++mode)
        pipeline(n,f,d,(uint16_t)(mode*0x2000|0x0100),false);
    // FX2I rounding is tested directly before FTRUNC can erase fractions.
    for(int16_t value:{-32767,-7,-5,-3,-1,0,1,3,5,7,32767}) for(unsigned mode=0;mode<4;++mode) {
        std::array<uint8_t,10> bytes{};uint16_t env=(uint16_t)(mode*0x2000);
        const std::array<uint8_t,2> word{(uint8_t)((uint16_t)value>>8),(uint8_t)value};
        const std::array<uint8_t,4> half{0x3f,0,0,0};
        operation(0x200e,word,bytes,env);operation(0x1004,half,bytes,env);operation(0x2010,bytes,bytes,env);
    }
    // Unsupported inputs must leave caller destination/environment intact.
    for(unsigned kind=0;kind<20;++kind) {
        std::array<uint8_t,10> bytes{0x3f,0xff,0x80,0,0,0,0,0,0,0};
        std::vector<uint8_t> source{0,121};uint16_t env=0,selector=0x2006;
        if(kind==0) selector=0xffff;
        else if(kind==1) source.resize(1);
        else if(kind==2) source={0,0};
        else if(kind<11) env=(uint16_t)(1u<<(kind-3));
        else if(kind==11) env=0x8000;
        else if(kind==12) {bytes[0]=0;bytes[1]=0;}
        else if(kind==13) {bytes[0]=0x7f;bytes[1]=0xff;}
        else if(kind==14) bytes[2]=0x40;
        else if(kind<19) {selector=0x1004;source={0x3f,0,0,1};
            if(kind==16) source={0,0,0,0};if(kind==17) source={0x7f,0x80,0,0};if(kind==18) source={0x7f,0xc0,0,0};}
        else {selector=0x2010;bytes[0]=0x40;bytes[1]=0x0e;source.assign(bytes.begin(),bytes.end());}
        const auto before=bytes;const auto before_env=env;
        if(operation(selector,source,bytes,env) || bytes!=before || env!=before_env) ++failures;
    }
    {std::array<uint8_t,10> bytes{0x3f,0xff,0x80,0,0,0,0,0,0,0};uint16_t env=0;
        const std::array<uint8_t,99> source{};
        if(operation(0xffff,source,bytes,env)) ++failures;}
    // Normal/subnormal transitions, exact and inexact underflow, overflow,
    // huge integral values, tiny directed integer conversions and signed zero.
    for(unsigned kind=0;kind<17;++kind) for(unsigned mode=0;mode<4;++mode) {
        std::array<uint8_t,10> bytes{0,1,0x80,0,0,0,0,0,0,0};
        uint16_t env=(uint16_t)(mode*0x2000|0x0100),selector=0x2006;
        std::vector<uint8_t> source{0,2};
        if(kind==1 || kind==3 || kind==5 || kind==8 || kind==9 || kind==16) {
            selector=0x1004;source={0x3f,0,0,0};
        }
        if(kind==2 || kind==3) bytes[9]=1;
        if(kind==4 || kind==5) bytes[1]=2;
        if(kind==6) {bytes[0]=0x80;source={0xff,0xfe};}
        if(kind>=7 && kind<=11) {
            bytes={0x7f,0xfe,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff};
            if(kind==7) source={0,1};
            if(kind==8) source={0x40,0,0,0};
            if(kind==9) source={0x3f,0x80,0,0};
            if(kind==10) source={0xff,0xff};
            if(kind==11) {selector=0x0016;source.clear();}
        }
        if(kind==12 || kind==13) {selector=0x0016;source.clear();if(kind==13) bytes[0]=0x80;}
        if(kind==14 || kind==15) {selector=0x2010;if(kind==15) bytes[0]=0x80;source.assign(bytes.begin(),bytes.end());}
        if(kind==16) {bytes.fill(0);bytes[0]=0x80;source={0xc0,0,0,0};}
        const bool expected=kind!=0 && kind!=1 && kind!=2 && kind!=3 && kind!=6 && kind!=8;
        if(operation(selector,source,bytes,env)!=expected) ++failures;
    }
    printf("SANE startup arithmetic: 65536 WORD pipelines, 2160 edge pipelines, 44 direct rounding cases, 68 exponent-boundary cases, %d operations, %d guarded inputs, %d failures\n",operations,guards,failures);
    return failures;
}
