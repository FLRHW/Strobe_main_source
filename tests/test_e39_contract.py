"""Exercise the actual Main HELLO admission/rejection branch with a mock."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
src=(root/"Core/Src/main.c").read_text()
a=src.index("    if(op==E10_HELLO){")
b=src.index("        if(fault)return;",a)
body=src[a:b]+'        ++accepted; return;\n    }\n}'
test=r'''
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include "e39_contract.h"
enum {E10_HELLO=1,D_HELLO=1};
static struct {uint32_t peer;} ctl;
static unsigned lost,accepted;
static void lose_peer(uint32_t reason){assert(reason==D_HELLO);++lost;ctl.peer=0;}
static bool e05_zero(const uint8_t *p,unsigned n){while(n--)if(*p++)return false;return true;}
static void hello(uint32_t op,uint32_t arg,const uint8_t *p){
'''+body+r'''
int main(void){
    uint8_t p[64]={0};
    hello(E10_HELLO,0,p);assert(!accepted&&!lost);
    hello(E10_HELLO,E39_CONTRACT+1,p);assert(!accepted&&!lost);
    ctl.peer=1;hello(E10_HELLO,0,p);assert(!accepted&&lost==1&&!ctl.peer);
    p[63]=1;hello(E10_HELLO,E39_CONTRACT,p);assert(!accepted);
    p[63]=0;hello(E10_HELLO,E39_CONTRACT,p);assert(accepted==1);
    assert(e39_compatible(E39_CONTRACT,255));
    assert(!e39_compatible(E39_CONTRACT,254));
    puts("E39 actual HELLO gate and compatibility PASS");
}
'''
assert 'e10_hello(&ctl,peer,id)' in src[a:src.index('if(peer!=ctl.peer',a)]
assert 'reset_csr|(E39_CONTRACT<<16)' in src
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"t.c";p.write_text(test);exe=Path(d)/"t"
    subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror","-I",str(root/"Core/Inc"),str(p),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
