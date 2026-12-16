/* SPDX-License-Identifier: GPL-3.0-or-later
 * AZA3 utility views. The stock windows retain ownership of service lifetimes.
 * Presentation changes are deferred until after LVGL dispatch. */
#define mid(a,y,f,c,s) label(a,0,y,256,f,c,ALIGN_CENTER,s)
#define app_left(a,x,y,f,c,s) label(a,x,y,244-(x),f,c,ALIGN_LEFT,s)
#define app_right(a,y,f,c,s) label(a,12,y,231,f,c,ALIGN_RIGHT,s)
static void symbol_at(AppSkin *a,int x,int y,int id,u16 ink) {
    SmoothFont *font=&a->fonts[FONT_UTILITY];
    const SmoothGlyph *m=font->glyphs+id-33;
    char text[2]={(char)id,0};
    lv_obj_t *o=label(a,x-m->width/2,y-m->height/2+font->f.line_height/2,
                      m->width,FONT_UTILITY,ink,ALIGN_LEFT,text);
    lv_obj_set_size(o,m->width,m->height);
}
static void hit(AppSkin *a,int x,int y,int w,int h,u32 key) {
    lv_obj_t *o=box(a,x,y,w,h,PAPER);
    set_bg_opa(o,0);
    action(a,o,key);
}
static void round_box(AppSkin *a,int x,int y,int w,int h,u16 c) {
    set_radius(box(a,x,y,w,h,c),h/2);
}
static void health_page(AppSkin *a) {
    /* AZA3's 0x2c0c9f40 adds the step delta (+6) to u16[hour]
       at +100 and u16[halfHour] at +316. Snapshot under the daily lock.
       The daily total is updated separately and can precede the history. */
    volatile const u8 *day=(volatile const u8 *)0x3ce65fd0;
    u16 bins[24]; u32 max=0;
    F(0x2c0c9904,void,(void))();
    u32 steps=*(volatile const u32 *)(day+628);
    for(int i=0;i<24;i++) bins[i]=((volatile const u16 *)(day+100))[i];
    F(0x2c0c9920,void,(void))();
    i32 rt[12]; fill8(rt,0,sizeof rt); rtc_get_time(rt);
    int hour=(u32)rt[3]<24?rt[3]:-1;
    for(int i=0;i<=hour;i++) if(bins[i]>max) max=bins[i];
    char b[40];
    symbol_at(a,23,65,ART_SHOES,a->ink);
    app_left(a,42,66,FONT_INFO,a->ink,"STEPS");
    put(putn(b,steps/100,1),"%");
    app_right(a,66,FONT_TITLE,a->ink,b);
    step_text(b,steps);
    app_left(a,11,103,steps>9999?FONT_LARGE:FONT_TOTAL,WHITE_INK,b);
    app_right(a,111,FONT_INFO,MUTED,"/ 10,000");
    box(a,13,136,230,6,a->dim);
    int progress=steps>=10000?230:steps*230/10000;
    if(progress) box(a,13,136,progress,6,a->ink);
    symbol_at(a,129,187,ART_HGRID,a->dim);
    if(!steps || !max) mid(a,187,FONT_INFO,MUTED,steps?"NO HOURLY DATA":"0 STEPS");
    for(int i=0;i<24;i++){
        int x=13+(97*i+5)/10;
        if(i%6==0) { put2(b,i); app_left(a,x,224,FONT_TINY,MUTED,b); }
        if(steps && max && i<=hour){
            int h=bins[i]*50/max+1;
            box(a,x,210-h,7,h,!bins[i]?a->dim:i==hour?WHITE_INK:a->ink);
        }
    }
    static const u8 details[]={0x14,0x13,0x32};
    static const char *const fields[]={"HEART RATE","STRESS","EST. DIST."};
    for(int i=0;i<3;i++){
        int y=267+50*i;
        box(a,12,y-25,233,1,a->dim);
        symbol_at(a,26,y,ART_OPTION0+(i?5+i:4),a->ink);
        app_left(a,46,y,FONT_INFO,MUTED,fields[i]);
        put(b,"--");
        if(!i){
            char *end=heart_text(b);
            if(end) put(end," bpm");
        } else if(i==1){
            u32 v=LAST_STRESS->score;
            if(LAST_STRESS->timestamp && v<=100) putn(b,v,1);
        } else {
            u32 n=(steps/40)*3+((steps%40)*3+20)/40;
            put(put2(put(putn(b,n/100,1),"."),n%100)," km");
        }
        app_right(a,y,FONT_TITLE,WHITE_INK,b);
        hit(a,0,y-25,256,50,details[i]);
    }
    /* AZA3 Health summary (0x2c1e6884). Steps includes distance and calories.
       Keep the title as the route to the full Samsung Health list. */
    hit(a,0,45,256,197,0x32);
}
static void world_page(AppSkin *a){
    u32 n=F(0x2c14072c,u32,(void))();
    if(!n) mid(a,195,FONT_INFO,MUTED,"SYNC CITIES ON PHONE");
    for(u32 i=0;i<n && i<3;i++){
        u32 city[42]; fill8(city,0,sizeof city);
        F(0x2c1ea408,void,(u32,u32*))(i,city);
        u32 h=city[39],m=city[40];
        if(h>=24 || m>=60) continue;
        char b[80]; int y=100+112*i;
        if(i) box(a,12,y-56,233,1,a->dim);
        symbol_at(a,49,y,ART_DIAL,a->ink);
        symbol_at(a,49,y,ART_HOUR0+((h+(m>=45))%12),WHITE_INK);
        symbol_at(a,49,y,ART_MIN0+m,a->ink);
        ((char*)city)[83]=0;
        one_line(b,(char*)city+52,143,10);
        app_left(a,100,y-28,FONT_INFO,a->ink,b);
        format_hm(b,h,m,a->clock12);
        app_left(a,100,y+3,FONT_LARGE,WHITE_INK,b);
        if(a->clock12) app_left(a,211,y+7,FONT_INFO,MUTED,h<12?"AM":"PM");
        int zone=(int)city[41]+F(0x2c0cb900,int,(void))();
        if(zone>=-720 && zone<=840){
            u32 z=zone<0?-zone:zone;
            char *p=putn(put(b,zone<0?"UTC-":"UTC+"),z/60,1);
            if(z%60) put2(put(p,":"),z%60);
            app_left(a,101,y+34,FONT_INFO,MUTED,b);
        }
    }
    if(n>3) hit(a,0,45,256,350,ORIGINAL);
}
static void calc_page(AppSkin *a){
    static const char keys[][3]={"AC","","%","÷","7","8","9","×","4","5","6","-","1","2","3","+","±","0",".","="};
    a->value[1]=app_right(a,65,FONT_MENU,MUTED,"");
    a->value[0]=app_right(a,103,FONT_LARGE,WHITE_INK,"0");
    for(int i=0;i<20;i++){
        int x=11+59*(i%4),y=135+51*(i/4),op=i<4||i%4==3;
        lv_obj_t *o=box(a,x,y,56,46,i==19?a->ink:op?a->dark:0x10a3);
        set_radius(o,5); set_border_width(o,1); set_border_color(o,op?a->dim:0x2146);
        action(a,o,20+i);
        if(i==1) symbol_at(a,x+28,y+23,ART_ERASE,a->ink);
        else label(a,x,y+23,56,FONT_KEY,i==19?PAPER:op?a->ink:WHITE_INK,ALIGN_CENTER,keys[i]);
    }
}
static void calc_update(AppSkin *a){
    u8 *p=MODEL(0x20114d70);
    if(!p || NODE(p,0)!=a->root || widget_class(NODE(p,8))!=LABEL_CLASS) return;
    const char *s=F(0x2c28df00,const char *,(lv_obj_t *))(NODE(p,8));
    /* AZA3 already groups thousands ("1,234"); show its text as it is. */
    char b[80];one_line(b,s && *s?s:"0",700,10);
    int n=0;
    while(b[n]) n++;
    int small=n>10;
    for(int i=0;i<n;i++) if((b[i]<'0'||b[i]>'9') && b[i]!=',' && b[i]!='.' && b[i]!='-') small=1;
    if(a->level!=(u32)small){
        a->level=small;
        int font=small?FONT_MENU:FONT_LARGE;
        set_text_font(a->value[0],&a->fonts[font].f);
    }
    TXT(a->value[0],a->cache[0],b);
}
static void settings_page(AppSkin *a){
    static const char *const names[]={"MODES","NOTIFICATIONS","VIBRATION","DISPLAY","HEALTH","ADVANCED",
                                      "SECURITY","SAFETY","GENERAL","TUTORIALS","ABOUT BAND"};
    lv_obj_t *head=a->header;
    a->header=box(a,0,44,256,337,PAPER);
    lv_obj_add_flag(a->header,FL_SCROLLABLE|FL_CLICKABLE);
    for(int i=0;i<11;i++){
        int y=28+56*i;
        symbol_at(a,27,y,ART_OPTION0+(i<6?i:5),a->ink);
        app_left(a,53,y,FONT_MENU,WHITE_INK,names[i]);
        app_left(a,223,y,FONT_TITLE,a->ink,">");
        box(a,13,y+28,230,1,a->dim);
        hit(a,0,y-27,250,54,0x37+i);
    }
    a->header=head;
}
static void camera_page(AppSkin *a){
    int delay=!a->remote && *(volatile u8 *)0x200fadc5;
    symbol_at(a,128,154,ART_IRIS,a->ink);
    if (a->remote || a->remote_hint)
        a->value[0]=label(a,8,262,240,FONT_INFO,a->ink,ALIGN_CENTER,a->remote?"":"OPEN VOX CAM");
    else {
        round_box(a,74,259,7,7,a->ink);
        app_left(a,93,262,FONT_INFO,a->ink,"CONNECTED");
    }
    symbol_at(a,128,337,ART_SHUTTER,a->ink);
    round_box(a,96,305,65,65,WHITE_INK);
    symbol_at(a,45,336,ART_DELAY,delay?WHITE_INK:a->ink);
    if(delay) label(a,15,369,60,FONT_INFO,WHITE_INK,ALIGN_CENTER,"ON");
    symbol_at(a,210,336,ART_RECONNECT,a->ink);
    hit(a,11,303,67,72,a->remote?PREVIOUS:20);
    hit(a,84,292,88,89,a->remote?PRIMARY:21);
    hit(a,179,300,63,75,a->remote?NEXT:22);
}
static void alarm_page(AppSkin *a){
    u32 n=F(0x2c156080,u32,(void))();
    if(n>20) n=20;
    lv_obj_t *head=a->header;
    a->header=box(a,0,44,256,282,PAPER);
    if(n>3) lv_obj_add_flag(a->header,FL_SCROLLABLE|FL_CLICKABLE);
    for(u32 i=0;i<n;i++){
        u32 rec[7]; fill8(rec,0,sizeof rec); u8 *r=(u8*)rec,count=0;
        if(!F(0x2c15609e,int,(void*,u32,u32,u8*))(r,1,i,&count) || r[1]>23 || r[2]>59) break;
        int y=38+92*i,on=r[4];
        char b[24];format_hm(b,r[1],r[2],a->clock12);
        app_left(a,16,y,FONT_LARGE,on?WHITE_INK:MUTED,b);
        if(a->clock12) app_left(a,135,y,FONT_INFO,MUTED,r[1]<12?"AM":"PM");
        for(int j=0;j<7;j++) b[j]=(r[3]>>j)&1?"SMTWTFS"[j]:'-';
        b[7]=0;
        app_left(a,18,y+33,FONT_INFO,on?a->ink:MUTED,!r[3]?"ONCE":r[3]==62?"WEEKDAYS":
                 r[3]==65?"WEEKENDS":r[3]==127?"EVERY DAY":b);
        round_box(a,190,y-6,50,28,on?a->ink:0x3209);
        round_box(a,on?215:194,y-3,21,21,on?PAPER:MUTED);
        hit(a,6,y-31,163,75,20+i);
        hit(a,174,y-24,76,65,50+i);
        if(i+1<n) box(a,13,y+58,231,1,a->dim);
    }
    a->header=head;
    /* After the opaque list box, which would otherwise cover it. */
    if(!n) mid(a,180,FONT_MENU,MUTED,"NO LOCAL ALARMS");
    button(a,PRIMARY,12,232,"+  ADD ALARM");
}
static u32 month_days(int year,int month){
    static const u8 lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return lengths[month-1]+(month==2 && year%4==0 && (year%100!=0 || year%400==0));
}
enum { CAL_PREV=10, CAL_NEXT, CAL_HOME, CAL_OPEN };
/* AZA3 returns the number copied and writes the total separately. Request
 * one 488-byte record at a time, even for days with many appointments. */
