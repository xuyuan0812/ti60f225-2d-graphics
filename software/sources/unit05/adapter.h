#ifndef CONTROLLER_ADDRESS_ADAPTER_H
#define CONTROLLER_ADDRESS_ADAPTER_H
#include "readback.h"
#include <stdint.h>
_Static_assert(UINTPTR_MAX >= UINT32_MAX, "controller address needs at least32-bit uintptr_t");
#define CA_BASE UINT32_C(0xf8100300)
#define CA_REG_ID UINT32_C(0x3c)
#define CA_ID_V1 UINT32_C(0x50533201)
typedef struct {
 void *context;
 int (*safe_load32)(void*,uintptr_t,uint32_t*);
 int (*issued_store32)(void*,uintptr_t,uint32_t);
 int (*barrier)(void*);
} CaPlatform;
typedef struct {CaPlatform platform;int valid;} CaAdapter;
/* Null context is allowed for stateless platform hooks, not null hooks.
 * Adapter and output bus objects must be nonnull and nonoverlapping with each
 * other and platform storage. Platform pointer MAY be NULL and is rejected.
 * On init failure the adapter
 * is invalid and output bus is zero; do not invoke zero callback pointers. */
int ca_init(CaAdapter*,const CaPlatform*,CrBus*);
/* Compatibility: ca_init validates hooks only and performs no device access.
 * New integrations should use ca_init_verified before any capture/write.
 * Probe returns ordered read success, not identity match; output is zero on
 * read/order failure. A wrong ID is returned intact for caller diagnostics. */
int ca_probe_id(CaAdapter*,uint32_t*);
/* Exact ID match required before exposing a usable adapter/bus. Performs only
 * barrier/load/barrier, never writes, captures, ACKs or retries.
 * Failure leaves adapter and bus zero; all ca_init pointer rules also apply.
 * Observation is not a persistent identity/reset/ownership guarantee.
 * safe_load32 trap handling remains the platform's unresolved obligation. */
int ca_init_verified(CaAdapter*,const CaPlatform*,CrBus*);
/* These callbacks also fail closed on an invalid adapter or invalid offset. */
int ca_read(void*,uint32_t,uint32_t*);
int ca_write_issued(void*,uint32_t,uint32_t);
#endif
