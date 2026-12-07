/* Immutable process-lifetime art caches. Gameplay/collision geometry is not
 * consulted or changed here; the renderer supplies the original ANM canvas.
 * A tall80px canvas is two40px slices, retaining the existing64px blitter ABI. */
#include "target_lastword_boss_data.inc"
typedef struct {
 uint16_t width,height;const uint16_t *packed;
 uint16_t *pixels;bool attempted;target_game_sprite_t part[2];
} LastwordBossArt;
static LastwordBossArt lastword_boss_art[]={
 {48,64,boss147_0,NULL,false,{{0},{0}}},
 {64,80,boss147_1,NULL,false,{{0},{0}}},
 {48,80,boss147_2,NULL,false,{{0},{0}}}
};
static void lastword_boss_unpack(uint16_t *out,const uint16_t *source,unsigned pixels)
{
 unsigned used=0;
 while(used<pixels){
  unsigned token=*source++,count=(token&0x7fffu)+1u;
  if(token&0x8000u){uint16_t color=*source++;for(unsigned i=0;i<count;i++)out[used++]=color;}
  else{memcpy(out+used,source,count*sizeof(*out));source+=count;used+=count;}
 }
}
blt_result_t target_game_lastword_boss(const blt_demo_backend_t *cpu,uint32_t frame,
 float width,float height,float x,float y)
{
 if(!cpu||!cpu->fill)return BLT_ERR_NULL;
 if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
 LastwordBossArt *art=NULL;
 for(unsigned i=0;i<3;i++)if(width==lastword_boss_art[i].width&&height==lastword_boss_art[i].height){art=&lastword_boss_art[i];break;}
 if(!art)return BLT_ERR_UNSUPPORTED;
 if(!art->pixels){
  if(art->attempted)return target_game_sprite(cpu,frame,&target_enemy_heavy_art,x,y);
  art->attempted=true;
  uint16_t *pixels=malloc((size_t)art->width*art->height*sizeof(*pixels));
  /* Even memory pressure leaves a complete existing sprite, not a red block. */
  if(!pixels)return target_game_sprite(cpu,frame,&target_enemy_heavy_art,x,y);
  lastword_boss_unpack(pixels,art->packed,(unsigned)art->width*art->height);
  if(art->height<=64){art->part[0]=(target_game_sprite_t){pixels,art->width,art->height,art->width/2,art->height/2};}
  else{
   art->part[0]=(target_game_sprite_t){pixels,art->width,40,art->width/2,40};
   art->part[1]=(target_game_sprite_t){pixels+art->width*40u,art->width,40,art->width/2,0};
  }
  art->pixels=pixels;
 }
 blt_result_t rc=target_game_sprite_owned(cpu,frame,&art->part[0],x,y,NULL);
 if(rc!=BLT_OK||art->height<=64)return rc;
 return target_game_sprite_owned(cpu,frame,&art->part[1],x,y,NULL);
}
