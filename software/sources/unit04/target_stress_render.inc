/* Extra objects are captured inside the ordinary world's single queue. */
#include "target_stress_alpha_orb.inc"
static const char *stress_style_name(unsigned style){
 static const char*names[]={"ORB","TEARDROP","NEEDLE","DIAMOND","TYPE10","LASER","ORB A128 KEY"};
 return style<UI_STRESS_STYLE_COUNT?names[style]:"UNKNOWN";
}
static blt_result_t stress_actors(Paint*p,const UiStress*s){
 for(unsigned i=rr_index_next(&s->world,0);i<RR_CAPACITY;i=rr_index_next(&s->world,i+1)){
  const rr_actor*e=s->world.actors+i;++p->enemy_count;
  TRY(target_game_sprite(p->cpu,p->frame,&target_enemy_art,e->motion.world.x,e->motion.world.y));
 }return BLT_OK;
}
static blt_result_t stress_bullets(Paint*p,const UiStress*s,TargetBulletSizes*sizes,TargetEnemySizes*enemies){
 for(unsigned i=0;i<s->pool_count;i++){
  const rb_pool*b=&s->pools[i].native.base;if(!b->active_count_snapshot)continue;
  if(s->style!=UI_STRESS_LASER&&s->style!=UI_STRESS_ALPHA_ORB){TRY(frame_bullets(p,NULL,b,sizes,enemies));continue;}
  TargetBulletSizes*prior=target_game_bullet_size_sink;target_game_bullet_size_sink=sizes;
  TargetEnemySizes*before=target_enemy_size_sink;target_enemy_size_sink=enemies;blt_result_t rc=BLT_OK;
  for(unsigned k=campaign_bullet_index_next(b,0);k<RB_CAPACITY;k=campaign_bullet_index_next(b,k+1)){
   rb_vec at=b->bullets[k].position;
   if(s->style==UI_STRESS_ALPHA_ORB)
    rc=target_game_sprite_with_alpha(p->cpu,p->frame,&stress_alpha_orb_art,at.x,at.y,0,k,128,false);
   else{
    rl_rect beam={.center={at.x,at.y},.origin={at.x,at.y},.size={8,96},.angle=0};
    rc=target_game_laser_rect(p->cpu,p->frame,&beam,0xfd20);
   }
   if(rc!=BLT_OK)break;
  }
  target_game_bullet_size_sink=prior;target_enemy_size_sink=before;TRY(rc);
 }return BLT_OK;
}
typedef struct {unsigned enemies,active,refused,capacity,style,cycles,alpha;int pure,main,valid;unsigned perf_serial;} StressPanel;
static StressPanel stress_displayed[2];
static blt_result_t stress_panel(Paint*p,const UiGameAdapter*a){
 const UiStress*s=a->stress;unsigned side=p->frame==DEMO9_FRAME_B;
 StressPanel now={s->enemies,s->active,s->refused,s->capacity,s->style,s->cycles,
   target_focus_enabled()?TARGET_FOCUS_HW:target_focus_trial_state,
   (int)s->pure,a->launch.mode==UI_MAIN,1,target_live_perf_snapshot()->serial};
 if(p->retained&&!memcmp(&now,stress_displayed+side,sizeof now))return BLT_OK;
 char text[48];TRY(rect(p,0,0,127,176,0));
 TRY(label(p,8,4,s->pure?"PURE STRESS":now.main?"MAIN 1 STRESS":"BOSS STRESS LW205",0xffff));
#define STRESS_LINE(y,prefix,value) do{target_hud_decimal(text,sizeof text,prefix,value,0);TRY(label(p,8,y,text,0xffff));}while(0)
 STRESS_LINE(24,"ADD ENEMY ",s->enemies);STRESS_LINE(40,"ADD BULLET ",s->active);
 STRESS_LINE(56,"REFUSED ",s->refused);STRESS_LINE(72,"MAX ENEMY ",s->pure?UI_PURE_STRESS_ENEMIES:UI_STRESS_ENEMIES);
 TRY(label(p,8,88,stress_style_name(s->style),0x07ff));STRESS_LINE(104,"CAPACITY ",s->capacity);
 TRY(label(p,8,120,now.alpha==TARGET_FOCUS_HW?"ALPHA ALL HW":
   now.alpha==TARGET_FOCUS_REFUSED?"ALPHA REFUSED":"ALPHA ALL CPU",0x07ff));
 TRY(alpha_counts(p,136));
#undef STRESS_LINE
 stress_displayed[side]=now;return BLT_OK;
}
