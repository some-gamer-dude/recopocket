#include "ngpc.h"
#include "t900.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n){FILE*f=fopen(p,"rb");fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);uint8_t*b=malloc(*n);fread(b,1,*n,f);fclose(f);return b;}
int main(int argc,char**argv){ size_t nb,nr; uint8_t*bios=load(argv[1],&nb),*rom=load(argv[2],&nr); ngpc_init(bios,nb,rom,nr); ngpc_use_blocks(0);
 int n=atoi(argv[3]);
 for(int f=0;f<n;f++){ for(int l=0;l<199;l++){ ngpc_set_buttons((f>150&&(f%30)<6)?BTN_A:0,f==3&&l==0); ngpc_run(515);} }
 uint8_t*io=ngpc_io(); printf("IO dump after %d frames:\n",n); for(int a=0;a<0xC0;a+=16){ printf("%02X:",a); for(int i=0;i<16;i++) printf(" %02X",io[a+i]); printf("\n"); }
 printf("irq counts: "); for(int v=0;v<0x84;v+=4) if(ngpc_vector_count(v)) printf("%02X:%u ",v,(unsigned)ngpc_vector_count(v)); printf("\n"); return 0;}
