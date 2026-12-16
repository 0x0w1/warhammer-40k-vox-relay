/* SPDX-License-Identifier: GPL-3.0-or-later
 * AZA3 system windows. Keep native controls, language, animations, input and
 * accessibility. Keep native child indices intact. */
enum { PANEL, CHARGE, WARNING, LINK, EDIT, ALERT, VITAL, WALK, SPORT, CALL, VOX, POWER, PIN, PULSE, STRESS, DETAIL, NOTICE, TIMER_ALERT, END_RING, ALARM_RING, INCOMING, STEP_DETAIL };
/* One GUI-thread handoff in the relocated RAM module. A detail opened
 * elsewhere must still use its own theme. Never store a window pointer. */
static struct { u32 kind, tick; } health_route __attribute__((section(".view_state")));
typedef struct { void *ctx; u32 rect[19]; i32 x,y; } Rail;
/* Hangul in stock text (names, messages, Korean times) uses the VOX glyph
 * file. The JetBrains Mono tables and AZA3's watch-face fonts are ASCII only. */
typedef struct { HgReader hg; PixFont pf; } Hangul;
/* The stock charge view owns its animation and timers. Use a passive layer
 * with its own lifetime. Never intercept input or write a native model. */
typedef struct {
    SmoothFont fonts[4];
    lv_obj_t *clock,*value,*root,*marker,*level,*link,*panel;
    u8 bright,connected;
    lv_timer_t *timer;
    char time[6],text[6];
    u8 twelve,index;
    int anchor, dragged;
    u16 accent;
    Hangul *ko;
    u8 stages[22]; /* sleep timeline, zero means no sample */
} StatusView;
static void status_delete(lv_event_t *e) {
    StatusView *s=lv_event_get_user_data(e);
    if(s->timer) lv_timer_del(s->timer);
    font_drop(s->fonts,4);
    if(s->ko) { hg_close(&s->ko->hg); app_free(s->ko); }
    app_free(s);
}
/* Give f a Hangul fallback of q/4 x 12 dots when t has non-ASCII text. One
 * scale per window: the first call opens the file. */
static void hangul(StatusView *s,SmoothFont *f,u32 q,const char *t) {
    while(*t && (u8)*t<128) t++;
    if(!*t) return;
    if(!s->ko) {
        Hangul *k=app_malloc(sizeof *k);
        if(!k) return;
        hg_open(&k->hg);
        pf_init(&k->pf,&k->hg.log,q,1,0);
        k->pf.hg=&k->hg;
        s->ko=k;
    }
    if(s->ko->hg.ok) f->f.fallback=&s->ko->pf.f;
}
static void one_line(char *,const char *,int,int);
static lv_obj_t *status_text(lv_obj_t *parent,SmoothFont *f,int y,u16 color,const char *msg) {
    lv_obj_t *o=mk_text(parent,8,y-f->f.line_height/2,240,&f->f,color,ALIGN_CENTER,msg);
    passive(o);
    return o;
}
static void panel_level(StatusView *s,u32 n) {
    s->bright=n;
    u32 width=(n-30)*147/225;
    lv_obj_set_width(s->level,width);
    app_align(s->marker,49+width,20);
}
static void status_refresh(lv_timer_t *t) {
    StatusView *s=timer_user_data(t);
    char b[6]; current_hm(b,s->twelve);
    TXT(s->clock,s->time,b);
    if(s->link) {
        u32 n=F(0x2c0e4570,u32,(void))();
        n=n<30?30:n>255?255:n;
        int state=F(0x2c0e6ef4,int,(void))()?1:2;
        if(n!=s->bright || state!=s->connected) {
            s->connected=state;
            panel_level(s,n);
            lv_label_set_text(s->link,state==1?"LINKED":"OFFLINE");
            F(0x2c2782a8,void,(lv_obj_t *))(s->panel);
        }
    }
    const char *str="--";
    if(is_widget(s->root,s->index,LABEL_CLASS)) {
        const char *v=F(0x2c28df00,const char *,(lv_obj_t *))(app_child(s->root,s->index));
        const char *p=v;
        u32 pct=0;
        if(p) {
            while(*p>='0' && *p<='9' && p-v<3) pct=pct*10+*p++-'0';
            if(p!=v && *p=='%' && !p[1] && pct<=100) str=v;
        }
    }
    if(s->text[0]!=str[0] || s->text[1]!=str[1] || s->text[2]!=str[2] ||
       (str[2] && s->text[3]!=str[3])) {
        TXT(s->value,s->text,str);
        F(0x2c2782a8,void,(lv_obj_t *))(s->root);
    }
}
static void status_mask(lv_obj_t *,SmoothFont *,int,int,int,u16);
static void shortcut(lv_event_t *e) {
    u32 id=(u32)lv_event_get_user_data(e);
    /* Date/snooze and workout end only exist on the native detail.
       Require a deliberate hold on those headings. */
    if(!stationary(e,id>255 && (u32)lv_event_get_target(e)!=id?EV_LONG_PRESSED:SHORT_TAP)) return;
    if(id>255) show((lv_obj_t *)id,0);
    else wm_open(2,id,id==58,0);
}
static void quick_key(lv_obj_t *o,u32 id) {
    lv_obj_add_flag(o,FL_CLICKABLE);
    lv_obj_add_event_cb(o,shortcut,0,(void *)id);
}
/* Use Display's ten brightness levels and native auto-brightness handling
 * (AZA3 0x2c1bb510). Sync the final level once, as in 0x2c1bb41c. */
