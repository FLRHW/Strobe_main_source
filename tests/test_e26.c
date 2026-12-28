#include <assert.h>
#include <stdio.h>
#include "e26_tx.h"
#include "e26_journal.h"
typedef struct {E26Record p[2][E26_SLOTS];int budget;} Flash;
static bool rd(void *v,unsigned p,unsigned s,E26Record *r){*r=((Flash*)v)->p[p][s];return true;}
static bool op(Flash *f){if(!f->budget)return false;if(f->budget>0)--f->budget;return true;}
static bool erase(void *v,unsigned p){
    Flash *f=v;
    /* Simulate interruption after any erased doubleword, including midpage. */
    for(unsigned s=0;s<E26_SLOTS;++s)for(unsigned i=0;i<E26_WORDS;i+=2){
        if(!op(f))return false;
        f->p[p][s].w[i]=f->p[p][s].w[i+1]=UINT32_MAX;
    }
    return true;
}
static bool wr(void *v,unsigned p,unsigned s,const E26Record *r){
    Flash *f=v;
    for(unsigned i=0;i<E26_WORDS;i+=2){
        if(!op(f)){f->p[p][s].w[i]=r->w[i];return false;}
        assert(f->p[p][s].w[i]==UINT32_MAX&&f->p[p][s].w[i+1]==UINT32_MAX);
        f->p[p][s].w[i]=r->w[i];f->p[p][s].w[i+1]=r->w[i+1];
    }
    return true;
}
static E26Snapshot snapshot(unsigned cap){
    E26Snapshot x={.config={.cap=cap},.limits={10000,500,3,0,0},.valid=true};
    return x;
}
static void interruptions(Flash old,unsigned oldcap,unsigned target){
    for(unsigned b=0;b<=E26_SLOTS*E26_WORDS/2+E26_WORDS/2;++b){
        Flash f=old;f.budget=(int)b;
        E26Journal j;E26Snapshot x;
        assert(e26_scan_journal(&j,&x,rd,&f)&&x.config.cap==oldcap);
        x.config.cap=target;
        bool ok=e26_append(&j,&x,rd,erase,wr,&f);
        E26Snapshot got;assert(e26_scan_journal(&j,&got,rd,&f));
        assert(got.config.cap==(ok?target:oldcap));
        assert(got.config.generation==0&&got.valid&&got.limits.energy_mj==10000);
        f.budget=-1;x=got;x.config.cap=target;
        assert(e26_append(&j,&x,rd,erase,wr,&f));
        assert(e26_scan_journal(&j,&got,rd,&f)&&got.config.cap==target);
    }
}
int main(void){
    E26Arbiter a={0};unsigned counts[4]={0};
    for(unsigned i=0;i<1000;++i)++counts[e26_pick(&a,true,true,true,false)];
    assert(counts[0]==400&&counts[1]==400&&counts[2]==200);
    assert(e26_pick(&a,false,false,false,false)==E26_EMPTY);
    assert(!e26_room(8,0,8,1)&&e26_room(8,3,8,3));
    assert(e26_room(1,UINT32_MAX,8,6)&&!e26_room(1,UINT32_MAX,8,7));
    /* simultaneous high burst plus pulse queue is independent; pulse and
     * controls each advance even while wave remains continually pending. */
    unsigned control=8,pulse=8,wave=16;
    for(unsigned i=0;i<32;++i){
        unsigned k=e26_pick(&a,control!=0,pulse!=0,wave!=0,false);
        if(k==0)--control;else if(k==1)--pulse;else if(k==2)--wave;
    }
    assert(!control&&!pulse&&!wave);
    Flash f;memset(&f,255,sizeof f);f.budget=-1;
    E26Journal j;E26Snapshot x;
    assert(!e26_scan_journal(&j,&x,rd,&f));
    /* Legacy page may already be full. Initial snapshot must only write
     * page zero, even after an interrupted first migration. */
    memset(f.p[1],0x55,sizeof f.p[1]);
    Flash legacy=f;
    for(unsigned b=0;b<E26_WORDS/2;++b){
        Flash g=legacy;g.budget=(int)b;x=snapshot(400);
        assert(!e26_scan_journal(&j,&x,rd,&g));
        assert(!e26_append(&j,&x,rd,erase,wr,&g));
        assert(!memcmp(g.p[1],legacy.p[1],sizeof g.p[1]));
        assert(!e26_scan_journal(&j,&x,rd,&g));
        g.budget=-1;x=snapshot(400);
        assert(e26_append(&j,&x,rd,erase,wr,&g));
        assert(e26_scan_journal(&j,&x,rd,&g)&&x.config.cap==400);
    }
    assert(!e26_scan_journal(&j,&x,rd,&f));
    x=snapshot(400);assert(e26_append(&j,&x,rd,erase,wr,&f));
    interruptions(f,400,401);  /* append torn at any doubleword */
    for(unsigned i=1;i<E26_SLOTS;++i){x.config.cap=400+i;assert(e26_append(&j,&x,rd,erase,wr,&f));}
    interruptions(f,400+E26_SLOTS-1,1000); /* rollover 0 -> 1 */
    for(unsigned i=0;i<E26_SLOTS;++i){x.config.cap=1000+i;assert(e26_append(&j,&x,rd,erase,wr,&f));}
    interruptions(f,1000+E26_SLOTS-1,2000); /* rollover 1 -> 0 with old records */
    for(unsigned i=0;i<100;++i){x.config.cap=2000+i;assert(e26_append(&j,&x,rd,erase,wr,&f));}
    assert(e26_scan_journal(&j,&x,rd,&f)&&x.config.cap==2099);
    /* Preserve real calibration generation + independent changes. */
    x.config.generation=7;x.config.mask=1;
    assert(e13_add(&x.config.fit[0],0,0)&&e13_add(&x.config.fit[0],1000000,100000));
    assert(e26_append(&j,&x,rd,erase,wr,&f));
    x.limits.power_dw=999;assert(e26_append(&j,&x,rd,erase,wr,&f));
    assert(e26_scan_journal(&j,&x,rd,&f)&&x.config.generation==7&&x.config.mask==1&&x.config.cap==2099&&x.limits.power_dw==999);
    puts("E26 independent queues and journal interruption/rollover PASS");
}
