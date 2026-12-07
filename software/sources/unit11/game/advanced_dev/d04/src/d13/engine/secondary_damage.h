#ifndef CAMPAIGN_SECONDARY_DAMAGE_H
#define CAMPAIGN_SECONDARY_DAMAGE_H
/* One callback is one complete Player::CalcDamageToEnemy, including its shared
   shot accumulator, shot consumption, region side effects and gauge multiplier. */
typedef int (*CampaignDamageQuery)(void*,float,float,int*);
typedef struct {int damage,bomb_hit,queries;} CampaignSecondaryDamage;
int campaign_secondary_damage(CampaignSecondaryDamage*,int outer_eligible,int accepts_damage,int active_spell,int attached,int bombing,int shot_type,float primary_width,float primary_height,float secondary_width,float secondary_height,CampaignDamageQuery,void*);
#endif
