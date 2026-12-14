#include "ngpc.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 uint8_t*r=ngpc_ram(); 
#define B(a) r[((a)-0x4000)&0x3FFF]
 int step=atoi(argv[3]), n=atoi(argv[4]);
 for(int f=0;f<n;f++){ for(int l=0;l<199;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0); ngpc_run(515);} 
  if(f%step==0){ printf("f%d:",f); uint32_t x=0x6440; for(int k=0;k<8;k++){ uint32_t fn=B(x)|B(x+1)<<8|B(x+2)<<16; uint16_t nx=B(x+6)|B(x+7)<<8; uint16_t mk=B(x+8)|B(x+9)<<8; printf(" [%04X fn=%06X nx=%04X m=%04X]",x,fn,nx,mk); if(mk==0xFFFF)break; x=nx; }
   printf(" 5C00=%02X 5C0C=%02X 6C5E=%02X 6C55=%02X\n",B(0x5C00),B(0x5C0C),B(0x6C5E),B(0x6C55)); } }
 return 0;}
