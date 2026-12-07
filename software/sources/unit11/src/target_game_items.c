/* Existing draw_item palette/geometry/F8 glyphs only. No game state changes.
 * item_tables.h is generated from pinned original font; generated under bounded reviewed v2 font gate.
 * Glyph alpha is blended against known opaque shape RGB before quantization. */
#include "target_game_items.h"
#include "item_tables.h"
#include <math.h>
#include "target_item_cache.inc"
blt_result_t target_game_item_batch_begin(const blt_demo_backend_t *cpu,uint32_t frame,
    int type,float x,float y,target_game_item_batch_t *batch)
{
    if(!blt_demo_queue_model_backend(cpu)||
       !(type==-1||type==7||type==8||type==10)||
       !(x>=16&&x<=400&&y>=16&&y<=464))return BLT_ERR_UNSUPPORTED;
    unsigned idx=(unsigned)(type+1),size=type==7||type==10?3u:4u;
    ItemTile *tile=item_direct[idx][0][0];
    if(!item_key_matches(tile,idx,2u*size+1u,2u*size+1u,NULL,0,0))return BLT_ERR_UNSUPPORTED;
    blt_result_t rc=blt_demo_queue_model_span(cpu,frame,tile->gpu_pixels,&tile->geometry,&batch->span);
    if(rc!=BLT_OK)return rc;
    batch->type=type;batch->count=1;batch->source_epoch=&tile->queued_epoch;
    int ix=(int)x,iy=(int)y;
    batch->span.items[0].x=(float)ix;batch->span.items[0].y=(float)iy;
    target_game_bullet_size_rect(ix-(int)size,iy-(int)size,2u*size+1u,2u*size+1u);
    return BLT_OK;
}
blt_result_t target_game_item_batch_finish(const blt_demo_backend_t *cpu,target_game_item_batch_t *batch)
{
    blt_result_t rc=blt_demo_queue_model_commit(&batch->span,batch->count);
    if(rc==BLT_OK){
        *batch->source_epoch=blt_demo_queue_source_epoch(cpu);
        target_item_cache_hits+=batch->count;
    }
    return rc;
}
static uint16_t rgb565(const unsigned char *c)
{return (uint16_t)(((unsigned)c[0]>>3)<<11|((unsigned)c[1]>>2)<<5|((unsigned)c[2]>>3));}
static int phase(float f,int vertical,int ymax)
{
    if(f==0)return 2;
    float pen=vertical?(-(float)ymax-f)*64.0f:f*64.0f;
    int q=(int)roundf(pen)+32;
    int pixel=q>=0?q/64:-((-q+63)/64);
    int shift=vertical?-pixel-ymax:pixel;
    return f<0?(shift?0:1):(shift?4:3);
}
blt_result_t target_game_item(const blt_demo_backend_t *cpu,uint32_t frame,
                            int type,float x,float y)
{
    static const unsigned char colors[13][3]={
      {90,90,110},{255,75,95},{100,170,255},{255,75,95},
      {130,240,150},{255,100,100},{255,120,220},{130,190,255},
      {160,255,220},{130,190,255},{120,120,120},{210,255,240},{150,150,150}};
    /* labels index PSBFL*?; -1 and type8 suppress glyph,7/10 are ellipses. */
    static const signed char labels[13]={-1,0,1,0,2,3,4,5,-1,-1,6,-1,6};
    if(!cpu||!cpu->fill)return BLT_ERR_NULL;
    if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
    if(!isfinite(x)||!isfinite(y))return BLT_ERR_UNSUPPORTED;
    if(x< -16||x>400||y< -16||y>464)return BLT_OK;
    int idx=type>=-1&&type<=10?type+1:12;
    int ellipse=type==7||type==10;
    int size=ellipse?3:((type==2||type==4||type==5)?5:4);
    /* Original ImageDraw endpoint coordinates truncate toward zero separately. */
    int left=(int)((double)x-size),top=(int)((double)y-size);
    int right=(int)((double)x+size),bottom=(int)((double)y+size);
    int w=right-left+1,h=bottom-top+1;
    if(w<1||w>11||h<1||h>11)return BLT_ERR_UNSUPPORTED;
    const ItemGlyph *glyph=NULL;int glyph_x=0,glyph_y=0;unsigned px=0,py=0;
    if(labels[idx]>=0){
        double tx=(double)x-3,ty=(double)y-5;
        int ix=(int)tx,iy=(int)ty;
        py=(unsigned)phase((float)(ty-iy),1,item_ymax[(int)labels[idx]]);
        px=(unsigned)phase((float)(tx-ix),0,0);
        glyph=&item_glyph_dictionary[item_glyph_index[(int)labels[idx]][py][px]];
        glyph_x=ix+glyph->ox-left;glyph_y=iy+glyph->oy-top;
    }
    if(!item_cache_attempted){
        item_cache_attempted=1;item_allocation=malloc(ITEM_CACHE*sizeof(*item_tiles)+31u);
        if(item_allocation){
            item_tiles=(ItemTile *)(void *)(((uintptr_t)item_allocation+31u)&~(uintptr_t)31u);
            memset(item_tiles,0,ITEM_CACHE*sizeof(*item_tiles));
        }
    }
    bool direct=x>=16&&y>=16;
    ItemTile *fast=direct?item_direct[idx][py][px]:NULL;
    if(item_key_matches(fast,idx,w,h,glyph,glyph_x,glyph_y)){
        ++target_item_cache_hits;return item_tile_draw(cpu,frame,fast,left,top);
    }
    unsigned set=item_set(idx,w,h,glyph,glyph_x,glyph_y);
    if(item_tiles)for(unsigned i=set*ITEM_WAYS;i<(set+1)*ITEM_WAYS;i++){
        ItemTile *t=&item_tiles[i];
        if(item_key_matches(t,idx,w,h,glyph,glyph_x,glyph_y)){
            if(direct)item_direct[idx][py][px]=t;
            ++target_item_cache_hits;return item_tile_draw(cpu,frame,t,left,top);
        }
    }
    ++target_item_cache_misses;
    /* The build loop assigns every pixel read below; hits need no scratch clear. */
    unsigned char rgb[121][3],opaque[121];uint16_t pixels[121];
    for(int row=0;row<h;row++)for(int col=0;col<w;col++){
        int i=row*w+col;
        int edge=col==0||row==0||col==w-1||row==h-1;
        int mask=ellipse?item_ellipses[h-6][w-6][i]:(edge?2:1);
        opaque[i]=(unsigned char)(mask!=0);
        for(int k=0;k<3;k++)rgb[i][k]=mask==2?(ellipse?(k==0?245:255):255):colors[idx][k];
    }
    if(glyph){
        const ItemGlyph *g=glyph;
        const unsigned char *alpha=item_glyph_alphas[g->alpha_index];
        const unsigned char ink[3]={15,20,30};
        for(int row=0;row<g->h;row++)for(int col=0;col<g->w;col++){
            unsigned a=alpha[row*g->w+col];if(!a)continue;
            int dx=glyph_x+col,dy=glyph_y+row;
            /* Never guess destination RGB if text escapes opaque item. */
            if(dx<0||dy<0||dx>=w||dy>=h||!opaque[dy*w+dx])return BLT_ERR_UNSUPPORTED;
            int i=dy*w+dx;
            for(int k=0;k<3;k++)rgb[i][k]=(unsigned char)((a*ink[k]+(255-a)*rgb[i][k]+127)/255);
        }
    }
    for(int i=0;i<w*h;i++)pixels[i]=opaque[i]?rgb565(rgb[i]):0xf81f;
    if(item_tiles){
        unsigned slot=set*ITEM_WAYS+(item_next[set]++&(ITEM_WAYS-1));
        uint64_t epoch=blt_demo_queue_source_epoch(cpu);
        if(epoch&&item_tiles[slot].queued_epoch==epoch)for(unsigned i=set*ITEM_WAYS;i<(set+1)*ITEM_WAYS;i++)
            if(item_tiles[i].queued_epoch!=epoch){slot=i;break;}
        for(unsigned i=set*ITEM_WAYS;i<(set+1)*ITEM_WAYS;i++)if(!item_tiles[i].valid){slot=i;break;}
        ItemTile *t=&item_tiles[slot];
        blt_result_t rc=BLT_OK;
        if(epoch&&t->queued_epoch==epoch)rc=blt_demo_queue_source_barrier(cpu,t,sizeof *t);
        if(rc!=BLT_OK)return rc;
        memcpy(t->pixels,pixels,(size_t)w*h*sizeof(*pixels));
        for(unsigned i=0;i<256;i++)t->gpu_pixels[i]=0xf81f;
        for(int row=0;row<h;row++)memcpy(t->gpu_pixels+(unsigned)row*16,pixels+row*w,(size_t)w*sizeof(*pixels));
        t->geometry=(blt_demo_model_geometry_t){{{65536,0,0,0,65536,0},(uint16_t)w,(uint16_t)h},0};
        t->idx=(uint8_t)idx;t->width=(uint8_t)w;t->height=(uint8_t)h;
        t->glyph=glyph;t->dx=(int16_t)glyph_x;t->dy=(int16_t)glyph_y;
        rc=blt_demo_keyed_runs_init((blt_demo_keyed_runs_t *)(void*)t->runs,t->pixels,(uint16_t)w,(uint16_t)h,0xf81f);
        if(rc!=BLT_OK)return rc;
        t->valid=1;
        if(direct)item_direct[idx][py][px]=t;
        return item_tile_draw(cpu,frame,t,left,top);
    }
    const target_game_sprite_t item={pixels,(uint16_t)w,(uint16_t)h,0,0};
    return target_game_sprite(cpu,frame,&item,(float)left,(float)top);
}
