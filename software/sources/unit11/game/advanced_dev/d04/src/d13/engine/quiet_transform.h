#ifndef CAMPAIGN_QUIET_TRANSFORM_H
#define CAMPAIGN_QUIET_TRANSFORM_H
#include <stddef.h>
#include <string.h>
/* Returns one only for an audited callback-free, inactive transform. */
int campaign_bullet_try_inert(rb_pool*,unsigned,rbt_state*,int*,int,rb_status*);
/* Only callers which proved no mutating callback before commit use these.
 * Programs and inactive records stay untouched, including their padding. */
/* Internal state objects have >=4-byte alignment and sizes divisible by4.
 * Compare object bytes, including padding and signed-zero representations.
 * Explicit builtins keep each fixed4-byte comparison/copy in freestanding code. */
static inline void rbt_store_changed(void *to,const void *from,size_t bytes){
 unsigned char*d=__builtin_assume_aligned(to,4);
 const unsigned char*s=__builtin_assume_aligned(from,4);
 for(size_t i=0;i<bytes;i+=4)if(__builtin_memcmp(d+i,s+i,4))__builtin_memcpy(d+i,s+i,4);
}
static inline void rbt_quiet_load(rbt_state *to,const rbt_state *from){
 const size_t begin=offsetof(rbt_state,index),end=offsetof(rbt_state,vector);
 memcpy((char*)to+begin,(const char*)from+begin,end-begin);
 if(from->active&16u){to->vector=from->vector;to->acceleration=from->acceleration;}
 if(from->active&32u)to->polar=from->polar;
 if(from->active&(64u|128u))to->direction=from->direction;
}
static inline void rbt_quiet_store(rbt_state *to,const rbt_state *from,unsigned selected){
 const size_t begin=offsetof(rbt_state,index),end=offsetof(rbt_state,vector);
 rbt_store_changed((char*)to+begin,(const char*)from+begin,end-begin);
 if(selected==16u){to->vector=from->vector;to->acceleration=from->acceleration;}
 if(selected==32u)to->polar=from->polar;
 if(selected==64u||selected==128u)to->direction=from->direction;
}
#endif
