/* Reads hex byte strings (one per line) from stdin, decodes each at 0x1000, prints decoded fields. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "t900.h"
static uint8_t m[64];
uint8_t bus_r8(uint32_t a){return 0;} uint16_t bus_r16(uint32_t a){return 0;} uint32_t bus_r32(uint32_t a){return 0;}
void bus_w8(uint32_t a,uint8_t v){} void bus_w16(uint32_t a,uint16_t v){} void bus_w32(uint32_t a,uint32_t v){}
uint8_t bus_fetch8(uint32_t a){ return (a>=0x1000 && a<0x1040) ? m[a-0x1000] : 0; }
void (*t900_swi1_hook)(t900_cpu*); void t900_on_halt(t900_cpu*c){}
static void od(const t900_opd *o){ printf(" %d,%d,%d,%d,%d,%d,%d,%d", o->kind,o->size,o->reg,o->mmode,o->mreg,o->mreg2,o->step,o->val); }
int main(void){
  char line[256];
  while (fgets(line,sizeof line,stdin)) {
    memset(m,0,sizeof m); int n=0; char *p=strtok(line," \r\n");
    while (p && n<48) { m[n++]=(uint8_t)strtoul(p,0,16); p=strtok(0," \r\n"); }
    t900_insn i; int ok=t900_decode(0x1000,&i);
    if(!ok){ printf("UNDEF\n"); continue; }
    printf("%s %d %d %d %d |", t900_op_name[i.op], i.size, i.len, i.cc, i.cycles); od(&i.a); printf(" |"); od(&i.b); printf("\n");
  }
}
