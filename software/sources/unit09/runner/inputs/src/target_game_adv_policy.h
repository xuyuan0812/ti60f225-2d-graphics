#ifndef TARGET_GAME_ADV_POLICY_H
#define TARGET_GAME_ADV_POLICY_H
#include "target_game_adv.h"
typedef struct {
 bool physical_ddr_qualified, cpu_dma_visibility_qualified, stage_exclusive_qualified;
 TargetGameAdvCache cache_policy;
} TargetGameAdvPolicy;
/* None of these flags is established by ID/CAPS or by a host test. */
bool target_game_adv_policy_ready(const TargetGameAdvPolicy *);
blt_result_t target_game_adv_configure(TargetGameAdv *,demo9_app_t *,volatile uint16_t *,const TargetGameAdvPolicy *);
#endif
