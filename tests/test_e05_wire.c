#define SW_E04_FAST_CRC 1
#define SW_E05_TYPES 1
#include "e05_wire.h"
#include <assert.h>
#include <stdio.h>
static uint16_t ring[SYNC_MIRROR][3],capt[E05_CAP_N][3],received[E05_CAP_N][3];
static void roundtrip(uint8_t type,uint8_t *p){
    uint8_t b[SW_MAX_WIRE];SWFrame f;
    uint8_t n=sw_encode(type,0x1234u,0xaabbccddu,0x12345678u,p,b);
    assert(n==sw_len(type)+16u&&b[n-1u]==0);
    assert(sw_decode(b,n-1u,&f)==SW_OK&&f.type==type&&f.seq==0x1234u&&f.uptime==0xaabbccddu);
    assert(memcmp(p,f.p,sw_len(type))==0&&e05_payload_valid(type,f.p));
    b[n-2u]^=1u;assert(sw_decode(b,n-1u,&f)!=SW_OK);
}
int main(void){
    assert(sw_len(SW_PULSE)==100&&sw_len(SW_WAVE)==104&&sw_len(SW_CAPTURE)==110);
    uint8_t p[SW_MAX_PAYLOAD]={0};
    p[0]=1;e05_pulse_put(p+4,0x12345678u,0x87654321u,1234,4095,2500,2300,2299,3700,0x123456789abull);
    assert(sw_get32(p+4)==0x12345678u&&sw_get32(p+8)==0x87654321u&&sw_get32(p+12)==1234);
    assert(sw_get16(p+16)==4095&&sw_get16(p+18)==2500&&sw_get16(p+20)==2300);
    assert(sw_get16(p+22)==2299&&sw_get16(p+24)==3700&&sw_get16(p+26)==1);
    assert(e05_get64(p+28)==0x123456789abull);
    roundtrip(SW_PULSE,p);p[99]=1;assert(!e05_payload_valid(SW_PULSE,p));
    p[99]=0;p[0]=4;assert(!e05_payload_valid(SW_PULSE,p));
    memset(p,0,sizeof p);sw_put32(p,0xfffffff0u);sw_put16(p+4,50);p[6]=16;
    for(unsigned k=0;k<16;++k){
        uint16_t v[3]={(uint16_t)k,(uint16_t)(4095u-k),0xabc};
        e05_scan_put(p+8+6u*k,v);
    }
    roundtrip(SW_WAVE,p);sw_put16(p+8,4096);assert(!e05_payload_valid(SW_WAVE,p));
    for(unsigned i=0;i<SYNC_MIRROR;++i)
        for(unsigned c=0;c<3;++c)ring[i][c]=(uint16_t)((i*131u+c*123u)&4095u);
    /* Anchor straddling ring wrap, exact oldest/newest safe limits. */
    uint32_t a=1020u;
    assert(!e05_copy_capture(capt,ring,31u,1200u));
    assert(!e05_copy_capture(capt,ring,a,a-E05_CAP_PRE+E05_CAP_N-1u));
    assert(!e05_copy_capture(capt,ring,a,a-E05_CAP_PRE+SYNC_MIRROR+1u));
    assert(e05_copy_capture(capt,ring,a,a-E05_CAP_PRE+E05_CAP_N));
    assert(e05_copy_capture(capt,ring,a,a-E05_CAP_PRE+SYNC_MIRROR));
    for(unsigned k=0;k<E05_CAP_N;++k)
        for(unsigned c=0;c<3;++c)assert(capt[k][c]==ring[(a-E05_CAP_PRE+k)&(SYNC_MIRROR-1u)][c]);
    unsigned frames=0;
    for(unsigned off=0;off<E05_CAP_N;){
        unsigned n=e05_capture_pack(p,1,7,a,1,off,capt);
        assert(n&&sw_get32(p)==1u&&sw_get32(p+4)==7u&&sw_get32(p+8)==a);
        assert(sw_get16(p+12)==off&&p[14]==n&&p[15]==1&&sw_get16(p+16)==32&&sw_get16(p+18)==128);
        roundtrip(SW_CAPTURE,p);
        for(unsigned k=0;k<n;++k)
            for(unsigned c=0;c<3;++c)received[off+k][c]=sw_get16(p+20+6u*k+2u*c);
        off+=n;++frames;
    }
    assert(frames==9&&memcmp(capt,received,sizeof capt)==0);
    p[14]=15;assert(!e05_payload_valid(SW_CAPTURE,p));
    assert(!e05_capture_pack(p,1,7,a,1,1,capt));
    assert(!e05_capture_pack(p,1,7,a,1,128,capt));
    puts("E05 typed frames, raw field offsets, capture ring wrap and reassembly PASS");
}
