#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 t900_cpu*c=ngpc_cpu(); int from=atoi(argv[3]), to=atoi(argv[4]); static unsigned h[1<<24];
 for(int f=0;f<to;f++){ for(int l=0;l<199;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0); if(f<from) ngpc_run(515); else { for(int k=0;k<515/8;k++){ h[c->pc&0xFFFFFF]++; ngpc_run(8);} } } }
 for(int r=0;r<14;r++){ unsigned best=0,bc=0; for(unsigned a=0;a<(1u<<24);a++) if(h[a]>bc){bc=h[a];best=a;} if(!bc)break; printf("%06X %u\n",best,bc); for(int k=-6;k<=6;k++) h[(best+k)&0xFFFFFF]=0; }
 uint8_t*r=ngpc_ram(); printf("lang6F87=%02X 6F83=%02X 6F85=%02X 6F86=%02X 6C55=%02X 6C57=%02X 6F88=%02X\n",r[0x6F87-0x4000],r[0x6F83-0x4000],r[0x6F85-0x4000],r[0x6F86-0x4000],r[0x6C55-0x4000],r[0x6C57-0x4000],r[0x6F88-0x4000]);
 return 0;}
