#ifndef APP_PRESENT_DEADLINE_H
#define APP_PRESENT_DEADLINE_H
#include <stdint.h>
/* Check after each committed step. This reserves the observed logic and render
 * costs; an unexpectedly longer step is still measured as a missed deadline.
 * No debt is discarded and no in-progress logical step is interrupted. */
static inline int app_catchup_fits(uint64_t last_present,uint64_t now,
    uint64_t clock_hz,uint32_t logic_ticks,uint32_t render_ticks)
{
    uint64_t interval=(2*clock_hz+59)/60;
    uint64_t elapsed=now-last_present;
    uint64_t cost=(uint64_t)logic_ticks+render_ticks;
    return last_present&&logic_ticks&&elapsed<interval&&cost<interval-elapsed;
}
/* A zero-debt pending result forwards an owner/accounting fault to the
 * existing handler. One owed step may overlap once per presented model;
 * two or more owed steps must remain serviceable, even past the soft budget. */
static inline int app_wait_pipeline_admit(int pending,uint32_t debt,int served,int fits)
{return pending&&(debt!=1u||(!served&&fits));}
static inline int app_wait_pipeline_foreground(int pending,uint32_t debt)
{return pending&&debt!=1u;}
#endif
