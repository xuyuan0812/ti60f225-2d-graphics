#ifndef TARGET_GLOBAL_ALPHA_H
#define TARGET_GLOBAL_ALPHA_H
#include "demo9_app.h"
#include "target_game_sprite.h"
/* One runtime selector for game and stress compositing. Alpha255 remains on
 * the existing opaque fast paths. RGB565 channels use (s*a+d*(255-a)+127)/255. */
extern volatile uint32_t target_alpha_last_hw_jobs,target_alpha_last_hw_done;
extern volatile uint32_t target_alpha_last_cpu_pixels,target_alpha_last_other;
extern volatile uint32_t target_alpha_cpu_pixels,target_alpha_other;
extern volatile uint32_t target_alpha_hw_sprite_jobs,target_alpha_hw_overlay_jobs,target_alpha_hw_solid_jobs;
extern volatile uint32_t blt_queue_alpha_jobs,blt_queue_alpha_done;
blt_result_t target_alpha_frame_begin(uint32_t);
void target_alpha_frame_end(blt_result_t);
void target_alpha_unsupported(void);
blt_result_t target_alpha_sprite(const blt_demo_backend_t *,uint32_t,
    const uint16_t *,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,uint8_t,bool);
blt_result_t target_alpha_overlay2(const blt_demo_backend_t *,uint32_t,uint16_t,
    const uint8_t *,const uint8_t *,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t,uint16_t);
typedef struct {const blt_demo_backend_t *backend;uint8_t alpha;} TargetAlphaSolid;
void target_alpha_solid_backend(const blt_demo_backend_t *,uint8_t,TargetAlphaSolid *,blt_demo_backend_t *);
uint8_t target_game_sprite_alpha_value(void);
blt_result_t target_game_sprite_with_alpha(const blt_demo_backend_t *,uint32_t,
    const target_game_sprite_t *,float,float,float,unsigned,uint8_t,bool);
#endif
