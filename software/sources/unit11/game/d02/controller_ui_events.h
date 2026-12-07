#ifndef CONTROLLER_UI_EVENTS_H
#define CONTROLLER_UI_EVENTS_H
#include "ui_shell.h"
#include "controller_game_policy.h"
#include "readback.h"
/* Call once per UI frame from the sole owner's retired sample. No second MMIO
 * owner is created. safe must be false for UNSAFE/coalesced/error outcomes. */
static inline void controller_ui_events(UiShell *ui,int safe,uint32_t held,
                                        uint32_t pressed,uint32_t released)
{
 /* The shell sees mapped actions; retain all-raw-button neutral qualification. */
 if(ui->event_neutral_required && (held & 0xffffu))safe=0;
 /* R2 is a gameplay Bomb backup; O retains menu Back. Raw neutral stays above. */
 if(ui->state!=UI_PLAYING){held&=~(1u<<9);pressed&=~(1u<<9);released&=~(1u<<9);}
 ui_update_events(ui,cg_map(held),cg_map(pressed),cg_map(released),safe);
}
/* Consume the result already produced by the exclusive MMIO owner. This adds
 * no reads/writes and never clears that owner's uncertainty/recovery latch. */
static inline void controller_ui_sample(UiShell *ui,CrResult result,
                                         const CrSample *sample)
{
 if(result!=CR_OBSERVED_RETIRED || !sample) {
  controller_ui_events(ui,0,0,0,0);return;
 }
 controller_ui_events(ui,1,sample->held,sample->pressed,sample->released);
}
#endif
