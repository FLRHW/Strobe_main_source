"""Compile the actual inhibited debug watchdog admission predicate."""
from pathlib import Path
import re, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
src=(root/"Core/Src/main.c").read_text()
section=src[src.index("#ifdef DEBUG\n    else if(op==44u)"):src.index("    else if(op==E10_DISARM)")]
assert section.rstrip().endswith("#endif")
predicate=re.search(r"if\(arg==(.+?)\)\{\n            e15_revoke",section,re.S)[1]
assert "__disable_irq();" in section and "for(;;){__NOP();}" in section
assert "watchdog_kick" not in section and "NVIC_SystemReset" not in section
test=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
enum { E10_INHIBITED=1 };
static struct {unsigned state;} ctl={1};
static struct {unsigned token;bool calibration;} arm;
static struct {unsigned pending;} shadow;
static unsigned cal_wait,outen;
static bool safe=true;
static bool watchdog_safe(void){return safe;}
static bool e05_zero(const uint8_t *x,unsigned n){while(n--)if(*x++)return false;return true;}
static bool allowed(uint32_t arg,const uint8_t *p){return arg==PREDICATE;}
int main(void){
    uint8_t p[64]={0};
    assert(allowed(0x57444737u,p));
    assert(!allowed(0,p));p[63]=1;assert(!allowed(0x57444737u,p));p[63]=0;
    for(unsigned i=0;i<6;++i){ctl.state=i;assert(allowed(0x57444737u,p)==(i==1));}
    ctl.state=1;
    arm.token=1;assert(!allowed(0x57444737u,p));arm.token=0;
    arm.calibration=true;assert(!allowed(0x57444737u,p));arm.calibration=false;
    cal_wait=1;assert(!allowed(0x57444737u,p));cal_wait=0;
    shadow.pending=1;assert(!allowed(0x57444737u,p));shadow.pending=0;
    outen=1;assert(!allowed(0x57444737u,p));outen=0;
    safe=false;assert(!allowed(0x57444737u,p));safe=true;
    assert(allowed(0x57444737u,p));puts("E37 actual debug-only watchdog gate PASS");
}
'''.replace("PREDICATE",predicate)
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"test.c";p.write_text(test);exe=Path(d)/"test"
    subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror",str(p),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
