#include "rank.h"
static int valid(const RrRank*s){return s&&s->difficulty>=0&&s->difficulty<6&&s->min_rank<=s->rank&&s->rank<=s->max_rank&&s->subrank>=0&&s->subrank<100;}
int rrank_init(RrRank*s,int d){static const int params[6][3]={{10,8,16},{10,8,16},{8,8,12},{8,8,12},{16,15,16},{16,15,16}};if(!s||d<0||d>5)return 0;*s=(RrRank){params[d][0],0,params[d][1],params[d][2],d};return 1;}
int rrank_apply(RrRank*s,int delta){if(!valid(s)||delta < -100000||delta>100000)return 0;s->subrank+=delta;if(delta>=0){while(s->subrank>=100){++s->rank;s->subrank-=100;}if(s->rank>s->max_rank)s->rank=s->max_rank;}else{while(s->subrank<0){--s->rank;s->subrank+=100;}if(s->rank<s->min_rank)s->rank=s->min_rank;}return 1;}
int rrank_stage_reset(RrRank*s){if(!valid(s))return 0;s->subrank=0;return 1;}
int rrank_periodic(RrRank*s,int timer,int ticked,int dialogue,int lives){if(!valid(s)||timer<0||lives<0||lives>8)return 0;if(!dialogue&&ticked&&timer%(2400-lives*240)==0)return rrank_apply(s,100);return 1;}
