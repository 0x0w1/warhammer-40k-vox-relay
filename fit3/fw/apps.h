/* SPDX-License-Identifier: GPL-3.0-or-later
 * R390XXU0AZA3 only. The window manager still owns all five applications.
 * Read their live view models, and deliver taps to the original controls.
 * A tap on the heading reveals the original page (including secondary actions).
 */
#define app_child(o,i) F(0x2c27afb0, lv_obj_t *, (lv_obj_t *, i32))(o,i)
#define app_count(o) F(0x2c27aff0, u32, (lv_obj_t *))(o)
#define app_align(o,x,y) F(0x2c277c80, void, (lv_obj_t *,u32,i32,i32))(o,1,x,y)
#define send_tap(o,code) F(0x2c27d8fc,void,(lv_obj_t *,u32,void *))(o,code,0)
#define MODEL(addr) (*(u8 *volatile *)(addr))
#define WORD(p,n) (*(const u32 *)((p)+(n)))
#define NODE(p,n) (*(lv_obj_t **)((p)+(n)))
enum { APP_MEDIA, APP_FIND, APP_WEATHER, APP_TIMER, APP_STOPWATCH };
enum { OBJ_CLASS=0x2c32ae74, LABEL_CLASS=0x2c388a94, IMAGE_CLASS=0x2c388b94,
       BUTTON_CLASS=0x2c388b5c, ARC_CLASS=0x2c388d08 };
enum { CHILD_CREATED=35, CHILD_DELETED=36, SHORT_TAP=4 };
enum { PRIMARY=1, SECONDARY, PREVIOUS, NEXT, VOLUME, ORIGINAL, QUIETER, LOUDER };
#define STOP_DATA ((const u8 *)0x20115258)
#define WEATHER_BYTES 580
typedef struct {
    lv_obj_t *root, *header, *clock, *value[8], *dial[61];
    lv_timer_t *timer;
    SmoothFont fonts[FONT_ART+1];
    u16 ink, dim, dark;
    u8 app, changed, building, clock12, original;
    u32 state, refreshed, progress, level;
    char time[6], cache[8][80];
    PixFont korean; HgReader hg;
} AppSkin;

