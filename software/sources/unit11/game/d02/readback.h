#ifndef CONTROLLER_READBACK_H
#define CONTROLLER_READBACK_H
#include <stdint.h>
/* Callbacks must be ordered, serialized 32-bit accesses. write_issued does NOT
 * report peripheral acceptance. read_ok requires a separately proven fault path.
 * No raw target-address adapter or CPU trap recovery is supplied here. */
typedef struct { void *ctx; int (*read_ok)(void*,uint32_t,uint32_t*);
 int (*write_issued)(void*,uint32_t,uint32_t); } CrBus;
typedef struct { uint32_t token,held,pressed,released,sequence,flags,live; } CrSample;
typedef enum { CR_OBSERVED_RETIRED=0, CR_READ_FAILED, CR_BUSY, CR_EXHAUSTED,
 CR_NOT_ISSUED, CR_CAPTURE_UNCONFIRMED, CR_IDENTITY_CHANGED,
 CR_ACK_UNCONFIRMED, CR_UNSAFE, CR_NEEDS_RECOVERY } CrResult;
/* Exclusive owner only. Output remains zero on every failure. Success means
 * consistent safe observations and later busy=0, NOT atomic reset-safe commit.
 * No retry and no compensating ACK on a failed read/identity check. */
typedef struct { int needs_recovery; CrResult last_result; } CrOwner;
/* All pointers/callbacks nonnull; bus, owner and output objects must not overlap.
 * read_ok success must initialize its output. Return enum is NOT boolean success. */
void cr_owner_init(CrOwner*);
CrResult cr_sample(CrOwner*,CrBus*,CrSample*);
/* Caller must FIRST establish exclusive quiescence and perform platform recovery.
 * This function only confirms observed idle. It does not reset, ACK or establish
 * ownership itself, and cannot resolve unknown asynchronous-reset commit races. */
CrResult cr_recover_idle(CrOwner*,CrBus*);
#endif
