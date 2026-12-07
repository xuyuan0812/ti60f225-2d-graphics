/* Research-only semantic profile data. No ECL bytes or presentation assets.
   Numeric values verified against local Japanese first-stage decoded evidence. */
#include "../road.h"
const rr_profile normal_profiles[14]={
 [0]={.kind=RR_APPROACH,.entry_duration=100,.approach_fraction=.6000000238418579f,.feedback=.0020000000949949026f,.feedback_ticks=90,.retreat_tick=90,.retreat_angle=3.1415927410125732f,.retreat_speed=.10000000149011612f,.acceleration=.009999999776482582f,.terminate_tick=5150},
 [1]={.kind=RR_HOLD,.entry_duration=60,.entry_angle=1.5707963705062866f,.entry_speed=2.200000047683716f,.retreat_tick=180,.retreat_angle=.39269909262657166f,.retreat_speed=.699999988079071f,.terminate_tick=5180,.child_tick=60,.children=2,.child_profile=2,.child_hp=50,.child_angles={0,3.1415927410125732f}},
 [2]={.kind=RR_ORBIT,.orbit_expand_ticks=100,.orbit_angular_speed=.05235987901687622f,.orbit_radial_speed=.6399999856948853f,.terminate_tick=5100},
 [3]={.kind=RR_HOLD,.entry_duration=60,.entry_angle=1.5707963705062866f,.entry_speed=2.200000047683716f,.retreat_tick=180,.retreat_angle=.39269909262657166f,.retreat_speed=.699999988079071f,.terminate_tick=5180,.child_tick=60,.children=2,.child_profile=4,.child_hp=50,.child_angles={0,3.1415927410125732f}},
 [4]={.kind=RR_ORBIT,.orbit_expand_ticks=100,.orbit_angular_speed=-.05235987901687622f,.orbit_radial_speed=.6399999856948853f,.terminate_tick=5100},
 [5]={.kind=RR_HOLD,.entry_duration=60,.entry_angle=1.5707963705062866f,.entry_speed=2,.retreat_tick=300,.retreat_angle=0,.retreat_speed=.699999988079071f,.terminate_tick=5300,.child_tick=70,.children=4,.child_profile=10,.child_hp=100,.child_angles={0,3.1415927410125732f,1.5707963705062866f,-1.5707963705062866f}},
 [6]={.kind=RR_UNSUPPORTED_KIND},[7]={.kind=RR_UNSUPPORTED_KIND},[8]={.kind=RR_UNSUPPORTED_KIND},[9]={.kind=RR_UNSUPPORTED_KIND},
 [10]={.kind=RR_ORBIT,.orbit_expand_ticks=100,.orbit_angular_speed=-.05235987901687622f,.orbit_radial_speed=.6399999856948853f,.terminate_tick=5100},
 [11]={.kind=RR_HOLD,.entry_duration=60,.entry_angle=1.5707963705062866f,.entry_speed=2,.retreat_tick=290,.retreat_angle=0,.retreat_speed=.699999988079071f,.terminate_tick=5290,.child_tick=50,.children=4,.child_profile=12,.child_hp=100,.child_angles={0,3.1415927410125732f,1.5707963705062866f,-1.5707963705062866f}},
 [12]={.kind=RR_ORBIT,.orbit_expand_ticks=100,.orbit_angular_speed=.05235987901687622f,.orbit_radial_speed=.6399999856948853f,.terminate_tick=5100},
 [13]={.kind=RR_CROSS,.random_angle_scale=.09817477315664291f,.entry_speed=3.700000047683716f,.terminate_tick=5000}
};
