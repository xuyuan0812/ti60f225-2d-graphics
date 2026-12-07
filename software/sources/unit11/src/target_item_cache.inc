#include "bitblt_demo_backends.h"
#include <stdlib.h>
#include <string.h>
#define ITEM_CACHE 512u
#define ITEM_WAYS 4u
typedef struct {
    const ItemGlyph *glyph;
    int16_t dx,dy;uint8_t idx,width,height,valid;
    uint64_t queued_epoch;
    uint16_t pixels[121];
    _Alignas(8) unsigned char runs[BLT_DEMO_KEYED_RUN_BYTES(11,11)];
    _Alignas(32) blt_demo_model_geometry_t geometry;
    _Alignas(4) uint16_t gpu_pixels[256];
} ItemTile;
_Static_assert(sizeof(ItemTile)%32u==0,"item geometry alignment in arena");
static ItemTile *item_tiles;
static void *item_allocation;
/* Common fully interior appearances have one discrete glyph phase per type.
 * Pointers are always revalidated: the general cache may replace their slot. */
static ItemTile *item_direct[13][5][5];
static uint8_t item_next[ITEM_CACHE/ITEM_WAYS];
static int item_cache_attempted;
volatile uint32_t target_item_cache_hits,target_item_cache_misses;
static bool item_key_matches(const ItemTile *t,unsigned idx,unsigned w,unsigned h,
    const ItemGlyph *glyph,int dx,int dy)
{return t&&t->valid&&t->idx==idx&&t->width==w&&t->height==h&&t->glyph==glyph&&t->dx==dx&&t->dy==dy;}
static unsigned item_set(unsigned idx,unsigned w,unsigned h,const ItemGlyph *glyph,int dx,int dy)
{
    uint32_t k=(uint32_t)((uintptr_t)glyph>>2)^idx*371u^w*1009u^h*137u^
        (uint32_t)dx*UINT32_C(0x846ca68b)^(uint32_t)dy*UINT32_C(0x7feb352d);
    k^=k>>16;return k&(ITEM_CACHE/ITEM_WAYS-1u);
}
static blt_result_t item_tile_draw(const blt_demo_backend_t *cpu,uint32_t frame,
    ItemTile *tile,int left,int top)
{
    if(blt_demo_queue_model_backend(cpu)){
        target_game_bullet_size_rect(left,top,tile->width,tile->height);
        blt_result_t rc=blt_demo_queue_model(cpu,frame,tile->gpu_pixels,&tile->geometry,
            (float)(left+(int)(tile->width/2u)),(float)(top+(int)(tile->height/2u)));
        if(rc==BLT_OK)tile->queued_epoch=blt_demo_queue_source_epoch(cpu);
        return rc;
    }
    target_game_sprite_t sprite={tile->pixels,tile->width,tile->height,0,0};
    blt_result_t rc=target_game_sprite_runs(cpu,frame,&sprite,(float)left,(float)top,
        (const blt_demo_keyed_runs_t *)(const void *)tile->runs);
    if(rc==BLT_OK)tile->queued_epoch=blt_demo_queue_source_epoch(cpu);
    return rc;
}
