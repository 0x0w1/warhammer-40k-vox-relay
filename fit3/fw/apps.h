/* SPDX-License-Identifier: GPL-3.0-or-later
 * R390XXU0AZA3 only. The window manager still owns the applications.
 * Read their live view models, and deliver taps to the original controls.
 * Only expose native pages for additional functions.
 */
#define app_child(o,i) F(0x2c27afb0, lv_obj_t *, (lv_obj_t *, i32))(o,i)
#define app_count(o) F(0x2c27aff0, u32, (lv_obj_t *))(o)
static void app_align(lv_obj_t *o,int x,int y) { F(0x2c277c80, void, (lv_obj_t *,u32,i32,i32))(o,1,x,y); }
#define send_tap(o,code) F(0x2c27d8fc,void,(lv_obj_t *,u32,void *))(o,code,0)
#define MODEL(addr) (*(u8 *volatile *)(addr))
#define WORD(p,n) (*(const u32 *)((p)+(n)))
#define NODE(p,n) (*(lv_obj_t **)((p)+(n)))
enum { APP_MEDIA, APP_FIND, APP_WEATHER, APP_TIMER, APP_STOPWATCH,
       APP_WORLD, APP_CALC, APP_CALENDAR, APP_CAMERA, APP_HEALTH, APP_SETTINGS, APP_ALARM };
static const char *const app_names[]={"MEDIA","FIND PHONE","WEATHER","TIMER","STOPWATCH",
        "WORLD CLOCK","CALCULATOR","CALENDAR","CAMERA","HEALTH","SETTINGS","ALARM"};
enum { OBJ_CLASS=0x2c32ae74, LABEL_CLASS=0x2c388a94, IMAGE_CLASS=0x2c388b94,
       BUTTON_CLASS=0x2c388b5c, ARC_CLASS=0x2c388d08 };
enum { CHILD_CREATED=35, CHILD_DELETED=36, SHORT_TAP=4 };
enum { PRIMARY=1, SECONDARY, PREVIOUS, NEXT, VOLUME, ORIGINAL, QUIETER, LOUDER, LAP_VIEW };
#define STOP_DATA ((const u8 *)0x20115258)
#define WEATHER_BYTES 580
typedef struct {
    lv_obj_t *root, *header, *clock, *value[8], *dial[61];
    lv_timer_t *timer;
    SmoothFont fonts[FONT_UTILITY+1];
    u16 ink, dim, dark;
    u8 app, changed, building, clock12, original, root_scroll, timer_skin, history;
    u8 cal_detail, cal_index, cal_count, remote, remote_hint, prime;
    int month, cal_month; u32 selected, cal_seen, cal_events;
    int *alive;                     /* app_tap's flag while a stock handler runs */
    u32 state, refreshed, progress, level;
    char time[6], cache[8][80];
    PixFont korean; HgReader hg;
} AppSkin;

static u16 shade(u16 c,u32 factor) {
    /* Keep the discarded low bits of red out of the blue channel. */
    return (((c>>11)*factor>>8)<<11) |
           (((((c>>5)&63u)*factor)>>8)<<5) |
           (((c&31u)*factor)>>8);
}
static u32 widget_class(lv_obj_t *o) { return o ? *(const u32 *)o : 0; }
/* Return the checked child itself. Never index a native window twice
 * when testing and then using a control. */
static lv_obj_t *checked_child(lv_obj_t *parent, u32 index, u32 type) {
    if (!parent || index >= app_count(parent)) return 0;
    lv_obj_t *child = app_child(parent,index);
    return widget_class(child)==type ? child : 0;
}
#define is_widget(parent,index,type) (checked_child(parent,index,type)!=0)
static void passive(lv_obj_t *o) {
    lv_obj_clear_flag(o, FL_CLICKABLE | FL_SCROLLABLE);
}
static u8 *model(AppSkin *a) {
    if (a->app>=APP_WORLD) return (u8 *)a->root;
    static const u32 ptrs[]={0x2011624c,0x201169a4,0x201150d8,0x20115134,0x20115358};
    u8 *p=MODEL(ptrs[a->app]);
    return p && NODE(p,0)==a->root ? p : 0;
}
/* Single AZA3 pointer on the GUI thread. Keep tracking even if a
   gesture rebuilds the original pressed widget before release. */
