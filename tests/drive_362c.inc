// JT059 / CODE 5 0x362C menu-cursor hit-test drive. Toolbox input/geometry
// behavior is modeled as an explicit host boundary; the 0x36DC renderer is
// skipped at entry and compared as an ordered composition boundary.
static bool menu_native_button(){cpp_menucursor_event(0xa974,{(uint32_t)g_menucursor_button});return g_menucursor_button;}
static void menu_native_mouse(int16_t* h,int16_t* v){*h=g_menucursor_mouse_h;*v=g_menucursor_mouse_v;cpp_menucursor_event(0xa972,{(uint16_t)*h,(uint16_t)*v});}
static bool menu_native_hit(int16_t h,int16_t v,int16_t top,int16_t left,int16_t bottom,int16_t right){
 const bool hit=menucursor_hit(h,v,top,left,bottom,right);
 cpp_menucursor_event(0xa8ad,{(uint16_t)h,(uint16_t)v,(uint16_t)top,(uint16_t)left,(uint16_t)bottom,(uint16_t)right,(uint32_t)hit});
 return hit;
}
static void menu_native_render(int16_t item){cpp_menucursor_event(0xc001,{(uint16_t)item});}
static const MenuCursorRuntime kMenuCursorHarnessRuntime{menu_native_button,menu_native_mouse,menu_native_hit,menu_native_render};

