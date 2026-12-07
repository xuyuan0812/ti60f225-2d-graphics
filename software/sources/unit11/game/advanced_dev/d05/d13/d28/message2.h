#ifndef REFERENCE_STAGE2_MESSAGE_H
#define REFERENCE_STAGE2_MESSAGE_H
/* Host events 256=start (clear transition bullets, kill nonboss, autocollect),
   257=autocollect on RunMsg when player not DYING; op9=results. Other source
   visual/audio events are delivered with source numeric opcode. No text data. */
typedef int (*rsm_effect_fn)(void*,unsigned opcode,int value);
typedef struct {unsigned pc,timer,pause,wait_threshold,ignore_wait,source_offset;int index,active,skippable,results,halted,error;rsm_effect_fn effect;void*context;} rsm_state;
int rsm_init(rsm_state*,rsm_effect_fn,void*);
int rsm_start(rsm_state*,unsigned index);
/* Called at original GUI priority15, after enemy11 and bullets14. advance
   is SHOOT rising-edge, skip is held SKIP, dying is source PLAYER_STATE_DYING. */
int rsm_step(rsm_state*,int advance,int skip,int dying);
int rsm_waiting(const rsm_state*);
/* Direct rsh_message_fn adapter; START and WAIT only, not frame stepping. */
int rsm_timeline_message(void*,int action,int value);
#endif