static u16 shade(u16 c,u32 factor) {
    return ((((c&0xf81fu)*factor)>>8)&0xf81f) | ((((c&0x7e0u)*factor)>>8)&0x7e0);
}
static u32 widget_class(lv_obj_t *o) { return o ? *(const u32 *)o : 0; }
static int is_widget(lv_obj_t *parent, u32 index, u32 type) {
    return index < app_count(parent) && widget_class(app_child(parent,index)) == type;
}
static void passive(lv_obj_t *o) {
    lv_obj_clear_flag(o, FL_CLICKABLE | FL_SCROLLABLE);
}
static u8 *model(AppSkin *a) {
    static const u32 ptrs[]={0x2011624c,0x201169a4,0x201150d8,0x20115134,0x20115358};
    u8 *p=MODEL(ptrs[a->app]);
    return p && NODE(p,0)==a->root ? p : 0;
}
static void native_page(AppSkin *a) {
    a->original=1;
    show(a->header,0);
    lv_timer_pause(a->timer);
}
static void app_tap(lv_event_t *e) {
    AppSkin *a=lv_event_get_user_data(e);
    u32 key=(u32)USER_DATA(lv_event_get_target(e));
    if (key==ORIGINAL) { native_page(a); return; }
    u8 *p=model(a);
    if (!p || a->changed) return;
    lv_obj_t *target=0;
    u32 event=SHORT_TAP;
    switch (a->app) {
    case APP_MEDIA:
        if (p[656]) { native_page(a); return; }
        if (key==QUIETER || key==LOUDER) {
            u32 volume=WORD(p,228),max=WORD(p,220);
            if (!p[676] || !max || volume>max || (key==QUIETER?!volume:volume==max)) return;
            /* Same absolute/relative volume commands as AZA3's 0x2c1d81f4. */
            int absolute=F(0x2c0e6f70,int,(void))();
            F(0x2c1410e4,void,(u32,u32))(absolute?1:key==LOUDER?2:3,
                absolute?(key==LOUDER?volume+1:volume-1):1);
            return;
        }
        target=NODE(p,key==PREVIOUS?40:key==NEXT?36:key==VOLUME?44:28);
        if (key==VOLUME) native_page(a); /* the volume slider is a separate native panel */
        break;
    case APP_FIND: target=NODE(p,4); event=EV_CLICKED; break;
    case APP_TIMER: target=NODE(p,key==PRIMARY?136:132); event=EV_CLICKED; break;
    case APP_STOPWATCH:
        if (STOP_DATA[8]==1) target=NODE(p,key==PRIMARY?20:16);
        if (STOP_DATA[8]==2) target=NODE(p,key==PRIMARY?28:24);
        break;
    case APP_WEATHER:
        if (is_widget(a->root,0,IMAGE_CLASS) && is_widget(a->root,2,OBJ_CLASS)) {
            target=app_child(a->root,2); event=EV_CLICKED;
        }
        native_page(a);
        break;
    }
    /* A stock handler may synchronously delete the whole widget tree. */
    if (target) send_tap(target,event);
}
static void action(AppSkin *a,lv_obj_t *o,u32 key) {
    USER_DATA(o)=(void *)key;
    lv_obj_add_flag(o,FL_CLICKABLE);
    lv_obj_add_event_cb(o,app_tap,SHORT_TAP,a);
}
static lv_obj_t *box(AppSkin *a,int x,int y,int w,int h,u16 c) {
    lv_obj_t *o=mk_box(a->header,x,y,w,h,0,c);
    passive(o); return o;
}
static lv_obj_t *label(AppSkin *a,int x,int y,int w,int id,u16 color,int align,const char *text) {
    VFont *f=&a->fonts[id].f;
    lv_obj_t *o=mk_text(a->header,x,y-f->line_height/2,w,f,color,align,text);
    if (id!=FONT_ART) {
        lv_obj_set_size(o,w,f->line_height);
    }
    passive(o);
    return o;
}
static lv_obj_t *art(AppSkin *a,int x,int y,int symbol,u16 c) {
    const SmoothGlyph *m=&a->fonts[FONT_ART].glyphs[symbol-33];
    char b[2]={(char)symbol,0};
    lv_obj_t *o=label(a,x,y+96,m->width,FONT_ART,c,ALIGN_LEFT,b);
    lv_obj_set_size(o,m->width,m->height);
    return o;
}
static void button(AppSkin *a,int key,int x,int w,const char *name) {
    int active=key==PRIMARY;
    lv_obj_t *o=box(a,x,334,w,49,active?a->ink:a->dark);
    set_radius(o,6);
    set_border_width(o,1);
    set_border_color(o,active?a->ink:a->dim);
    action(a,o,key);
    label(a,x,358,w,FONT_MENU,active?PAPER:WHITE_INK,ALIGN_CENTER,name);
}
static char *duration(char *b,u32 seconds) {
    if (seconds>=3600) b=put(put2(b,seconds/3600),":");
    return put2(put(put2(b,seconds/60%60),":"),seconds%60);
}
static void app_button(lv_obj_t *o, AppSkin *a) {
    set_radius(o, 6); set_border_width(o, 1); set_border_color(o,a->dim);
    set_bg_color(o,a->dark); set_bg_opa(o,255);
}
static void presets(AppSkin *a) {
    lv_obj_t *r=a->root;
    if (is_widget(r,1,OBJ_CLASS)) {
        lv_obj_t *list=app_child(r,1);
        if (app_count(list)!=13 || !is_widget(list,0,LABEL_CLASS)) return;
        app_align(list,0,44);
        lv_obj_set_size(list,256,354);
        for (u32 i=0;i<app_count(list);i++) {
            lv_obj_t *item=app_child(list,i);
            if (widget_class(item)==LABEL_CLASS) set_text_color(item,a->ink);
            if (i && widget_class(item)==IMAGE_CLASS && is_widget(item,0,LABEL_CLASS) && is_widget(item,1,LABEL_CLASS)) {
                app_align(item,8+122*((i-1)%2),30+68*((i-1)/2));
                lv_obj_set_size(item,114,60);
                app_button(item,a);
                app_align(app_child(item,0),0,4);
                app_align(app_child(item,1),0,33);
                for (int j=0;j<2;j++) {
                    lv_obj_t *label=app_child(item,j);
                    lv_obj_set_width(label,112);
                    set_text_align(label,ALIGN_CENTER);
                }
            }
            if (is_widget(item,0,LABEL_CLASS)) set_text_color(app_child(item,0),WHITE_INK);
            if (is_widget(item,1,LABEL_CLASS)) set_text_color(app_child(item,1),a->ink);
        }
    }
}
static void skin_find(AppSkin *a,u8 *p) {
    int ringing=p[13]==1;
    art(a,32,62,ART_GRID,a->dim);
    if (ringing) art(a,32,62,ART_SWEEP,shade(a->ink,86));
    art(a,32,62,ringing?ART_RING:ART_PHONE,a->ink);
    label(a,8,284,240,FONT_FIND,a->ink,ALIGN_CENTER,ringing?"RINGING":p[13]==2?"OFFLINE":"READY");
    button(a,PRIMARY,14,228,ringing?"STOP":p[13]==2?"OK":"RING PHONE");
}
static void skin_media(AppSkin *a,u8 *p) {
    static const u8 heights[]={6,38,15,28,17,14,10,8,17,9,30,11,36,22,31,28,20,24,9,11,6,16,12,27,24,27,34,19,35,8,26,9,11,7,14,19,18,32,13};
    int playing=p[64]==3;
    for (int k=0;k<39;k++) {
        int h=playing?heights[k]:heights[k]/4;
        box(a,13+k*6,100-h,3,2*h+1,k<19?a->ink:a->dim);
    }
    a->value[0]=label(a,7,165,242,FONT_TRACK,WHITE_INK,ALIGN_CENTER,"");
    a->value[1]=label(a,7,195,242,FONT_INFO,MUTED,ALIGN_CENTER,"");
    box(a,15,227,226,3,a->dim);
    a->value[2]=box(a,15,227,1,3,a->ink);
    a->value[3]=box(a,15,223,6,11,a->ink);
    a->value[4]=label(a,14,248,110,FONT_TINY,MUTED,ALIGN_LEFT,"");
    a->value[5]=label(a,132,248,110,FONT_TINY,MUTED,ALIGN_RIGHT,"");
    for (int k=0;k<3;k++) {
        int x=46+82*k,r=k==1?32:26;
        lv_obj_t *o=box(a,x-r,300-r,2*r,2*r,PAPER);
        set_radius(o,r); set_border_width(o,2); set_border_color(o,k==1?a->ink:a->dim);
        action(a,o,k==0?PREVIOUS:k==1?PRIMARY:NEXT);
        art(a,x-12,288,k==0?ART_PREV:k==2?ART_NEXT:playing?ART_PAUSE:ART_PLAY,k==1?a->ink:WHITE_INK);
    }
    action(a,box(a,0,342,36,51,PAPER),QUIETER);
    action(a,box(a,36,342,184,51,PAPER),VOLUME);
    action(a,box(a,220,342,36,51,PAPER),LOUDER);
    label(a,13,367,230,FONT_TITLE,a->ink,ALIGN_LEFT,"-");
    label(a,13,367,230,FONT_TITLE,a->ink,ALIGN_RIGHT,"+");
    for (int k=0;k<16;k++) a->dial[k]=box(a,35+12*k,362,9,12,a->dim);
}
/* Clip to one line on UTF-8 character boundaries. No partial Hangul glyphs. */
static void one_line(char *out,const char *src,int width,int advance) {
    int n=0;
    while (*src && n<72) {
        u8 c=*src;
        int bytes=c<128?1:c<192?0:c<224?2:c<240?3:4;
        width-=bytes==1?advance:16;
        if (!bytes || width<0) break;
        for (int i=1;i<bytes;i++) if ((src[i]&192)!=128) { out[n]=0; return; }
        if (c<32) { out[n++]=' '; src++; }
        else while (bytes--) out[n++]=*src++;
    }
    out[n]=0;
}
static void media_values(AppSkin *a,u8 *p) {
    /* Native player snapshot at +64. The stock progress arc divides +80 by +72. */
    int connected=p[676]!=0;
    u32 total=connected?WORD(p,72):0, pos=WORD(p,80);
    if (total>86400000 || WORD(p,76)) total=0;
    if (pos>total) pos=total;
    const char *title=!connected?"Not connected":p[88]?(char *)p+88:p[392]?(char *)p+392:"No track";
    const char *artist=connected && p[88]?(char *)p+152:"";
    char line[80];
    one_line(line,title,242,13);
    TXT(a->value[0],a->cache[0],line);
    one_line(line,artist,242,9);
    TXT(a->value[1],a->cache[1],line);
    u32 width=total?((pos/100)*226/(total/100+1)):0;
    if (a->progress!=width+!!total) {
        a->progress=width+!!total;
        show(a->value[2],width!=0); show(a->value[3],total!=0);
        lv_obj_set_width(a->value[2],width); lv_obj_set_pos(a->value[3],12+width,223);
    }
    char b[16]; duration(b,pos/1000);
    TXT(a->value[4],a->cache[4],total?b:"--:--");
    duration(b,total/1000);
    TXT(a->value[5],a->cache[5],total?b:"--:--");
    u32 max=WORD(p,220), vol=WORD(p,228);
    u32 level=connected && max && vol<=max ? vol*16/max : 0;
    if (a->level!=level) {
        a->level=level;
        for (u32 i=0;i<16;i++) set_bg_color(a->dial[i],i<level?a->ink:a->dim);
    }
}
static void skin_timer(AppSkin *a,u8 *p) {
    int paused=!p[576];
    for (int i=0;i<=60;i++) a->dial[i]=art(a,tick_xy[i][0],tick_xy[i][1],ART_TICK0+i,a->dim);
    label(a,8,128,240,FONT_INFO,a->ink,ALIGN_CENTER,paused?"PAUSED":"REMAINING");
    a->value[0]=label(a,19,175,218,WORD(p,564)>=3600?FONT_FRACTION:FONT_TIMER,WHITE_INK,ALIGN_CENTER,"");
    char b[18]; duration(put(b,"/ "),WORD(p,564));
    label(a,8,219,240,FONT_INFO,MUTED,ALIGN_CENTER,b);
    button(a,SECONDARY,12,106,"CANCEL");
    button(a,PRIMARY,128,116,paused?"RESUME":"PAUSE");
}
static void timer_values(AppSkin *a,u8 *p) {
    u32 total=WORD(p,564), left=*(volatile u32 *)0x201151ec;
    if (!total || left>total) return;
    char b[16]; duration(b,left);
    TXT(a->value[0],a->cache[0],b);
    u32 progress=left?1+60*left/total:0;
    if (progress==a->progress) return;
    a->progress=progress;
    for (u32 i=0;i<=60;i++) set_text_color(a->dial[i],i<progress?a->ink:a->dim);
}
static char *lap_text(char *b,u32 ms) {
    return put2(put(duration(b,ms/1000),"."),ms/10%100);
}
static void skin_watch(AppSkin *a) {
    const u8 *p=STOP_DATA;
    int paused=p[8]==2;
    u32 count=p[248];
    char b[24];
    label(a,15,75,125,FONT_INFO,a->ink,ALIGN_LEFT,paused?"PAUSED":"RUNNING");
    put2(put(b,"LAP "),count);
    label(a,148,75,93,FONT_INFO,MUTED,ALIGN_RIGHT,b);
    int hours=WORD(p,0)>=3600000;
    a->value[0]=label(a,hours?11:28,125,hours?160:156,hours?FONT_FRACTION:FONT_WATCH,WHITE_INK,ALIGN_LEFT,"");
    a->value[1]=label(a,176,134,57,FONT_FRACTION,a->ink,ALIGN_RIGHT,"");
    /* A tap on the header gives access to the full scrollable lap history. */
    for (u32 k=0;k<3 && k<count && count<=59;k++) {
        int y=191+47*k;
        u32 n=count-k, ms=WORD(p,8+4*n);
        if (n>1) ms-=WORD(p,4+4*n);
        box(a,13,y-24,230,1,a->dim);
        put2(put(b,"LAP "),n);
        label(a,15,y,85,FONT_INFO,k?MUTED:a->ink,ALIGN_LEFT,b);
        lap_text(b,ms);
        label(a,108,y,134,FONT_TITLE,WHITE_INK,ALIGN_RIGHT,b);
    }
    button(a,SECONDARY,12,106,paused?"RESET":"LAP");
    button(a,PRIMARY,128,116,paused?"RESUME":"PAUSE");
}
static void watch_values(AppSkin *a) {
    u32 ms=WORD(STOP_DATA,0);
    char b[16]; duration(b,ms/1000);
    TXT(a->value[0],a->cache[0],b);
    put2(put(b,"."),ms/10%100);
    TXT(a->value[1],a->cache[1],b);
}
static char *temperature(char *b,int v) {
    if (v < -150 || v>200) return put(b,"--");
    if (v<0) { *b++='-'; v=-v; }
    return put(putn(b,v,2),"°");
}
static void local_hm(char *b,const u8 *w,u32 stamp) {
    /* Use the stock weather timezone conversion, including half-hour offsets. */
    u32 sec=F(0x2c16e670,u32,(u32,const u8 *))(stamp,w+248);
    put2(put(put2(b,sec/3600%24),":"),sec/60%60);
}
static int weather_art(AppSkin *a,int x,int y,u8 kind,int day,int small) {
    /* AZA3 condition names at 0x2c2dcba4, independent of locale. */
    int id;
    switch (kind) {
    case 0: id=day?ART_BIG_SUN:ART_BIG_NIGHT; break;
    case 1: id=day?ART_BIG_PARTLY:ART_BIG_PARTLY_NIGHT; break;
    case 2: id=ART_BIG_CLOUD; break;
    case 4: case 5: case 6: case 21: id=ART_BIG_RAIN; break;
    case 10: case 11: case 13: case 14: id=ART_BIG_SNOW; break;
    case 20: id=ART_BIG_HAIL; break;
    default:
        /* Retain Samsung's day/night artwork for other conditions. */
        if (kind<24) {
            const char *const *table=(const char *const *)0x2c2f272c;
            lv_obj_t *o=lv_img_create(a->header);
            lv_img_set_src(o,table[kind*5+(small?3:1)+!day]);
            F(0x2c277c80,void,(lv_obj_t *,u32,i32,i32))(o,9,x-128,y-201);
            passive(o);
        }
        return -1;
    }
    id-=ART_BIG_CLOUD;
    art(a,x-(small?15:40),y-(small?15:40),(small?ART_MINI_CLOUD:ART_BIG_CLOUD)+id,a->ink);
    return id;
}
static void skin_weather(AppSkin *a,u8 *p) {
    /* Same record size, selection and read/release sequence as the stock city view. */
    u32 words[WEATHER_BYTES/4]; u8 *w=(u8 *)words,count=0;
    fill8(w,0,WEATHER_BYTES);
    int got=F(0x2c1098dc,int,(void *,u32,u32,u8 *))(w,1,p[108],&count);
    F(0x2c109958,void,(void))();
    if (got!=1 || !count || !WORD(w,224) || !w[29]) {
        art(a,88,104,ART_BIG_CLOUD,a->ink);
        label(a,0,230,256,FONT_TITLE,WHITE_INK,ALIGN_CENTER,"NO WEATHER DATA");
        label(a,0,273,256,FONT_INFO,MUTED,ALIGN_CENTER,"Sync with phone");
        if (is_widget(a->root,0,IMAGE_CLASS)) button(a,PRIMARY,14,228,"ADD CITY");
        return;
    }
    char b[80];
    w[220]=0; w[263]=0;
    one_line(b,(char *)w+29,165,11);
    lv_obj_t *city=label(a,12,69,165,FONT_TITLE,WHITE_INK,ALIGN_LEFT,b);
    lv_obj_set_size(city,165,20);
    local_hm(b,w,WORD(w,224));
    label(a,180,69,64,FONT_TINY,MUTED,ALIGN_RIGHT,b);
    int icon=weather_art(a,57,159,w[221],w[264],0);
    int temp=*(short *)(w+228);
    temperature(b,temp);
    label(a,113,148,141,temp<=-100?FONT_FRACTION:FONT_TEMP,WHITE_INK,ALIGN_CENTER,b);
    static const char *const desc[]={"CLOUDY","CLEAR","RAIN","SNOW","HAIL","PARTLY CLOUDY","CLEAR","PARTLY CLOUDY"};
    label(a,0,211,256,FONT_MENU,a->ink,ALIGN_CENTER,icon<0?"":desc[icon]);
    char *t=temperature(put(b,"H "),*(short *)(w+230));
    temperature(put(t,"   L "),*(short *)(w+232));
    label(a,0,245,256,FONT_MENU,WHITE_INK,ALIGN_CENTER,b);
    box(a,12,270,232,1,a->dim);
    int col=0;
    for (int i=0;i<w[334] && i<12 && col<4;i++) {
        u8 *hour=w+336+12*i;
        if (WORD(hour,0)<=WORD(w,224)) continue;
        int x=40+58*col++;
        local_hm(b,w,WORD(hour,0));
        label(a,x-29,295,58,FONT_TINY,MUTED,ALIGN_CENTER,b);
        weather_art(a,x,330,hour[4],hour[8],1);
        temperature(b,*(short *)(hour+6));
        label(a,x-29,366,58,FONT_TITLE,WHITE_INK,ALIGN_CENTER,b);
    }
}
static u32 page_state(AppSkin *a,u8 *p) {
    switch (a->app) {
    case APP_MEDIA: return p[64]+256*p[676];
    case APP_FIND: return p[13];
    case APP_WEATHER: return p[108]+(lv_tick_get()/60000u)*256;
    case APP_TIMER: return p[576]+256*WORD(p,564);
    default: return STOP_DATA[8]+256*STOP_DATA[248]+65536*(WORD(STOP_DATA,0)>=3600000);
    }
}
static void skin_page(AppSkin *a,u8 *p) {
    static const char *const names[]={"MEDIA","FIND PHONE","WEATHER","TIMER","STOPWATCH"};
    lv_obj_t *r=a->root;
    a->building=1;
    a->changed=0;
    a->state=page_state(a,p);
    set_bg_color(r,PAPER); set_bg_opa(r,255);
    int found=0;
    for (u32 i=0;i<app_count(r);i++) {
        lv_obj_t *child=app_child(r,i);
        if (child==a->header && USER_DATA(child)==a) found=1;
    }
    if (found) lv_obj_del(a->header);
    fill8(a->cache,0,sizeof a->cache);
    fill8(a->value,0,sizeof a->value);
    a->time[0]=0; a->progress=a->level=~0u;
    if (a->app==APP_WEATHER) set_pad_all(r,0);
    if ((a->app==APP_MEDIA && p[656]) ||
        (a->app==APP_TIMER && !is_widget(r,2,ARC_CLASS) &&
         !(is_widget(r,1,OBJ_CLASS) && app_count(app_child(r,1))==13))) {
        /* Native volume, timer editor and other secondary pages own the full screen. */
        a->header=0; a->clock=0; a->building=0; return;
    }
    int picker=(a->app==APP_TIMER && !is_widget(r,2,ARC_CLASS)) ||
               (a->app==APP_STOPWATCH && !(is_widget(r,0,LABEL_CLASS) && is_widget(r,1,LABEL_CLASS)));
    a->header=mk_box(r,0,0,256,picker?42:402,0,PAPER);
    USER_DATA(a->header)=a;
    lv_obj_clear_flag(a->header,FL_SCROLLABLE);
    action(a,label(a,12,21,158,FONT_TITLE,a->ink,ALIGN_LEFT,names[a->app]),ORIGINAL);
    a->clock=label(a,174,21,70,FONT_INFO,WHITE_INK,ALIGN_RIGHT,"");
    box(a,12,41,233,1,a->ink);
    if (picker) {
        if (a->app==APP_TIMER) presets(a);
        else if (is_widget(r,2,OBJ_CLASS)) app_button(app_child(r,2),a);
    } else switch (a->app) {
    case APP_MEDIA: skin_media(a,p); break;
    case APP_FIND: skin_find(a,p); break;
    case APP_WEATHER: skin_weather(a,p); break;
    case APP_TIMER: skin_timer(a,p); break;
    case APP_STOPWATCH: skin_watch(a); break;
    }
    a->building=0;
}
static void app_refresh(lv_timer_t *timer) {
    AppSkin *a=timer_user_data(timer);
    u8 *p=model(a);
    if (!p || a->original) return;
    if (a->changed || page_state(a,p)!=a->state) skin_page(a,p);
    if (!a->clock) return;
    u32 now=lv_tick_get();
    if (!a->time[0] || now-a->refreshed>=500) {
        a->refreshed=now;
        i32 rt[12]; fill8(rt,0,sizeof rt);
        char b[6]; rtc_get_time(rt);
        u32 hh=rt[3];
        if (a->clock12) hh=hh%12 ? hh%12 : 12;
        put2(put(put2(b,hh),":"),rt[2]);
        TXT(a->clock,a->time,b);
        if (a->app==APP_MEDIA) media_values(a,p);
        if (a->app==APP_TIMER && a->value[0]) timer_values(a,p);
    }
    if (a->app==APP_STOPWATCH && a->value[0]) watch_values(a);
}
static void app_event(lv_event_t *e) {
    AppSkin *a=lv_event_get_user_data(e);
    if (lv_event_get_target(e)!=a->root) return;
    u32 code=lv_event_get_code(e);
    if (code==EV_DELETE) {
        lv_timer_del(a->timer);
        hg_close(&a->hg);
        font_drop(a->fonts,FONT_ART+1);
        app_free(a);
    } else if (!a->building && (code==CHILD_CREATED || code==CHILD_DELETED)) a->changed=1;
}
static u32 decorate_app(u32 screen, u8 app) {
    if (!screen || is_stock(BOOT_HOME_STOCK) || is_stock(BOOT_MENU_STOCK)) return screen;
    AppSkin *a=app_malloc(sizeof *a);
    if (!a) return screen;
    fill8(a,0,sizeof *a);
    a->root=(lv_obj_t *)screen;
    a->app=app;
    SaveFile f;
    face_cfg_load(&f);
    a->clock12=f.clock12;
    a->ink=FACE_INK[f.theme];
    a->dim=shade(a->ink,82); a->dark=shade(a->ink,28);
    if (!model(a)) { app_free(a); return screen; }
    a->changed=1;
    if (app==APP_MEDIA || app==APP_WEATHER) {
        hg_open(&a->hg);
        pf_init(&a->korean,&PF_LOG,5,1,0);
        a->korean.hg=&a->hg;
    }
    for (int i=FONT_MENU;i<=FONT_ART;i++) {
        if (i==FONT_TIMER && app!=APP_TIMER) continue;
        if (i==FONT_WATCH && app!=APP_STOPWATCH) continue;
        if (i==FONT_FRACTION && app<APP_WEATHER) continue;
        if (i==FONT_TEMP && app!=APP_WEATHER) continue;
        if (i==FONT_TRACK && app!=APP_MEDIA) continue;
        if (i==FONT_FIND && app!=APP_FIND) continue;
        if (i==FONT_TINY && app!=APP_MEDIA && app!=APP_WEATHER) continue;
        if (i==FONT_RITES) continue;
        if (i==FONT_ART && app==APP_STOPWATCH) continue;
        if (!font_load(&a->fonts[i],i)) goto fail;
        if (a->hg.ok && (i==FONT_TRACK || i==FONT_INFO || i==FONT_TITLE))
            a->fonts[i].f.fallback=&a->korean.f;
    }
    a->timer=lv_timer_create(app_refresh,app==APP_STOPWATCH?40:125,a);
    if (!a->timer) goto fail;
    lv_obj_add_event_cb(a->root,app_event,0,a);
    app_refresh(a->timer);
    return screen;
fail:
    hg_close(&a->hg);
    font_drop(a->fonts,FONT_ART+1); app_free(a); return screen;
}

#define APP_WINDOW(name,addr,kind) \
    __attribute__((section(".text.hook." #name))) u32 name(u32 a,u32 b,u32 c,u32 d) { \
        return decorate_app(((Fn4)((addr)|1u))(a,b,c,d),kind); \
    }
APP_WINDOW(media_create,0x2c1d9094,APP_MEDIA)
APP_WINDOW(find_create,0x2c1f1274,APP_FIND)
APP_WINDOW(weather_create,0x2c1712cc,APP_WEATHER)
APP_WINDOW(timer_create,0x2c177278,APP_TIMER)
APP_WINDOW(stopwatch_create,0x2c181d10,APP_STOPWATCH)
