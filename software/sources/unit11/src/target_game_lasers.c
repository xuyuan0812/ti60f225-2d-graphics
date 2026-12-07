#include "target_game_lasers.h"
#include "target_game_sprite.h"
#include "target_global_alpha.h"
#include "campaign_stage3.h"
#include "campaign_stage4b.h"
#include "campaign_stage5.h"
#include "campaign_final.h"
#include "campaign_extra.h"
#include "campaign_lastword.h"
#include <math.h>
#include <string.h>
#include "bitblt_demo_backends.h"
#define TRY(e) do{blt_result_t rc_=(e);if(rc_!=BLT_OK)return rc_;}while(0)
#include "target_laser_edges.h"
typedef LaserRasterPoint Point;
#include "target_laser_basis.inc"
#include "target_laser_mask_geometry.h"
static int bounded(float x){
 union {float f;uint32_t word;} value={.f=x};
 return (value.word&UINT32_C(0x7fffffff))<=UINT32_C(0x49742400);
}
static void extent(double x,double *lo,double *hi)
{if(x<*lo)*lo=x;if(x>*hi)*hi=x;}
/* Reuse the draw vertices; no extra trig, row scan or collision probes.
 * Two edge normals plus the viewport axes reject an offscreen diagonal whose
 * bounding box alone overlaps the viewport. Keep the full raster canvas size. */
static void laser_size_sample(const Point v[4])
{
    double lx=v[0].x,rx=lx,ty=v[0].y,by=ty;
    for(unsigned k=1;k<4;k++){extent(v[k].x,&lx,&rx);extent(v[k].y,&ty,&by);}
    if(rx<-.001||lx>384.001||by<-.001||ty>448.001)return;
    for(unsigned edge=0;edge<2;edge++){
        double nx=v[edge].y-v[edge+1].y,ny=v[edge+1].x-v[edge].x;
        double low=v[0].x*nx+v[0].y*ny,high=low;
        for(unsigned k=1;k<4;k++)extent(v[k].x*nx+v[k].y*ny,&low,&high);
        double view_low=(nx<0?nx*384:0)+(ny<0?ny*448:0);
        double view_high=(nx>0?nx*384:0)+(ny>0?ny*448:0);
        double tolerance=.001*(fabs(nx)+fabs(ny))+1e-7;
        if(high<view_low-tolerance||low>view_high+tolerance)return;
    }
    int left=(int)floor(lx-.001),top=(int)floor(ty-.001);
    unsigned w=(unsigned)((int)ceil(rx+.001)-left);
    unsigned h=(unsigned)((int)ceil(by+.001)-top);
    target_game_bullet_size_rect(left,top,w,h);
}
/* Only adjacent opaque fills of the same color may share coverage. Keep two
 * conservative disjoint intervals per row. Dropping a third interval loses an
 * optimization, never pixels: every retained interval was actually submitted. */
