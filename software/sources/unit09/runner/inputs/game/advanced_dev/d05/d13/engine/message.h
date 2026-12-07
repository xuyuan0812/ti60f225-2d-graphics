#ifndef CAMPAIGN_MESSAGE_H
#define CAMPAIGN_MESSAGE_H
typedef struct {unsigned pc,timer,pause,wait_threshold;int active,skippable,results,halted,error;float timer_fraction;} CampaignMessage;
void campaign_message_start(CampaignMessage *m);
/* Source message1 controls, Boundary team. Advance maps to message SHOOT edge.
 No original text/portraits/audio rendered; their timing/reset records retained. */
int campaign_message_step(CampaignMessage *m,int advance_pressed,int skip);
int campaign_message_step_dt(CampaignMessage*,int,int,float);
#endif
