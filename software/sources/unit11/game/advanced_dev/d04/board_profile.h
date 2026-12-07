#ifndef LW_BOARD_PROFILE_H
#define LW_BOARD_PROFILE_H
#include "src/d13/engine/campaign_lastword.h"
/* UI rows are NOT save IDs. Caller stores/launches the returned original ID. */
enum { LW_PROFILE_UNSUPPORTED=-2, LW_PROFILE_INVALID=-1, LW_PROFILE_READY=0 };
unsigned lw_profile_count(void);
int lw_profile_id(unsigned row);
int lw_profile_reason(const cp_records *,int original_id,int showcase);
uint32_t lw_profile_available_mask(void);
/* Return original ID if locked, -2 if omitted, -1 if bad request, 0 if launched. */
int lw_profile_begin(Game *,size_t,int original_id,int showcase);
#endif
