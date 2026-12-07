#include "board_profile.h"
unsigned lw_profile_count(void){unsigned n=0;for(int id=205;id<=221;id++)n+=rwp_challenge(id)!=0;return n;}
int lw_profile_id(unsigned row){for(int id=205;id<=221;id++)if(rwp_challenge(id)){if(!row--)return id;}return LW_PROFILE_INVALID;}
uint32_t lw_profile_available_mask(void){uint32_t m=0;for(int id=205;id<=221;id++)if(rwp_challenge(id))m|=UINT32_C(1)<<(id-205);return m;}
int lw_profile_reason(const cp_records*r,int id,int showcase){if(id<205||id>221||!cp_records_valid(r)||(showcase!=0&&showcase!=1))return LW_PROFILE_INVALID;if(!rwp_challenge(id))return LW_PROFILE_UNSUPPORTED;return showcase?0:cp_lastword_reason(r,id);}
int lw_profile_begin(Game*g,size_t budget,int id,int showcase){if(!g)return LW_PROFILE_INVALID;int reason=lw_profile_reason(&g->challenge_records,id,showcase);if(reason&&!(g->free_access&&id>=205&&id<=221&&rwp_challenge(id)&&cp_records_valid(&g->challenge_records)&&(showcase==0||showcase==1)))return reason;return campaign_lastword_begin(g,budget,id,showcase)?LW_PROFILE_READY:LW_PROFILE_INVALID;}
