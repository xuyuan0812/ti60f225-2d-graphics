#ifndef TARGET_GAME_ITEMS_H
#define TARGET_GAME_ITEMS_H
#include "target_game_sprite.h"
blt_result_t target_game_item(const blt_demo_backend_t *,uint32_t,int,float,float);
typedef struct {
    blt_demo_model_span_t span;
    uint64_t *source_epoch;
    unsigned count;
    int type;
} target_game_item_batch_t;
/* Interior glyph-free items share one immutable cached tile. Commit before
 * any other queue operation or before falling back to the general item path. */
blt_result_t target_game_item_batch_begin(const blt_demo_backend_t *,uint32_t,
    int,float,float,target_game_item_batch_t *);
static inline bool target_game_item_batch_add(target_game_item_batch_t *batch,int type,float x,float y)
{
    if(type!=batch->type||batch->count==batch->span.capacity||
       !(x>=16&&x<=400&&y>=16&&y<=464))return false;
    blt_demo_model_t *item=batch->span.items+batch->count++;
    int ix=(int)x,iy=(int)y;item->x=(float)ix;item->y=(float)iy;
    if(target_game_bullet_size_sink){
        unsigned size=type==7||type==10?3u:4u;
        target_game_bullet_size_rect(ix-(int)size,iy-(int)size,2u*size+1u,2u*size+1u);
    }
    return true;
}
blt_result_t target_game_item_batch_finish(const blt_demo_backend_t *,target_game_item_batch_t *);
#endif
