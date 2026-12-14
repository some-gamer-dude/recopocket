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
 int mx=0,mxall=0,mxf=0,co=0,nfr=0;
 for(int f=0;f<=fe;f++){for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);
   if(s==120&&R(0x10)&0x80)co++;
   if(f>=1500&&s==160){nfr++;
     unsigned px=0,py=0,sx[64],sy[64],on[64];int cnt[256];memset(cnt,0,sizeof cnt);
     for(int n=0;n<64;n++){unsigned fl=R(0x800+n*4+1),x=R(0x800+n*4+2),y=R(0x800+n*4+3);if(fl&4)x=(x+px)&255;if(fl&2)y=(y+py)&255;px=x;py=y;sx[n]=(x+R(0x20))&255;sy[n]=(y+R(0x21))&255;on[n]=((fl>>3)&3)!=0&&(sx[n]<160||sx[n]>248);}
     int fm=0;for(int ln=0;ln<152;ln++){int c=0;for(int n=0;n<64;n++)if(on[n]&&((ln-sy[n])&255)<8)c++;if(c>fm)fm=c;}
     if(fm>mx)mx=fm;}}}
 printf("%d %d\n",mx,co);return 0;}
