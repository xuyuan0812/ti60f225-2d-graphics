#include "joystick_step_bridge.h"
static void clear_step(JsBridge*s){s->prepared=s->consumed=0;}
void js_bridge_disarm(JsBridge*s){if(s){(void)jp_take(&s->policy,(JpSample){0});s->eligible=s->dx=s->dy=0;s->raw_directions=0;clear_step(s);}}
int js_bridge_init(JsBridge*s,UiBackend inner){
 if(!s||!inner.start||!inner.step||!inner.stop||!inner.retry)return 0;
 *s=(JsBridge){0};s->inner=inner;return jp_init(&s->policy,(JpConfig){128,128,48,32});
}
static int start(void*c,UiLaunch l){JsBridge*s=c;js_bridge_disarm(s);return s->inner.start(s->inner.context,l);}
static int retry(void*c){JsBridge*s=c;js_bridge_disarm(s);return s->inner.retry(s->inner.context);}
static void stop(void*c){JsBridge*s=c;js_bridge_disarm(s);s->inner.stop(s->inner.context);}
static int available(void*c){JsBridge*s=c;return s->inner.practice_menu_available?s->inner.practice_menu_available(s->inner.context):0;}
static int stress(void*c,int command){JsBridge*s=c;js_bridge_disarm(s);return s->inner.stress?s->inner.stress(s->inner.context,command):0;}
static UiOutcome step(void*c,UiGameInput in){
 JsBridge*s=c;
 if(!s->prepared||s->consumed)return UI_BACKEND_ERROR;
 s->consumed=1;
 if(s->eligible){
  /* Presence, not shell-filtered output: gated and opposed Dpad stay original. */
  if(!(s->raw_directions&(JP_LEFT|JP_RIGHT)))in.dx=s->dx;
  if(!(s->raw_directions&(JP_UP|JP_DOWN)))in.dy=s->dy;
 }
 return s->inner.step(s->inner.context,in);
}
UiBackend js_bridge_backend(JsBridge*s){return(UiBackend){.context=s,.start=start,.step=step,.retry=retry,.stop=stop,.practice_menu_available=available,.stress=stress};}
static int schema(const JsSnapshot*v){
 if(!v||v->digital.flags!=3u||(v->digital.live&3u)!=3u)return 0;
 if((v->digital.held|v->digital.pressed|v->digital.released)&0xffff0000u)return 0;
 if(v->digital.pressed&~v->digital.held&~v->digital.released)return 0;
 if(v->mode==0x41u)return !v->axes_valid&&v->rx==128&&v->ry==128&&v->lx==128&&v->ly==128;
 return (v->mode==0x73u||v->mode==0x79u)&&v->axes_valid==1u;
}
CrResult js_bridge_prepare(JsBridge*s,const UiShell*u,CrResult r,const JsSnapshot*v,int fresh_sample){
 if(!s||!u)return CR_UNSAFE;
 clear_step(s);
 if(r==CR_OBSERVED_RETIRED&&!schema(v))r=CR_UNSAFE;
 if(r!=CR_OBSERVED_RETIRED||u->state!=UI_PLAYING||u->event_neutral_required){
  js_bridge_disarm(s);s->prepared=1;return r;
 }
 if(fresh_sample){
 /* Only a real fresh snapshot with ALL raw buttons released may arm an axis
  * policy after loss/mode transition. Digital actions keep their own UI gates. */
 if((!s->policy.armed||s->policy.mode!=(uint8_t)v->mode)&&v->digital.held){
  js_bridge_disarm(s);s->prepared=1;return r;
 }
 JpOutput o=jp_take(&s->policy,(JpSample){1,(int)v->axes_valid,0,0,(uint8_t)v->mode,v->lx,v->ly});
 s->prepared=1;s->eligible=v->axes_valid&&o.analog_armed;
 s->dx=o.dx;s->dy=o.dy;s->raw_directions=v->digital.held&(JP_UP|JP_RIGHT|JP_DOWN|JP_LEFT);
 }
 s->prepared=1;return r;
}
void js_bridge_finish(JsBridge*s,const UiShell*u){
 if(!s)return;
 if(!u||u->state!=UI_PLAYING||u->event_neutral_required)js_bridge_disarm(s);
 else clear_step(s);
}
