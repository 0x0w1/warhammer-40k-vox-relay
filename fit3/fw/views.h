/* SPDX-License-Identifier: GPL-3.0-or-later
 * A single immutable build of the AZA3 window views. Both the digest and
 * entry points live in main flash, never in the file they authenticate. */
typedef struct { u32 length, count, app, system, packed, gap, digest[8]; } ViewInfo;
__attribute__((section(".view_info"),used)) const volatile ViewInfo DW_VIEWS = {0};
typedef u32 (*ViewEntry)(u32 screen,u32 kind);

/* SHA-256 (FIPS 180-4). Hash the complete allocation before relocation.
 * Use a rolling 16-word schedule to keep stack usage bounded. */
static u32 rotate_right(u32 x, int n) { return (x>>n)|(x<<(32-n)); }
static int view_matches(u8 *data,u32 size) {
    static const u32 k[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    u32 hash[]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    u32 padded=(size+72)&~63u;
    fill8(data+size,0,padded-size);
    data[size]=128;
    *(u32 *)(data+padded-4)=__builtin_bswap32(size*8);
    for(u32 pos=0;pos<padded;pos+=64) {
        u32 w[16];
        u32 a=hash[0],b=hash[1],c=hash[2],d=hash[3],e=hash[4],f=hash[5],g=hash[6],h=hash[7];
        for(int i=0;i<64;i++) {
            if(i<16) w[i]=__builtin_bswap32(((u32 *)(data+pos))[i]);
            else {
                u32 x=w[(i-15)&15],y=w[(i-2)&15];
                w[i&15]+=w[(i-7)&15]+(rotate_right(x,7)^rotate_right(x,18)^(x>>3))
                                    +(rotate_right(y,17)^rotate_right(y,19)^(y>>10));
            }
            u32 t=h+(rotate_right(e,6)^rotate_right(e,11)^rotate_right(e,25))
                  +((e&f)^(~e&g))+k[i]+w[i&15];
            u32 m=(rotate_right(a,2)^rotate_right(a,13)^rotate_right(a,22))+((a&b)^(a&c)^(b&c));
            h=g; g=f; f=e; e=d+t; d=c; c=b; b=a; a=t+m;
        }
        hash[0]+=a; hash[1]+=b; hash[2]+=c; hash[3]+=d;
        hash[4]+=e; hash[5]+=f; hash[6]+=g; hash[7]+=h;
    }
    for(int i=0;i<8;i++) if(__builtin_bswap32(hash[i])!=DW_VIEWS.digest[i]) return 0;
    return 1;
}

/* All UI constructors run on the GUI thread. Keep one copy until reset:
 * timers, deletion events and overlapping windows can all refer to it.
 * Preserve the two stock bits in the existing boot word. */
static u8 *view_load(void) {
    u32 word=boot_word();
    if(cached_views(word)) return (u8 *)((word&~7u)^VIEW_TAG);
    u32 length=DW_VIEWS.length,count=DW_VIEWS.count;
    if(!length || (length&3) || length>32768 || count>length/4) return 0;
    u32 file[4],size=length+2*count,got=0;
    if(lv_fs_open(file,IMG_DIR "views.bin",2)) return 0;
    u32 packed=DW_VIEWS.packed,gap=DW_VIEWS.gap;
    u8 *img=app_malloc(gap+((packed+72)&~63u));
    int ok=img && !((u32)img&7) && cached_views(((u32)img^VIEW_TAG)|4) &&
           !lv_fs_read(file,img+gap,packed,&got) && got==packed;
    lv_fs_close(file);
    if(!ok || !view_matches(img+gap,packed) ||
       !unpack_block(img,size,img+gap,packed)) goto fail;
    /* Inverse of view_branches. Restore instructions and literal data
       before relocating pointers. The offset table is never filtered. */
    u16 *words=(u16 *)img;
    for (u32 i=0;i+1<length/2;i++) {
        u32 a=words[i],b=words[i+1];
        if ((a&0xf800)==0xf000 && (b&0xf800)==0xf800) {
            u32 v=((a<<11)|(b&2047))-i;
            words[i]=0xf000|((v>>11)&2047);
            words[i+1]=0xf800|(v&2047);
        }
    }
    const u16 *offset=(const u16 *)(img+length);
    for(u32 i=0;i<count;i++) {
        u32 at=offset[i];
        if((at&3) || at>=length || (i && at<=offset[i-1])) goto fail;
        u32 *ptr=(u32 *)(img+at);
        if(*ptr-0x40000000u>=length) goto fail;
        *ptr+=((u32)img-0x40000000u);
    }
    __asm__ volatile("dsb\n isb" ::: "memory");
    BOOT_WORD=((u32)img^VIEW_TAG)|4|(word&3);
    return img;
fail:
    if(img) app_free(img);
    return 0;
}
static u32 view_open(u32 screen,u32 kind,u32 entry) {
    if(!screen || is_stock(BOOT_HOME_STOCK|BOOT_MENU_STOCK) || entry>=DW_VIEWS.length) return screen;
    u8 *base=view_load();
    if(!base) return screen;
    ViewEntry create=(ViewEntry)((u32)(base+entry)|1u);
    return create(screen,kind);
}
__attribute__((used)) static u32 view_system(u32 screen,u32 kind) {
    return view_open(screen,kind,DW_VIEWS.system);
}
__attribute__((used)) static u32 view_app(u32 screen,u32 kind) {
    return view_open(screen,kind,DW_VIEWS.app);
}