static void panel_slide(lv_event_t *e) {
    StatusView *s=lv_event_get_user_data(e);
    u32 code=lv_event_get_code(e);
    if(code==EV_RELEASED || code==EV_PRESS_LOST) {
        if(s->dragged) F(0x2c1b2240,void,(u32))(s->dragged);
        s->dragged=0;
        return;
    }
    if(code!=EV_PRESSED && code!=2) return;
    i32 xy[2];
    F(0x2c279310,void,(lv_indev_t *,i32 *))(lv_indev_get_act(),xy);
    int x=xy[0]-72; /* track runs from screen x=72 to 219 */
    if(code==EV_PRESSED) s->anchor=x;
    if(s->anchor < -16) return; /* sun icon is not the minimum */
    int step=x<=0?0:x>=147?9:(x*9+73)/147;
    u32 n=30+25*step;
    if(n==s->bright) return;
    n=F(0x2c1b21d0,u32,(u32))(n);
    s->dragged=step+1;
    panel_level(s,n);
    F(0x2c2782a8,void,(lv_obj_t *))(s->panel);
}
static void quick_page(StatusView *s,lv_obj_t *p,u16 ink) {
    static const u8 ids[]={54,137,56,55,58,144};
    SmoothFont *f=s->fonts;
    u16 tile=shade(ink,42);
    lv_obj_add_flag(p,FL_CLICKABLE);
    status_text(p,f+1,31,ink,"QUICK PANEL");
    s->clock=mk_text(p,17,70,130,&f[2].f,WHITE_INK,ALIGN_LEFT,"");
    s->value=mk_text(p,147,72,92,&f[1].f,WHITE_INK,ALIGN_RIGHT,"");
    for(int i=0;i<6;i++) {
        lv_obj_t *key=mk_box(p,15+i%3*79,114+i/3*81,68,68,11,tile);
        status_mask(key,f,ART_Q0+i,14,14,i==2?WHITE_INK:ink);
        quick_key(key,ids[i]);
    }
    lv_obj_t *bar=mk_box(p,16,289,224,54,9,tile);
    lv_obj_add_flag(bar,FL_CLICKABLE|FL_PRESS_LOCK);
    lv_obj_clear_flag(bar,1u<<15);
    lv_obj_add_event_cb(bar,panel_slide,0,s);
    status_mask(bar,f,ART_Q4,7,7,ink);
    passive(mk_box(bar,56,24,147,6,3,shade(ink,100)));
    s->level=mk_box(bar,56,24,1,6,3,ink);
    s->marker=mk_box(bar,49,20,15,15,8,WHITE_INK);
    passive(s->level); passive(s->marker);
    status_mask(p,f,ART_Q6,71,349,ink);
    s->link=mk_text(p,113,360,130,&f[1].f,MUTED,ALIGN_LEFT,"");
}
static StatusView *status_new(lv_obj_t *root,u32 ids,u16 ink) {
    StatusView *s=app_malloc(sizeof *s);
    if(!s) return 0;
    fill8(s,0,sizeof *s);
    for(int i=0;ids;i++,ids>>=8) if(!font_load(s->fonts+i,ids&255)) {
        font_drop(s->fonts,4);app_free(s);return 0;
    }
    s->root=root;
    s->accent=ink;
    return s;
}
static StatusView *sheet(lv_obj_t *root,u32 ids,u16 ink) {
    StatusView *s=status_new(root,ids,ink);
    if(!s) return 0;
    s->panel=mk_root(root);
    lv_obj_add_event_cb(s->panel,status_delete,EV_DELETE,s);
    return s;
}
#define FONTS(a,b,c,d) ((a)|((b)<<8)|((c)<<16)|((u32)(d)<<24))
static int status_page(lv_obj_t *root,u32 kind,u16 ink,int twelve) {
    int warn=kind==WARNING,quick=kind==PANEL;
    int idx=quick?0:warn?1:2;
    lv_obj_t *source=quick?app_child(root,0):root;
    if(!source || !is_widget(source,idx,LABEL_CLASS)) return 0;
    int first=quick?FONT_QUICK:FONT_PERCENT;
    StatusView *s=status_new(source,FONTS(first,first+1,first+2,0),ink);
    if(!s) return 0;
    s->twelve=twelve; s->index=idx;
    s->timer=lv_timer_create(status_refresh,500,s);
    if(!s->timer) goto fail;
    lv_obj_t *o=mk_root(root);
    passive(o);
    lv_obj_add_event_cb(o,status_delete,EV_DELETE,s);
    if(quick) { s->panel=o; quick_page(s,o,ink); status_refresh(s->timer); return 1; }
    status_text(o,s->fonts+1,31,ink,warn?"LOW BATTERY":"CHARGING");
    s->clock=status_text(o,s->fonts+2,89,MUTED,"");
    s->value=status_text(o,s->fonts,282,WHITE_INK,"");
    status_text(o,s->fonts+1,347,ink,warn?"Connect charger":"Charging");
    passive(mk_box(o,106,129,44,6,2,ink));
    passive(mk_box(o,76,137,104,102,8,ink));
    passive(mk_box(o,80,141,96,94,6,PAPER));
    /* The native label stays bound to the service. Hide its duplicate so
       text changes below the opaque view cannot invalidate a narrow strip. */
    show(app_child(root,s->index),0);
    status_refresh(s->timer);
    return 1;
fail:
    font_drop(s->fonts,4); app_free(s); return 0;
}
static void status_mask(lv_obj_t *p,SmoothFont *f,int glyph,int x,int y,u16 c) {
    const SmoothGlyph *m=f->glyphs+glyph-33;
    char str[2]={(char)glyph,0};
    lv_obj_t *o=mk_text(p,x,y,m->width,&f->f,c,ALIGN_LEFT,str);
    lv_obj_set_size(o,m->width,m->height);
    passive(o);
}
/* Reposition the real controls. The firmware retains the input handlers,
 * PIN order, validation, and access to the scrolling measurement history. */
