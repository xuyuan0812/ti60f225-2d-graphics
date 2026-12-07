#include "campaign_bombs.h"
#include <stdlib.h>
#include <string.h>
typedef struct {CampaignBombs*c;Game*g;} Context;
static float random_range(void*v,float r){return rbt_rng_unit(&((Context*)v)->g->source_rng)*r;}
static uint32_t random_bounded(void*v,uint32_t n){return rbt_rng_bounded(&((Context*)v)->g->source_rng,n);}
static BbEffectHost effects_host(Context*x){BbEffectHost h={x,random_range,random_bounded};return h;}
static int event(void*v,int e,float x,float y){(void)x;(void)y;Context*c=v;BbEffectHost h=effects_host(c);return bb_effect_pool_event(&c->c->effects,e,&h);}
static BbHost host(Context*x){BbHost h={x,random_range,event,BB_CAP_ALL};return h;}
void campaign_bombs_init(CampaignBombs*c){memset(c,0,sizeof(*c));bb_init(&c->state);bb_effect_pool_init(&c->effects);}
CampaignBombs*campaign_bombs_create(void){CampaignBombs*c=calloc(1,sizeof(*c));if(c)campaign_bombs_init(c);return c;}
void campaign_bombs_destroy(CampaignBombs*c){free(c);}
size_t campaign_bombs_bytes(void){return sizeof(CampaignBombs);}
int campaign_bombs_active(const CampaignBombs*c,const Game*g){return g->special_bomb||(c&&c->state.active);}
void campaign_bombs_spell_start(CampaignBombs*c){if(c)c->bomb_damage_enabled=0;}
int campaign_bombs_suppress_spawn(const CampaignBombs*c,const Game*g,int cb){return g->special_bomb||(c&&c->state.active&&(cb==2||cb==3));}
int campaign_bombs_player(CampaignBombs*c,Game*g,const CbFrame*f,BbOutput*out){if(!c||!g||!f||!out||!f->invalidate_capture||!f->decrease_subrank)return -1;if(f->paused){memset(out,0,sizeof(*out));return 0;}Context ctx={c,g};BbHost h=host(&ctx);c->damage_limit_valid=0;c->state.external_cancels=&g->cancels;bb_damage_region_tick(&c->state);BbInput in={f->bomb_key,g->focus,g->items.bombs,g->death_window,f->window_max,f->death_pending,f->paused,f->dialogue,f->tampered,f->last_spell,f->spell_practice,g->x,g->y,g->homing_x,g->homing_y};if(g->special_bomb)in.key=0;int r=bb_player_update_dt(&c->state,&in,out,&h,f->dt);rca_cancel_view_invalidate();if(r<0){c->error=1;return -1;}if(!g->special_bomb)g->item_time_orb_mode=c->state.item_time_orb_mode;if(out->accepted){g->items.bombs=out->stock;g->death_window=out->window;g->player_state=3;g->player_timer=g->invuln=out->invuln;g->death_timer=g->deathbomb_freeze=0;ri_autocollect(&g->items);g->items.spell_bonus_progress=0;c->bomb_damage_enabled=f->spell_active;if(out->deathbomb)c->deathbombs++;else c->normal_bombs++;f->decrease_subrank(g,200);f->invalidate_capture(g);}if(out->gauge_delta)rca_gauge_add(&g->gauge,out->gauge_delta,1);g->gauge.bomb=campaign_bombs_active(c,g);return 0;}
int campaign_bombs_effects(CampaignBombs*c,Game*g,float dt,int frozen){if(!c)return -1;Context x={c,g};BbHost h=host(&x);if(frozen)return 0;c->damage_limit_valid=0;c->state.external_cancels=&g->cancels;bb_effect_pool_tick(&c->effects,dt,0);int r=bb_effect_update_dt(&c->state,0,&h,dt);rca_cancel_view_invalidate();return r;}
int campaign_bombs_shake(CampaignBombs*c,Game*g,float dt,int frozen,int screen_counter){if(!c)return -1;Context x={c,g};BbEffectHost h=effects_host(&x);return bb_effect_pool_shake(&c->effects,dt,frozen,screen_counter,&h);}
int campaign_bombs_damage(CampaignBombs*c,Game*g,float x,float y,float w,float h,int accepts,int*bomb_hit,float dt){(void)dt;if(!c||!accepts)return 0;Context ctx={c,g};BbHost host_=host(&ctx);if(!c->damage_limit_valid){unsigned n=192;while(n&&!c->state.damage[n-1].active)--n;c->damage_limit=n;c->damage_limit_valid=1;}
return bb_damage_enemy_host_range(&c->state,x,y,w,h,bomb_hit,&host_,&c->shared_hit_counter,c->damage_limit);}
int campaign_bombs_shot_contact(CampaignBombs*c,Game*g,float x,float y,float dt){(void)x;(void)y;(void)dt;if(!c)return -1;Context ctx={c,g};BbEffectHost h=effects_host(&ctx);return bb_effect_pool_event(&c->effects,BB_DIRECT_HIT,&h)?0:-1;}
