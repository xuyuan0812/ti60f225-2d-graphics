#include "title_accounting.h"
#include <stdint.h>
static TaResult freeze(TitleAccounting *s,TaResult r){s->frozen=1;s->reason=r;return r;}
TaResult ta_init(TitleAccounting*s,uint64_t epoch,uint64_t now){
 if(!s||s->initialized||!epoch)return TA_BAD_ARGUMENT;
 *s=(TitleAccounting){0};s->initialized=1;s->epoch=epoch;
 game_cadence_init(&s->cadence,now);return TA_IDLE;
}
static TaResult batch(TitleAccounting*s,uint64_t now,TaDeliver deliver,void*ctx,TaBatch*out,unsigned limit){
 if(!s||!s->initialized||!deliver||!out)return TA_BAD_ARGUMENT;
 *out=(TaBatch){0};
 if(s->in_callback)return TA_BUSY;
 if(s->frozen)return TA_FROZEN;
 int due=game_cadence_poll(&s->cadence,now);
 if(due<0)return freeze(s,TA_CLOCK_FAULT);
 if((unsigned)due>limit)due=(int)limit;
 for(int k=0;k<due;k++){
  if(s->total_delivered==UINT64_MAX)return freeze(s,TA_UNKNOWN_STEP);
  s->in_callback=1;TaStep r=deliver(ctx);s->in_callback=0;
  if(r!=TA_NORMAL_STEP)return freeze(s,TA_UNKNOWN_STEP);
  /* One commit only after a positively reported delivered UI step. */
  if(!game_cadence_commit(&s->cadence,1))return freeze(s,TA_CLOCK_FAULT);
  s->total_delivered++;out->delivered++;

 }
 /* Service retained logical steps before paying for another render/present.
  * Every delivered step is still committed; no elapsed time is discarded. */
 return due?(s->cadence.debt?TA_CATCHING_UP:TA_DELIVERED):TA_IDLE;
}
TaResult ta_batch(TitleAccounting*s,uint64_t now,TaDeliver deliver,void*ctx,TaBatch*out){
 return batch(s,now,deliver,ctx,out,GAME_CATCHUP_MAX);
}
TaResult ta_slice(TitleAccounting*s,uint64_t now,TaDeliver deliver,void*ctx,TaBatch*out){
  return batch(s,now,deliver,ctx,out,1);
}
int ta_pending(TitleAccounting *s,uint64_t now){
 if(!s||!s->initialized||s->in_callback||s->frozen)return 1;
 return game_cadence_poll(&s->cadence,now)!=0;
}
TaResult ta_frame(TitleAccounting*s,uint64_t now,TaDeliver deliver,void*ctx,TaBatch*out){
 TaResult r=batch(s,now,deliver,ctx,out,1);
 if(r==TA_DELIVERED||r==TA_CATCHING_UP){
  /* Real-time presentation policy: preserve each executed gameplay step, but
   * retire excess wall-clock demand explicitly when this CPU cannot keep up. */
  if(s->wall_steps_discarded>UINT64_MAX-s->cadence.debt)return freeze(s,TA_CLOCK_FAULT);
  s->wall_steps_discarded+=s->cadence.debt;
  s->cadence.debt=0;
  return TA_DELIVERED;
 }
 return r;
}