static struct { i32 press[2]; int dragged; } tap __attribute__((section(".view_state")));
static int stationary(lv_event_t *e,u32 wanted) {
    /* A horizontal swipe inside a vertically scrolling list can end in
       SHORT_CLICKED even after GESTURE. Track travel on the pressed key,
       including a swipe that returns to its starting point. */
    u32 code=lv_event_get_code(e);
    if (code==EV_PRESSED || code==2) {
        i32 xy[2];
        F(0x2c279310,void,(lv_indev_t *,i32 *))(lv_indev_get_act(),xy);
        if (code==EV_PRESSED) {
            tap.press[0]=xy[0]; tap.press[1]=xy[1]; tap.dragged=0;
        } else if ((u32)(xy[0]-tap.press[0]+12)>24 || (u32)(xy[1]-tap.press[1]+12)>24)
            tap.dragged=1;
        return 0;
    }
    if (code==EV_CLICKED || code==EV_PRESS_LOST) tap.dragged=0;
    return code==wanted && !tap.dragged;
}
#include "signal.h"
/* AZA3 copies 592 bytes at 0x2c141054. Title starts 24 bytes into
   that snapshot. Only route CAMERA to media for our foreground session. */
static int vox_title(const volatile u8 *s) {
    return s[0]=='V' && s[1]=='O' && s[2]=='X' && s[3]=='1' && s[4]==' ';
}
#define PLAYER_TITLE ((volatile u8 *)0x2010c638)
static int remote_ready(const u8 *p) {
    return p[676] && p[64]==3 && vox_title(p+88) && vox_title(PLAYER_TITLE);
}
static void native_page(AppSkin *a) {
    if(a->original) return;
    a->original=1;
    if(a->app==APP_STOPWATCH || (a->app==APP_TIMER && !a->timer_skin))
        system_theme((u32)a->root,EDIT);
    show(a->header,0);
    if(a->root_scroll) lv_obj_add_flag(a->root,FL_SCROLLABLE);
    lv_timer_pause(a->timer);
}
/* Native start lives after the lap list on reset, before it on first open. */
static lv_obj_t *watch_start(lv_obj_t *r) {
    if (STOP_DATA[8]) return 0;
    for (int i=2;i<=3;i++) {
        if (!is_widget(r,i,OBJ_CLASS)) continue;
        lv_obj_t *o=app_child(r,i);
        if (app_count(o)==1 && is_widget(o,0,LABEL_CLASS)) return o;
    }
    return 0;
}
static void utility_tap(AppSkin *,u32);
static void app_refresh(lv_timer_t *);
static void app_tap(lv_event_t *e) {
    AppSkin *a=lv_event_get_user_data(e);
    if (!stationary(e,SHORT_TAP)) return;
    u32 key=(u32)USER_DATA(lv_event_get_target(e));
    if (key==ORIGINAL) { native_page(a); return; }
    u8 *p=model(a);
    if (!p || a->changed) return;
    if(a->app==APP_STOPWATCH && key==LAP_VIEW) {
        a->history=!a->history;
        a->changed=1;
        return;
    }
    if (a->app>=APP_WORLD) { utility_tap(a,key); return; }
    lv_obj_t *target=0;
    u32 event=SHORT_TAP;
    switch (a->app) {
    case APP_MEDIA:
        if (p[656] || (a->remote && !remote_ready(p)) ||
            (!a->remote && vox_title(p+88))) return;
        if (key==QUIETER || key==LOUDER) {
            u32 volume=WORD(p,228),max=WORD(p,220);
            if (!p[676] || !max || volume>max || (key==QUIETER?!volume:volume==max)) return;
            /* Same absolute/relative volume commands as AZA3's 0x2c1d81f4. */
            int absolute=F(0x2c0e6f70,int,(void))();
            F(0x2c1410e4,void,(u32,u32))(absolute?1:key==LOUDER?2:3,
                absolute?(key==LOUDER?volume+1:volume-1):1);
            return;
        }
        /* VOLUME opens AZA3's slider panel. skin_page leaves the screen to it
           while it is open (p[656]) and restores the skin when it closes. */
        target=NODE(p,key==PREVIOUS?40:key==NEXT?36:key==VOLUME?44:28);
        break;
    case APP_FIND: target=NODE(p,4); event=EV_CLICKED; break;
    case APP_TIMER:
        if(key==10 && !*(volatile u32 *)0x201151dc) return;
        target=NODE(p,key==10?112:key==PRIMARY?136:132);
        /* Picker keys encode a live AZA3 list and child index. Never keep
           native pointers across list replacements. */
        if(key>=256) {
            lv_obj_t *list=app_child(a->root,(key>>8)-1);
            target=(key&255)?app_child(list,key&255):list;
        }
        event=EV_CLICKED; break;
    case APP_STOPWATCH:
        if (key==10) { target=watch_start(a->root); break; }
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
    /* A stock handler may synchronously delete the whole widget tree, and
       the window with it. If the window survives and its widgets changed
       (AZA3 rebuilds the stopwatch on reset), redraw the skin now: waiting
       for the next LVGL pass showed one frame of the stock page. */
    if (!target) return;
    int alive=1;
    a->alive=&alive;
    send_tap(target,event);
    if (!alive) return;
    a->alive=0;
    if (a->app==APP_TIMER) {
        /* Finish the swap before returning to LVGL, including the case
         * where AZA3 reused its tree and emitted no child notification. */
        a->changed=1;
        app_refresh(a->timer);
        F(0x2c2782a8,void,(lv_obj_t *))(a->root);
    } else if (a->changed) app_refresh(a->timer);
}
static void action(AppSkin *a,lv_obj_t *o,u32 key) {
    USER_DATA(o)=(void *)key;
    lv_obj_add_flag(o,FL_CLICKABLE);
    lv_obj_add_event_cb(o,app_tap,0,a);
}
#define box(a,x,y,w,h,c) app_box(a,PAIR(x,y),PAIR(w,h),c)
static lv_obj_t *app_box(AppSkin *a,u32 xy,u32 wh,u16 c) {
    lv_obj_t *o=packed_box(a->header,xy,wh,c);
    passive(o); return o;
}
/* Keep repeated label calls in four registers. Both coordinates are signed
 * so long scrolling lists and icons crossing the edge retain their positions. */
#define wide_label(a,x,y,w,id,c,align,text) packed_label(a,(u16)(x)|((u32)(y)<<16), \
    (u16)(c)|((u32)((w)-1)<<16)|((u32)(id)<<24)|((u32)(align)<<30),text)
