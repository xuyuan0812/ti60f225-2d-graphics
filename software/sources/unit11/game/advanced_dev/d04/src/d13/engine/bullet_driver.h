#ifndef CAMPAIGN_BULLET_DRIVER_H
#define CAMPAIGN_BULLET_DRIVER_H
#include "../d12/bullet_transforms.h"
typedef int (*CampaignBulletVisit)(void*,unsigned);
/* One foreground managed pool; after enable, activate only via rbt2_emit,
 * release/clear with rbt2 helpers, or enable again after raw pool replacement.
 * Generic pools retain their original arbitrary-state behavior. */
/* Register only a static, audited no-op implementation. Other callbacks
 * retain full snapshots, including when they mutate the managed pool. */
void campaign_bullet_set_noop_sound(rb_sound);
void campaign_bullet_index_enable(rbt2_pool *);
unsigned campaign_bullet_index_state(const rb_pool *,unsigned);
void campaign_bullet_index_forget(rbt2_pool *);
/* Inclusive ascending iterator; RB_CAPACITY is the end sentinel. */
unsigned campaign_bullet_index_next(const rb_pool *,unsigned);
void campaign_bullet_index_capture(const rb_pool *,uint32_t [RB_CAPACITY/32]);
/* Same source slot order, but collision and item RNG remain inside each slot. */
rb_status campaign_bullet_step(rbt2_pool*,float,int,CampaignBulletVisit,void*);
#endif
