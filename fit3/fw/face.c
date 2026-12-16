/* SPDX-License-Identifier: GPL-3.0-or-later */
/* face.c: the watch face of the firmware mode (window 0x02, created by fit3/fw/home.c), an Inquisitorial dossier for one of six helmet patterns.
 *
 * Six helmet-specific headers share a live RTC, battery, notification log, CHRONO and TALLY.
 * Every text uses the pixel fonts of fit3/fw/fonts.h (JetBrains Mono; Hangul from Fusion Pixel 12px Monospaced KR), some doubled, through an lv_font_t of our
 * own (PixFont). Colours come in four brightness steps per helmet (ACC: what just arrived; FG: the clock, older notifications; MID: calm labels; DIM: quiet).
 * Settings (helmet, 12 h clock, screen kept on) are in /user/dw_face.sav; the RITES menu (fit3/fw/home.c) changes them and the face reads them when shown.
 * Full-screen CRT animations (scripts/gen_fit3_fx.py) play at boot and when a notification arrives. Freestanding: no libc, no .data/.bss. */
#include "fonts.h"
#include "text.h"

/* ---- firmware functions not in ui.h (R390XXU0AZA3 only; fit3/README.md) ---- */
#define notice_group(buf, slot, count) F(0x2c0eb6f4, u32, (void *, u32, u8 *))(buf, slot, count)
#define fetch_notice(buf, group, index, count) F(0x2c0ed1f8, u32, (void *, u32, u32, u32, void *))(buf, 1, group, index, count)
#define set_border_color(o, c)                 F(0x2c27d584, void, (lv_obj_t *, u16, u32))(o, c, 0)
#define wm_touch_keepalive()                   F(0x2c224f2c, void, (void))()
#define wm_set_screen_off_disabled(v)          F(0x2c224d60, void, (u32))(v)
#define rtc_get_time(out)                      F(0x2c0cb8f4, void, (i32 *))(out)   /* [1] s, [2] min, [3] h, [4] day, [5] month, [6] year, [7] weekday (0x2c0cc040 logs them) */
/* The battery record (store-B key 0x30, 36 bytes) that the charger event 0x2c0c6f60 writes through 0x2c0eac3c: +0x14 is the percent as a float
   ('EVT_SYSTEM_CHARGER status:%d, percent:%d, ...' converts that same s0). Its getter 0x2c0eacd8 returns the float in s0, which this soft-float
   loader cannot take (read as an integer it gave garbage, shown as 0 %), so the record is copied with the store's own reader and the float decoded here. */
#define store_read(key, buf, n)                F(0x2c0eaeec, void, (u32, void *, u32))(key, buf, n)   /* n must be the record size, or it asserts */
#define steps_today() F(0x2c0ca478, u32, (void))() /* local daily-activity step summary, read under the stock mutex */
#define STATUS_MS 1000u
#define BAT_KEY 0x30
#define BAT_SIZE 36
#define BAT_PERCENT 0x14
#define lv_timer_pause(t)                      F(0x2c28a61c, void, (lv_timer_t *))(t)
#define lv_timer_resume(t)                     F(0x2c28a626, void, (lv_timer_t *))(t)
#define SYS_LANG (*(volatile u8 *)0x200fafe0)                                   /* index into the 69 language packs (0x2c30d1ec): 28 = language_ko.res */
#define LANG_KO 28
#define ALIGN_RIGHT 3 /* LV_TEXT_ALIGN_RIGHT in LVGL 8 */

#define NOTICE_REC_SIZE 0x600
#define NOTICE_SEQ 0x124
#define NOTICE_TITLE 0x1b8
#define NOTICE_TEXT 0x25a
#define NOTICE_APP_NAME 0x47c
#define NOTICE_ICON 0x4fe
#define NOTICE_GROUP_ID 0x118
#define TICK_MS 50
#define SCAN_MS 5000
#define ROWS 15
enum { MODE_VOX, MODE_CHRONO, MODE_TALLY, MODE_CLOCK };
#define LOG_HISTORY 32
#define SAVE_PATH "/user/dw_face.sav"
#define SAVE_MAGIC 0x33465744u                                                  /* "DWF3" */

/* ---- helmets ---- */
#define THEMES 6
static const char *const HELMET_NAME[THEMES] = { "ASSAULT", "VANGUARD", "HEAVY", "GREY KNIGHT", "STEEL CHAOS", "SKULL" };
static const u16 C_ACC[THEMES]  = { 0xd73f, 0xfeb9, 0xdf9a, 0xff99, 0xffdd, 0xf79e };   /* pale: what just arrived */
static const u16 C_FG[THEMES]   = { 0x857e, 0xf40e, 0x8e4f, 0xf68b, 0xe6f9, 0xc65a };   /* bright: the clock, older notifications */
static const u16 C_MID[THEMES]  = { 0x5bf7, 0xc30b, 0x5c8a, 0xbd08, 0xacf1, 0x8c93 };   /* calm: labels, tabs, system lines */
static const u16 C_DIM[THEMES]  = { 0x328f, 0x9289, 0x3b06, 0x8366, 0x6b2b, 0x5b0d };   /* quiet: older system lines, headers of the log */
static const u16 FACE_INK[THEMES] = { 0x74ff, 0xfbae, 0xedea, 0x6ed9, 0xd5b0, 0xc5f5 };
#define PAPER 0x0041
#define WHITE_INK 0xf77c
#define MUTED 0x9cf4
#define DIVIDER 0x31c7
/* Coordinates in the approved 256 x 402 layouts. */
/* Same frame rectangles as gen_fit3_helmet.PORTRAITS, centred on (128,126). */
static const u8 HELMET_SIZE[THEMES][2] = {{167,132},{157,139},{160,132},{123,126},{137,130},{146,141}};
#define hr_current() F(0x2c0cf38c, u32, (void))()
#define hr_last(buf) F(0x2c0cf3d0, u32, (void *))(buf)
/* Stock health DB loads stress-last.rec into this aligned, 16-byte record.
   The point and continuous service records carry time at +0 and score at +6. */
typedef struct { u32 timestamp; short timezone; u8 score, rest[9]; } StressRecord;
#define LAST_STRESS ((volatile const StressRecord *)0x20108a3cu)
#define C_BRASS 0xb449
#define C_BRASSD 0x5a24
#define C_KEYBG 0x0840

/* ---- animations (scripts/gen_fit3_fx.py, scripts/gen_fit3_helmet.py) ---- */
#define IMG_DIR "P:/nand/system/image/dw_"
#define FX_BOOT 8
#define FX_NOTE 4
#define FX_BOOT_MS 110
#define FX_NOTE_MS 90
#define FX_BOOT_UNTIL 120000u                                                   /* the boot animation: a face made this soon after boot */
#define HELMET_HOLD_MS 5000u
#define EV_PRESS_LOST 3
#define EV_RELEASED 8
#define EV_SHORT_CLICKED 4                                              /* released before the long press; CLICKED also follows a hold */
#define FL_PRESS_LOCK (1u << 13)
#define SPIN_FRAMES 16
#define SPIN_MS (2000u / SPIN_FRAMES)

static const u8 PRESET_MIN[6] = { 0, 1, 3, 5, 10, 25 };
static const char *const MONTHS[12] = { "Jan.", "Feb.", "Mar.", "Apr.", "May", "Jun.", "Jul.", "Aug.", "Sep.", "Oct.", "Nov.", "Dec." };

