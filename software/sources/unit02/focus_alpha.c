#include "focus_alpha.h"
#include <math.h>
#include <string.h>
uint16_t focus_alpha_reference(uint16_t s,uint16_t d,uint8_t a)
{
 unsigned r=(((s>>11)&31)*a+((d>>11)&31)*(255u-a)+127u)/255u;
 unsigned g=(((s>>5)&63)*a+((d>>5)&63)*(255u-a)+127u)/255u;
 unsigned b=((s&31)*a+(d&31)*(255u-a)+127u)/255u;
 return (uint16_t)((r<<11)|(g<<5)|b);
}
blt_result_t focus_alpha_prepare(const TargetMarkerTables *tables,const TargetMarkerView *v,
 uint32_t frame,FocusAlphaTile *o)
{
 if(!tables||!v||!o)return BLT_ERR_NULL;
 memset(o,0,sizeof(*o));
 if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
 if(!isfinite(v->x)||!isfinite(v->y)||v->alpha8>255)return BLT_ERR_UNSUPPORTED;
 if(v->x< -17||v->x>401||v->y< -17||v->y>465)return BLT_OK;
 /* Original immutable focus geometry at full opacity, deliberately binary mask.
  * White RGB565/global alpha is NOT original RGBA8 antialias/colour equivalence.
  * Hurt layer remains wholly on original renderer path, not submitted here. */
 uint8_t rgba[TARGET_MARKER_BYTES],unused[TARGET_MARKER_BYTES];int left,top;
 TargetMarkerView shape=*v;shape.alpha8=255;shape.geometry_valid=0;
 blt_result_t rc=target_marker_layers(tables,&shape,rgba,unused,&left,&top);
 if(rc!=BLT_OK)return rc;
 for(unsigned i=0;i<FA_PIXELS;i++)o->pixels[i]=FA_KEY;
 for(unsigned y=0;y<17;y++)for(unsigned x=0;x<17;x++)
  if(rgba[(y*17+x)*4+3])o->pixels[y*FA_PITCH+x]=FA_RING;
 int l=left<0?0:left,t=top<0?0:top,r=left+17,b=top+17;
 if(r>384)r=384;
 if(b>448)b=448;
 if(l>=r||t>=b)return BLT_OK;
 o->sx=(uint16_t)(l-left);o->sy=(uint16_t)(t-top);
 o->width=(uint16_t)(r-l);o->height=(uint16_t)(b-t);
 o->destination=frame+2u*((uint32_t)(t+16)*640u+(uint32_t)(l+128));
 o->alpha=(uint8_t)v->alpha8;o->visible=1;return BLT_OK;
}
blt_result_t focus_alpha_submit(FocusAlphaPort *p,const FocusAlphaTile *t)
{
 if(!p||!t)return BLT_ERR_NULL;
 if(!p->enabled)return BLT_ERR_UNSUPPORTED; /* caller keeps original default */
 if(p->frozen||p->busy)return BLT_ERR_BUSY;
 if(!p->staging||!p->health||!p->publish||!p->finish)return BLT_ERR_NULL;
 if(!t->visible)return BLT_OK;
 if(!t->width||!t->height||t->sx+t->width>17||t->sy+t->height>17||
    (p->staging_address&1u)||((uintptr_t)p->staging&1u))return BLT_ERR_GEOMETRY;
 if(p->staging_address<BLT_ASSET_BASE ||
    (uint64_t)p->staging_address+FA_PIXELS*2u>BLT_GRAPHICS_END)return BLT_ERR_RANGE;
 blt_result_t rc=p->health(p->ctx,t->destination);if(rc!=BLT_OK)return rc;
 /* Exclusive 612-byte staging reservation and cache policy are caller contracts.
  * Existing real driver enforces capabilities/range/stride/nonoverlap before START. */
 p->busy=true;
 for(unsigned i=0;i<FA_PIXELS;i++)p->staging[i]=t->pixels[i];
 rc=p->publish(p->ctx);
 if(rc!=BLT_OK){p->frozen=true;return rc;}
 rc=blt_driver_key_alpha(p->staging_address+2u*(t->sy*FA_PITCH+t->sx),
    FA_PITCH,t->destination,640,t->width,t->height,FA_KEY,t->alpha,1);
 blt_result_t first=rc, completed=p->finish(p->ctx,rc);
 rc=first==BLT_OK?completed:first;
 if(rc!=BLT_OK){p->frozen=true;return rc;} /* no CPU retry after selection */
 rc=p->health(p->ctx,t->destination);
 if(rc!=BLT_OK){p->frozen=true;return rc;}
 p->busy=false;return BLT_OK;
}
