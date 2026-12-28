#ifndef E26_JOURNAL_H
#define E26_JOURNAL_H
#include "e13_cal.h"
#include "e25_limits.h"
/* One committed snapshot of independent settings; old page is retained
 * until the next rollover. The final doubleword contains CRC + commit. */
#define E26_MAGIC 0x4532364au
#define E26_COMMIT 0x26c04d17u
#define E26_WORDS 40u
#define E26_SLOTS (2048u/(E26_WORDS*4u))
typedef struct {uint32_t w[E26_WORDS];} E26Record;
typedef struct {uint32_t seq; E13Config config; E25Settings limits; bool valid;} E26Snapshot;
typedef struct {uint32_t next[2],page,seq;} E26Journal;
typedef bool (*E26Read)(void *,unsigned,unsigned,E26Record *);
typedef bool (*E26Erase)(void *,unsigned);
typedef bool (*E26Write)(void *,unsigned,unsigned,const E26Record *);
static inline bool e26_encode(E26Record *r,const E26Snapshot *x){
    E13Record cal; E13Config c=x->config;
    if(!x->seq||!e25_settings_valid(x->limits)||(!c.generation&&c.mask))return false;
    if(!c.generation)c.generation=1;
    if(!e13_encode(&cal,&c))return false;
    r->w[0]=E26_MAGIC;r->w[1]=x->seq;
    memcpy(r->w+2,cal.word,sizeof cal);
    r->w[34]=x->limits.energy_mj;r->w[35]=x->limits.power_dw;r->w[36]=e30_col_pack(x->limits);
    r->w[37]=(x->valid?1u:0u)|(x->config.generation?2u:0u)|(x->limits.blank_us<<2);
    r->w[38]=e11_crc(r->w,38);r->w[39]=E26_COMMIT;return true;
}
static inline bool e26_decode(const E26Record *r,E26Snapshot *x){
    if(r->w[0]!=E26_MAGIC||!r->w[1]||r->w[39]!=E26_COMMIT||
       r->w[38]!=e11_crc(r->w,38))return false;
    E13Record cal;memcpy(cal.word,r->w+2,sizeof cal);
    E26Snapshot t={.seq=r->w[1],.limits=e30_col_unpack(r->w[34],r->w[35],r->w[36],r->w[37]>>2),.valid=(r->w[37]&1u)!=0};
    /* Decode old E29 snapshots without falling back to stale calibration.
     * A formerly legal oversized setting requires explicit user save. */
    if(t.limits.col_dv>10000u||t.limits.blank_us>999999u)return false;
    if(t.limits.col_dv>E30_COL_MAX_DV){t.limits.col_dv=E30_COL_MAX_DV;t.valid=false;}
    if(t.limits.blank_us>E30_BLANK_MAX_US){t.limits.blank_us=E30_BLANK_MAX_US;t.valid=false;}
    if(!e13_decode(&cal,&t.config)||!e25_settings_valid(t.limits))return false;
    if(!(r->w[37]&2u)){if(t.config.generation!=1u||t.config.mask)return false;t.config.generation=0;}
    *x=t;return true;
}
static inline bool e26_blank(const E26Record *r){
    for(unsigned i=0;i<E26_WORDS;++i)if(r->w[i]!=UINT32_MAX)return false;
    return true;
}
static inline bool e26_scan_journal(E26Journal *j,E26Snapshot *x,E26Read read,void *ctx){
    *j=(E26Journal){0};
    for(unsigned page=0;page<2;++page)for(unsigned slot=0;slot<E26_SLOTS;++slot){
        E26Record r;E26Snapshot t;
        bool ok=read(ctx,page,slot,&r);
        if(ok&&e26_blank(&r))continue;
        j->next[page]=slot+1u;
        if(ok&&e26_decode(&r,&t)&&t.seq>j->seq){j->seq=t.seq;j->page=page;*x=t;}
    }
    return j->seq!=0;
}
static inline bool e26_append(E26Journal *j,E26Snapshot *x,E26Read read,E26Erase erase,E26Write write,void *ctx){
    if(j->seq==UINT32_MAX)return false;
    E26Record rec,back; E26Snapshot verified;
    x->seq=j->seq+1u;
    if(!e26_encode(&rec,x))return false;
    unsigned page=j->page,slot=j->next[page];
    /* During first migration page 0 is dedicated new flash; never erase
     * the legacy page (page 1) before a committed snapshot exists. */
    if(slot>=E26_SLOTS){
        page=j->seq?page^1u:0u;
        if(!erase(ctx,page))return false;
        j->next[page]=slot=0;
    }
    if(!read(ctx,page,slot,&back)||!e26_blank(&back))return false;
    j->next[page]=slot+1u;
    if(!write(ctx,page,slot,&rec)||!read(ctx,page,slot,&back)||
       memcmp(&rec,&back,sizeof rec)||!e26_decode(&back,&verified))return false;
    j->page=page;j->seq=x->seq;return true;
}
#endif
