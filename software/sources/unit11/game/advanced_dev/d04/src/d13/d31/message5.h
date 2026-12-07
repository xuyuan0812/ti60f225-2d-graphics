#ifndef REFERENCE_STAGE5_MESSAGE_H
#define REFERENCE_STAGE5_MESSAGE_H
/* Host events 256=start (clear transition bullets, kill nonboss, autocollect),
   257=autocollect on RunMsg when player not DYING; op9=results. Other source
   visual/audio events are delivered with source numeric opcode. No text data. */
#include "../d18/final_route.h"
typedef int (*r5m_effect_fn)(void*,unsigned opcode,int value);
typedef struct {r6_route_profile *profile;r6_route_choice *route;int previous_up,previous_down;unsigned pc,timer,pause,wait_threshold,ignore_wait,source_offset;int index,active,skippable,results,halted,error;r5m_effect_fn effect;void*context;} r5m_state;
int r5m_init(r5m_state*,r6_route_profile*,r6_route_choice*,r5m_effect_fn,void*);
int r5m_start(r5m_state*,unsigned index);
/* Called at original GUI chain update after enemy/bullet updates (GUI priority15). advance
   is SHOOT rising-edge, skip is held SKIP, dying is source PLAYER_STATE_DYING. */
int r5m_step(r5m_state*,int advance,int skip,int dying,int up,int down);
int r5m_waiting(const r5m_state*);
/* Direct r5h_message_fn adapter; START and WAIT only, not frame stepping. */
int r5m_timeline_message(void*,int action,int value);
#endif
