#ifndef CAMPAIGN_PRESENTATION_PACING_H
#define CAMPAIGN_PRESENTATION_PACING_H
#include <stdint.h>
/* One foreground-owned Game; preparation advances only with real game steps. */
void campaign_dialogue_reset(void);
void campaign_dialogue_begin(const void *owner,int before_boss);
void campaign_dialogue_tick(void);
int campaign_dialogue_waiting(const void *owner);
extern volatile uint32_t target_boss_wait_active,target_boss_wait_remaining;
#endif
