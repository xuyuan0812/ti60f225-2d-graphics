#ifndef CAMPAIGN_BOMBS_H
#define CAMPAIGN_BOMBS_H
#include "bomb_effects.h"
#include "../engine/playable.h"
typedef struct CampaignBombs {BbState state;BbEffectPool effects;unsigned shared_hit_counter,normal_bombs,deathbombs;int bomb_damage_enabled,error;unsigned damage_limit;int damage_limit_valid;} CampaignBombs;
typedef struct {int bomb_key,paused,dialogue,tampered,last_spell,spell_practice,death_pending,window_max,spell_active;float dt;void(*invalidate_capture)(Game*);void(*decrease_subrank)(Game*,int);} CbFrame;
CampaignBombs*campaign_bombs_create(void);
void campaign_bombs_destroy(CampaignBombs*);
size_t campaign_bombs_bytes(void);
void campaign_bombs_init(CampaignBombs*);
int campaign_bombs_player(CampaignBombs*,Game*,const CbFrame*,BbOutput*);
int campaign_bombs_effects(CampaignBombs*,Game*,float,int);
int campaign_bombs_shake(CampaignBombs*,Game*,float,int,int);
int campaign_bombs_active(const CampaignBombs*,const Game*);
void campaign_bombs_spell_start(CampaignBombs*);
int campaign_bombs_damage(CampaignBombs*,Game*,float,float,float,float,int,int*,float);
int campaign_bombs_shot_contact(CampaignBombs*,Game*,float,float,float);
int campaign_bombs_suppress_spawn(const CampaignBombs*,const Game*,int spawn_callback);
#endif
