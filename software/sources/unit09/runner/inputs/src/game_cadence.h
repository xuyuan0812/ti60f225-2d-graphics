#ifndef GAME_CADENCE_H
#define GAME_CADENCE_H
#include <stdint.h>
#define GAME_CLOCK_HZ UINT64_C(100000000)
#define GAME_STEP_HZ 60u
#define GAME_CATCHUP_MAX 4u
#define GAME_DEBT_MAX 120u
typedef struct {uint64_t last,phase,fault_delta;uint32_t debt;int fault;} GameCadence;
/* Explicit new session only; must not reset during an overloaded live game. */
void game_cadence_init(GameCadence *s,uint64_t now);
/* Returns0..4 owed steps, or-1 persistent fault. Does not consume debt. */
int game_cadence_poll(GameCadence *s,uint64_t now);
/* Commit exactly the steps actually delivered to UI/game. */
int game_cadence_commit(GameCadence *s,unsigned steps);
#endif
