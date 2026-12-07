/* Side-panel geometry ends at y398; shield status and timers start below it. */
#define ENEMY_PAGE_ROWS 8u
#define ENEMY_PAGE_TICKS UINT64_C(200000000)
_Static_assert(TARGET_ENEMY_SIZE_CAPACITY==RB_CAPACITY+RL_CAPACITY+UI_PURE_STRESS_BULLETS,
               "histogram must hold every enemy projectile at once");
static TargetEnemySizes *enemy_sizes;
static bool enemy_sizes_attempted;
static unsigned enemy_panel_serial[2],enemy_panel_page[2];
static bool enemy_panel_valid[2],enemy_panel_details[2];
static TargetEnemySizes *enemy_sizes_begin(bool details)
{
    if(!enemy_sizes_attempted){enemy_sizes_attempted=true;enemy_sizes=calloc(1,sizeof *enemy_sizes);}
    if(enemy_sizes){enemy_sizes->count_only=!details;target_enemy_sizes_reset(enemy_sizes);}
    return enemy_sizes;
}
static blt_result_t enemy_size_panel(Paint *p,bool details)
{
    TargetEnemySizes *s=enemy_sizes;
    unsigned pages=s&&s->count?(s->count+ENEMY_PAGE_ROWS-1)/ENEMY_PAGE_ROWS:1;
    unsigned page=(unsigned)(demo9_ticks()/ENEMY_PAGE_TICKS)%pages;
    unsigned side=p->frame==DEMO9_FRAME_B,serial=s?s->serial:0;
    if(p->retained&&enemy_panel_valid[side]&&enemy_panel_serial[side]==serial&&enemy_panel_page[side]==page&&enemy_panel_details[side]==details)return BLT_OK;
    TRY(rect(p,520,290,112,108,0));
    char text[24];
    if(!s){TRY(label(p,520,296,"ENEMY SIZE NO DATA",0xfd20));return BLT_OK;}
    target_hud_decimal(text,sizeof text,"BULLETS ",s->total,0);
    TRY(label(p,520,details?296:290,text,0xffff));
    if(details){
    target_enemy_sizes_sort(s);
    TRY(label(p,520,308,"ENEMY SIZE COUNT",0x07ff));
    if(!s->count)TRY(label(p,520,320,"NONE",0xffff));
    for(unsigned i=0;i<ENEMY_PAGE_ROWS&&page*ENEMY_PAGE_ROWS+i<s->count;i++){
        const TargetEnemySizeRow *row=s->row+page*ENEMY_PAGE_ROWS+i;
        size_t n=target_hud_decimal(text,sizeof text,"",row->width,0);
        n+=target_hud_decimal(text+n,sizeof text-n,"X",row->height,0);
        target_hud_decimal(text+n,sizeof text-n,"  ",row->count,0);
        TRY(label(p,520,320+(int)i*9,text,0xffff));
    }
    if(s->overflow)TRY(label(p,520,391,"SIZE OVERFLOW",0xfd20));
    else if(pages>1){
        size_t n=target_hud_decimal(text,sizeof text,"PAGE ",page+1,0);
        target_hud_decimal(text+n,sizeof text-n,"/",pages,0);
        TRY(label(p,520,391,text,0x07ff));
    }
    }
    enemy_panel_valid[side]=true;enemy_panel_serial[side]=serial;enemy_panel_page[side]=page;enemy_panel_details[side]=details;
    return BLT_OK;
}