/* ================= pixel fonts ================= */
/* lv_font_t and lv_font_glyph_dsc_t of the LVGL 8.3 in R390XXU0AZA3 (LV_USE_LARGE_COORD; lv_font_get_glyph_dsc_fmt_txt 0x2c288d70 writes the glyph fields) */
typedef struct VFont VFont;
typedef struct { const VFont *resolved; u16 adv_w, box_w, box_h; short ofs_x, ofs_y; u8 flags, pad; } VGlyph;
struct VFont {
    int (*glyph)(const VFont *f, VGlyph *g, u32 letter, u32 next);
    const u8 *(*bitmap)(const VFont *f, u32 letter);
    i32 line_height, base_line; u8 subpx; signed char ul_pos, ul_thick; u8 pad; const void *dsc; const VFont *fallback; void *user_data;
};
#ifdef __arm__
typedef char vfont_is_32_bytes[sizeof(VFont) == 32 ? 1 : -1];
#endif
/* Dashboard numerals use pre-rendered 4-bit coverage at their display size. */
typedef struct { u8 cp, advance, width, height; signed char x, y; u16 offset; } SmoothGlyph;
typedef struct { VFont f; const SmoothGlyph *glyphs; const u8 *pixels; u8 count, depth; } SmoothFont;
typedef struct { u32 offset, crc; u16 length; u8 count, height, base, depth; u16 stored; } FontRecord;
static const SmoothGlyph *smooth_find(const SmoothFont *font, u32 cp) {
    for (u32 i = 0; i < font->count; i++) if (font->glyphs[i].cp == cp) return &font->glyphs[i];
    return 0;
}
static int smooth_glyph(const VFont *font, VGlyph *g, u32 cp, u32 next) {
    (void)next;
    const SmoothGlyph *m = smooth_find((const SmoothFont *)font, cp);
    if (!m) return 0;
    g->adv_w = m->advance; g->box_w = m->width; g->box_h = m->height;
    const SmoothFont *sf = (const SmoothFont *)font;
    g->ofs_x = m->x; g->ofs_y = sf->depth==1 ? font->line_height-m->height : m->y;
    g->flags = (u8)((g->flags & ~31u) | sf->depth);
    return 1;
}
static const u8 *smooth_bitmap(const VFont *font, u32 cp) {
    const SmoothFont *f = (const SmoothFont *)font;
    const SmoothGlyph *m = smooth_find(f, cp);
    return m ? f->pixels + m->offset : 0;
}
#include "dashboard-font.h"
#define PF_BMP 96                                                               /* the largest glyph: PF_CLOCK doubled, 22 x 28 dots */
typedef struct { VFont f; const PFont *pf; void *hg; u8 quarters, hangul, narrow, pad; u8 bmp[PF_BMP]; } PixFont;   /* narrow: '.' and ' ' take half a cell; hg: the Hangul file */

/* ---- Hangul: the large tables are a file on the watch (fit3/fw/dw_hg.bin), read a glyph at a time ----
 * The loader lives in flash whose bytes the stock firmware also copies into RAM as the initial values of its variables (the boot copies 0x2c3a03a4..0x2c3b6ff8
 * to 0x200e7688..0x200fe2dc; our "free" flash is the middle of it, zeros in stock). The v0.5.0 update (38,996 bytes of loader) failed at 25 % because
 * /nand/system was full, not because of this; the loader still stays under LOADER_MAX (scripts/build_fit3_fw.py). The 27 KB of Hangul tables are read from
 * storage through LVGL's file system, and the last HG_CACHE glyphs are kept. A missing or different file shows '?' for Hangul. */
#define lv_fs_open(f, path, mode) F(0x2c28c544, u32, (void *, const char *, u32))(f, path, mode)
#define lv_fs_read(f, buf, n, br) F(0x2c28c274, u32, (void *, void *, u32, u32 *))(f, buf, n, br)
#define lv_fs_seek(f, pos, wh)    F(0x2c28c424, u32, (void *, u32, u32))(f, pos, wh)
#define lv_fs_close(f)            F(0x2c28c234, u32, (void *))(f)
/* Reflected CRC-32, four bits per lookup. Loading several fonts during a
 * cold window creation must leave time for the native layout. */
static u32 asset_crc(const u8 *data,u32 n) {
    static const u32 table[16]={
        0x00000000,0x1db71064,0x3b6e20c8,0x26d930ac,
        0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
        0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,
        0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c,
    };
    u32 crc=~0u;
    while(n--) {
        crc^=*data++;
        crc=(crc>>4)^table[crc&15];
        crc=(crc>>4)^table[crc&15];
    }
    return ~crc;
}

/* The builder places the packed stream at the smallest safe gap above
 * the output. Only backward references can overlap the bytes being written. */
static int unpack_block(u8 *out,u32 size,u8 *src,u32 packed) {
    u32 i=0,j=0;
    while(i<packed) {
        u32 flag=src[i++];
        if(flag<128) {
            u32 n=flag+1;
            if(n>packed-i || n>size-j || out+j>src+i) return 0;
            while(n--) out[j++]=src[i++];
        } else {
            if(i==packed) return 0;
            u32 distance=1+((flag&15)<<8)+src[i++];
            u32 n=3+((flag>>4)&7);
            if(distance>j || n>size-j || out+j+n>src+i) return 0;
            while(n--) { out[j]=out[j-distance]; j++; }
        }
    }
    return j==size;
}

