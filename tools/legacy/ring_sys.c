#include "ngpc.h"
#include "t900.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 int n=atoi(argv[3]); uint32_t target=strtoul(argv[4],0,16); t900_cpu*c=ngpc_cpu(); static uint32_t ring[1024]; unsigned h=0;
 for(int f=0;f<n;f++){ for(int l=0;l<199;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0);
   for(int k=0;k<515/4;k++){ if(!(c->pc>=0xFF1130&&c->pc<0xFF115A) && !(c->pc>=0xFF2644&&c->pc<=0xFF264E)) ring[h++&1023]=c->pc; ngpc_run(4); if(f>900 && c->pc==target){ printf("hit frame %d line %d\n",f,l); for(int i=0;i<500;i++) printf("%06X ",ring[(h-500+i)&1023]); { uint8_t*io=ngpc_io(); for(int a=0x20;a<0x80;a+=16){ printf("\n%02X:",a); for(int i=0;i<16;i++) printf(" %02X",io[a+i]); } printf("\nvc:"); for(int v=0;v<0x84;v+=4) if(ngpc_vector_count(v)) printf(" %02X:%u",v,(unsigned)ngpc_vector_count(v)); printf("\n"); } return 0; } } } }
 printf("no hit\n"); return 0;}
