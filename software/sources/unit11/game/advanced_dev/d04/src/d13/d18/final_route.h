#ifndef REFERENCE_FINAL_ROUTE_H
#define REFERENCE_FINAL_ROUTE_H
#include <stdint.h>
#include "final_stage.h"
typedef struct {uint16_t with_retries[4],without_retries[4];int shot_type,retries,replay,replay_clear_state;} r6_route_profile;
typedef struct {int message_index,selected_option;r6p_route route;} r6_route_choice;
int r6_route_initial(const r6_route_profile*,r6_route_choice*);
int r6_route_commit(r6_route_choice*,int);
typedef struct {int transition_state,game_cleared,next_supervisor,setup_in_progress;uint16_t record_with_retries,record_without_retries;} r6_finish;
int r6_finish_end_stage(r6_finish*);
int r6_finish_tick(r6_finish*,r6p_route,int retries,int replay,int practice);
#endif
