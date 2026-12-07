/* Isolated extension of the pinned legacy readback core, not Clpa. */
#include "joystick_snapshot.h"
#include <string.h>
/* Sandwich token reads around status. Still not an atomic hardware read. */
static int identity(CrBus*b,uint32_t*t,uint32_t*status){
 uint32_t a,z;
 if(!b->read_ok(b->ctx,0x10,&a)||!b->read_ok(b->ctx,0x08,status)||
    !b->read_ok(b->ctx,0x10,&z))return 0;
 if(a!=z)return -1;
 *t=a;return 1;
}
static CrResult sample_once(CrBus*b,JsSnapshot*out){
 JsSnapshot s;uint32_t axes,mode;uint32_t before,token,end,status,tail;int k;
 memset(out,0,sizeof(*out));memset(&s,0,sizeof(s));
 k=identity(b,&before,&status);
 if(k==0)return CR_READ_FAILED;
 if(k<0)return CR_IDENTITY_CHANGED;
 if(status&4u)return CR_BUSY;
 if(before==UINT32_MAX)return CR_EXHAUSTED;
 if(!b->write_issued(b->ctx,0,1))return CR_NOT_ISSUED;
 k=identity(b,&token,&status);
 if(k==0)return CR_READ_FAILED;
 if(k<0)return CR_IDENTITY_CHANGED;
 if(!(status&4u)||token<=before)return CR_CAPTURE_UNCONFIRMED;
 s.digital.token=token;
 if(!b->read_ok(b->ctx,0x18,&s.digital.held)||!b->read_ok(b->ctx,0x1c,&s.digital.pressed)||
    !b->read_ok(b->ctx,0x20,&s.digital.released)||!b->read_ok(b->ctx,0x28,&axes)||!b->read_ok(b->ctx,0x2c,&mode)||
    !b->read_ok(b->ctx,0x30,&s.digital.sequence)||
    !b->read_ok(b->ctx,0x14,&s.digital.flags))return CR_READ_FAILED;
 k=identity(b,&end,&tail);
 if(k==0)return CR_READ_FAILED;
 if(k<0)return CR_IDENTITY_CHANGED;
 if(end!=token||!(tail&4u))return CR_IDENTITY_CHANGED;
 s.digital.live=tail;
 /* Even unsafe snapshots may be retired only with the confirmed identity. */
 if(!b->write_issued(b->ctx,4,token))return CR_NOT_ISSUED;
 k=identity(b,&end,&tail);
 if(k==0)return CR_READ_FAILED;
 if(k<0)return CR_IDENTITY_CHANGED;
 if(end!=token)return CR_IDENTITY_CHANGED;
 if(tail&4u)return CR_ACK_UNCONFIRMED;
 if((s.digital.flags&3u)!=3u || (s.digital.flags&4u) || (s.digital.live&3u)!=3u || (tail&3u)!=3u)
  return CR_UNSAFE;
 /* Schema rejection happens only AFTER confirmed retirement. No recovery,
  * compensating ACK, retry, or reread of live receiver values. */
 if(mode!=0x41u&&mode!=0x73u&&mode!=0x79u)return CR_UNSAFE;
 if(mode==0x41u&&axes!=0x80808080u)return CR_UNSAFE;
 s.mode=mode;s.axes_valid=mode!=0x41u;
 s.rx=(uint8_t)axes;s.ry=(uint8_t)(axes>>8);s.lx=(uint8_t)(axes>>16);s.ly=(uint8_t)(axes>>24);
 *out=s;return CR_OBSERVED_RETIRED;
}

void js_owner_init(JsOwner*j){CrOwner*o=&j->core;o->needs_recovery=0;o->last_result=CR_OBSERVED_RETIRED;}
CrResult js_sample(JsOwner*j,CrBus*b,JsSnapshot*out){
 CrOwner*o=&j->core;
 CrResult r;
 memset(out,0,sizeof(*out));
 if(o->needs_recovery)return CR_NEEDS_RECOVERY;
 r=sample_once(b,out);o->last_result=r;
 /* UNSAFE is only reached after same-token, busy-zero retirement observation.
  * Every uncertain failure latches recovery, including foreign busy/exhaustion. */
 if(r!=CR_OBSERVED_RETIRED && r!=CR_UNSAFE)o->needs_recovery=1;
 return r;
}
