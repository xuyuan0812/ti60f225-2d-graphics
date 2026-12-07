/* Presentation telemetry implementation. Included once by playable.c. */
#include "feedback_animation.inc"
/* Every flash-state write below refreshes this index. Visit slots in the same
 * order as the original full scan; retained aligned flashes remain pending. */
static void feedback_pending(Feedback*f,unsigned slot){
 FeedbackActor*a=&f->actors[slot];unsigned mask=1u<<(slot&31);
 if(a->flash_timer||a->flash_block)f->flash_pending[slot>>5]|=mask;
 else f->flash_pending[slot>>5]&=~mask;
}
static void feedback_maintenance(Game*g){
 Feedback*f=&g->feedback;
 for(unsigned word=0;word<(FEEDBACK_ACTORS+31)/32;word++){
  unsigned bits=f->flash_pending[word];
  while(bits){unsigned bit=(unsigned)__builtin_ctz(bits),i=word*32+bit;
   FeedbackActor*a=&g->feedback.actors[i];
   if(!a->aligned){a->flash_block=a->flash_timer;a->flash_timer=0;}else a->flash_block=0;
   if(!a->flash_timer&&!a->flash_block)f->flash_pending[word]&=~(1u<<bit);
   bits&=bits-1;
  }
 }
}
void campaign_feedback_begin(Game*g){g->feedback.count=0;g->feedback.effect_dt=0;}
void campaign_feedback_target(Game*g,unsigned slot,unsigned id,float x,float y,int boss,int aligned){
 if(slot>=FEEDBACK_ACTORS)return;Feedback*f=&g->feedback;FeedbackActor*a=&f->actors[slot];
 if(!a->valid||a->id!=id||a->stage!=g->stage){memset(a,0,sizeof*a);a->valid=1;a->id=id;a->stage=g->stage;a->spawn_tick=g->tick;}
 if(a->aligned!=aligned){if(aligned){a->flash_timer=a->flash_timer||a->flash_block;a->flash_block=0;}else{a->flash_block=a->flash_timer;a->flash_timer=0;}}
 a->seen_tick=g->tick;a->x=x;a->y=y;a->boss=boss;a->aligned=aligned;f->target_slot=slot;feedback_pending(f,slot);
}
static FeedbackEvent*feedback_event(Game*g,int kind){Feedback*f=&g->feedback;unsigned seq=++f->sequence;
 if(f->count>=FEEDBACK_CAPACITY){++f->overflow_total;return NULL;}FeedbackActor*a=&f->actors[f->target_slot];FeedbackEvent*e=&f->events[f->count++];memset(e,0,sizeof*e);
 e->event_id=seq;e->tick=g->tick;e->kind=kind;e->stage=g->stage;e->target_id=a->id;e->target_slot=f->target_slot;e->target_spawn_tick=a->spawn_tick;e->x=a->x;e->y=a->y;e->boss=a->boss;e->youkai_aligned=a->aligned;return e;
}
static void feedback_contact(Game*g,unsigned i){if(i>=128)return;FeedbackEvent*e=feedback_event(g,1);if(!e)return;
 e->shot_slot=i;e->shot_birth_tick=g->shot_birth_tick[i];e->shot_generation=g->feedback.shot_generation[i];e->shot_x=g->shot_x[i];e->shot_y=g->shot_y[i];e->vx=g->shot_vx[i];e->vy=g->shot_vy[i];e->animation=feedback_animation(g->shots[i].spec);e->source_option=g->shots[i].spec->source_option;e->shot_type=g->shots[i].spec->shot_type;
}
static int feedback_level(int hp,int boss,int spell,const int*threshold,unsigned n){int level=0,phases=0;
 for(unsigned i=0;i<n;i++)if(threshold[i]>=0){int w=hp-threshold[i];int v=spell?(w<120?3:w<200?2:w<300?1:0):(w<500?3:w<1500?2:w<2200?1:0);if(v>level)level=v;++phases;}
 if(!phases)level=boss?(spell?(hp<120?3:hp<300?2:hp<400?1:0):(hp<600?3:hp<1600?2:hp<2400?1:0)):(hp<(spell?10:50)?3:0);return level;
}
void campaign_feedback_damage(Game*g,int aggregate,int loss,int hp,int spell,const int*threshold,unsigned n){
 if(aggregate<=0)return;FeedbackActor*a=&g->feedback.actors[g->feedback.target_slot];int flash=!a->aligned&&!a->flash_block&&!a->flash_timer;
 if(flash){a->flash_timer=1;a->flash_valid=1;a->flash_tick=g->tick;feedback_pending(&g->feedback,g->feedback.target_slot);}FeedbackEvent*e=feedback_event(g,2);if(!e)return;e->aggregate=aggregate;e->nominal_loss=loss;e->hp_delta=hp>0?(loss<hp?loss:hp):0;e->flash=flash;e->damage_feedback_level=feedback_level(hp,a->boss,spell,threshold,n);
}
void campaign_feedback_death(Game*g,unsigned slot,unsigned id,float x,float y,int boss,int aligned,int mode,int suppress){
 campaign_feedback_target(g,slot,id,x,y,boss,aligned);FeedbackEvent*e=feedback_event(g,3);if(!e)return;e->death_mode=mode;e->true_killed=mode==0;e->phase_ended=mode==3;e->suppress_death_effects=suppress;
}
void campaign_feedback_dump(FILE*out,const Game*g){const Feedback*f=&g->feedback;
 fprintf(out,",\"feedback\":{\"version\":1,\"overflow_total\":%u,\"effect_dt\":%.8f,\"events\":[",f->overflow_total,f->effect_dt);
 for(unsigned i=0;i<f->count;i++){const FeedbackEvent*e=&f->events[i];fprintf(out,"%s{\"kind\":\"%s\",\"event_id\":%u,\"tick\":%u,\"stage\":%d,\"target_id\":%u,\"target_slot\":%u,\"target_spawn_tick\":%u,\"x\":%.6f,\"y\":%.6f,\"boss\":%d,\"youkai_aligned\":%d",i?",":"",e->kind==1?"shot_contact":e->kind==2?"damage":"death",e->event_id,e->tick,e->stage,e->target_id,e->target_slot,e->target_spawn_tick,e->x,e->y,e->boss,e->youkai_aligned);
 if(e->kind==1)fprintf(out,",\"shot_slot\":%u,\"shot_birth_tick\":%u,\"shot_generation\":%u,\"shot_x\":%.6f,\"shot_y\":%.6f,\"vx\":%.6f,\"vy\":%.6f,\"animation\":%d,\"death_animation\":%d,\"source_option\":%d,\"shot_type\":%d,\"angle\":%.9f",e->shot_slot,e->shot_birth_tick,e->shot_generation,e->shot_x,e->shot_y,e->vx,e->vy,e->animation,e->animation<0?-1:e->animation+11,e->source_option,e->shot_type,atan2f(e->vy,e->vx));
 if(e->kind==2)fprintf(out,",\"aggregate\":%d,\"nominal_loss\":%d,\"hp_delta\":%d,\"flash\":%d,\"damage_feedback_level\":%d",e->aggregate,e->nominal_loss,e->hp_delta,e->flash,e->damage_feedback_level);
 if(e->kind==3)fprintf(out,",\"death_mode\":%d,\"true_killed\":%d,\"phase_ended\":%d,\"suppress_death_effects\":%d,\"death_animation_known\":0",e->death_mode,e->true_killed,e->phase_ended,e->suppress_death_effects);fputc('}',out);}
 fputs("],\"actors\":[",out);int comma=0;
#define FEEDBACK_ACTOR_ROW(SLOT,ID,ALIGN) do{const FeedbackActor*a=&f->actors[SLOT];fprintf(out,"%s{\"id\":%u,\"target_slot\":%u,\"stage\":%d,\"youkai_aligned\":%d,\"flash\":%d}",comma++?",":"",(unsigned)(ID),(unsigned)(SLOT),g->stage,(int)(ALIGN),a->valid&&a->stage==g->stage&&a->id==(unsigned)(ID)&&a->flash_timer);}while(0)
#define FEEDBACK_HOST(NAME,TYPE,CAP) do{const TYPE*p=campaign_##NAME##_program(g);if(p)for(unsigned i=0;i<CAP;i++){if(p->actors[i].active)FEEDBACK_ACTOR_ROW(i,p->actors[i].generation,p->actors[i].youkai_aligned);}}while(0)
 if(g->stage==2){FEEDBACK_HOST(stage2,rsp_state,RSP_ACTORS);}else if(g->stage==3){FEEDBACK_HOST(stage3,r3p_state,R3P_ACTORS);}else if(g->stage==4){FEEDBACK_HOST(stage4b,r4b_state,R4B_ACTORS);}else if(g->stage==5){FEEDBACK_HOST(stage5,r5p_state,R5P_ACTORS);}else if(g->stage==6||g->stage==7){FEEDBACK_HOST(final,r6p_state,R6P_ACTORS);}else if(g->stage==8){FEEDBACK_HOST(extra,rxp_state,RXP_ACTORS);}
#ifdef CAMPAIGN_LASTWORD_ENABLED
 else if(g->stage==9){FEEDBACK_HOST(lastword,rwp_state,RWP_ACTORS);}
#endif
 else if(g->stage==1){for(unsigned i=0;i<RR_CAPACITY;i++){const rr_actor*a=&g->road.actors[i];if(!a->active)continue;int aligned=0;if(g->boss_kind==2){if(a->id==g->boss_id)aligned=g->endboss.main.youkai_aligned;else for(unsigned k=0;k<REP_FAMILIARS;k++)if(g->end_familiar_ids[k]==a->id){aligned=g->endboss.familiars[k].youkai_aligned;break;}}FEEDBACK_ACTOR_ROW(i,a->id,aligned);}}
#undef FEEDBACK_HOST
#undef FEEDBACK_ACTOR_ROW
 fputs("]}",out);
}
