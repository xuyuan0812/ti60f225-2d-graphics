#include "game_cadence.h"
/* Default gameplay policy. Only the explicit survival fixture raises this
 * limit; owed steps remain accounted and are never discarded. */
volatile uint32_t game_cadence_debt_limit=GAME_DEBT_MAX;
void game_cadence_init(GameCadence *s,uint64_t now)
{*s=(GameCadence){0};s->last=now;}
int game_cadence_poll(GameCadence *s,uint64_t now)
{
    uint64_t delta,scaled,due;
    if(s->fault)return -1;
    delta=now-s->last; /* Defined modulo wrap; a small true wrap is supported. */
    /* Longer gaps, backward/reset clocks and >half-range ambiguities fail
     * explicitly, with original last/phase/debt and delta retained. */
    if(delta>2*GAME_CLOCK_HZ){s->fault=1;s->fault_delta=delta;return -1;}
    scaled=s->phase+delta*GAME_STEP_HZ;
    /* Polling while a flip is pending usually accrues less than one step.
       Avoid RV32 software 64-bit division on that exact, common idle case. */
    due=scaled<GAME_CLOCK_HZ?0:scaled/GAME_CLOCK_HZ;
    uint32_t limit=game_cadence_debt_limit;
    if(s->debt>limit||due>limit-s->debt){s->fault=1;s->fault_delta=delta;return -1;}
    s->last=now;s->phase=scaled-due*GAME_CLOCK_HZ;s->debt+=(uint32_t)due;
    return (int)(s->debt>GAME_CATCHUP_MAX?GAME_CATCHUP_MAX:s->debt);
}
int game_cadence_commit(GameCadence *s,unsigned steps)
{
    if(s->fault||steps>GAME_CATCHUP_MAX||steps>s->debt){s->fault=1;return 0;}
    s->debt-=steps;return 1;
}
