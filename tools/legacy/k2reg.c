#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
uint8_t bus_r8(uint32_t a);
static uint8_t *load(const char *p,size_t*n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
#define R(a) bus_r8(0x8000+(a))
int main(int argc,char**argv){size_t nb,nr;uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr);int f0=atoi(argv[3]);
 ngpc_init(bios,nb,rom,nr);ngpc_use_blocks(0);
 for(int f=0;f<=f0;f++){for(int s=0;s<(int)LINES_TOTAL;s++){ngpc_set_buttons(f>150&&f%30<6?BTN_A:0,f>=3&&f<43);ngpc_run(LINE_FC);
   if(f==f0){ static int pv[16]; int v[16]={R(0x30),R(0x32),R(0x33),R(0x34),R(0x35),R(0x20),R(0x21),R(2),R(3),R(4),R(5),R(0x12),R(0x118-0),R(0),R(0x10),R(0x6)};
     int ch=0;for(int i=0;i<16;i++)if(v[i]!=pv[i])ch=1; if(ch||s==0){printf("line %3d prio=%02X P1x=%02X P1y=%02X P2x=%02X P2y=%02X sprOffX=%02X Y=%02X win x=%02X y=%02X w=%02X h=%02X  8012=%02X 8118=%02X 8000=%02X 8010=%02X 8006=%02X\n",s,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[15]);for(int i=0;i<16;i++)pv[i]=v[i];}}}}
 printf("mode 87E2=%02X\n",R(0x7E2));return 0;}
