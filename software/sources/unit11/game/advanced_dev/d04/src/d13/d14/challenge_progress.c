#include "challenge_progress.h"
#include <string.h>
#include <limits.h>
#include "source_arrays.inc"
/* Single-threaded simulation owner; tokens never repeat across fresh/retry runs. */
static uint64_t next_token;
void cp_records_init(cp_records *r) { if(r){memset(r,0,sizeof(*r));r->magic=CP_MAGIC;r->version=CP_VERSION;} }
int cp_records_valid(const cp_records *r){return r && r->magic==CP_MAGIC && r->version==CP_VERSION;}
static int extra(const cp_ledger *l,int s){int d;for(d=0;d<4;d++)if(l->without_retries[s][d]&0x4000)return 1;return 0;}
int cp_extra_unlocked(const cp_records*r,int s){return cp_records_valid(r)&&s>=0&&s<12&&extra(&r->earned,s);}
static int cap(const cp_ledger*l,int c,int s){return l->cards[c].game.captures[s]||l->cards[c].practice.captures[s];}
static int att(const cp_ledger*l,int c){return l->cards[c].game.attempts[12]||l->cards[c].practice.attempts[12];}
uint32_t cp_lastword_mask(const cp_records*r){
 const cp_ledger*l;int i,total=0,last=0,ex=0,exc=0,normal=0;uint32_t m=0;
 if(!cp_records_valid(r))return 0;
 l=&r->earned;
 for(i=0;i<222;i++)total+=l->cards[i].practice.captures[12]!=0;
 for(i=0;i<43;i++)last+=l->cards[last_cards[i]].practice.captures[12]!=0;
 for(i=0;i<12;i++){ex+=extra(l,i);exc+=(l->without_retries[i][4]&0x100)!=0;}
 for(i=0;i<49;i++)normal+=cap(l,normal_cards[i],6);
#define U(id,cond) do{if(cond)m|=UINT32_C(1)<<((id)-205);}while(0)
 U(205,ex>=2);U(206,ex>=3);U(207,total>=50);U(208,ex>=4);
 U(209,cap(l,137,12));U(210,last>=15);
 U(211,cap(l,195,12)&&att(l,204)&&cap(l,145,12));
 U(212,att(l,208)&&att(l,209)&&att(l,210));
 U(213,att(l,205)&&att(l,206)&&att(l,207)&&att(l,211));
 U(214,normal==49);U(215,(l->without_retries[4][2]|l->without_retries[4][3])&0x4000);
 U(216,total>=120);U(217,ex>=6);U(218,exc>=3);U(219,last>=30);
 U(220,l->with_retries[12][3]&0xc000);
 for(i=205;i<=220;i++)if(!att(l,i))break;
 U(221,i==221);
#undef U
 return m;
}
int cp_lastword_reason(const cp_records*r,int c){if(!cp_records_valid(r)||c<205||c>221)return -1;return (cp_lastword_mask(r)&(UINT32_C(1)<<(c-205)))?0:c;}
static void inc(uint32_t*p){if(*p<UINT32_MAX)++*p;}
static void history_inc(uint32_t*p){if(*p<9999u)++*p;}
static int valid_run(const cp_run*r){return r&&r->active==1&&cp_records_valid(r->records)&&r->shot==0&&(r->difficulty==1||r->difficulty==4)&&r->mode<=1&&r->context<=1&&r->replay<=1;}
static cp_ledger *ledger(cp_run*r){return r->mode==CP_SOURCE_RULES?&r->records->earned:&r->records->showcase;}
int cp_run_begin(cp_records*records,cp_run*r,cp_mode m,cp_context c,int shot,int d,int replay){
 if(!r)return 0;
 memset(r,0,sizeof(*r));
 if(!cp_records_valid(records)||(m!=CP_SOURCE_RULES&&m!=CP_DIRECT_SHOWCASE)||(c!=CP_GAME&&c!=CP_SPELL_PRACTICE)||shot!=0||(d!=1&&d!=4)||(replay!=0&&replay!=1))return 0;
 if(m==CP_SOURCE_RULES&&c==CP_GAME&&d==4&&!cp_extra_unlocked(records,shot))return 0;
 r->records=records;r->mode=(uint8_t)m;r->context=(uint8_t)c;r->difficulty=(uint8_t)d;r->replay=(uint8_t)replay;r->active=1;return 1;
}
static int supported(cp_run*r,int c){unsigned i;if(c<0||c>=222)return 0;
 if(c>=205)return r->context==CP_SPELL_PRACTICE&&(r->mode==CP_DIRECT_SHOWCASE||cp_lastword_reason(r->records,c)==0);
 if(r->difficulty==4)return c>=191&&c<=204;
 for(i=0;i<sizeof(boundary_normal_cards)/sizeof(*boundary_normal_cards);i++)if(c==boundary_normal_cards[i])return 1;
 return 0;
}
uint64_t cp_spell_begin(cp_run*r,int c){cp_history*h;
 if(!valid_run(r)||r->spell_active||(r->sequence==UINT64_MAX||next_token==UINT64_MAX)||!supported(r,c))return 0;
 r->card=(uint16_t)c;++r->sequence;r->active_token=++next_token;r->spell_active=1;
 if(!r->replay){h=r->context==CP_GAME?&ledger(r)->cards[c].game:&ledger(r)->cards[c].practice;history_inc(&h->attempts[0]);history_inc(&h->attempts[12]);}
 return r->active_token;
}
uint64_t cp_spell_end(cp_run*r,uint64_t token,int captured){return cp_spell_end_bonus(r,token,captured,0);}
uint64_t cp_spell_end_bonus(cp_run*r,uint64_t token,int captured,uint32_t raw_bonus){cp_history*h;
 if(!valid_run(r)||!r->spell_active||!token||token!=r->active_token||(captured!=0&&captured!=1))return 0;
 r->spell_active=0;r->active_token=0;if(!captured)return 0;inc(&r->session_captures);
 if(!r->replay){h=r->context==CP_GAME?&ledger(r)->cards[r->card].game:&ledger(r)->cards[r->card].practice;history_inc(&h->captures[0]);history_inc(&h->captures[12]);if(h->max_bonus[0]<raw_bonus)h->max_bonus[0]=raw_bonus;if(h->max_bonus[12]<raw_bonus)h->max_bonus[12]=raw_bonus;}return token;
}
void cp_run_retry(cp_run*r){if(valid_run(r)){r->retried=1;r->spell_active=0;r->active_token=0;}}
int cp_source_ending(cp_run*r,int stage){cp_ledger*l;uint16_t bits;
 if(!valid_run(r)||r->context!=CP_GAME||r->spell_active||!((r->difficulty==1&&(stage==6||stage==7))||(r->difficulty==4&&stage==8)))return 0;
 if(!r->replay){l=ledger(r);bits=(uint16_t)((1u<<stage)|(stage==6?0x8000:stage==7?0x4000:0));
 l->with_retries[0][r->difficulty]|=bits;l->with_retries[12][r->difficulty]|=bits;
 if(!r->retried){l->without_retries[0][r->difficulty]|=bits;l->without_retries[12][r->difficulty]|=bits;}
 /* Preserve source Extra terminal asymmetry, GameManager.cpp lines 361-362. */
 if(stage==8){l->without_retries[0][4]|=0x8000;l->with_retries[12][4]|=0x8000;}}
 r->active=0;return 1;
}
void cp_run_abort(cp_run*r){if(r){r->active=0;r->spell_active=0;r->active_token=0;}}
