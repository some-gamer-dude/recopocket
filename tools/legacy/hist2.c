#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
uint8_t bus_r8(uint32_t a);
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int f0=atoi(argv[3]),f1=atoi(argv[4]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);t900_cpu*c=ngpc_cpu();static uint32_t h[1<<24];
 for(int f=0;f<f1;f++)for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);
  if(f<f0){ngpc_run(LINE_FC);continue;}
  uint64_t st=ngpc_fc();while(ngpc_fc()-st<LINE_FC){h[c->pc&0xFFFFFF]++;ngpc_run(1);}}
 for(int k=0;k<40;k++){uint32_t b=0,bi=0;for(uint32_t i=0;i<(1u<<24);i++)if(h[i]>b){b=h[i];bi=i;}if(!b)break;printf("%06X %u\n",bi,b);h[bi]=0;}
 return 0;}
