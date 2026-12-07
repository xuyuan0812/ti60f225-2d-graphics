#ifndef LWPACK_OWNED_H
#define LWPACK_OWNED_H
#include "packed_api.h"
typedef struct lwpack_owner lwpack_owner;
typedef void*(*lwpack_alloc_fn)(void*,size_t);
typedef void(*lwpack_free_fn)(void*,void*);
/* Allocator must return a fresh aligned, disjoint, truthfully sized object.
   This is a trusted-descriptor interface, not an arbitrary-source authenticator.
   Allocator/context and immutable timelines/strings survive the full borrow lifetime.
   Source descriptors/streams stay immutable; no callbacks may mutate/reenter
   their owner. out is separate storage. Failure never changes *out. */
int lwpack_owner_build(const lwpack_dataset*,const rwp_challenge_info*,lwpack_alloc_fn,lwpack_free_fn,void*,lwpack_owner**);
const rwp_challenge_info*lwpack_board3_challenge(int);
int lwpack_owner_prepare(int,lwpack_owner**); /* production malloc/free, 3 IDs only */
const rwp_challenge_info*lwpack_owner_challenge(const lwpack_owner*);
size_t lwpack_owner_bytes(int); /* selected allocation request, zero if unavailable */
size_t lwpack_owner_max_bytes(void); /* allocation request maximum for current3 */
size_t lwpack_inventory_structural_bytes(void); /* no linker padding/string pool claim */
/* RELEASE PRECONDITION: all borrowing VM/timeline/pending/secondary storage has
   been destroyed, or synchronously detached with no remaining external borrower.
   No asynchronous callbacks/threads may hold a view. */
void lwpack_owner_release(lwpack_owner*);
#endif