/* Load only the fonts used by this window. All offsets are relative to dw_ui.bin. */
static const void *font_load(SmoothFont *f, u32 index) {
    if (f->glyphs) return &f->f;
    FontRecord record[4];
    const FontRecord *r=&record[index%4];
    u32 file[4], n=0;
    if (lv_fs_open(file,IMG_DIR "ui.bin",2)) return 0;
    if(lv_fs_seek(file,FONT_INDEX+index/4*sizeof record,0) ||
       lv_fs_read(file,&record,sizeof record,&n) || n!=sizeof record ||
       asset_crc((const u8 *)record,n)!=FONT_RECORD_CRC[index/4]) {
        lv_fs_close(file); return 0;
    }
    if(r->stored>r->length || sizeof(SmoothGlyph)*r->count>r->length) {
        lv_fs_close(file); return 0;
    }
    SmoothGlyph *g=app_malloc(r->length);
    u32 gap=r->length-r->stored;
    int ok=g && !lv_fs_seek(file,r->offset,0) &&
           !lv_fs_read(file,(u8 *)g+gap,r->stored,&n) && n==r->stored;
    lv_fs_close(file);
    if (!g) return 0;
    if(ok && gap) ok=unpack_block((u8 *)g,r->length,(u8 *)g+gap,n);
    n=r->length;
    if(ok) ok=asset_crc((const u8 *)g,n)==r->crc;
    for (u32 i=0;ok && i<r->count;i++)
        ok=g[i].offset+(g[i].width*g[i].height*r->depth+7u)/8+sizeof(*g)*r->count<=n;
    if (!ok) { app_free(g); return 0; }
    f->glyphs=g; f->pixels=(const u8 *)(g+r->count);
    f->depth=r->depth; f->count=r->count;
    f->f.glyph=smooth_glyph; f->f.bitmap=smooth_bitmap;
    f->f.line_height=r->height; f->f.base_line=r->base;
    return &f->f;
}
static void font_drop(SmoothFont *f,u32 n) {
    for (u32 i=0;i<n;i++) if (f[i].glyphs) app_free((void *)f[i].glyphs);
}
#define HG_PATH "P:/nand/system/image/dw_hg.bin"
#define HG_CACHE 48
typedef struct { u32 file[4]; u8 ok, next, pad[2]; PFont log; u16 table[HG_INDEX_LEN]; u16 cp[HG_CACHE]; u16 rows[HG_CACHE][HG_GLYPH_ROWS]; } HgReader;   /* file: lv_fs_file_t */
static int hg_read(HgReader *g, u32 off, void *buf, u32 n) {
    u32 br = 0;
    return !lv_fs_seek(g->file, off, 0) && !lv_fs_read(g->file, buf, n, &br) && br == n;
}
static void hg_open(HgReader *g) {
    fill8(g, 0, sizeof *g);
    if (lv_fs_open(g->file, HG_PATH, 2)) return;                                /* LV_FS_MODE_RD */
    u32 h[2] = { 0, 0 };
    if (hg_read(g, 0, h, 8) && h[0] == HGF_MAGIC && h[1] == HGF_CRC &&
        hg_read(g,HGF_INDEX,g->table,sizeof g->table) &&
        asset_crc((const u8 *)g->table,sizeof g->table)==HG_INDEX_CRC) {
        mcopy(&g->log,&PF_LOG,sizeof g->log);
        g->log.bits=(const u8 *)(g->table+HG_LOG);
        g->ok=1;
    } else lv_fs_close(g->file);
}
static void hg_close(HgReader *g) { if (g->ok) lv_fs_close(g->file); g->ok = 0; }
/* the 11 rows of a Hangul syllable or jamo (scripts/gen_fit3_hangul.py decode() is the same algorithm) */
static int hg_rows(HgReader *g, u32 cp, u16 *r) {
    if (!g || !tx_hangul(cp)) return 0;
    for (u32 i = 0; i < HG_CACHE; i++) if (g->cp[i] == cp) { mcopy(r, g->rows[i], sizeof g->rows[i]); return 1; }
    if (!g->ok) return 0;
    u8 t[HG_GLYPH_ROWS];                                                        /* the row indices: 6 of the top, 5 of the bottom */
    if (cp - 0xac00u < 11172u) {
        u32 s = cp - 0xac00u, lv = s / 28u, v = lv % 21u; u8 b = 0; u16 ti = 0, bi = 0;
        if (!hg_read(g, HGF_SYL + s, &b, 1) || !hg_read(g, HGF_LV_TOP + 2u * (g->table[HG_LV+lv] + (b & 7u)), &ti, 2)
            || !hg_read(g, HGF_VT_BOT + 2u * (g->table[HG_VT+v * 28u + s % 28u] + (u32)(b >> 3)), &bi, 2)
            || !hg_read(g, HGF_TOP + 6u * ti, t, 6) || !hg_read(g, HGF_BOT + 5u * bi, t + 6, 5)) return 0;
    } else if (!hg_read(g, HGF_JAMO + 11u * (cp - 0x3131u), t, 11)) return 0;
    for (u32 i = 0; i < HG_GLYPH_ROWS; i++) r[i] = g->table[t[i]];
    g->cp[g->next] = (u16)cp; mcopy(g->rows[g->next], r, sizeof g->rows[0]); g->next = (u8)((g->next + 1) % HG_CACHE);
    return 1;
}
static i32 pf_find(const PFont *pf, u32 cp) {
    if (!pf->cp) return cp-32u < pf->n ? (int)cp-32 : -1;
    i32 lo = 0, hi = (i32)pf->n - 1;
    while (lo <= hi) { i32 m = (lo + hi) / 2; u32 c = pf->cp[m]; if (c == cp) return m; if (c < cp) lo = m + 1; else hi = m - 1; }
    return -1;
}
static i32 pf_index(const PFont *pf, u32 cp) { i32 k = pf_find(pf, cp); if (k < 0) k = pf_find(pf, ' '); return k < 0 ? 0 : k; }
static u32 scaled(const PixFont *p, u32 dots) { return (dots * p->quarters + 3) / 4; }
/* Private glyphs used only by the four dashboard captions, in the Hangul cell. */
#define METRIC_ICON_BASE 0xe000u
static const u16 metric_icons[4][11] = {
    {0x380,0x380,0x380,0x380,0x01c,0x39c,0x39c,0x01c,0,0x01c,0x01c},
    {0,0x66c,0xffe,0xffe,0x7fc,0x3f8,0x1f0,0x0e0,0x040,0,0},
    {0,0x020,0x070,0x050,0x0d8,0x198,0x388,0x30c,0x606,0x402,0},
    {0x00f,0x00f,0x006,0x006,0x3fe,0x300,0x300,0x300,0x780,0x780,0}
};
static int pf_glyph(const VFont *f, VGlyph *g, u32 letter, u32 next) {
    (void)next;
    const PixFont *p = (const PixFont *)f;
    if (p->hangul && (letter - METRIC_ICON_BASE < 4 ||
        (tx_hangul(letter) && p->hg && ((HgReader *)p->hg)->ok))) {  /* 12 x 11 dots; the baseline is above the last two rows */
        g->adv_w = (u16)(scaled(p, 12)); g->box_w = (u16)(scaled(p, 12)); g->box_h = (u16)(scaled(p, 11)); g->ofs_x = 0; g->ofs_y = (short)(-(i32)scaled(p, 2));
    } else {
        const PFont *pf = p->pf;
        g->adv_w = (u16)(scaled(p, pf->w)); g->box_w = (u16)(scaled(p, pf->w)); g->box_h = (u16)(scaled(p, pf->h)); g->ofs_x = 0; g->ofs_y = (short)(-(i32)scaled(p, pf->h - pf->base));
        if (p->narrow && (letter == '.' || letter == ' ')) { g->adv_w = (u16)(scaled(p, pf->w) / 2); g->ofs_x = (short)(-(i32)(scaled(p, pf->w) / 4)); }   /* the dot of the cell is in its middle */
    }
    g->flags = (u8)((g->flags & ~31u) | 1u);                                    /* 1 bpp, not a placeholder */
    return 1;
}
static const u8 *pf_bitmap(const VFont *f, u32 letter) {
    PixFont *p = (PixFont *)f; u32 w, h; u16 rows[16];
    if (p->hangul && letter - METRIC_ICON_BASE < 4) {
        mcopy(rows, metric_icons[letter - METRIC_ICON_BASE], sizeof metric_icons[0]);
        w = 12; h = 11;
    } else if (p->hangul && hg_rows((HgReader *)p->hg, letter, rows)) { w = 12; h = 11; }
    else {
        const PFont *pf = p->pf; const u8 *b = pf->bits + (u32)pf_index(pf, tx_hangul(letter) ? '?' : letter) * pf->h * pf->bpr; w = pf->w; h = pf->h;
        for (u32 y = 0; y < h; y++) { u32 r = 0; for (u32 k = 0; k < pf->bpr; k++) r = r << 8 | b[y * pf->bpr + k]; rows[y] = (u16)r; }
    }
    fill8(p->bmp, 0, PF_BMP); u32 bit = 0;                                       /* rows of dots, most significant bit first, no padding between rows */
    const u32 width = scaled(p, w), height = scaled(p, h);
    for (u32 y = 0; y < height; y++) {
        u16 row = rows[y * 4 / p->quarters];
        for (u32 x = 0; x < width; x++, bit++) {
            if ((row >> (w - 1 - x * 4 / p->quarters)) & 1u)
                p->bmp[bit >> 3] |= (u8)(0x80u >> (bit & 7));
        }
    }
    return p->bmp;
}
static const void *pf_init(PixFont *p, const PFont *pf, u32 quarters, int hangul, int narrow) {
    if (!pf->bits) return ROBOTO_MEDIUM(10);
    fill8(p, 0, sizeof *p); p->pf = pf; p->quarters = (u8)quarters; p->hangul = (u8)hangul; p->narrow = (u8)narrow;
    i32 asc = pf->base, desc = pf->h - pf->base;
    if (hangul) { if (asc < 9) asc = 9; if (desc < 2) desc = 2; }
    p->f.glyph = pf_glyph; p->f.bitmap = pf_bitmap;
    p->f.line_height = scaled(p, asc) + scaled(p, desc); p->f.base_line = scaled(p, desc);
    return &p->f;
}