static void vital_refresh(lv_timer_t *t) {
    StatusView *s=timer_user_data(t);
    char b[6];
    const char *str="--";
    u32 score=0;
    if(s->index==1) {
        if(!is_widget(s->root,1,LABEL_CLASS)) return;
        const char *v=F(0x2c28df00,const char *,(lv_obj_t *))(app_child(s->root,1));
        int n=0;
        if(v) {
            while(n<3 && v[n]>='0' && v[n]<='9') ++n;
            if(n && !v[n]) str=v;
        }
    } else {
        score=LAST_STRESS->score;
        if(LAST_STRESS->timestamp && score<=100) {
            putn(b,score,1);
            str=b;
        }

    }
    int n=0;
    while(str[n] && str[n]==s->text[n]) ++n;
    if(s->text[n]!=str[n]) {
        if(s->marker) {
            show(s->clock,str==b); show(s->marker,str==b);
            if(str==b) {
                const u8 *pt=tick_xy[6+(score*47+50)/100];
                app_align(s->marker,pt[0]+3,pt[1]+23);
            }
        }
        TXT(s->value,s->text,str);
        F(0x2c2782a8,void,(lv_obj_t *))(s->root);
    }
}
static void breathe_page(lv_event_t *e) {
    F(0x2c27be64,void,(void *,int,int))(lv_event_get_user_data(e),397,0);
}
static void native_layout(lv_obj_t *root,u32 kind,u16 ink) {
    lv_obj_t *p=root;
    if(kind==POWER) {
        if(app_count(p)!=4) return;
        for(int i=0;i<4;i++)
            if(!is_widget(p,i,i&1?LABEL_CLASS:IMAGE_CLASS)) return;
    } else if(kind==STRESS) {
        for(int i=0;i<3;i++) p=checked_child(p,0,OBJ_CLASS);
        if(!checked_child(checked_child(p,1,OBJ_CLASS),3,LABEL_CLASS) ||
           !is_widget(p,2,LABEL_CLASS) ||
           !checked_child(checked_child(p,3,OBJ_CLASS),0,LABEL_CLASS)) return;
    } else if(kind==PIN) {
        if(!is_widget(p,1,LABEL_CLASS)) return;
        for(int j=3;j<13;j++)
            if(!checked_child(checked_child(p,j,OBJ_CLASS),0,LABEL_CLASS)) return;
    } else if(kind==LINK) {
        if(!is_widget(p,1,OBJ_CLASS) || !checked_child(checked_child(p,2,BUTTON_CLASS),0,LABEL_CLASS)) return;
    } else {
        p=checked_child(p,0,OBJ_CLASS);
        if(!is_widget(p,0,IMAGE_CLASS) || !is_widget(p,1,LABEL_CLASS) ||
           !is_widget(p,2,LABEL_CLASS) || !checked_child(checked_child(p,3,OBJ_CLASS),0,LABEL_CLASS)) return;
    }
    StatusView *s=status_new(p,FONTS(FONT_STATUS,kind==PIN?FONT_PIN:FONT_SIGNAL,0,0),ink);
    if(!s) return;
    lv_obj_add_event_cb(p,status_delete,EV_DELETE,s);
    SmoothFont *f=s->fonts;
    if(kind==POWER) {
        clear_padding(p);
        status_text(p,f,31,ink,"POWER");
        for(int j=0;j<2;j++) {
            int y=132+154*j;
            lv_obj_t *src=app_child(p,2*j), *caption=app_child(p,2*j+1);
            u16 color=j?0xfbae:WHITE_INK;
            app_align(src,85,y-43);
            lv_obj_set_size(src,86,86);
            app_align(caption,8,y+54); lv_obj_set_width(caption,240);
            if(SYS_LANG!=LANG_KO) set_text_font(caption,&f->f);
            set_text_color(caption,color); set_text_align(caption,ALIGN_CENTER);
            passive(mk_box(p,85,y-43,86,86,43,0x10e5));
            status_mask(p,f+1,j?ART_HELP:ART_OFF,108,y-20,color);
        }
        return;
    }
    if(kind==PIN) {
        lv_obj_t *heading=app_child(p,1);
        const char *msg=F(0x2c28df00,const char *,(lv_obj_t *))(heading);
        int k=0;
        if(msg) while(msg[k] && msg[k]=="Enter PIN"[k]) k++;
        if(msg && !msg[k] && k==9) {
            lv_label_set_text(heading,"ENTER PIN");
            set_text_font(heading,&f->f);
        }
        set_text_color(heading,ink);
        for(int j=0;j<10;j++) {
            lv_obj_t *b=app_child(p,j+3);
            lv_obj_set_size(b,74,70);
            app_align(b,9+82*(j==9?1:j%3),73+80*(j/3));
            set_text_font(app_child(b,0),&f[1].f);
        }
        return;
    }
    int link=kind==LINK;
    if(!font_load(f+2,link?FONT_PIN:kind==STRESS?FONT_SCORE:FONT_BPM)) return;
    if(!link) {
        s->timer=lv_timer_create(vital_refresh,kind==STRESS?500:60,s);
        if(!s->timer) return;
    }
    if(kind==STRESS) {
        lv_obj_t *group=app_child(p,1), *desc=app_child(group,3);
        for(int j=0;j<3;j++) show(app_child(group,j),0);
        show(app_child(p,0),0);
        show(app_child(p,2),0);
        app_align(group,0,206); lv_obj_set_size(group,256,32);
        app_align(desc,8,5); lv_obj_set_width(desc,240);
        set_text_align(desc,ALIGN_CENTER); set_text_color(desc,MUTED);
        if(SYS_LANG!=LANG_KO) set_text_font(desc,&f->f);
        s->root=p; s->clock=desc;
        status_text(p,f,31,ink,"STRESS");
        static const u16 zones[]={0x6ed9,0xfe2b,0xfbae};
        for(int j=0;j<4;j++) status_mask(p,f+1,ART_ZONE0+j,27,92,j?zones[j-1]:ink);
        s->marker=mk_box(p,0,0,11,11,6,WHITE_INK); passive(s->marker);
        lv_obj_t *next=checked_child(app_child(root,0),1,OBJ_CLASS);
        lv_obj_t *title=checked_child(checked_child(next,0,OBJ_CLASS),0,LABEL_CLASS);
        if(title) app_align(title,5,22);
        s->value=status_text(p,f+2,180,WHITE_INK,"--");
        lv_obj_t *breath=mk_box(p,15,331,226,48,8,0x10e5);
        lv_obj_add_flag(breath,FL_CLICKABLE);
        lv_obj_add_event_cb(breath,breathe_page,SHORT_TAP,root);
        passive(mk_text(breath,0,23-f->f.line_height/2,226,&f->f,WHITE_INK,ALIGN_CENTER,"BREATHE"));
        vital_refresh(s->timer);
    } else {
        show(app_child(p,0),0);
        status_text(p,f,link?31:17,ink,link?"BLUETOOTH":"HEART RATE");
        u16 dim=shade(ink,90);
        if(link) {
            show(app_child(p,1),0);
            status_mask(p,f+1,ART_LINK,48,75,ink);
            status_mask(p,f+1,ART_LINKRING,48,75,dim);
            status_mask(p,f+1,ART_CUT,48,75,0xfbae);
            status_text(p,f+2,267,WHITE_INK,"Disconnected");
            status_text(p,f,295,MUTED,"from phone");
        } else {
            status_mask(p,f+1,ART_PULSE,38,62,ink);
            status_mask(p,f+1,ART_MINOR,38,62,dim);
            status_mask(p,f+1,ART_TRACE,38,233,ink);
            lv_obj_t *n=app_child(p,1), *unit=app_child(p,2);
            s->root=p; s->index=1;
            s->value=status_text(p,f+2,145,WHITE_INK,"--");
            show(n,0);
            vital_refresh(s->timer);
            set_text_font(unit,&f->f);
            set_text_color(unit,MUTED);

            app_align(unit,8,190-f->f.line_height/2);
            lv_obj_set_width(unit,240);
            set_text_align(unit,ALIGN_CENTER);
        }
    }
    lv_obj_t *b=app_child(p,link?2:3), *label=app_child(b,0);
    lv_obj_set_size(b,226,48);
    app_align(b,15,link?334:kind==STRESS?273:320);
    set_bg_color(b,ink); set_bg_opa(b,255); set_radius(b,8);
    set_text_color(label,PAPER);
    if(SYS_LANG!=LANG_KO) {
        set_text_font(label,&f->f);
        lv_label_set_text(label,link?"OK":"MEASURE");
        app_align(label,0,23-f->f.line_height/2);
        lv_obj_set_width(label,226); set_text_align(label,ALIGN_CENTER);
    }
}
static void stroke(Rail *r,int x,int y,int w,int h,u16 color) {
    x+=r->x; y+=r->y;
    i32 area[]={x,y,x+w-1,y+h-1};
    r->rect[1]=(r->rect[1]&65535u)|((u32)color<<16);
    F(0x2c27fc5c,void,(void *,void *,i32 *))(r->ctx,r->rect,area);
}
/* Shared frame geometry. Lap history uses ordinary objects; native screens
 * draw into the current clip to avoid adding children to stock controls. */
