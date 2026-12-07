#ifndef TARGET_GAME_SPRITE_H
#define TARGET_GAME_SPRITE_H
#include "demo9_app.h"
#include "bitblt_demo_backends.h"
#include "target_sprite_round.h"
typedef struct {
    const uint16_t *pixels;
    uint16_t width, height, pivot_x, pivot_y;
} target_game_sprite_t;
extern const target_game_sprite_t target_player_art, target_death_art;
extern const target_game_sprite_t target_bullet_orb_art, target_bullet_diamond_art;
extern const target_game_sprite_t target_enemy_art, target_enemy_heavy_art;
extern const target_game_sprite_t target_bullet_needle_art,target_bullet_teardrop_art,target_shot_chevron_art;
blt_result_t target_game_sprite_rotated(const blt_demo_backend_t *,uint32_t,
 const target_game_sprite_t *,float,float,double);
/* NULL means unsupported additive/offset material. Runtime Alpha uses the global compositor. */
const target_game_sprite_t *target_game_bullet_art(int type,int alpha,int additive,int offset);
/* Read-only key 0xf81f, no rotation/scale; caller owns CPU buffer.
 * Clips to game viewport (128,16)..(512,464); no game state/allocation. */
/* Exact mask for this stable pixel array, one bit per source column. */
blt_result_t target_game_sprite_runs(const blt_demo_backend_t *,uint32_t,
    const target_game_sprite_t *,float,float,const blt_demo_keyed_runs_t *);
/* Cache/ROM owner keeps pixels immutable until queue completion, and must use
 * a source barrier before overwriting them. CPU runs may be generated lazily. */
blt_result_t target_game_sprite_owned(const blt_demo_backend_t *,uint32_t,
    const target_game_sprite_t *,float,float,const blt_demo_keyed_runs_t *);
typedef struct {
    blt_demo_model_span_t span;
    unsigned count;
    uint16_t pivot_x,pivot_y;
} target_game_sprite_batch_t;
blt_result_t target_game_sprite_batch_begin(const blt_demo_backend_t *,uint32_t,
    const target_game_sprite_t *,target_game_sprite_batch_t *);
/* Caller commits before adding beyond capacity and before any other queue
 * operation. Coordinates retain the existing RNE and viewport policy. */
static inline void target_game_sprite_batch_add(target_game_sprite_batch_t *batch,float x,float y)
{
    /* The model core already applies this exact RNE pivot and viewport clip.
       Keep other pivots on the original CPU translation path. */
    if(batch->pivot_x==8&&batch->pivot_y==8){
        blt_demo_model_t *item=batch->span.items+batch->count++;
        item->x=x;item->y=y;return;
    }
    if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f))return;
    int left=target_sprite_round_shift(x,batch->pivot_x),top=target_sprite_round_shift(y,batch->pivot_y);
    if(left>=384||top>=448||left+16<=0||top+16<=0)return;
    blt_demo_model_t *item=batch->span.items+batch->count++;
    item->x=(float)(left+8);item->y=(float)(top+8);
}
blt_result_t target_game_sprite(const blt_demo_backend_t *, uint32_t,
                               const target_game_sprite_t *, float, float);
#endif