/* ================= state ================= */
/* Remember the visible queue-sized tail of each actual notification group. */
typedef struct NoticeGroup {
    struct NoticeGroup *next;
    u32 id, keys[TX_QUEUE];
    u8 n, active;
} NoticeGroup;
typedef struct { u32 magic; u8 theme, clock12, keep_on, show_popup; u32 tally; } SaveFile;
typedef struct {
    u32 magic;
    u8 theme, clock12, keep_on, mode, show_popup;
    u32 tally;
    Line hist[LOG_HISTORY]; u8 hist_n, hist_next, scroll_back; LineQ q; Line cur; u32 cur_len; u8 typing, ch_run, ch_preset, dirty;
    u32 ch_ms, ch_ref, now, last_scan, dirty_t;
    NoticeGroup *groups; u8 *rec;
    char tmp[128], vox_hm[6];
    lv_obj_t *seconds, *distance, *unit, *caption[4], *heart, *stress, *plate, *helm, *date, *clock, *ampm, *battery, *bat_cap, *bat_fill, *pct, *steps, *rule, *logtitle, *voxhdr, *row[ROWS];
    lv_obj_t *big, *sub, *key[2], *key_lab[2], *fx;
    lv_timer_t *timer, *spin_timer, *ch_timer;
    u8 helmet_held; u32 helmet_press_t;
    u8 fx_kind, fx_i, fx_n, spin_i; u32 fx_t, fx_ms, spin_t, status_t;
    u8 label_language;
    i32 last_rtc[7];  /* Display settings and six calendar fields, excluding subseconds. */
    u16 c_color[ROWS];                                                           /* the colour last set on each log row, + 1 */
    char c_seconds[4], c_distance[16], c_heart[5], c_stress[5], c_date[20], c_clock[12], c_ampm[4], c_pct[6], c_steps[20], c_vox[32],  c_row[ROWS][TX_LINE_BYTES + 2], c_big[10], c_sub[24];
    PixFont f_clock2, f_label, f_tab, f_log, f_vox;
    SmoothFont digits[4];
    HgReader hg;
    PFont latin[3];
    u8 cells[PF_NBYTES];
} Face;

/* ---- small helpers ---- */
static int txt(lv_obj_t *lab, char *cache, u32 cap, const char *t) {          /* set a label only when its text changes */
    u32 i = 0;
    while (i < cap - 1 && t[i] && cache[i] == t[i]) i++;
    if (cache[i] == t[i]) return 0;
    for (i = 0; i < cap - 1 && t[i]; i++) cache[i] = t[i];
    cache[i] = 0; lv_label_set_text(lab, cache); return 1;
}
#define TXT(lab, cache, t) txt(lab, cache, sizeof cache, t)
static void show(lv_obj_t *o, int on) { if (on) lv_obj_clear_flag(o, FL_HIDDEN); else lv_obj_add_flag(o, FL_HIDDEN); }
static char *put2(char *p, u32 v) { return putn(p, v % 100u, 2); }

static void format_hm(char *b, u32 h, u32 m, int twelve) {
    if (twelve) h = h % 12 ? h % 12 : 12;
    put2(put(put2(b,h),":"),m);
}
static void current_hm(char *b, int twelve) {
    i32 rt[12]; fill8(rt,0,sizeof rt); rtc_get_time(rt);
    format_hm(b,rt[3],rt[2],twelve);
}

static void settings_load(Face *s) {
    SaveFile f;
    if (blob_load(SAVE_PATH, &f, sizeof f) && f.magic == SAVE_MAGIC && f.theme < THEMES) { s->theme = f.theme; s->clock12 = f.clock12 & 1; s->keep_on = f.keep_on & 1; s->show_popup = f.show_popup & 1; s->tally = f.tally; }
}
static void settings_save(Face *s) {
    SaveFile f = { SAVE_MAGIC, s->theme, s->clock12, s->keep_on, s->show_popup, s->tally };
    blob_save(SAVE_PATH, &f, sizeof f); s->dirty = 0;
}

/* ---- full-screen animation and helmet ---- */
static void img_file(lv_obj_t *o, u8 kind, u32 theme, u32 i) {
    if (kind == 'b' && i < 2) theme = 0;
    char p[48], *b = put(p, IMG_DIR); *b++ = (char)kind; *b++ = (char)('0' + theme); b = put2(b, i); put(b, ".bin");
    lv_img_set_src(o, p);                                                       /* LVGL copies a file path; a missing file draws nothing */
}
static void fx_start(Face *s, u8 kind, u32 frames, u32 ms) {
    s->fx_kind = kind; s->fx_n = (u8)frames; s->fx_i = 0; s->fx_ms = ms; s->fx_t = s->now;
    img_file(s->fx, kind, s->theme, 0); show(s->fx, 1);
}
static void spin_tick(lv_timer_t *tm) {
    Face *s = (Face *)timer_user_data(tm);
    if (s->mode == MODE_VOX) return;
    u32 frames = (lv_tick_get() - s->spin_t) / SPIN_MS;
    s->spin_t += frames * SPIN_MS;
    u8 next = (u8)((s->spin_i + frames) % SPIN_FRAMES);
    if (next != s->spin_i) {
        s->spin_i = next;
        img_file(s->helm, 'h', s->theme, next);
    }
}
static void anim_step(Face *s) {
    if (s->fx_n && s->now - s->fx_t >= s->fx_ms) {
        s->fx_t = s->now;
        if (++s->fx_i < s->fx_n) img_file(s->fx, s->fx_kind, s->theme, s->fx_i); else { s->fx_n = 0; show(s->fx, 0); }
    }

}

/* ---- notifications ---- */
static u32 text_hash(u32 h, const u8 *text, u32 size) {
    for (u32 i = 0; i < size && text[i]; i++) h = (h ^ text[i]) * 16777619u;
    return h;
}

static void queue_notice(Face *s) {
    char *b = tx_convert(s->tmp, s->rec + NOTICE_APP_NAME, NOTICE_ICON - NOTICE_APP_NAME, 40, 15 * TX_CW_ASCII);
    if (b == s->tmp) b = put(b, SYS_LANG == LANG_KO ? "앱" : "App");
    for (char *q = s->tmp; q < b; q++) if (*q == '\n') *q = ' ';
    *b++ = ':'; *b++ = ' ';
    u32 offset = s->rec[NOTICE_TEXT] ? NOTICE_TEXT : NOTICE_TITLE;
    u32 end = offset == NOTICE_TEXT ? NOTICE_APP_NAME : NOTICE_TEXT;
    tx_convert(b, s->rec + offset, end - offset, (u32)(s->tmp + sizeof s->tmp - b), TX_QUEUE * TX_LINE_W);
    tx_wrap(&s->q, s->tmp, 1);
}