typedef struct { u16 y; u8 x, width, height, dim; } RailPart;
static const RailPart rails[] = {
    {5,17,22,2,0}, {395,17,22,2,0}, {53,3,2,22,0}, {78,3,2,13,1}, {325,3,2,24,1},
    {5,217,22,2,0}, {395,217,22,2,0}, {53,251,2,22,0}, {78,251,2,13,1}, {325,251,2,24,1},
    {54,15,226,1,1}, {53,15,28,2,0}, {53,213,28,2,0},
};
enum { RAIL_COUNT=sizeof rails/sizeof *rails, SIDE_COUNT=RAIL_COUNT-3 };
static int begin_rail(Rail *r,lv_event_t *e) {
    lv_obj_t *o=lv_event_get_target(e);
    if(o!=F(0x2c27d984,lv_obj_t *,(lv_event_t *))(e)) return 0;
    const i32 *bounds=(const i32 *)((u8 *)o+20);
    if(bounds[2]-bounds[0]!=255 || bounds[3]-bounds[1]!=401) return 0;
    r->ctx=F(0x2c27db4c,void *,(lv_event_t *))(e);
    if(!r->ctx) return 0;
    r->x=bounds[0]; r->y=bounds[1];
    F(0x2c27fc10,void,(void *))(r->rect);
    return 1;
}
static void draw_stages(lv_event_t *e) {
    Rail r;
    if(!begin_rail(&r,e)) return;
    StatusView *s=lv_event_get_user_data(e);
    u16 colors[]={WHITE_INK,0x66d8,s->accent,0x6318};
    r.rect[0]=2; /* AZA3 rectangle corner radius */
    for(int i=0;i<22;i++) if(s->stages[i]) {
        int v=s->stages[i]-1;
        stroke(&r,19+10*i,249+22*v,9,20,colors[v]);
    }
}
static void signal_draw(lv_event_t *e) {
    Rail r;
    if(!begin_rail(&r,e)) return;
    lv_obj_t *o=lv_event_get_target(e);
    u32 data=(u32)lv_event_get_user_data(e), kind=data>>24;
    /* Timer reuses its root. The editor rails must leave with the wheels,
       or DRAW_POST crosses the picker captions after cancel. */
    if(o==REC_SCREEN(0x1d) && !is_widget(o,0,LABEL_CLASS)) return;
    u16 ink=data, dim=kind==WARNING?0x21ca:shade(ink,100);
    /* Keep the centre and all touch controls clear, even for PIN and calls. */
    int divider=kind==WALK || kind==VITAL || kind==PANEL || kind>=END_RING ||
        kind==CHARGE || kind==WARNING || kind==PIN || kind==LINK || kind==POWER ||
        kind==STRESS || kind==PULSE || kind==NOTICE || kind==EDIT;
    for(int i=0;i<(divider?RAIL_COUNT:SIDE_COUNT);i++) {
        const RailPart *l=&rails[i];
        stroke(&r,l->x,l->y,l->width,l->height,l->dim?dim:ink);
    }
    stroke(&r,12,9,3,6,dim);
    stroke(&r,241,9,3,6,dim);
    if(kind==CHARGE || kind==WARNING) {
        /* Sample the on-screen stock label. Never poll flash in a draw pass. */
        unsigned index=kind==CHARGE?2:1, pct=0;
        if (!is_widget(o,index,LABEL_CLASS)) return;
        const char *v=F(0x2c28df00,const char *,(lv_obj_t *))(app_child(o,index));
        if (!v || *v<'0' || *v>'9') return;
        while (*v>='0' && *v<='9' && pct<=100) pct=pct*10+*v++-'0';
        if (*v!='%') return;
        if(pct>100) return;
        for(int j=0;j<7;j++)
            stroke(&r,87,218-j*12,82,8,pct*7>100u*j?ink:dim);
        for(int j=0;j<10;j++) {
            u16 c=j*10<(int)pct?ink:dim;
            stroke(&r,4,288-19*j,4,14,c);
            stroke(&r,248,288-19*j,4,14,c);
        }
        stroke(&r,49,395,158,3,dim);
        if(pct) stroke(&r,49,395,(158*pct+99)/100,3,ink);
    } else if(kind==PANEL) {
        int linked=F(0x2c0e6ef4,int,(void))();
        for(int j=0;j<4;j++) stroke(&r,114+8*j,398-j,5,1+j,linked?ink:dim);
        if(!linked) stroke(&r,114,396,29,2,0xfbae);
    } else if(divider) return;
    else if(kind==SPORT || kind==CALL || kind==VOX) {
        static const u8 wave[]={2,3,5,2,6,3,1};
        for(int j=0;j<7;j++) stroke(&r,108+j*6,399-wave[j],4,wave[j],ink);
    } else {
        for(int j=0;j<5;j++) stroke(&r,106+j*9,395,7,3,j==2?ink:dim);
    }
}
#define SIGNAL_PROP(o,n) F(0x2c27a5ec,u32,(lv_obj_t *,u32,u32))(o,0,n)
static void signal_items(lv_obj_t *p, int depth, int *left, u16 ink) {
    if(!depth) return;
    u32 count=app_count(p);
    for(u32 i=0;i<count && *left>0;i++) {
        (*left)--;
        lv_obj_t *o=app_child(p,i);
        if(!o) continue;
        u32 type=widget_class(o);
        if(type==LABEL_CLASS) {
            /* Keep warning and state colours, including disabled labels. */
            u16 c=SIGNAL_PROP(o,85);
            if(c==0x3c9f || c==0x74ff || c==0x5c9f || c==0x9dff || c==0x6d9f) set_text_color(o,ink);
        } else if ((type==OBJ_CLASS || type==BUTTON_CLASS)) {
            u16 c=SIGNAL_PROP(o,32);
            if(c==0x2124 || c==0x2104 || c==0x18e3 || c==0x2945 || c==0x3186) {
                set_bg_color(o,shade(ink,49));
                set_bg_opa(o,255);
                set_radius(o,8);
            } else if(c==0x10e5) {
                set_bg_color(o,shade(ink,64));
                set_radius(o,8);
            } else if(c==0x4a49) set_bg_color(o,shade(ink,105));
            else if(c==0x041f) set_bg_color(o,shade(ink,148));
            else if(c==0) set_bg_color(o,PAPER);
        }
        if(type!=LABEL_CLASS) signal_items(o,depth-1,left,ink);
    }
}
/* Single text notices only. Leave grouped conversations, actions and other
 * record types to AZA3. The full-size clickable parent owns the OPEN event. */
