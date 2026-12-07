#include "secondary_damage.h"
#include <math.h>
#include <limits.h>
int campaign_secondary_damage(CampaignSecondaryDamage*out,int eligible,int accepts,int spell,int attached,int bombing,int shot_type,float pw,float ph,float sw,float sh,CampaignDamageQuery query,void*ctx){
 if(!out||!query||!isfinite(pw)||!isfinite(ph)||!isfinite(sw)||!isfinite(sh)||pw<0||ph<0||sh<0)return 0;
 *out=(CampaignSecondaryDamage){0,bombing,0};
 if(!eligible||!accepts)return 1;
 if(!spell||!attached||!bombing){out->damage=query(ctx,pw,ph,&out->bomb_hit);++out->queries;if(out->damage<0)return 0;}
 /* This second query is outside the attached-enemy primary suppression. Its
    bombHit reset/early return is observable even when it contributes no damage. */
 if(sw>0){int extra=query(ctx,sw,sh,&out->bomb_hit);++out->queries;if(extra<0)return 0;if(!out->bomb_hit){float total=(float)out->damage+(float)extra/((shot_type==3||shot_type==11)?6.5f:1.7f);if(!isfinite(total)||total>=(float)INT_MAX)return 0;out->damage=(int)total;}}
 return 1;
}