/* Group enumeration takes a slot; fetching a message requires its 32-bit group ID. */
static int read_group(Face *s, NoticeGroup *group) {
    u8 count = 0;
    if (!fetch_notice(s->rec, group->id, 0, &count) || !count) return 0;
    u32 keys[TX_QUEUE], used = 0, n = 0;
    int added = 0;
    for (u32 i = count > TX_QUEUE ? count - TX_QUEUE : 0; i < count; i++) {
        u8 current = 0;
        if (i && (!fetch_notice(s->rec, group->id, i, &current) || i >= current)) break;
        if (!s->rec[NOTICE_TITLE] && !s->rec[NOTICE_TEXT]) continue;
        u32 hash = text_hash(*(u32 *)(s->rec + NOTICE_SEQ), s->rec + NOTICE_TITLE, 0xa2);
        hash = text_hash(~hash, s->rec + NOTICE_TEXT, 0x222);
        keys[n++] = hash;
        u32 j = 0;
        while (j < group->n && ((used & (1u << j)) || group->keys[j] != hash)) j++;
        if (j < group->n) used |= 1u << j;
        else { queue_notice(s); added = 1; }
    }
    mcopy(group->keys, keys, n * sizeof(keys[0]));
    group->n = (u8)n;
    return added;
}

static void show_mode(Face *s);
static void enter_vox(Face *s) {
    s->helmet_held = 0;
    if (s->mode == MODE_VOX) return;
    s->mode = MODE_VOX;
    show_mode(s);
}
static int scan_notices(Face *s, int announce) {
    if (!s->rec) return 0;
    int added = 0;
    u8 groups = 0;
    for (NoticeGroup *g = s->groups; g; g = g->next) g->active = 0;
    for (u32 slot = 0; !slot || slot < groups; slot++) {
        if (!notice_group(s->rec, slot, &groups)) break;
        u32 id = *(u32 *)(s->rec + NOTICE_GROUP_ID);
        NoticeGroup *g = s->groups;
        while (g && g->id != id) g = g->next;
        if (!g) {
            g = (NoticeGroup *)app_malloc(sizeof *g);
            if (!g) break;
            g->id = id; g->n = 0; g->next = s->groups; s->groups = g;
        }
        g->active = 1;
        added |= read_group(s, g);
    }
    NoticeGroup **link = &s->groups;
    while (*link) {
        NoticeGroup *g = *link;
        if (g->active) link = &g->next;
        else { *link = g->next; app_free(g); }
    }
    if (added) {
        current_hm(s->vox_hm,0);
        if (announce) {
            enter_vox(s);
            if (s->show_popup) fx_start(s, 'n', FX_NOTE, FX_NOTE_MS);
            else { s->fx_n = 0; show(s->fx, 0); }
        }
    }
    s->last_scan = s->now;
    return added;
}

/* ================= drawing ================= */
static void place_clock(Face *s) {
    lv_obj_set_pos(s->clock, 10, 220);
    lv_obj_set_pos(s->ampm, 209, 225);
}
static void apply_theme(Face *s) {
    u32 t = s->theme;
    img_file(s->plate, 'p', t, 0);
    lv_obj_set_pos(s->helm, (SCREEN_W-HELMET_SIZE[t][0])/2, 126-HELMET_SIZE[t][1]/2);
    set_bg_color(s->bat_cap, FACE_INK[t]); set_border_color(s->battery, FACE_INK[t]); set_bg_color(s->bat_fill, FACE_INK[t]);
    set_text_color(s->logtitle, FACE_INK[t]); set_bg_color(s->rule, FACE_INK[t]); set_text_color(s->ampm, FACE_INK[t]);
    for (int i = 0; i < 4; i++) set_text_color(s->caption[i], FACE_INK[t]);
    set_text_color(s->steps, FACE_INK[t]); set_text_color(s->seconds, FACE_INK[t]);
    set_text_color(s->big, WHITE_INK); set_text_color(s->sub, MUTED);
    for (int i=0; i<2; i++) set_text_color(s->key_lab[i], FACE_INK[t]);
    img_file(s->helm, 'h', t, s->spin_i);
}
static void show_mode(Face *s) {
    static const char *const modes[] = {"VOX", "CHRONO", "TALLY", ""};
    int vox = s->mode == MODE_VOX;
    int tools = s->mode == MODE_CHRONO || s->mode == MODE_TALLY;
    lv_obj_t *dashboard[] = {s->plate, s->helm, s->clock, s->ampm, s->date,
                             s->battery, s->bat_cap, s->pct, s->seconds};
    for (u32 i = 0; i < sizeof dashboard / sizeof dashboard[0]; i++) show(dashboard[i], !vox);
    int metrics = s->mode == MODE_CLOCK;
    show(s->heart, metrics); show(s->steps, metrics); show(s->stress, metrics);
    show(s->distance, metrics); show(s->unit, metrics);
    for (int i = 0; i < 4; i++) show(s->caption[i], metrics);
    lv_obj_set_pos(s->logtitle, 20, vox ? 12 : 34);
    lv_obj_set_pos(s->rule, 14, vox ? 37 : 281);
    show(s->logtitle, !metrics);
    lv_label_set_text(s->logtitle, modes[s->mode]);
    show(s->voxhdr, vox);
    for (int r = 0; r < ROWS; r++) show(s->row[r], vox);
    show(s->big, tools); show(s->sub, tools); show(s->key[0], tools); show(s->key[1], tools);
    if (s->mode == MODE_CHRONO) { lv_label_set_text(s->key_lab[0], s->ch_run ? "STOP" : "GO"); lv_label_set_text(s->key_lab[1], "SET"); }
    if (s->mode == MODE_TALLY) { lv_label_set_text(s->key_lab[0], "+1"); lv_label_set_text(s->key_lab[1], "-1"); }
}

/* Decode the stored float without the hard-float ABI. 101 denotes an unavailable reading. */
static u32 float_percent(u32 bits)
{
    u32 e = bits >> 23 & 0xffu, m = (bits & 0x7fffffu) | 0x800000u;
    if (bits > 0x42c80000u) return 101; /* above 100, negative, non-finite, or unread */
    if (e < 126u) return 0;
    u32 v = (((m << 1) >> (150u - e)) + 1u) >> 1;                       /* value * 2, then rounded half up */
    return v > 100u ? 100u : v;
}

static u32 battery_percent(void)
{
    u8 rec[BAT_SIZE];
    for (u32 i = 0; i < BAT_SIZE; i++) rec[i] = 0xff;
    store_read(BAT_KEY, rec, BAT_SIZE);
    return float_percent((u32)rec[BAT_PERCENT] | (u32)rec[BAT_PERCENT+1] << 8 | (u32)rec[BAT_PERCENT+2] << 16 | (u32)rec[BAT_PERCENT+3] << 24);
}