static void inbox_text(lv_obj_t *p,SmoothFont *f,int x,int y,int w,int h,u16 c,const char *msg) {
    char line[80];
    /* Names stay on one line instead of showing half of a second one. */
    if(h<=30) { one_line(line,msg,w,12); msg=line; }
    lv_obj_t *o=mk_text(p,x,y,w,&f->f,c,ALIGN_LEFT,msg);
    lv_obj_set_size(o,w,h);
    passive(o);
}
static void inbox_page(lv_obj_t *root,int popup,u16 ink,int twelve) {
    u32 group=*(volatile u32 *)(popup?0x20116228:0x201160b8),count=0;
    if(!group) return;
    u8 *rec=app_malloc(NOTICE_REC_SIZE);
    if(!rec) return;
    if(!fetch_notice(rec,group,0,&count) || count!=1 || rec[0]!=35 ||
       WORD(rec,NOTICE_GROUP_ID)!=group || !rec[NOTICE_TEXT]) goto done;
    rec[NOTICE_APP_NAME-1]=rec[NOTICE_TEXT-1]=rec[NOTICE_ICON-1]=0;
    char *body=(char *)rec+NOTICE_TEXT;
    lv_obj_t *parent=checked_child(root,!popup,OBJ_CLASS);
    if(!parent) goto done;
    if(!popup) {
        for(int j=0;j<2;j++) parent=checked_child(parent,0,OBJ_CLASS);
        lv_obj_t *label=checked_child(parent,0,LABEL_CLASS);
        if(label) lv_label_set_text(label,body);
        goto done;
    }
    if(!is_widget(parent,0,OBJ_CLASS) || !rec[NOTICE_APP_NAME]) goto done;
    StatusView *s=sheet(parent,FONTS(FONT_STATUS,FONT_BODY,0,0),ink);
    if(!s) goto done;
    SmoothFont *f=s->fonts;
    lv_obj_t *p=s->panel;
    passive(p);
    status_text(p,f,31,ink,"NOTIFICATION");
    char *app=(char *)rec+NOTICE_APP_NAME, initial[8];
    for(int i=0;i<3;i++) hangul(s,f+(i>0),5,(char *)rec+(i?i>1?NOTICE_TEXT:NOTICE_TITLE:NOTICE_APP_NAME));
    one_line(initial,app,16,16);
    lv_obj_t *tile=mk_box(p,16,85,43,43,10,0xfeac);
    passive(tile);
    passive(mk_text(tile,0,9,43,&f[1].f,PAPER,ALIGN_CENTER,initial));
    inbox_text(p,f,74,86,172,24,WHITE_INK,app);
    current_hm(s->time,twelve);
    inbox_text(p,f,74,111,150,23,MUTED,s->time);
    passive(mk_box(p,16,150,224,1,0,shade(ink,100)));
    inbox_text(p,f+1,17,174,222,30,ink,(char *)rec+NOTICE_TITLE);
    inbox_text(p,f+1,17,217,182,108,WHITE_INK,body);
    passive(mk_box(p,15,334,226,48,8,shade(ink,49)));
    status_text(p,f,358,WHITE_INK,"OPEN");
done:
    app_free(rec);
}
/* The two AZA3 alert services use the same SHORT_CLICKED event, but
 * store their action objects in different window-local slots. */
static void ring_action(lv_event_t *e) {
    send_tap((lv_obj_t *)lv_event_get_user_data(e),SHORT_TAP);
}
static void decline_call(lv_event_t *e) {
    /* Same action as the stock reject gesture. Never answer or send a reply. */
    F(0x2c10f2f0,void,(void))();
    F(0x2c0ebb00,void,(u32,int))(*(volatile u32 *)0x20113fac,0);
    wm_open(3,-1,0,0);
}
/* AZA3 time editor. Keep draft changes local until Save. Opening the
 * native editor via the title also preserves access to snooze and date. */
