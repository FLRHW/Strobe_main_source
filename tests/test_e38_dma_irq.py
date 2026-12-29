"""Compile production DMA IRQ handler with a mocked register/flag interface.

The mock injects a different flag between ISR read and IFCR write to verify
that the handler does not clear a newly arrived event. This is not a silicon
timing simulation.
"""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
src=(root/"Core/Inc/e05b_dma.h").read_text()
handler=src[src.index("static inline void link_rx_handle_irq"):src.index("static inline uint32_t link_rx_available")]
preamble=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "e27_dma_epoch.h"
#define DMA_ISR_HTIF4 (1u<<14)
#define DMA_ISR_TCIF4 (1u<<13)
#define DMA_ISR_TEIF4 (1u<<15)
#define GIF4 (1u<<12)
#define OTHER (1u<<8)
static volatile uint32_t link_rx_halves,link_rx_dma_bad,link_dma_cause,link_dma_counts[4];
static struct {uint32_t ISR,IFCR;} regs;
static unsigned accesses,barriers;
static uint32_t late;
static void *reg_access(void){
    ++accesses;
    if(accesses==2)regs.ISR|=late;
    return &regs;
}
typedef struct {uint32_t ISR,IFCR;} Regs;
#define DMA1 ((Regs *)reg_access())
static void __DSB(void){
    ++barriers;
    assert(!(regs.IFCR&GIF4));
    regs.ISR&=~regs.IFCR; /* model write-one-to-clear */
}
'''
# Avoid aliasing through incompatible structs.
preamble=preamble.replace("static struct {uint32_t ISR,IFCR;} regs;","typedef struct {uint32_t ISR,IFCR;} Regs;\nstatic Regs regs;").replace("typedef struct {uint32_t ISR,IFCR;} Regs;\n#define DMA1","#define DMA1")
tests=r'''
static void fire(uint32_t flags,uint32_t arriving){
    regs.ISR=flags|OTHER;regs.IFCR=0;late=arriving;accesses=barriers=0;
    link_rx_handle_irq();
    assert(accesses==(flags?2u:1u));
    assert(barriers==1&&regs.IFCR==flags);
    assert(regs.ISR==(OTHER|arriving));
}
int main(void){
    for(unsigned i=0;i<10000;++i){
        uint32_t epoch=link_rx_halves;
        fire(0,0);
        assert(link_rx_halves==epoch&&!link_rx_dma_bad&&!link_dma_cause);
        fire((epoch&1u)?DMA_ISR_TCIF4:DMA_ISR_HTIF4,0);
        assert(link_rx_halves==epoch+1);
    }
    assert(link_dma_counts[1]==10000);
    fire(DMA_ISR_HTIF4,DMA_ISR_TCIF4);
    assert(link_rx_halves==10001&&!link_rx_dma_bad);
    fire(DMA_ISR_TCIF4,0);
    assert(link_rx_halves==10002&&!link_rx_dma_bad);
    /* Both flags, wrong phase, and transfer errors must remain fatal. */
    fire(DMA_ISR_TCIF4,0);
    fire(DMA_ISR_HTIF4|DMA_ISR_TCIF4,0);
    fire(DMA_ISR_TEIF4|DMA_ISR_HTIF4,0);
    assert(link_rx_halves==10002&&link_rx_dma_bad==3&&link_dma_cause==13);
    assert(link_dma_counts[0]==1&&link_dma_counts[2]==1&&link_dma_counts[3]==1);
    fire(0,0);
    assert(link_rx_dma_bad==3&&link_dma_cause==13&&link_dma_counts[1]==10001);
    /* Wrap does not affect phase handling. */
    link_rx_halves=UINT32_MAX;
    fire(DMA_ISR_TCIF4,0);
    assert(link_rx_halves==0);
    fire(DMA_ISR_HTIF4,0);
    assert(link_rx_halves==1);
    puts("E38 production DMA IRQ: empty, late flags, phase, TE, both, wrap PASS");
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"test.c";p.write_text(preamble+handler+tests)
    exe=Path(d)/"test"
    subprocess.run(["gcc","-O2","-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                    "-fsanitize=undefined","-I",str(root/"Core/Inc"),str(p),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
