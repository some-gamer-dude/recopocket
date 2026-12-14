#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
uint8_t bus_r8(uint32_t a);
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);uint8_t*io=ngpc_io();t900_cpu*c=ngpc_cpu();
 for(int f=0;f<1790;f++)for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);
  if(f==1765&&s==10){printf("f1765 CLKGEAR(0x80)=%02X INTE regs 70..7A:",bus_r8(0x80));for(int i=0x70;i<=0x7A;i++)printf(" %02X",bus_r8(i));printf(" | DMA0V..3V(7C-7F)=%02X %02X %02X %02X | pc=%06X iff=%d\n",bus_r8(0x7C),bus_r8(0x7D),bus_r8(0x7E),bus_r8(0x7F),c->pc,c->iff);}}
 return 0;}
