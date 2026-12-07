/* Read-only animation facts from uploaded Japanese SHT; see FEEDBACK.md. */
static const int feedback_animation_0_0[]={0};
static const int feedback_animation_0_1[]={0,2,2};
static const int feedback_animation_0_2[]={0,2,2};
static const int feedback_animation_0_3[]={0,0,0,2,2};
static const int feedback_animation_0_4[]={0,0,0,2,2};
static const int feedback_animation_0_5[]={0,0,0,2,2,2,2};
static const int feedback_animation_1_0[]={4,6};
static const int feedback_animation_1_1[]={4,6};
static const int feedback_animation_1_2[]={4,4,6};
static const int feedback_animation_1_3[]={4,4,6,6};
static const int feedback_animation_1_4[]={4,4,4,6,6};
static const int feedback_animation_1_5[]={4,4,4,4,6,6,6};
static int feedback_animation(const BdShotSpec *spec){
 {const BdLevel*l=bd_level(0,0);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_0_0[i];}
 {const BdLevel*l=bd_level(0,8);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_0_1[i];}
 {const BdLevel*l=bd_level(0,24);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_0_2[i];}
 {const BdLevel*l=bd_level(0,48);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_0_3[i];}
 {const BdLevel*l=bd_level(0,80);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_0_4[i];}
 {const BdLevel*l=bd_level(0,128);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_0_5[i];}
 {const BdLevel*l=bd_level(1,0);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_1_0[i];}
 {const BdLevel*l=bd_level(1,8);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_1_1[i];}
 {const BdLevel*l=bd_level(1,24);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_1_2[i];}
 {const BdLevel*l=bd_level(1,48);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_1_3[i];}
 {const BdLevel*l=bd_level(1,80);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_1_4[i];}
 {const BdLevel*l=bd_level(1,128);for(int i=0;i<l->count;i++)if(spec==&l->specs[i])return feedback_animation_1_5[i];}
 return -1;
}