typedef struct {uint16_t left[2],right[2];uint32_t epoch;} LaserCoveredRow;
typedef struct {LaserCoveredRow row[448];uint32_t epoch,full_rows;uint16_t color;bool valid;} LaserCoverage;
static void laser_coverage_color(LaserCoverage *c,uint16_t color)
{
    if(!c|| (c->valid&&c->color==color))return;
    c->valid=true;c->color=color;c->full_rows=0;
    if(!++c->epoch){memset(c->row,0,sizeof c->row);c->epoch=1;}
}
static bool laser_covered(const LaserCoverage *c,unsigned y,unsigned left,unsigned right)
{
    if(!c||c->row[y].epoch!=c->epoch)return false;
    const LaserCoveredRow *r=&c->row[y];
    return (left>=r->left[0]&&right<=r->right[0])||(left>=r->left[1]&&right<=r->right[1]);
}
static void laser_cover(LaserCoverage *c,unsigned y,unsigned left,unsigned right)
{
    if(!c)return;
    LaserCoveredRow *r=&c->row[y];
    unsigned l[3]={left,0,0},h[3]={right,0,0},count=1;
    if(r->epoch==c->epoch){
        if(r->left[0]==0&&r->right[0]==384)return;
        for(unsigned k=0;k<2;k++)if(r->right[k]>r->left[k]){l[count]=r->left[k];h[count++]=r->right[k];}
    }
    for(unsigned i=1;i<count;i++)for(unsigned j=i;j>0&&l[j]<l[j-1];j--){
        unsigned t=l[j];l[j]=l[j-1];l[j-1]=t;t=h[j];h[j]=h[j-1];h[j-1]=t;
    }
    unsigned merged=0;
    for(unsigned k=0;k<count;k++){
        if(merged&&l[k]<=h[merged-1]){if(h[k]>h[merged-1])h[merged-1]=h[k];}
        else{l[merged]=l[k];h[merged++]=h[k];}
    }
    if(merged==3){
        unsigned drop=0;for(unsigned k=1;k<3;k++)if(h[k]-l[k]<h[drop]-l[drop])drop=k;
        for(unsigned k=drop;k<2;k++){l[k]=l[k+1];h[k]=h[k+1];}merged=2;
    }
    r->epoch=c->epoch;
    for(unsigned k=0;k<2;k++){r->left[k]=k<merged?l[k]:0;r->right[k]=k<merged?h[k]:0;}
    if(r->left[0]==0&&r->right[0]==384)++c->full_rows;
}
static blt_result_t laser_fill(const blt_demo_backend_t *cpu,uint32_t frame,int left,int right,int top,int height,
    uint16_t color,LaserCoverage *coverage)
{
    blt_result_t rc=cpu->fill(cpu->ctx,frame+2u*((uint32_t)(top+16)*640u+(uint32_t)(left+128)),640,
        (uint16_t)(right-left),(uint16_t)height,color,1);
    if(rc==BLT_OK)for(int y=top;y<top+height;y++)laser_cover(coverage,(unsigned)y,(unsigned)left,(unsigned)right);
    return rc;
}
static void laser_row_exact(const Point v[4],int y,double *low,double *high)
{
    double top=(double)y-.001,bottom=(double)y+1.001;
    *low=1e30;*high=-1e30;
    for(unsigned k=0;k<4;k++){
        Point a=v[k],b=v[(k+1)%4];
        if(a.y>=top&&a.y<=bottom)extent(a.x,low,high);
        if(a.y!=b.y){
            double t=(top-a.y)/(b.y-a.y);
            if(t>=0&&t<=1)extent(a.x+t*(b.x-a.x),low,high);
            t=(bottom-a.y)/(b.y-a.y);
            if(t>=0&&t<=1)extent(a.x+t*(b.x-a.x),low,high);
        }
    }
}
uint32_t target_laser_exact_span(const LaserRasterGeometry *geometry,unsigned y)
{
    if(!geometry||y>=448)return 0;
    double low,high;laser_row_exact(geometry->vertex,(int)y,&low,&high);
    if(low>high||high<0||low>384)return 0;
    low=low<.001?0:low-.001;high=high>383.999?384:high+.001;
    unsigned left=(unsigned)low,right=(unsigned)high;if((double)right<high)++right;
    return right>left?(right<<9)|left:0;
}
volatile uint32_t target_laser_fixed_rows,target_laser_exact_rows,target_laser_rectangles;
uint32_t target_laser_active_count;
/* A convex rectangle has one left and one right edge in rows containing no
 * vertex. Only one of each edge's two slab intersections can be its extremum.
 * Advance that extremum with integerQ32.32. Quantization over448 rows plus the
 * original binary64 operations is below0.00001px in this bounded domain; use a
 * wider0.0001 interval and recompute every ambiguous/vertex row exactly. */