static lv_obj_t *packed_label(AppSkin *a,u32 xy,u32 style,const char *text) {
    int x=(short)xy,y=(int)xy>>16,w=1+(u8)(style>>16),id=(style>>24)&63,align=style>>30;
    u16 color=style;
    VFont *f=&a->fonts[id].f;
    lv_obj_t *o=mk_text(a->header,x,y-f->line_height/2,w,f,color,align,text);
    if (id!=FONT_ART && id!=FONT_UTILITY) {
        lv_obj_set_size(o,w,f->line_height);
    }
    passive(o);
    return o;
}
/* One word for fixed labels: x:8, y:9, width-1:8, font:5, alignment:2.
 * Use the original signed layout for scrolling content and off-screen art. */
static lv_obj_t *fixed_label(AppSkin *a,u32 layout,u16 color,const char *text) {
    u32 style=color | ((layout>>1)&0x1fff0000u) | (layout&0xc0000000u);
    return packed_label(a,PAIR((u8)layout,(layout>>8)&511),style,text);
}
#define label(a,x,y,w,id,c,align,text) \
    (__builtin_constant_p(x) && __builtin_constant_p(y) && __builtin_constant_p(w) && \
     __builtin_constant_p(id) && (u32)(x)<256 && (u32)(y)<512 && (u32)(id)<32 ? \
     fixed_label(a,(u32)(x)|((u32)(y)<<8)|((u32)((w)-1)<<17)|((u32)(id)<<25)|((u32)(align)<<30),c,text) : \
     wide_label(a,x,y,w,id,c,align,text))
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
/* AZA3's image sizes and fonts differ on the watch. Leave its lists
 * intact behind an opaque, independently scrollable picker. */
