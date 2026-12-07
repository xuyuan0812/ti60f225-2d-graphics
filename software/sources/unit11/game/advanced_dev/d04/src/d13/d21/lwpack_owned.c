#include "lwpack_owned.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
struct lwpack_owner {rwp_data data;rwp_challenge_info challenge;lwpack_free_fn release;void*context;};
static int selected(int id){return id==205||id==207||id==217;}
static const lwpack_dataset*dataset(int id){if(!selected(id))return NULL;for(size_t i=0;i<lwpack_alias_count;i++)if(lwpack_aliases[i].id==id&&lwpack_aliases[i].dataset<lwpack_dataset_count)return lwpack_datasets+lwpack_aliases[i].dataset;return NULL;}
const rwp_challenge_info*lwpack_board3_challenge(int id){if(!dataset(id))return NULL;for(size_t i=0;i<lwpack_alias_count;i++)if(lwpack_catalog[i].current_spell==id)return lwpack_catalog+i;return NULL;}
static size_t bytes(const lwpack_dataset*d){
 if(!d||!d->view.fact_count||d->view.fact_count>65535||!d->view.sub_count||d->view.sub_count>65535)return 0;
 size_t a=sizeof(struct lwpack_owner),f=(size_t)d->view.fact_count*sizeof(rwp_fact),r=(size_t)d->view.sub_count*sizeof(rwp_sub_range);
 if(a>SIZE_MAX-f||a+f>SIZE_MAX-r)return 0;
 return a+f+r;
}
_Static_assert(sizeof(struct lwpack_owner)%_Alignof(rwp_fact)==0,"owner/facts alignment");
_Static_assert(sizeof(rwp_fact)%_Alignof(rwp_sub_range)==0,"facts/ranges alignment");
int lwpack_owner_build(const lwpack_dataset*d,const rwp_challenge_info*ch,lwpack_alloc_fn allocate,lwpack_free_fn release,void*context,lwpack_owner**out){
 if(!d||!ch||!selected(ch->current_spell)||!allocate||!release||!out||d->timeline_count>65535||!d->timeline||ch->pattern_sub>=d->view.sub_count)return 0;
 size_t total=bytes(d);if(!total)return 0;
 lwpack_owner*o=allocate(context,total);if(!o)return 0;
 rwp_fact*f=(rwp_fact*)(o+1);rwp_sub_range*r=(rwp_sub_range*)(f+d->view.fact_count);
 if(!lwpack_decode(&d->view,f,(size_t)d->view.fact_count*sizeof*f,r,(size_t)d->view.sub_count*sizeof*r)){release(context,o);return 0;}
 memset(o,0,sizeof*o);o->release=release;o->context=context;o->data.facts=f;o->data.ranges=r;o->data.sub_count=d->view.sub_count;o->data.timeline[0]=d->timeline;o->data.timeline_count[0]=(unsigned)d->timeline_count;o->challenge=*ch;o->challenge.data=&o->data;
 *out=o;return 1;
}
static void*allocate_default(void*ctx,size_t n){(void)ctx;return malloc(n);}
static void release_default(void*ctx,void*p){(void)ctx;free(p);}
int lwpack_owner_prepare(int id,lwpack_owner**out){const lwpack_dataset*d=dataset(id);const rwp_challenge_info*ch=lwpack_board3_challenge(id);return d&&ch&&lwpack_owner_build(d,ch,allocate_default,release_default,NULL,out);}
const rwp_challenge_info*lwpack_owner_challenge(const lwpack_owner*o){return o?&o->challenge:NULL;}
void lwpack_owner_release(lwpack_owner*o){if(o)o->release(o->context,o);}
size_t lwpack_owner_bytes(int id){return bytes(dataset(id));}
size_t lwpack_owner_max_bytes(void){const int ids[3]={205,207,217};size_t max=0;for(unsigned i=0;i<3;i++){size_t n=bytes(dataset(ids[i]));if(n>max)max=n;}return max;}
size_t lwpack_inventory_structural_bytes(void){size_t n=lwpack_dataset_count*sizeof(lwpack_dataset)+lwpack_alias_count*(sizeof(lwpack_alias)+sizeof(rwp_challenge_info));if(lwpack_dataset_count)n+=lwpack_datasets[0].view.words_bytes+lwpack_datasets[0].view.metadata_bytes+lwpack_datasets[0].view.types_bytes;for(size_t i=0;i<lwpack_dataset_count;i++)n+=lwpack_datasets[i].view.stream_bytes+lwpack_datasets[i].view.ranges_bytes+lwpack_datasets[i].timeline_count*sizeof(rwh_fact);return n;}
