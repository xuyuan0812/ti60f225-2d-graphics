#ifndef TARGET_GAME_SPRITE_H
#define TARGET_GAME_SPRITE_H
#include "demo9_app.h"
#include "bitblt_demo_backends.h"
#include "target_sprite_round.h"
#include "target_enemy_sizes.h"
/* Viewport-intersecting enemy projectiles (including lasers), player shots and
 * pickup canvases, ranked by area. Actors, player and shield are excluded. */
typedef struct {uint16_t min_width,min_height,max_width,max_height;} TargetBulletSizes;
extern TargetBulletSizes *target_game_bullet_size_sink;
void target_game_bullet_size_sample_rect(int left,int top,unsigned width,unsigned height);
void target_game_bullet_size_sample_model(float x,float y,unsigned width,unsigned height);
/* The same predicate as the sample helper, at the hot caller. Repeated sizes
 * inside the current range cannot change either extremum; retain first ties.
 * No sample is deferred to another frame and no visibility approximation. */
static inline __attribute__((always_inline)) int target_game_bullet_size_needed(unsigned w,unsigned h)
{
    const TargetBulletSizes *s=target_game_bullet_size_sink;
    if((!s&&!target_enemy_size_sink)||!w||!h||w>UINT16_MAX||h>UINT16_MAX)return 0;
    if(target_enemy_size_sink)return 1;
    unsigned area=w*h;
    return !s->min_width||area<(unsigned)s->min_width*s->min_height||
        area>(unsigned)s->max_width*s->max_height;
}
static inline __attribute__((always_inline)) void target_game_bullet_size_rect(int left,int top,unsigned w,unsigned h)
{if(target_game_bullet_size_needed(w,h))target_game_bullet_size_sample_rect(left,top,w,h);}
static inline __attribute__((always_inline)) void target_game_bullet_size_model(float x,float y,unsigned w,unsigned h)
{if(target_game_bullet_size_needed(w,h))target_game_bullet_size_sample_model(x,y,w,h);}

typedef struct {
    const uint16_t *pixels;
    uint16_t width, height, pivot_x, pivot_y;
} target_game_sprite_t;
extern const target_game_sprite_t target_player_art, target_death_art;
extern const target_game_sprite_t target_bullet_orb_art, target_bullet_diamond_art;
extern const target_game_sprite_t target_bullet_type10_art;
extern const target_game_sprite_t target_enemy_art, target_enemy_heavy_art;
/* Existing heavy art at the supported Last Word boss canvas sizes; no logic. */
blt_result_t target_game_lastword_boss(const blt_demo_backend_t *,uint32_t,
    float width,float height,float x,float y);
extern const target_game_sprite_t target_bullet_needle_art,target_bullet_teardrop_art,target_shot_chevron_art;
blt_result_t target_game_sprite_rotated(const blt_demo_backend_t *,uint32_t,
 const target_game_sprite_t *,float,float,double);
blt_result_t target_game_sprite_rotated_bullet(const blt_demo_backend_t *,uint32_t,
 const target_game_sprite_t *,float,float,float,unsigned);
#define TARGET_BULLET_GEOMETRY_SLOTS 1536u
/* Fixed immutable16px ROM owners, matching the scalar rotation cache. */
static inline unsigned target_game_rotated_art_index(const target_game_sprite_t *art){
 return art==&target_bullet_needle_art?0u:art==&target_bullet_teardrop_art?1u:
        art==&target_shot_chevron_art?2u:3u;
}
static inline const target_game_sprite_t *target_game_rotated_art(unsigned i){
 return i==0?&target_bullet_needle_art:i==1?&target_bullet_teardrop_art:&target_shot_chevron_art;
}
typedef struct {float x,y,angle;unsigned slot,art;} target_game_rotated_model_t;
/* Valid finite angles, native slots<1536, art indices<3. Noneligible inputs
 * retain the scalar caller. Capture runs no simulation/queue operations. */
blt_result_t target_game_rotated_models(const blt_demo_backend_t *,uint32_t,
 const target_game_rotated_model_t *,unsigned,unsigned *consumed);
extern volatile uint32_t target_affine_mixed_enabled;
extern volatile uint32_t target_affine_pixel_enabled;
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
        target_game_bullet_size_model(x,y,16,16);
        blt_demo_model_t *item=batch->span.items+batch->count++;
        item->x=x;item->y=y;return;
    }
    if(!(x>=-64.0f&&x<=448.0f&&y>=-64.0f&&y<=512.0f))return;
    int left=target_sprite_round_shift(x,batch->pivot_x),top=target_sprite_round_shift(y,batch->pivot_y);
    if(left>=384||top>=448||left+16<=0||top+16<=0)return;
    target_game_bullet_size_rect(left,top,16,16);
    blt_demo_model_t *item=batch->span.items+batch->count++;
    item->x=(float)(left+8);item->y=(float)(top+8);
}
blt_result_t target_game_sprite(const blt_demo_backend_t *, uint32_t,
                               const target_game_sprite_t *, float, float);
#endif
