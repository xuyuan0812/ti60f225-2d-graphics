#ifndef REFERENCE_STAGE4B_MESSAGE_H
#define REFERENCE_STAGE4B_MESSAGE_H
/* Host events 256=start (clear transition bullets, kill nonboss, autocollect),
   257=autocollect on RunMsg when player not DYING; op9=results. Other source
   visual/audio events are delivered with source numeric opcode. No text data. */
typedef int (*r4m_effect_fn)(void*,unsigned opcode,int value);
typedef struct {unsigned pc,timer,pause,wait_threshold,ignore_wait,source_offset;int index,active,skippable,results,halted,error;r4m_effect_fn effect;void*context;} r4m_state;
int r4m_init(r4m_state*,r4m_effect_fn,void*);
int r4m_start(r4m_state*,unsigned index);
/* Called at original GUI chain update after enemy/bullet updates (GUI priority15). advance
   is SHOOT rising-edge, skip is held SKIP, dying is source PLAYER_STATE_DYING. */
int r4m_step(r4m_state*,int advance,int skip,int dying);
int r4m_waiting(const r4m_state*);
/* Direct r4h_message_fn adapter; START and WAIT only, not frame stepping. */
int r4m_timeline_message(void*,int action,int value);
#endif