static void step_text(char *b,u32 steps) {
    if (steps >= 1000) putn(put(putn(b, steps / 1000, 1), ","), steps % 1000, 3);
    else putn(b, steps, 1);
}
static char *heart_text(char *b) {
    u32 hr=hr_current(),last[3]={0};
    if(hr && hr<255) return putn(b,hr,1);
    if(hr_last(last) && last[0]) {
        hr=((u8 *)last)[6];
        if(hr && hr<255) return putn(put(b,"~"),hr,1);
    }
    put(b,"--");
    return 0;
}
static void render_clock(Face *s) {
    i32 rt[12]; fill8(rt, 0, sizeof rt); rtc_get_time(rt);
    /* A nonzero key forces the first render even if the RTC is unavailable. */
    rt[0] = 1 + 2 * SYS_LANG + s->clock12;
    int changed = 0;
    for (int i = 0; i < 7; i++) {
        if (s->last_rtc[i] == rt[i]) continue;
        s->last_rtc[i] = rt[i];
        changed = 1;
    }
    if (!changed) return;
    char b[40], *p;
    u32 h = (u32)rt[3], mi = (u32)rt[2], se = (u32)rt[1], d = (u32)rt[4], mo = (u32)rt[5], y = (u32)rt[6];
    int ok = h < 24u && mi < 60u && se < 60u;
    if (ok && mo - 1u < 12u && d - 1u < 31u) {
        if (SYS_LANG == LANG_KO) { p = putn(b, y, 4); p = put(p, ". "); p = put2(p, mo); p = put(p, ". "); put2(p, d); }
        else { p = put(b, MONTHS[mo - 1]); p = put(p, " "); p = putn(p, d, 1); p = put(p, ". "); putn(p, y, 4); }
    } else put(b, "----. --. --");
    TXT(s->date, s->c_date, b);
    if (ok) {
        format_hm(b,h,mi,s->clock12);
        TXT(s->clock, s->c_clock, b); put2(put(b, ":"), se); TXT(s->seconds, s->c_seconds, b);
        TXT(s->ampm, s->c_ampm, s->clock12 ? (h < 12u ? "AM" : "PM") : "");
    } else { TXT(s->clock, s->c_clock, "--:--"); TXT(s->seconds, s->c_seconds, ":--"); TXT(s->ampm, s->c_ampm, ""); }
}
static void render_dashboard(Face *s) {
    char b[40], *p;
    render_clock(s);
    if (s->now - s->status_t >= STATUS_MS) {
        s->status_t = s->now;
        u8 language = SYS_LANG == LANG_KO ? 1 : 2;
        if (s->label_language != language) {
            static const char *const ko[] = {"\ue000 오늘 걸음", "\ue001 심박수", "\ue002 스트레스", "\ue003 추정 거리"};
            static const char *const en[] = {"\ue000 STEPS", "\ue001 HEART", "\ue002 STRESS", "\ue003 EST. KM"};
            for (int i = 0; i < 4; i++) lv_label_set_text(s->caption[i], language == 1 ? ko[i] : en[i]);
            s->label_language = language;
        }
        u32 bat = battery_percent();
        lv_obj_set_size(s->bat_fill, bat <= 100 ? (i32)(15u * bat / 100u) : 0, 7);
        p = bat <= 100 ? put(putn(b, bat, 1), "%") : put(b, "--");
        /* Align the icon with the ink of the right-aligned 12px-wide digits. */
        i32 icon_x = 246 - 12 * (i32)(p - b) - 5 - 22;
        lv_obj_set_pos(s->battery, icon_x, 7);
        lv_obj_set_pos(s->bat_cap, icon_x + 19, 10);
        TXT(s->pct, s->c_pct, b);
        heart_text(b);
        TXT(s->heart, s->c_heart, b);
        u32 timestamp = LAST_STRESS->timestamp, score = LAST_STRESS->score;
        if (timestamp && score <= 100) putn(b, score, 1); else put(b, "--");
        TXT(s->stress, s->c_stress, b);
        u32 steps = steps_today();
        step_text(b,steps);
        TXT(s->steps, s->c_steps, b);
        /* One step is estimated at 0.75 m; round the daily total to tenths of km. */
        u32 tenths = steps / 400 * 3 + ((steps % 400) * 3 + 200) / 400;
        p = putn(put(putn(b, tenths / 10, 1), "."), tenths % 10, 1);
        lv_obj_set_pos(s->unit, 170 + 16 * (i32)(p - b), 370);
        TXT(s->distance, s->c_distance, b);
    }

}

/* LVGL repaints a label on every colour call, even the same colour. The log renders every tick. */
static void row_color(Face *s, u32 r, u16 c) {
    if (s->c_color[r] != (u16)(c + 1u)) { s->c_color[r] = (u16)(c + 1u); set_text_color(s->row[r], c); }
}
static void render(Face *s) {
    u32 t = s->theme; char b[40], *p;
    if (s->mode != MODE_VOX) render_dashboard(s);
    if (s->mode == MODE_VOX) {
        if (s->clock12 && s->vox_hm[0]) {
            u32 hour = (s->vox_hm[0]-'0')*10u + s->vox_hm[1]-'0';
            p = put2(b, hour % 12u ? hour % 12u : 12u);
            p = put(p, s->vox_hm+2); put(p, hour < 12 ? " AM" : " PM");
        } else put(b, s->vox_hm[0] ? s->vox_hm : "--:--");
        TXT(s->voxhdr, s->c_vox, b);
        int first = (int)s->hist_n - (ROWS - 1) - s->scroll_back;
        if (first < 0) first = 0;
        for (u32 r = 0; r < ROWS; r++) {
            lv_obj_t *lab = s->row[r];
            u32 idx = first + r;
            if (idx < s->hist_n) {
                const Line *l = &s->hist[(s->hist_next + LOG_HISTORY - s->hist_n + idx) % LOG_HISTORY];
                int old = idx + 1 < s->hist_n;
                TXT(lab, s->c_row[r], l->t); row_color(s, r, l->accent ? (old ? MUTED : WHITE_INK) : (old ? MUTED : FACE_INK[t]));
            } else if (idx > s->hist_n) { TXT(lab, s->c_row[r], ""); }
            else if (s->typing) {
                char lb[TX_LINE_BYTES + 2]; mcopy(lb, s->cur.t, s->cur_len); lb[s->cur_len] = '_'; lb[s->cur_len + 1] = 0;
                TXT(lab, s->c_row[r], lb); row_color(s, r, s->cur.accent ? WHITE_INK : FACE_INK[t]);
            } else { TXT(lab, s->c_row[r], ((s->now / 500) & 1) ? "> _" : "> "); row_color(s, r, MUTED); }
        }
    } else if (s->mode == MODE_CHRONO) {
        u32 ms = s->ch_ms + (s->ch_run ? s->now - s->ch_ref : 0), pm = PRESET_MIN[s->ch_preset], target = pm * 60000u;
        u32 disp = target ? (ms < target ? (target - ms + 999u) / 1000u : 0) : ms / 1000u;
        if (disp > 5999u) disp = 5999u;                                          /* MM:SS: stop at 99:59 rather than wrap */
        p = put2(b, disp / 60u); p = put(p, ":"); put2(p, disp % 60u); TXT(s->big, s->c_big, b);
        if (pm) { p = put(b, "COUNTDOWN "); p = putn(p, pm, 1); put(p, "M"); } else put(b, "STOPWATCH");
        TXT(s->sub, s->c_sub, b);
    } else if (s->mode == MODE_TALLY) {
        putn(b, s->tally % 10000u, 4); TXT(s->big, s->c_big, b); TXT(s->sub, s->c_sub, "TALLY");
    }
}

