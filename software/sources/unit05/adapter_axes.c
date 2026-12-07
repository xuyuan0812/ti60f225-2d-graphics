#include "adapter.h"
#include <string.h>
static int read_offset(uint32_t o){
 switch(o){case 0x08:case 0x10:case 0x14:case 0x18:case 0x1c:case 0x20:case 0x28:case 0x2c:case 0x30:case CA_REG_ID:return 1;default:return 0;}
}
static int usable(const CaAdapter*a){return a && a->valid && a->platform.safe_load32 &&
 a->platform.issued_store32 && a->platform.barrier;}
int ca_init(CaAdapter*a,const CaPlatform*p,CrBus*b){
 memset(a,0,sizeof(*a));memset(b,0,sizeof(*b));
 if(!p || !p->safe_load32 || !p->issued_store32 || !p->barrier)return 0;
 a->platform=*p;a->valid=1;b->ctx=a;b->read_ok=ca_read;b->write_issued=ca_write_issued;return 1;
}
int ca_probe_id(CaAdapter*a,uint32_t*out){return ca_read(a,CA_REG_ID,out);}
int ca_init_verified(CaAdapter*a,const CaPlatform*p,CrBus*b){
 CaAdapter candidate;CrBus probe_bus;uint32_t id=0;
 memset(a,0,sizeof(*a));memset(b,0,sizeof(*b));
 if(!ca_init(&candidate,p,&probe_bus)||!ca_probe_id(&candidate,&id)||id!=CA_ID_V1)return 0;
 *a=candidate;b->ctx=a;b->read_ok=ca_read;b->write_issued=ca_write_issued;
 return 1;
}
int ca_read(void*v,uint32_t o,uint32_t*out){
 CaAdapter*a=v;uint32_t value=0;int ok,ordered;
 if(!out)return 0;
 *out=0;
 if(!usable(a)||!read_offset(o))return 0;
 if(!a->platform.barrier(a->platform.context))return 0;
 ok=a->platform.safe_load32(a->platform.context,(uintptr_t)CA_BASE+o,&value);
 ordered=a->platform.barrier(a->platform.context);
 if(!ok||!ordered)return 0;
 *out=value;return 1;
}
int ca_write_issued(void*v,uint32_t o,uint32_t value){
 CaAdapter*a=v;int issued,ordered;
 if(!usable(a)||(o!=0 && o!=4))return 0;
 if(!a->platform.barrier(a->platform.context))return 0;
 issued=a->platform.issued_store32(a->platform.context,(uintptr_t)CA_BASE+o,value);
 ordered=a->platform.barrier(a->platform.context);
 /* false can mean not-issued OR ordering uncertainty after an issued store.
  * CrOwner conservatively latches recovery for either case; never auto-retry. */
 return issued && ordered;
}
