#ifndef TARGET_PIXEL_TABLE_H
#define TARGET_PIXEL_TABLE_H
#include "pixel_table_data.inc"
/* A mask bit permits only source colors certified constant over that entire
 * classifier interval. All other angles retain the original geometry. */
static inline __attribute__((always_inline)) unsigned target_pixel_width(unsigned index,const uint16_t *end,const uint8_t *value,unsigned count,const uint8_t *coarse)
{
    unsigned width=coarse[index>>8];if(width)return width;
    unsigned lo=0,hi=count-1;
    while(lo<hi){unsigned mid=(lo+hi)/2;if(index>end[mid])lo=mid+1;else hi=mid;}
    return value[lo];
}
static int target_pixel_prepare(blt_demo_model_geometry_t *table,
    uint16_t width_end[128],uint8_t width_value[128],uint8_t width_coarse[256],unsigned *width_runs)
{
    *width_runs=0;
    const target_game_sprite_t *art[3]={&target_bullet_needle_art,&target_bullet_teardrop_art,&target_shot_chevron_art};
    for(unsigned k=0;k<3;k++){
        uint32_t h=2166136261u;
        for(unsigned i=0;i<256;i++)h=(h^art[k]->pixels[i])*16777619u;
        if(h!=pixel_art_hashes[k])return 0;
    }
    int32_t a=0,b=0;
    for(unsigned i=0;i<TARGET_PIXEL_BINS;i++){
        if(!(i&255)){a=pixel_anchors[i>>8][0];b=pixel_anchors[i>>8][1];}
        else{unsigned delta=pixel_delta[i];a+=(int)((delta&15)^8)-8;b+=(int)(((delta>>4)&15)^8)-8;}
        unsigned aa=a<0?(unsigned)-a:(unsigned)a,bb=b<0?(unsigned)-b:(unsigned)b;
        unsigned w=2*((8*(aa+bb)+65535)>>16);
        int32_t c=((16*65536)-(int32_t)(w-1)*(a+b)+1)>>1;
        int32_t f=((16*65536)-(int32_t)(w-1)*(a-b)+1)>>1;
        /* Derived from the very same integer w as the original record. A
           capacity refusal keeps the existing exact non-table fallback. */
        if(!i||width_value[*width_runs-1]!=w){
            if(*width_runs==128)return 0;
            width_value[(*width_runs)++]=(uint8_t)w;
        }
        width_end[*width_runs-1]=(uint16_t)i;
        if(!(i&255u))width_coarse[i>>8]=(uint8_t)w;
        else if(width_coarse[i>>8]!=w)width_coarse[i>>8]=0;
        table[i]=(blt_demo_model_geometry_t){{{a,b,c,-b,a,f},w,w},0};
    }
    return 1;
}
static inline int target_pixel_index(float angle,unsigned art,unsigned *index)
{
    union{float f;uint32_t u;}a={angle};unsigned magnitude=a.u&UINT32_C(0x7fffffff);
    if(!magnitude||magnitude>UINT32_C(0x40490fda))return 0;
    double scaled=(double)angle*TARGET_PIXEL_INV+32768.0;
    unsigned i=(unsigned)vector_geometry_floor(scaled),bit=i*3,shift=bit&7;
    unsigned mask=pixel_mask[bit>>3]>>shift;
    if(shift>5)mask|=(unsigned)pixel_mask[(bit>>3)+1]<<(8-shift);
    if(!(mask&(1u<<art)))return 0;
    *index=i;return 1;
}
#endif