#define ALARM_EDIT ((volatile u8 *)0x20114b24)
static void edit_values(StatusView *s,int column,int offset) {
    int n=column?60:24;
    for(int row=0;row<3;row++) {
        char t[4];
        lv_obj_t *o=app_child(s->panel,3+column*3+row);
        put2(t,(s->time[column]+n+row-1)%n);
        lv_label_set_text(o,t);
        int height=s->fonts[2+(row==1)].f.line_height;
        lv_obj_set_pos(o,35+98*column,112+60*row-height/2+offset);
    }
}
static void edit_event(lv_event_t *e) {
    StatusView *s=lv_event_get_user_data(e);
    lv_obj_t *key=lv_event_get_target(e);
    u32 j=(u32)USER_DATA(key);
    if(j<2) {
        u32 code=lv_event_get_code(e);
        int n=j?60:24, offset=0,step=0;
        if(code==EV_PRESSED || code==2) { /* LV_EVENT_PRESSING */
            i32 point[2];
            F(0x2c279310,void,(lv_indev_t *,i32 *))(lv_indev_get_act(),point);
            if(code==EV_PRESSED) {
                s->anchor=point[1];
                s->dragged=0;
                return;
            }
            offset=point[1]-s->anchor;
            if(!s->dragged && offset>-8 && offset<8) return;
            s->dragged=1;
            /* Keep the nearest value in the middle, including on reversal. */
            step=(60*n+30-offset)/60-n;
            s->anchor-=60*step;
            offset+=60*step;
        } else if(code==SHORT_TAP && !s->dragged) {
            step=s->anchor<142?-1:1;
        } else if(code!=EV_RELEASED && code!=EV_PRESS_LOST) return;
        s->time[j]=(s->time[j]+n+step)%n;
        edit_values(s,j,offset);
        /* AZA3 can leave parts of the old digits outside the new label bounds. */
        F(0x2c2782a8,void,(lv_obj_t *))(s->panel);
    } else if(j<9) {
        u8 bit=1<<((j-1)%7);
        s->index^=bit;
        set_bg_color(key,s->index&bit?s->accent:0x10e5);
        set_text_color(app_child(key,0),s->index&bit?PAPER:MUTED);
        F(0x2c2782a8,void,(lv_obj_t *))(s->panel);
    } else {
        lv_obj_t *root=s->root;
        volatile u8 *r=ALARM_EDIT;
        if(r[12]!=1) return;
        u8 hour=s->time[0];
        r[1]=F(0x2c0e8c8c,int,(void))()==1?(hour+11)%12+1:hour;
        r[9]=hour>=12;
        r[0]=s->time[1];
        r[19]=s->index;
        /* Next destroys this panel. Never dereference s afterwards. */
        send_tap(app_child(root,2),7);
        /* One-shot alarms have an extra date row before Snooze. */
        u32 n=app_count(root);
        if(r[12]==2 && (n==4 || n==5)) send_tap(app_child(root,n-1),7);
    }
}
static void edit_alarm(lv_obj_t *root,u16 ink) {
    volatile u8 *r=ALARM_EDIT;
    if(r[12]!=1 || app_count(root)!=3 || r[17]>23 || r[18]>59) return;
    StatusView *s=sheet(root,FONTS(FONT_STATUS,FONT_QUICKTEXT,FONT_CALLER,FONT_REST),ink);
    if(!s) return;
    lv_obj_t *p=s->panel;
    SmoothFont *f=s->fonts;
    s->time[0]=r[17];s->time[1]=r[18];s->index=r[19];
    quick_key(status_text(p,f,31,ink,"SET ALARM"),(u32)p);
    passive(mk_box(p,21,143,214,57,8,0x10e5));
    status_text(p,f+2,172,ink,":");
    for(int i=0;i<6;i++)
        passive(mk_text(p,0,0,88,&f[2+(i%3==1)].f,i%3==1?WHITE_INK:MUTED,ALIGN_CENTER,""));
    for(int i=0;i<10;i++) {
        lv_obj_t *o;
        if(i<2) {
            edit_values(s,i,0);
            /* A fixed hit area includes gaps and stays under the finger. */
            o=mk_box(p,35+98*i,82,88,180,0,0);
            set_bg_opa(o,0);
            lv_obj_add_flag(o,FL_PRESS_LOCK);
            lv_obj_clear_flag(o,1u<<15); /* Do not bubble wheel gestures to AZA3. */
        } else {
            int save=i==9,on=save || s->index&(1<<((i-1)%7));
            char ch[2]={"MTWTFSS"[i-2],0};
            o=save?mk_box(p,15,334,226,48,8,ink):mk_box(p,15+33*(i-2),275,29,29,14,on?ink:0x10e5);
            passive(mk_text(o,0,save?13:5,save?226:29,&f[!save].f,on?PAPER:MUTED,ALIGN_CENTER,save?"SAVE":ch));
        }
        USER_DATA(o)=(void *)(u32)i;
        lv_obj_add_flag(o,FL_CLICKABLE);
        lv_obj_add_event_cb(o,edit_event,i<2?0:SHORT_TAP,s);
    }
}
/* AZA3 walking uses the same 348-byte snapshot for automatic and
 * manual sessions. Mirror the service state, never predict a pause. */
