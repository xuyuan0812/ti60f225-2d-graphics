#ifndef TARGET_VECTOR_SLOTS_H
#define TARGET_VECTOR_SLOTS_H
#include "../game/advanced_dev/d04/src/d13/d10/bullet_patterns.h"
/* Exact coefficient memoization indexed by the immutable bullet slot. Keys
 * still compare the entire canonical binary32 angle; magnitude is never cached.
 * A reused slot/owner needs no invalidation: only equal angle bits can hit. */
extern volatile uint32_t rb_vector_slots_enabled;
extern volatile uint32_t rb_vector_slot_hits,rb_vector_slot_misses;
rb_vec rb_vector_slot_exact(unsigned slot,float angle,float magnitude);
int rb_vector_slot_coefficients(unsigned slot,float angle,double *cosine,double *sine);
#endif
