#include "target_marker_raster.h"
#include "bitblt_demo_backends.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
static unsigned le16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static uint32_t le32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int find_axis(const uint8_t *keys,unsigned count,int width,int lo,int hi)
{
 for(unsigned i=0;i<count;i++)if(keys[i*3]==width&&keys[i*3+1]==lo&&keys[i*3+2]==hi)return (int)i;
 return -1;
}
/* Canonical tables are immutable. Repack only the requested alpha row;
 * every original RGBA8 byte and all geometry checks remain unchanged. */
__attribute__((section(".data"))) volatile uint32_t target_marker_row_cache_enabled=1;
static uint32_t *marker_row_rgba;
static const uint8_t *marker_row_source;
static unsigned marker_row_alpha,marker_row_sequences;
blt_result_t target_marker_layers(const TargetMarkerTables *t,const TargetMarkerView *v,
    uint8_t *focus,uint8_t *hurt,int *left,int *top)
{
 if(!t||!v||!focus||!hurt||!left||!top||!t->focus||!t->hurt)return BLT_ERR_NULL;
 if(v->alpha8>255||!isfinite(v->x)||!isfinite(v->y)||
    v->x< -64||v->x>448||v->y< -64||v->y>512)return BLT_ERR_UNSUPPORTED;
 if(t->focus_bytes<24||t->hurt_bytes<20||memcmp(t->focus,"FCS1",4)||memcmp(t->hurt,"HRT1",4))return BLT_ERR_UNSUPPORTED;
 unsigned sequences=le32(t->focus+16),indices=le32(t->focus+20);
 if(le32(t->focus+4)!=16||le32(t->focus+8)!=256||le32(t->focus+12)!=17||
    !sequences||sequences>1024||indices!=16*289||t->focus_bytes!=24u+indices*2u+sequences*1024u)return BLT_ERR_UNSUPPORTED;
 unsigned axes=le32(t->hurt+4),tiles=le32(t->hurt+8);
 if(!axes||axes>64||!tiles||tiles>4096||le32(t->hurt+12)!=8||
    t->hurt_bytes!=20u+axes*3u+axes*axes*4u+tiles*256u)return BLT_ERR_UNSUPPORTED;
 memset(focus,0,TARGET_MARKER_BYTES);memset(hurt,0,TARGET_MARKER_BYTES);
 double fx=floor((double)v->x),fy=floor((double)v->y);
 *left=(int)fx-8;*top=(int)fy-8;
 unsigned px=(unsigned)(((double)v->x-fx)*4),py=(unsigned)(((double)v->y-fy)*4);
 if(px>3||py>3)return BLT_ERR_UNSUPPORTED;
 const uint8_t *map=t->focus+24,*seq=map+indices*2;
 const uint8_t *palette=NULL;
 if(target_marker_row_cache_enabled&&t==&target_marker_tables&&!marker_row_rgba)
  marker_row_rgba=malloc(1024u*sizeof *marker_row_rgba);
 if(marker_row_rgba&&target_marker_row_cache_enabled&&t==&target_marker_tables){
  if(marker_row_source!=seq||marker_row_alpha!=v->alpha8||marker_row_sequences!=sequences){
   for(unsigned n=0;n<sequences;n++)memcpy(&marker_row_rgba[n],seq+n*1024+v->alpha8*4,4);
   marker_row_alpha=v->alpha8;marker_row_sequences=sequences;marker_row_source=seq;
  }
  palette=(const uint8_t *)(const void *)marker_row_rgba;
 }
 for(unsigned i=0;i<289;i++){
  unsigned n=le16(map+((py*4+px)*289+i)*2);
  if(n>=sequences)return BLT_ERR_UNSUPPORTED;
  memcpy(focus+i*4,palette?palette+n*4:seq+n*1024+v->alpha8*4,4);
 }
 if(!v->geometry_valid)return BLT_OK; /* Descriptor still makes locator hollow. */
 if(sizeof(float)!=4)return BLT_ERR_UNSUPPORTED;
 uint32_t half_bits;memcpy(&half_bits,&v->half,4);
 if(half_bits!=le32(t->hurt+16)||!isfinite(v->half)||v->half<0)
  return BLT_ERR_UNSUPPORTED;
 double x0=(double)v->x-v->half,x1=(double)v->x+v->half;
 double y0=(double)v->y-v->half,y1=(double)v->y+v->half;
 int hl=(int)floor(x0)-2,ht=(int)floor(y0)-2;
 int w=(int)ceil(x1)-hl+3,h=(int)ceil(y1)-ht+3;
 int ax=find_axis(t->hurt+20,axes,w,(int)((x0-hl)*16),(int)((x1-hl)*16));
 int ay=find_axis(t->hurt+20,axes,h,(int)((y0-ht)*16),(int)((y1-ht)*16));
 if(ax<0||ay<0||w>8||h>8||hl<*left||ht<*top||hl+w>*left+17||ht+h>*top+17)return BLT_ERR_UNSUPPORTED;
 const uint8_t *hm=t->hurt+20+axes*3;
 unsigned tile=le16(hm+(((v->can_kill!=0)*axes+(unsigned)ay)*axes+(unsigned)ax)*2);
 if(tile>=tiles)return BLT_ERR_UNSUPPORTED;
 const uint8_t *pixels=hm+axes*axes*4+tile*256;
 for(int row=0;row<h;row++)memcpy(hurt+((ht-*top+row)*17+hl-*left)*4,pixels+row*8*4,(size_t)w*4);
 return BLT_OK;
}
blt_result_t target_marker_draw(const blt_demo_backend_t *cpu,uint32_t frame,
 const TargetMarkerTables *tables,const TargetMarkerView *view)
{
 uint8_t focus[TARGET_MARKER_BYTES],hurt[TARGET_MARKER_BYTES];int left,top;
 if(!cpu||!view)return BLT_ERR_NULL;
 if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
 if(!isfinite(view->x)||!isfinite(view->y))return BLT_ERR_UNSUPPORTED;
 if(view->x< -17||view->x>401||view->y< -17||view->y>465)return BLT_OK;
 blt_result_t rc=target_marker_layers(tables,view,focus,hurt,&left,&top);
 if(rc!=BLT_OK)return rc;
 int l=left<0?0:left,r=left+17>384?384:left+17;
 int t=top<0?0:top,b=top+17>448?448:top+17;
 if(l>=r||t>=b)return BLT_OK;
 return blt_demo_cpu_overlay2(cpu,frame+2u*((uint32_t)(t+16)*640u+(uint32_t)(l+128)),640,
     focus,hurt,17,17,(uint16_t)(l-left),(uint16_t)(t-top),(uint16_t)(r-l),(uint16_t)(b-t));
}