static void picker_gesture(lv_event_t *e) {
    (void)e;
    if (lv_indev_get_gesture_dir(lv_indev_get_act())==2) {
        /* Leave the picker intact for the entire outgoing slide. AZA3 may
           still have a reset/editor substate and rebuild another picker. */
        tap.dragged=1;
        ui_gesture_consume();
        wm_open(3,-1,0,BACK_ANIM);
    }
}
static void presets(AppSkin *a) {
    lv_obj_clear_flag(a->header,1u<<15); /* GESTURE_BUBBLE */
    lv_obj_add_event_cb(a->header,picker_gesture,EV_GESTURE,0);
    /* page_state packs the two list sizes in low/high bytes. AZA3
       puts recents before presets when both lists are present. */
    int last=a->state>=256?2:1;
    lv_obj_t *header=a->header;
    a->header=box(a,0,44,256,358,PAPER);
    lv_obj_add_flag(a->header,FL_SCROLLABLE|FL_CLICKABLE);
    int y=0;
    for(int k=last;k;k--) {
        lv_obj_t *list=app_child(a->root,k);
        int n=app_count(list);
        label(a,8,y+14,114,FONT_INFO,a->ink,ALIGN_CENTER,k==last?"PRESETS":"RECENT");
        if(k==last) {
            action(a,box(a,130,0,114,28,a->dim),256);
            label(a,130,14,114,FONT_TITLE,WHITE_INK,ALIGN_CENTER,"SET TIME");
        }
        y+=30;
        for(int i=1;i<n;i++) {
            lv_obj_t *src=app_child(list,i);
            char b[16];
            const char *t=b;
            if(k==last) duration(b,(u32)USER_DATA(src));
            else t=F(0x2c28df00,const char *,(lv_obj_t *))(app_child(src,0));
            lv_obj_t *o=mk_box(a->header,i%2?8:130,y+54*((i-1)/2),114,48,6,a->dark);
            action(a,o,((k+1)<<8)|i);
            passive(mk_text(o,1,15,112,&a->fonts[FONT_TITLE].f,WHITE_INK,ALIGN_CENTER,t));
        }
        y+=54*(n/2);
    }
    a->header=header;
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
/* Retain the AZA3 rollers and start target. They own the duration, disabled
 * state, wheel gestures and timer service calls. */
static void wheel_changed(lv_event_t *e) {
    /* A partial roller redraw may expose the old preset list on the
       second display buffer. Invalidate both the wheel and its page. */
    F(0x2c2782a8,void,(lv_obj_t *))(lv_event_get_user_data(e));
}
static void timer_editor(AppSkin *a,lv_obj_t *r) {
    if(!is_widget(r,0,LABEL_CLASS) || !is_widget(r,9,OBJ_CLASS)) return;
    for(int i=1;i<=3;i++)
        if(!is_widget(r,i,0x2c388b1c) || !is_widget(r,i+3,LABEL_CLASS)) return;
    /* Only the styled title, rollers and units remain visible. On hardware
       the stock Start also has image resources absent in the emulator. */
    for(u32 i=7;i<app_count(r);i++) show(app_child(r,i),0);
    lv_obj_t *title=app_child(r,0);
    lv_label_set_text(title,"SET TIMER");
    set_text_font(title,&a->fonts[FONT_MENU].f);
    app_align(title,8,22); lv_obj_set_width(title,240); set_text_align(title,ALIGN_CENTER);
    for(int j=0;j<3;j++) {
        int x=26+71*j;
        lv_obj_t *wheel=app_child(r,j+1), *unit=app_child(r,j+4);
        lv_label_set_text(unit,j==0?"HRS":j==1?"MIN":"SEC");
        app_align(unit,x,98); lv_obj_set_width(unit,62); set_text_align(unit,ALIGN_CENTER);
        set_text_font(unit,&a->fonts[FONT_INFO].f); set_text_color(unit,a->ink);
        lv_obj_add_event_cb(wheel,wheel_changed,28,r);
        set_text_font(wheel,&a->fonts[FONT_TRACK].f);
        set_text_color(wheel,MUTED);
        F(0x2c27d6d8,void,(lv_obj_t *,int,u32))(wheel,32,0);
        F(0x2c27d69a,void,(lv_obj_t *,u16,u32))(wheel,WHITE_INK,0x40000);
        F(0x2c27d6c4,void,(lv_obj_t *,const void *,u32))(wheel,&a->fonts[FONT_FRACTION].f,0x40000);
        /* LV_PART_SELECTED belongs to the native roller, so the highlight
           follows the selection without creating another touch target. */
        F(0x2c27d53c,void,(lv_obj_t *,u16,u32))(wheel,0x10e5,0x40000);
        F(0x2c27d55c,void,(lv_obj_t *,u32,u32))(wheel,255,0x40000);
        F(0x2c27d6f6,void,(lv_obj_t *,i32,u32))(wheel,8,0x40000);
        app_align(wheel,x,119); lv_obj_set_size(wheel,62,156);
    }
    /* Keep the native button for service delivery only. The separate hit
       target prevents SHORT_CLICKED and CLICKED both reaching AZA3. */
    a->header=mk_box(r,0,0,256,402,0,PAPER);
    USER_DATA(a->header)=a;
    passive(a->header); set_bg_opa(a->header,0);
    lv_obj_t *start=box(a,15,333,226,48,a->ink);
    action(a,start,10); set_radius(start,8);
    passive(mk_text(start,0,15,226,&a->fonts[FONT_TITLE].f,PAPER,ALIGN_CENTER,"START"));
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
    /* AZA3 primes a 600 s countdown with 601 until its first tick. */
    if (!total) return;
    if (left>total) left=total;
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
static void watch_ready(AppSkin *a) {
    label(a,15,75,125,FONT_INFO,a->ink,ALIGN_LEFT,"READY");
    label(a,148,75,93,FONT_INFO,MUTED,ALIGN_RIGHT,"LAP 00");
    label(a,28,125,156,FONT_WATCH,WHITE_INK,ALIGN_LEFT,"00:00");
    label(a,176,134,57,FONT_FRACTION,a->ink,ALIGN_RIGHT,".00");
    for(int i=0;i<21;i++){
        int h=i%5?6:15;
        box(a,17+11*i,205-h,2,h,i?a->dim:a->ink);
    }
    lv_obj_t *start=box(a,12,334,232,49,a->ink);
    set_radius(start,6);
    action(a,start,10);
    label(a,12,358,232,FONT_MENU,PAPER,ALIGN_CENTER,"START");
}
static void lap_history(AppSkin *a) {
    const u8 *p=STOP_DATA;
    char b[20];
    for(int i=0;i<RAIL_COUNT;i++) {
        const RailPart *l=&rails[i];
        box(a,l->x,l->y,l->width,l->height,l->dim?a->dim:a->ink);
    }
    label(a,8,31,240,FONT_LAPHEAD,a->ink,ALIGN_CENTER,"LAP HISTORY");
    u32 count=p[248];
    u32 ms=WORD(p,8+4*count);
    lap_text(b,ms);
    label(a,6,103,244,FONT_LAPTIME,WHITE_INK,ALIGN_CENTER,b);
    lv_obj_t *top=a->header;
    a->header=box(a,15,144,226,160,PAPER);
    lv_obj_add_flag(a->header,FL_SCROLLABLE|FL_CLICKABLE);
    for(u32 k=0;k<count;k++) {
        u32 n=count-k;
        u32 split=WORD(p,8+4*n);
        if(n>1) split-=WORD(p,4+4*n);
        int y=27+k*53;
        box(a,0,y-27,226,1,a->dim);
        put2(put(b,"LAP "),n);
        label(a,1,y,69,FONT_LAPNUM,a->ink,ALIGN_LEFT,b);
        lap_text(b,split);
        label(a,70,y,154,split<3600000?FONT_LAPSPLIT:FONT_LAPNUM,WHITE_INK,ALIGN_RIGHT,b);
    }
    box(a,0,count*53-1,1,1,PAPER);
    a->header=top;
    lv_obj_t *back=box(a,15,333,226,48,0x10e5);
    set_radius(back,8); action(a,back,LAP_VIEW);
    label(a,15,357,226,FONT_LAPHEAD,WHITE_INK,ALIGN_CENTER,"BACK");
}
static void skin_watch(AppSkin *a) {
    const u8 *p=STOP_DATA;
    int paused=p[8]==2;
    u32 count=p[248];
    char b[24];
    label(a,15,75,125,FONT_INFO,a->ink,ALIGN_LEFT,paused?"PAUSED":"RUNNING");
    put2(put(b,"LAP "),count);
    lv_obj_t *counter=label(a,148,75,93,FONT_INFO,MUTED,ALIGN_RIGHT,b);
    int hours=WORD(p,0)>=3600000;
    a->value[0]=label(a,hours?11:28,125,hours?160:156,hours?FONT_FRACTION:FONT_WATCH,WHITE_INK,ALIGN_LEFT,"");
    a->value[1]=label(a,176,134,57,FONT_FRACTION,a->ink,ALIGN_RIGHT,"");
    if(count) action(a,counter,LAP_VIEW);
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
static void local_hm(AppSkin *a,char *b,const u8 *w,u32 stamp) {
    /* Use the stock weather timezone conversion, including half-hour offsets. */
    u32 sec=F(0x2c16e670,u32,(u32,const u8 *))(stamp,w+248), h=sec/3600%24;
    format_hm(b,h,sec/60%60,a->clock12);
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
            F(0x2c277c80,void,(lv_obj_t *,u32,i32,i32))(o,9,x-(small?116:128),y-(small?65:201));
            passive(o);
        }
        return -1;
    }
    id-=ART_BIG_CLOUD;
    art(a,x-(small?15:40),y-(small?15:40),(small?ART_MINI_CLOUD:ART_BIG_CLOUD)+id,a->ink);
    return id;
}
static void forecast_snap(lv_event_t *e) {
    lv_obj_t *rail=lv_event_get_target(e);
    int x=F(0x2c27b6a6,i32,(lv_obj_t *))(rail);
    int last=(int)lv_event_get_user_data(e);
    int target=x<0?0:x>last?last:((x+29)/58)*58;
    /* The corrective scroll can itself deliver SCROLL_END. */
    if(target!=x) F(0x2c27be34,void,(lv_obj_t *,i32,u32))(rail,target,0);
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
    local_hm(a,b,w,WORD(w,224));
    label(a,180,69,64,FONT_TINY,MUTED,ALIGN_RIGHT,b);
    int icon=weather_art(a,57,159,w[221],w[264],0);
    int temp=*(short *)(w+228);
    temperature(b,temp);
    label(a,113,148,141,FONT_TEMP,WHITE_INK,ALIGN_CENTER,b);
    static const char *const desc[]={"CLOUDY","CLEAR","RAIN","SNOW","HAIL","PARTLY CLOUDY","CLEAR","PARTLY CLOUDY"};
    label(a,0,211,256,FONT_MENU,a->ink,ALIGN_CENTER,icon<0?"":desc[icon]);
    char *t=temperature(put(b,"H "),*(short *)(w+230));
    temperature(put(t,"   L "),*(short *)(w+232));
    label(a,0,245,256,FONT_MENU,WHITE_INK,ALIGN_CENTER,b);
    box(a,12,270,232,1,a->dim);
    /* Only the forecast scrolls. Time and temperature span a full column. */
    lv_obj_t *page=a->header;
    a->header=box(a,11,271,232,131,PAPER);
    lv_obj_set_scrollbar_mode(a->header,0);
    F(0x2c27b610,void,(lv_obj_t *,u32))(a->header,3); /* horizontal */
    int col=0;
    for (int i=0;i<w[334] && i<12;i++) {
        u8 *hour=w+336+12*i;
        if (WORD(hour,0)<=WORD(w,224)) continue;
        int x=29+58*col++;
        local_hm(a,b,w,WORD(hour,0));
        label(a,x-29,24,58,FONT_TINY,MUTED,ALIGN_CENTER,b);
        weather_art(a,x,59,hour[4],hour[8],1);
        temperature(b,*(short *)(hour+6));
        label(a,x-29,95,58,FONT_TITLE,WHITE_INK,ALIGN_CENTER,b);
    }
    if(col>4) {
        lv_obj_add_flag(a->header,FL_SCROLLABLE|FL_CLICKABLE);
        lv_obj_clear_flag(a->header,1u<<6); /* Stop momentum before aligning a column. */
        lv_obj_add_event_cb(a->header,forecast_snap,10,(void *)((col-4)*58));
    }
    a->header=page;
}
#include "utilities.h"
static u32 page_state(AppSkin *a,u8 *p) {
    switch (a->app) {
    case APP_MEDIA: return p[64]+256*p[676]+65536*!!p[656]+131072*vox_title(p+88);
    case APP_FIND: return p[13];
    case APP_WEATHER: return p[108]+(lv_tick_get()/60000u)*256;
    case APP_HEALTH: return lv_tick_get()/5000;
    /* The header clock text ("HH:MM", from the RTC): city times turn with
       its minute, the calendar with its hour (the ones digit changes every
       hour, and skin_page clears only time[0]). */
    case APP_WORLD: return a->time[3]+256*a->time[4];
    case APP_CALENDAR: return a->time[1];
    case APP_CAMERA: return *(volatile u8 *)0x200fadc4 | (*(volatile u8 *)0x200fadc5<<8);
    case APP_ALARM: case APP_SETTINGS: case APP_CALC: return 0;
    case APP_TIMER:
        if(is_widget(a->root,1,OBJ_CLASS))
            return app_count(app_child(a->root,1)) + (is_widget(a->root,2,OBJ_CLASS)?256*app_count(app_child(a->root,2)):0);
        return p[576]+256*WORD(p,564);
    default: return STOP_DATA[8]+256*STOP_DATA[248]+65536*(WORD(STOP_DATA,0)>=3600000);
    }
}
__attribute__((noinline)) static void skin_page(AppSkin *a,u8 *p) {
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
    if (a->app==APP_WEATHER) clear_padding(r);
    /* AZA3 roots can scroll (further with the watch's own fonts than in the
       emulator), and a swipe or AZA3's own scrolling carried the timer skin
       and its preset grid up. Pin the root until the original view is shown. */
    if (*(u32 *)((u8 *)r+36)&FL_SCROLLABLE) {
        a->root_scroll=1;
        lv_obj_clear_flag(r,FL_SCROLLABLE);
    }
    lv_obj_scroll_to_y(r,0,0);
    /* Camera availability, permission prompts and the countdown own their
       own native screen. Only cover the ready shutter controls. */
    int timer_picker=a->app==APP_TIMER && !is_widget(r,2,ARC_CLASS);
    if ((a->app==APP_CAMERA && *(volatile u8*)0x200fadc4!=1) ||
        (a->app==APP_MEDIA && p[656]) ||
        (timer_picker && !is_widget(r,1,OBJ_CLASS))) {
        /* The timer editor keeps its pinned root: timer_editor placed it.
           Native volume, camera and other secondary pages own the screen. */
        if(a->app==APP_TIMER) {
            if(!a->timer_skin) system_theme((u32)r,EDIT);
            a->timer_skin=1;
            a->header=a->clock=0;
            timer_editor(a,r);
            a->building=0;
            return;
        } else if(a->root_scroll) lv_obj_add_flag(r,FL_SCROLLABLE);
    bare:
        a->header=a->clock=0; a->building=0; return;
    }
    int picker=timer_picker ||
               (a->app==APP_STOPWATCH && STOP_DATA[8]==0);
    /* Load dial art only after AZA3 has released the picker. */
    if (a->app==APP_TIMER && !picker && !font_load(&a->fonts[FONT_ART],FONT_ART)) goto bare;
    /* After a reset AZA3 may rebuild its start control a pass later. Keep the
       READY skin over it meanwhile instead of showing the stock page. */
    /* AZA3 Settings has 14 px of top padding. Preserve it for native mode. */
    a->header=mk_box(r,0,a->app==APP_SETTINGS?-14:0,256,402,0,PAPER);
    USER_DATA(a->header)=a;
    if(a->app==APP_STOPWATCH && a->history) {
        u32 count=STOP_DATA[248];
        if(!picker && count && count<=59) {
            int ready_fonts=1;
            for(int i=FONT_LAPHEAD;i<=FONT_LAPSPLIT;i++)
                if(!font_load(&a->fonts[i],i)) ready_fonts=0;
            if(ready_fonts) {
                a->clock=0;
                lap_history(a);
                a->building=0;
                return;
            }
        }
        a->history=0;
    }
    if (a->app==APP_MEDIA && vox_title(p+88) && font_load(&a->fonts[FONT_UTILITY],FONT_UTILITY))
        a->remote=1;
    int cal=a->app==APP_CALENDAR;
    const char *title=cal && a->cal_detail?"< CALENDAR":app_names[a->remote?APP_CAMERA:a->app];
    lv_obj_add_flag(a->header,FL_CLICKABLE);
    lv_obj_t *heading=label(a,12,21,158,FONT_TITLE,a->ink,ALIGN_LEFT,title);
    if (cal) action(a,heading,CAL_HOME);
    else if (a->app==APP_WEATHER) action(a,heading,ORIGINAL);
    a->clock=label(a,174,21,70,FONT_INFO,WHITE_INK,ALIGN_RIGHT,"");
    box(a,12,41,233,1,a->ink);
    if (a->remote) camera_page(a);
    else if (a->app>=APP_WORLD) {
        utility_page(a);
    } else if (picker) {
        if (a->app==APP_TIMER) presets(a);
        else watch_ready(a);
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
    /* LVGL direct mode alternates two display buffers. Prime both after
       a page swap, before later small invalidations can revive the old UI. */
    if (a->changed || page_state(a,p)!=a->state) {
        skin_page(a,p);
        a->prime=2;
    }
    if (a->prime) {
        F(0x2c2782a8,void,(lv_obj_t *))(a->root);
        a->prime--;
    }
    if (!a->clock) return;
    u32 now=lv_tick_get();
    if (!a->time[0] || now-a->refreshed>=500) {
        a->refreshed=now;
        char b[6]; current_hm(b,a->clock12);
        TXT(a->clock,a->time,b);
        if (a->remote) {
            char status[24];
            int n=0;
            if (remote_ready(p)) {
                while (n<22 && p[93+n]>=32 && p[93+n]<127) {
                    status[n]=p[93+n]; n++;
                }
            }
            status[n]=0;
            if (TXT(a->value[0],a->cache[0],n?status:"OPEN VOX CAM"))
                F(0x2c2782a8,void,(lv_obj_t *))(a->root);
        } else if (a->app==APP_MEDIA) media_values(a,p);
        if (a->app==APP_TIMER && a->value[0]) timer_values(a,p);
    }
    if (a->app==APP_CALENDAR) calendar_tick(a);
    if (a->app==APP_CALC) calc_update(a);
    if (a->app==APP_STOPWATCH && a->value[0]) watch_values(a);
}
static void app_event(lv_event_t *e) {
    AppSkin *a=lv_event_get_user_data(e);
    if (lv_event_get_target(e)!=a->root) return;
    u32 code=lv_event_get_code(e);
    if (code==EV_DELETE) {
        if (a->alive) *a->alive=0;
        lv_timer_del(a->timer);
        hg_close(&a->hg);
        font_drop(a->fonts,FONT_UTILITY+1);
        app_free(a);
    } else if (code==EV_GESTURE && !a->building && !a->original && !a->alive) {
        /* The native root processes a gesture before this callback. Finish
           its tree swap before the display timer can flush an unskinned page. */
        app_refresh(a->timer);
        F(0x2c2782a8,void,(lv_obj_t *))(a->root);
    } else if (!a->building && !a->original && (code==CHILD_CREATED || code==CHILD_DELETED)) {
        /* Coalesce stock child mutations. Rebuild outside the event handler
           on the next LVGL pass rather than waiting up to 125 ms. */
        a->changed=1;
        F(0x2c28a634,void,(lv_timer_t *))(a->timer); /* lv_timer_ready */
    }
}
u32 decorate_app(u32 screen, u32 app) {
    if (!screen || is_stock(BOOT_HOME_STOCK) || is_stock(BOOT_MENU_STOCK)) return screen;
    health_route.kind=0;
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
    if (app==APP_MEDIA || app==APP_WEATHER || app==APP_WORLD || app==APP_CALENDAR) {
        hg_open(&a->hg);
        pf_init(&a->korean,&a->hg.log,5,1,0);
        a->korean.hg=&a->hg;
    }
    /* Load in font id order, preserving the lazy timer dial and lap fonts. */
#define FONT_BIT(name) (1u << FONT_##name)
    _Static_assert(FONT_UTILITY < 32, "app font mask overflow");
    static const u32 extras[] = {
        [APP_MEDIA]     = FONT_BIT(TRACK) | FONT_BIT(TINY) | FONT_BIT(ART),
        [APP_FIND]      = FONT_BIT(FIND) | FONT_BIT(ART),
        [APP_WEATHER]   = FONT_BIT(FRACTION) | FONT_BIT(TEMP) | FONT_BIT(TINY) | FONT_BIT(ART),
        [APP_TIMER]     = FONT_BIT(TIMER) | FONT_BIT(FRACTION) | FONT_BIT(TRACK),
        [APP_STOPWATCH] = FONT_BIT(WATCH) | FONT_BIT(FRACTION),
        [APP_WORLD]     = FONT_BIT(LARGE) | FONT_BIT(UTILITY),
        [APP_CALC]      = FONT_BIT(LARGE) | FONT_BIT(KEY) | FONT_BIT(UTILITY),
        [APP_CALENDAR]  = FONT_BIT(TRACK),
        [APP_CAMERA]    = FONT_BIT(UTILITY),
        [APP_HEALTH]    = FONT_BIT(TINY) | FONT_BIT(LARGE) | FONT_BIT(TOTAL) | FONT_BIT(UTILITY),
        [APP_SETTINGS]  = FONT_BIT(UTILITY),
        [APP_ALARM]     = FONT_BIT(LARGE),
    };
    u32 fonts=extras[app] | FONT_BIT(MENU) | FONT_BIT(TITLE) | FONT_BIT(INFO);
    for (int i=FONT_MENU;i<=FONT_UTILITY;i++) {
        if (!(fonts & (1u<<i))) continue;
        if (!font_load(&a->fonts[i],i)) goto fail;
        if (a->hg.ok && (app>=APP_WORLD || i==FONT_TRACK || i==FONT_INFO || i==FONT_TITLE))
            a->fonts[i].f.fallback=&a->korean.f;
    }
#undef FONT_BIT
    a->timer=lv_timer_create(app_refresh,app==APP_STOPWATCH?40:125,a);
    if (!a->timer) goto fail;
    lv_obj_add_event_cb(a->root,app_event,0,a);
    app_refresh(a->timer);
    return screen;
fail:
    hg_close(&a->hg);
    font_drop(a->fonts,FONT_UTILITY+1); app_free(a); return screen;
}

/* Each aligned stub ends in its native Thumb function pointer. Preserve all four
 * arguments and eight-byte stack alignment, then share one tail per family. */
__attribute__((naked,used,section(".text.hook.decorate_app_tail")))
static void decorate_app_tail(void) {
    __asm__("ldr.w ip,[lr,#-1]\n blx ip\n mov r1,r4\n pop {r4,lr}\n b.w view_app");
}
#define APP_WINDOW(name,addr,kind) \
    __attribute__((naked,aligned(4),section(".text.hook." #name))) u32 name(u32 a,u32 b,u32 c,u32 d) { \
        __asm__("push {r4,lr}\n movs r4,%1\n bl decorate_app_tail\n .word %c0" \
            :: "i" ((addr | 0x20000001u)), "i" (kind)); \
    }
APP_WINDOW(media_create,0x2c1d9094,APP_MEDIA)
APP_WINDOW(find_create,0x2c1f1274,APP_FIND)
APP_WINDOW(weather_create,0x2c1712cc,APP_WEATHER)
APP_WINDOW(timer_create,0x2c177278,APP_TIMER)
APP_WINDOW(stopwatch_create,0x2c181d10,APP_STOPWATCH)
APP_WINDOW(world_create,0x2c1ecc64,APP_WORLD)
APP_WINDOW(calc_create,0x2c1617b8,APP_CALC)
APP_WINDOW(calendar_create,0x2c2074d0,APP_CALENDAR)
APP_WINDOW(camera_create,0x2c20465c,APP_CAMERA)
APP_WINDOW(health_create,0x2c1e6968,APP_HEALTH)
APP_WINDOW(settings_create,0x2c1b70ec,APP_SETTINGS)
APP_WINDOW(alarm_create,0x2c158878,APP_ALARM)
