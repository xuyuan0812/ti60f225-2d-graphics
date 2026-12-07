/* Fresh menu starts share native constructors with campaign transitions. The
 * admission ticket exists only during this synchronous foreground call; skipped
 * stages are never marked cleared or given a successful status. */
static Game *main_entry_owner;
static unsigned main_entry_stage;
static int main_entry_fresh(const Game*g){
 return g&&g->stage==1&&!g->tick&&!g->status&&!g->stage_cleared&&g->bombs&&!g->items.error&&
  !g->stage2&&!g->stage3&&!g->stage4b&&!g->stage5&&!g->final_stage&&!g->extra_stage&&!g->lastword_stage;
}
int campaign_core_stage_admit(const Game*g,int previous,int next){
 if(!g)return 0;
 if(g->stage==previous&&g->stage_cleared&&g->status==4)return 1;
 return main_entry_owner==g&&main_entry_stage==(unsigned)next&&main_entry_fresh(g);
}
int campaign_main_stage_begin(Game*g,size_t budget,int stage,int final_route){
 if(main_entry_owner||!main_entry_fresh(g)||stage<1||stage>6||
    (final_route!=6&&final_route!=7))return 0;
 if(stage==1)return 1;
 /* A selected later stage is a real direct run, not an earned full-campaign
    clear. Actual play still records its own showcase attempts and score. */
 if(!cp_run_begin(&g->challenge_records,&g->challenge_run,CP_DIRECT_SHOWCASE,CP_GAME,0,1,0))return 0;
 if(stage>=5)g->route_choice.route=(r6p_route)final_route;
 main_entry_owner=g;main_entry_stage=(unsigned)stage;
 int result=stage==2?campaign_stage2_begin(g,budget):
  stage==3?campaign_stage3_begin(g,budget):stage==4?campaign_stage4b_begin(g,budget):
  stage==5?campaign_stage5_begin(g,budget):campaign_final_begin(g,budget);
 main_entry_owner=NULL;main_entry_stage=0;
 return result;
}