static bool laser_prepare_edges(const Point v[4],LaserRasterGeometry *g)
{
    memset(g->word+24,0,16u*sizeof(uint32_t));memcpy(g->vertex,v,sizeof g->vertex);
    for(unsigned k=0;k<4;k++){
        if(!isfinite(v[k].x)||!isfinite(v[k].y)||fabs(v[k].x)>1e8||fabs(v[k].y)>1e8)return false;
        if(v[k].y>=-2&&v[k].y<=450){
            int base=(int)floor(v[k].y);
            for(int y=base-2;y<=base+2;y++)if(y>=0&&y<448&&
                v[k].y>=(double)y-.001-1e-7&&v[k].y<=(double)y+1.001+1e-7)
                g->word[24+(unsigned)y/32]|=UINT32_C(1)<<((unsigned)y%32);
        }
    }
    for(unsigned k=0;k<4;k++){
        uint32_t *out=g->word+6*k;
        Point a=v[k],b=v[(k+1)%4];double dy=b.y-a.y,dx=b.x-a.x;
        if(dy==0){memset(out,0,6u*sizeof(uint32_t));continue;}
        double miny=a.y<b.y?a.y:b.y,maxy=a.y>b.y?a.y:b.y;
        double begin=miny+.001,end=maxy-1.001;
        int first=begin<0?0:begin>=447?448:(int)begin+1;
        int last=end<=0?0:end>=448?448:(int)end+((double)(int)end<end);
        if(first>=last){memset(out,0,6u*sizeof(uint32_t));continue;}
        unsigned side=dy<0?LASER_ROW_LEFT:LASER_ROW_RIGHT;
        bool positive=(dx>=0)==(dy>0);
        double offset=(side==LASER_ROW_RIGHT?positive:!positive)?1.001:-.001;
        double slope=dx/dy,x=a.x+(((double)first+offset-a.y)/dy)*dx;
        if(!isfinite(x)||!isfinite(slope)||fabs(x)>1e8||fabs(slope)>1e8)return false;
        int64_t q=(int64_t)(x*4294967296.0),step=(int64_t)(slope*4294967296.0);
        out[0]=(uint32_t)q;out[1]=(uint32_t)((uint64_t)q>>32);
        out[2]=(uint32_t)step;out[3]=(uint32_t)((uint64_t)step>>32);
        out[4]=((uint32_t)last<<16)|(unsigned)first;out[5]=side;
    }
    return true;
}
bool target_laser_prepare_geometry(const LaserRasterPoint vertex[4],LaserRasterGeometry *geometry)
{return vertex&&geometry&&laser_prepare_edges(vertex,geometry);}
static void laser_fixed_rows(const LaserRasterGeometry *g,LaserCoverage *coverage,
    uint16_t left[448],uint16_t right[448],uint8_t flags[448])
{
    memset(flags,0,448);
    for(unsigned y=0;y<448;y++)if(g->word[24+y/32]&(UINT32_C(1)<<(y%32)))flags[y]=LASER_ROW_UNCERTAIN;
    for(unsigned k=0;k<4;k++){
        const uint32_t *edge=g->word+6*k;unsigned first=edge[4]&65535u,last=edge[4]>>16,side=edge[5];
        int64_t q=(int64_t)(((uint64_t)edge[1]<<32)|edge[0]);
        int64_t step=(int64_t)(((uint64_t)edge[3]<<32)|edge[2]);
        for(unsigned y=first;y<last;y++,q+=step){
            if((flags[y]&LASER_ROW_UNCERTAIN)||laser_covered(coverage,y,0,384))continue;
            uint32_t fraction=(uint32_t)q;int whole=(int32_t)((uint64_t)q>>32);
            uint32_t boundary=side==LASER_ROW_LEFT?LASER_Q_TOLERANCE:UINT32_MAX-(LASER_Q_TOLERANCE-1u);
            if((flags[y]&side)||fraction-boundary+LASER_Q_ERROR<=2u*LASER_Q_ERROR||
               (side==LASER_ROW_LEFT&&((whole==384&&fraction<=LASER_Q_ERROR)||(whole==383&&fraction>=UINT32_MAX-LASER_Q_ERROR)))||
               (side==LASER_ROW_RIGHT&&((whole==0&&fraction<=LASER_Q_ERROR)||(whole== -1&&fraction>=UINT32_MAX-LASER_Q_ERROR)))){
                flags[y]|=LASER_ROW_UNCERTAIN;continue;
            }
            int value;
            if(side==LASER_ROW_LEFT){
                value=whole-(fraction<LASER_Q_TOLERANCE);
                if(whole>384||(whole==384&&fraction))flags[y]|=LASER_ROW_OFFSCREEN;
                left[y]=(uint16_t)(value<0?0:value>384?384:value);
            }else{
                value=whole+1+(fraction>UINT32_MAX-(LASER_Q_TOLERANCE-1u));
                if(whole<0)flags[y]|=LASER_ROW_OFFSCREEN;
                right[y]=(uint16_t)(value<0?0:value>384?384:value);
            }
            flags[y]|=(uint8_t)side;
        }
    }
}
/* Keep the scalar scan converter and its row arrays off the GPU hot path. */
static __attribute__((noinline)) blt_result_t laser_raster_fallback(
    const blt_demo_backend_t *cpu,uint32_t frame,const Point v[4],uint16_t color,
    LaserCoverage *coverage,bool gpu,bool mask)
{
    bool queued=blt_demo_queue_backend(cpu);
    LaserRasterGeometry geometry;
    uint16_t fixed_left[448],fixed_right[448];uint8_t row_flags[448];
    bool fixed=queued&&laser_prepare_edges(v,&geometry);
    if(fixed&&gpu&&!mask){
        ++target_laser_rectangles;
        return blt_demo_queue_laser(cpu,frame,&geometry,color);
    }
    if(fixed)laser_fixed_rows(&geometry,coverage,fixed_left,fixed_right,row_flags);
    unsigned fast_rows=0,exact_rows=0;++target_laser_rectangles;
    int first_y=0,end_y=448;
    if(queued){
        double min_y=v[0].y,max_y=v[0].y;
        for(unsigned k=1;k<4;k++)extent(v[k].y,&min_y,&max_y);
        /* The original slab extends 1.001px beyond its row. Two extra rows
         * conservatively include both slab endpoints and all rounding error. */
        if(isfinite(min_y)&&isfinite(max_y)){
            if(min_y>450||max_y< -2)return BLT_OK;
            if(min_y>2)first_y=(int)floor(min_y)-2;
            if(max_y<446)end_y=(int)ceil(max_y)+2;
        }
    }
    int run_left=0,run_right=0,run_top=0,run_height=0;
    for(int y=first_y;y<=end_y;y++){
        int left=0,right=0;
        if(y<end_y&&!laser_covered(coverage,(unsigned)y,0,384)){
            if(fixed&&!(row_flags[y]&LASER_ROW_UNCERTAIN)){
                if((row_flags[y]&(LASER_ROW_LEFT|LASER_ROW_RIGHT|LASER_ROW_OFFSCREEN))==(LASER_ROW_LEFT|LASER_ROW_RIGHT)){
                    left=fixed_left[y];right=fixed_right[y];
                }
                ++fast_rows;
            }else{
                double low,high;laser_row_exact(v,y,&low,&high);++exact_rows;
                if(low<=high&&high>=0&&low<=384){
                    if(queued){
                        low=low<.001?0:low-.001;high=high>383.999?384:high+.001;
                        left=(int)low;right=(int)high;if((double)right<high)++right;
                    }else{
                        low=fmax(0,low-.001);high=fmin(384,high+.001);
                        left=(int)floor(low);right=(int)ceil(high);
                    }
                }
            }
            if(right>left&&laser_covered(coverage,(unsigned)y,(unsigned)left,(unsigned)right))left=right=0;
        }
        if(queued){
            if(run_height&&right>left&&left==run_left&&right==run_right){++run_height;continue;}
            if(run_height)TRY(laser_fill(cpu,frame,run_left,run_right,run_top,run_height,color,coverage));
            run_height=0;
            if(right>left){run_left=left;run_right=right;run_top=y;run_height=1;}
        }else if(right>left)TRY(cpu->fill(cpu->ctx,frame+2u*((uint32_t)(y+16)*640u+(uint32_t)(left+128)),640,(uint16_t)(right-left),1,color,1));
    }
    target_laser_fixed_rows+=fast_rows;target_laser_exact_rows+=exact_rows;
    return BLT_OK;
}
/* Bound all four original transformed vertices before their eight divisions.
 * These numerator-space bounds use an extra two pixels beyond the established
 * [-2,386]x[-2,450] cull. Bounded inputs and norm in(0.5,2) keep all arithmetic
 * below1e7, with binary64 rounding error below1e-7px. The extra margin therefore
 * makes this a subset of the existing exact-vertex cull, including its edges. */
