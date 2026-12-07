#include "bullet_activation.h"
/* Source-derived script family selection, not a copied ANM program. */
int ra_script_index(int type,unsigned state){
 if(type<0||type>20||state<2||state>4)return -1;
 if(type==10)return 27;
 if((type>=7&&type<=9)||(type>=14&&type<=15)||type>=18)return 24;
 return (type==0?18:21)+(int)state-2;
}
unsigned ra_completion_calls(int type,int color,unsigned state){
 int script;if(color<0||color>15)return 0;
 script=ra_script_index(type,state);
 switch(script){case 18:case 21:return 10;case 19:case 22:return 15;
 case 20:case 23:case 24:return 30;case 27:return 24;default:return 0;}
}
int ra_spawn_done_checked(const rb_bullet *b,int flag19,int pending_interrupt){
 unsigned calls;
 if(!b||flag19||pending_interrupt)return -1;
 calls=ra_completion_calls(b->type,b->color,b->state);
 if(!calls)return -1;
 return b->spawn_ticks>=calls-1;
}
int ra_spawn_done(void *game_context,unsigned slot,const rb_bullet *b){
 (void)game_context;
 if(slot>=RB_CAPACITY)return -1;
 return ra_spawn_done_checked(b,0,0);
}
