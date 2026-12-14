#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int unit=atoi(argv[3]);int f0=atoi(argv[4]),f1=atoi(argv[5]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);ngpc_set_prescale_unit(unit);z80_cpu*z=ngpc_z80();
 int in=0;uint64_t ent=0,prev_cyc=0,start=0;unsigned n=0;uint64_t tot=0,mn=~0ull,mx=0;unsigned entries=0;int started=0;uint8_t pi=1;
 for(int f=0;f<f1;f++)for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);
  if(f<f0){ngpc_run(LINE_FC);continue;}
  for(int k=0;k<129;k++){ngpc_run(4);
   if(!started){start=z->cycles;started=1;}
   if(!in&&pi&&!z->iff1&&z->pc>=0x38&&z->pc<0x40){in=1;ent=z->cycles;entries++;}
   else if(in&&z->iff1){in=0;uint64_t d=z->cycles-ent;tot+=d;n++;if(d<mn)mn=d;if(d>mx)mx=d;}
   pi=z->iff1;}}
 uint64_t total=z->cycles-start;
 printf("unit=%d z80 cycles run=%llu isr entries=%u completed=%u  ISR T-states min=%llu avg=%.0f max=%llu  ISR share=%.1f%%  entries/frame=%.2f\n",unit,(unsigned long long)total,entries,n,(unsigned long long)(n?mn:0),n?(double)tot/n:0.0,(unsigned long long)mx,total?100.0*tot/total:0.0,(double)entries/(f1-f0));
 return 0;}