static char *duration(char *,u32);
#define walk_state() F(0x2c18597a,int,(void))()
static void walk_tap(lv_event_t *e) {
    int state=walk_state();
    if(state==1 || state==3) F(0x2c0f81e4,int,(int))(0);
    if(state==2) F(0x2c0f82a0,int,(int))(0);
}
static void walk_tick(lv_timer_t *t) {
    StatusView *s=timer_user_data(t);
    int st=walk_state();
    if(!st) { show(s->panel,0); return; }
    u32 rec[87];
    F(0x2c1859d0,void,(void *))(rec);
    char b[32];
    duration(b,rec[55]); lv_label_set_text(s->clock,b);
    u32 d=rec[57]/10;
    put(put2(put(putn(b,d/100,1),"."),d%100)," km");
    lv_label_set_text(s->value,b);
    u8 h=((u8 *)rec)[232];
    if(h && h<255) put(putn(b,h,1)," bpm"); else put(b,"--");
    lv_label_set_text(s->marker,b);
    step_text(b,rec[65]);
    lv_label_set_text(s->level,b);
    lv_label_set_text(s->link,st==2?"RESUME":"PAUSE");
    F(0x2c2782a8,void,(lv_obj_t *))(s->panel);
}
static void walking_page(lv_obj_t *root,u16 ink) {
    if(F(0x2c185972,int,(void))()!=4 || !walk_state()) return;
    StatusView *s=sheet(root,FONTS(FONT_STATUS,FONT_QUICKTEXT,FONT_SCORE,FONT_BODY),ink);
    if(!s) return;
    lv_obj_t *p=s->panel;
    SmoothFont *f=s->fonts;
    s->timer=lv_timer_create(walk_tick,1000,s);
    if(!s->timer) { show(p,0);return; }
    quick_key(status_text(p,f,31,ink,"WALKING"),(u32)p);
    s->clock=status_text(p,f+2,116,WHITE_INK,"");
    status_text(p,f+1,164,ink,"DURATION");
    for(int i=0;i<3;i++) {
        int y=211+42*i;
        passive(mk_box(p,14,y-22,228,1,0,shade(ink,85)));
        passive(mk_text(p,16,y-9,98,&f[1].f,MUTED,ALIGN_LEFT,i==0?"Distance":i==1?"Heart rate":"Steps"));
        lv_obj_t *v=mk_text(p,110,y-12,130,&f[3].f,WHITE_INK,ALIGN_RIGHT,"");
        if(!i) s->value=v; else if(i==1) s->marker=v; else s->level=v;
    }
    lv_obj_t *button=mk_box(p,15,334,226,48,8,ink);
    lv_obj_add_flag(button,FL_CLICKABLE);
    lv_obj_add_event_cb(button,walk_tap,SHORT_TAP,0);
    s->link=mk_text(button,0,13,226,&f->f,PAPER,ALIGN_CENTER,"");
    walk_tick(s->timer);
}
/* AZA3 sleep summary. Use the native range (including local time) and
 * sample the stage at the midpoint of each interval. Leave gaps empty. */
