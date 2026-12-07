#ifndef TARGET_ADVANCED_DEMO_H
#define TARGET_ADVANCED_DEMO_H
#include "demo9_app.h"
typedef struct {bool ddr,visibility,exclusive_frames,immutable_assets;unsigned cache;} TargetAdvancedPolicy;
enum {ADV_CACHE_UNKNOWN,ADV_CACHE_TARGET,ADV_CACHE_MODEL};
typedef struct {uint32_t start_writes,done,cpu_ops,rejected;blt_result_t error;bool selected_hw,used_hw;} TargetAdvancedSnapshot;
blt_result_t target_advanced_configure(demo9_app_t *,const TargetAdvancedPolicy *);
void target_advanced_prepare(int active,uint64_t serial);
blt_result_t target_advanced_toggle(demo9_app_t *);
blt_result_t target_advanced_render(demo9_app_t *);
blt_result_t target_alpha_showcase_render(demo9_app_t *,bool keyed,unsigned alpha,bool automatic);
const TargetAdvancedSnapshot *target_advanced_snapshot(void);
#endif
