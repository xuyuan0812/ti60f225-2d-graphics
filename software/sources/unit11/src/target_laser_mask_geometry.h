#ifndef TARGET_LASER_MASK_GEOMETRY_H
#define TARGET_LASER_MASK_GEOMETRY_H
#include "target_laser_edges.h"
#include <math.h>
#include <string.h>
/* Geometry layout for mask-based laser jobs. */
#define LM_CONSTANT 16u
#define LM_RAW_LOW (1u<<18)
#define LM_RAW_HIGH (1u<<19)
static unsigned lm_ceil_row(double value)
{
    if(value<=0)return 0;
    if(value>=448)return 448;
    unsigned row=(unsigned)value;return row+((double)row<value);
}
static unsigned lm_end_row(double value)
{
    if(value<0)return 0;
    if(value>=447)return 448;
    return (unsigned)value+1u;
}
static uint32_t lm_point_bounds(double x)
{
    unsigned left=0,right=0;
    if(x>.001)left=x>=384.001?384u:(unsigned)(x-.001);
    if(x>-.001){
        if(x>=383.999)right=384;
        else{double value=x+.001;right=(unsigned)value;if((double)right<value)++right;}
    }
    return left|(right<<9)|(x<=384?LM_RAW_LOW:0)|(x>=0?LM_RAW_HIGH:0);
}
static bool lm_sample_valid(double ay,double dy,double offset,unsigned row)
{
    double n=(double)row+offset-ay;
    /* For same-sign binary64 operands, a numerator greater in magnitude than
       the denominator cannot round their quotient down to1: adjacent positive
       doubles differ by more than half the upward ulp at1. Preserve the rare
       opposite-sign underflow to signed zero with the original division.
       lm_prepare bounds both vertices by1e8, hence abs(dy)<=2e8. */
    if(dy>0){if(n>=0)return n<=dy;}
    else if(n<=0)return n>=dy;
    if(fabs(n)<0x1p-996){double t=n/dy;return t>=0&&t<=1;}
    return false;
}
static bool lm_vertex_valid(double y,unsigned row)
{return y>=(double)row-.001&&y<=(double)row+1.001;}
static bool lm_row_boundary_near(double y)
{
    /* Only y near a slab endpoint can change a ceil/end candidate after the
       original operations round. In [-2,450], their total binary64 rounding
       error is below1e-12; use1e-7 and retain every original check there.
       Farther endpoints cannot meet any of the448 visible row slabs. */
    if(y< -2||y>450)return false;
    double fraction=y-(double)(int)y;if(fraction<0)fraction+=1;
    return fabs(fraction-.001)<=1e-7||fabs(fraction-.999)<=1e-7;
}
static bool lm_prepare(const LaserRasterPoint v[4],LaserRasterGeometry *g)
{
    if(!v||!g)return false;
    memset(g->word+32,0,8u*sizeof(uint32_t));memcpy(g->vertex,v,sizeof g->vertex);
    for(unsigned k=0;k<4;k++)if(!isfinite(v[k].x)||!isfinite(v[k].y)||fabs(v[k].x)>1e8||fabs(v[k].y)>1e8)return false;
    bool boundary_near[4];
    for(unsigned k=0;k<4;k++)boundary_near[k]=lm_row_boundary_near(v[k].y);
    for(unsigned k=0;k<4;k++){
        unsigned first=lm_ceil_row(v[k].y-1.001),end=lm_end_row(v[k].y+.001);
        if(boundary_near[k]){
        if(first&&lm_vertex_valid(v[k].y,first-1))--first;
        if(first<448&&!lm_vertex_valid(v[k].y,first))++first;
        if(end<448&&lm_vertex_valid(v[k].y,end))++end;
        if(end>first&&!lm_vertex_valid(v[k].y,end-1))--end;
        }
        if(first<end){g->word[24+k*2]=lm_point_bounds(v[k].x);g->word[25+k*2]=(end<<16)|first;}
        else{g->word[24+k*2]=0;g->word[25+k*2]=0;}
        LaserRasterPoint a=v[k],b=v[(k+1)%4];double dx=b.x-a.x,dy=b.y-a.y;
        uint32_t *out=g->word+6*k;
        if(dy==0){memset(out,0,6u*sizeof(uint32_t));continue;}
        unsigned side=dy<0?2u:4u;bool positive=(dx>=0)==(dy>0);
        double offset=(side==4?positive:!positive)?1.001:-.001;
        double miny=a.y<b.y?a.y:b.y,maxy=a.y>b.y?a.y:b.y;
        first=lm_ceil_row(miny-offset);end=lm_end_row(maxy-offset);
        bool check=boundary_near[k]||boundary_near[(k+1)%4];
        if(check){
        if(first&&lm_sample_valid(a.y,dy,offset,first-1))--first;
        if(first<448&&!lm_sample_valid(a.y,dy,offset,first))++first;
        if(end<448&&lm_sample_valid(a.y,dy,offset,end))++end;
        if(end>first&&!lm_sample_valid(a.y,dy,offset,end-1))--end;
        }
        if(first>=end){memset(out,0,6u*sizeof(uint32_t));continue;}
        if(check&&(!lm_sample_valid(a.y,dy,offset,first)||!lm_sample_valid(a.y,dy,offset,end-1)))return false;
        out[4]=(end<<16)|first;
        /* Outside these one-pixel margins, all original interpolations have
           identical clipped bounds. With bounded 1e8 vertices their rounding
           error is below1e-6. The original vertices remain the exact fallback. */
        if(dx==0||(a.x< -1&&b.x< -1)||(a.x>385&&b.x>385)){
            uint32_t bounds=dx==0?lm_point_bounds(a.x):a.x< -1?LM_RAW_LOW:
                (384u|(384u<<9)|LM_RAW_HIGH);
            out[0]=bounds;out[1]=out[2]=out[3]=0;out[5]=side|LM_CONSTANT;continue;
        }
        /* One division supplies both Q32 coefficients. This only changes the
           certified approximation, never the exact raster fallback vertices.
           For accepted abs(slope)<=1e8, both original and this evaluation differ
           by <1e-5px over448 rows, including Q32 truncation. The unchanged GPU
           interval is +/-1e-4px and sends every boundary overlap to the original
           double row policy. No floating-point reassociation is used in Game. */
        double slope=dx/dy,x=a.x+((double)first+offset-a.y)*slope;
        if(!isfinite(x)||!isfinite(slope)||fabs(x)>1e8||fabs(slope)>1e8)return false;
        int64_t q=(int64_t)(x*4294967296.0),step=(int64_t)(slope*4294967296.0);
        out[0]=(uint32_t)q;out[1]=(uint32_t)((uint64_t)q>>32);
        out[2]=(uint32_t)step;out[3]=(uint32_t)((uint64_t)step>>32);out[5]=side;
    }
    return true;
}
static inline bool lm_has_rows(const LaserRasterGeometry *g)
{
    for(unsigned k=0;k<4;k++){
        uint32_t edge=g->word[k*6+4],vertex=g->word[25+k*2];
        if((edge&65535u)<(edge>>16)||(vertex&65535u)<(vertex>>16))return true;
    }
    return false;
}
#endif
