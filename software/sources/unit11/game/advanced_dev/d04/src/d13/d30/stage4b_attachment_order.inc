/* No callback runs while these attachment ordinals are assigned. Collect the
 * live sibling slots once, then stably order their allocation generations.
 * Equal generations retain the original lowest-slot winner; generation zero
 * remains excluded, including after an unsigned generation counter wrap. */
_Static_assert(R4B_ACTORS<=65536,"Attachment slot index must fit unsigned short");
__attribute__((noinline)) static r4b_actor *attachment_ordinals(
 r4b_state*s,r4b_actor*a,r4b_context*c,int group,int*count)
{
 unsigned short slots[R4B_ACTORS];unsigned n=0;
 for(unsigned i=0;i<R4B_ACTORS;i++){
  const r4b_actor*v=&s->actors[i];
  if(!v->active||!v->linked||v->parent!=a->parent||
     v->parent_generation!=a->parent_generation||!v->generation)continue;
  unsigned at=n;
  while(at&&s->actors[slots[at-1]].generation>v->generation){
   slots[at]=slots[at-1];--at;
  }
  slots[at]=(unsigned short)i;++n;
 }
 unsigned after=0;r4b_actor*first=0;*count=0;
 for(unsigned i=0;i<n;i++){
  r4b_actor*q=&s->actors[slots[i]];
  if(q->generation==after)continue;
  after=q->generation;
  r4b_context*qc=q==a?c:&q->threads[0].now;
  if(qc->extra_i[2]==group){qc->extra_i[1]=*count;if(!*count)first=q;++*count;}
 }
 return first;
}
