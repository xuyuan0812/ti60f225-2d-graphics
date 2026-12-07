#include "target_enemy_sizes.h"
TargetEnemySizes *target_enemy_size_sink;
void target_enemy_sizes_reset(TargetEnemySizes *s)
{
    s->count=s->total=s->sorted=s->overflow=0;++s->serial;
    if(!s->count_only)memset(s->slot,0,sizeof s->slot);
}
void target_enemy_size_add(unsigned w,unsigned h)
{
    TargetEnemySizes *s=target_enemy_size_sink;if(!s)return;
    if(s->count_only){++s->total;return;}
    uint32_t key=(w<<16)|h;
    unsigned hash=(key*UINT32_C(0x9e3779b1))>>(32-TARGET_ENEMY_SIZE_HASH_BITS);
    while(s->slot[hash]){
        TargetEnemySizeRow *r=s->row+s->slot[hash]-1;
        if(r->width==w&&r->height==h){++r->count;++s->total;return;}
        hash=(hash+1)&(TARGET_ENEMY_SIZE_HASH-1);
    }
    if(s->count==TARGET_ENEMY_SIZE_CAPACITY){s->overflow=1;return;}
    s->row[s->count]=(TargetEnemySizeRow){w,h,1};
    s->slot[hash]=(uint16_t)++s->count;++s->total;
}
static int enemy_size_compare(const void *av,const void *bv)
{
    const TargetEnemySizeRow *a=av,*b=bv;
    unsigned aa=(unsigned)a->width*a->height,ba=(unsigned)b->width*b->height;
    if(aa!=ba)return aa>ba?-1:1;
    if(a->width!=b->width)return a->width>b->width?-1:1;
    return a->height>b->height?-1:a->height<b->height;
}
void target_enemy_sizes_sort(TargetEnemySizes *s)
{
    if(s->sorted)return;
    qsort(s->row,s->count,sizeof *s->row,enemy_size_compare);s->sorted=1;
    /* Hash indices are build-only; reset precedes the next collection. */
}
