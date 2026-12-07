#ifndef REFERENCE_RANK_V1_H
#define REFERENCE_RANK_V1_H
typedef struct {int rank,subrank,min_rank,max_rank,difficulty;} RrRank;
int rrank_init(RrRank*,int difficulty);
int rrank_apply(RrRank*,int delta);
int rrank_stage_reset(RrRank*);
int rrank_periodic(RrRank*,int timer,int has_ticked,int dialogue,int source_lives);
#endif
