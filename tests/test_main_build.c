/* Baseline smoke test only; protocol tests will be added before integration. */
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
int main(void) { assert(sizeof(uint32_t)==4); puts("Native baseline smoke test passed"); return 0; }