static bool laser_outside_coarse(const rl_rect*r,double co,double si,double norm)
{
 if(!(norm>.5&&norm<2))return false;
 double x=(double)r->center.x-r->origin.x,y=(double)r->center.y-r->origin.y;
 double hx=(double)r->size.x/2,hy=(double)r->size.y/2;
 double center=x*co-y*si,radius=fabs(co)*hx+fabs(si)*hy;
 if(center-radius>(388.-r->origin.x)*norm||center+radius<(-4.-r->origin.x)*norm)return true;
 center=x*si+y*co;radius=fabs(si)*hx+fabs(co)*hy;
 return center-radius>(452.-r->origin.y)*norm||center+radius<(-4.-r->origin.y)*norm;
}
static blt_result_t laser_rect(const blt_demo_backend_t *cpu,uint32_t frame,
                                  const rl_rect *r,uint16_t color,LaserCoverage *coverage,bool measure)
{
    Point v[4]; double co,si,norm;
    static const int sx[4]={-1,1,1,-1},sy[4]={-1,-1,1,1};
    if(!cpu||!cpu->fill||!r)return BLT_ERR_NULL;
    if(frame!=DEMO9_FRAME_A&&frame!=DEMO9_FRAME_B)return BLT_ERR_RANGE;
    if(!bounded(r->center.x)||!bounded(r->center.y)||!bounded(r->origin.x)||
       !bounded(r->origin.y)||!bounded(r->size.x)||!bounded(r->size.y)||
       !bounded(r->angle)||r->size.x<0||r->size.y<0)return BLT_ERR_GEOMETRY;
    laser_coverage_color(coverage,color);
    bool sample=measure&&(target_game_bullet_size_sink||target_enemy_size_sink);
    if(coverage&&coverage->full_rows==448&&!sample)return BLT_OK;
    bool gpu=blt_demo_queue_laser_backend(cpu);
    /* Same float trig basis as rl_collide; doubles only bound raster arithmetic. */
    if(gpu){const LaserBasis *basis=laser_basis_find(r->angle);co=basis->cosine;si=basis->sine;}
    else{co=cosf(r->angle);si=sinf(r->angle);}
    norm=co*co+si*si;
    if(gpu&&laser_outside_coarse(r,co,si,norm)){++target_laser_rectangles;return BLT_OK;}
    for(unsigned k=0;k<4;k++){
        double x=(double)r->center.x-r->origin.x+sx[k]*(double)r->size.x/2;
        double y=(double)r->center.y-r->origin.y+sy[k]*(double)r->size.y/2;
        v[k]=(Point){r->origin.x+(x*co-y*si)/norm,r->origin.y+(x*si+y*co)/norm};
    }
    if(sample)laser_size_sample(v);
    if(coverage&&coverage->full_rows==448)return BLT_OK;
    if(gpu){
        double min_y=v[0].y,max_y=v[0].y,min_x=v[0].x,max_x=v[0].x;
        for(unsigned k=1;k<4;k++){extent(v[k].y,&min_y,&max_y);extent(v[k].x,&min_x,&max_x);}
        /* Same conservative two-row margin already used by the queued scalar
           path, before spending time capturing an entirely invisible beam. */
        if(min_y>450||max_y< -2||min_x>386||max_x< -2){++target_laser_rectangles;return BLT_OK;}
    }
    /* Intersect convex rectangle with each pixel-row slab. Taking its x extent
     * covers every intersected pixel, including diagonal edge cells. Outward
     * 0.001 pixel tolerance is raster policy, not an engine hitbox modification.
     * 448 rows * 4 edges: independent of offscreen size and no large allocation. */
    LaserRasterGeometry geometry;
    bool mask=blt_demo_queue_laser_mask_backend(cpu);
    if(blt_demo_queue_laser_vertices_backend(cpu)){
        ++target_laser_rectangles;
        return blt_demo_queue_laser_vertices(cpu,frame,v,color);
    }
    if(mask&&lm_prepare(v,&geometry)){
        ++target_laser_rectangles;
        if(!lm_has_rows(&geometry))return BLT_OK;
        return blt_demo_queue_laser(cpu,frame,&geometry,color);
    }
    return laser_raster_fallback(cpu,frame,v,color,coverage,gpu,mask);
}