/* ================= input ================= */
static u8 scroll_limit(Face *s) {
    return s->hist_n >= ROWS ? s->hist_n - (ROWS - 1) : 0;
}
static void scroll_log(Face *s, int older) {
    int offset = s->scroll_back + (older ? ROWS - 1 : 1 - ROWS);
    u8 limit = scroll_limit(s);
    s->scroll_back = offset < 0 ? 0 : offset > limit ? limit : (u8)offset;
    render(s);
}
static void clear_log(Face *s) {
    s->hist_n = s->hist_next = s->scroll_back = 0;
    s->q.head = s->q.tail; s->typing = 0; s->vox_hm[0] = 0;
    render(s);
}
static void check_helmet_hold(Face *s, u32 now) {
    if (!s->helmet_held || now - s->helmet_press_t < HELMET_HOLD_MS) return;
    s->helmet_held = 0;
    s->theme = (u8)((s->theme + 1) % THEMES);
    settings_save(s);
    apply_theme(s); place_clock(s); show_mode(s); render(s);
}
static void on_helmet(lv_event_t *e) {
    Face *s = (Face *)lv_event_get_user_data(e); u32 code = lv_event_get_code(e);
    if (code == EV_DELETE || s->mode == MODE_VOX) return;
    switch (code) {
    case EV_PRESSED: s->helmet_press_t = lv_tick_get(); s->helmet_held = 1; break;
    case EV_RELEASED:
        check_helmet_hold(s, lv_tick_get()); /* release between two face ticks */
        s->helmet_held = 0;
        break;
    case EV_PRESS_LOST:
    case EV_GESTURE: s->helmet_held = 0; break;
    }
}
static void on_mode_title(lv_event_t *e) {
    Face *s = (Face *)lv_event_get_user_data(e);
    if (s->mode == MODE_VOX) return;
    s->mode = s->mode == MODE_CLOCK ? MODE_CHRONO : s->mode + 1; s->now = lv_tick_get();
    motor_once(1, 1); show_mode(s); render(s);
}
static void on_key(lv_event_t *e) {
    Face *s = (Face *)lv_event_get_user_data(e); lv_obj_t *o = lv_event_get_target(e); u32 code = lv_event_get_code(e);
    if (code != EV_SHORT_CLICKED && code != EV_LONG_PRESSED) return;           /* CLICKED also follows a hold */
    int k = o == s->key[1]; s->now = lv_tick_get();
    if (code == EV_LONG_PRESSED && !k) return;
    motor_once(1, 1);
    if (s->mode == MODE_CHRONO) {
        if (!k) { if (s->ch_run) { s->ch_ms += s->now - s->ch_ref; s->ch_run = 0; } else { s->ch_ref = s->now; s->ch_run = 1; } }
        else { s->ch_run = 0; s->ch_ms = 0; if (code == EV_SHORT_CLICKED) s->ch_preset = (u8)((s->ch_preset + 1) % 6); }
        if (s->ch_run && s->ch_timer) lv_timer_resume(s->ch_timer);
    } else if (s->mode == MODE_TALLY) {
        if (!k) s->tally++; else s->tally = (code == EV_LONG_PRESSED || !s->tally) ? 0 : s->tally - 1;
        s->dirty = 1; s->dirty_t = s->now;
    }
    show_mode(s); render(s);
}
/* ================= clock tick ================= */
/* face_run(0) pauses tick while the face is hidden or the screen is off. A running CHRONO keeps this one-second timer, which alone ends a countdown. */
static void chrono_tick(lv_timer_t *t) {
    Face *s = (Face *)timer_user_data(t);
    s->now = lv_tick_get();
    if (s->ch_run && PRESET_MIN[s->ch_preset] && s->ch_ms + (s->now - s->ch_ref) >= (u32)PRESET_MIN[s->ch_preset] * 60000u) {
        s->ch_run = 0; s->ch_ms = 0; motor_once(4, 1); tx_wrap(&s->q, "[CHRONO] TIME UP!", 1); show_mode(s);
    }
    if (!s->ch_run) lv_timer_pause(t);
}
static void tick(lv_timer_t *tm) {
    Face *s = (Face *)timer_user_data(tm);
    s->now = lv_tick_get();
    check_helmet_hold(s, s->now);
    if (s->keep_on) wm_touch_keepalive();
    if (!s->typing && s->q.head != s->q.tail) {
        mcopy(&s->cur, &s->q.q[s->q.head++ % TX_PENDING], sizeof(Line));
        s->cur_len = 0; s->typing = 1;
    } else if (s->typing) {
        u8 c = (u8)s->cur.t[s->cur_len];
        if (c) { s->cur_len += tx_len(c); if (s->q.tail - s->q.head > 3) while (s->cur.t[s->cur_len]) s->cur_len++; }
        else {
            mcopy(&s->hist[s->hist_next], &s->cur, sizeof(Line));
            s->hist_next = (s->hist_next + 1) % LOG_HISTORY;
            if (s->hist_n < LOG_HISTORY) s->hist_n++;
            if (s->scroll_back && s->scroll_back < scroll_limit(s)) s->scroll_back++;
            s->typing = 0;
        }
    }
    if (s->now - s->last_scan >= SCAN_MS) scan_notices(s, 1);
    anim_step(s);
    if (s->dirty && s->now - s->dirty_t > 3000) settings_save(s);
    render(s);
}

