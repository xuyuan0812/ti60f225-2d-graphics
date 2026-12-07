#ifndef CAMPAIGN_ACTOR_TARGET_INDEX_H
#define CAMPAIGN_ACTOR_TARGET_INDEX_H
#include <stdint.h>
/* Private sole-foreground host hint. Native VM SPAWN notification precedes
 * synchronous age-zero scripts in both allocation paths. Never cache actor
 * positions/eligibility: the getter reads the live object after validation. */
typedef struct {uint16_t slot[512];unsigned last_generation,wrapped;} ActorTargetIndex;
static inline void cti_birth(ActorTargetIndex*index,unsigned slot,unsigned generation){
 if(index->wrapped)return;
 /* After wrap/repeated identities, preserve the original first-slot search. */
 if(!generation||generation<=index->last_generation){index->wrapped=1;return;}
 index->last_generation=generation;index->slot[generation&511u]=(uint16_t)(slot+1);
}
static inline unsigned cti_slot(const ActorTargetIndex*index,unsigned generation){
 return index->wrapped?0:index->slot[generation&511u];
}
#endif
