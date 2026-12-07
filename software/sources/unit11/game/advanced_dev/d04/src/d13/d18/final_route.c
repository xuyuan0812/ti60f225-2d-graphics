#include "final_route.h"
int r6_route_initial(const r6_route_profile*p,r6_route_choice*out){
 if(!p||!out||p->shot_type<0||p->shot_type>11||p->retries<0||(p->replay!=0&&p->replay!=1))return 0;
 int msg=1,selected=0;
 if(!p->retries){if(p->replay){if(p->replay_clear_state==2){msg=3;selected=1;}else if(p->replay_clear_state==1){msg=2;selected=1;}}
 else{unsigned a=0,b=0;for(unsigned i=0;i<4;i++){a|=p->with_retries[i]&(1u<<6);b|=p->without_retries[i]&(1u<<7);}if(b||p->shot_type>3){msg=3;selected=1;}else if(a){msg=2;selected=1;}}}
 *out=(r6_route_choice){msg,selected,selected?R6P_ROUTE_6B:R6P_ROUTE_6A};return 1;
}
int r6_route_commit(r6_route_choice*c,int selected){if(!c||selected<0||selected>1||c->message_index!=3)return 0;c->selected_option=selected;c->route=selected?R6P_ROUTE_6B:R6P_ROUTE_6A;return 1;}
int r6_finish_end_stage(r6_finish*f){if(!f||f->transition_state)return 0;f->transition_state=2;return 1;}
int r6_finish_tick(r6_finish*f,r6p_route route,int retries,int replay,int practice){
 if(!f||f->transition_state!=2||(route!=R6P_ROUTE_6A&&route!=R6P_ROUTE_6B)||retries<0||(replay!=0&&replay!=1)||(practice!=0&&practice!=1))return 0;
 f->transition_state=3;f->setup_in_progress=1;f->next_supervisor=-1;
 if(!replay){f->record_with_retries=(uint16_t)(1u<<(unsigned)route);if(!retries)f->record_without_retries=f->record_with_retries;}
 if(practice)f->next_supervisor=6;else if(replay)f->next_supervisor=7;else{f->game_cleared=1;f->next_supervisor=9;}return 1;
}
