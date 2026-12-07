#ifndef CAMPAIGN_STAGE3_BULLETS_H
#define CAMPAIGN_STAGE3_BULLETS_H
#include "../d29/stage3_transforms.h"
typedef int (*CampaignStage3BulletVisit)(void *, unsigned);
/* Link this translation unit instead of stage3_transforms.c. */
rb_status campaign_stage3_bullet_step(r3bt_pool *,float,int,CampaignStage3BulletVisit,void *);
#endif