blt_result_t target_game_laser_rect(const blt_demo_backend_t *cpu,uint32_t frame,const rl_rect *r,uint16_t color)
{return laser_rect(cpu,frame,r,color,NULL,true);}
static __attribute__((noinline)) blt_result_t paint(const blt_demo_backend_t *cpu,uint32_t frame,
                          const rl_pool *pool,const rl_rect *probes,unsigned count)
{
    if(!pool||(!probes&&count))return BLT_ERR_NULL;
    if(count>RL_CAPACITY*3u)return BLT_ERR_GEOMETRY;
    LaserCoverage state;LaserCoverage *coverage=NULL;
    if(blt_demo_queue_backend(cpu)&&!blt_demo_queue_laser_backend(cpu)){
        memset(&state,0,sizeof state);coverage=&state;
    }
    for(unsigned k=0;k<RL_CAPACITY;k++)if(pool->laser[k].in_use){
        ++target_laser_active_count;
        const rl_laser *l=&pool->laser[k];
        if(!bounded(l->d.start)||!bounded(l->d.end)||!bounded(l->draw_width)||l->draw_width<0)
            return BLT_ERR_GEOMETRY;
        rl_rect r={{l->d.origin.x+(l->d.start+l->d.end)/2,l->d.origin.y},
                   {fabsf(l->d.end-l->d.start),l->draw_width},l->d.origin,l->d.angle,0};
        /* Show active/spawning/shrinking beams even alpha=0 as early warning.
         * State changes and widths come from game; never call rl_tick here. */
        uint16_t color=l->state==RL_ACTIVE?0xf81f:0x7810;
        unsigned alpha=l->alpha>255?255:l->alpha;
        if(alpha&&alpha<255){
            /* Each beam composites independently. The opaque cross-beam
             * coverage cache cannot discard overlapping translucent pixels. */
            TargetAlphaSolid context;blt_demo_backend_t blended;
            target_alpha_solid_backend(cpu,(uint8_t)alpha,&context,&blended);
            TRY(laser_rect(&blended,frame,&r,color,NULL,true));
        }else TRY(laser_rect(cpu,frame,&r,color,coverage,true));
    }
    for(unsigned k=0;k<count;k++){
        rl_rect r=probes[k];
        if(r.size.x<0||r.size.y<0)return BLT_ERR_GEOMETRY;
        /* Actual collision tests use player local half=(.825,.825). Expand by
         * that exact full amount to show center-danger region, not graze48. */
        r.size.x+=1.65f;r.size.y+=1.65f;
        TRY(laser_rect(cpu,frame,&r,0xfd20,coverage,false));
    }
    return BLT_OK;
}
#define ROUTE(type,vtype,getter,visual) do {const type *p=(getter)(g);const vtype *v=(visual)(g); \
    if(!p||!v){return BLT_ERR_NULL;} \
    return paint(cpu,frame,&p->lasers,v->laser_probes,v->laser_probe_count);}while(0)
blt_result_t target_game_lasers(const blt_demo_backend_t *cpu,uint32_t frame,const Game *g)
{
    target_laser_active_count=0;
    if(!g)return BLT_ERR_NULL;
    if(g->lastword_stage){ROUTE(rwp_state,CampaignLastwordVisual,campaign_lastword_program,campaign_lastword_visual);}
    if(g->stage==8){ROUTE(rxp_state,CampaignExtraVisual,campaign_extra_program,campaign_extra_visual);}
    if(g->stage>=6){ROUTE(r6p_state,CampaignFinalVisual,campaign_final_program,campaign_final_visual);}
    if(g->stage==5){ROUTE(r5p_state,CampaignStage5Visual,campaign_stage5_program,campaign_stage5_visual);}
    if(g->stage==4){ROUTE(r4b_state,CampaignStage4BVisual,campaign_stage4b_program,campaign_stage4b_visual);}
    if(g->stage==3){ROUTE(r3p_state,CampaignStage3Visual,campaign_stage3_program,campaign_stage3_visual);}
    return BLT_OK; /* No rl_pool in Stage1/2 engines. */
}
