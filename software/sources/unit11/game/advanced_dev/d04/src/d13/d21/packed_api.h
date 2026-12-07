#ifndef PACKED_API_H
#define PACKED_API_H
#include "lwpack.h"
typedef struct {const char*name;lwpack_view view;const rwh_fact*timeline;size_t timeline_count;} lwpack_dataset;
typedef struct {int id;unsigned dataset;} lwpack_alias;
extern const lwpack_dataset lwpack_datasets[];
extern const size_t lwpack_dataset_count;
extern const lwpack_alias lwpack_aliases[];
extern const size_t lwpack_alias_count;
extern const rwp_challenge_info lwpack_catalog[]; /* data pointers intentionally NULL: not a VM catalog */
#endif
