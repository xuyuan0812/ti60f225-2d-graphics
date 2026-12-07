#include "lwpack.h"
#include <string.h>
#include <limits.h>
_Static_assert(CHAR_BIT==8 && sizeof(unsigned)==4 && sizeof(int)==4,"32-bit VM fields required");
_Static_assert(sizeof(rwp_fact)==104 && sizeof(rwp_sub_range)==8,"original VM layout required");
static unsigned u16(const unsigned char*p){return (unsigned)p[0]|((unsigned)p[1]<<8);}
static uint32_t u32(const unsigned char*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int span(const void*p,size_t n){return p && n && (uintptr_t)p<=UINTPTR_MAX-n;}
static int overlap(const void*a,size_t an,const void*b,size_t bn){return (uintptr_t)a<(uintptr_t)b+bn && (uintptr_t)b<(uintptr_t)a+an;}
int lwpack_decode(const lwpack_view*v,rwp_fact*out,size_t out_bytes,rwp_sub_range*rg,size_t rg_bytes){
 if(!span(v,sizeof *v)||!span(out,out_bytes)||!span(rg,rg_bytes))return 0;
 if((uintptr_t)out%_Alignof(rwp_fact)||(uintptr_t)rg%_Alignof(rwp_sub_range))return 0;
 if(overlap(v,sizeof *v,out,out_bytes)||overlap(v,sizeof *v,rg,rg_bytes)||overlap(out,out_bytes,rg,rg_bytes))return 0;
 if(!v->fact_count||v->fact_count>65535||!v->sub_count||v->sub_count>65535)return 0;
 if(out_bytes<(size_t)v->fact_count*sizeof *out||rg_bytes<(size_t)v->sub_count*sizeof *rg)return 0;
 const unsigned char*source[5]={v->stream,v->words,v->metadata,v->types,v->ranges};
 const size_t bytes[5]={v->stream_bytes,v->words_bytes,v->metadata_bytes,v->types_bytes,v->ranges_bytes};
 for(unsigned k=0;k<5;k++)if(!span(source[k],bytes[k])||overlap(out,out_bytes,source[k],bytes[k])||overlap(rg,rg_bytes,source[k],bytes[k]))return 0;
 if(v->words_bytes%4||v->words_bytes/4>65536||v->metadata_bytes%8||v->metadata_bytes/8>65536||v->types_bytes>65535||v->ranges_bytes!=(size_t)v->sub_count*4)return 0;
 unsigned cursor=0;
 for(unsigned s=0;s<v->sub_count;s++){
  unsigned first=u16(v->ranges+4*s),end=u16(v->ranges+4*s+2);
  if(first!=cursor||end<first||end>v->fact_count)return 0;
  cursor=end;
 }
 if(cursor!=v->fact_count)return 0;
 size_t pos=0;unsigned validation_sub=0;
 for(unsigned i=0;i<v->fact_count;i++){
  if(pos>v->stream_bytes||v->stream_bytes-pos<10)return 0;
  unsigned target=u16(v->stream+pos+6),mi=u16(v->stream+pos+8);
  if(target>v->fact_count||mi>=v->metadata_bytes/8)return 0;
  const unsigned char*m=v->metadata+8*mi;unsigned argc=m[4],type=u16(m+6);
  while(validation_sub+1<v->sub_count&&i>=u16(v->ranges+4*validation_sub+2))validation_sub++;
  unsigned op=u16(m);
  if((op==4||op==5||(op>=40&&op<=51))&&(target<u16(v->ranges+4*validation_sub)||target>u16(v->ranges+4*validation_sub+2)))return 0;
  if(argc>14||type>=v->types_bytes||v->types_bytes-type<argc+1u)return 0;
  for(unsigned j=0;j<argc;j++)if(!v->types[type+j])return 0;
  if(v->types[type+argc])return 0;
  pos+=10;
  if(v->stream_bytes-pos<(size_t)argc*2)return 0;
  for(unsigned j=0;j<argc;j++)if(u16(v->stream+pos+2*j)>=v->words_bytes/4)return 0;
  pos+=2*argc;
 }
 if(pos!=v->stream_bytes)return 0;
 /* Validate input before writing the decoded output.
    The source remains immutable throughout the mapped view's lifetime. */
 for(unsigned s=0;s<v->sub_count;s++){rg[s].first=u16(v->ranges+4*s);rg[s].end=u16(v->ranges+4*s+2);}
 pos=0;unsigned sub=0;
 for(unsigned i=0;i<v->fact_count;i++){
  while(sub+1<v->sub_count&&i>=rg[sub].end)sub++;
  rwp_fact*f=out+i;const unsigned char*p=v->stream+pos;const unsigned char*m=v->metadata+8*u16(p+8);unsigned t=u16(p+4),type=u16(m+6);
  memset(f,0,sizeof *f);f->sub=sub;f->offset=u32(p);f->time=t<32768?(int)t:(int)t-65536;f->target=u16(p+6);
  f->op=u16(m);f->mask=u16(m+2);f->argc=m[4];f->form=m[5];memcpy(f->types,v->types+type,f->argc);pos+=10;
  for(unsigned j=0;j<f->argc;j++)f->raw[j]=u32(v->words+4*u16(v->stream+pos+2*j));
  pos+=2*f->argc;
 }
 return 1;
}
