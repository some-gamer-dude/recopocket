#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int frames=atoi(argv[3]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);uint8_t*io=ngpc_io();uint8_t last[8]={0};
 for(int f=0;f<frames;f++)for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);
  if(f>1480){uint8_t v[8]={io[0x20],io[0x24],io[0x28],io[0x22],io[0x23],io[0x26],io[0x27],io[0x25]};
   int ch=0;for(int i=0;i<8;i++)if(v[i]!=last[i])ch=1; if(ch){printf("f%d TRUN=%02X T01MOD=%02X T23MOD=%02X TREG0=%02X TREG1=%02X TREG2=%02X TREG3=%02X\n",f,v[0],v[1],v[2],v[3],v[4],v[5],v[6]);for(int i=0;i<8;i++)last[i]=v[i];}}}
 return 0;}
