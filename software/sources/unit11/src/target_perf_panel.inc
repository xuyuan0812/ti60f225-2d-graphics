extern volatile uint32_t target_render_fps_x10;
/* Right-side HUD: publication is frozen throughout a paint, including serviced
 * waits. All phase times use ms per presented frame; rates use events/second. */
#pragma GCC push_options
#pragma GCC optimize ("Os")
static void perf_decimal(char *text,size_t cap,const char *prefix,uint32_t x10,int valid)
{
 TargetHudWriter w={text,cap,0};
 if(valid&&x10<=999999){
  w.used=target_hud_decimal(text,cap,prefix,(unsigned)(x10/10),0);
  target_hud_put(&w,'.');target_hud_put(&w,(char)('0'+x10%10));
 }else{
  while(*prefix)target_hud_put(&w,*prefix++);
  const char *value=valid?"OVER":"--";
  while(*value)target_hud_put(&w,*value++);
 }
 if(cap)text[w.used<cap?w.used:cap-1]='\0';
}
static blt_result_t perf_panel(Paint *p)
{
 if(!target_live_perf_enabled())return BLT_OK;
 const TargetPerfHudSnapshot *s=target_live_perf_snapshot();
 if(p->retained&&p->prior&&p->prior->perf_serial==s->serial)return BLT_OK;
 uint64_t began=demo9_ticks();
 char text[24];int valid=s->state==TARGET_PERF_VALID;
 TRY(rect(p,520,20,112,176,0));
 TRY(label(p,520,24,"FPS / MS",0xffff));
 const char *prefix[]={"RENDER ","PRESENT ","LOGIC HZ ","LOGIC ","DRAW ","WAIT ","MAX GAP "};
 uint64_t gap=s->clock_hz&&s->max_gap_ticks<=(uint64_t)s->clock_hz*100?
  (s->max_gap_ticks*10000+s->clock_hz/2)/s->clock_hz:UINT64_MAX;
 uint32_t values[]={target_render_fps_x10,s->fps_x10,s->logic_hz_x10,(s->logic_us+50)/100,
  (s->draw_us+50)/100,(s->wait_us+50)/100,gap<=999999?(uint32_t)gap:UINT32_MAX};
 for(unsigned i=0;i<7;i++){
  perf_decimal(text,sizeof text,prefix[i],values[i],valid);
  TRY(label(p,520,40+(int)i*12,text,0xffff));
 }
 target_hud_decimal(text,sizeof text,"POOL ACTIVE ",s->bullets,0);
 TRY(label(p,520,124,text,0xffff));
 target_hud_tick(text,sizeof text,s->tick);
 TRY(label(p,520,136,text,0xffff));
 target_hud_decimal(text,sizeof text,"DEBT ",s->debt,0);
 TRY(label(p,520,148,text,0xffff));
 TRY(label(p,520,160,s->path==TARGET_PERF_PATH_CPU?"PATH CPU":
  s->path==TARGET_PERF_PATH_CPU_HW?"PATH CPU/HW":"PATH --",0xffff));
 TRY(label(p,520,172,s->alpha==TARGET_PERF_ALPHA_HW?"ALPHA ALL HW":
  s->alpha==TARGET_PERF_ALPHA_REFUSED?"ALPHA REFUSED":"ALPHA ALL CPU",0xffff));
 TRY(label(p,520,184,valid?"WINDOW 1S":
  s->state==TARGET_PERF_STALE?"STALE":"MEASURING",0xffff));
 target_render_profile_ticks[8]+=demo9_ticks()-began;
 return BLT_OK;
}
#pragma GCC pop_options
