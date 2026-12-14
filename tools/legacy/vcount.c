#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int frames=atoi(argv[3]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);t900_cpu*c=ngpc_cpu();
 for(int f=0;f<frames;f++){for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);}
  if(f==1500||f==1520||f==1600||f==1800||f==2200){printf("f%d pc=%06X wd=%llu irq=%llu\n",f,c->pc,(unsigned long long)ngpc_stat(4),(unsigned long long)ngpc_stat(1));}}
 for(int v=0x20;v<=0x84;v+=4){unsigned long long n=ngpc_vector_count(v);if(n)printf("vec %02X: %llu\n",v,n);}
 return 0;}
