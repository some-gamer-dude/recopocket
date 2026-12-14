#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int unit=atoi(argv[3]);int f0=atoi(argv[4]),f1=atoi(argv[5]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);ngpc_set_prescale_unit(unit);z80_cpu*z=ngpc_z80();
 uint64_t samples=0,isr=0,halted=0; uint64_t c0=0,c1=0; uint32_t t3=0;
 for(int f=0;f<f1;f++)for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);
  if(f<f0){ngpc_run(LINE_FC);continue;}
  if(f==f0&&s==0)c0=z->cycles;
  for(int k=0;k<16;k++){ngpc_run(32);samples++;if(!z->iff1)isr++;if(z->halted)halted++;}}
 c1=z->cycles;
 printf("unit=%d z80 T-states/frame=%.0f (full rate 51200) samples iff1==0: %.1f%% halted: %.1f%% treg3=%02X t23mod=%02X trun=%02X tff3=%d\n",unit,(double)(c1-c0)/(f1-f0),100.0*isr/samples,100.0*halted/samples,ngpc_io()[0x27],ngpc_io()[0x28],ngpc_io()[0x20],ngpc_tff(3));
 return 0;}
