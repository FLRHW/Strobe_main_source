/* Read-only host tool: use the exact firmware decoder and journal scan.
 * File begins at 0x0800d000, contains at least two 2 KiB pages. */
#include <stdio.h>
#include <assert.h>
#include "e26_journal.h"
static uint8_t pages[4096];
static bool read_slot(void *ctx,unsigned page,unsigned slot,E26Record *r){
    (void)ctx;
    if(page>1||slot>=E26_SLOTS)return false;
    memcpy(r,pages+2048u*page+sizeof *r*slot,sizeof *r);
    return true;
}
static bool summarise(void){
    E26Journal j;E26Snapshot selected;
    bool valid=e26_scan_journal(&j,&selected,read_slot,0);
    for(unsigned p=0;p<2;p++){
        unsigned committed=0,nonblank=0;uint32_t lo=UINT32_MAX,hi=0;
        for(unsigned s=0;s<E26_SLOTS;s++){
            E26Record r;E26Snapshot x;
            if(!read_slot(0,p,s,&r))return false;
            if(e26_blank(&r))continue;
            nonblank++;
            if(!e26_decode(&r,&x))continue;
            committed++;if(x.seq<lo)lo=x.seq;if(x.seq>hi)hi=x.seq;
        }
        printf("page %u (0x%08x): nonblank=%u committed=%u next=%u seq_min=%u seq_max=%u\n",
               p,0x0800d000u+2048u*p,nonblank,committed,j.next[p],committed?lo:0u,hi);
    }
    if(!valid){puts("No valid E26/E27 journal snapshot");return false;}
    printf("selected page=%u sequence=%u valid_limits=%u cap_uF=%u calibration_generation=%u calibration_mask=%u energy_mJ=%u power_dW=%u policy=%u\n",
        j.page,j.seq,(unsigned)selected.valid,selected.config.cap,selected.config.generation,selected.config.mask,
        selected.limits.energy_mj,selected.limits.power_dw,selected.limits.policy);
    return true;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--self-test")){
        memset(pages,0xff,sizeof pages);
        E26Snapshot x={.seq=12,.config={.cap=5},.limits={10000,1000,0,0,0},.valid=true};
        E26Record r;assert(e26_encode(&r,&x));memcpy(pages+11*sizeof r,&r,sizeof r);
        x.seq=13;assert(e26_encode(&r,&x));memcpy(pages+2048,&r,sizeof r);
        x.seq=14;assert(e26_encode(&r,&x));memcpy(pages+2048+sizeof r,&r,8); /* torn */
        E26Journal j;E26Snapshot y;assert(e26_scan_journal(&j,&y,read_slot,0)&&j.page==1&&j.seq==13&&j.next[1]==2);
        assert(summarise());puts("E28 flash dump scanner self-test PASS");return 0;
    }
    if(argc!=2){fprintf(stderr,"Usage: %s dump.bin (starts at 0x0800d000; >=4096 bytes)\n",argv[0]);return 2;}
    FILE *f=fopen(argv[1],"rb");if(!f){perror(argv[1]);return 2;}
    size_t n=fread(pages,1,sizeof pages,f);fclose(f);
    if(n!=sizeof pages){fprintf(stderr,"Expected at least 4096 bytes\n");return 2;}
    return summarise()?0:1;
}
