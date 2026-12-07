#ifndef APP_PERF_PARTITION_H
#define APP_PERF_PARTITION_H
#include <stdint.h>
/* Keep the last64 actual gameplay observations while the user visits menus.
 * Session0 is auxiliary/menu data. Counter wrap cannot escape either half. */
static inline unsigned app_perf_choose_slot(uint32_t session,
 volatile uint32_t*game_count,volatile uint32_t*menu_count){
 return session?((*game_count)++&63u):(64u+((*menu_count)++&63u));
}
/* Call only after a confirmed completed present, never at scanout/logic ticks. */
static inline void app_perf_note_present(volatile uint64_t*last,
 volatile uint64_t*maximum,uint64_t now){
 if(*last){uint64_t gap=now-*last;if(gap>*maximum)*maximum=gap;}
 *last=now;
}
#endif