static void sleep_page(lv_obj_t *root,u16 ink) {
    u8 *m=MODEL(0x20115e4c);
    if(!m || !is_widget(root,0,OBJ_CLASS)) return;
    u8 *r=(u8 *)NODE(m,1668);
    if(!r || !r[6] || !r[68] || !r[90] || r[90]>100) return;
    u32 start=*(u32 *)(r+48),span=*(u32 *)(r+52)-start,mins=*(u16 *)(r+72);
    if(!span || span>86400 || !mins || mins>1440) return;
    lv_obj_t *page=app_child(root,0);
    if(!is_widget(page,0,OBJ_CLASS)) return;
    lv_obj_t *head=app_child(page,0);
    if(!is_widget(head,2,LABEL_CLASS)) return;
    StatusView *s=sheet(root,FONTS(FONT_STATUS,FONT_QUICK,FONT_REST,FONT_CAPTION),ink);
    if(!s) return;
    SmoothFont *f=s->fonts;
    lv_obj_t *p=s->panel;
    lv_obj_add_flag(p,FL_CLICKABLE);
    quick_key(p,(u32)p);
    status_text(p,f,31,ink,"SLEEP");
    passive(mk_box(p,88,79,80,50,24,0x10e5));
    status_mask(p,f+1,ART_Q3,108,84,ink);
    char t[16];
    put(put2(put(putn(t,mins/60,1),"h "),mins%60),"m");
    status_text(p,f+2,174,WHITE_INK,t);
    const char *range=F(0x2c28df00,const char *,(lv_obj_t *))(app_child(head,2));
    if(range && range[0] && range[1] && range[2]==':' && range[3] && range[4] && range[5]=='-' && range[6] && range[7] && range[8]==':' && range[9] && range[10] && !range[11]) {
        for(int j=0;j<5;j++) t[j]=range[j];
        put(put(t+5," - "),range+6); range=t;
    }
    hangul(s,f+3,4,range);
    status_text(p,f+3,214,MUTED,range);
    /* One clipped draw replaces 22 passive widgets and their styles. */
    for(int i=0;i<22;i++) {
        u32 sec=start+(2*i+1)*span/44;
        const u8 *q=r+91;
        for(int j=0;j<r[90];j++,q+=10) {
            struct __attribute__((packed)) Stage { u16 code; u32 from,to; };
            const struct Stage *a=(const void *)q;
            u32 v=a->code-40001u;
            if(v<4 && sec>=a->from && sec<a->to) {
                s->stages[i]=v+1;
                break;
            }
        }
    }
    lv_obj_add_event_cb(p,draw_stages,24,s);
    status_text(p,f+3,367,MUTED,"Sleep stages");
}
static void ring_page(lv_obj_t *root,u16 ink,int kind) {
    int alarm=kind==ALARM_RING,call=kind==INCOMING;
    lv_obj_t *stop=0,*again=0;
    const char *time="00:00";
    if(!call) {
        u8 *m=alarm?MODEL(0x20114afc):MODEL(0x20115200);
        if(!m || NODE(m,0)!=root) return;
        stop=NODE(m,alarm?16:20); again=NODE(m,alarm?28:32);
        if(!stop || (!alarm && !again)) return;
    }
    if(alarm || call) {
        lv_obj_t *parent=call?app_child(root,0):root;
        if(!parent || !is_widget(parent,1+call,LABEL_CLASS)) return;
        time=F(0x2c28df00,const char *,(lv_obj_t *))(app_child(parent,1+call));
        if(!time || !time[0]) return;
    }
    StatusView *s=sheet(root,FONTS(FONT_STATUS,FONT_ALERTRING,call?FONT_CALLER:alarm?FONT_ALARMTIME:FONT_LARGE,0),ink);
    if(!s) return;
    SmoothFont *f=s->fonts;
    lv_obj_t *p=s->panel;
    lv_obj_add_flag(p,FL_CLICKABLE);
    status_text(p,f,31,ink,call?"INCOMING CALL":alarm?"ALARM":"TIMER");
    int x=call?56:alarm?50:28, y=call?75:alarm?73:82;
    int art=call?ART_CALLMAJOR:alarm?ART_BELLMAJOR:ART_ENDMAJOR;
    status_mask(p,f+1,art,x,y,ink);
    status_mask(p,f+1,art+1,x,y,shade(ink,100));
    /* Caller names and AZA3's Korean 12-hour times ("오전 6:30"). */
    hangul(s,f+2,8,time);
    if(call) {
        char name[80];
        status_mask(p,f+1,ART_HANDSET,108,127,WHITE_INK);
        one_line(name,time,240,15);
        lv_obj_set_size(status_text(p,f+2,254,WHITE_INK,name),240,30);
        status_text(p,f,284,MUTED,"Mobile");
        for(int i=0;i<2;i++) {
            lv_obj_t *key=mk_box(p,i?166:30,316,61,61,31,i?0x6618:0xfbae);
            status_mask(key,f+1,ART_HANDSET+i,10,10,PAPER);
            if(i) quick_key(key,147);
            else {
                lv_obj_add_flag(key,FL_CLICKABLE);
                lv_obj_add_event_cb(key,decline_call,SHORT_TAP,0);
            }
        }
        return;
    }
    status_text(p,f+2,alarm?267:181,WHITE_INK,time);
    if(!alarm) status_text(p,f,224,MUTED,"TIME UP");
    for(int i=0;i<(again?2:1);i++) {
        int w=i?119:again?103:226;
        lv_obj_t *key=mk_box(p,i?124:13,333,w,48,8,i?ink:shade(ink,40));
        lv_obj_add_flag(key,FL_CLICKABLE);
        lv_obj_add_event_cb(key,ring_action,SHORT_TAP,i?again:stop);
        passive(mk_text(key,0,24-f->f.line_height/2,w,&f->f,i?PAPER:WHITE_INK,
                        ALIGN_CENTER,i?(alarm?"SNOOZE":"RESTART"):"STOP"));
    }
}
__attribute__((noinline)) u32 system_theme(u32 screen,u32 kind) {
    if(!screen || is_stock(BOOT_HOME_STOCK) || is_stock(BOOT_MENU_STOCK)) return screen;
    u32 pending=health_route.kind;
    health_route.kind=0;
    if(pending && kind==pending && lv_tick_get()-health_route.tick<2000) return screen;
    if(kind==STEP_DETAIL) kind=SPORT;
    lv_obj_t *root=(lv_obj_t *)screen;
    SaveFile f; face_cfg_load(&f);
    u16 ink=kind==WARNING?0xfbae:FACE_INK[f.theme];
    if((kind==CHARGE || kind==WARNING || kind==PANEL) && !status_page(root,kind,ink,f.clock12)) return screen;
    if(kind==NOTICE || kind==DETAIL) inbox_page(root,kind==NOTICE,ink,f.clock12);
    u32 data=(kind<<24)|ink;
    set_bg_color(root,PAPER);
    set_bg_opa(root,255);
    if(kind!=CALL && kind!=POWER) {
        int left=96;
        signal_items(root,5,&left,ink);
    }
    if(kind==WALK) walking_page(root,ink);
    if(kind==VITAL) sleep_page(root,ink);
    if(kind>=END_RING) ring_page(root,ink,kind);
    if(kind==TIMER_ALERT && is_widget(root,0,LABEL_CLASS)) {
        set_text_color(app_child(root,0),ink);
        if(is_widget(root,2,LABEL_CLASS)) {
            lv_label_set_text(app_child(root,0),"TIMER");
            set_text_color(app_child(root,2),WHITE_INK);
        }
    }
    if(kind==EDIT && is_widget(root,0,LABEL_CLASS)) edit_alarm(root,ink);
    if(kind==EDIT) {
        /* Preset manager includes a native remove control after each card. */
        for(u32 i=0;i<12 && i+1<app_count(root);i+=2) {
            lv_obj_t *card=app_child(root,i), *del=app_child(root,i+1);
            if(!is_widget(card,1,LABEL_CLASS) || !is_widget(card,0,LABEL_CLASS) ||
               widget_class(del)!=IMAGE_CLASS) break;
            int x=12+61*(i%4),y=46+104*(i/4);
            app_align(card,x,y); lv_obj_set_size(card,96,80);
            for(int k=0;k<2;k++) {
                lv_obj_t *line=app_child(card,k);
                app_align(line,0,19+24*k); lv_obj_set_width(line,96);
                set_text_align(line,ALIGN_CENTER); set_text_color(line,k?ink:WHITE_INK);
            }
            app_align(del,x+78,y-6);
        }
    }

    if((kind==EDIT || kind==CHARGE) && is_widget(root,0,LABEL_CLASS))
        set_text_color(app_child(root,0),ink);
    if(kind==CALL && is_widget(root,0,OBJ_CLASS)) {
        lv_obj_t *body=app_child(root,0);
        if(is_widget(body,1,LABEL_CLASS) && SIGNAL_PROP(app_child(body,1),85)==0xb5b6)
            set_text_color(app_child(body,1),ink);
    }
    if(kind==PIN || kind==POWER || kind==STRESS || kind==PULSE || (kind==LINK && SYS_LANG!=LANG_KO)) native_layout(root,kind,ink);
    lv_obj_add_event_cb(root,signal_draw,24,(void *)data); /* DRAW_POST */
    return screen;
}
/* Each aligned stub ends in its native Thumb function pointer. Preserve all four
 * arguments and eight-byte stack alignment, then share one tail per family. */
__attribute__((naked,used,section(".text.hook.system_theme_tail")))
static void system_theme_tail(void) {
    __asm__("ldr.w ip,[lr,#-1]\n blx ip\n mov r1,r4\n pop {r4,lr}\n b.w view_system");
}
#define SIGNAL_WINDOW(id,name,addr,kind) \
    __attribute__((naked,aligned(4),section(".text.hook." #name))) u32 name##_create(u32 a,u32 b,u32 c,u32 d) { \
        __asm__("push {r4,lr}\n movs r4,%1\n bl system_theme_tail\n .word %c0" \
            :: "i" ((addr | 0x20000001u)), "i" (kind)); \
    }
/* Settings submenus remain in the test matrix but have no theme stubs. */
#define STOCK_WINDOW(id,name,addr)
#include "signal.def"
#undef STOCK_WINDOW
#undef SIGNAL_WINDOW
