#include "target_game_adv_policy.h"
bool target_game_adv_policy_ready(const TargetGameAdvPolicy *p)
{return p&&p->physical_ddr_qualified&&p->cpu_dma_visibility_qualified&&p->stage_exclusive_qualified&&p->cache_policy!=TARGET_ADV_CACHE_UNKNOWN;}
blt_result_t target_game_adv_configure(TargetGameAdv *c,demo9_app_t *app,volatile uint16_t *stage,const TargetGameAdvPolicy *p)
{
 if(!c||!app||!p)return BLT_ERR_NULL;
 if(c->enabled||c->busy||c->app)return BLT_ERR_BUSY;
 /* An inactive policy selects CPU rendering and leaves the stage buffer unchanged. */
 if(!target_game_adv_policy_ready(p))return BLT_OK;
 blt_result_t rc=target_game_adv_init(c,app,stage,TARGET_GAME_ADV_STAGE,TARGET_GAME_ADV_BYTES,p->cache_policy,true);
 /* caps13 is the supported complete CPU fallback; all other failures are fatal. */
 if(rc==BLT_ERR_UNSUPPORTED&&app->display&&app->display->buffers.mmio.read&&
    app->display->buffers.mmio.read(app->display->buffers.mmio.ctx,BLT_REG_CAPS)==0x13u)return BLT_OK;
 return rc;
}
