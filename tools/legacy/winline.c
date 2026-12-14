#include <string.h>
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
uint8_t bus_r8(uint32_t a);
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
#define R(a) bus_r8(0x8000+(a))
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int fe=atoi(argv[3]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);
 int fr_chg=0,nfr=0,mx=0;int ex=0;char exs[200]="";
 for(int f=0;f<=fe;f++){unsigned pv[4]={0};int ch=0,first=1;
  for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);
   if(f>=1500&&s<152){unsigned v[4]={R(2),R(3),R(4),R(5)};if(!first&&memcmp(v,pv,sizeof v)){ch++;if(!ex){ex=1;sprintf(exs,"f%d line%d %u,%u,%u,%u -> %u,%u,%u,%u",f,s,pv[0],pv[1],pv[2],pv[3],v[0],v[1],v[2],v[3]);}}memcpy(pv,v,sizeof v);first=0;}}
  if(f>=1500){nfr++;if(ch){fr_chg++;if(ch>mx)mx=ch;}}}
 printf("%d %d %d %s\n",fr_chg,nfr,mx,exs);return 0;}
