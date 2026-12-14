#include "t900.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *img; static uint32_t base, size;
uint8_t bus_fetch8(uint32_t a){ a&=0xFFFFFF; return a>=base && a-base<size ? img[a-base] : 0; }
uint8_t bus_r8(uint32_t a){return bus_fetch8(a);} uint16_t bus_r16(uint32_t a){return bus_r8(a)|bus_r8(a+1)<<8;} uint32_t bus_r32(uint32_t a){return bus_r16(a)|(uint32_t)bus_r16(a+2)<<16;}
void bus_w8(uint32_t a,uint8_t v){} void bus_w16(uint32_t a,uint16_t v){} void bus_w32(uint32_t a,uint32_t v){}
void (*t900_swi1_hook)(t900_cpu*c); void t900_on_halt(t900_cpu*c){}
int main(int argc,char**argv){ FILE*f=fopen(argv[1],"rb"); fseek(f,0,SEEK_END); size=ftell(f); fseek(f,0,SEEK_SET); img=malloc(size); fread(img,1,size,f); base=strtoul(argv[2],0,16);
 unsigned a; while(scanf("%x",&a)==1){ t900_insn in; char s[96]; if(t900_decode(a,&in)){ t900_disasm(&in,s,sizeof s); printf("%06X %d %s\n",a,in.len,s);} else printf("%06X 0 undefined\n",a);} return 0;}