static int calendar_read(u32 *record,u8 *count,u32 day,u8 index) {
    fill8(record,0,488);
    *count=0;
    return F(0x2c0c4550,int,(void*,u32,u32,u8*,u32))(record,1,index,count,day*86400u+43200);
}
static char *calendar_time(char *b,u32 stamp,int twelve) {
    i32 tm[12]; fill8(tm,0,sizeof tm);
    F(0x2c0cbbbc,void,(u32,i32*))(stamp,tm);
    format_hm(b,tm[3],tm[2],twelve);
    return twelve?put(b+5,tm[3]<12?" AM":" PM"):b+5;
}
static void calendar_detail(AppSkin *a,u32 day) {
    u32 record[122]; char b[80];
    int ok=calendar_read(record,&a->cal_count,day,a->cal_index);
    if(!ok && a->cal_index) {
        a->cal_index=0;
        ok=calendar_read(record,&a->cal_count,day,0);
    }
    box(a,12,107,232,1,a->dim);
    button(a,PRIMARY,12,232,"MONTH");
    u32 bit=1u<<(a->selected-1);
    if(!ok || !a->cal_count) {
        a->cal_events&=~bit;
        mid(a,202,FONT_MENU,MUTED,"NO EVENTS");
        return;
    }
    a->cal_events|=bit;
    char *end=calendar_time(b,record[118],a->clock12);
    if(record[119]>record[118]) calendar_time(put(end," - "),record[119],a->clock12);
    mid(a,141,a->clock12?FONT_MENU:FONT_TRACK,a->ink,b);
    char *title=(char*)record+16;
    title[103]=0;
    if(!*title) mid(a,184,FONT_MENU,WHITE_INK,"UNTITLED");
    for(int row=0;row<3 && *title;row++) {
        one_line(b,title,228,11);
        if(!*b) break;
        mid(a,184+26*row,FONT_MENU,WHITE_INK,b);
        for(char *q=b;*q;q++) title++;
    }
    if(a->cal_count>1) {
        for(int j=0;j<2;j++) {
            int x=j?191:12;
            lv_obj_t *o=box(a,x,265,53,46,a->dark);
            set_radius(o,6); action(a,o,j?NEXT:PREVIOUS);
            label(a,x,288,53,FONT_TRACK,a->ink,ALIGN_CENTER,j?">":"<");
        }
        putn(put(putn(b,a->cal_index+1,1)," / "),a->cal_count,1);
        mid(a,288,FONT_MENU,MUTED,b);
    }
}
static void calendar_tap(AppSkin *a,u32 key) {
    if(key==CAL_HOME || key==PRIMARY) {
        if(!a->cal_detail) a->month=a->selected=0;
        a->cal_detail=0;
    } else if(key==CAL_PREV || key==CAL_NEXT) {
        int step=key==CAL_NEXT?1:-1;
        u32 last=month_days(a->month/12,a->month%12+1);
        if(a->cal_detail && (step<0?a->selected>1:a->selected<last)) a->selected+=step;
        else {
            int m=a->month+step;
            if(m<1971*12 || m>=2105*12) return;
            a->month=m;
            a->selected=a->cal_detail && step<0?month_days(m/12,m%12+1):1;
        }
    } else if(key==PREVIOUS || key==NEXT) {
        if(!a->cal_count) return;
        a->cal_index=(a->cal_index+a->cal_count+(key==NEXT?1:-1))%a->cal_count;
        a->changed=1;
        return;
    } else if(key==CAL_OPEN) a->cal_detail=1;
    else if(key>=21 && key<=51) {
        a->cal_detail=a->selected==key-20;
        a->selected=key-20;
    } else return;
    a->cal_index=0;
    a->changed=1;
}
static void calendar_page(AppSkin *a){
    i32 rt[12]; fill8(rt,0,sizeof rt);rtc_get_time(rt);
    if(rt[6]<1971 || rt[6]>2104 || rt[5]<1 || rt[5]>12 || rt[4]<1 || rt[4]>31) {
        mid(a,190,FONT_MENU,MUTED,"SYNC DATE");return;
    }
    if(!a->month) a->month=rt[6]*12+rt[5]-1;
    int yr=a->month/12,mo=a->month%12+1;
    int days=0;
    for(int y=1970;y<yr;y++) days+=337+month_days(y,2);
    for(int m=1;m<mo;m++) days+=month_days(yr,m);
    int offset=(days+3)%7, n=month_days(yr,mo),pitch=n+offset>35?30:36;
    if(!a->selected) a->selected=rt[4];
    /* Event days found in this month survive rebuilds (a day tap, the hour). */
    if(a->cal_month!=a->month) { a->cal_month=a->month; a->cal_seen=a->cal_events=0; }
    char b[80];
    char *s=put(a->cal_detail?put(put2(b,a->selected)," "):b,MONTHS[mo-1]);
    for(char *q=b;q<s;q++) if(*q>='a' && *q<='z') *q-=32;
    if(s>b && s[-1]=='.') s--;
    putn(put(s," "),yr,4);
    mid(a,76,FONT_TRACK,WHITE_INK,b);
    app_left(a,18,76,FONT_TRACK,a->ink,"<");app_right(a,76,FONT_TRACK,a->ink,">");
    hit(a,0,45,55,60,CAL_PREV);hit(a,201,45,55,60,CAL_NEXT);
    if(a->cal_detail) { calendar_detail(a,days+a->selected-1); return; }
    for(int j=0;j<7;j++){
        b[0]="MTWTFSS"[j];b[1]=0;
        label(a,10+34*j,119,32,FONT_INFO,a->ink,ALIGN_CENTER,b);
    }
    box(a,12,136,233,1,a->dim);
    for(int j=0;j<n;j++){
        int x=26+34*((offset+j)%7),y=160+pitch*((offset+j)/7),selected=(int)a->selected==j+1;
        if(selected) round_box(a,x-15,y-15,31,31,a->ink);
        else if(a->cal_events>>j&1) round_box(a,x-2,y+11,5,5,a->ink);
        putn(b,j+1,1);
        label(a,x-16,y,32,FONT_MENU,selected?PAPER:(offset+j)%7>=5?MUTED:WHITE_INK,ALIGN_CENTER,b);
        hit(a,x-16,y-14,33,pitch-1,21+j);
    }
    box(a,12,331,233,1,a->dim);
    /* One AZA3 calendar record, like 0x2c209524. Avoid scanning the
       entire calendar database during a single LVGL update. */
    a->progress=days; a->level=0;
    a->value[0]=app_left(a,14,362,FONT_INFO,a->ink,"");
    a->value[1]=app_left(a,82,362,FONT_MENU,WHITE_INK,"");
    hit(a,0,335,254,60,CAL_OPEN);
}
static void calendar_tick(AppSkin *a) {
    if(!a->value[0]) return;
    int n=month_days(a->month/12,a->month%12+1);
    if(a->level>=(u32)n || !a->selected || a->selected>(u32)n) return;
    int j=a->level++,selected=a->selected-1;
    if(j==0) j=selected; else if(j<=selected) j--;
    if(j!=selected && a->cal_seen>>j&1) return;
    u32 record[122]; u8 count;
    int ok=calendar_read(record,&count,a->progress+j,0);
    a->cal_seen|=1u<<j;
    if(ok && count) a->cal_events|=1u<<j; else a->cal_events&=~(1u<<j);
    if(j==selected){
        char b[80];b[0]=0; i32 tm[12]; fill8(tm,0,sizeof tm);
        if(ok && count){
            F(0x2c0cbbbc,void,(u32,i32*))(record[118],tm);
            format_hm(b,tm[3],tm[2],a->clock12);
        }
        lv_label_set_text(a->value[0],b);
        ((char*)record)[119]=0;
        one_line(b,ok && count?(char*)record+16:"NO EVENTS",160,11);
        lv_label_set_text(a->value[1],b);
    } else if(ok && count) {
        int offset=(a->progress+3)%7;
        round_box(a,24+34*((offset+j)%7),171+(n+offset>35?30:36)*((offset+j)/7),5,5,a->ink);
    } else return;
    /* A new dot or event caption can be the first write to the other
       direct-mode buffer. Redraw its whole page on these mutations. */
    F(0x2c2782a8,void,(lv_obj_t *))(a->root);
}
static void utility_page(AppSkin *a){
    switch(a->app){
    case APP_HEALTH: health_page(a);break;
    case APP_SETTINGS: settings_page(a);break;
    case APP_WORLD: world_page(a);break;
    case APP_CALC: calc_page(a);break;
    case APP_CALENDAR: calendar_page(a);break;
    case APP_CAMERA: camera_page(a);break;
    case APP_ALARM: alarm_page(a);break;
    }
}
static void utility_tap(AppSkin *a,u32 key){
    lv_obj_t *r=a->root;
    if(a->app==APP_SETTINGS || a->app==APP_HEALTH){
        if(a->app==APP_HEALTH) {
            health_route.tick=lv_tick_get();
            health_route.kind=key==0x14?PULSE:key==0x13?STRESS:STEP_DETAIL;
        }
        wm_open(2,key,0,0xf);
    } else if(a->app==APP_CALENDAR){
        calendar_tap(a,key);
    } else if(a->app==APP_CALC && key>=20 && key<40){
        static const u8 map[]={19,18,16,14,7,8,9,13,4,5,6,12,1,2,3,11,17,0,10,15};
        int index=map[key-20];
        if(!is_widget(r,index+1,BUTTON_CLASS)) return;
        calc_update(a);
        if(index==15 && a->cache[1][0]){
            char expr[160];
            put(put(expr,a->cache[1]),a->cache[0]);
            one_line(a->cache[1],expr,231,10);
            lv_label_set_text(a->value[1],a->cache[1]);
        } else if(index==15 || index==19 || !a->cache[1][0]) lv_label_set_text(a->value[1],"");
        if(index==15 || index==19) a->cache[1][0]=0;
        send_tap(app_child(r,index+1),8);
        if(index>=11 && index<=14){
            /* A chained operator first applies the pending one. Take the
               running result AZA3 shows after the tap, not the last operand. */
            static const char *const op[]={" + "," - "," × "," ÷ "};
            calc_update(a);
            one_line(a->cache[1],a->cache[0],165,11);
            int n=0; while(a->cache[1][n]) n++;
            put(a->cache[1]+n,op[index-11]);
            lv_label_set_text(a->value[1],a->cache[1]);
        }
    } else if(a->app==APP_CAMERA){
        if(key==22) {
            if(vox_title(PLAYER_TITLE) && PLAYER_TITLE[-24]==3) wm_open(2,0x1c,0,0xf);
            else { a->remote_hint=1; a->changed=1; }
            return;
        }
        if(*(volatile u8*)0x200fadc4==1 && is_widget(r,0,OBJ_CLASS)){
            lv_obj_t *panel=app_child(r,0);
            if(is_widget(panel,key-20,IMAGE_CLASS)){
                send_tap(app_child(panel,key-20),EV_CLICKED);return;
            }
        }
    } else if(a->app==APP_ALARM){
        if(key==PRIMARY){
            if(F(0x2c156080,u32,(void))()<20){
                F(0x2c15af0c,void,(u32))(0);
                F(0x2c224f04,void,(void))();
            }
            return;
        }
        u8 *model=MODEL(0x20114b1c);
        if(model && NODE(model,0)==r && model[36]==1){
            lv_obj_t *list=NODE(model,4);
            u32 target=key>=50?key-50:key-20;
            if(list && target<F(0x2c156080,u32,(void))() && is_widget(list,target+1,OBJ_CLASS)){
                lv_obj_t *row=app_child(list,target+1);
                if(is_widget(row,3,IMAGE_CLASS)){
                    a->changed=1;
                    send_tap(key>=50?app_child(row,3):row,EV_CLICKED);return;
                }
            }
        }
    }
}