static int drive_menu_cursor_hit_test(){
 if(!load_code("resources/code/CODE_5.bin",CODE_BASE_5)) return 1;
 g_menucursor_model=true;g_menu_cursor_runtime=&kMenuCursorHarnessRuntime;
 int failures=0,cases=0,render_cases=0,button_up_cases=0;unsigned render_mask=0;
 auto trial=[&](bool button,int16_t mouse_h,int16_t mouse_v,
                uint16_t left,uint16_t top,uint16_t right,uint16_t bottom,
                uint16_t current,bool verbose){
  cases++;reset_cpp();
  uint8_t input[A5_SIZE]={},output[A5_SIZE]={};
  auto seed=[&](int32_t off,int width,uint32_t value){apply_seed({off,width,value},input);};
  seed(-0x2e08,2,left);seed(-0x2e0a,2,top);seed(-0x2e04,2,right);seed(-0x2e06,2,bottom);
  seed(-0x1364,2,current);
  for(int i=0;i<A5_SIZE;i++) wb(A5_BASE-A5_SIZE+i,input[i]);
  g_menucursor_button=button;g_menucursor_mouse_h=mouse_h;g_menucursor_mouse_v=mouse_v;
  g_oracle_menucursor_events.clear();g_cpp_menucursor_events.clear();g_replay_unmodeled_traps=0;
  m68k_write_memory_32(STACK_TOP,SENTINEL);m68k_write_memory_32(STACK_TOP+4,0xabcdef01);
  m68k_pulse_reset();m68k_set_reg(M68K_REG_A5,A5_BASE);m68k_set_reg(M68K_REG_SP,STACK_TOP);
  m68k_set_reg(M68K_REG_D4,0x44444444);m68k_set_reg(M68K_REG_D5,0x55555555);
  m68k_set_reg(M68K_REG_D6,0x66666666);m68k_set_reg(M68K_REG_D7,0x77777777);
  m68k_set_reg(M68K_REG_A6,0x66664444);m68k_set_reg(M68K_REG_PC,CODE_BASE_5+0x362c);
  bool returned=false;
  for(int step=0;step<8000;step++) {
   const uint32_t pc=m68k_get_reg(nullptr,M68K_REG_PC);
   if(pc==SENTINEL){returned=true;break;}
   if(pc==CODE_BASE_5+0x36dc) {
    oracle_menucursor_event(0xc001,{m68k_read_memory_16(A5_BASE-0x1364)});
    const uint32_t sp=m68k_get_reg(nullptr,M68K_REG_SP);
    m68k_set_reg(M68K_REG_PC,m68k_read_memory_32(sp));m68k_set_reg(M68K_REG_SP,sp+4);continue;
   }
   m68k_execute(1);if(g_replay_unmodeled_traps) break;
  }
  for(int i=0;i<A5_SIZE;i++) g_a5.raw[i]=input[i];
  func_jt059();
  bool same=returned&&!g_replay_unmodeled_traps&&g_oracle_menucursor_events==g_cpp_menucursor_events&&
   m68k_get_reg(nullptr,M68K_REG_SP)==STACK_TOP+4&&m68k_get_reg(nullptr,M68K_REG_D4)==0x44444444&&
   m68k_get_reg(nullptr,M68K_REG_D5)==0x55555555&&m68k_get_reg(nullptr,M68K_REG_D6)==0x66666666&&
   m68k_get_reg(nullptr,M68K_REG_D7)==0x77777777;
  for(int i=0;i<A5_SIZE&&same;i++) if(rb(A5_BASE-A5_SIZE+i)!=g_a5.raw[i]) same=false;
  const bool rendered=std::any_of(g_oracle_menucursor_events.begin(),g_oracle_menucursor_events.end(),[](const PauseEvent& e){return !e.values.empty()&&e.values[0]==0xc001;});
  if(rendered){render_cases++;for(const PauseEvent& e:g_oracle_menucursor_events) if(e.values.size()>=2&&e.values[0]==0xc001) render_mask|=1u<<(e.values[1]-1);}if(!button)button_up_cases++;
  if(!same){
   if(failures<8){
    printf("DIFF menu-cursor case=%d ret=%d events=%d/%d sp=%08X unmodeled=%u\n",cases,returned,
     (int)g_oracle_menucursor_events.size(),(int)g_cpp_menucursor_events.size(),
     (uint32_t)m68k_get_reg(nullptr,M68K_REG_SP),g_replay_unmodeled_traps);
    const size_t n=std::min(g_oracle_menucursor_events.size(),g_cpp_menucursor_events.size());
    for(size_t e=0;e<n;e++) if(!(g_oracle_menucursor_events[e]==g_cpp_menucursor_events[e])){
     printf("  event %d oracle:",(int)e);for(uint32_t v:g_oracle_menucursor_events[e].values)printf(" %x",v);
     printf(" cpp:");for(uint32_t v:g_cpp_menucursor_events[e].values)printf(" %x",v);printf("\n");break;
    }
    if(g_oracle_menucursor_events==g_cpp_menucursor_events)
     for(int z=0;z<A5_SIZE;z++) if(rb(A5_BASE-A5_SIZE+z)!=g_a5.raw[z]){printf("  first A5 byte %x original=%02x native=%02x\n",z,rb(A5_BASE-A5_SIZE+z),g_a5.raw[z]);break;}
   }
   failures++;
  }
  (void)verbose;
 };
 // 640x480 geometry: rows are left 470/right 526, tops 277/300/323/346, height 19.
 trial(false,480,280,0,0,640,480,0,true);
 trial(true,470,277,0,0,640,480,0,true);
 trial(true,480,300,0,0,640,480,0,true);
 trial(true,525,364,0,0,640,480,0,true);
 trial(true,526,280,0,0,640,480,0,true);
 trial(true,480,280,0,0,640,480,1,true);
 trial(true,-1,-1,0xffd0,0xffc0,640,480,0,true);
 // Purposeful row/boundary coverage: all four rows, both Button gate arms,
 // left/right and bottom-exclusive edges, the inter-row gaps, and unchanged
 // current-item suppression.
 trial(true,480,323,0,0,640,480,0,true);   // row 3 hit
 trial(false,480,323,0,0,640,480,0,true);  // Button-up suppresses a row hit
 trial(true,469,323,0,0,640,480,0,true);   // left edge is exclusive outside
 trial(true,480,296,0,0,640,480,0,true);   // row 1 bottom edge excluded
 trial(true,480,319,0,0,640,480,0,true);   // row 2 bottom edge excluded
 trial(true,480,342,0,0,640,480,0,true);   // row 3 bottom edge excluded
 trial(true,480,365,0,0,640,480,0,true);   // row 4 bottom edge excluded
 trial(true,480,323,0,0,640,480,3,true);   // unchanged current item suppressed
 uint32_t x=0x362c01;
 for(int i=0;i<57;i++){
  x=x*1664525u+1013904223u;const int16_t mh=(int16_t)(x>>16);
  x=x*1664525u+1013904223u;const int16_t mv=(int16_t)(x>>16);
  x=x*1664525u+1013904223u;const uint16_t l=(uint16_t)(x>>20),t=(uint16_t)(x>>8);
  x=x*1664525u+1013904223u;const uint16_t r=(uint16_t)(x>>20),b=(uint16_t)(x>>8);
  trial((x&1)!=0,mh,mv,l,t,r,b,(uint16_t)(x%6),false);
 }
 printf("JT059 menu cursor hit-test: %d cases, %d render cases, %d button-up cases, render mask %x, %d failures\n",cases,render_cases,button_up_cases,render_mask,failures);
 printf("JT059 comparison: Button gate, GetMouse point, four PtInRect rectangle probes, current-item guard/A5 store, ordered 0x36DC boundary, complete A5, original ABI preservation\n");
 g_menucursor_model=false;g_menu_cursor_runtime=nullptr;g_replay_unmodeled_traps=0;
 if(render_mask!=0xf||button_up_cases<2){printf("JT059 coverage incomplete: render mask %x button-up %d\n",render_mask,button_up_cases);failures++;}
 return failures;
}
