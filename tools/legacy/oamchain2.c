#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
uint8_t bus_r8(uint32_t a);
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int fr=atoi(argv[argc-1]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);uint8_t*v=ngpc_vram();
 for(int f=0;f<=fr;f++){for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);}
  if(f>=1500&&f%100==0){int ch=0,vis=0;for(int n=0;n<64;n++){unsigned fl=v[0x800+n*4+1];if(fl&0x18)vis++;if(fl&6)ch++;}if(ch){printf("f%d visible=%d chain=%d\n",f,vis,ch);for(int n=0,k=0;n<64&&k<6;n++){unsigned fl=v[0x800+n*4+1];if(fl&6){k++;int a=n?n-1:0;printf("  n=%2d fl=%02X x=%3u y=%3u t=%02X | n-1 fl=%02X x=%3u y=%3u t=%02X | n+1 fl=%02X x=%3u y=%3u t=%02X\n",n,fl,v[0x800+n*4+2],v[0x800+n*4+3],v[0x800+n*4],v[0x800+a*4+1],v[0x800+a*4+2],v[0x800+a*4+3],v[0x800+a*4],v[0x800+(n+1)*4+1],v[0x800+(n+1)*4+2],v[0x800+(n+1)*4+3],v[0x800+(n+1)*4]);}}break;}}}
 ;
 int vis=0,ch=0;for(int n=0;n<64;n++){unsigned fl=v[0x800+n*4+1];if(fl&0x18)vis++;if(fl&6)ch++;}
 printf("visible=%d chain-flagged=%d\n",vis,ch);
 int shown=0;for(int n=0;n<64&&shown<14;n++){unsigned fl=v[0x800+n*4+1];if((fl&6)){shown++;int a=n>0?n-1:0;printf(" n=%2d fl=%02X x=%3u y=%3u tile=%02X | prev(n-1): fl=%02X x=%3u y=%3u tile=%02X | next(n+1): fl=%02X x=%3u y=%3u tile=%02X\n",n,fl,v[0x800+n*4+2],v[0x800+n*4+3],v[0x800+n*4],v[0x800+a*4+1],v[0x800+a*4+2],v[0x800+a*4+3],v[0x800+a*4],v[0x800+(n+1)*4+1],v[0x800+(n+1)*4+2],v[0x800+(n+1)*4+3],v[0x800+(n+1)*4]);}}
 return 0;}
