#ifndef LWPACK_V1_H
#define LWPACK_V1_H
#include <stddef.h>
#include <stdint.h>
#include "lastword.h"
/* All source objects are immutable for both validation and materialization.
   Facts/ranges are caller-owned private, aligned, nonoverlapping objects with
   truthful capacities. Never decode over live VM storage. No global cache,
   allocation, VM entry or publication occurs here. Return 0 leaves outputs
   byte-identical; a successful caller may publish only after all owner checks.
   Every instance owns its materialized arrays through final destroy. */
typedef struct {
 const unsigned char *stream,*words,*metadata,*types,*ranges;
 size_t stream_bytes,words_bytes,metadata_bytes,types_bytes,ranges_bytes;
 uint32_t fact_count,sub_count;
} lwpack_view;
/* Stream: offsetU32,timeI16,targetU16,metaIDU16,then argc wordIDU16.
   Metadata8: opU16,maskU16,argcU8,formU8,typeOffsetU16. WordsU32/rangesU16
   all little-endian, accessed as bytes. Output remains original rwp_fact104. */
int lwpack_decode(const lwpack_view *,rwp_fact *,size_t fact_capacity_bytes,
                  rwp_sub_range *,size_t range_capacity_bytes);
#endif