/* ================= interface for fit3/fw/home.c ================= */
static lv_obj_t *frame_box(lv_obj_t *r, i32 x, i32 y, i32 w, i32 h, u16 border, i32 bw) {
    lv_obj_t *o = mk_box(r, x, y, w, h, 0, C_BLACK); set_border_width(o, bw); set_border_color(o, border); return o;
}
static Face *face_create(lv_obj_t *root) {
    Face *s = (Face *)app_malloc(sizeof(Face)); if (!s) return 0;
    fill8(s, 0, sizeof(Face));
    s->mode = MODE_CLOCK;
    s->rec = (u8 *)app_malloc(NOTICE_REC_SIZE);
    hg_open(&s->hg);
    const PFont *templates[]={&PF_CLOCK,&PF_LABEL,&PF_TAB};
    const u16 offsets[]={PF_CLOCK_OFF,PF_LABEL_OFF,PF_TAB_OFF};
    int loaded=s->hg.ok && hg_read(&s->hg,HGF_LATIN,s->cells,sizeof s->cells) &&
               asset_crc(s->cells,sizeof s->cells)==PF_CRC;
    for(int i=0;i<3;i++) {
        mcopy(&s->latin[i],loaded?templates[i]:&s->hg.log,sizeof(PFont));
        if(loaded) s->latin[i].bits=s->cells+offsets[i];
    }
    for (u32 i=0;i<4;i++) font_load(&s->digits[i],i);
    s->now = lv_tick_get(); settings_load(s);
    const void *F_CLOCK2 = pf_init(&s->f_clock2, &s->latin[0], 8, 0, 0);
    const void *F_LABEL = pf_init(&s->f_label, &s->latin[1], 4, 0, 1), *F_TAB = pf_init(&s->f_tab, &s->latin[2], 4, 0, 0), *F_LOG = pf_init(&s->f_log, &s->hg.log, 4, 1, 0);
    const void *F_VOX = pf_init(&s->f_vox, &s->hg.log, 5, 1, 0);
    s->f_vox.hg = s->f_log.hg = &s->hg;

    set_bg_color(root, PAPER); set_bg_opa(root, 255);
    s->plate = lv_img_create(root); lv_obj_set_pos(s->plate, 0, 0);
    lv_obj_clear_flag(s->plate, FL_CLICKABLE);
    s->helm = lv_img_create(root);
    lv_obj_add_flag(s->helm, FL_CLICKABLE);
    lv_obj_clear_flag(s->helm, FL_PRESS_LOCK | FL_SCROLLABLE);
    lv_obj_add_event_cb(s->helm, on_helmet, 0, s);
    /* Keep z order, including the battery between the two label groups. */
    enum { LABEL_FONT=4, LOG_FONT };
    const void *fonts[6]; fonts[LABEL_FONT]=F_LABEL; fonts[LOG_FONT]=F_LOG;
    for (int i=0;i<4;i++) fonts[i]=s->digits[i].glyphs?(const void *)&s->digits[i].f:F_LABEL;
    typedef struct { u16 slot, y; u8 x, width, font, align; } FaceLabel;
#define FIELD(name,x,y,w,font,align) {__builtin_offsetof(Face,name),y,x,w,font,ALIGN_##align}
    static const FaceLabel fields[] = {
        FIELD(date,10,5,158,FONT_SMALL,LEFT),
        FIELD(clock,0,0,195,FONT_TIME,LEFT),
        FIELD(ampm,0,0,34,LABEL_FONT,LEFT),
        FIELD(seconds,207,253,39,FONT_SMALL,RIGHT),
        FIELD(pct,194,5,52,FONT_SMALL,RIGHT),
        FIELD(steps,109,293,137,FONT_STEPS,RIGHT),
        FIELD(heart,10,361,75,FONT_VALUE,LEFT),
        FIELD(stress,90,361,69,FONT_VALUE,LEFT),
        FIELD(distance,168,361,66,FONT_VALUE,LEFT),
        FIELD(unit,232,370,23,LOG_FONT,LEFT),
        FIELD(caption[0],10,298,93,LOG_FONT,LEFT),
        FIELD(caption[1],10,340,79,LOG_FONT,LEFT),
        FIELD(caption[2],90,340,79,LOG_FONT,LEFT),
        FIELD(caption[3],168,340,79,LOG_FONT,LEFT),
    };
#undef FIELD
    _Static_assert(sizeof(Face)<=65535,"Face label offsets must fit in u16");
    for (unsigned i=0;i<sizeof fields/sizeof *fields;i++) {
        const FaceLabel *field=&fields[i];
        if (field->slot==__builtin_offsetof(Face,pct)) {
            s->battery = frame_box(root, 0, 7, 19, 11, WHITE_INK, 1);
            s->bat_cap = mk_box(root, 0, 10, 3, 5, 0, WHITE_INK);
            s->bat_fill = mk_box(s->battery, 1, 1, 1, 7, 0, WHITE_INK);
        }
        lv_obj_t **slot=(lv_obj_t **)((u8 *)s+field->slot);
        *slot=mk_text(root,field->x,field->y,field->width,fonts[field->font],
                      field->font==LOG_FONT?MUTED:WHITE_INK,field->align,slot==&s->unit?"km":"");
    }
    s->rule = mk_box(root, 14, 233, 228, 1, 0, WHITE_INK);
    s->logtitle = mk_text(root, 15, 245, 80, F_LABEL, WHITE_INK, ALIGN_LEFT, "VOX");
    s->voxhdr = mk_text(root, 143, 12, 98, F_LABEL, MUTED, ALIGN_RIGHT, "");
    for (int r=0; r<ROWS; r++) s->row[r] = mk_text(root, 11, 47+23*r, TX_LINE_W + TX_CW_ASCII, F_VOX, WHITE_INK, ALIGN_LEFT, "");
    s->big = mk_text(root, 8, 287, 116, F_CLOCK2, 0xffff, ALIGN_CENTER, "");
    s->sub = mk_text(root, 8, 322, 116, F_LABEL, 0xffff, ALIGN_CENTER, "");
    for (int i = 0; i < 2; i++) {
        s->key[i] = frame_box(root, 129 + 58 * i, 296, 54, 42, C_BRASS, 1); set_bg_color(s->key[i], C_KEYBG);
        s->key_lab[i] = mk_text(s->key[i], 0, 12, 54, F_TAB, 0xffff, ALIGN_CENTER, "");
        lv_obj_add_event_cb(s->key[i], on_key, 0, s);
    }
    lv_obj_add_event_cb(s->date, on_mode_title, 4, s); /* LV_EVENT_SHORT_CLICKED, excludes holds */
    lv_obj_add_flag(s->logtitle, FL_CLICKABLE);
    lv_obj_add_event_cb(s->logtitle, on_mode_title, EV_SHORT_CLICKED, s);   /* a hold opens RITES (home.c) */
    s->fx = lv_img_create(root); lv_obj_set_pos(s->fx, 0, 0); show(s->fx, 0);   /* last: on top of everything */

    apply_theme(s); place_clock(s); show_mode(s);
    scan_notices(s, 0);
    if (s->now < FX_BOOT_UNTIL) fx_start(s, 'b', FX_BOOT, FX_BOOT_MS);
    s->spin_t = s->now;
    s->status_t = s->now - STATUS_MS;
    s->spin_timer = lv_timer_create(spin_tick, SPIN_MS, s);
    wm_set_screen_off_disabled(s->keep_on);
    s->timer = lv_timer_create(tick, TICK_MS, s);
    s->ch_timer = lv_timer_create(chrono_tick, 1000, s);
    if (s->ch_timer) lv_timer_pause(s->ch_timer);
    render(s);
    return s;
}
/* the face is shown (on) or hidden / the screen goes off (off): the timer runs only while it is seen */
static void face_run(Face *s, int on) {
    if (!s || !s->timer) return;
    if (on) { s->now = lv_tick_get(); s->spin_t = s->now; lv_timer_resume(s->timer); if (s->spin_timer) lv_timer_resume(s->spin_timer); wm_set_screen_off_disabled(s->keep_on); }
    else { s->helmet_held = 0; lv_timer_pause(s->timer); if (s->spin_timer) lv_timer_pause(s->spin_timer); if (s->dirty) settings_save(s); wm_set_screen_off_disabled(0); }
}
/* the face comes back to the screen: the RITES menu may have changed the settings; refresh the status values */
static void face_enter(Face *s) {
    if (!s) return;
    u8 th = s->theme; settings_load(s);
    wm_set_screen_off_disabled(s->keep_on);
    s->now = lv_tick_get();
    if (th != s->theme) { apply_theme(s); show_mode(s); }
    scan_notices(s, 1);
    place_clock(s); s->status_t = s->now - STATUS_MS; render(s);
}
static void face_destroy(Face *s) {
    if (!s) return;
    wm_set_screen_off_disabled(0);
    if (s->spin_timer) lv_timer_del(s->spin_timer);
    if (s->timer) lv_timer_del(s->timer);
    if (s->ch_timer) lv_timer_del(s->ch_timer);
    if (s->dirty) settings_save(s);
    while (s->groups) { NoticeGroup *next = s->groups->next; app_free(s->groups); s->groups = next; }
    if (s->rec) app_free(s->rec);
    hg_close(&s->hg);
    font_drop(s->digits,4);
    app_free(s);
}
